#include "usb_hci_core.h"

#include <string.h>

namespace {

struct HciAllowEntry {
    u16 vid;
    u16 pid;
    u32 quirks;
    u8  familyHint;
    const char* name;
};

const HciAllowEntry kAllow[] = {
    { 0x0BDA, 0x8771, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "Realtek RTL8761B/BU (0BDA:8771)" },
    { 0x2B89, 0x6275, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "UGREEN Bluetooth 5.0 RTL8761BU (2B89:6275)" },
    { 0x0BDA, 0xB00C, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "Realtek RTL8761BU (0BDA:B00C)" },
    { 0x0A12, 0x0001, BT_QUIRK_CSR_FAKE_CLONE | BT_QUIRK_FIXUP_BUFFER_SIZE |
                      BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 1, "CSR8510 / clone 4.0 (0A12:0001)" },
    { 0x33FA, 0x0001, BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND, 5, "Barrot BR8041/BR8651 (33FA:0001)" },
    { 0x33FA, 0x0010, BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND, 5, "Barrot BR8554 (33FA:0010)" },
    { 0x10D7, 0xB012, BT_QUIRK_ACTIONS_ATS2851 | BT_QUIRK_FIXUP_BUFFER_SIZE |
                      BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "Actions ATS2851 (10D7:B012)" },
};

static u16 Le16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

static const HciAllowEntry* FindAllowEntry(u16 vid, u16 pid) {
    const unsigned int n = sizeof(kAllow) / sizeof(kAllow[0]);
    for (unsigned int i = 0; i < n; ++i) {
        if (kAllow[i].vid == vid && kAllow[i].pid == pid) return &kAllow[i];
    }
    return NULL;
}

static void ConsiderInterface(const HciUsbIfInfo& cur, u16 vid, u16 pid,
                              u8 wantIf, u8 wantAlt, HciUsbIfInfo& best, int& bestScore) {
    const bool excluded = HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u,
                                                     cur.interfaceClass, cur.interfaceSubClass,
                                                     cur.interfaceProtocol, false);
    if (excluded) return;
    const bool classMatch = (cur.interfaceClass == 0xE0u && cur.interfaceSubClass == 0x01u &&
                             cur.interfaceProtocol == 0x01u);
    const bool allowMatch = HciUsb_IsAllowlistedAdapter(vid, pid);
    if (!classMatch && !allowMatch) return;
    if (!cur.hasIntrIn) return;
    if (!classMatch && allowMatch) {
        if (!cur.hasBulkIn || !cur.hasBulkOut) return;
    }
    if (wantIf != 0xFFu && cur.interfaceNumber != wantIf) return;

    int score = 0;
    if (classMatch) score += 16;
    if (allowMatch) score += 4;
    if (wantIf != 0xFFu && cur.interfaceNumber == wantIf) score += 12;
    if (wantAlt != 0xFFu && cur.alternateSetting == wantAlt) score += 12;
    if (cur.hasBulkIn) score += 8;
    if (cur.hasBulkOut) score += 8;
    if (cur.hasIntrIn) score += 2;
    if (cur.alternateSetting == 0u) score += 1;
    if (score > bestScore) {
        best = cur;
        best.valid = 1u;
        best.matchedBy = classMatch ? static_cast<u8>(HCI_USB_MATCH_CLASS)
                                    : static_cast<u8>(HCI_USB_MATCH_ALLOWLIST);
        bestScore = score;
    }
}

}

bool HciUsb_IsAllowlistedAdapter(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false;
    if (FindAllowEntry(vid, pid) != NULL) return true;
    return IsKnownBtAdapter(vid, pid);
}

u32 HciUsb_AllowlistQuirks(u16 vid, u16 pid) {
    u32 q = 0u;
    const HciAllowEntry* e = FindAllowEntry(vid, pid);
    if (e) q |= e->quirks;
    return q;
}

bool HciUsb_IsExcludedInterface(u16 vid, u16 pid, u8 devClass, u8 devSub, u8 devProto,
                                u8 ifClass, u8 ifSub, u8 ifProto,
                                bool allowMicrosoftHidOrXid) {
    (void)devSub; (void)devProto; (void)ifSub; (void)ifProto;
    if (vid == 0x045Eu && !allowMicrosoftHidOrXid) return true;
    if (devClass == 0x08u || ifClass == 0x08u) return true;
    if (devClass == 0x09u || ifClass == 0x09u) return true;
    if (ifClass == 0x03u || ifClass == 0x01u) return true;
    if (devClass == 0x01u || devClass == 0x09u) return true;
    return false;
}

