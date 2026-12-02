/**
 * @file ble_media_hid.cpp
 * @brief Pure BLE HID Consumer Control (0x0C) implementation using NimBLE-Arduino 2.x.
 */

#include "ble_media_hid.h"

#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

namespace {

constexpr uint8_t kConsumerReportId = 0x01;

// Pure Consumer Control HID Report Map (no Keyboard Page 0x07)
// Report ID 1 -> 1 byte payload:
//   Bit 0 (0x01): Volume Increment (0xE9)
//   Bit 1 (0x02): Volume Decrement (0xEA)
//   Bit 2 (0x04): Mute (0xE2)
//   Bit 3 (0x08): Play / Pause (0xCD)
//   Bit 4 (0x10): Scan Next Track (0xB5)
//   Bit 5 (0x20): Scan Previous Track (0xB6)
//   Bits 6..7: Constant padding
const uint8_t kConsumerHidReportMap[] = {
    0x05, 0x0C,             // USAGE_PAGE (Consumer Devices)
    0x09, 0x01,             // USAGE (Consumer Control)
    0xA1, 0x01,             // COLLECTION (Application)
    0x85, kConsumerReportId,//   REPORT_ID (1)
    0x15, 0x00,             //   LOGICAL_MINIMUM (0)
    0x25, 0x01,             //   LOGICAL_MAXIMUM (1)
    0x75, 0x01,             //   REPORT_SIZE (1)
    0x95, 0x06,             //   REPORT_COUNT (6)
    0x09, 0xE9,             //   USAGE (Volume Increment)
    0x09, 0xEA,             //   USAGE (Volume Decrement)
    0x09, 0xE2,             //   USAGE (Mute)
    0x09, 0xCD,             //   USAGE (Play/Pause)
    0x09, 0xB5,             //   USAGE (Scan Next Track)
    0x09, 0xB6,             //   USAGE (Scan Previous Track)
    0x81, 0x02,             //   INPUT (Data, Var, Abs)
    0x75, 0x02,             //   REPORT_SIZE (2)
    0x95, 0x01,             //   REPORT_COUNT (1)
    0x81, 0x03,             //   INPUT (Cnst, Var, Abs)
    0xC0                    // END_COLLECTION
};

NimBLEServer* g_server = nullptr;
NimBLEHIDDevice* g_hid = nullptr;
NimBLECharacteristic* g_inputConsumer = nullptr;

volatile bool g_connected = false;
uint16_t g_connHandle = BLE_HS_CONN_HANDLE_NONE;
String g_peerAddr;

class MediaServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
        g_connected = true;
        g_connHandle = connInfo.getConnHandle();
        g_peerAddr = connInfo.getAddress().toString().c_str();
        Serial.printf("[BLE] Connected: handle=%u addr=%s\n", g_connHandle, g_peerAddr.c_str());

        // Request low-latency connection interval for responsive media keys
        pServer->updateConnParams(g_connHandle, 12, 24, 0, 200);
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
        (void)pServer;
        (void)connInfo;
        g_connected = false;
        g_connHandle = BLE_HS_CONN_HANDLE_NONE;
        g_peerAddr = "";
        Serial.printf("[BLE] Disconnected (reason=%d), restarting advertising\n", reason);
        NimBLEDevice::startAdvertising();
    }

    void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
        Serial.printf("[BLE] Auth complete: encrypted=%d bonded=%d\n",
                      connInfo.isEncrypted(), connInfo.isBonded());
    }
};

MediaServerCallbacks g_serverCallbacks;

} // namespace

void BleMediaHid::begin() {
    NimBLEDevice::init(app_cfg::kBleDeviceName);

    // Just Works bonding with Secure Connections (no PIN required on CoreS3/Android)
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    g_server = NimBLEDevice::createServer();
    g_server->setCallbacks(&g_serverCallbacks, false);

    g_hid = new NimBLEHIDDevice(g_server);
    g_inputConsumer = g_hid->getInputReport(kConsumerReportId);

    g_hid->setManufacturer(app_cfg::kBleManufacturer);
    g_hid->setPnp(0x02, 0x303A, 0x8001, 0x0100);
    g_hid->setHidInfo(0x00, 0x01);
    g_hid->setReportMap(const_cast<uint8_t*>(kConsumerHidReportMap), sizeof(kConsumerHidReportMap));
    g_hid->setBatteryLevel(lastBatteryPct_);
    g_hid->startServices();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(app_cfg::kBleAppearanceRemote);
    adv->addServiceUUID(g_hid->getHidService()->getUUID());
    adv->setName(app_cfg::kBleDeviceName);
    adv->enableScanResponse(true);
    adv->start();

    Serial.printf("[BLE] HID Consumer Control started (name=%s, bonds=%d)\n",
                  app_cfg::kBleDeviceName, bondedCount());
}

