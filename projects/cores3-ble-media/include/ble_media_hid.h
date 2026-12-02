/**
 * @file ble_media_hid.h
 * @brief Pure BLE HID Consumer Control (Usage Page 0x0C) peripheral using NimBLE-Arduino 2.x.
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "app_config.h"

class BleMediaHid {
public:
    void begin();
    void update(uint32_t nowMs);

    bool enqueue(MediaAction action);
    void clearAllBonds();
    void setBatteryLevel(uint8_t pct);

    bool isConnected() const;
    int bondedCount() const;
    String peerAddress() const;
    uint8_t queuedCount() const { return queueCount_; }
    uint8_t freeSlots() const { return static_cast<uint8_t>(app_cfg::kHidQueueCapacity - queueCount_); }

private:
    enum class SendState : uint8_t {
        Idle = 0,
        HoldingPress,
        WaitingReleaseGap
    };

    bool popAction(MediaAction& outAction);
    uint8_t actionToReportBit(MediaAction action) const;
    void sendConsumerReport(uint8_t bitmask);

    MediaAction queue_[app_cfg::kHidQueueCapacity] = {};
    uint8_t queueHead_ = 0;
    uint8_t queueTail_ = 0;
    uint8_t queueCount_ = 0;

    SendState sendState_ = SendState::Idle;
    uint32_t stateTimestampMs_ = 0;
    uint8_t lastBatteryPct_ = 100;
};
