#include "audio_capture.h"
#include "anylink_time.h"
#include "logger.h"
#include "xbox_hooks.h"

#include <xtl.h>

#include <string.h>

static const u32 ORD_XAUDIO_MEC_REGISTER   = 800u;
static const u32 ORD_XAUDIO_MEC_UNREGISTER = 801u;
static const u32 ORD_XAUDIO_MEC_CAPTURE    = 802u;

static const u32 kAudioRingShorts = static_cast<u32>(kAudioRingStereoSamples) * 2u;

typedef void (*PfnMecCallback)(PVOID pContext);
typedef struct _XAUDIO_MEC_CLIENT_DESC { // read by the kernel
    PfnMecCallback pCallback;
    PVOID          pContext;
} XAUDIO_MEC_CLIENT_DESC;

typedef LONG (*FnMecRegister)(const XAUDIO_MEC_CLIENT_DESC* pDesc, PVOID* phClient);
typedef LONG (*FnMecUnregister)(PVOID hClient);
typedef LONG (*FnMecCapture)(PVOID hClient, PVOID pBuffer);

namespace {
__declspec(align(128)) static float g_mecFrame[kAudioInputChannels * kAudioFrameSamples];

struct AudioCaptureState {
    volatile LONG mecActive;
    volatile LONG capturing;
    volatile LONG shutdownDone;
    volatile LONG inCallback;
    volatile LONG volumeConfigured;
    volatile LONG volumePercent;
    volatile LONG muted;

    volatile LONG capturedFrames;
    volatile LONG droppedFrames;
    volatile LONG peakLevel;

    short ring[kAudioRingShorts];
    volatile LONG writePos;
    volatile LONG readPos[AUDIO_READER_COUNT];
    volatile LONG readerOverruns[AUDIO_READER_COUNT];

    PVOID mecHandle;
    PVOID pMecRegister;
    PVOID pMecUnregister;
    PVOID pMecCapture;
};

static AudioCaptureState g_audio;

static inline float Sample(int channel, int i) {
    const float v = g_mecFrame[channel * kAudioFrameSamples + i];
    if (v >= -1.0f && v <= 1.0f) return v;
    return v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : 0.0f; // 0 for NaN
}

static inline float SoftLimit(float x) {
    const float over = fabsf(x) - 0.90f;
    if (over <= 0.0f) return x;
    const float y = 0.90f + 0.09f * over / (0.09f + over);
    return x < 0.0f ? -y : y;
}

// Called by the kernel for every 256-sample frame. Nothing in this code calls it directly.
static void MecAudioCallback(PVOID) {
    InterlockedIncrement(&g_audio.inCallback);
    __try {
        if (g_audio.mecActive && g_audio.mecHandle &&
            reinterpret_cast<FnMecCapture>(g_audio.pMecCapture)(g_audio.mecHandle, g_mecFrame) >= 0) {
            ++g_audio.capturedFrames;
            const float scale = g_audio.muted ? 0.0f : g_audio.volumePercent * 327.67f;
            const u32 w = static_cast<u32>(g_audio.writePos);
            int peak = 0;
            for (int i = 0; i < kAudioFrameSamples; ++i) {
                const float centre = 0.70710678f * Sample(2, i) + 0.35f * Sample(3, i);
                for (int side = 0; side < 2; ++side) {
                    const float mix = Sample(side, i) + centre + 0.5f * Sample(4 + side, i);
                    const int v = static_cast<int>(SoftLimit(mix * 0.82f) * scale);
                    g_audio.ring[(w + i * 2 + side) & (kAudioRingShorts - 1u)] = static_cast<short>(v);
                    if (abs(v) > peak) peak = abs(v);
                }
            }
            g_audio.peakLevel = peak;
            __lwsync();
            g_audio.writePos = static_cast<LONG>(w + kAudioFrameSamples * 2);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    InterlockedDecrement(&g_audio.inCallback);
}
}

AudioCapture::AudioCapture() {
}

bool AudioCapture::Initialize() {
    if (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0) {
        return true;
    }

    __try {
        for (int w = 0; w < 40 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            LogError("[AUDIO] Capture busy; start postponed.");
            return false;
        }
        const LONG curConfigured = InterlockedCompareExchange(&g_audio.volumeConfigured, 0, 0);
        const LONG curVol = InterlockedCompareExchange(&g_audio.volumePercent, 0, 0);
        const LONG curMut = InterlockedCompareExchange(&g_audio.muted, 0, 0);
        memset(&g_audio, 0, sizeof(g_audio));
        InterlockedExchange(&g_audio.shutdownDone, 0);
        g_audio.volumeConfigured = curConfigured;
        g_audio.volumePercent    = (curConfigured != 0) ? curVol : 40;
        g_audio.muted            = (curConfigured != 0) ? curMut : 0;

        g_audio.pMecRegister   = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_REGISTER);
        g_audio.pMecUnregister = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_UNREGISTER);
        g_audio.pMecCapture    = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_CAPTURE);

        if (!g_audio.pMecRegister || !g_audio.pMecCapture) {
            LogError("[AUDIO] Capture functions not found; sound is disabled.");
            return false;
        }

        XAUDIO_MEC_CLIENT_DESC desc;
        desc.pCallback = MecAudioCallback;
        desc.pContext  = NULL;
        g_audio.mecHandle = NULL;

