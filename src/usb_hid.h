#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

class AudioCapture;

static const int HID_USB_MAX_SLOTS = 4;

struct HidUsbStatus {
    u8  attached;
    u8  ready;
    u8  kind;
    u8  brand;
    u8  model;
    u8  hidProtocol;
    u8  transport;
    u8  ifNum;
    u8  protocol;
    u8  epAddr;
    u8  interval;
    u8  battery;
    u8  index;
    u8  count;
    u8  gamepadCount;
    u8  slotMask;
    u16 vid;
    u16 pid;
    u16 maxPacket;
    u16 reportLen;
    u32 reports;
    u32 lastReportMs;
    u32 dropped;
    HidPadState      pad;
    HidKeyboardState keyboard;
    HidMouseState    mouse;
    char name[48];
    char lastError[96];
};

bool HidUsb_Initialize();
void HidUsb_Shutdown();
void HidUsb_TickPassive();

bool HidUsb_MatchInterface(const u8* ifDesc, const void* devDesc);
bool HidUsb_HasPendingMatchEx(u16 vid, u16 pid, bool* outAllowComposite, bool* outIsHidOrXid);
void HidUsb_DiscardPendingMatch(u16 vid, u16 pid);
void HidUsb_NoteAudioDevice(u16 vid, u16 pid);
void HidUsb_AddDevice(void* device);
void HidUsb_RemoveDevice(void* device);
bool HidUsb_IsDevice(void* device);
bool HidUsb_HasActiveVidPid(u16 vid, u16 pid);

bool HidUsb_GetGamepadStateSlot(u32 index, HidPadState& out);
bool HidUsb_IsSlotGamepadReady(u32 index);
bool HidUsb_ConsumeSlotGuidePressed(u32 index);
void HidUsb_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx);

void HidUsb_SetEnabled(bool enabled);
bool HidUsb_IsEnabled();
