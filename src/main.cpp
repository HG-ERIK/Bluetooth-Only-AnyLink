#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "anylink_time.h"
#include "anylink_ipc.h"
#include "audio_capture.h"
#include "ble_hogp.h"
#include "bt_audio_reconnect_policy.h"
#include "bt_hid.h"
#include "bt_stack.h"
#include "config_store.h"
#include "logger.h"
#include "usb_bt_driver.h"
#include "usb_hid.h"
#include "xbox_hooks.h"
#include "xinput_virtual.h"

#if ANYLINK_INCLUDE_USBDSEC
#define BUILD_VARIANT "RGH/JTAG"
#else
#define BUILD_VARIANT "XeUnshackle"
#endif

extern "C" {
    VOID __cdecl XapiThreadStartup(VOID (__cdecl* start)(VOID*), VOID* context);
    DWORD __stdcall ExCreateThread(PHANDLE handle, DWORD stackSize, LPDWORD threadId, PVOID startup,
                                   LPTHREAD_START_ROUTINE start, LPVOID parameter, DWORD flags);
}

namespace {
const DWORD kTitleAurora = 0xF5D10000u;
const DWORD kTitleXbox1Emulator = 0xFFFE07D2u;
const DWORD kSaveDelayMs = 800u;
const u32   kCodHeadphones = 0x240404u;
const u32   kCodGamepad = 0x002508u;

volatile LONG g_running = 1;
volatile LONG g_ready = 0;           // the exports may be used
volatile LONG g_saveRequestedMs = 0; // 0 = nothing to save
volatile LONG g_audioDisconnectedByUser = 0;
volatile LONG g_restartAutoConnect = 0;
volatile LONG g_captureResumeMs = 0;

char             g_appsDir[260] = "";
CRITICAL_SECTION g_cfgLock;
AnyLinkConfig    g_cfg;
AudioCapture     g_audio;
UsbBtDriver      g_bt;
bool             g_safeMode = false;

struct ConfigLock {
    ConfigLock()  { EnterCriticalSection(&g_cfgLock); }
    ~ConfigLock() { LeaveCriticalSection(&g_cfgLock); }
};

DWORD NonZero(DWORD ms) { return ms ? ms : 1u; }
bool  Reached(DWORD now, DWORD when) { return static_cast<LONG>(now - when) >= 0; }

void RequestSave() {
    g_saveRequestedMs = static_cast<LONG>(NonZero(AnyLink_NowMs()));
}

void SaveNow() {
    AnyLinkConfig copy;
    {
        ConfigLock lock;
        copy = g_cfg;
    }
    SaveAnyLinkConfig(g_appsDir, copy);
}

void FormatMac(const u8 a[6], char out[18]) {
    _snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
    out[17] = '\0';
}

void CopyText(char* out, size_t size, const char* text) {
    _snprintf(out, size - 1, "%s", text);
    out[size - 1] = '\0';
}

// The functions below ending in Locked need g_cfgLock.
SavedBtDevice* FindSavedLocked(const char* mac) {
    for (int i = 0; i < g_cfg.savedDeviceCount; ++i) {
        if (_stricmp(g_cfg.savedDevices[i].macStr, mac) == 0) return &g_cfg.savedDevices[i];
    }
    return NULL;
}

// Adds or updates a device and moves it to the front of the list; when the
// list is full the device unused for the longest time is dropped.
SavedBtDevice& RememberDeviceLocked(const char* mac, const char* name, u32 cod) {
    SavedBtDevice entry;
    memset(&entry, 0, sizeof(entry));
    SavedBtDevice* found = FindSavedLocked(mac);
    if (found) {
        entry = *found;
    } else {
        if (g_cfg.savedDeviceCount < kMaxSavedBtDevices) ++g_cfg.savedDeviceCount;
        found = &g_cfg.savedDevices[g_cfg.savedDeviceCount - 1];
        CopyText(entry.macStr, sizeof(entry.macStr), mac);
        CopyText(entry.name, sizeof(entry.name), mac);
    }
    memmove(&g_cfg.savedDevices[1], &g_cfg.savedDevices[0], (found - g_cfg.savedDevices) * sizeof(SavedBtDevice));
    if (name && name[0]) CopyText(entry.name, sizeof(entry.name), name);
    if (cod) {
        entry.classOfDevice = cod;
        const u8 kind = ClassifyBtDeviceKind(cod);
        if (kind != BT_KIND_UNKNOWN) entry.kind = kind;
    }
    g_cfg.savedDevices[0] = entry;
    return g_cfg.savedDevices[0];
}

DWORD CurrentTitle() {
    typedef DWORD (*XamGetCurrentTitleId_t)();
    static XamGetCurrentTitleId_t s_get = NULL;
    if (!s_get) s_get = reinterpret_cast<XamGetCurrentTitleId_t>(ResolveModuleExport("xam.xex", 463));
    return s_get ? s_get() : 0;
}

bool SafeModeButtonsHeld() {
    typedef DWORD (*XamInputGetState_t)(DWORD user, DWORD flags, XINPUT_STATE* state);
    XamInputGetState_t get = reinterpret_cast<XamInputGetState_t>(ResolveModuleExport("xam.xex", 401));
    const WORD combo = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;
    for (DWORD user = 0; get && user < 4; ++user) {
        XINPUT_STATE state;
        memset(&state, 0, sizeof(state));
        if (get(user, 0, &state) == ERROR_SUCCESS && (state.Gamepad.wButtons & combo) == combo) return true;
    }
    return false;
}

// Loads config.ini and hands every setting to its module.
void ApplyConfig() {
    AnyLinkConfig cfg;
    LoadAnyLinkConfig(g_appsDir, cfg);
    {
        ConfigLock lock;
        g_cfg = cfg;
    }
    g_audio.SetVolumeAndMute(cfg.volume, cfg.muted != 0);
    Xv_SetVibrationScale(cfg.vibration);
    HidUsb_SetEnabled(cfg.usbPads != 0);
    g_bt.SetAppsDir(g_appsDir);
    g_bt.SetBleEnabled(cfg.ble != 0);
    g_bt.SetAudioQuality(cfg.hqAudio);
    g_bt.SetAudioLowLatency(cfg.lowLatency != 0);
    g_bt.SetBootGuard(cfg.bootGuardSec != 0, cfg.bootGuardSec);
}

// Call after UsbBtDriver::Initialize, which clears its tables.
void ApplyPairings() {
    AnyLinkConfig cfg;
    {
        ConfigLock lock;
        cfg = g_cfg;
    }
    for (int i = 0; i < cfg.savedDeviceCount; ++i) {
        const SavedBtDevice& d = cfg.savedDevices[i];
        u8 mac[6];
        if (!ParseBtMacString(d.macStr, mac)) continue;
        g_bt.SetSavedDeviceMeta(mac, d.name, d.classOfDevice, SavedDeviceKind(d));
        if (d.hasLinkKey) g_bt.SetStoredLinkKey(mac, d.linkKey);
        if (d.hasBleBond) g_bt.SetBleBond(mac, d.bleBond);
    }
}

void SaveNewPairings() {
    u8   mac[6];
    char macStr[18];
    char name[64];
    u32  cod;
    u8   key[16];
    u8   bond[kBleBondLen];
    bool changed = false;

    while (g_bt.ConsumeNewLinkKey(mac, key)) {
        FormatMac(mac, macStr);
        name[0] = '\0';
        cod = 0;
        BtHid_GetSlotMetaByAddr(mac, name, sizeof(name), cod);
        ConfigLock lock;
        SavedBtDevice& d = RememberDeviceLocked(macStr, name, cod);
        memcpy(d.linkKey, key, sizeof(key));
        d.hasLinkKey = true;
        changed = true;
    }
    if (g_bt.ConsumeNewBleBond(mac, bond)) {
        FormatMac(mac, macStr);
        BleHogp_GetDisplayName(name);
        ConfigLock lock;
        SavedBtDevice& d = RememberDeviceLocked(macStr, name, kCodGamepad);
        memcpy(d.bleBond, bond, sizeof(bond));
        d.hasBleBond = true;
        changed = true;
    }
    while (BtHid_ConsumePairedDevice(mac, macStr, name, cod)) {
        if (!cod) cod = kCodGamepad;
        g_bt.SetSavedDeviceMeta(mac, name, cod, ClassifyBtDeviceKind(cod));
        ConfigLock lock;
        RememberDeviceLocked(macStr, name, cod);
        changed = true;
    }
    if (changed) {
        LogInfo("[BT] Pairing saved.");
        SaveNow();
    }
}

void SaveIfRequested(DWORD now) {
    const DWORD since = static_cast<DWORD>(g_saveRequestedMs);
    if (since && now - since >= kSaveDelayMs) {
        g_saveRequestedMs = 0;
        SaveNow();
    }
}

// Pages saved headphones first, then classic controllers, one per attempt. A
// failed page keeps the radio busy for seconds, so the attempts get rarer.
void TickAutoConnect(DWORD now) {
    static DWORD s_nextMs = NonZero(now + 10000u);
    static int   s_failures = 0;
    static int   s_audioCursor = -1;
    static int   s_padCursor = 0;
    static bool  s_tried = false;

    const bool unplugged = g_bt.ConsumeUnplugged();
    if (InterlockedExchange(&g_restartAutoConnect, 0) != 0 || unplugged) {
        s_failures = 0;
        s_tried = false;
        s_audioCursor = -1;
        s_nextMs = now + (unplugged ? 5000u : 15000u);
    }
    const int state = g_bt.GetConnectionState();
    if (state == BT_CONN_L2CAP_READY || state == BT_CONN_AVDTP_SIGNALING || state == BT_CONN_A2DP_STREAMING) {
        s_failures = 0;
        s_audioCursor = -1;
        if (state == BT_CONN_A2DP_STREAMING) g_audioDisconnectedByUser = 0;
    }
    if ((state != BT_CONN_IDLE && state != BT_CONN_FAILED) || !Reached(now, s_nextMs) ||
        !g_bt.IsBootGuardReady() || !g_bt.IsAdapterReady() || g_bt.IsScanning()) return;

    if (state == BT_CONN_FAILED && s_tried) ++s_failures;
    static const DWORD kBackoffMs[] = { 30000u, 60000u, 180000u, 600000u };
    DWORD backoff = kBackoffMs[s_failures < 3 ? s_failures : 3];
    if (BtHid_GetDeviceCount() != 0) backoff = s_failures >= 2 ? 600000u : 180000u;
    s_nextMs = now + backoff;

    AnyLinkConfig cfg;
    {
        ConfigLock lock;
        cfg = g_cfg;
    }
    int pick = -1;
    if (cfg.btAudio && cfg.autoReconnect && !g_audioDisconnectedByUser) {
        bool isAudio[kMaxSavedBtDevices] = { false };
        for (int i = 0; i < cfg.savedDeviceCount; ++i) {
            isAudio[i] = SavedDeviceKind(cfg.savedDevices[i]) < BT_KIND_GAMEPAD;
            if (s_audioCursor < 0 && isAudio[i] && _stricmp(cfg.savedDevices[i].macStr, cfg.lastAudioMac) == 0) {
                pick = i; // the last used one first, then in turn
            }
        }
        if (pick < 0) pick = BtAudioReconnectPolicy_NextIndex(isAudio, cfg.savedDeviceCount, s_audioCursor);
        if (pick >= 0) s_audioCursor = pick;
    }
    const bool audio = pick >= 0;
    for (int step = 0; pick < 0 && step < cfg.savedDeviceCount; ++step) {
        const int i = (s_padCursor + step) % cfg.savedDeviceCount;
        const SavedBtDevice& d = cfg.savedDevices[i];
        if (SavedDeviceKind(d) < BT_KIND_GAMEPAD || !d.hasLinkKey || BtHid_IsMacConnected(d.macStr)) continue;
        pick = i;
        s_padCursor = i + 1;
    }
    if (pick < 0) return;

    const SavedBtDevice& d = cfg.savedDevices[pick];
    BtDiscoveredDevice target;
    memset(&target, 0, sizeof(target));
    ParseBtMacString(d.macStr, target.bdAddr);
    CopyText(target.macStr, sizeof(target.macStr), d.macStr);
    CopyText(target.name, sizeof(target.name), d.name);
    target.isAudioDevice = audio;
    target.classOfDevice = d.classOfDevice;
    if (audio && !d.classOfDevice) target.classOfDevice = kCodHeadphones;
    if (!audio && ((d.classOfDevice >> 8) & 0x1Fu) != 0x05u) target.classOfDevice = kCodGamepad;
    if (g_bt.StartConnectDevice(target, false)) {
        s_tried = true;
        if (!audio && backoff < 60000u) s_nextMs = now + 60000u; // controllers usually call us
    }
}

void TickTitle(DWORD now) {
    static DWORD s_nextMs = now;
    static DWORD s_title = 0;
    if (!Reached(now, s_nextMs)) return;
    s_nextMs = now + 1000u;
    const DWORD title = CurrentTitle();
    if (title == 0 || title == s_title) return;
    s_title = title;
    // Talking to the dongle while a title loads can freeze its splash screen.
    g_bt.PauseForTitleChange(12000u);
    Xv_SetXbox1ModeEnabled(title == kTitleXbox1Emulator);
    Xv_OnTitleChanged();
    LogInfo("[TITLE] 0x%08X", title);
}

void TickLog(DWORD now) {
    static DWORD s_nextMs = now;
    if (!Reached(now, s_nextMs)) return;
    s_nextMs = now + 60000u;
    LogInfo("[BT] alive: ready=%d scanning=%d sound=%d pads=%u ble=%d ble_reports=%u", g_bt.IsAdapterReady(),
            g_bt.IsScanning(), g_bt.IsStreamActive(), BtHid_GetDeviceCount(), BleHogp_IsConnected(),
            BleHogp_GetReportCount());
}

void Shutdown() {
    g_ready = 0;
    g_audio.Shutdown();
    Xv_Shutdown();
    g_bt.Shutdown();
    XInputCaps_RestorePatch();
    UsbdSec_RestorePatch();
}

void Run(void* module) {
    // On a USB-only console the drive can take seconds to appear.
    for (int i = 0; i < 50 && g_running && !ResolveAppsDir(module, g_appsDir, sizeof(g_appsDir)); ++i) {
        Sleep(200);
    }
    if (!g_running) return;
    bool haveStorage = g_appsDir[0] != '\0';
    if (haveStorage) LogInit(g_appsDir);
    LogInfo("=== AnyLink 360 Lite, %s, %s", BUILD_VARIANT, __DATE__ " " __TIME__);
    ApplyConfig();

    bool bootLock = haveStorage && BootLockExists(g_appsDir);
    if (bootLock || SafeModeButtonsHeld()) {
        RemoveBootLock(g_appsDir);
        LogError("Not started: %s.", bootLock ? "the last start did not finish" : "LB + RB held");
        ShowConsoleNotification(L"AnyLink 360 is off until the next restart");
        return;
    }
    bootLock = haveStorage && CreateBootLock(g_appsDir);

    g_safeMode = g_cfg.safeMode != 0;
    UsbdSec_EnsurePatch(!g_safeMode);
    if (!g_safeMode) XInputCaps_EnsurePatch();

    if (CurrentTitle() == kTitleAurora) g_bt.PauseForTitleChange(15000u); // splash screen
    g_bt.BindAudioCapture(&g_audio);
    if (!g_bt.Initialize()) LogError("[BT] The USB driver did not start.");
    ApplyPairings();
    if (!g_safeMode) {
        Xv_SetEnabled(true);
        Xv_Initialize();
        if (!g_audio.Initialize()) LogError("[AUDIO] Sound capture did not start.");
    }
    g_ready = 1;
    ShowConsoleNotification(L"AnyLink 360 loaded");

    const DWORD started = AnyLink_NowMs();
    DWORD nextStorageTry = started + 2000u;
    while (g_running) {
        const DWORD now = AnyLink_NowMs();
        if (bootLock && now - started >= 15000u) {
            RemoveBootLock(g_appsDir);
            bootLock = false;
        }
        if (!haveStorage && Reached(now, nextStorageTry)) {
            nextStorageTry = now + 2000u;
            haveStorage = ResolveAppsDir(module, g_appsDir, sizeof(g_appsDir));
            if (haveStorage) {
                LogInit(g_appsDir);
                ApplyConfig();
                ApplyPairings();
            }
        }
        SaveNewPairings();
        SaveIfRequested(now);
        TickAutoConnect(now);
        HidUsb_TickPassive();
        TickTitle(now);
        if (!g_safeMode) {
            Xv_Tick();
            const DWORD resume = static_cast<DWORD>(g_captureResumeMs);
            if (resume && Reached(now, resume)) {
                g_captureResumeMs = 0;
                if (!g_audio.IsHookInstalled()) g_audio.Initialize();
            }
        }
        TickLog(now);
        Sleep(100);
    }
    Shutdown();
}

DWORD WINAPI PluginThread(LPVOID module) {
    LogInitEarly();
    InitializeCriticalSection(&g_cfgLock);
    __try {
        Run(module);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Stopped by exception 0x%08X.", GetExceptionCode());
        Shutdown();
        RemoveBootLock(g_appsDir);
        ShowConsoleNotification(L"AnyLink 360 stopped because of an error");
    }
    return 0;
}

bool IsConnected(const char* mac) {
    char active[18];
    if (BtHid_IsMacConnected(mac)) return true;
    if (BleHogp_GetConnectedMac(active) && _stricmp(active, mac) == 0) return true;
    const int state = g_bt.GetConnectionState();
    g_bt.GetConnectedTargetMac(active, sizeof(active));
    return state >= BT_CONN_L2CAP_READY && state != BT_CONN_FAILED && _stricmp(active, mac) == 0;
}

u8 PlayerNumber(const char* mac) {
    char active[18];
    u8 player = 0xFF;
    const int slot = BtHid_SlotByMac(mac);
    if (slot >= 0) player = Xv_GetPlayerForSource(XV_SRC_BT, static_cast<u8>(slot));
    else if (BleHogp_GetConnectedMac(active) && _stricmp(active, mac) == 0) {
        player = Xv_GetPlayerForSource(XV_SRC_BLE, 0);
    }
    return player < 4 ? static_cast<u8>(player + 1) : 0;
}

void AddDevice(AnyLinkStatus& status, const char* name, const char* mac, u8 kind, bool saved) {
    if (status.deviceCount >= ANYLINK_MAX_DEVICES) return;
    AnyLinkDevice& d = status.devices[status.deviceCount++];
    CopyText(d.name, sizeof(d.name), name);
    CopyText(d.mac, sizeof(d.mac), mac);
    d.kind = kind;
    d.saved = saved;
    d.connected = IsConnected(mac);
    d.player = PlayerNumber(mac);
}

void FillReport(char (&report)[320], const BtAdapterInfo& adapter) {
    static const char* const kFirmware[] = { "not tried", "not needed", "loaded", "missing", "failed" }; // BtFirmwareState
    const char* name = BtChipset_KnownName(adapter.vendorId, adapter.productId);
    const BtVersion& chip = adapter.version;
    if (!adapter.usbAttached) {
        _snprintf(report, sizeof(report) - 1, "Build: %s, %s\nDongle: none found", BUILD_VARIANT, __DATE__);
        return;
    }
    _snprintf(report, sizeof(report) - 1,
              "Build: %s, %s\nDongle: %04X:%04X %s\nChip: maker %04X, HCI %02X %04X, LMP %02X %04X\n"
              "Firmware: %s\nStatus: %s %s\nLast USB error: %s",
              BUILD_VARIANT, __DATE__, adapter.vendorId, adapter.productId, name ? name : "(not in the list)",
              chip.manufacturer, chip.hci, chip.hciRevision, chip.lmp, chip.lmpSubversion,
              kFirmware[adapter.firmwareState], adapter.statusText, adapter.reasonText,
              adapter.lastError[0] ? adapter.lastError : "none");
}

void FillStatus(AnyLinkStatus& status) {
    memset(&status, 0, sizeof(status));
    BtAdapterInfo adapter;
    g_bt.GetAdapterInfo(adapter);
    const int state = g_bt.GetConnectionState();
    status.dongle     = adapter.usbAttached;
    status.ready      = adapter.usbAttached && adapter.hciReady;
    status.scanning   = g_bt.IsScanning();
    status.connecting = BleHogp_IsConnecting() || (state > BT_CONN_IDLE && state < BT_CONN_A2DP_STREAMING);
    status.streaming  = g_bt.IsStreamActive();
    status.safeMode   = g_safeMode;
    CopyText(status.problem, sizeof(status.problem), adapter.reasonText);
    FillReport(status.report, adapter);

    BtDiscoveredDevice found[kMaxBtScanDevices];
    const int foundCount = g_bt.GetDiscoveredDevices(found, kMaxBtScanDevices);
    ConfigLock lock;
    status.volume    = g_cfg.volume;
    status.muted     = g_cfg.muted;
    status.vibration = g_cfg.vibration;
    for (int i = 0; i < g_cfg.savedDeviceCount; ++i) {
        const SavedBtDevice& d = g_cfg.savedDevices[i];
        AddDevice(status, d.name, d.macStr, SavedDeviceKind(d), true);
    }
    for (int i = 0; i < foundCount; ++i) {
        if (FindSavedLocked(found[i].macStr)) continue;
        AddDevice(status, found[i].name, found[i].macStr, ClassifyBtDeviceKind(found[i].classOfDevice), false);
    }
}

bool Connect(const char* mac) {
    BtDiscoveredDevice target;
    memset(&target, 0, sizeof(target));
    if (!ParseBtMacString(mac, target.bdAddr)) return false;
    CopyText(target.macStr, sizeof(target.macStr), mac);
    CopyText(target.name, sizeof(target.name), mac);
    target.classOfDevice = kCodHeadphones;
    target.pageScanRepMode = 1;

    BtDiscoveredDevice found[kMaxBtScanDevices];
    const int count = g_bt.GetDiscoveredDevices(found, kMaxBtScanDevices);
    bool inScan = false;
    for (int i = 0; i < count && !inScan; ++i) {
        inScan = _stricmp(found[i].macStr, mac) == 0;
        if (inScan) target = found[i];
    }
    {
        ConfigLock lock;
        const SavedBtDevice* saved = FindSavedLocked(mac);
        if (saved) {
            if (_stricmp(target.name, mac) == 0) CopyText(target.name, sizeof(target.name), saved->name);
            if (!inScan && saved->classOfDevice) target.classOfDevice = saved->classOfDevice;
        }
        const u8 kind = ClassifyBtDeviceKind(target.classOfDevice);
        if (!inScan) target.isAudioDevice = kind < BT_KIND_GAMEPAD;
        if (target.isAudioDevice && !g_cfg.btAudio) return false;
        if (kind < BT_KIND_GAMEPAD) CopyText(g_cfg.lastAudioMac, sizeof(g_cfg.lastAudioMac), mac);
        RememberDeviceLocked(mac, target.name, target.classOfDevice);
        g_bt.SetSavedDeviceMeta(target.bdAddr, target.name, target.classOfDevice, kind);
    }
    RequestSave();
    g_audioDisconnectedByUser = 0;
    g_restartAutoConnect = 1;
    return g_bt.StartConnectDevice(target);
}

void Disconnect(const char* mac) {
    char active[18];
    g_bt.GetConnectedTargetMac(active, sizeof(active));
    if (_stricmp(active, mac) == 0 && g_bt.GetConnectionState() != BT_CONN_IDLE) {
        g_audioDisconnectedByUser = 1;
        g_bt.DisconnectActiveDevice();
    } else {
        g_bt.DisconnectControllerByMac(mac);
    }
}

void Forget(const char* mac) {
    u8 address[6];
    if (!ParseBtMacString(mac, address)) return;
    Disconnect(mac);
    g_bt.ClearStoredLinkKeyFor(address);
    g_bt.ClearSavedDeviceMeta(address);
    ConfigLock lock;
    SavedBtDevice* d = FindSavedLocked(mac);
    if (!d) return;
    SavedBtDevice* end = g_cfg.savedDevices + g_cfg.savedDeviceCount--;
    memmove(d, d + 1, (end - d - 1) * sizeof(*d));
    if (_stricmp(g_cfg.lastAudioMac, mac) == 0) g_cfg.lastAudioMac[0] = '\0';
    RequestSave();
}
} // namespace

