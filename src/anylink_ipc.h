#pragma once

// Interface between the plugin and the Manager. The Manager resolves the
// exports by ordinal (see AnyLink360.def) and refuses another version.

#define ANYLINK_IPC_VERSION     0x00070000u
#define ANYLINK_MAX_DEVICES     16

enum AnyLinkOrdinal {
    ANYLINK_ORD_GET_VERSION   = 1,
    ANYLINK_ORD_GET_STATUS    = 2,
    ANYLINK_ORD_START_SCAN    = 3,
    ANYLINK_ORD_STOP_SCAN     = 4,
    ANYLINK_ORD_CONNECT       = 5,
    ANYLINK_ORD_DISCONNECT    = 6,
    ANYLINK_ORD_SET_VOLUME    = 7,
    ANYLINK_ORD_SET_MUTE      = 8,
    ANYLINK_ORD_FORGET        = 12,
    ANYLINK_ORD_PREPARE_EXIT  = 42,
    ANYLINK_ORD_SET_VIBRATION = 52
};

struct AnyLinkDevice {
    char name[64];
    char mac[18];
    unsigned char kind;      // BtDeviceKind
    unsigned char saved;
    unsigned char connected;
    unsigned char player;    // 1..4, 0 = none
};

struct AnyLinkStatus {
    unsigned char dongle;    // adapter plugged in
    unsigned char ready;     // adapter started
    unsigned char scanning;
    unsigned char connecting;
    unsigned char streaming; // Bluetooth sound is playing
    unsigned char safeMode;
    unsigned char volume;    // 0..100
    unsigned char muted;
    unsigned char vibration; // 0..100
    unsigned char deviceCount;
    char problem[96];        // empty when all is well
    char report[320];        // for a problem report: the dongle and its errors, no names or addresses
    AnyLinkDevice devices[ANYLINK_MAX_DEVICES];
};
