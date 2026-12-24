#include "audio_capture.h"
#include "anylink_time.h"
#include "logger.h"
#include "xbox_hooks.h"

#include <xtl.h>

#include <string.h>


// Captura de audio vía API MEC del kernel (la misma que usa BT360 y que está
// verificada en Xbox 360):
//   Ord 800: XAudioRegisterRenderDriverMECClient(desc, &hClient)
//   Ord 801: XAudioUnregisterRenderDriverMECClient(hClient)
//   Ord 802: XAudioCaptureRenderDriverFrame(hClient, pBuffer)
//               -> 1536 float32 = 6 canales PLANARES x 256 muestras @ 48 kHz
// No parchea código del kernel (a diferencia del trampolín anterior), por lo
// que es más seguro y estable.

static const u32 ORD_XAUDIO_MEC_REGISTER   = 800u;
static const u32 ORD_XAUDIO_MEC_UNREGISTER = 801u;
static const u32 ORD_XAUDIO_MEC_CAPTURE    = 802u;

static const u32 kAudioRingShorts = static_cast<u32>(kAudioRingStereoSamples) * 2u;

typedef void (*PfnMecCallback)(PVOID pContext);
typedef struct _XAUDIO_MEC_CLIENT_DESC {
    PfnMecCallback pCallback;
    PVOID          pContext;
} XAUDIO_MEC_CLIENT_DESC;

typedef LONG (*FnMecRegister)(const XAUDIO_MEC_CLIENT_DESC* pDesc, PVOID* phClient);
typedef LONG (*FnMecUnregister)(PVOID hClient);
typedef LONG (*FnMecCapture)(PVOID hClient, PVOID pBuffer);

namespace {

// Buffer MEC alineado a 128 bytes (XAudioCaptureRenderDriverFrame usa lvx128/stvx128).
__declspec(align(128)) static float g_mecFrame[kAudioInputChannels * kAudioFrameSamples];

// Mezcla temporal del callback (un único hilo de render, sin reentrancia).
static short g_mecMixed[kAudioFrameSamples * 2];
static short g_mecUsbMixed[kAudioFrameSamples * 2];
static short g_mec6Mixed[kAudioFrameSamples * 6];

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
    volatile LONG maxPeakSeen;
    volatile LONG levelLeft;
    volatile LONG levelRight;
    volatile LONG loggedFirstFrame;
    volatile LONG loggedRateStats;
    DWORD         firstFrameTickMs;

    // Diagnóstico único del primer frame con señal (verifica layout planar/hex).
    volatile LONG probeState; // 0=armado, 1=capturado, 2=registrado
    float         probeFL[8];
    float         probeFR[8];

    // Ring buffer circular estéreo 16-bit (productor MEC -> lectores BT/USB/AmpJack).
    // Un unico writePos monotono y un cursor independiente por consumidor.
    short ring[kAudioRingShorts];
    volatile LONG writePos;
    volatile LONG readPos[AUDIO_READER_COUNT];
    volatile LONG readerOverruns[AUDIO_READER_COUNT];

    // Punteros y handle MEC.
    PVOID mecHandle;
    PVOID pMecRegister;
    PVOID pMecUnregister;
    PVOID pMecCapture;
};

static AudioCaptureState g_audio;

static inline bool IsFiniteFloatBits(float v) {
    u32 bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7F800000u) != 0x7F800000u;
}

static inline float SanitizeSample(float v) {
    if (!IsFiniteFloatBits(v)) {
        return 0.0f;
    }
    if (v > 1.0f)  v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return v;
}

static float SoftLimitSample(float x) {
    // Transparent linear region in [-0.90, +0.90]; smooth soft-knee above 0.90
    // prevents harsh digital clipping (peak=32767) on loud game explosions.
    const float knee = 0.90f;
    const float room = 0.09f;
    if (x > knee) {
        const float ex = x - knee;
        return knee + (room * ex) / (room + ex);
    }
    if (x < -knee) {
        const float ex = -x - knee;
        return -(knee + (room * ex) / (room + ex));
    }
    return x;
}

