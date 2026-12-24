#pragma once

#include "ble_gatt.h"

typedef bool (*BleLinkSendWaitFn)(u16 opcode, const u8* params, u8 paramLen,
                                  u8* outEvt, u16 outCap, u16* outLen,
                                  unsigned int timeoutMs);
void BleLink_SetTransport(bool (*sendHciCmd)(u16 opcode, const u8* params, u8 paramLen),
                          BleLinkSendWaitFn sendHciWait = 0);
void BleLink_StartScan();
void BleLink_StopScan();
bool BleLink_OnHciEvent(const u8* evt, u16 len);
bool BleLink_IsScanning();
int  BleLink_GetFoundCount();
const BleAdvInfo* BleLink_GetFound(int index);
void BleLink_Reset();
