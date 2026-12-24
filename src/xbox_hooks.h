#pragma once

#include <xtl.h>
#include <ppcintrinsics.h>

#include "bt_chipset_db.h"

struct IatHookRecord {
    u32* iatSlot;
    u32  originalIatValue;
    bool hasIatSlot;

    u32* thunkAddress;
    u32  originalThunkBytes[4];
    bool hasThunkPatch;

    u32  originalTarget;
    u32  detourTarget;
    u32  ordinal;
    bool active;
};

struct TrampolineHookRecord {
    u32* targetAddress;
    u32* execStubAddress;
    u32  originalBytes[4];
    bool active;
};

bool IsMemoryAddressValid(const void* address);
void* ResolveModuleExport(const char* moduleName, u32 ordinal);

void UsbdSec_EnsurePatch(bool mayPatch);
bool UsbdSec_IsActive();
void UsbdSec_RestorePatch();

bool XInputCaps_EnsurePatch();
void XInputCaps_RestorePatch();

void FlushPowerPCCache(void* address, u32 size);

bool HasForeignHookAt(const void* targetAddress);

bool InstallChainedTrampoline(void* targetAddress, void* detourFunction, void* execStubBuffer, u32 execStubWordCapacity,
                              TrampolineHookRecord& outRecord);

void RestoreChainedTrampoline(TrampolineHookRecord& record);