// Callback en tiempo real del render driver de XAudio: CERO logs, CERO locks,
// CERO malloc/new. Solo copia el frame planar, mezcla 5.1 -> estéreo y escribe
// en el ring circular; cada consumidor avanza su propio cursor al leer.
static void MecAudioCallback(PVOID /*pContext*/) {
    InterlockedIncrement(&g_audio.inCallback);
    bool capturedThisFrame = false;
    __try {
    do {
    if (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) == 0) {
        break;
    }
    FnMecCapture fnCapture = reinterpret_cast<FnMecCapture>(g_audio.pMecCapture);
    PVOID hClient = g_audio.mecHandle;
    if (fnCapture == NULL || hClient == NULL) {
        break;
    }
    if (fnCapture(hClient, g_mecFrame) < 0) {
        break;
    }
    capturedThisFrame = true;

    const LONG n = InterlockedIncrement(&g_audio.capturedFrames);
    if (n == 1) {
        g_audio.firstFrameTickMs = AnyLink_NowMs();
    }

    const LONG vol     = InterlockedCompareExchange(&g_audio.volumePercent, 0, 0);
    const LONG isMuted = InterlockedCompareExchange(&g_audio.muted, 0, 0);
    const float normVol = static_cast<float>(vol) * 0.01f;
    // BT360 aplica volumen lineal (no al cuadrado). El cuadrado hacía que a
    // 80% sonara bastante más bajo y con menos cuerpo.
    const float gain    = (isMuted != 0) ? 0.0f : normVol;

    // Downmix Xbox 360 6ch PLANAR (FL, FR, FC, LFE, BL, BR) -> estéreo intercalado.
    u32 framePeak = 0;
    u32 peakL = 0;
    u32 peakR = 0;
    for (int s = 0; s < kAudioFrameSamples; ++s) {
        const float fl  = SanitizeSample(g_mecFrame[0 * kAudioFrameSamples + s]);
        const float fr  = SanitizeSample(g_mecFrame[1 * kAudioFrameSamples + s]);
        const float fc  = SanitizeSample(g_mecFrame[2 * kAudioFrameSamples + s]);
        const float lfe = SanitizeSample(g_mecFrame[3 * kAudioFrameSamples + s]);
        const float bl  = SanitizeSample(g_mecFrame[4 * kAudioFrameSamples + s]);
        const float br  = SanitizeSample(g_mecFrame[5 * kAudioFrameSamples + s]);

        // Downmix Xbox 360 6ch PLANAR (FL, FR, FC, LFE, BL, BR) -> stereo with 0.82 headroom
        // and transparent soft-knee limiter above 0.90 to prevent digital clipping.
        const float rawL = SoftLimitSample((fl + 0.70710678f * fc + 0.35f * lfe + 0.5f * bl) * 0.82f);
        const float rawR = SoftLimitSample((fr + 0.70710678f * fc + 0.35f * lfe + 0.5f * br) * 0.82f);
        const float l = SoftLimitSample(rawL * gain);
        const float r = SoftLimitSample(rawR * gain);

        int li = static_cast<int>(l * 32767.0f);
        int ri = static_cast<int>(r * 32767.0f);
        if (li > 32767)  li = 32767;
        if (li < -32768) li = -32768;
        if (ri > 32767)  ri = 32767;
        if (ri < -32768) ri = -32768;

        const u32 absL = static_cast<u32>(li < 0 ? -li : li);
        const u32 absR = static_cast<u32>(ri < 0 ? -ri : ri);
        if (absL > peakL) peakL = absL;
        if (absR > peakR) peakR = absR;
        if (absL > framePeak) framePeak = absL;
        if (absR > framePeak) framePeak = absR;

        g_mecMixed[s * 2]     = static_cast<short>(li);
        g_mecMixed[s * 2 + 1] = static_cast<short>(ri);
    }

    // Snapshot único del primer frame con señal (para verificar el layout).
    if (InterlockedCompareExchange(&g_audio.probeState, 0, 0) == 0) {
        float peak = 0.0f;
        for (int i = 0; i < 64; ++i) {
            float v = g_mecFrame[i];
            if (v < 0.0f) v = -v;
            if (v > peak) peak = v;
        }
        if (peak > 0.01f) {
            for (int i = 0; i < 8; ++i) {
                g_audio.probeFL[i] = g_mecFrame[0 * kAudioFrameSamples + i];
                g_audio.probeFR[i] = g_mecFrame[1 * kAudioFrameSamples + i];
            }
            InterlockedExchange(&g_audio.probeState, 1);
        }
    }

    if (framePeak > 32767u) framePeak = 32767u;
    if (peakL > 32767u) peakL = 32767u;
    if (peakR > 32767u) peakR = 32767u;
    InterlockedExchange(&g_audio.levelLeft,  static_cast<LONG>(peakL));
    InterlockedExchange(&g_audio.levelRight, static_cast<LONG>(peakR));
    InterlockedExchange(&g_audio.peakLevel,  static_cast<LONG>(framePeak));
    const LONG prevMax = InterlockedCompareExchange(&g_audio.maxPeakSeen, 0, 0);
    if (static_cast<LONG>(framePeak) > prevMax) {
        InterlockedExchange(&g_audio.maxPeakSeen, static_cast<LONG>(framePeak));
    }

    if (AudioCapturePolicy::ShouldWriteCaptureRing(
            InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0)) {
        const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
        const u32 needed = static_cast<u32>(kAudioFrameSamples * 2);
        u32 idx = w;
        for (u32 i = 0; i < needed; ++i) {
            g_audio.ring[idx & (kAudioRingShorts - 1u)] = g_mecMixed[i];
            ++idx;
        }
        __lwsync();
        InterlockedExchange(&g_audio.writePos, static_cast<LONG>(w + needed));
    }

    } while (false);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar excepciones al hilo de render de XAudio.
    }
    InterlockedDecrement(&g_audio.inCallback);
}

} // namespace


