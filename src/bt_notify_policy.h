#pragma once

#include <stdint.h>

static const uint32_t BT_NOTIFY_MIN_INTERVAL_MS = 30000u;

struct BtNotifyPolicy {
    uint32_t lastNotifyMs;
    bool hasNotified;
    bool episodeNotified;

    BtNotifyPolicy() : lastNotifyMs(0u), hasNotified(false), episodeNotified(false) {}

    void Reset() {
        lastNotifyMs = 0u;
        hasNotified = false;
        episodeNotified = false;
    }

    void OnReady() {
        episodeNotified = false;
    }

    bool ShouldNotify(uint32_t nowMs) {
        if (episodeNotified) return false;
        if (hasNotified && (nowMs - lastNotifyMs) < BT_NOTIFY_MIN_INTERVAL_MS) {
            return false;
        }
        episodeNotified = true;
        hasNotified = true;
        lastNotifyMs = nowMs;
        return true;
    }
};
