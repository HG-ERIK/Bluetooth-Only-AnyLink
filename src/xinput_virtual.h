#pragma once

#include "bt_chipset_db.h"

bool Xv_Initialize();
void Xv_Shutdown();

void Xv_Tick();

void Xv_SetEnabled(bool enabled);
void Xv_SetVibrationScale(u8 percent);

void Xv_SetXbox1ModeEnabled(bool enabled);
void Xv_OnTitleChanged();

static const u8 XV_SRC_NONE    = 0;
static const u8 XV_SRC_USB     = 1;
static const u8 XV_SRC_BT      = 2;
static const u8 XV_SRC_BLE     = 4;
u8   Xv_GetPlayerForSource(u8 sourceType, u8 sourceSlot);
int  Xv_CallXamBind(u32 uid, u32 ctx, u8 category, u8 disconnect, u8* outUser);
u32  Xv_GetActiveCount();

