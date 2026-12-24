#include <xtl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config_store.h"
#include "logger.h"

typedef struct {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_K;

struct LoadedModule {
    LIST_ENTRY links[3];
    PVOID ntHeaders;
    PVOID imageBase;
    DWORD imageSize;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } path;
};

extern "C" {
    HRESULT __stdcall ObCreateSymbolicLink(ANSI_STRING_K* link, ANSI_STRING_K* device);
    HRESULT __stdcall ObDeleteSymbolicLink(ANSI_STRING_K* link);
    BOOLEAN __stdcall MmIsAddressValid(PVOID address);
}

namespace {
struct Drive {
    const char* name;
    const char* device;
    const wchar_t* pathMark; // identifies the drive in the plugin's load path
};

const Drive kDrives[] = {
    { "Hdd1:",  "\\Device\\Harddisk0\\Partition1", L"Harddisk0" },
    { "Hdd:",   "\\Device\\Harddisk0\\Partition1", L"Hdd" },
    { "Usb0:",  "\\Device\\Mass0", L"Mass0" },
    { "Usb1:",  "\\Device\\Mass1", L"Mass1" },
    { "Usb2:",  "\\Device\\Mass2", L"Mass2" },
    { "Usb3:",  "\\Device\\Mass3", L"Mass3" },
    { "IntMu:", "\\Device\\BuiltInMuSfc", L"BuiltInMuSfc" },
    { "IntMu:", "\\Device\\BuiltInMuMmcStorage", L"BuiltInMuMmc" }
};
const int kDriveCount = sizeof(kDrives) / sizeof(kDrives[0]);

struct Setting {
    const char* key;
    size_t offset;
    u8 maximum;
    u8 defaultValue;
};

#define SETTING(key, field, maximum, value) { key, offsetof(AnyLinkConfig, field), maximum, value }
const Setting kSettings[] = {
    SETTING("audio_volume",      volume,        100, 80),
    SETTING("audio_muted",       muted,         1,   0),
    SETTING("vibration_scale",   vibration,     100, 100),
    SETTING("auto_reconnect",    autoReconnect, 1,   1),
    SETTING("bt_audio_enabled",  btAudio,       1,   1),
    SETTING("bt_ble_enabled",    ble,           1,   1),
    SETTING("audio_quality",     hqAudio,       1,   1),
    SETTING("audio_low_latency", lowLatency,    1,   0),
    SETTING("bt_boot_guard_sec", bootGuardSec,  60,  20),
    SETTING("hid_enabled",       usbPads,       1,   1),
    SETTING("safe_mode",         safeMode,      1,   0)
};
const int kSettingCount = sizeof(kSettings) / sizeof(kSettings[0]);

u8& SettingValue(AnyLinkConfig& cfg, const Setting& s) {
    return reinterpret_cast<u8*>(&cfg)[s.offset];
}

int HexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    return -1;
}

