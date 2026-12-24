#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "bt_chipset.h"
#include "logger.h"

namespace {

const struct { u16 vid, pid; const char* name; } kKnown[] = {
    { 0x0A12, 0x0001, "CSR8510 or a clone" },
    { 0x0B05, 0x190E, "ASUS USB-BT500 (RTL8761BU)" },
    { 0x0BDA, 0x2852, "Realtek RTL8852A" },
    { 0x0BDA, 0x4852, "Realtek RTL8852C" },
    { 0x0BDA, 0x8723, "Realtek RTL8723A" },
    { 0x0BDA, 0x8760, "Realtek RTL8761A" },
    { 0x0BDA, 0x8761, "Realtek RTL8761BU" },
    { 0x0BDA, 0x8771, "Realtek RTL8761BU" },
    { 0x0BDA, 0xA725, "Realtek RTL8761BU" },
    { 0x0BDA, 0xA729, "Realtek RTL8761BU" },
    { 0x0BDA, 0xB001, "Realtek RTL8723B" },
    { 0x0BDA, 0xB00C, "Realtek RTL8761BU" },
    { 0x0BDA, 0xB851, "Realtek RTL8851BU" },
    { 0x0BDA, 0xC822, "Realtek RTL8822C" },
    { 0x0BDA, 0xC852, "Realtek RTL8852C" },
    { 0x10D7, 0xB012, "Actions ATS2851" },
    { 0x2357, 0x0604, "TP-Link UB500 (RTL8761BU)" },
    { 0x2357, 0x0605, "TP-Link UB600 (RTL8761BUV)" },
    { 0x2550, 0x8761, "Realtek RTL8761BU" },
    { 0x2B89, 0x6275, "UGREEN Bluetooth 5.0 (RTL8761BU)" },
    { 0x2C4E, 0x0115, "Mercusys MA530 (RTL8761BU)" },
    { 0x33FA, 0x0001, "Barrot BR8041/BR8651" },
    { 0x33FA, 0x0010, "UGREEN CM748 (Barrot BR8554)" },
    { 0x37AD, 0x0600, "TP-Link UB600 (RTL8761BUV)" },
};

// The first line that fits wins; revision 0 fits all.
const struct { u16 lmpSubversion, hciRevision; const char* chip; const char* suffix; } kFirmware[] = {
    { 0x8761, 0x000A, "rtl8761a", "" },  { 0x8761, 0x000E, "rtl8761cu", "" }, { 0x8761, 0x000C, "rtl8761cu", "" },
    { 0x8761, 0,      "rtl8761bu", "" }, { 0x1200, 0,      "rtl8723a", "" },  { 0x8703, 0,      "rtl8723cs_xx", "" },
    { 0x8723, 0x000D, "rtl8723d", "" },  { 0x8723, 0,      "rtl8723b", "" },  { 0x8821, 0x000A, "rtl8821a", "" },
    { 0x8821, 0x000C, "rtl8821c", "" },  { 0x8821, 0,      "rtl8821cs", "" }, { 0x8822, 0x000B, "rtl8822b", "" },
    { 0x8822, 0x000C, "rtl8822cu", "" }, { 0x8822, 0,      "rtl8822cs", "" }, { 0x8812, 0,      "rtl8812ae", "" },
    { 0x8851, 0,      "rtl8851bu", "" }, { 0x8852, 0x000A, "rtl8852au", "" }, { 0x8852, 0x000B, "rtl8852bu", "" },
    { 0x8852, 0x0087, "rtl8852btu", "" }, { 0x8852, 0,     "rtl8852cu", "_v2" }, { 0x8922, 0,   "rtl8922au", "" },
};

const int kMaxParts = 64;

// A piece of the download: bytes in memory, or a range of a file.
struct Part {
    FILE*     file;
    const u8* bytes;
    u32       offset;
    u32       length;
    u8        priority;
};

u16 Le16(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }
u32 Le32(const u8* p) { return Le16(p) | (static_cast<u32>(Le16(p + 2)) << 16); }

bool ReadAt(FILE* f, u32 offset, void* out, u32 length) {
    return fseek(f, offset, SEEK_SET) == 0 && fread(out, 1, length, f) == length;
}

u32 FileSize(FILE* f) {
    if (!f || fseek(f, 0, SEEK_END) != 0) return 0;
    const long size = ftell(f);
    return size > 0 ? size : 0;
}

bool Command(BtSendCommand send, u16 opcode, const u8* params, u8 length, u8* evt, u16 minLength, DWORD timeoutMs) {
    u16 evtLen = 0;
    return send(opcode, params, length, evt, evtLen, timeoutMs) && evtLen >= minLength && evt[5] == 0;
}

// Sends the parts back to back in 252-byte fragments.
bool Download(BtSendCommand send, const Part* parts, int count) {
    u32 left = 0;
    for (int i = 0; i < count; ++i) left += parts[i].length;
    u8 packet[253], evt[260], index = 0;
    u32 used = 0;
    for (int i = 0; i < count; ++i) {
        for (u32 done = 0; done < parts[i].length; ) {
            u32 n = parts[i].length - done;
            if (n > 252 - used) n = 252 - used;
            if (parts[i].bytes) memcpy(packet + 1 + used, parts[i].bytes + done, n);
            else if (!ReadAt(parts[i].file, parts[i].offset + done, packet + 1 + used, n)) return false;
            done += n;
            used += n;
            left -= n;
            if (used < 252 && left) continue;
            packet[0] = static_cast<u8>(index | (left ? 0 : 0x80));
            u16 evtLen = 0;
            if (!send(0xFC20, packet, static_cast<u8>(used + 1), evt, evtLen, 3000)) return false;
            index = index == 0x7F ? 1 : index + 1;
            used = 0;
        }
    }
    return true;
}

// Older format: a table with one patch for each chip revision.
int PatchParts(FILE* f, u32 size, const u8* head, u16 chip, Part* parts) {
    const u16 count = Le16(head + 12);
    u8 table[32 * 8];
    if (count == 0 || count > 32 || !ReadAt(f, 14, table, count * 8)) return 0;
    for (int i = 0; i < count; ++i) {
        if (Le16(table + i * 2) != chip) continue;
        const u32 length = Le16(table + count * 2 + i * 2), offset = Le32(table + count * 4 + i * 4);
        if (length < 4 || offset >= size || length > size - offset) return 0;
        const Part patch = { f, NULL, offset, length - 4, 0 }, version = { NULL, head + 8, 0, 4, 0 };
        parts[0] = patch; // the patch ends with the version from the file's header
        parts[1] = version;
        return 2;
    }
    return 0;
}

// Newer format: sections with pieces for each chip revision, sent in order of priority.
int SectionParts(FILE* f, u32 size, const u8* head, u16 chip, Part* parts) {
    int count = 0;
    u32 at = 20;
    for (u32 section = Le32(head + 16); section; --section) {
        u8 h[8];
        if (size < 8 || at > size - 8 || !ReadAt(f, at, h, 8)) return 0;
        const u32 type = Le32(h), length = Le32(h + 4);
        at += 8;
        if (length > size - at) return 0;
        const u32 end = at + length;
        if (type == 1 || type == 2) {
            if (length < 4 || !ReadAt(f, at, h, 4)) return 0;
            u32 p = at + 4;
            for (u16 piece = Le16(h); piece; --piece) {
                if (end - p < 8 || !ReadAt(f, p, h, 8)) return 0;
                p += 8;
                const u32 bytes = Le32(h + 4);
                if (bytes > end - p) return 0;
                if (h[0] == chip) {
                    if (count == kMaxParts) return 0;
                    int i = count++;
                    for (; i && parts[i - 1].priority > h[1]; --i) parts[i] = parts[i - 1];
                    const Part part = { f, NULL, p, bytes, h[1] };
                    parts[i] = part;
                }
                p += bytes;
            }
        }
        at = end;
    }
    return count;
}

} // namespace

