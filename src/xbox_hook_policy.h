#pragma once

struct XboxIatHookPolicy {
    static bool IsIndirectThunk(const void* indirectSlot) {
        return indirectSlot != 0;
    }
    static bool ShouldPatchIndirectSlot(bool isIndirect, bool alreadyPatched) {
        return isIndirect && !alreadyPatched;
    }
    static bool ShouldPatchThunk(bool isIndirect, bool alreadyPatched) {
        return !isIndirect && !alreadyPatched;
    }
};