// Exports, called from the Manager's threads. See anylink_ipc.h.
#define EXPORT extern "C" unsigned long __stdcall

EXPORT AnyLink_GetVersion() {
    return ANYLINK_IPC_VERSION;
}

EXPORT AnyLink_GetStatus(AnyLinkStatus* out) {
    if (!g_ready || !out) return 0;
    FillStatus(*out);
    return 1;
}

EXPORT AnyLink_StartScan() {
    return g_ready && g_bt.StartBluetoothScan();
}

EXPORT AnyLink_StopScan() {
    if (g_ready) g_bt.StopBluetoothScan();
    return g_ready;
}

EXPORT AnyLink_Connect(const char* mac) {
    return g_ready && Connect(mac);
}

EXPORT AnyLink_Disconnect(const char* mac) {
    if (g_ready) Disconnect(mac);
    return g_ready;
}

EXPORT AnyLink_Forget(const char* mac) {
    if (g_ready) Forget(mac);
    return g_ready;
}

EXPORT AnyLink_SetVolume(unsigned long percent) {
    if (!g_ready) return 0;
    ConfigLock lock;
    g_cfg.volume = static_cast<u8>(percent > 100 ? 100 : percent);
    g_audio.SetVolumeAndMute(g_cfg.volume, g_cfg.muted != 0);
    RequestSave();
    return 1;
}

