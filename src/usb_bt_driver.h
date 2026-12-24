#pragma once

#include "bt_chipset_db.h"
#include "usb_bt_detector.h"

#include <xtl.h>

class AudioCapture;

static inline u16 BT_LE16(u16 v) {
    return static_cast<u16>((v >> 8) | (v << 8));
}

static inline u32 BT_LE32(u32 v) {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

static inline u16 BT_READ_LE16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

static inline u32 BT_READ_LE24(const u8* p) {
    return static_cast<u32>(p[0]) |
           (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16);
}

static const int kMaxBtScanDevices = 16;

struct BtDiscoveredDevice {
    u8   bdAddr[6];
    char macStr[18];
    char name[64];
    u32  classOfDevice;
    u8   pageScanRepMode;
    u16  clockOffset;
    signed char rssi;
    bool hasRssi;
    bool isAudioDevice;
    bool nameResolved;
    bool isBle;
    u8   bleAddrType;
};

enum BtFirmwareState {
    BT_FW_NOT_ATTEMPTED = 0,
    BT_FW_NOT_NEEDED    = 1,
    BT_FW_LOADED        = 2,
    BT_FW_MISSING       = 3,
    BT_FW_FAILED        = 4
};

enum BtDetectSource {
    BT_DETECT_NONE      = 0,
    BT_DETECT_CLASS     = 1,
    BT_DETECT_ALLOWLIST = 2
};

struct BtAdapterInfo {
    bool driverRegistered;
    bool usbAttached;
    bool hciReady;
    u16  vendorId;
    u16  productId;
    BtAdapterProfile profile;
    u8   hciVersion;
    u16  hciRevision;
    u8   lmpVersion;
    u16  manufacturerId;
    u16  lmpSubversion;
    u8   bdAddr[6];
    char macStr[18];
    char hciVersionStr[24];

    u8   matchedInterface;
    u8   matchedAltSetting;
    u8   matchedBy;
    u8   devClass;
    u8   devSubClass;
    u8   devProtocol;
    u8   intrInAddr;
    u16  intrInMaxPkt;
    u8   intrInInterval;
    bool hasBulkIn;
    u8   bulkInAddr;
    u16  bulkInMaxPkt;
    bool hasBulkOut;
    u8   bulkOutAddr;
    u16  bulkOutMaxPkt;

    u8   firmwareState;
    u8   preHciVersion;
    u8   preLmpVersion;
    u8   postHciVersion;
    u8   postLmpVersion;
    u16  preHciRevision;
    u16  preManufacturerId;
    u16  preLmpSubversion;
    u16  postHciRevision;
    u16  postManufacturerId;
    u16  postLmpSubversion;
    u32  quirks;
    u32  dropEvents;
    u32  dropAcl;
    u32  usbErrors;
    char chipsetFamily[24];
    char firmwareFile[64];
    char firmwareConfigFile[64];
    char statusText[96];
    char reasonText[96];
};

class UsbBtDriver {
public:
    UsbBtDriver();

    void BindAudioCapture(AudioCapture* capture);
    void SetAppsDir(const char* appsDir);
    void SetBleEnabled(bool enabled);
    void SetAudioQuality(u8 quality);
    void SetAudioLowLatency(bool enabled);
    void SetBootGuard(bool enabled, unsigned int seconds);
    bool IsBootGuardReady() const;
    void PauseForTitleChange(unsigned int ms);
    void SetColdPort(unsigned char ctrl, unsigned char port);
    bool GetLearnedPort(unsigned char& ctrl, unsigned char& port);
    bool Initialize();
    void Shutdown();

    bool StartBluetoothScan();
    void StopBluetoothScan();

    bool StartConnectDevice(const BtDiscoveredDevice& dev, bool manual = true);
    void DisconnectActiveDevice();
    void DisconnectControllerByMac(const char* macStr);
    void PauseAudioForTitleExit(unsigned int pauseMs);
    void SetStoredLinkKey(const u8 bdAddr[6], const u8 linkKey[16]);
    void ClearStoredLinkKey();
    void ClearStoredLinkKeyFor(const u8 bdAddr[6]);
    void SetSavedDeviceMeta(const u8 bdAddr[6], const char* name, u32 cod, u8 kind);
    void ClearSavedDeviceMeta(const u8 bdAddr[6]);
    bool ConsumeNewLinkKey(u8 outBdAddr[6], u8 outLinkKey[16]);
    void SetBleBond(const u8 bdAddr[6], const u8 bond[26]);
    bool ConsumeNewBleBond(u8 outBdAddr[6], u8 outBond[26]);

    bool IsStreamActive() const;
    int  GetConnectionState() const;
    void GetConnectedTargetMac(char* outMac, int outCap) const;

    bool IsAdapterConnected() const;
    bool IsAdapterReady() const;
    bool IsScanning() const;

void GetAdapterInfo(BtAdapterInfo& outInfo) const;
    int  GetDiscoveredDevices(BtDiscoveredDevice* outList, int maxCount) const;

    bool ConsumeAdapterStateChanged(DetectedBtDevice& outDev);

    void WorkerThreadLoop();

private:
    volatile LONG m_initialized;
    volatile LONG m_shuttingDown;
    volatile LONG m_titlePauseUntil;
    AudioCapture* m_audioCapture;
    bool          m_bootGuardEnabled;
    unsigned int  m_bootGuardSeconds;
};

void UsbdDpc_QueueAsync(void* dev, void* trb);
void UsbdDpc_CancelAsync(void* trb);
void UsbdDpc_CloseEndpoint(void* dev, void* trb, bool isDefault);
void UsbdDpc_RemoveComplete(void* dev);
long UsbdDpc_OpenDefaultEndpoint(void* dev, u32* outEp);
long UsbdDpc_OpenEndpoint(void* dev, u8 epType, u8 epAddr, u16 maxPkt, u8 interval, u32* outEp);
void UsbdDpc_DrainFromDpc();

bool BtDriver_GetLocalBdAddr(u8 outAddr[6]);
