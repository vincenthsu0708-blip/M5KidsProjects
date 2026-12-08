/**
 * @file ui_lvgl.h
 * @brief LVGL 9.2.2 display/touch bridge and Now Playing UI for M5Stack CoreS3.
 */

#pragma once

#include <stdint.h>
#include "app_config.h"

struct UiStatusSnapshot {
    bool bleConnected = false;
    int bondedCount = 0;
    bool gamepadPresent = false;
    uint8_t gamepadRawByte = 0xFF;
    uint8_t gamepadDevId = 0;
    uint8_t gamepadFwVer = 0;
    uint8_t batteryPct = 100;
    bool isCharging = false;
    VolumeSpeedMode speedMode = VolumeSpeedMode::FiioR7;
    uint8_t unbondProgressPct = 0;
    bool isPlaying = false;
    bool isMuted = false;
    bool volCalibrated = false;
    uint8_t volJump = 1;
    uint8_t volStep = 0;
    uint8_t volMaxSteps = 120;
    uint8_t estVolumePct = 0;
    uint8_t brightness = 80; // Percentage 10..100%
    uint16_t screenSleepSec = app_cfg::kDefaultScreenSleepSec; // 0 = Always On
};

using ActionCallback = void (*)(MediaAction action);
using PlaySyncCallback = void (*)();
using SpeedModeChangeCallback = void (*)(VolumeSpeedMode newMode);
using VolJumpChangeCallback = void (*)(uint8_t newJump);
using VolManualSetCallback = void (*)(bool calibrated, uint8_t value);
using BrightnessChangeCallback = void (*)(uint8_t newBrightness);
using ScreenSleepChangeCallback = void (*)(uint16_t sleepSec);

struct UiCallbacks {
    ActionCallback onAction = nullptr;
    PlaySyncCallback onPlaySync = nullptr;
    SpeedModeChangeCallback onSpeedModeChange = nullptr;
    VolJumpChangeCallback onVolJumpChange = nullptr;
    VolManualSetCallback onVolManualSet = nullptr;
    BrightnessChangeCallback onBrightnessChange = nullptr;
    ScreenSleepChangeCallback onScreenSleepChange = nullptr;
};

class UiLvgl {
public:
    bool begin(const UiCallbacks& callbacks);
    void update(uint32_t nowMs, const UiStatusSnapshot& status);

    void flashAction(MediaAction action, const char* sourceTag, uint32_t nowMs);
    void showBannerMessage(const char* title, uint32_t nowMs);
    void setTrackMetadata(const char* title, const char* subtitle);
    void setTouchSwallow(bool swallow);
    void setScreenAsleep(bool asleep);

private:
    void buildUi();
    void buildSettingsOverlay(void* scrPtr);
    void buildNumpadOverlay(void* scrPtr);
    void updateActionButtonHighlight(uint32_t nowMs);
    void updateEqualizerAnimation(uint32_t nowMs, bool animate);
    void updateVolumeBarExpand(uint32_t nowMs);
    void triggerAlbumSkipAnim(bool forward);
    void refreshMetadataLabels(const UiStatusSnapshot& status);
    void refreshUncalVolumeLabel(const UiStatusSnapshot& status);

    UiCallbacks callbacks_ = {};

    MediaAction activeFlashAction_ = MediaAction::None;
    uint32_t flashExpireMs_ = 0;
    uint32_t volExpandExpireMs_ = 0;
    bool volExpanded_ = false;
    MediaAction lastVolDir_ = MediaAction::None;
    uint32_t lastEqStepMs_ = 0;
    uint8_t eqPhase_ = 0;
    bool screenAsleep_ = false;

    uint32_t bannerOverrideExpireMs_ = 0;
    bool bannerOverrideActive_ = false;

    // Reserved metadata slots for future Wi-Fi / BLE track & album push
    bool hasCustomMetadata_ = false;
    char customTitle_[64] = {};
    char customSubtitle_[64] = {};

    UiStatusSnapshot lastStatus_ = {};
    bool hasRenderedInitial_ = false;
};
