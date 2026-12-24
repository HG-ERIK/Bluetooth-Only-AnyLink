#pragma once

// AnyLink 360 Fase E2 - logica pura de USB Ethernet (sin dependencias de Xbox 360).
// Se comparte entre el plugin (MSVC PPC) y las pruebas host (g++/cl).
// Referencia de protocolo: NetUsb360 / CUsbEnet (GPL-2.0), proferabg y marcusisdahl.

#include <stdint.h>
#include <stddef.h>

struct UsbEnetRxFrame {
    const uint8_t* data;
    uint32_t       length;
    uint32_t       flags;
};

enum UsbEnetHookKind {
    USBENET_HOOK_INVALID = 0,
    USBENET_HOOK_PROLOGUE = 1,
    USBENET_HOOK_THUNK16 = 2,
    USBENET_HOOK_BRANCH4 = 3
};

struct UsbEnetHookEntryInfo {
    int  kind;
    bool chainable16;     // thunk absoluto PowerPC de 16 bytes (se puede encadenar)
    bool branch4;         // b/bl de 4 bytes (fail-closed)
    bool plausiblePrologue;
};

// Helpers puros de identificacion de chipsets USB Ethernet (Linux r8152.c,
// ax88179_178a.c, asix_devices.c y NetUsb360).
// Regla de seguridad absoluta: VID 0x045E (Microsoft) queda SIEMPRE excluido.
static inline bool UsbEnetLogic_IsAx88179FamilyId(uint16_t vid, uint16_t pid) {
    if (vid == 0x0B95u && pid == 0x1790u) return true; // ASIX AX88179 / 179A / 179B / 772D / 279
    if (vid == 0x04B4u && pid == 0x3610u) return true; // Cypress GX3 SuperSpeed Gigabit
    if (vid == 0x2001u && pid == 0x4A00u) return true; // D-Link DUB-1312
    if (vid == 0x0DF6u && pid == 0x0072u) return true; // Sitecom LN-032
    if (vid == 0x04E8u && pid == 0xA100u) return true; // Samsung USB 3.0 Ethernet
    if (vid == 0x17EFu && pid == 0x304Bu) return true; // Lenovo OneLinkDock Gigabit
    if (vid == 0x050Du && pid == 0x0128u) return true; // Belkin B2B128
    if (vid == 0x0930u && pid == 0x0A13u) return true; // Toshiba USB 3.0 GBit
    if (vid == 0x0711u && pid == 0x0179u) return true; // MCT U3-A9003
    if (vid == 0x07C9u && (pid == 0x000Eu || pid == 0x000Fu || pid == 0x0010u)) return true; // Allied Telesis AT-UMC2000/200/SP
    return false;
}

// Normaliza la revision mayor (0x0100=AX88179, 0x0200=AX88179A/B,
// 0x0300=AX88772D, 0x0400=AX88279). Cubre sub-revisiones como 0x0201 sin
// rechazarlas y falla cerrado (>= 0x0500 -> 0).
static inline uint16_t UsbEnetLogic_Ax179MajorRevision(uint16_t vid, uint16_t bcdDevice) {
    const uint16_t major = static_cast<uint16_t>(bcdDevice & 0xFF00u);
    if (vid == 0x0B95u) {
        if (major == 0x0100u || major == 0x0200u || major == 0x0300u || major == 0x0400u) {
            return major;
        }
        return 0u;
    }
    if (major == 0x0200u || major == 0x0300u || major == 0x0400u) return major;
    if (major < 0x0200u) return 0x0100u; // OEMs AX88179 con bcdDevice 0x0001 / 0x0100
    return 0u;
}

