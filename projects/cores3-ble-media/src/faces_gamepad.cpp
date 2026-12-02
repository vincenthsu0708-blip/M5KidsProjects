/**
 * @file faces_gamepad.cpp
 * @brief Non-blocking FACES Bottom3 Gamepad (0x08) polling and Layout 1 event state machine.
 *
 * Hardware notes:
 * - CoreS3 M5-Bus routes SDA=GPIO12, SCL=GPIO11, which belong to M5.In_I2C.
 * - Never call Wire.begin(12, 11); always transact through M5.In_I2C at 100 kHz.
 */

#include "faces_gamepad.h"

#include <M5Unified.h>

namespace {

constexpr uint8_t kBitUp     = (1U << 0); // 0x01
constexpr uint8_t kBitDown   = (1U << 1); // 0x02
constexpr uint8_t kBitLeft   = (1U << 2); // 0x04
constexpr uint8_t kBitRight  = (1U << 3); // 0x08
constexpr uint8_t kBitA      = (1U << 4); // 0x10
constexpr uint8_t kBitB      = (1U << 5); // 0x20
constexpr uint8_t kBitSelect = (1U << 6); // 0x40
constexpr uint8_t kBitStart  = (1U << 7); // 0x80

constexpr uint8_t kVertMask  = kBitUp | kBitDown;
constexpr uint8_t kHorizMask = kBitLeft | kBitRight;
constexpr uint8_t kComboMask = kBitSelect | kBitStart;

} // namespace

bool FacesGamepad::begin() {
    uint8_t state = 0xFF;
    present_ = readRawState(state);
    if (present_) {
        stableState_ = state;
        lastSample_ = state;
        readRegisterByte(app_cfg::kGamepadRegDeviceId, deviceId_);
        readRegisterByte(app_cfg::kGamepadRegFwVersion, fwVersion_);
        Serial.printf("[Gamepad] Detected at 0x%02X (devId=0x%02X, fw=0x%02X, init=0x%02X)\n",
                      app_cfg::kGamepadI2cAddr, deviceId_, fwVersion_, stableState_);
    } else {
        Serial.println("[Gamepad] Not detected at 0x08 (touch UI remains active)");
    }
    return present_;
}