bool HciUsb_MatchesInterface(u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                             u8 altSetting, u8* outSource) {
    (void)altSetting;
    if (vid == 0x045Eu) return false;
    if (HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u, ifClass, ifSub, ifProto, false)) {
        return false;
    }
    if (ifClass == 0xE0u && ifSub == 0x01u && ifProto == 0x01u) {
        if (outSource) *outSource = static_cast<u8>(HCI_USB_MATCH_CLASS);
        return true;
    }
    if (HciUsb_IsAllowlistedAdapter(vid, pid)) {
        if (outSource) *outSource = static_cast<u8>(HCI_USB_MATCH_ALLOWLIST);
        return true;
    }
    return false;
}

void HciUsb_InitIfInfo(HciUsbIfInfo* info) {
    if (!info) return;
    memset(info, 0, sizeof(*info));
    info->interfaceNumber = 0xFFu;
    info->alternateSetting = 0xFFu;
}

bool HciUsb_ValidateAllowlistInterface(const HciUsbIfInfo& info, u16 vid, u16 pid) {
    if (!info.valid) return false;
    if (HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u, info.interfaceClass,
                                   info.interfaceSubClass, info.interfaceProtocol, false)) {
        return false;
    }
    return info.hasIntrIn && info.hasBulkIn && info.hasBulkOut;
}

