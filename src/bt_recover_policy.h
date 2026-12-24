#pragma once

#include <stdint.h>

static const uint32_t BT_RECOVER_MAX_CYCLES = 3u;
static const uint32_t BT_RECOVER_STABLE_RESET_MS = 30000u;
static const uint32_t BT_RECOVER_REENUM_WAIT_MS = 3500u;
static const uint32_t BT_RECOVER_REENUM_POLL_MS = 100u;

struct BtRecoverCyclePolicy {
    static bool IsExhausted(uint32_t cycles) {
        return cycles >= BT_RECOVER_MAX_CYCLES;
    }

    static bool TryBeginCycle(uint32_t& cycles, uint32_t& outCycleNumber) {
        if (cycles >= BT_RECOVER_MAX_CYCLES) {
            outCycleNumber = cycles;
            return false;
        }
        ++cycles;
        outCycleNumber = cycles;
        return true;
    }

    static bool TryResetOnStable(uint32_t& cycles, bool hciInitComplete, uint32_t stableMs) {
        if (!hciInitComplete || stableMs < BT_RECOVER_STABLE_RESET_MS) return false;
        if (cycles == 0u) return false;
        cycles = 0u;
        return true;
    }
};

static const uint32_t BT_RECOVER_NO_RESET_RECHECK_MS = 1000u;

static inline bool BtRecover_ReenumDetected(uint32_t attachGenBefore, uint32_t attachGenAfter) {
    return attachGenAfter != attachGenBefore;
}

struct BtRecoverResetPolicy {
    static bool ShouldRelocateBeforeReset(uint32_t cycleNumber) {
        return cycleNumber >= 2u;
    }

    static uint32_t ReenumWaitLimit(bool resetExecuted) {
        return resetExecuted ? BT_RECOVER_REENUM_WAIT_MS : BT_RECOVER_NO_RESET_RECHECK_MS;
    }

    static bool ShouldForceDetachAfterWait(bool reenumDetected, bool activeChanged,
                                           uint32_t waitedMs, bool resetExecuted) {
        if (reenumDetected || activeChanged) return false;
        return waitedMs >= ReenumWaitLimit(resetExecuted);
    }
};

static const uint32_t BT_RECOVER_BASE_SETTLE_MS = 800u;
static const uint32_t BT_RECOVER_LATE_CYCLE_SETTLE_MS = 1200u;

static inline uint32_t BtRecover_PostAddExtraSettleMs(uint32_t recoverCycles) {
    return (recoverCycles >= 2u) ? BT_RECOVER_LATE_CYCLE_SETTLE_MS : BT_RECOVER_BASE_SETTLE_MS;
}

static inline bool BtRecover_ShouldTryRealtekDropFw(bool isRealtek,
                                                    bool kickRecoveryUsed,
                                                    bool dropFwUsed) {
    return isRealtek && kickRecoveryUsed && !dropFwUsed;
}

enum BtColdReenumOp {
    BT_COLD_OP_NONE = 0,
    BT_COLD_OP_REPORT_CONNECT = 1,
    BT_COLD_OP_RESET_DEVICE = 2
};

struct BtColdReenumPolicy {
    static int ChooseColdReenumOp(bool inUnrecognizedTable,
                                  bool reportConnectAvailable,
                                  bool reportAlreadyTriedForPort,
                                  bool resetAvailable) {
        if (inUnrecognizedTable && reportConnectAvailable && !reportAlreadyTriedForPort) {
            return BT_COLD_OP_REPORT_CONNECT;
        }
        if (resetAvailable) {
            return BT_COLD_OP_RESET_DEVICE;
        }
        return BT_COLD_OP_NONE;
    }

    static bool ShouldSkipEp0ProbeOnUnrecognized(bool inUnrecognizedTable,
                                                 bool cachedDescValid,
                                                 bool isDirectHciOrAllowlist) {
        return inUnrecognizedTable && cachedDescValid && isDirectHciOrAllowlist;
    }
};