static inline bool UsbEnetLogic_IsAx88178Id(uint16_t vid, uint16_t pid) {
    if (vid == 0x0B95u && pid == 0x1780u) return true; // ASIX AX88178 (original devkit)
    if (vid == 0x08DDu && pid == 0x0114u) return true; // Billionton GUSB2AM-1G-B
    if (vid == 0x0411u && pid == 0x006Eu) return true; // Buffalo LUA-U2-GT
    if (vid == 0x0DF6u && (pid == 0x0056u || pid == 0x061Cu)) return true; // Sitecom LN-031 / LN-028
    if (vid == 0x0789u && pid == 0x0160u) return true; // Logitec LAN-GTJ/U2A
    if (vid == 0x1737u && pid == 0x0039u) return true; // Linksys USB1000
    if (vid == 0x04BBu && pid == 0x0930u) return true; // IO-DATA ETG-US2
    if (vid == 0x050Du && pid == 0x5055u) return true; // Belkin F5D5055
    if (vid == 0x14EAu && pid == 0xAB11u) return true; // Abocom Gigabit
    return false;
}

static inline bool UsbEnetLogic_IsRtl8153FamilyId(uint16_t vid, uint16_t pid) {
    if (vid == 0x0BDAu && pid == 0x8153u) return true; // Realtek RTL8153 / RTL8153B
    if (vid == 0x2357u && (pid == 0x0601u || pid == 0x0602u)) return true; // TP-Link UE300 / UE300C / UE306 / UE330
    if (vid == 0x04E8u && pid == 0xA101u) return true; // Samsung USB Ethernet
    if (vid == 0x13B1u && pid == 0x0041u) return true; // Linksys USB3GIGV1
    if (vid == 0x0955u && pid == 0x09FFu) return true; // NVIDIA SHIELD Ethernet
    if (vid == 0x2001u && pid == 0xB301u) return true; // D-Link DUB-E100/1312 RTL8153
    if (vid == 0x413Cu && pid == 0xB097u) return true; // Dell USB-C Ethernet
    if (vid == 0x0B05u && pid == 0x1976u) return true; // ASUS USB Ethernet
    if (vid == 0x20F4u && (pid == 0xE02Bu || pid == 0xE02Cu)) return true; // TRENDnet TU3-ETG / TUC-ETG
    if (vid == 0x17EFu) {
        switch (pid) {
            case 0x304Fu: case 0x3054u: case 0x3062u: case 0x3069u:
            case 0x3082u: case 0x3098u: case 0x7205u: case 0x720Cu:
            case 0x7214u: case 0x721Eu: case 0xA359u: case 0xA387u:
                return true; // Lenovo USB 3.0 / USB-C Ethernet (RTL8153/B; verificado por PlaTcr0)
            default:
                return false;
        }
    }
    return false;
}

// Allowlist estricta de adaptadores USB Ethernet soportados.
// bcdDevice se expresa como valor USB normal (0x0100 = rev 1.00).
static inline bool UsbEnetLogic_IsAllowedId(uint16_t vid, uint16_t pid, uint16_t bcdDevice) {
    // Exclusiones de seguridad de AnyLink 360: Microsoft no gestionado y clases prohibidas.
    if (vid == 0x045Eu) return false;
    if (UsbEnetLogic_IsAx88179FamilyId(vid, pid)) {
        return UsbEnetLogic_Ax179MajorRevision(vid, bcdDevice) != 0u;
    }
    if (vid == 0x0B95u && pid == 0x178Au) return true; // AX88178A
    if (UsbEnetLogic_IsAx88178Id(vid, pid)) return true;
    if (UsbEnetLogic_IsRtl8153FamilyId(vid, pid)) return true;
    return false;
}

struct UsbEnetVendorConfigInfo {
    uint8_t configValue;
    uint8_t hasIntEp;
    uint8_t hasRxEp;
    uint8_t hasTxEp;
    uint8_t intEpDesc[7];
    uint8_t rxEpDesc[7];
    uint8_t txEpDesc[7];
};

