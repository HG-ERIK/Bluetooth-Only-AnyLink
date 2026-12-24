#pragma once

#include "bt_chipset_db.h"

enum BtChipsetFamilyId {
    BTCHIP_GENERIC = 0,
    BTCHIP_CSR,
    BTCHIP_ACTIONS,
    BTCHIP_BARROT,
    BTCHIP_REALTEK,
    BTCHIP_BROADCOM,
    BTCHIP_INTEL,
    BTCHIP_MEDIATEK
};

enum BtChipsetFwState {
    BTC_FW_NOT_ATTEMPTED = 0,
    BTC_FW_NOT_NEEDED    = 1,
    BTC_FW_LOADED        = 2,
    BTC_FW_MISSING       = 3,
    BTC_FW_FAILED        = 4
};

struct BtChipsetContext {
    u16  vendorId;
    u16  productId;
    u8   hciVersion;
    u8   lmpVersion;
    u16  hciRevision;
    u16  manufacturerId;
    u16  lmpSubversion;

    u8   postHciVersion;
    u8   postLmpVersion;
    u16  postHciRevision;
    u16  postManufacturerId;
    u16  postLmpSubversion;

    u32  quirks;
    const char* appsDir;

    u8   familyId;
    char familyName[24];

    u8   firmwareState;
    bool firmwareRequired;
    char firmwareFile[64];
    char firmwareConfigFile[64];
    char reason[96];

    bool (*sendHciCmdWait)(void* user, u16 opcode, const u8* params, u8 paramLen,
                           u8* outEvt, u16 outCap, u16* outLen, u32 timeoutMs);
    bool (*sendHciBulkOut)(void* user, u16 opcode, const u8* params, u8 paramLen);
    bool (*sendHciCmdWaitVendor)(void* user, u16 opcode, const u8* params, u8 paramLen,
                                 u8 expectedEvt, u8 expectedSubOp,
                                 u8* outEvt, u16 outCap, u16* outLen, u32 timeoutMs);
    void (*delayMs)(void* user, u32 ms);
    void* user;
};

struct BtChipsetOps {
    const char* name;
    bool (*match)(const BtChipsetContext* ctx);
    void (*apply_quirks)(BtChipsetContext* ctx);
    bool (*load_firmware)(BtChipsetContext* ctx);
    bool (*post_reset)(BtChipsetContext* ctx);
};

extern const BtChipsetOps kBtChipsetRealtek;
extern const BtChipsetOps kBtChipsetGenericQuirks;

const BtChipsetOps* BtChipset_Select(const BtChipsetContext* ctx);

bool BtChipset_VerifyPostReset(BtChipsetContext* ctx);

bool BtChipset_SendHciWait(BtChipsetContext* ctx, u16 opcode, const u8* params, u8 plen,
                           u8* evt, u16 evtCap, u16* evtLen, u32 timeoutMs);
u16  BtChipset_Le16(const u8* p);
u32  BtChipset_Le32(const u8* p);
