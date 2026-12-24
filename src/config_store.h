#pragma once

#include "bt_chipset_db.h"

static const int kMaxSavedBtDevices = 16;

enum BtDeviceKind {
    BT_KIND_UNKNOWN  = 0,
    BT_KIND_AUDIO    = 1,
    BT_KIND_GAMEPAD  = 2,
    BT_KIND_KEYBOARD = 3,
    BT_KIND_MOUSE    = 4
};

struct SavedBtDevice {
    char macStr[18];
    char name[64];
    u32  classOfDevice;
    u8   kind;          // BtDeviceKind
    bool hasLinkKey;
    u8   linkKey[16];
    bool hasBleBond;
    u8   bleBond[26];   // see BleHogp_SetBond
};

// Every setting is one byte, see kSettings in config_store.cpp.
struct AnyLinkConfig {
    u8 volume;            // 0..100
    u8 muted;
    u8 vibration;         // 0..100
    u8 autoReconnect;     // page the saved headphones
    u8 btAudio;
    u8 ble;               // Bluetooth LE controllers
    u8 hqAudio;
    u8 lowLatency;
    u8 bootGuardSec;      // no Bluetooth work this long after a cold boot, 0 = off
    u8 usbPads;           // claim wired controllers the console does not know
    u8 safeMode;          // no kernel hooks: no controllers in games, no sound
    u8 lastCtrl;          // USB port the dongle was last seen on, 255 = unknown
    u8 lastPort;
    char lastAudioMac[18];
    int savedDeviceCount;
    SavedBtDevice savedDevices[kMaxSavedBtDevices];
};

u8   ClassifyBtDeviceKind(u32 classOfDevice);
u8   SavedDeviceKind(const SavedBtDevice& device);
bool ParseBtMacString(const char* macStr, u8 outBdAddr[6]);

// Finds <drive>:\Apps\AnyLink 360, starting with the drive the plugin was
// loaded from, and creates it when missing. Never touches the NAND.
bool ResolveAppsDir(void* pluginModule, char* outDir, int outDirSize);

// boot.lock exists only while starting; finding one means the last boot hung.
bool BootLockExists(const char* appsDir);
bool CreateBootLock(const char* appsDir);
void RemoveBootLock(const char* appsDir);

void LoadAnyLinkConfig(const char* appsDir, AnyLinkConfig& outConfig);
bool SaveAnyLinkConfig(const char* appsDir, const AnyLinkConfig& config);
