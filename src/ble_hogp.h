#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

typedef bool (*BleHogpSendHciCmdFn)(u16 opcode, const u8* params, u8 paramLen);
typedef bool (*BleHogpSendL2capFn)(u16 aclHandle, u16 cid, const u8* data, u16 len);
typedef bool (*BleHogpSendHciWaitFn)(u16 opcode, const u8* params, u8 paramLen,
                                     u8* outEvt, u16 outCap, u16* outLen,
                                     unsigned int timeoutMs);

void BleHogp_SetTransport(BleHogpSendHciCmdFn sendCmd,
                          BleHogpSendL2capFn sendL2cap,
                          BleHogpSendHciWaitFn sendWait);

void BleHogp_Reset();
bool BleHogp_StartConnect(const u8 addr[6], u8 addrType, bool isSteam = false, const char* peerName = 0);
bool BleHogp_IsConnecting();
bool BleHogp_IsConnected();
bool BleHogp_IsHandle(u16 handle);
bool BleHogp_GetConnectedMac(char outMac[18]);
bool BleHogp_GetDisplayName(char outName[64]);
u32  BleHogp_GetReportCount();
bool BleHogp_OnHciEvent(const u8* evt, u16 len);
void BleHogp_OnAclPacket(u16 handle, u8 pbFlag, const u8* payload, u16 len);
void BleHogp_Tick(u32 elapsedMs);

bool BleHogp_GetPadState(HidPadState& out);
bool BleHogp_IsPadReady();
bool BleHogp_IsReconnectSuppressed();
bool BleHogp_ConsumeGuidePressed();
void BleHogp_SetRumble(u16 left, u16 right);
void BleHogp_RequestDisconnect();

static const u32 kBleBondLen = 26u;
void BleHogp_SetBond(const u8 addr[6], const u8 bond[kBleBondLen]);
void BleHogp_ClearBond(const u8* addr);
bool BleHogp_ConsumeNewBond(u8 addr[6], u8 bond[kBleBondLen]);
