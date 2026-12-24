#include "ble_gatt.h"

#include <string.h>

u16 BleReadLe16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

void BleWriteLe16(u8* p, u16 v) {
    p[0] = static_cast<u8>(v & 0xFFu);
    p[1] = static_cast<u8>((v >> 8) & 0xFFu);
}

static bool AdvContainsUuid16(const u8* data, u8 len, u16 uuid) {
    u8 i = 0;
    while (i + 1 < len) {
        const u8 adLen = data[i];
        if (adLen == 0) break;
        if (static_cast<u16>(i) + 1u + adLen > len) break;
        const u8 type = data[i + 1];
        const u8* val = data + i + 2;
        const u8 valLen = static_cast<u8>(adLen - 1u);
        if (type == 0x02u || type == 0x03u) {
            for (u8 off = 0; off + 1 < valLen; off = static_cast<u8>(off + 2)) {
                if (BleReadLe16(val + off) == uuid) return true;
            }
        }
        i = static_cast<u8>(i + 1u + adLen);
    }
    return false;
}

bool Ble_ParseAdvData(const u8* data, u8 len, BleAdvInfo& out) {
    out.hasName = false;
    out.hasHidService = false;
    out.name[0] = '\0';
    if (!data || len == 0) return false;

    u8 i = 0;
    while (i + 1 < len) {
        const u8 adLen = data[i];
        if (adLen == 0) break;
        if (static_cast<u16>(i) + 1u + adLen > len) break;
        const u8 type = data[i + 1];
        const u8* val = data + i + 2;
        const u8 valLen = static_cast<u8>(adLen - 1u);

        if (type == 0x08u || type == 0x09u) {
            const u8 copy = (valLen < sizeof(out.name) - 1u) ? valLen : static_cast<u8>(sizeof(out.name) - 1u);
            memcpy(out.name, val, copy);
            out.name[copy] = '\0';
            out.hasName = (copy > 0);
        }
        i = static_cast<u8>(i + 1u + adLen);
    }

    out.hasHidService = AdvContainsUuid16(data, len, 0x1812u);
    return (out.hasName || out.hasHidService);
}

size_t Ble_AttBuildMtuReq(u8* out, u16 mtu) {
    if (!out) return 0;
    out[0] = BLE_ATT_MTU_REQ;
    BleWriteLe16(out + 1, mtu);
    return 3;
}

size_t Ble_AttBuildReadByType(u8* out, u16 start, u16 end, u16 uuid) {
    if (!out) return 0;
    out[0] = BLE_ATT_READ_BY_TYPE_REQ;
    BleWriteLe16(out + 1, start);
    BleWriteLe16(out + 3, end);
    BleWriteLe16(out + 5, uuid);
    return 7;
}

size_t Ble_AttBuildReadReq(u8* out, u16 handle) {
    if (!out) return 0;
    out[0] = BLE_ATT_READ_REQ;
    BleWriteLe16(out + 1, handle);
    return 3;
}

size_t Ble_AttBuildWriteReq(u8* out, u16 handle, const u8* value, u16 len) {
    if (!out || len > 18) return 0;
    out[0] = BLE_ATT_WRITE_REQ;
    BleWriteLe16(out + 1, handle);
    if (len > 0 && value) memcpy(out + 3, value, len);
    return static_cast<size_t>(3u + len);
}

size_t Ble_AttBuildWriteCmd(u8* out, u16 handle, const u8* value, u16 len) {
    if (!out || len > 18) return 0;
    out[0] = BLE_ATT_WRITE_CMD;
    BleWriteLe16(out + 1, handle);
    if (len > 0 && value) memcpy(out + 3, value, len);
    return static_cast<size_t>(3u + len);
}

BleGattClient::BleGattClient() {
    Reset();
}

void BleGattClient::Reset() {
    m_send = 0;
    m_mapFn = 0;
    m_reportFn = 0;
    m_state = ST_IDLE;
    m_mtu = 23;
    m_hidStart = 0;
    m_hidEnd = 0;
    m_reportValue = 0;
    m_reportMapValue = 0;
    m_outputValue = 0;
    m_outputWriteNoRsp = false;
    m_cccdHandle = 0;
    m_charSearchStart = 0;
    m_cccdRetry = false;
    m_ready = false;
}

void BleGattClient::SetCallbacks(SendFn send, ReportMapFn mapFn, ReportFn reportFn) {
    m_send = send;
    m_mapFn = mapFn;
    m_reportFn = reportFn;
}

void BleGattClient::Send(const u8* pdu, u16 len) {
    if (m_send && pdu && len) m_send(pdu, len);
}

void BleGattClient::Start() {
    m_state = ST_MTU;
    u8 pdu[8];
    const size_t n = Ble_AttBuildMtuReq(pdu, 247);
    Send(pdu, static_cast<u16>(n));
}

void BleGattClient::RequestChars(u16 start) {
    m_state = ST_FIND_CHARS;
    m_charSearchStart = start;
    u8 req[8];
    const size_t n = Ble_AttBuildReadByType(req, start, m_hidEnd, 0x2803u);
    Send(req, static_cast<u16>(n));
}

void BleGattClient::EnableNotifications() {
    u8 req[8];
    const u8 value[2] = { 0x01u, 0x00u };
    const size_t n = Ble_AttBuildWriteReq(req, m_cccdHandle, value, 2);
    m_state = ST_FIND_CCCD;
    m_cccdRetry = false;
    Send(req, static_cast<u16>(n));
}

