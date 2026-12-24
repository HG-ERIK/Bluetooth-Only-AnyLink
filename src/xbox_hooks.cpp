#include "xbox_hooks.h"
#include "xbox_hook_policy.h"
#include "config_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)

// Estructuras XEX2 / LDR oficiales del kernel Xbox 360 (17559)
typedef struct _XEX_IMPORT_DESCRIPTOR {
    DWORD Size;
    DWORD NameTableSize;
    DWORD ModuleCount;
} XEX_IMPORT_DESCRIPTOR, *PXEX_IMPORT_DESCRIPTOR;

typedef struct _XEX_IMPORT_TABLE_ORG {
    DWORD TableSize;
    BYTE  NextImportDigest[20];
    DWORD ModuleNumber;
    DWORD Version[2];
    BYTE  Unused;
    BYTE  ModuleIndex;
    WORD  ImportCount;
    DWORD ImportStubAddr[1];
} XEX_IMPORT_TABLE_ORG, *PXEX_IMPORT_TABLE_ORG;

typedef struct _LDR_DATA_TABLE_ENTRY_MIN {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InClosureOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID NtHeadersBase;
    PVOID ImageBase;
    DWORD SizeOfNtImage;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } FullDllName;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } BaseDllName;
    DWORD Flags;
    DWORD SizeOfFullImage;
    PVOID EntryPoint;
    WORD  LoadCount;
    WORD  ModuleIndex;
    PVOID DllBaseOriginal;
    DWORD CheckSum;
    DWORD ModuleLoadFlags;
    DWORD TimeDateStamp;
    PVOID LoadedImports;
    PVOID XexHeaderBase;
} LDR_DATA_TABLE_ENTRY_MIN, *PLDR_DATA_TABLE_ENTRY_MIN;

typedef struct _XBOX_KRNL_VERSION_HS {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_HS;

extern "C" {
    NTSTATUS __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    NTSTATUS __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID Address);
    PVOID    __stdcall RtlImageXexHeaderField(PVOID XexHeaderBase, DWORD ImageField);
    BOOLEAN  __stdcall MmIsAddressValid(PVOID VirtualAddress);
    extern XBOX_KRNL_VERSION_HS* XboxKrnlVersion;
}

static void WriteJump16(u32* address, u32 destination) {
    if (destination & 0x8000) {
        address[0] = 0x3D600000 + (((destination >> 16) & 0xFFFF) + 1); // lis r11, hi+1
    } else {
        address[0] = 0x3D600000 + ((destination >> 16) & 0xFFFF);       // lis r11, hi
    }
    address[1] = 0x396B0000 + (destination & 0xFFFF);                 // addi r11, r11, lo
    address[2] = 0x7D6903A6;                                          // mtctr r11
    address[3] = 0x4E800420;                                          // bctr
}

// 6 instrucciones (24 bytes): preserva r0 en red zone (-0x118(r1), debajo del
// area de guardado GPR/FPR de __savegprlr) para no pisar r11/r12 ni r26.
static void WriteFarBranchPreserve(u32* out, u32 dest, bool linked, u32 bo, u32 bi) {
    out[0] = 0xF801FEE8u;                                                // std   r0, -0x118(r1)
    out[1] = 0x3C000000u | ((dest >> 16) & 0xFFFFu);                     // lis   r0, hi
    out[2] = 0x60000000u | (dest & 0xFFFFu);                             // ori   r0, r0, lo
    out[3] = 0x7C0903A6u;                                                // mtctr r0
    out[4] = 0xE801FEE8u;                                                // ld    r0, -0x118(r1)
    out[5] = 0x4C000420u | ((bo & 31u) << 21) | ((bi & 31u) << 16) | (linked ? 1u : 0u); // bcctr BO, BI, LK
}

static bool DecodePowerPCThunkTarget(const u32* addr, u32& outTarget, u32** outIndirectSlot);