// La interfaz NIC (hooks activos + NicInterfaceFlags) solo se activa cuando el
// boot guard ya se libero, el motor acoplo el nodo y el chipset esta listo.
static inline bool UsbEnetLogic_IsColdScanCandidate(bool descriptorPresent,
                                                    uint16_t vid, uint16_t pid,
                                                    uint16_t bcdDevice, uint8_t devClass,
                                                    uint8_t devSubClass, uint8_t devProtocol) {
    if (!descriptorPresent) return false;
    // Exclusiones universales estrictas: Microsoft, storage, hubs y BT.
    if (vid == 0x045Eu) return false;
    if (devClass == 0x08u || devClass == 0x09u || devClass == 0xE0u) return false;
    // Audio/HID ajenos tampoco son candidatos Ethernet.
    if (devClass == 0x01u || devClass == 0x03u) return false;
    (void)devSubClass;
    (void)devProtocol;
    // Solo adaptadores de la allowlist Ethernet.
    return UsbEnetLogic_IsAllowedId(vid, pid, bcdDevice);
}

static const uint32_t USB_ENET_COLD_MAX_ATTEMPTS = 3u; // intento inicial + 2 reintentos
static const uint32_t USB_ENET_COLD_RETRY_MS = 2500u;
static const uint32_t USB_ENET_STAGE0_DIAG_MS = 2000u;
static const uint32_t USB_ENET_COLD_BT_DEFER_MAX_MS = 4000u;
static const uint32_t USB_ENET_COLD_LATE_RECHECK_MAX = 2u;
static const uint32_t USB_ENET_COLD_LATE_RECHECK_MS = 5000u;

enum UsbEnetColdRetryAction {
    USB_ENET_COLD_RETRY_WAIT = 0,
    USB_ENET_COLD_RETRY_NOW = 1,
    USB_ENET_COLD_RETRY_DONE = 2
};

enum UsbEnetColdReenumOp {
    USB_ENET_COLD_OP_NONE = 0,
    USB_ENET_COLD_OP_REPORT_CONNECT = 1,
    USB_ENET_COLD_OP_RESET_DEVICE = 2
};

