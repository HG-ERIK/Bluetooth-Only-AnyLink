#pragma once

#include <xtl.h>
#include <ppcintrinsics.h>

#include "bt_chipset_db.h"


struct TrampolineHookRecord {
    u32* targetAddress;
    u32* execStubAddress;
    u32  originalBytes[4];
    bool active;
};

WORD KernelBuild();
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
