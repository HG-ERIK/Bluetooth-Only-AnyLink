#include "usb_filter.h"
#include "hid_parse.h"

static bool UsbFilter_Is24GHzDongle(u16 vid, u16 pid, u8 devClass) {
    if (vid == 0x045Eu) return false;
    if (vid == 0x2563u && pid == 0x0404u) return true;
    if (vid == 0x3537u &&
        (pid == 0x100Au || pid == 0x100Bu || pid == 0x100Cu ||
         pid == 0x1034u || pid == 0x1035u || pid == 0x103Eu || pid == 0x10B8u)) {
        return true;
    }
    if (vid == 0x04B4u && pid == 0x2412u) return true;
    if (vid == 0x37D7u &&
        (pid == 0x2401u || pid == 0x2501u || pid == 0x2502u)) {
        return true;
    }
    if (vid == 0x20BCu &&
        (pid == 0x5134u || pid == 0x514Au || pid == 0x5500u || pid == 0x9100u)) {
        return true;
    }
    if (vid == 0x2F24u) return true;
    if (vid == 0x2DC8u &&
        (pid == 0x3106u || pid == 0x3107u || pid == 0x3109u || pid == 0x310Au)) {
        return true;
    }
    if (devClass == 0xEFu) return true;
    return false;
}

bool UsbFilter_IsColdBoot24GHzAllowlisted(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false;
    if (vid == 0x2563u && pid == 0x0404u) return true;
    if (vid == 0x3537u &&
        (pid == 0x100Au || pid == 0x100Bu || pid == 0x100Cu ||
         pid == 0x1034u || pid == 0x1035u || pid == 0x103Eu || pid == 0x10B8u)) {
        return true;
    }
    if (vid == 0x04B4u && pid == 0x2412u) return true;
    if (vid == 0x37D7u &&
        (pid == 0x2401u || pid == 0x2501u || pid == 0x2502u)) {
        return true;
    }
    if (vid == 0x20BCu &&
        (pid == 0x5134u || pid == 0x514Au || pid == 0x5500u || pid == 0x9100u)) {
        return true;
    }
    if (vid == 0x2DC8u &&
        (pid == 0x3106u || pid == 0x3107u || pid == 0x3109u || pid == 0x310Au)) {
        return true;
    }
    return false;
}

bool UsbFilter_IsColdBootHidControllerAllowlisted(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false;
    if (vid == 0x2357u) return false;
    switch (vid) {
        case 0x054Cu:
            return pid == 0x0268u || pid == 0x05C4u || pid == 0x09CCu ||
                   pid == 0x0CE6u || pid == 0x0DF2u;
        case 0x057Eu:
            return pid == 0x2009u || pid == 0x2006u || pid == 0x2007u ||
                   pid == 0x0330u || pid == 0x0337u;
        case 0x28DEu:
            return pid == 0x1102u;
        case 0x0F0Du:
        case 0x20D6u:
        case 0x24C6u:
        case 0x2DC8u:
        case 0x2563u:
        case 0x0E6Fu:
        case 0x0738u:
        case 0x1532u:
        case 0x20BCu:
        case 0x11C1u:
        case 0x2F24u:
        case 0x37D7u:
        case 0x0C12u:
        case 0x0925u:
        case 0x0810u:
        case 0x0E8Fu:
        case 0x1BADu:
            return true;
        default:
            return false;
    }
}

bool UsbFilter_IsAicSemiStorage(u16 vid, u16 pid, u8 devClass) {
    if (vid == 0x368Bu && pid == 0x8D81u) {
        return (devClass == 0x08u || devClass == 0x00u || devClass == 0xEFu);
    }
    if (vid == 0xA69Cu &&
        (pid == 0x5721u || pid == 0x5723u || pid == 0x5724u)) {
        return true;
    }
    return false;
}

bool UsbFilter_IsKnownGamepadVid(u16 vid) {
    switch (vid) {
        case 0x28DEu:
        case 0x054Cu:
        case 0x045Eu:
        case 0x057Eu:
        case 0x0925u:
        case 0x0E8Fu:
        case 0x2DC8u:
        case 0x3537u:
        case 0x1949u:
        case 0x0F0Du:
        case 0x20D6u:
        case 0x24C6u:
        case 0x0E6Fu:
        case 0x0738u:
        case 0x1BADu:
        case 0x2563u:
        case 0x0079u:
        case 0x0810u:
        case 0x1532u:
        case 0x2F24u:
        case 0x37D7u:
        case 0x20BCu:
        case 0x11C1u:
        case 0x044Fu:
        case 0x046Du:
        case 0x11C0u:
        case 0x12BDu:
        case 0x12BAu:
        case 0x2E8Au:
        case 0x0C12u:
        case 0x16C0u:
        case 0x04B4u:
        case 0x2E95u:
            return true;
        default:
            return false;
    }
}

bool UsbFilter_ShouldClaim(
    u16 vid, u16 pid,
    u8 devClass,
    u8 ifClass, u8 ifSubClass, u8 ifProtocol, u8 ifNumber,
    bool genericMode,
    bool isNotedAudio,
    bool usbdSecPatchActive) {
    const bool isXinput = (ifClass == 0xFFu && ifSubClass == 0x5Du && ifProtocol == 0x01u);
    const bool isXid = (ifClass == 0x58u && ifSubClass == 0x42u);

    if (vid == 0x045Eu && !isXid && ifClass != 0x03u) {
        return false;
    }
    if (vid == 0x05ACu) return false;

    if (vid == 0x28DEu) {
        if (ifClass != 0x03u) return false;
        if (pid == 0x1102u) return ifNumber == 2u;
        if (pid == 0x1142u) return ifNumber >= 1u && ifNumber <= 4u;
        return false;
    }
    const bool x360HidPad = (ifClass == 0x03u) && Hid_IsXbox360HidPad(vid, pid);
    if (vid == 0x057Eu && pid == 0x2009u && ifNumber != 0u) return false;

    if (vid == 0x04B4u && pid == 0x2412u && ifClass == 0x03u) {
        return (ifNumber == 2u);
    }
    if (vid == 0x37D7u && ifClass == 0x03u) {
        return (ifNumber == 1u || ifNumber == 2u);
    }

    if (devClass == 0x08u || ifClass == 0x08u) return false;
    if (devClass == 0x09u || ifClass == 0x09u) return false;
    if (devClass == 0xEFu && !isXinput && ifClass != 0x03u) return false;
    if (devClass == 0x01u || ifClass == 0x01u) return false;
    if (ifClass == 0xE0u) return false;
    if (isNotedAudio && !(Hid_IsXbox360HidPad(vid, pid) && ifClass == 0x03u)) {
        return false;
    }

    if (isXinput) {
        if (usbdSecPatchActive && !UsbFilter_Is24GHzDongle(vid, pid, devClass)) return false;
    } else if (!isXid) {
        if (ifClass != 0x03u) return false;
    }

    if (!isXinput && !isXid) {
        if (x360HidPad) return true;
        const bool isKbm = ((ifSubClass == 0x01u || ifSubClass == 0x00u) &&
                            (ifProtocol == 0x01u || ifProtocol == 0x02u));
        if (isKbm) {
            return false;
        }
        const bool known = UsbFilter_IsKnownGamepadVid(vid);
        if (!known && !genericMode) return false;
        if (ifNumber != 0u && UsbFilter_Is24GHzDongle(vid, pid, 0u)) {
            return false;
        }
        if (ifSubClass != 0x00u && ifSubClass != 0x01u) {
            if (!genericMode) return false;
        }
    }

    return true;
}