const char* BtChipset_KnownName(u16 vid, u16 pid) {
    for (int i = 0; i < ARRAYSIZE(kKnown); ++i)
        if (kKnown[i].vid == vid && kKnown[i].pid == pid) return kKnown[i].name;
    return NULL;
}

u32 BtChipset_Quirks(u16 vid, u16 pid, u16 manufacturer) {
    switch (vid) {
        case 0x0BDA: case 0x2357: case 0x0B05: case 0x2550: case 0x2C4E:
        case 0x37AD: case 0x2B89: case 0x6655: case 0x7392:
            return BT_QUIRK_REALTEK;
        case 0x10D7: case 0x33FA:
            return BT_QUIRK_SMALL_BUFFER | BT_QUIRK_SLOW;
    }
    if (manufacturer == 0x005D) return BT_QUIRK_REALTEK;
    if (manufacturer == 0x000A || (vid == 0x0A12 && pid == 0x0001))
        return BT_QUIRK_CSR_CLONE | BT_QUIRK_SMALL_BUFFER | BT_QUIRK_SLOW;
    return 0;
}

bool BtChipset_ReadVersion(BtSendCommand send, BtVersion& out) {
    u8 evt[260];
    if (!Command(send, 0x1001, NULL, 0, evt, 14, 1500)) return false;
    out.hci = evt[6];
    out.hciRevision = Le16(evt + 7);
    out.lmp = evt[9];
    out.manufacturer = Le16(evt + 10);
    out.lmpSubversion = Le16(evt + 12);
    return true;
}

