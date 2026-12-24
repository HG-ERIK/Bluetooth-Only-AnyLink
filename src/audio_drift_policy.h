#pragma once

#include <stdint.h>

static const uint32_t AUDIO_DRIFT_Q16_ONE       = 65536u;
static const uint32_t AUDIO_DRIFT_Q16_48_TO_44  = 71332u;
static const uint32_t AUDIO_DRIFT_Q16_48_TO_32  = 98304u;
static const uint32_t AUDIO_DRIFT_MIN_DELTA_Q16 = 16u;
static const uint32_t AUDIO_DRIFT_MAX_DELTA_Q16 = 384u;
static const uint32_t AUDIO_PREBUF_TARGET_FRAMES = 1024u;
static const uint32_t AUDIO_PREBUF_MAX_WAIT_MS   = 250u;

struct AudioDriftPolicy {
    static uint32_t SoftMark(uint32_t targetFrames) {
        return targetFrames + 1024u;
    }

    static uint32_t BaseStepQ16(int targetSampleRate) {
        if (targetSampleRate == 44100) return AUDIO_DRIFT_Q16_48_TO_44;
        if (targetSampleRate == 32000) return AUDIO_DRIFT_Q16_48_TO_32;
        return AUDIO_DRIFT_Q16_ONE;
    }

    static uint32_t DriftStepQ16(int targetSampleRate,
                                 uint32_t buffered,
                                 uint32_t softMark,
                                 uint32_t hardMark) {
        const uint32_t base = BaseStepQ16(targetSampleRate);
        if (buffered <= softMark || buffered > hardMark || hardMark <= softMark) {
            return base;
        }
        const uint32_t over = buffered - softMark;
        const uint32_t span = hardMark - softMark;
        const uint32_t range = AUDIO_DRIFT_MAX_DELTA_Q16 - AUDIO_DRIFT_MIN_DELTA_Q16;
        uint32_t delta = AUDIO_DRIFT_MIN_DELTA_Q16 +
            static_cast<uint32_t>((static_cast<uint64_t>(over) * static_cast<uint64_t>(range)) /
                                  static_cast<uint64_t>(span));
        if (delta > AUDIO_DRIFT_MAX_DELTA_Q16) delta = AUDIO_DRIFT_MAX_DELTA_Q16;
        return base + delta;
    }

    static int InputFramesNeeded(int outFrames, uint32_t phaseQ16, uint32_t stepQ16) {
        if (outFrames <= 0) return 0;
        const uint64_t lastPhase = static_cast<uint64_t>(phaseQ16) +
            static_cast<uint64_t>(outFrames - 1) * static_cast<uint64_t>(stepQ16);
        return static_cast<int>(lastPhase >> 16) + 1;
    }

    static int ResampleLinearQ16(const short* inStereo,
                                 int inFrames,
                                 short* dstOut,
                                 int maxOutFrames,
                                 uint32_t stepQ16,
                                 uint32_t& ioPhaseQ16,
                                 short& ioPrevL,
                                 short& ioPrevR) {
        if (!inStereo || !dstOut || inFrames <= 0 || maxOutFrames <= 0 || stepQ16 == 0u) {
            return 0;
        }
        uint32_t phase = ioPhaseQ16;
        int outFrames = 0;
        while (outFrames < maxOutFrames) {
            const int idx = static_cast<int>(phase >> 16);
            if (idx >= inFrames) {
                break;
            }
            const int frac = static_cast<int>(phase & 0xFFFFu);
            const int invF = 65536 - frac;

            const short l0 = (idx == 0) ? ioPrevL : inStereo[(idx - 1) * 2];
            const short r0 = (idx == 0) ? ioPrevR : inStereo[(idx - 1) * 2 + 1];
            const short l1 = inStereo[idx * 2];
            const short r1 = inStereo[idx * 2 + 1];

            int lOut = (static_cast<int>(l0) * invF + static_cast<int>(l1) * frac + 32768) >> 16;
            int rOut = (static_cast<int>(r0) * invF + static_cast<int>(r1) * frac + 32768) >> 16;
            if (lOut > 32767)  lOut = 32767;
            if (lOut < -32768) lOut = -32768;
            if (rOut > 32767)  rOut = 32767;
            if (rOut < -32768) rOut = -32768;

            dstOut[outFrames * 2]     = static_cast<short>(lOut);
            dstOut[outFrames * 2 + 1] = static_cast<short>(rOut);
            ++outFrames;
            phase += stepQ16;
        }
        ioPrevL = inStereo[(inFrames - 1) * 2];
        ioPrevR = inStereo[(inFrames - 1) * 2 + 1];
        const uint32_t consumedPhase = static_cast<uint32_t>(inFrames) << 16;
        ioPhaseQ16 = (phase >= consumedPhase) ? (phase - consumedPhase) : 0u;
        return outFrames;
    }

    static bool ShouldPrebuffer(uint32_t bufferedFrames, uint32_t targetFrames,
                                uint32_t elapsedMs, uint32_t maxWaitMs) {
        if (bufferedFrames >= targetFrames) return false;
        if (elapsedMs >= maxWaitMs) return false;
        return true;
    }
};