bool ParseHex(const char* text, u8* out, int count) {
    if (strlen(text) < static_cast<size_t>(count * 2)) return false;
    for (int i = 0; i < count; ++i) {
        const int hi = HexNibble(text[i * 2]);
        const int lo = HexNibble(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<u8>((hi << 4) | lo);
    }
    return true;
}

void WriteHex(FILE* f, int index, const char* key, const u8* data, int count) {
    fprintf(f, "saved_%d_%s=", index, key);
    for (int i = 0; i < count; ++i) fprintf(f, "%02X", static_cast<unsigned>(data[i]));
    fprintf(f, "\n");
}

void CopyText(char* out, size_t size, const char* text) {
    _snprintf(out, size - 1, "%s", text);
    out[size - 1] = '\0';
}

bool IsDirectory(const char* path) {
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool MountDrive(const Drive& drive) {
    char root[32];
    _snprintf(root, sizeof(root), "%s\\", drive.name);
    if (IsDirectory(root)) return true;

    // System threads resolve drive letters through \System??, titles through \??.
    char links[2][40];
    _snprintf(links[0], sizeof(links[0]), "\\System??\\%s", drive.name);
    _snprintf(links[1], sizeof(links[1]), "\\??\\%s", drive.name);
    ANSI_STRING_K device = { static_cast<USHORT>(strlen(drive.device)),
                             static_cast<USHORT>(strlen(drive.device) + 1),
                             const_cast<char*>(drive.device) };
    for (int attempt = 0; attempt < 2; ++attempt) {
        for (int i = 0; i < 2; ++i) {
            ANSI_STRING_K link = { static_cast<USHORT>(strlen(links[i])),
                                   static_cast<USHORT>(strlen(links[i]) + 1), links[i] };
            if (attempt) ObDeleteSymbolicLink(&link); // stale link from early boot
            ObCreateSymbolicLink(&link, &device);
        }
        if (IsDirectory(root)) return true;
    }
    return false;
}

bool PrepareAppsDir(const Drive& drive, char* outDir, int outDirSize) {
    if (!MountDrive(drive)) return false;
    char apps[32];
    _snprintf(apps, sizeof(apps), "%s\\Apps", drive.name);
    CreateDirectoryA(apps, NULL);
    _snprintf(outDir, outDirSize, "%s\\AnyLink 360", apps);
    CreateDirectoryA(outDir, NULL);
    return IsDirectory(outDir);
}

// Finds the drive and the folder ("" = drive root) in a path such as
// \Device\Harddisk0\Partition1\Folder\plugin.xex.
const Drive* SplitPluginPath(const wchar_t* path, char* folder, size_t folderSize) {
    folder[0] = '\0';
    for (int i = 0; i < kDriveCount; ++i) {
        const wchar_t* start = wcsstr(path, kDrives[i].pathMark);
        if (!start) continue;
        start = wcschr(start, L'\\');
        if (start && _wcsnicmp(start, L"\\Partition1\\", 12) == 0) start += 11;
        const wchar_t* end = wcsrchr(path, L'\\');
        if (start && end > start && static_cast<size_t>(end - start) <= folderSize) {
            size_t n = 0;
            for (++start; start < end; ++start) folder[n++] = static_cast<char>(*start);
            folder[n] = '\0';
        }
        return &kDrives[i];
    }
    return NULL;
}

const Drive* PluginDrive(void* pluginModule, char* folder, size_t folderSize) {
    folder[0] = '\0';
    __try {
        if (!pluginModule || !MmIsAddressValid(pluginModule)) return NULL;
        const wchar_t* path = static_cast<LoadedModule*>(pluginModule)->path.Buffer;
        if (!path || !MmIsAddressValid(const_cast<wchar_t*>(path))) return NULL;
        return SplitPluginPath(path, folder, folderSize);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return NULL;
}

void ParseLine(char* line, AnyLinkConfig& cfg) {
    line[strcspn(line, "\r\n")] = '\0';
    char* value = strchr(line, '=');
    if (!value) return;
    *value++ = '\0';

    for (int i = 0; i < kSettingCount; ++i) {
        if (strcmp(line, kSettings[i].key) == 0) {
            const int v = atoi(value);
            SettingValue(cfg, kSettings[i]) = static_cast<u8>(v < 0 ? 0 : (v > kSettings[i].maximum ? kSettings[i].maximum : v));
            return;
        }
    }
    if (strcmp(line, "last_device") == 0) {
        CopyText(cfg.lastAudioMac, sizeof(cfg.lastAudioMac), value);
        return;
    }

    int index = 0;
    char key[8] = "";
    if (sscanf(line, "saved_%d_%7s", &index, key) != 2 || index < 0 || index >= kMaxSavedBtDevices) return;
    SavedBtDevice& d = cfg.savedDevices[index];
    if (strcmp(key, "mac") == 0)       CopyText(d.macStr, sizeof(d.macStr), value);
    else if (strcmp(key, "name") == 0) CopyText(d.name, sizeof(d.name), value);
    else if (strcmp(key, "cod") == 0)  d.classOfDevice = strtoul(value, NULL, 16);
    else if (strcmp(key, "kind") == 0) d.kind = static_cast<u8>(atoi(value));
    else if (strcmp(key, "key") == 0)  d.hasLinkKey = ParseHex(value, d.linkKey, sizeof(d.linkKey));
    else if (strcmp(key, "ble") == 0)  d.hasBleBond = ParseHex(value, d.bleBond, sizeof(d.bleBond));
}
} // namespace

bool ResolveAppsDir(void* pluginModule, char* outDir, int outDirSize) {
    char folder[128];
    const Drive* own = PluginDrive(pluginModule, folder, sizeof(folder));
    if (own && folder[0] && MountDrive(*own)) {
        _snprintf(outDir, outDirSize, "%s\\%s", own->name, folder);
        if (IsDirectory(outDir)) return true;
    }
    if (own && PrepareAppsDir(*own, outDir, outDirSize)) return true;
    for (int i = 0; i < kDriveCount; ++i) {
        if (PrepareAppsDir(kDrives[i], outDir, outDirSize)) return true;
    }
    outDir[0] = '\0';
    return false;
}

static void BootLockPath(const char* appsDir, char out[260]) {
    _snprintf(out, 259, "%s\\boot.lock", appsDir);
    out[259] = '\0';
}

bool BootLockExists(const char* appsDir) {
    char path[260];
    BootLockPath(appsDir, path);
    return GetFileAttributesA(path) != 0xFFFFFFFF;
}

bool CreateBootLock(const char* appsDir) {
    char path[260];
    BootLockPath(appsDir, path);
    FILE* f = fopen(path, "w");
    if (f) fclose(f);
    return f != NULL;
}

void RemoveBootLock(const char* appsDir) {
    char path[260];
    BootLockPath(appsDir, path);
    remove(path);
}

bool ParseBtMacString(const char* macStr, u8 outBdAddr[6]) {
    if (!macStr || strlen(macStr) != 17) return false;
    u8 any = 0;
    for (int i = 0; i < 6; ++i) {
        u8 value;
        if (!ParseHex(macStr + i * 3, &value, 1)) return false;
        if (i < 5 && macStr[i * 3 + 2] != ':') return false;
        outBdAddr[5 - i] = value;
        any |= value;
    }
    return any != 0;
}

u8 ClassifyBtDeviceKind(u32 classOfDevice) {
    const u32 major = (classOfDevice >> 8) & 0x1Fu;
    if (major == 0x04u) return BT_KIND_AUDIO;
    if (major == 0x05u) {
        if (classOfDevice & 0x40u) return BT_KIND_KEYBOARD;
        if (classOfDevice & 0x80u) return BT_KIND_MOUSE;
        return BT_KIND_GAMEPAD;
    }
    return BT_KIND_UNKNOWN;
}

u8 SavedDeviceKind(const SavedBtDevice& device) {
    return device.kind != BT_KIND_UNKNOWN ? device.kind : ClassifyBtDeviceKind(device.classOfDevice);
}

void LoadAnyLinkConfig(const char* appsDir, AnyLinkConfig& cfg) {
    memset(&cfg, 0, sizeof(cfg));
    for (int i = 0; i < kSettingCount; ++i) {
        SettingValue(cfg, kSettings[i]) = kSettings[i].defaultValue;
    }
    if (appsDir[0] == '\0') return;

    char path[260];
    _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);
    FILE* f = fopen(path, "r");
    if (!f) { // power was lost between the two steps of a save
        _snprintf(path, sizeof(path), "%s\\config.new", appsDir);
        f = fopen(path, "r");
    }
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) ParseLine(line, cfg);
    fclose(f);

    for (int i = 0; i < kMaxSavedBtDevices; ++i) {
        u8 mac[6];
        if (!ParseBtMacString(cfg.savedDevices[i].macStr, mac)) continue;
        cfg.savedDevices[cfg.savedDeviceCount++] = cfg.savedDevices[i];
    }
    LogInfo("[CFG] Loaded %s, %d saved devices.", path, cfg.savedDeviceCount);
}