bool HciUsb_ParseConfigDescriptor(const u8* cfg, u16 len, u16 vid, u16 pid,
                                  u8 wantIf, u8 wantAlt, HciUsbIfInfo* out) {
    if (!out) return false;
    HciUsb_InitIfInfo(out);
    if (!cfg || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return false;
    u16 total = Le16(cfg + 2u);
    if (total < 9u || total > len) total = len;

    HciUsbIfInfo cur;
    HciUsb_InitIfInfo(&cur);
    bool hasCur = false;
    HciUsbIfInfo best;
    HciUsb_InitIfInfo(&best);
    int bestScore = -1;

    u16 off = cfg[0];
    while (off + 2u <= total) {
        const u8 dlen = cfg[off];
        const u8 dtype = cfg[off + 1u];
        if (dlen < 2u || static_cast<u32>(off) + dlen > total) break;
        if (dtype == 0x04u && dlen >= 9u) {
            if (hasCur) {
                ConsiderInterface(cur, vid, pid, wantIf, wantAlt, best, bestScore);
            }
            HciUsb_InitIfInfo(&cur);
            cur.interfaceNumber  = cfg[off + 2u];
            cur.alternateSetting = cfg[off + 3u];
            cur.interfaceClass   = cfg[off + 5u];
            cur.interfaceSubClass = cfg[off + 6u];
            cur.interfaceProtocol = cfg[off + 7u];
            hasCur = true;
        } else if (dtype == 0x05u && dlen >= 7u && hasCur) {
            const u8 epAddr = cfg[off + 2u];
            const u8 epAttr = cfg[off + 3u];
            const u16 maxPkt = static_cast<u16>(Le16(cfg + off + 4u) & 0x07FFu);
            const u8 interval = cfg[off + 6u];
            const u8 epType = static_cast<u8>(epAttr & 0x03u);
            const bool isIn = (epAddr & 0x80u) != 0u;
            if (epType == 0x03u && isIn) {
                cur.hasIntrIn = 1u;
                cur.intrInAddr = epAddr;
                cur.intrInMaxPkt = maxPkt;
                cur.intrInInterval = interval;
            } else if (epType == 0x02u && isIn) {
                cur.hasBulkIn = 1u;
                cur.bulkInAddr = epAddr;
                cur.bulkInMaxPkt = maxPkt;
            } else if (epType == 0x02u && !isIn) {
                cur.hasBulkOut = 1u;
                cur.bulkOutAddr = epAddr;
                cur.bulkOutMaxPkt = maxPkt;
            }
        }
        off = static_cast<u16>(off + dlen);
    }
    if (hasCur) {
        ConsiderInterface(cur, vid, pid, wantIf, wantAlt, best, bestScore);
    }
    if (best.valid) {
        *out = best;
        return true;
    }
    return false;
}

u32 HciUsb_CommandTimeoutMs(u16 opcode, u32 quirks, u32 overrideMs) {
    u32 t = 800u;
    switch (opcode) {
        case 0x0C03u:
            t = 2000u;
            break;
        case 0x1001u:
        case 0x1009u:
        case 0x1005u:
            t = 1200u;
            break;
        case 0x0405u:
        case 0x0406u:
        case 0x0409u:
            t = 1800u;
            break;
        case 0x0401u:
            t = 2500u;
            break;
        default:
            break;
    }
    if ((quirks & BT_QUIRK_SLOW_CMD) != 0) {
        t += 600u;
        if (t > 4500u) t = 4500u;
    }
    if (opcode == 0xFC20u) {
        if (overrideMs > 3000u && overrideMs < 10000u) t = overrideMs;
        else t = 3000u;
    } else if (overrideMs >= 100u) {
        if (overrideMs > 10000u) overrideMs = 10000u;
        t = overrideMs;
    }
    return t;
}

static bool HciCore_AllZero(const u8* p, u16 n) {
    for (u16 i = 0u; i < n; ++i) {
        if (p[i] != 0u) return false;
    }
    return true;
}

void HciUsb_AclReasmFeed(HciUsbAclReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbAclEmitFn emit, void* ctx) {
    if (!r || !chunk || chunkLen == 0u) return;
    const u16 cap = static_cast<u16>(sizeof(r->buf));
    u16 pos = 0u;
    while (pos < chunkLen) {
        if (r->skipBytes > 0u) {
            u32 avail = static_cast<u32>(chunkLen - pos);
            u32 take = (avail < r->skipBytes) ? avail : r->skipBytes;
            r->skipBytes -= take;
            pos = static_cast<u16>(pos + take);
            if (r->skipBytes > 0u) break;
            continue;
        }
        if (r->len == 0u) {
            while (pos < chunkLen && chunk[pos] == 0x00u) ++pos;
            if (pos >= chunkLen) break;
        }
        if (r->len < cap) {
            u16 room = static_cast<u16>(cap - r->len);
            u16 avail = static_cast<u16>(chunkLen - pos);
            u16 take = (avail < room) ? avail : room;
            memcpy(r->buf + r->len, chunk + pos, take);
            r->len = static_cast<u16>(r->len + take);
            pos = static_cast<u16>(pos + take);
        }
        while (r->len >= 4u) {
            const u16 handleFlags = Le16(r->buf);
            const u16 aclLen = Le16(r->buf + 2u);
            if (handleFlags == 0u && aclLen == 0u) {
                if (!HciCore_AllZero(r->buf, r->len)) ++r->droppedBad;
                r->len = 0u;
                break;
            }
            if (aclLen == 0u) {
                ++r->droppedBad;
                r->len = 0u;
                break;
            }
            const u32 total = static_cast<u32>(4u) + static_cast<u32>(aclLen);
            if (aclLen > static_cast<u16>(HCI_USB_MAX_ACL_PACKET_BYTES - 4)) {
                ++r->droppedOversize;
                const u32 have = static_cast<u32>(r->len);
                if (total <= have) {
                    const u16 remain = static_cast<u16>(have - total);
                    if (remain > 0u) memmove(r->buf, r->buf + total, remain);
                    r->len = remain;
                } else {
                    r->skipBytes = total - have;
                    r->len = 0u;
                }
                break;
            }
            if (static_cast<u32>(r->len) < total) break;
            if (emit) emit(ctx, r->buf, static_cast<u16>(total));
            ++r->packets;
            const u16 remain = static_cast<u16>(static_cast<u32>(r->len) - total);
            if (remain > 0u) memmove(r->buf, r->buf + total, remain);
            r->len = remain;
        }
        if (r->len > 0u && r->len < 4u && HciCore_AllZero(r->buf, r->len)) {
            r->len = 0u;
        }
        if (r->len == cap && pos < chunkLen) {
            ++r->droppedBad;
            r->len = 0u;
            break;
        }
        if (pos == 0u && r->len == 0u && r->skipBytes > 0u) break;
    }
}

void HciUsb_EvtReasmReset(HciUsbEvtReassembler* r) {
    if (!r) return;
    r->len = 0u;
}

void HciUsb_EvtReasmFeed(HciUsbEvtReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbEvtEmitFn emit, void* ctx) {
    if (!r || !chunk || chunkLen == 0u) return;
    if (r->len == 0u) {
        while (chunkLen > 0u && chunk[0] == 0x00u) {
            ++chunk;
            --chunkLen;
        }
        if (chunkLen == 0u) return;
    }
    const u16 cap = static_cast<u16>(sizeof(r->buf));
    if (static_cast<u32>(r->len) + static_cast<u32>(chunkLen) > cap) {
        r->len = 0u;
        ++r->droppedBad;
        return;
    }
    memcpy(r->buf + r->len, chunk, chunkLen);
    r->len = static_cast<u16>(r->len + chunkLen);

    while (r->len >= 1u) {
        if (r->buf[0] == 0x00u) {
            const u16 remainZero = static_cast<u16>(r->len - 1u);
            if (remainZero > 0u) memmove(r->buf, r->buf + 1u, remainZero);
            r->len = remainZero;
            continue;
        }
        if (r->len < 2u) break;
        const u16 expected = static_cast<u16>(2u + static_cast<u16>(r->buf[1]));
        if (expected < 3u || expected > cap) {
            r->len = 0u;
            ++r->droppedBad;
            break;
        }
        if (r->len < expected) break;
        if (emit) emit(ctx, r->buf, expected);
        const u16 remain = static_cast<u16>(r->len - expected);
        if (remain > 0u) memmove(r->buf, r->buf + expected, remain);
        r->len = remain;
    }
}