EXPORT AnyLink_SetMute(unsigned long muted) {
    if (!g_ready) return 0;
    ConfigLock lock;
    g_cfg.muted = muted != 0;
    g_audio.SetVolumeAndMute(g_cfg.volume, g_cfg.muted != 0);
    RequestSave();
    return 1;
}

EXPORT AnyLink_SetVibration(unsigned long percent) {
    if (!g_ready) return 0;
    ConfigLock lock;
    g_cfg.vibration = static_cast<u8>(percent > 100 ? 100 : percent);
    Xv_SetVibrationScale(g_cfg.vibration);
    RequestSave();
    return 1;
}

// The Manager calls this before it starts another title.
EXPORT AnyLink_PrepareExit() {
    if (!g_ready) return 0;
    if (g_saveRequestedMs) {
        g_saveRequestedMs = 0;
        SaveNow();
    }
    g_bt.PauseAudioForTitleExit(6000u);
#if ANYLINK_INCLUDE_USBDSEC
    Sleep(120);
#else
    // On XeUnshackle an open sound capture hangs the next title on a black screen.
    if (!g_safeMode) {
        g_audio.Shutdown();
        g_captureResumeMs = static_cast<LONG>(NonZero(AnyLink_NowMs() + 6200u));
    }
    Sleep(250);
#endif
    return 1;
}

extern "C" BOOL WINAPI DllMain(HANDLE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        HANDLE thread = NULL;
        DWORD id = 0;
        ExCreateThread(&thread, 0x10000, &id, reinterpret_cast<PVOID>(XapiThreadStartup), PluginThread, module, 0x02);
        if (thread) {
            XSetThreadProcessor(thread, 4);
            ResumeThread(thread);
            CloseHandle(thread);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        g_running = 0;
        g_ready = 0;
    }
    return TRUE;
}