GamepadEvents FacesGamepad::update(uint32_t nowMs, VolumeSpeedMode speedMode) {
    GamepadEvents events;

    if (nowMs - lastPollMs_ < app_cfg::kGamepadPollIntervalMs) {
        return events;
    }
    lastPollMs_ = nowMs;

    uint8_t sample = 0xFF;
    if (!readRawState(sample)) {
        if (consecutiveErrors_ < 255) {
            consecutiveErrors_++;
        }
        // Tolerate transient I2C NACKs without wiping held button state (prevents phantom double-fires)
        if (consecutiveErrors_ < app_cfg::kGamepadMaxI2cErrors) {
            return events;
        }
        if (present_) {
            Serial.println("[Gamepad] Lost I2C 0x08 connection");
        }
        present_ = false;
        stableState_ = 0xFF;
        prevPressedMask_ = 0x00;
        lockedAxis_ = DpadAxis::None;
        repeatDirMask_ = 0x00;
        comboActive_ = false;
        comboHandled_ = false;
        selectUsedInCombo_ = false;
        unbondProgressPct_ = 0;
        return events;
    }

    consecutiveErrors_ = 0;
    if (!present_) {
        present_ = true;
        if (deviceId_ == 0) {
            readRegisterByte(app_cfg::kGamepadRegDeviceId, deviceId_);
            readRegisterByte(app_cfg::kGamepadRegFwVersion, fwVersion_);
        }
        Serial.printf("[Gamepad] Reconnected at 0x%02X (devId=0x%02X, fw=0x%02X)\n",
                      app_cfg::kGamepadI2cAddr, deviceId_, fwVersion_);
    }

    // Software debounce on raw Active-LOW byte
    if (sample != lastSample_) {
        lastSample_ = sample;
        lastSampleChangeMs_ = nowMs;
    }
    if (nowMs - lastSampleChangeMs_ >= app_cfg::kGamepadDebounceMs) {
        stableState_ = lastSample_;
    }

    const uint8_t pressedMask = activeMask(stableState_);
    const uint8_t risingMask = pressedMask & static_cast<uint8_t>(~prevPressedMask_);
    const uint8_t fallingMask = static_cast<uint8_t>(~pressedMask) & prevPressedMask_;

    // 1. Handle SELECT + START 3-second combo for BLE unbonding
    if ((pressedMask & kComboMask) == kComboMask) {
        selectUsedInCombo_ = true;
        if (!comboActive_) {
            comboActive_ = true;
            comboHandled_ = false;
            comboStartMs_ = nowMs;
        }
        const uint32_t elapsed = nowMs - comboStartMs_;
        unbondProgressPct_ = static_cast<uint8_t>(
            (elapsed >= app_cfg::kUnbondHoldMs) ? 100 : (elapsed * 100U) / app_cfg::kUnbondHoldMs);

        if (!comboHandled_ && elapsed >= app_cfg::kUnbondHoldMs) {
            comboHandled_ = true;
            events.unbondTriggered = true;
        }
        prevPressedMask_ = pressedMask;
        return events;
    } else {
        comboActive_ = false;
        comboHandled_ = false;
        unbondProgressPct_ = 0;
    }

    // Toggle brightness only when SELECT is released without entering SELECT+START combo
    if (fallingMask & kBitSelect) {
        if (!selectUsedInCombo_) {
            events.brightnessToggle = true;
        }
        selectUsedInCombo_ = false;
    }
    if (!(pressedMask & kBitSelect)) {
        selectUsedInCombo_ = false;
    }

    // 2. D-Pad single-axis lock (prevents diagonal track skip while holding volume)
    const uint8_t vertPressed = pressedMask & kVertMask;
    const uint8_t horizPressed = pressedMask & kHorizMask;

    if (lockedAxis_ == DpadAxis::Vertical && vertPressed == 0) {
        lockedAxis_ = DpadAxis::None;
    } else if (lockedAxis_ == DpadAxis::Horizontal && horizPressed == 0) {
        lockedAxis_ = DpadAxis::None;
    }

    if (lockedAxis_ == DpadAxis::None) {
        if (vertPressed != 0 && horizPressed == 0) {
            lockedAxis_ = DpadAxis::Vertical;
        } else if (horizPressed != 0 && vertPressed == 0) {
            lockedAxis_ = DpadAxis::Horizontal;
        } else if (vertPressed != 0) {
            lockedAxis_ = DpadAxis::Vertical;
        }
    }

    // 3. Volume UP / DOWN with Hold-to-Repeat (Phone vs FiiO R7 step speed)
    if (lockedAxis_ == DpadAxis::Vertical &&
        ((vertPressed == kBitUp) || (vertPressed == kBitDown))) {
        if (repeatDirMask_ != vertPressed) {
            repeatDirMask_ = vertPressed;
            repeatStartMs_ = nowMs;
            lastRepeatFireMs_ = nowMs;
            repeatInitialDone_ = false;
            events.mediaAction = (vertPressed == kBitUp) ? MediaAction::VolUp : MediaAction::VolDown;
        } else {
            const uint32_t repeatInterval = (speedMode == VolumeSpeedMode::FiioR7)
                                                ? app_cfg::kRepeatIntervalR7Ms
                                                : app_cfg::kRepeatIntervalPhoneMs;
            if (!repeatInitialDone_) {
                if (nowMs - repeatStartMs_ >= app_cfg::kRepeatDelayMs) {
                    repeatInitialDone_ = true;
                    lastRepeatFireMs_ = nowMs;
                    events.mediaAction = (vertPressed == kBitUp) ? MediaAction::VolUp : MediaAction::VolDown;
                }
            } else if (nowMs - lastRepeatFireMs_ >= repeatInterval) {
                lastRepeatFireMs_ = nowMs;
                events.mediaAction = (vertPressed == kBitUp) ? MediaAction::VolUp : MediaAction::VolDown;
            }
        }
    } else {
        repeatDirMask_ = 0x00;
        repeatInitialDone_ = false;
    }

    // 4. Single-edge media actions (Next / Prev / PlayPause / Mute)
    if (events.mediaAction == MediaAction::None) {
        if (lockedAxis_ == DpadAxis::Horizontal) {
            if (risingMask & kBitRight) {
                events.mediaAction = MediaAction::NextTrack;
            } else if (risingMask & kBitLeft) {
                events.mediaAction = MediaAction::PrevTrack;
            }
        }
    }

    if (events.mediaAction == MediaAction::None) {
        if ((risingMask & kBitA) || ((risingMask & kBitStart) && !(pressedMask & kBitSelect))) {
            events.mediaAction = MediaAction::PlayPause;
        } else if (risingMask & kBitB) {
            events.mediaAction = MediaAction::Mute;
        }
    }

    prevPressedMask_ = pressedMask;
    return events;
}

bool FacesGamepad::readRawState(uint8_t& outByte) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (M5.In_I2C.start(app_cfg::kGamepadI2cAddr, true, app_cfg::kGamepadI2cFreqHz)) {
            // Pass last_nack=true so master sends NACK on the final byte before STOP per I2C spec
            const bool ok = M5.In_I2C.read(&outByte, 1, true);
            M5.In_I2C.stop();
            if (ok) {
                return true;
            }
        } else {
            M5.In_I2C.stop();
        }
        if (attempt == 0) {
            delayMicroseconds(200);
        }
    }
    return false;
}

bool FacesGamepad::readRegisterByte(uint8_t reg, uint8_t& outByte) {
    if (!M5.In_I2C.start(app_cfg::kGamepadI2cAddr, false, app_cfg::kGamepadI2cFreqHz)) {
        M5.In_I2C.stop();
        return false;
    }
    bool ok = M5.In_I2C.write(reg);
    if (ok) {
        ok = M5.In_I2C.restart(app_cfg::kGamepadI2cAddr, true, app_cfg::kGamepadI2cFreqHz);
    }
    if (ok) {
        ok = M5.In_I2C.read(&outByte, 1, true);
    }
    M5.In_I2C.stop();
    return ok;
}

uint8_t FacesGamepad::activeMask(uint8_t activeLowByte) const {
    return static_cast<uint8_t>(~activeLowByte);
}
