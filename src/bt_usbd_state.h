#pragma once

#include <stdint.h>

struct BtUsbdCallbackPolicy {
    static bool IsStaleRemove(uint32_t activeNode, uint32_t activeGen, bool attached,
                              uint32_t removeNode, uint32_t removeGen) {
        if (!attached || activeNode == 0u) return true;
        if (removeNode != activeNode) return true;
        if (removeGen != 0u && activeGen != 0u && removeGen != activeGen) return true;
        return false;
    }


    static uint32_t NextAttachGen(uint32_t current) {
        uint32_t n = current + 1u;
        if (n == 0u) n = 1u;
        return n;
    }
};

enum BtAddDeviceDisposition {
    BT_ADD_INVALID = 0,
    BT_ADD_ACCEPT = 1,
    BT_ADD_DEFER_REPLACE = 2,
    BT_ADD_IGNORE_DUPLICATE = 3
};

enum BtAddDpcAction {
    BT_ADD_DPC_IGNORE = 0,
    BT_ADD_DPC_ENQUEUE = 1,
    BT_ADD_DPC_REJECT = 2
};

static inline int BtUsbd_ClassifyAddInDpc(bool attached, uint32_t activeNode, uint32_t newNode, bool resetReenumPending,
                                          bool removing, bool hciReady) {
    if (newNode == 0u) return BT_ADD_DPC_IGNORE;
    if (!attached || activeNode == 0u) return BT_ADD_DPC_ENQUEUE;
    if (activeNode == newNode) return BT_ADD_DPC_IGNORE;
    if (!resetReenumPending && !removing && hciReady) return BT_ADD_DPC_REJECT;
    return BT_ADD_DPC_ENQUEUE;
}

struct BtUsbdNodeIdentity {
    uint32_t activeNode;
    uint32_t attachGen;
    bool     attached;

    static BtUsbdNodeIdentity Empty() {
        BtUsbdNodeIdentity s;
        s.activeNode = 0u;
        s.attachGen = 0u;
        s.attached = false;
        return s;
    }


};