        FnMecRegister fnReg = reinterpret_cast<FnMecRegister>(g_audio.pMecRegister);
        const LONG st = fnReg(&desc, &g_audio.mecHandle);
        if (st < 0 || g_audio.mecHandle == NULL) {
            LogError("[AUDIO] XAudioRegisterRenderDriverMECClient failed (0x%08X).", st);
            g_audio.mecHandle = NULL;
            return false;
        }

        InterlockedExchange(&g_audio.mecActive, 1);
        InterlockedExchange(&g_audio.capturing, 1);
        LogInfo("[AUDIO] Capture registered (handle=0x%08X).", reinterpret_cast<unsigned>(g_audio.mecHandle));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[AUDIO] Exception while starting capture: 0x%08X", GetExceptionCode());
        return false;
    }
}

void AudioCapture::Shutdown() {
    if (InterlockedCompareExchange(&g_audio.shutdownDone, 1, 0) != 0) {
        return;
    }
    __try {
        InterlockedExchange(&g_audio.capturing, 0);
        const LONG wasActive = InterlockedExchange(&g_audio.mecActive, 0);
        __lwsync();
        for (int w = 0; w < 60 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            if (wasActive != 0) {
                InterlockedExchange(&g_audio.mecActive, 1);
            }
            InterlockedExchange(&g_audio.shutdownDone, 0);
            LogError("[AUDIO] Capture callback still running; shutdown postponed.");
            return;
        }
        PVOID hClient = g_audio.mecHandle;
        g_audio.mecHandle = NULL;
        if (wasActive != 0 && hClient != NULL && g_audio.pMecUnregister != NULL) {
            FnMecUnregister fnUnreg = reinterpret_cast<FnMecUnregister>(g_audio.pMecUnregister);
            fnUnreg(hClient);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void AudioCapture::SetVolumeAndMute(u8 volumePercent, bool muted) {
    const u8 clamped = (volumePercent > 100) ? 100 : volumePercent;
    InterlockedExchange(&g_audio.volumePercent, static_cast<LONG>(clamped));
    InterlockedExchange(&g_audio.muted, muted ? 1 : 0);
    InterlockedExchange(&g_audio.volumeConfigured, 1);
}

size_t AudioCapture::ReadPcmStereo16(AudioReaderId reader, short* dst, size_t maxSamples) {
    if (!dst || maxSamples < 2 || !AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) {
        return 0;
    }
    volatile LONG* cursor = &g_audio.readPos[static_cast<int>(reader)];
    const u32 wantShorts = static_cast<u32>(maxSamples & ~static_cast<size_t>(1));
    for (int tries = 0; tries < 4; ++tries) {
        const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
        const LONG rSigned = InterlockedCompareExchange(cursor, 0, 0);
        const u32 r = static_cast<u32>(rSigned);
        __lwsync();
        if (AudioCapturePolicy::ExceededCapacity(w, r, kAudioRingSafeShorts)) {
            InterlockedIncrement(&g_audio.droppedFrames);
            InterlockedIncrement(&g_audio.readerOverruns[static_cast<int>(reader)]);
            InterlockedCompareExchange(cursor, static_cast<LONG>(w), rSigned);
            return 0;
        }
        const u32 toRead = AudioCapturePolicy::ToRead(w, r, wantShorts);
        if (toRead == 0u) {
            return 0;
        }
        for (u32 i = 0; i < toRead; ++i) {
            dst[i] = g_audio.ring[(r + i) & (kAudioRingShorts - 1u)];
        }
        __lwsync();
        if (InterlockedCompareExchange(cursor, static_cast<LONG>(r + toRead), rSigned) == rSigned) {
            return static_cast<size_t>(toRead);
        }
    }
    return 0;
}

size_t AudioCapture::ReadPcmStereo16(short* dst, size_t maxSamples) {
    return ReadPcmStereo16(AUDIO_READER_A2DP, dst, maxSamples);
}

void AudioCapture::ResetReader(AudioReaderId reader) {
    if (!AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) return;
    const LONG w = InterlockedCompareExchange(&g_audio.writePos, 0, 0);
    __lwsync();
    InterlockedExchange(&g_audio.readPos[static_cast<int>(reader)], w);
}

bool AudioCapture::IsHookInstalled() const {
    return InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0;
}

void AudioCapture::GetStats(AudioCaptureStats& outStats) const {
    memset(&outStats, 0, sizeof(outStats));
    outStats.hookInstalled  = (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0);
    outStats.capturedFrames = static_cast<u32>(InterlockedCompareExchange(&g_audio.capturedFrames, 0, 0));
    outStats.droppedFrames  = static_cast<u32>(InterlockedCompareExchange(&g_audio.droppedFrames, 0, 0));
    outStats.peakLevel      = static_cast<u16>(InterlockedCompareExchange(&g_audio.peakLevel, 0, 0));
    outStats.captureActive  = outStats.hookInstalled && (outStats.capturedFrames > 0);
}

u32 AudioCapture::GetBufferedFrames(AudioReaderId reader) const {
    if (!AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) return 0u;
    const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
    const u32 r = static_cast<u32>(InterlockedCompareExchange(&g_audio.readPos[static_cast<int>(reader)], 0, 0));
    return AudioCapturePolicy::BufferedFrames(w, r, kAudioRingSafeShorts);
}

u32 AudioCapture::GetBufferedFrames() const {
    return GetBufferedFrames(AUDIO_READER_A2DP);
}