struct UsbEnetColdRetryPolicy {
    static bool IsExhausted(uint32_t attempts) {
        return attempts >= USB_ENET_COLD_MAX_ATTEMPTS;
    }
    static uint32_t NextRetryAt(uint32_t nowMs) {
        return nowMs + USB_ENET_COLD_RETRY_MS;
    }
    // addDelivered: ya llego Match/Add/Match pendiente -> termina la sonda.
    static int NextAction(bool addDelivered, uint32_t attempts,
                          uint32_t nowMs, uint32_t nextRetryMs) {
        if (addDelivered) return USB_ENET_COLD_RETRY_DONE;
        if (attempts == 0u) return USB_ENET_COLD_RETRY_NOW;
        if (IsExhausted(attempts)) return USB_ENET_COLD_RETRY_DONE;
        if (static_cast<int32_t>(nowMs - nextRetryMs) < 0) return USB_ENET_COLD_RETRY_WAIT;
        return USB_ENET_COLD_RETRY_NOW;
    }
    // Un reintento quirurgico solo puede dirigirse al mismo hub/puerto
    // allowlist ya verificado y con descriptor revalidado en ese instante.
    static bool SameTarget(uint32_t savedHub, uint32_t savedPort,
                           uint32_t hub, uint32_t port) {
        return savedHub == hub && savedPort == port;
    }
    static bool IsPortListed(uint32_t hub, uint32_t port, uint32_t listedHub, uint8_t portMask) {
        return hub != 0u && listedHub == hub && port < 8u && (portMask & (1u << port)) != 0u;
    }
    // Solo se puede seleccionar en [ENET-COLD] un nodo allowlist NO reclamado
    // (DriverObject == NULL). Nunca reofertar ni resetear nodos reclamados.
    static bool CanSelectColdScanNode(bool descriptorCandidate, bool driverObjectNull) {
        return descriptorCandidate && driverObjectNull;
    }
    // Propiedad universal en arranque en frio (kernel 17559):
    // Un adaptador Ethernet bDeviceClass==0x00 (RTL8153, AX88179, UE300, etc.)
    // queda enlazado en USBD a UsbdInterfaceLevelDriverObject en el nodo padre
    // con uno o mas nodos hijos de interfaz sin reclamar (DriverObject == NULL).
    // Solo se permite seleccionar un nodo si:
    //  - paso la verificacion de descriptor HW + config Ethernet, Y
    //  - o bien DriverObject == NULL, o bien DriverObject es el divisor de
    //    interfaces de USBD con >= 1 hijo valido y 0 hijos reclamados.
    // Jamas toca nodos con driver ajeno ni padres con algun hijo reclamado.
    static bool CanSelectColdNodeWithOwnership(bool descriptorCandidate,
                                               bool parentDriverNull,
                                               bool parentIsInterfaceLevelDriver,
                                               uint32_t validChildCount,
                                               uint32_t claimedChildCount) {
        if (!descriptorCandidate) return false;
        if (parentDriverNull) return true;
        if (parentIsInterfaceLevelDriver && validChildCount > 0u && claimedChildCount == 0u) {
            return true;
        }
        return false;
    }
    // Difiere el inicio de [ENET-COLD] mientras BT-COLD/BT-RECOVER/HCI init
    // este activo para evitar contencion durante el arranque, con tope maximo
    // (p. ej. 12 s) para no bloquear nunca a Ethernet si BT tarda o falla.
    static bool ShouldDeferForBt(bool btActive, uint32_t eligibleSinceMs,
                                 uint32_t nowMs, uint32_t maxDeferMs) {
        if (!btActive) return false;
        if (eligibleSinceMs == 0u) return true;
        return static_cast<int32_t>(nowMs - eligibleSinceMs) < static_cast<int32_t>(maxDeferMs);
    }
    static bool CanRetryOnResolvedNode(uint32_t savedHub, uint32_t savedPort,
                                       uint32_t hub, uint32_t port,
                                       bool descriptorValid, uint16_t vid, uint16_t pid,
                                       uint16_t bcdDevice, uint8_t devClass,
                                       uint8_t devSubClass, uint8_t devProtocol,
                                       uint16_t savedVid, uint16_t savedPid) {
        if (!SameTarget(savedHub, savedPort, hub, port)) return false;
        if (!descriptorValid) return false;
        if (vid != savedVid || pid != savedPid) return false;
        return UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcdDevice,
                                                devClass, devSubClass, devProtocol);
    }
    // Fallback acotado cuando EP0 falla sobre un puerto en arranque en frio
    // que USBD ya listo en UnrecognizedPort (0x801A7FA0): exige propiedad
    // verificada sin reclamar, pertenencia real a UnrecognizedPort y
    // coincidencia estricta del descriptor cacheado con la allowlist Ethernet.
    // Solo habilita UsbdReportDeviceConnect; jamas habilita UsbdResetDevice.
    static bool CanUseUnrecognizedCacheFallback(bool ownEligible,
                                                bool inUnrecognizedTable,
                                                bool cachedValid,
                                                uint16_t vid, uint16_t pid,
                                                uint16_t bcdDevice, uint8_t devClass,
                                                uint8_t devSubClass, uint8_t devProtocol) {
        if (!ownEligible || !inUnrecognizedTable || !cachedValid) return false;
        return UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcdDevice,
                                                devClass, devSubClass, devProtocol);
    }
    // Selecciona la operacion quirurgica permitida:
    //  - Si el puerto figura en UnrecognizedPort y ReportDeviceConnect es valido:
    //    UsbdReportDeviceConnect (valido tanto con HW EP0 como con fallback cache).
    //  - Si no esta en UnrecognizedPort: UsbdResetDevice SOLO con HW EP0 verificado.
    //  - En cualquier otro caso: NONE (fail-closed).
    static int ChooseColdReenumOp(bool hwEp0Verified,
                                  bool inUnrecognizedTable,
                                  bool reportConnectAvailable) {
        if (inUnrecognizedTable && reportConnectAvailable) {
            return USB_ENET_COLD_OP_REPORT_CONNECT;
        }
        if (hwEp0Verified) {
            return USB_ENET_COLD_OP_RESET_DEVICE;
        }
        return USB_ENET_COLD_OP_NONE;
    }
    // Re-comprobacion pasiva acotada (solo lectura de arbol USBD, 0 resets)
    // para hubs USB externos lentos que tardan unos segundos mas en enumerar
    // un adaptador Ethernet allowlist al arrancar en frio. Si ya hubo candidato
    // o se hallaron nodos reclamados por seguridad, nunca re-escanea.
    static bool ShouldScheduleLateHubRecheck(bool candidateFound,
                                             uint32_t claimedSkippedCount,
                                             uint32_t rechecksDone) {
        if (candidateFound) return false;
        if (claimedSkippedCount > 0u) return false;
        return rechecksDone < USB_ENET_COLD_LATE_RECHECK_MAX;
    }
    static bool LateHubRecheckReady(bool scheduled,
                                    uint32_t nowMs,
                                    uint32_t nextAtMs) {
        if (!scheduled) return true;
        return static_cast<int32_t>(nowMs - nextAtMs) >= 0;
    }
};

