/**
 * @file faces_gamepad.h
 * @brief Non-blocking FACES Bottom3 Gamepad (I2C 0x08) reader via M5.In_I2C.
 */

#pragma once

#include <stdint.h>
#include "app_config.h"

struct GamepadEvents {
    MediaAction mediaAction = MediaAction::None;
    bool brightnessToggle = false;
    bool unbondTriggered = false;
};

class FacesGamepad {
public:
    bool begin();
    GamepadEvents update(uint32_t nowMs, VolumeSpeedMode speedMode);

    bool isPresent() const { return present_; }
    uint8_t rawByte() const { return stableState_; }
    uint8_t deviceId() const { return deviceId_; }
    uint8_t fwVersion() const { return fwVersion_; }
    uint8_t unbondProgressPct() const { return unbondProgressPct_; }

private:
    enum class DpadAxis : uint8_t {
        None = 0,
        Vertical,
        Horizontal
    };

    bool readRawState(uint8_t& outByte);
    bool readRegisterByte(uint8_t reg, uint8_t& outByte);
    uint8_t activeMask(uint8_t activeLowByte) const;

    bool present_ = false;
    uint8_t consecutiveErrors_ = 0;
    uint8_t deviceId_ = 0;
    uint8_t fwVersion_ = 0;

    uint32_t lastPollMs_ = 0;

    // Debounce state (Active-LOW raw byte, 0xFF = released)
    uint8_t lastSample_ = 0xFF;
    uint32_t lastSampleChangeMs_ = 0;
    uint8_t stableState_ = 0xFF;
    uint8_t prevPressedMask_ = 0x00;

    // D-pad axis lock (prevents accidental track skip while adjusting volume)
    DpadAxis lockedAxis_ = DpadAxis::None;

    // Volume auto-repeat state (UP / DOWN)
    uint8_t repeatDirMask_ = 0x00; // 0x01 (UP) or 0x02 (DOWN)
    uint32_t repeatStartMs_ = 0;
    uint32_t lastRepeatFireMs_ = 0;
    bool repeatInitialDone_ = false;

    // SELECT + START combo unbond & single SELECT release toggle
    bool comboActive_ = false;
    bool comboHandled_ = false;
    bool selectUsedInCombo_ = false;
    uint32_t comboStartMs_ = 0;
    uint8_t unbondProgressPct_ = 0;
};
