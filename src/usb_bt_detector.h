#pragma once

#include "bt_chipset_db.h"

static const u8 USB_CLASS_WIRELESS       = 0xE0;
static const u8 USB_SUBCLASS_RF          = 0x01;
static const u8 USB_PROTOCOL_BLUETOOTH   = 0x01;

static const u16 USB_VID_MICROSOFT       = 0x045E;

struct DetectedBtDevice {
    bool connected;
    u16 vendorId;
    u16 productId;
    u8 usbPort;
    BtAdapterProfile profile;
};

class UsbBtDetector {
public:
    UsbBtDetector();

    bool Initialize();

    const DetectedBtDevice& GetCurrentDevice() const { return m_current; }

private:
    DetectedBtDevice m_current;
};