void BleMediaHid::update(uint32_t nowMs) {
    if (!g_connected || g_inputConsumer == nullptr) {
        if (sendState_ != SendState::Idle) {
            sendState_ = SendState::Idle;
        }
        return;
    }

    switch (sendState_) {
        case SendState::Idle: {
            MediaAction nextAction = MediaAction::None;
            if (popAction(nextAction)) {
                const uint8_t bitmask = actionToReportBit(nextAction);
                if (bitmask != 0) {
                    sendConsumerReport(bitmask);
                    sendState_ = SendState::HoldingPress;
                    stateTimestampMs_ = nowMs;
                }
            }
            break;
        }
        case SendState::HoldingPress: {
            if (nowMs - stateTimestampMs_ >= app_cfg::kHidPressHoldMs) {
                sendConsumerReport(0x00); // Release all consumer keys
                sendState_ = SendState::WaitingReleaseGap;
                stateTimestampMs_ = nowMs;
            }
            break;
        }
        case SendState::WaitingReleaseGap: {
            if (nowMs - stateTimestampMs_ >= app_cfg::kHidReleaseGapMs) {
                sendState_ = SendState::Idle;
            }
            break;
        }
    }
}

bool BleMediaHid::enqueue(MediaAction action) {
    if (action == MediaAction::None) {
        return false;
    }
    if (!g_connected) {
        return false;
    }
    if (queueCount_ >= app_cfg::kHidQueueCapacity) {
        Serial.println("[BLE] HID queue full, dropping event");
        return false;
    }

    queue_[queueTail_] = action;
    queueTail_ = (queueTail_ + 1) % app_cfg::kHidQueueCapacity;
    queueCount_++;
    return true;
}

void BleMediaHid::clearAllBonds() {
    Serial.println("[BLE] Clearing all bonds...");

    if (g_connected && g_server != nullptr && g_connHandle != BLE_HS_CONN_HANDLE_NONE) {
        g_server->disconnect(g_connHandle);
    }

    NimBLEDevice::stopAdvertising();
    NimBLEDevice::deleteAllBonds();

    queueHead_ = 0;
    queueTail_ = 0;
    queueCount_ = 0;
    sendState_ = SendState::Idle;

    NimBLEDevice::startAdvertising();
    Serial.println("[BLE] Bonds cleared and advertising restarted");
}

void BleMediaHid::setBatteryLevel(uint8_t pct) {
    if (pct > 100) {
        pct = 100;
    }
    lastBatteryPct_ = pct;
    if (g_hid != nullptr) {
        g_hid->setBatteryLevel(pct);
    }
}

bool BleMediaHid::isConnected() const {
    return g_connected;
}

int BleMediaHid::bondedCount() const {
    return NimBLEDevice::getNumBonds();
}

String BleMediaHid::peerAddress() const {
    return g_peerAddr;
}

bool BleMediaHid::popAction(MediaAction& outAction) {
    if (queueCount_ == 0) {
        return false;
    }
    outAction = queue_[queueHead_];
    queueHead_ = (queueHead_ + 1) % app_cfg::kHidQueueCapacity;
    queueCount_--;
    return true;
}

uint8_t BleMediaHid::actionToReportBit(MediaAction action) const {
    switch (action) {
        case MediaAction::VolUp:     return 0x01; // Bit 0
        case MediaAction::VolDown:   return 0x02; // Bit 1
        case MediaAction::Mute:      return 0x04; // Bit 2
        case MediaAction::PlayPause: return 0x08; // Bit 3
        case MediaAction::NextTrack: return 0x10; // Bit 4
        case MediaAction::PrevTrack: return 0x20; // Bit 5
        case MediaAction::None:
        default:                     return 0x00;
    }
}

void BleMediaHid::sendConsumerReport(uint8_t bitmask) {
    if (g_inputConsumer == nullptr || !g_connected) {
        return;
    }
    uint8_t payload[1] = { bitmask };
    g_inputConsumer->setValue(payload, sizeof(payload));
    g_inputConsumer->notify();
}
