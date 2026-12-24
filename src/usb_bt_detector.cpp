#include "usb_bt_detector.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

UsbBtDetector::UsbBtDetector() {
    memset(&m_current, 0, sizeof(m_current));
}

bool UsbBtDetector::Initialize() {
    LogInfo("Inicializando detector USB Bluetooth (clase HCI 0xE0/0x01/0x01)...");
    return true;
}