bool BtChipset_HasFirmware(const BtVersion& v) {
    return v.manufacturer == 0x005D && v.lmpSubversion == 0xD922 && v.hciRevision == 0xDFC6; // RTL8761BU
}

BtFirmwareState BtChipset_LoadFirmware(const char* folder, BtSendCommand send, BtVersion& v, char file[64], char reason[96]) {
    int k = 0;
    while (k < ARRAYSIZE(kFirmware) && !(kFirmware[k].lmpSubversion == v.lmpSubversion &&
           (!kFirmware[k].hciRevision || kFirmware[k].hciRevision == v.hciRevision))) ++k;
    if (k == ARRAYSIZE(kFirmware)) return BT_FW_NOT_NEEDED;

    char path[320];
    _snprintf(file, 64, "%s_fw%s.bin", kFirmware[k].chip, kFirmware[k].suffix);
    _snprintf(path, sizeof(path), "%s\\%s", folder, file);
    FILE* fw = fopen(path, "rb");
    if (!fw) {
        _snprintf(reason, 96, "Missing file: firmware\\%s", file);
        return BT_FW_MISSING;
    }
    _snprintf(path, sizeof(path), "%s\\%s_config.bin", folder, kFirmware[k].chip);
    FILE* config = fopen(path, "rb");

    u8 evt[260], head[24];
    const u16 chip = Command(send, 0xFC6D, NULL, 0, evt, 7, 1200) ? evt[6] + 1 : 2;
    const u32 size = FileSize(fw), configSize = FileSize(config);
    Part parts[kMaxParts + 1];
    int count = 0;
    if (size > sizeof(head) && ReadAt(fw, 0, head, sizeof(head))) {
        if (memcmp(head, "RTBTCore", 8) == 0) count = SectionParts(fw, size, head, chip, parts);
        else if (memcmp(head, "Realtech", 8) == 0) count = PatchParts(fw, size, head, chip, parts);
        else if (v.lmpSubversion == 0x1200) { // RTL8723A: plain file
            const Part whole = { fw, NULL, 0, size, 0 };
            parts[count++] = whole;
        }
    }
    bool ok = count > 0;
    if (ok) {
        LogInfo("[BT-FW] Loading %s (%u B, chip %u, %d parts) and %u B of settings.", file, size, chip, count, configSize);
        const Part settings = { config, NULL, 0, configSize, 0 };
        parts[count++] = settings;
        ok = Download(send, parts, count);
    }
    fclose(fw);
    if (config) fclose(config);
    _snprintf(reason, 96, "%s did not load", file);
    if (!ok) return BT_FW_FAILED;

    ok = false;
    for (int i = 0; i < 3 && !ok; ++i) {
        ok = Command(send, 0x0C03, NULL, 0, evt, 6, 1800);
        Sleep(150);
    }
    if (!ok || !BtChipset_ReadVersion(send, v)) return BT_FW_FAILED;
    reason[0] = '\0';
    return BT_FW_LOADED;
}
