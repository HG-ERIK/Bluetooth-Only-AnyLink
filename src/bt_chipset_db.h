#pragma once

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

enum BtQuirkFlags {
    BT_QUIRK_NONE                   = 0,
    BT_QUIRK_CSR_FAKE_CLONE         = 1 << 0,
    BT_QUIRK_NEEDS_FIRMWARE_UPLOAD  = 1 << 1,
    BT_QUIRK_FIXUP_BUFFER_SIZE      = 1 << 2,
    BT_QUIRK_NO_SUSPEND             = 1 << 3,
    BT_QUIRK_HCI_CMD_BULK_OUT       = 1 << 4,
    BT_QUIRK_HCI_CMD_VENDOR_REQ     = 1 << 5,
    BT_QUIRK_SLOW_CMD               = 1 << 6,
    BT_QUIRK_NO_SET_INTERFACE       = 1 << 7,
    BT_QUIRK_STANDARD_INQUIRY       = 1 << 8,
    BT_QUIRK_ACTIONS_ATS2851        = 1 << 9,
    BT_QUIRK_BARROT_CLONE           = 1 << 10,
    BT_QUIRK_DISABLE_BLE            = 1 << 11
};

enum BtChipsetFamily {
    CHIPSET_UNKNOWN_GENERIC = 0,
    CHIPSET_CSR,
    CHIPSET_REALTEK,
    CHIPSET_BROADCOM,
    CHIPSET_INTEL,
    CHIPSET_BARROT
};

struct BtAdapterProfile {
    u16 vendorId;
    u16 productId;
    BtChipsetFamily family;
    const char* name;
    u32 quirks;
    const char* firmwareFilename;
};

BtAdapterProfile ResolveBtAdapterProfile(u16 vendorId, u16 productId);
bool IsKnownBtAdapter(u16 vendorId, u16 productId);
const char* BtChipsetFamilyToString(BtChipsetFamily family);
