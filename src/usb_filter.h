#pragma once

#include "bt_chipset_db.h"

bool UsbFilter_IsKnownGamepadVid(u16 vid);

bool UsbFilter_IsColdBoot24GHzAllowlisted(u16 vid, u16 pid);

bool UsbFilter_IsColdBootHidControllerAllowlisted(u16 vid, u16 pid);

bool UsbFilter_IsAicSemiStorage(u16 vid, u16 pid, u8 devClass);

bool UsbFilter_ShouldClaim(u16 vid, u16 pid, u8 devClass, u8 ifClass, u8 ifSubClass, u8 ifProtocol, u8 ifNumber,
                           bool genericMode, bool isNotedAudio, bool usbdSecPatchActive);
