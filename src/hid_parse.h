#pragma once

#include "bt_chipset_db.h"

enum HidKind {
    HID_KIND_NONE     = 0,
    HID_KIND_GAMEPAD  = 1,
    HID_KIND_KEYBOARD = 2,
    HID_KIND_MOUSE    = 3,
    HID_KIND_OTHER    = 4,
    HID_KIND_MULTI    = 5
};

enum HidFieldFlags {
    HID_FIELD_CONSTANT = 1 << 0,
    HID_FIELD_VARIABLE = 1 << 1,
    HID_FIELD_RELATIVE = 1 << 2,
    HID_FIELD_ARRAY    = 1 << 3
};

enum HidFamily {
    HID_FAMILY_GENERIC     = 0,
    HID_FAMILY_PS3         = 1,
    HID_FAMILY_PS4         = 2,
    HID_FAMILY_SWITCH_PRO  = 3,
    HID_FAMILY_GAMECUBE    = 4,
    HID_FAMILY_PS5         = 5,
    HID_FAMILY_XINPUT      = 6,
    HID_FAMILY_XBOX_GIP    = 7,
    HID_FAMILY_XBOX_BT     = 8,
    HID_FAMILY_XBOX_XID    = 9,
    HID_FAMILY_WII_REMOTE  = 10,
    HID_FAMILY_FLYDIGI     = 11,
    HID_FAMILY_STEAM       = 12,
    HID_FAMILY_COUNT       = 13
};

static const u16 HID_PAD_GUIDE_BIT = 0x0400u;
static const u32 HID_RAW_HOME_BIT = 1u << 14;

enum HidBrand {
    HID_BRAND_UNKNOWN   = 0,
    HID_BRAND_SONY,
    HID_BRAND_MICROSOFT,
    HID_BRAND_NINTENDO,
    HID_BRAND_8BITDO,
    HID_BRAND_GAMESIR,
    HID_BRAND_IPEGA,
    HID_BRAND_HORI,
    HID_BRAND_POWERA,
    HID_BRAND_PDP,
    HID_BRAND_MADCATZ,
    HID_BRAND_BROOK,
    HID_BRAND_LOGITECH,
    HID_BRAND_VALVE,
    HID_BRAND_GENERIC
};

enum HidModel {
    HID_MODEL_UNKNOWN = 0,
    HID_MODEL_PS3_DS3,
    HID_MODEL_PS4_DS4,
    HID_MODEL_PS5_DUALSENSE,
    HID_MODEL_PS_CLASSIC,
    HID_MODEL_XBOX360_WIRED,
    HID_MODEL_XBOX360_WIRELESS,
    HID_MODEL_XBOX_CLASSIC,
    HID_MODEL_XBOX_ONE,
    HID_MODEL_XBOX_SERIES,
    HID_MODEL_SWITCH_PRO,
    HID_MODEL_JOYCON,
    HID_MODEL_GAMECUBE,
    HID_MODEL_WII_REMOTE,
    HID_MODEL_WII_CLASSIC,
    HID_MODEL_WIIU_PRO,
    HID_MODEL_PS2_ADAPTER,
    HID_MODEL_DIRECTINPUT,
    HID_MODEL_ANDROID,
    HID_MODEL_STEAM_CONTROLLER,
    HID_MODEL_GENERIC
};

enum HidProtocol {
    HID_PROTO_GENERIC = 0,
    HID_PROTO_PS3,
    HID_PROTO_PS4,
    HID_PROTO_PS5,
    HID_PROTO_SWITCH,
    HID_PROTO_DIRECTINPUT,
    HID_PROTO_ANDROID,
    HID_PROTO_XINPUT,
    HID_PROTO_GIP
};

struct HidProfile {
    u8 brand;
    u8 model;
    u8 protocol;
    u8 family;
    const char* brandName;
    const char* modelName;
    const char* protocolName;
};

static const int HID_MAX_FIELDS = 160;
static const int HID_MAX_REPORT_BYTES = 64;

struct HidField {
    u8   reportId;
    u8   reportType;
    u16  bitOffset;
    u8   bitSize;
    u8   flags;
    u8   hasRange;
    u16  usagePage;
    u16  usage;
    u16  usageMin;
    u16  usageMax;
    u8   count;
    int  logicalMin;
    int  logicalMax;
};

struct HidDeviceInfo {
    u8   kind;
    u8   hasReportIds;
    u8   fieldCount;
    u8   family;
    u8   brand;
    u8   model;
    u8   protocol;
    u8   buttonCount;
    u8   hasSimTriggers;
    u8   hasConsumerNav;
    u16  vid;
    u16  pid;
    u16  inputMaxBits;
    u16  outputMaxBits;
    u16  featureMaxBits;
    HidField fields[HID_MAX_FIELDS];
};

struct HidPadState {
    u16  buttons;
    u32  rawButtons;
    u8   leftTrigger;
    u8   rightTrigger;
    short leftX;
    short leftY;
    short rightX;
    short rightY;
    u8   hat;
    u8   battery;
    u8   valid;
};

u32 Hid_RawWithDpad(const HidPadState& pad);

struct HidKeyboardState {
    u16  modifiers;
    u8   keys[6];
    u8   keyCount;
    u8   lastKey;
    u8   valid;
};

struct HidMouseState {
    u16  buttons;
    short deltaX;
    short deltaY;
    short wheel;
    u8   valid;
};

bool Hid_ParseReportDescriptor(const u8* desc, u16 len, HidDeviceInfo& out);

bool Hid_DecodeGamepad(const HidDeviceInfo& info, const u8* report, u16 len,
                       HidPadState& pad);
bool Hid_DecodeXiaomiBt(const u8* report, u16 len, HidPadState& pad);

bool DecodeXboxBt(const u8* data, u16 dataLen, HidPadState& pad);
bool DecodeFlydigiBle(const u8* report, u16 len, HidPadState& pad);

struct SteamBleState {
    u8    expectedSeg;
    u8    buf[144];
    u8    buttons[3];
    u8    trigL;
    u8    trigR;
    short lx, ly, rx, ry;
};
bool SteamBle_HandleReport(SteamBleState& st, const u8* report, u16 len, HidPadState& pad);
u8 Hid_HatBase(const HidDeviceInfo& info);

const char* Hid_KindName(u8 kind);

bool Hid_LookupProfile(u16 vid, u16 pid, HidProfile& out);
bool Hid_IsKnownGipController(u16 vid, u16 pid);

bool Hid_IsXbox360HidPad(u16 vid, u16 pid);

bool Hid_UsesPs3OutputProtocol(u16 vid, u16 pid, u8 family);

const char* Hid_FamilyName(u8 family);
const char* Hid_BrandName(u8 brand);
const char* Hid_ModelName(u8 model);
const char* Hid_ProtocolName(u8 protocol);
bool Hid_FamilyNeedsUsbHandshake(u8 family);

u8 Hid_ExtractKnownBattery(u16 vid, u16 pid, const HidDeviceInfo& info,
                           const u8* report, u16 len);