bool SaveAnyLinkConfig(const char* appsDir, const AnyLinkConfig& cfg) {
    if (appsDir[0] == '\0') return false;
    char path[260];
    char temp[260];
    _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);
    _snprintf(temp, sizeof(temp), "%s\\config.new", appsDir);

    FILE* f = fopen(temp, "w");
    if (!f) {
        LogError("[CFG] Cannot write %s.", temp);
        return false;
    }
    fprintf(f, "[AnyLink360]\n");
    for (int i = 0; i < kSettingCount; ++i) {
        fprintf(f, "%s=%u\n", kSettings[i].key,
                static_cast<unsigned>(SettingValue(const_cast<AnyLinkConfig&>(cfg), kSettings[i])));
    }
    fprintf(f, "last_device=%s\n", cfg.lastAudioMac);
    for (int i = 0; i < cfg.savedDeviceCount; ++i) {
        const SavedBtDevice& d = cfg.savedDevices[i];
        fprintf(f, "saved_%d_mac=%s\nsaved_%d_name=%s\nsaved_%d_cod=0x%06X\nsaved_%d_kind=%u\n", i, d.macStr, i, d.name,
                i, static_cast<unsigned>(d.classOfDevice), i, static_cast<unsigned>(d.kind));
        if (d.hasLinkKey) WriteHex(f, i, "key", d.linkKey, sizeof(d.linkKey));
        if (d.hasBleBond) WriteHex(f, i, "ble", d.bleBond, sizeof(d.bleBond));
    }
    const bool written = ferror(f) == 0;
    if (fclose(f) != 0 || !written) {
        LogError("[CFG] Writing %s failed, the old settings stay.", temp);
        return false;
    }
    DeleteFileA(path);
    return MoveFileA(temp, path) != 0;
}
