#pragma once

#include "bt_chipset_db.h"
#include "audio_capture_policy.h"
#include <stddef.h>

static const int kAudioSampleRate         = 48000;
static const int kAudioFrameSamples       = 256;
static const int kAudioInputChannels      = 6;
static const int kAudioRingStereoSamples  = 16384;

static const u32 kAudioRingSafeShorts =
    static_cast<u32>(kAudioRingStereoSamples) * 2u - 1024u;

struct AudioCaptureStats {
    bool hookInstalled;
    bool captureActive;
    u32  capturedFrames;
    u32  droppedFrames;
    u16  peakLevel;
};

class AudioCapture {
public:
    AudioCapture();

    bool Initialize();
    void Shutdown();

    void SetVolumeAndMute(u8 volumePercent, bool muted);

    size_t ReadPcmStereo16(AudioReaderId reader, short* dst, size_t maxSamples);
    size_t ReadPcmStereo16(short* dst, size_t maxSamples);

    void ResetReader(AudioReaderId reader);

    bool IsHookInstalled() const;
    void GetStats(AudioCaptureStats& outStats) const;

    u32 GetBufferedFrames(AudioReaderId reader) const;
    u32 GetBufferedFrames() const;

};
