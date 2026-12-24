#pragma once

#include <stdint.h>

struct BtNodeDescInfo {
    uint16_t vid;
    uint16_t pid;
    uint8_t  devClass;
    uint8_t  devSubClass;
    uint8_t  devProtocol;
};

static inline bool BtNodeVerify_IsExcluded(const BtNodeDescInfo& d) {
    if (d.vid == 0x045Eu) return true;
    if (d.devClass == 0x08u || d.devClass == 0x09u) return true;
    return false;
}

static inline bool BtNodeVerify_IsBtHciClass(const BtNodeDescInfo& d) {
    return d.devClass == 0xE0u && d.devSubClass == 0x01u && d.devProtocol == 0x01u;
}

static inline bool BtNodeVerify_IsValidResetTarget(const BtNodeDescInfo& d,
                                                   bool isAllowlisted,
                                                   bool matchesKnownAdapter,
                                                   bool isCurrentDevice,
                                                   bool directAddNode) {
    if (BtNodeVerify_IsExcluded(d)) return false;
    if (BtNodeVerify_IsBtHciClass(d)) return true;
    if (isAllowlisted) return true;
    if (matchesKnownAdapter) return true;
    if (isCurrentDevice || directAddNode) return true;
    return false;
}

static inline bool BtNodeVerify_CanProbeColdEp0(bool parentDriverNull,
                                                bool parentIsInterfaceLevelDriver,
                                                uint32_t validChildCount,
                                                uint32_t claimedChildCount,
                                                bool alreadyManagedByAnyLink) {
    if (alreadyManagedByAnyLink) return false;
    if (parentDriverNull) return true;
    if (parentIsInterfaceLevelDriver && validChildCount > 0u && claimedChildCount == 0u) {
        return true;
    }
    return false;
}