void BleGattClient::HandleReadByGroup(const u8* pdu, u16 len) {
    if (len < 4) return;
    const u8 entryLen = pdu[1];
    if (entryLen < 6 || len < static_cast<u16>(2u + entryLen)) return;
    m_hidStart = BleReadLe16(pdu + 2);
    m_hidEnd = BleReadLe16(pdu + 4);
    m_state = ST_FIND_CHARS;
    m_charSearchStart = m_hidStart;
    u8 req[8];
    const size_t n = Ble_AttBuildReadByType(req, m_charSearchStart, m_hidEnd, 0x2803u);
    Send(req, static_cast<u16>(n));
}

void BleGattClient::HandleReadByType(const u8* pdu, u16 len) {
    if (len < 4) return;
    const u8 entryLen = pdu[1];
    if (entryLen < 7) return;
    u16 off = 2;
    u16 lastHandle = 0;
    while (off + entryLen <= len) {
        const u16 charHandle = BleReadLe16(pdu + off);
        const u8  props = pdu[off + 2];
        const u16 valueHandle = BleReadLe16(pdu + off + 3);
        const u16 uuid = BleReadLe16(pdu + off + 5);
        lastHandle = charHandle;
        if (uuid == 0x2A4Du) {
            if ((props & 0x10u) && m_reportValue == 0) {
                m_reportValue = valueHandle;
                m_cccdHandle = static_cast<u16>(valueHandle + 1u);
            }
            if ((props & (0x04u | 0x08u)) && m_outputValue == 0) {
                m_outputValue = valueHandle;
                m_outputWriteNoRsp = ((props & 0x04u) != 0);
            }
        } else if (uuid == 0x2A4Bu && m_reportMapValue == 0) {
            m_reportMapValue = valueHandle;
        }
        off = static_cast<u16>(off + entryLen);
    }

    if (lastHandle != 0u && lastHandle < m_hidEnd) {
        RequestChars(static_cast<u16>(lastHandle + 1u));
    } else if (m_reportValue != 0u) {
        EnableNotifications();
    } else {
        m_state = ST_IDLE;
    }
}

void BleGattClient::HandleReadRsp(const u8* pdu, u16 len) {
    if (m_state == ST_READ_MAP && len > 1 && m_mapFn) {
        m_mapFn(pdu + 1, static_cast<u16>(len - 1));
        m_state = ST_READY;
        m_ready = true;
    }
}

void BleGattClient::HandleNotification(const u8* pdu, u16 len) {
    if (len < 3) return;
    const u16 handle = BleReadLe16(pdu + 1);
    if (handle == m_reportValue && m_reportFn) {
        m_reportFn(pdu + 3, static_cast<u16>(len - 3));
    }
}

void BleGattClient::OnPdu(const u8* pdu, u16 len) {
    if (!pdu || len == 0) return;
    switch (pdu[0]) {
        case BLE_ATT_MTU_RSP:
            m_mtu = (len >= 3) ? BleReadLe16(pdu + 1) : 23;
            m_hidStart = 0x0001u;
            m_hidEnd = 0xFFFFu;
            RequestChars(m_hidStart);
            break;
        case BLE_ATT_READ_BY_GROUP_RSP:
            HandleReadByGroup(pdu, len);
            break;
        case BLE_ATT_READ_BY_TYPE_RSP:
            HandleReadByType(pdu, len);
            break;
        case BLE_ATT_WRITE_RSP:
            if (m_state == ST_FIND_CCCD) {
                if (m_reportMapValue != 0) {
                    u8 req[4];
                    const size_t n = Ble_AttBuildReadReq(req, m_reportMapValue);
                    m_state = ST_READ_MAP;
                    Send(req, static_cast<u16>(n));
                } else {
                    m_state = ST_READY;
                    m_ready = true;
                }
            }
            break;
        case BLE_ATT_ERROR_RSP:
            if (m_state == ST_FIND_CHARS && m_reportValue != 0u) {
                EnableNotifications();
                break;
            }
            if (m_state == ST_FIND_CCCD && !m_cccdRetry && m_reportValue != 0u) {
                m_cccdRetry = true;
                m_cccdHandle = static_cast<u16>(m_reportValue + 2u);
                u8 req[8];
                const u8 value[2] = { 0x01u, 0x00u };
                const size_t n = Ble_AttBuildWriteReq(req, m_cccdHandle, value, 2);
                Send(req, static_cast<u16>(n));
                break;
            }
            if (m_reportValue != 0u) {
                m_state = ST_READY;
                m_ready = true;
            } else {
                m_state = ST_IDLE;
                m_ready = false;
            }
            break;
        case BLE_ATT_READ_RSP:
            HandleReadRsp(pdu, len);
            break;
        case BLE_ATT_INDICATE: {
            const u8 confirm = BLE_ATT_CONFIRM;
            Send(&confirm, 1);
        }
        case BLE_ATT_NOTIFY:
            HandleNotification(pdu, len);
            break;
        case BLE_ATT_MTU_REQ: {
            u8 rsp[3];
            rsp[0] = BLE_ATT_MTU_RSP;
            BleWriteLe16(rsp + 1, 247u);
            Send(rsp, sizeof(rsp));
            break;
        }
        default:
            if ((pdu[0] & 0x41u) == 0u && len >= 3u) {
                const u8 rsp[5] = { BLE_ATT_ERROR_RSP, pdu[0], pdu[1], pdu[2], 0x0Au };
                Send(rsp, sizeof(rsp));
            }
            break;
    }
}
