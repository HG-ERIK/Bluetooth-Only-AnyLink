#pragma once

#include <stdint.h>
#include <stddef.h>

enum AudioReaderId {
    AUDIO_READER_A2DP = 0,
    AUDIO_READER_DS4_BT = 1,
    AUDIO_READER_DS4_USB = 2,
    AUDIO_READER_AMPJACK = 3,
    AUDIO_READER_COUNT = 4
};

struct AudioCapturePolicy {
    static bool IsValidReader(int id) {
        return id >= 0 && id < static_cast<int>(AUDIO_READER_COUNT);
    }

    static uint32_t Available(uint32_t writePos, uint32_t readPos) {
        return writePos - readPos;
    }

    static bool ExceededCapacity(uint32_t writePos, uint32_t readPos,
                                 uint32_t safeCapacityShorts) {
        return Available(writePos, readPos) > safeCapacityShorts;
    }

    static uint32_t ToRead(uint32_t writePos, uint32_t readPos, uint32_t wantShorts) {
        const uint32_t wantEven = wantShorts & ~1u;
        if (wantEven == 0u) return 0u;
        const uint32_t avail = Available(writePos, readPos);
        return (avail < wantEven) ? (avail & ~1u) : wantEven;
    }

    static uint32_t BufferedFrames(uint32_t writePos, uint32_t readPos,
                                   uint32_t safeCapacityShorts) {
        if (ExceededCapacity(writePos, readPos, safeCapacityShorts)) return 0u;
        return Available(writePos, readPos) / 2u;
    }

    static bool ShouldWriteCaptureRing(bool captureActive) {
        return captureActive;
    }
};