bool HasForeignHookAt(const void* targetAddress) {
    if (!targetAddress) {
        return true;
    }
    const u32* p = reinterpret_cast<const u32*>(targetAddress);
    if (!IsMemoryAddressValid(p) || !IsMemoryAddressValid(p + 3)) {
        return true;
    }
    __try {
        // Thunk absoluto de 16 bytes (lis/ori|addi|lwz/mtctr/bctr).
        u32 prevDest = 0;
        u32* indirectSlot = NULL;
        if (DecodePowerPCThunkTarget(p, prevDest, &indirectSlot) && prevDest != 0) {
            return true;
        }
        // Rama b/bl de 4 bytes (hook clasico de plugins/Stealth Servers).
        const u32 w0 = p[0];
        if ((w0 & 0xFC000000u) == 0x48000000u) {
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

// Decodifica las 3 variantes de thunk PowerPC de 16 bytes usadas por XEX2:
//   lis r11, hi  +  (ori / addi / lwz) r11, ...  +  mtctr r11  +  bctr
static bool DecodePowerPCThunkTarget(const u32* addr, u32& outTarget, u32** outIndirectSlot) {
    outTarget = 0;
    if (outIndirectSlot) {
        *outIndirectSlot = NULL;
    }
    if (!IsMemoryAddressValid(addr) || !IsMemoryAddressValid(addr + 3)) {
        return false;
    }

    u32 w0 = addr[0];
    u32 w1 = addr[1];
    u32 w2 = addr[2];
    u32 w3 = addr[3];

    // lis rN, hi (0x3C000000 | (N<<21)) ... mtctr rN ... bctr (0x4E800420)
    // Detecta r11, r12, r0 o cualquier registro scratch usado por plugins/stealth.
    if ((w0 & 0xFC1F0000u) != 0x3C000000u || w3 != 0x4E800420u) {
        return false;
    }
    const u32 reg = (w0 >> 21) & 31u;
    if (w2 != (0x7C0903A6u | (reg << 21))) {
        return false;
    }

    u32 hi = (w0 & 0xFFFFu) << 16;
    u32 op1 = (w1 & 0xFFFF0000u);
    const u32 regPair = (reg << 21) | (reg << 16);

    if (op1 == (0x60000000u | regPair)) {
        // ori rN, rN, lo
        outTarget = hi | (w1 & 0xFFFFu);
        return true;
    }
    if (op1 == (0x38000000u | regPair)) {
        // addi rN, rN, lo (con signo)
        outTarget = hi + static_cast<int>(static_cast<short>(w1 & 0xFFFFu));
        return true;
    }
    if (op1 == (0x80000000u | regPair)) {
        // lwz rN, lo(rN) -> indirección a puntero en memoria de datos
        u32 slotAddr = hi + static_cast<int>(static_cast<short>(w1 & 0xFFFFu));
        u32* slot = reinterpret_cast<u32*>(slotAddr);
        if (IsMemoryAddressValid(slot)) {
            outTarget = *slot;
            if (outIndirectSlot) {
                *outIndirectSlot = slot;
            }
            return true;
        }
    }
    return false;
}

bool IsMemoryAddressValid(const void* address) {
    if (!address) {
        return false;
    }
    return MmIsAddressValid(const_cast<void*>(address)) != 0;
}

void* ResolveModuleExport(const char* moduleName, u32 ordinal) {
    if (!moduleName) {
        return NULL;
    }
    HANDLE hModule = NULL;
    if (XexGetModuleHandle(moduleName, &hModule) != STATUS_SUCCESS || hModule == NULL) {
        return NULL;
    }
    void* procAddr = NULL;
    if (XexGetProcedureAddress(hModule, ordinal, &procAddr) != STATUS_SUCCESS) {
        return NULL;
    }
    if (!IsMemoryAddressValid(procAddr)) {
        return NULL;
    }
    return procAddr;
}

extern "C" __declspec(naked) void AnyLink_PowerPC_Icbi(void* /*addr*/) {
    __emit(0x7C001FAC); // icbi 0, r3
    __emit(0x4E800020); // blr
}

void FlushPowerPCCache(void* address, u32 size) {
    if (!address || size == 0) {
        return;
    }
    const u32 start = reinterpret_cast<u32>(address) & ~127u;
    const u32 end   = reinterpret_cast<u32>(address) + size;
    for (u32 addr = start; addr < end; addr += 128u) {
        __dcbst(0, reinterpret_cast<void*>(addr));
    }
    __sync();
    typedef void (*IcbiFn)(void*);
    IcbiFn volatile pIcbi = AnyLink_PowerPC_Icbi;
    for (u32 addr = start; addr < end; addr += 128u) {
        pIcbi(reinterpret_cast<void*>(addr));
    }
    __sync();
    __emit(0x4C00012C); // isync
}

// 1 = variante RGH/JTAG: aplica UsbdSecPatch si el kernel no lo trae.
// 0 = variante ABadAvatar/XeUnshackle: NO toca nada; usa el del sistema.
#ifndef ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_INCLUDE_USBDSEC 1
#endif

static u32* g_usbdAuthAddr = NULL;
static u32  g_usbdAuthOrig[2] = { 0u, 0u };
static bool g_usbdAuthPatchedByUs = false;

// XInputCapsPatch (dispew): dos ediciones en RAM del relleno de capabilities
// de clase 2 (build 17559), con verificacion de opcode original.
static u32* g_xicapsBailAddr = NULL;
static u32  g_xicapsBailOrig = 0u;
static bool g_xicapsBailPatchedByUs = false;
static u32* g_xicapsFlagsAddr = NULL;
static u32  g_xicapsFlagsOrig = 0u;
static bool g_xicapsFlagsPatchedByUs = false;

static volatile LONG g_usbdSecActive = 0;

bool UsbdSec_IsActive() {
    return g_usbdSecActive != 0;
}

void UsbdSec_EnsurePatch(bool mayPatch) {
    __try {
        bool authActive = false;

        void* auth = ResolveModuleExport("xboxkrnl.exe", 745u); // UsbdIsDeviceAuthenticated
        if (auth && IsMemoryAddressValid(auth)) {
            u32* p = reinterpret_cast<u32*>(auth);
            if (IsMemoryAddressValid(p) && IsMemoryAddressValid(p + 1)) {
                if (p[0] == 0x38600001u && p[1] == 0x4E800020u) {
                    authActive = true;
                    LogInfo("[USBD] UsbdIsDeviceAuthenticated ya parcheado (canonico); se usa tal cual.");
                } else if (HasForeignHookAt(auth)) {
                    authActive = true;
                    LogInfo("[USBD] UsbdIsDeviceAuthenticated con hook ajeno (no canonico); no se toca (fail-closed).");
                } else if (mayPatch) {
#if ANYLINK_INCLUDE_USBDSEC
                    if (!g_usbdAuthPatchedByUs) {
                        g_usbdAuthAddr = p;
                        g_usbdAuthOrig[0] = p[0];
                        g_usbdAuthOrig[1] = p[1];
                        g_usbdAuthPatchedByUs = true;
                    }
                    p[0] = 0x38600001u; // li r3, 1
                    p[1] = 0x4E800020u; // blr
                    FlushPowerPCCache(p, 8u);
                    authActive = true;
                    LogInfo("[USBD] UsbdSecPatch applied by AnyLink (RGH/JTAG, reversible).");
#else
                    LogInfo("[USBD] No system or embedded UsbdSecPatch; skipped.");
#endif
                }
            }
        } else {
            LogInfo("[USBD] UsbdIsDeviceAuthenticated not resolved; skipping UsbdSecPatch.");
        }

        // NOTA: se elimino el parche de WgcAddDevice en direccion fija 0x800F98E0.
        // Esa escritura a direccion hardcodeada causaba E71/corrupcion en kernels
        // parcheados (J-Runner/XeUnshackle) y en builds distintas de la esperada.
        // Las capabilities de mandos XInput de clase 2 se corrigen aparte con
        // XInputCaps_EnsurePatch() (verificando el opcode original).
        g_usbdSecActive = authActive;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[USBD] Exception applying UsbdSecPatch: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
}

void UsbdSec_RestorePatch() {
    __try {
        if (g_usbdAuthPatchedByUs && g_usbdAuthAddr &&
            IsMemoryAddressValid(g_usbdAuthAddr) && IsMemoryAddressValid(g_usbdAuthAddr + 1)) {
            g_usbdAuthAddr[0] = g_usbdAuthOrig[0];
            g_usbdAuthAddr[1] = g_usbdAuthOrig[1];
            FlushPowerPCCache(g_usbdAuthAddr, 8u);
            g_usbdAuthPatchedByUs = false;
            LogInfo("[USBD] UsbdSecPatch restored on shutdown.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool XInputCaps_EnsurePatch() {
    __try {
        const WORD build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion))
            ? XboxKrnlVersion->Build : 0u;
        if (build != 17559u) {
            LogInfo("[XICAPS] Build %u != 17559; XInputCapsPatch omitido (solo 17559).",
                    static_cast<unsigned>(build));
            return false;
        }

        // Sitios del "class-2 capabilities filler" (0x800F9F68) en kernel 17559.
        // Se verifica SIEMPRE el opcode original antes de escribir (fail-closed).
        const u32 kBailAddr  = 0x800F9F98u;  // beq 0x800FA074 -> nop
        const u32 kFlagsAddr = 0x800F9FC8u;  // lbz r11,0xA2(r10) -> li r11,0x0E

        u32* pBail = reinterpret_cast<u32*>(kBailAddr);
        if (IsMemoryAddressValid(pBail)) {
            const u32 op = *pBail;
            if (op == 0x418200DCu) {
                if (!g_xicapsBailPatchedByUs) {
                    g_xicapsBailAddr = pBail;
                    g_xicapsBailOrig = op;
                    g_xicapsBailPatchedByUs = true;
                }
                *pBail = 0x60000000u; // nop
                FlushPowerPCCache(pBail, 4u);
                LogInfo("[XICAPS] Caps filler: beq -> nop (clase 2 reportara GAMEPAD).");
            } else if (op == 0x60000000u) {
                LogInfo("[XICAPS] Caps filler ya en nop; sin cambios.");
            } else {
                LogInfo("[XICAPS] Opcode inesperado en 0x800F9F98 (0x%08X); omitido (fail-closed).",
                        static_cast<unsigned>(op));
            }
        }

        u32* pFlags = reinterpret_cast<u32*>(kFlagsAddr);
        if (IsMemoryAddressValid(pFlags)) {
            const u32 op = *pFlags;
            if (op == 0x896A00A2u) {
                if (!g_xicapsFlagsPatchedByUs) {
                    g_xicapsFlagsAddr = pFlags;
                    g_xicapsFlagsOrig = op;
                    g_xicapsFlagsPatchedByUs = true;
                }
                *pFlags = 0x3960000Eu; // li r11, 0x0E (Flags WIRELESS|VOICE|PMD)
                FlushPowerPCCache(pFlags, 4u);
                LogInfo("[XICAPS] Caps Flags -> 0x000E aplicado.");
            } else if (op == 0x3960000Eu) {
                LogInfo("[XICAPS] Caps Flags ya en 0x000E; sin cambios.");
            } else {
                LogInfo("[XICAPS] Opcode inesperado en 0x800F9FC8 (0x%08X); omitido (fail-closed).",
                        static_cast<unsigned>(op));
            }
        }
        return g_xicapsBailPatchedByUs || g_xicapsFlagsPatchedByUs;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[XICAPS] Exception: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void XInputCaps_RestorePatch() {
    __try {
        if (g_xicapsBailPatchedByUs && g_xicapsBailAddr && IsMemoryAddressValid(g_xicapsBailAddr)) {
            *g_xicapsBailAddr = g_xicapsBailOrig;
            FlushPowerPCCache(g_xicapsBailAddr, 4u);
            g_xicapsBailPatchedByUs = false;
            LogInfo("[XICAPS] Caps filler restaurado.");
        }
        if (g_xicapsFlagsPatchedByUs && g_xicapsFlagsAddr && IsMemoryAddressValid(g_xicapsFlagsAddr)) {
            *g_xicapsFlagsAddr = g_xicapsFlagsOrig;
            FlushPowerPCCache(g_xicapsFlagsAddr, 4u);
            g_xicapsFlagsPatchedByUs = false;
            LogInfo("[XICAPS] Caps Flags restaurado.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool InstallChainedTrampoline(
    void* targetAddress,
    void* detourFunction,
    void* execStubBuffer,
    u32 execStubWordCapacity,
    TrampolineHookRecord& outRecord
) {
    memset(&outRecord, 0, sizeof(outRecord));
    if (!targetAddress || !detourFunction || !execStubBuffer || execStubWordCapacity < 24) {
        return false;
    }

    u32* target = reinterpret_cast<u32*>(targetAddress);
    u32* stub   = reinterpret_cast<u32*>(execStubBuffer);

    if (!IsMemoryAddressValid(target) || !IsMemoryAddressValid(target + 3) ||
        !IsMemoryAddressValid(stub)   || !IsMemoryAddressValid(stub + execStubWordCapacity - 1)) {
        LogError("Trampoline abortado: dirección target=0x%08X o stub=0x%08X inválida.",
                 reinterpret_cast<u32>(target), reinterpret_cast<u32>(stub));
        return false;
    }

    __try {
        // Si algún Stealth Server u otro plugin ya colocó un salto de 16 bytes, encadenar limpiamente
        u32 prevDest = 0;
        u32* indSlot = NULL;
        if (DecodePowerPCThunkTarget(target, prevDest, &indSlot) && prevDest != 0) {
            WriteJump16(stub, prevDest);
            FlushPowerPCCache(stub, 16);

            outRecord.targetAddress = target;
            outRecord.execStubAddress = stub;
            for (int i = 0; i < 4; ++i) {
                outRecord.originalBytes[i] = target[i];
            }

            WriteJump16(target, reinterpret_cast<u32>(detourFunction));
            FlushPowerPCCache(target, 16);

            outRecord.active = true;
            LogInfo("Trampoline encadenado instalado sobre detour previo en 0x%08X -> prev=0x%08X.",
                    reinterpret_cast<u32>(target), static_cast<unsigned>(prevDest));
            return true;
        }

        // Si hay una rama b/bl de 4 bytes de otro plugin, NO se encadena: su
        // trampolin regresa a target+4, que quedaria dentro de nuestro salto de
        // 16 bytes (basura) -> cuelgue/crash. Fail-closed: no se instala.
        if ((target[0] & 0xFC000000u) == 0x48000000u) {
            LogError("Trampoline abortado en 0x%08X: hook ajeno de 4 bytes; no se encadena (fail-closed).",
                     reinterpret_cast<u32>(target));
            return false;
        }

        // Inspeccionar los 4 opcodes originales antes de modificar target (con relocalizacion b/bl/bc)
        u32 outIdx = 0;
        for (int i = 0; i < 4; ++i) {
            u32 insn = target[i];
            if (insn == 0 || insn == 0xFFFFFFFFu) {
                LogError("Trampoline abortado en 0x%08X: opcode inválido (%08X).",
                         reinterpret_cast<u32>(target), static_cast<unsigned>(insn));
                return false;
            }
            // Abortar si hay bctr/blr en las primeras 4 instrucciones
            if (insn == 0x4E800420u || insn == 0x4E800020u) {
                LogError("Trampoline abortado en 0x%08X: retorno/bctr en prólogo (%08X).",
                         reinterpret_cast<u32>(target), static_cast<unsigned>(insn));
                return false;
            }

            if ((insn & 0xFC000000u) == 0x40000000u) {
                // bc condicional (14-bit)
                if (insn & 2u) {
                    if (outIdx + 1u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    stub[outIdx++] = insn;
                } else {
                    if (outIdx + 6u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    const int rel = (static_cast<int>((insn & 0xFFFCu) << 16)) >> 16;
                    const u32 absDest = reinterpret_cast<u32>(&target[i]) + rel;
                    const u32 bo = (insn >> 21) & 31u;
                    const u32 bi = (insn >> 16) & 31u;
                    const bool lk = (insn & 1u) != 0;
                    const u32 targetBase = reinterpret_cast<u32>(target);
                    if ((bo & 4u) == 0u || (absDest >= targetBase && absDest < targetBase + 16u)) {
                        LogError("Trampoline abortado en 0x%08X: bc incompatible en prologo (%08X -> 0x%08X).",
                                 targetBase, static_cast<unsigned>(insn), absDest);
                        return false;
                    }
                    WriteFarBranchPreserve(&stub[outIdx], absDest, lk, bo, bi);
                    outIdx += 6u;
                }
            } else if ((insn & 0xFC000000u) == 0x48000000u) {
                // b / bl (24-bit)
                if (insn & 2u) {
                    if (outIdx + 1u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    stub[outIdx++] = insn;
                } else {
                    if (outIdx + 6u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    const int rel = (static_cast<int>((insn & 0x03FFFFFCu) << 6)) >> 6;
                    const u32 absDest = reinterpret_cast<u32>(&target[i]) + rel;
                    const u32 targetBase = reinterpret_cast<u32>(target);
                    if (absDest >= targetBase && absDest < targetBase + 16u) {
                        LogError("Trampoline abortado en 0x%08X: rama interna en prologo (%08X -> 0x%08X).",
                                 targetBase, static_cast<unsigned>(insn), absDest);
                        return false;
                    }
                    const bool lk = (insn & 1u) != 0;
                    WriteFarBranchPreserve(&stub[outIdx], absDest, lk, 20u, 0u);
                    outIdx += 6u;
                }
            } else {
                if (outIdx + 1u > execStubWordCapacity - 6u) {
                    return false;
                }
                stub[outIdx++] = insn;
            }
        }

        if (outIdx + 6u > execStubWordCapacity) {
            return false;
        }

        WriteFarBranchPreserve(&stub[outIdx], reinterpret_cast<u32>(target) + 16u, false, 20u, 0u);
        outIdx += 6u;
        FlushPowerPCCache(stub, outIdx * sizeof(u32));

        outRecord.targetAddress = target;
        outRecord.execStubAddress = stub;
        for (int i = 0; i < 4; ++i) {
            outRecord.originalBytes[i] = target[i];
        }

        WriteJump16(target, reinterpret_cast<u32>(detourFunction));
        FlushPowerPCCache(target, 16);

        outRecord.active = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepción controlada al instalar trampoline en 0x%08X: 0x%08X",
                 reinterpret_cast<u32>(target), static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void RestoreChainedTrampoline(TrampolineHookRecord& record) {
    if (!record.active || !IsMemoryAddressValid(record.targetAddress) ||
        !IsMemoryAddressValid(record.targetAddress + 3)) {
        record.active = false;
        return;
    }
    __try {
        for (int i = 0; i < 4; ++i) {
            record.targetAddress[i] = record.originalBytes[i];
        }
        FlushPowerPCCache(record.targetAddress, 16);
        record.active = false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        record.active = false;
    }
}
