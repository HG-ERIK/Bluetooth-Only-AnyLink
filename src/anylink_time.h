#pragma once

#include <xtl.h>
static __forceinline unsigned long AnyLink_NowMs() {
    const unsigned __int64 tb = __mftb();
    return static_cast<unsigned long>(tb / 50000ULL);
}

struct AnyLinkHeartbeatGate {
    unsigned long lastMs;
    bool haveLast;
};