// Politica pura de recuperacion acotada de pipes para RTL8153/B:
// limpia halt/data-toggle del endpoint propio (nunca reset de dispositivo ni de
// bus) con enfriamiento por pipe para evitar bucles o tormentas en errores USB.
struct UsbEnetRtl8153ErrorPolicy {
    static bool ShouldSchedulePipeReset(bool stoppingOrResetting,
                                        uint32_t ntStatus,
                                        uint32_t nowMs,
                                        uint32_t lastResetMs,
                                        uint32_t cooldownMs) {
        if (stoppingOrResetting) return false;
        if (static_cast<int32_t>(ntStatus) >= 0) return false; // NT_SUCCESS
        // Ignorar cancelacion normal y desconexion fisica.
        if (ntStatus == 0xC0000120u || // STATUS_CANCELLED
            ntStatus == 0xC00002B6u || // STATUS_DEVICE_REMOVED
            ntStatus == 0xC000009Du) { // STATUS_DEVICE_NOT_CONNECTED
            return false;
        }
        if (lastResetMs != 0u &&
            static_cast<int32_t>(nowMs - lastResetMs) < static_cast<int32_t>(cooldownMs)) {
            return false;
        }
        return true;
    }
};

// Reglas del alta diferida: el motor se inicializa en el worker pasivo,
// despues de que el callback de USBD publique el nodo y retorne.
struct UsbEnetLifecyclePolicy {
    static uint32_t MatchKey(uint16_t vid, uint16_t pid) {
        return (static_cast<uint32_t>(vid) << 16) | pid;
    }
    static bool AddCallbackQueued(uint32_t pending, uint16_t vid, uint16_t pid) {
        return pending != 0u && pending == MatchKey(vid, pid);
    }
    static bool WorkerReadyForUsbdAdd(bool passive, bool engineInitialized, bool runtimeActive) {
        return passive && engineInitialized && runtimeActive;
    }
    static bool ShouldPrepareAdd(bool enabled, bool removePending) {
        return enabled && !removePending;
    }
    static bool InitAttached(uint32_t initStage, bool deviceAttached) {
        return deviceAttached && initStage > 0u;
    }
    static bool NeedsStage0Diagnostic(uint32_t initStage, uint32_t elapsedMs) {
        return initStage == 0u && elapsedMs >= USB_ENET_STAGE0_DIAG_MS;
    }
    static uint32_t ApplyNicInterfaceFlags(uint32_t originalFlags) {
        return originalFlags | 0x08u; // 0x03 -> 0x0B (bit USB Ethernet)
    }
};

