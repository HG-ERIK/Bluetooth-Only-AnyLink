#pragma once

#include <xtl.h>

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

enum BtQuirkFlags {
    BT_QUIRK_CSR_CLONE    = 1 << 0,
    BT_QUIRK_SMALL_BUFFER = 1 << 1, // reports larger buffers than it has
    BT_QUIRK_SLOW         = 1 << 2,
    BT_QUIRK_REALTEK      = 1 << 3  // needs its firmware after every power-up
};

enum BtFirmwareState {
    BT_FW_NOT_ATTEMPTED = 0,
    BT_FW_NOT_NEEDED,
    BT_FW_LOADED,
    BT_FW_MISSING,
    BT_FW_FAILED
};

struct BtVersion {
    u8  hci;
    u8  lmp;
    u16 hciRevision;
    u16 manufacturer;
    u16 lmpSubversion;
};

// Sends one HCI command and waits for its Command Complete event.
typedef bool (*BtSendCommand)(u16 opcode, const u8* params, u8 paramLen, u8* evt, u16& evtLen, DWORD timeoutMs);

const char* BtChipset_KnownName(u16 vid, u16 pid); // NULL when the dongle is not in the list
u32  BtChipset_Quirks(u16 vid, u16 pid, u16 manufacturer);
bool BtChipset_ReadVersion(BtSendCommand send, BtVersion& out);
bool BtChipset_HasFirmware(const BtVersion& v); // the dongle already runs a loaded firmware

// Loads <folder>\<file> and restarts the dongle. Fills v, the file name and, on failure, the reason.
BtFirmwareState BtChipset_LoadFirmware(const char* folder, BtSendCommand send, BtVersion& v, char file[64], char reason[96]);
