/**
 * @file app_config.h
 * @brief Centralized configuration constants and shared enums for CoreS3 BLE Media Remote.
 */

#pragma once

#include <stdint.h>

namespace app_cfg {

// BLE HID Device Identity
constexpr const char* kBleDeviceName = "CoreS3-Media";
constexpr const char* kBleManufacturer = "M5Stack";
constexpr uint16_t kBleAppearanceRemote = 0x0180; // Generic Remote Control (avoids Android soft-keyboard suppression)

// FACES Bottom3 Gamepad I2C Configuration (accessed exclusively via M5.In_I2C)
constexpr uint8_t kGamepadI2cAddr = 0x08;
constexpr uint32_t kGamepadI2cFreqHz = 100000;
constexpr uint8_t kGamepadRegDeviceId = 0xD0;
constexpr uint8_t kGamepadRegFwVersion = 0xFE;

// Timing & Ergonomics (ms)
constexpr uint32_t kGamepadPollIntervalMs = 10;   // 100 Hz non-blocking poll
constexpr uint32_t kGamepadDebounceMs = 15;       // Snappy tap debounce (STM32 already hardware-debounces)
constexpr uint8_t kGamepadMaxI2cErrors = 8;       // Require ~80 ms of consecutive failures before disconnect
constexpr uint32_t kRepeatDelayMs = 300;          // Hold delay before volume auto-repeat begins
constexpr uint32_t kRepeatIntervalPhoneMs = 180;  // Phone (15-step volume) repeat period
constexpr uint32_t kRepeatIntervalR7Ms = 75;      // FiiO R7 (120-step volume) repeat period
constexpr uint32_t kUnbondHoldMs = 3000;          // SELECT + START hold duration to clear BLE bonds

// BLE HID Non-blocking Send Queue
constexpr uint32_t kHidPressHoldMs = 25;
constexpr uint32_t kHidReleaseGapMs = 15;
constexpr uint8_t kHidQueueCapacity = 16;

// Screen & Power
constexpr uint16_t kScreenWidth = 320;
constexpr uint16_t kScreenHeight = 240;
constexpr uint8_t kBrightnessLevels[3] = {80, 30, 10}; // Percentage presets (10..100%)
constexpr uint16_t kScreenSleepOptionsSec[4] = {5, 8, 15, 0}; // Auto backlight-off presets (0 = OFF)
constexpr uint16_t kDefaultScreenSleepSec = 8;                // Default idle timeout before backlight off
constexpr uint32_t kBatteryPollIntervalMs = 5000;
constexpr uint32_t kActionFlashMs = 180;

} // namespace app_cfg

enum class MediaAction : uint8_t {
    None = 0,
    VolUp,
    VolDown,
    Mute,
    PlayPause,
    NextTrack,
    PrevTrack
};

enum class VolumeSpeedMode : uint8_t {
    Phone = 0,
    FiioR7 = 1
};

inline const char* mediaActionLabel(MediaAction action) {
    switch (action) {
        case MediaAction::VolUp:     return "VOL +";
        case MediaAction::VolDown:   return "VOL -";
        case MediaAction::Mute:      return "MUTE";
        case MediaAction::PlayPause: return "PLAY / PAUSE";
        case MediaAction::NextTrack: return "NEXT TRACK";
        case MediaAction::PrevTrack: return "PREV TRACK";
        case MediaAction::None:
        default:                     return "READY";
    }
}
