#pragma once

#include "bt_chipset_db.h"

static const int HCI_USB_MAX_ACL_PACKET_BYTES = 1024 + 4;
static const int HCI_USB_MAX_CFG_DESC_BYTES   = 512;
static const int HCI_USB_EVT_ACCUM_BYTES      = 300;

enum HciUsbMatchSource {
    HCI_USB_MATCH_NONE      = 0,
    HCI_USB_MATCH_CLASS     = 1,
    HCI_USB_MATCH_ALLOWLIST = 2
};

enum HciUsbEndpointType {
    HCI_USB_EP_CONTROL     = 0,
    HCI_USB_EP_BULK        = 2,
    HCI_USB_EP_INTERRUPT   = 3
};

struct HciUsbIfInfo {
    u8  valid;
    u8  interfaceNumber;
    u8  alternateSetting;
    u8  interfaceClass;
    u8  interfaceSubClass;
    u8  interfaceProtocol;
    u8  matchedBy;
    u8  hasIntrIn;
    u8  hasBulkIn;
    u8  hasBulkOut;
    u8  intrInAddr;
    u8  intrInInterval;
    u16 intrInMaxPkt;
    u8  bulkInAddr;
    u16 bulkInMaxPkt;
    u8  bulkOutAddr;
    u16 bulkOutMaxPkt;
};

struct HciUsbAclReassembler {
    u8  buf[HCI_USB_MAX_ACL_PACKET_BYTES];
    u16 len;
    u32 skipBytes;
    u32 packets;
    u32 droppedOversize;
    u32 droppedBad;
    u32 resets;
};

struct HciUsbEvtReassembler {
    u8  buf[HCI_USB_EVT_ACCUM_BYTES];
    u16 len;
    u32 droppedBad;
};

typedef void (*HciUsbAclEmitFn)(void* ctx, const u8* packet, u16 len);
typedef void (*HciUsbEvtEmitFn)(void* ctx, const u8* evt, u16 len);

void HciUsb_InitIfInfo(HciUsbIfInfo* info);
bool HciUsb_IsAllowlistedAdapter(u16 vid, u16 pid);
u32  HciUsb_AllowlistQuirks(u16 vid, u16 pid);

bool HciUsb_IsExcludedInterface(u16 vid, u16 pid, u8 devClass, u8 devSub, u8 devProto,
                                u8 ifClass, u8 ifSub, u8 ifProto,
                                bool allowMicrosoftHidOrXid);

bool HciUsb_MatchesInterface(u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                             u8 altSetting, u8* outSource);

bool HciUsb_ParseConfigDescriptor(const u8* cfg, u16 len, u16 vid, u16 pid,
                                  u8 wantIf, u8 wantAlt, HciUsbIfInfo* out);
bool HciUsb_ValidateAllowlistInterface(const HciUsbIfInfo& info, u16 vid, u16 pid);

u32 HciUsb_CommandTimeoutMs(u16 opcode, u32 quirks, u32 overrideMs);

void HciUsb_AclReasmFeed(HciUsbAclReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbAclEmitFn emit, void* ctx);

void HciUsb_EvtReasmReset(HciUsbEvtReassembler* r);
void HciUsb_EvtReasmFeed(HciUsbEvtReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbEvtEmitFn emit, void* ctx);