AudioCapture::AudioCapture() {
}

bool AudioCapture::Initialize() {
    if (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0) {
        return true;
    }

    __try {
        // Esperar a que drene cualquier callback MEC en vuelo antes de reiniciar estado.
        for (int w = 0; w < 40 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        // Nunca borrar el estado compartido mientras un callback sigue activo:
        // el memset anterior corrompia el ring y podia dejar MEC duplicado.
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            LogError("[AUDIO] MEC ocupado; inicializacion pospuesta sin tocar el estado activo.");
            return false;
        }
        // Preservar volumen/mute ya configurados antes de Initialize().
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

        LogInfo("[AUDIO] MEC xboxkrnl: Reg(800)=0x%08X Unreg(801)=0x%08X Cap(802)=0x%08X",
                reinterpret_cast<unsigned>(g_audio.pMecRegister),
                reinterpret_cast<unsigned>(g_audio.pMecUnregister),
                reinterpret_cast<unsigned>(g_audio.pMecCapture));

        if (!g_audio.pMecRegister || !g_audio.pMecCapture) {
            LogError("[AUDIO] No se pudieron resolver los exports MEC (800/802); captura deshabilitada.");
            return false;
        }

        XAUDIO_MEC_CLIENT_DESC desc;
        desc.pCallback = MecAudioCallback;
        desc.pContext  = NULL;
        g_audio.mecHandle = NULL;

        FnMecRegister fnReg = reinterpret_cast<FnMecRegister>(g_audio.pMecRegister);
        const LONG st = fnReg(&desc, &g_audio.mecHandle);
        if (st < 0 || g_audio.mecHandle == NULL) {
            LogError("[AUDIO] XAudioRegisterRenderDriverMECClient fallo (st=0x%08X).", static_cast<unsigned>(st));
            g_audio.mecHandle = NULL;
            return false;
        }

        InterlockedExchange(&g_audio.mecActive, 1);
        InterlockedExchange(&g_audio.capturing, 1);
        LogInfo("[AUDIO] Cliente MEC registrado (handle=0x%08X). Captura 6ch planar @48kHz -> estéreo PCM.",
                reinterpret_cast<unsigned>(g_audio.mecHandle));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[AUDIO] Excepcion al inicializar captura MEC: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void AudioCapture::Shutdown() {
    if (InterlockedCompareExchange(&g_audio.shutdownDone, 1, 0) != 0) {
        return;
    }
    __try {
        InterlockedExchange(&g_audio.capturing, 0);
        // Bloquear nuevas entradas al callback MEC ANTES de esperar drenaje:
        // asi ningun callback nuevo puede invocar fnCapture mientras esperamos.
        const LONG wasActive = InterlockedExchange(&g_audio.mecActive, 0);
        __lwsync();
        for (int w = 0; w < 60 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            // Si el callback sigue colgado, restaurar mecActive para reintentar
            // sin desregistrar el handle en uso.
            if (wasActive != 0) {
                InterlockedExchange(&g_audio.mecActive, 1);
            }
            InterlockedExchange(&g_audio.shutdownDone, 0);
            LogError("[AUDIO] Callback MEC aun activo; shutdown pospuesto sin liberar recursos.");
            return;
        }
        PVOID hClient = g_audio.mecHandle;
        g_audio.mecHandle = NULL;
        if (wasActive != 0 && hClient != NULL && g_audio.pMecUnregister != NULL) {
            FnMecUnregister fnUnreg = reinterpret_cast<FnMecUnregister>(g_audio.pMecUnregister);
            fnUnreg(hClient);
            LogInfo("[AUDIO] Cliente MEC desregistrado.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar en SafeShutdown().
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
            // Solo este lector se resincroniza: jamas afecta a los demas.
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
    const u32 r = static_cast<u32>(InterlockedCompareExchange(
        &g_audio.readPos[static_cast<int>(reader)], 0, 0));
    return AudioCapturePolicy::BufferedFrames(w, r, kAudioRingSafeShorts);
}

u32 AudioCapture::GetBufferedFrames() const {
    return GetBufferedFrames(AUDIO_READER_A2DP);
}

