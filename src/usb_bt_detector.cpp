#include "usb_bt_detector.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

UsbBtDetector::UsbBtDetector() {
    memset(&m_current, 0, sizeof(m_current));
}

bool UsbBtDetector::Initialize() {
    
    return true;
}

