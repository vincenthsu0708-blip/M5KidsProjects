/**
 * @file main.cpp
 * @brief M5Stack CoreS3 + FACES Bottom3 Gamepad BLE HID Media Remote (Now Playing / FiiO R7 / Android / PC).
 */

#include <Arduino.h>
#include <M5Unified.h>
#include <lvgl.h>

#include "app_config.h"
#include "ble_media_hid.h"
#include "faces_gamepad.h"
#include "ui_lvgl.h"

namespace {

constexpr uint32_t kPowerPollIntervalMs = 2000;

BleMediaHid g_bleHid;
FacesGamepad g_gamepad;
UiLvgl g_ui;

VolumeSpeedMode g_speedMode = VolumeSpeedMode::FiioR7; // Default FiiO R7 (120 steps)
uint8_t g_volJump = 1;                                // 1, 3, or 5 steps per click
bool g_volCalibrated = false;                         // Uses midpoint default until user enters current volume
uint8_t g_volStepPhone = 8;
uint8_t g_volStepR7 = 60;

uint8_t g_brightness = app_cfg::kBrightnessLevels[0];
uint8_t g_brightnessIdx = 0;
uint16_t g_screenSleepSec = app_cfg::kDefaultScreenSleepSec;
bool g_screenAsleep = false;
bool g_swallowTouchUntilRelease = false;
uint32_t g_lastActivityMs = 0;

uint8_t g_batteryPct = 100;
bool g_isCharging = false;
uint32_t g_lastBatteryPollMs = 0;
bool g_wasBleConnected = false;
uint8_t g_prevGamepadRawByte = 0xFF;

// Optimistic local media state (BLE HID is one-way; long-press Play icon syncs manually)
bool g_isPlaying = false;
bool g_isMuted = false;

uint8_t activeVolMax() {
    return (g_speedMode == VolumeSpeedMode::FiioR7) ? 120 : 15;
}

uint8_t& activeVolStepRef() {
    return (g_speedMode == VolumeSpeedMode::FiioR7) ? g_volStepR7 : g_volStepPhone;
}

uint8_t activeVolDefault() {
    return (g_speedMode == VolumeSpeedMode::FiioR7) ? 60 : 8;
}

uint8_t activeVolPct() {
    const uint8_t maxSteps = activeVolMax();
    return static_cast<uint8_t>((static_cast<uint16_t>(activeVolStepRef()) * 100U) / maxSteps);
}

void refreshPowerState() {
    const int bat = M5.Power.getBatteryLevel();
    if (bat >= 0 && bat <= 100) {
        g_batteryPct = static_cast<uint8_t>(bat);
    }
    g_isCharging = (M5.Power.isCharging() == m5::Power_Class::is_charging_t::is_charging);
}

uint8_t brightnessPctToPwm(uint8_t pct) {
    return static_cast<uint8_t>((static_cast<uint16_t>(pct) * 255U + 50U) / 100U);
}

void applyActiveBrightness() {
    const uint8_t pwm = brightnessPctToPwm(g_brightness);
    M5.Display.setBrightness(pwm);
}

void wakeScreen(uint32_t nowMs) {
    g_lastActivityMs = nowMs;
    if (g_screenAsleep) {
        g_screenAsleep = false;
        g_ui.setScreenAsleep(false);
        applyActiveBrightness();
        Serial.printf("[Power] Display wake -> %u%%\n", static_cast<unsigned>(g_brightness));
    }
}

void sleepScreen() {
    if (!g_screenAsleep) {
        g_screenAsleep = true;
        g_ui.setScreenAsleep(true);
        M5.Display.setBrightness(0);
        Serial.println("[Power] Display backlight auto-off (idle)");
    }
}

void setBrightnessValue(uint8_t pct) {
    if (pct < 10) {
        pct = 10;
    } else if (pct > 100) {
        pct = 100;
    }
    g_brightness = pct;
    const uint8_t pwm = brightnessPctToPwm(pct);
    if (!g_screenAsleep) {
        M5.Display.setBrightness(pwm);
    }
    Serial.printf("[Power] Brightness -> %u%% (pwm=%u)\n",
                  static_cast<unsigned>(pct),
                  static_cast<unsigned>(pwm));
}

void dispatchMediaAction(MediaAction action, const char* sourceTag) {
    if (action == MediaAction::None) {
        return;
    }
    const uint32_t now = millis();
    wakeScreen(now);

    bool queued = false;
    uint8_t& curStep = activeVolStepRef();
    const uint8_t maxSteps = activeVolMax();

    if (action == MediaAction::VolUp || action == MediaAction::VolDown) {
        // Prevent runaway queue buildup during rapid hold-repeat when burst > 1
        if (g_bleHid.isConnected() && g_bleHid.queuedCount() > 3) {
            return;
        }
        uint8_t sentCount = 0;
        for (uint8_t i = 0; i < g_volJump; ++i) {
            if (g_bleHid.enqueue(action)) {
                sentCount++;
            }
        }
        queued = (sentCount > 0);
        g_isMuted = false;

        if (action == MediaAction::VolUp) {
            curStep = (curStep + g_volJump > maxSteps) ? maxSteps : (curStep + g_volJump);
        } else {
            curStep = (curStep < g_volJump) ? 0 : (curStep - g_volJump);
        }
    } else {
        queued = g_bleHid.enqueue(action);
        switch (action) {
            case MediaAction::PlayPause:
                g_isPlaying = !g_isPlaying;
                break;
            case MediaAction::Mute:
                g_isMuted = !g_isMuted;
                break;
            case MediaAction::NextTrack:
            case MediaAction::PrevTrack:
                g_isPlaying = true;
                break;
            default:
                break;
        }
    }

    g_ui.flashAction(action, sourceTag, now);

    Serial.printf("[%s] %s -> %s (play=%d mute=%d cal=%d vol=%u/%u jump=%u)\n",
                  sourceTag,
                  mediaActionLabel(action),
                  queued ? "QUEUED" : (g_bleHid.isConnected() ? "DROPPED" : "WAIT_BLE"),
                  g_isPlaying ? 1 : 0,
                  g_isMuted ? 1 : 0,
                  g_volCalibrated ? 1 : 0,
                  static_cast<unsigned>(curStep),
                  static_cast<unsigned>(maxSteps),
                  static_cast<unsigned>(g_volJump));
}

void onTouchMediaAction(MediaAction action) {
    dispatchMediaAction(action, "Touch");
}

void onTouchPlayIconSync() {
    g_isPlaying = !g_isPlaying;
    const uint32_t now = millis();
    wakeScreen(now);
    g_ui.showBannerMessage(g_isPlaying ? "SYNC: PLAYING" : "SYNC: PAUSED", now);
    Serial.printf("[UI] Play/Pause icon manually synced to %s (no BLE sent)\n",
                  g_isPlaying ? "PLAYING" : "PAUSED");
}

void onSettingsModeChange(VolumeSpeedMode newMode) {
    if (g_speedMode != newMode) {
        g_speedMode = newMode;
        g_volCalibrated = false;
        activeVolStepRef() = activeVolDefault();
    }
    const uint32_t now = millis();
    wakeScreen(now);
    const char* label = (g_speedMode == VolumeSpeedMode::FiioR7) ? "MODE: FIIO R7" : "MODE: PHONE";
    g_ui.showBannerMessage(label, now);
    Serial.printf("[Settings] Mode -> %s (vol=%u/%u default)\n",
                  label, static_cast<unsigned>(activeVolStepRef()), static_cast<unsigned>(activeVolMax()));
}

void onSettingsVolJumpChange(uint8_t newJump) {
    if (newJump == 1 || newJump == 3 || newJump == 5) {
        g_volJump = newJump;
        wakeScreen(millis());
        Serial.printf("[Settings] Volume jump -> %u\n", static_cast<unsigned>(g_volJump));
    }
}

void onSettingsVolManualSet(bool calibrated, uint8_t value) {
    g_volCalibrated = calibrated;
    wakeScreen(millis());
    const uint8_t maxSteps = activeVolMax();
    if (calibrated) {
        activeVolStepRef() = (value > maxSteps) ? maxSteps : value;
        Serial.printf("[Settings] Volume calibrated -> %u / %u\n",
                      static_cast<unsigned>(activeVolStepRef()),
                      static_cast<unsigned>(maxSteps));
    } else {
        activeVolStepRef() = activeVolDefault();
        Serial.printf("[Settings] Volume reset to midpoint default -> %u / %u\n",
                      static_cast<unsigned>(activeVolStepRef()),
                      static_cast<unsigned>(maxSteps));
    }
}

void onTouchBrightnessChanged(uint8_t newBrightness) {
    wakeScreen(millis());
    setBrightnessValue(newBrightness);
}

void onSettingsScreenSleepChange(uint16_t sleepSec) {
    g_screenSleepSec = sleepSec;
    const uint32_t now = millis();
    wakeScreen(now);
    char msg[24];
    if (sleepSec == 0) {
        snprintf(msg, sizeof(msg), "SLEEP: OFF");
    } else {
        snprintf(msg, sizeof(msg), "SLEEP: %uS", static_cast<unsigned>(sleepSec));
    }
    g_ui.showBannerMessage(msg, now);
    Serial.printf("[Settings] Screen auto-sleep -> %us\n", static_cast<unsigned>(sleepSec));
}

void cycleBrightness(uint32_t nowMs) {
    wakeScreen(nowMs);
    g_brightnessIdx = (g_brightnessIdx + 1) % 3;
    setBrightnessValue(app_cfg::kBrightnessLevels[g_brightnessIdx]);

    const char* labels[3] = { "BRIGHT: 80%", "BRIGHT: 30%", "BRIGHT: 10%" };
    g_ui.showBannerMessage(labels[g_brightnessIdx], nowMs);
}

} // namespace

void setup() {
    Serial.begin(115200);
    delay(150);
    Serial.println("\n[CoreS3-Media] Booting M5Stack CoreS3 + FACES Bottom3 BLE Media Remote...");

    auto cfg = M5.config();
    M5.begin(cfg);
    // M5GFX 0.3.x initializes CoreS3 (ILI9342) natively in 320x240 landscape (rotation=0).
    // Only rotate to 1 if an older M5GFX starts in 240x320 portrait.
    if (M5.Display.width() < M5.Display.height()) {
        M5.Display.setRotation(1);
    }
    setBrightnessValue(g_brightness);

    refreshPowerState();

    g_gamepad.begin();
    g_prevGamepadRawByte = g_gamepad.rawByte();
    g_bleHid.setBatteryLevel(g_batteryPct);
    g_bleHid.begin();

    UiCallbacks cb;
    cb.onAction = onTouchMediaAction;
    cb.onPlaySync = onTouchPlayIconSync;
    cb.onSpeedModeChange = onSettingsModeChange;
    cb.onVolJumpChange = onSettingsVolJumpChange;
    cb.onVolManualSet = onSettingsVolManualSet;
    cb.onBrightnessChange = onTouchBrightnessChanged;
    cb.onScreenSleepChange = onSettingsScreenSleepChange;

    if (!g_ui.begin(cb)) {
        Serial.println("[CoreS3-Media] UI init failed!");
    }

    g_lastActivityMs = millis();
}

void loop() {
    M5.update();
    const uint32_t now = millis();

    // 0. Touch wake-up & activity tracking (first tap while asleep only wakes screen to prevent mis-taps)
    const auto touchDetail = M5.Touch.getDetail();
    const bool touchActive = (M5.Touch.getCount() > 0) && touchDetail.isPressed();
    if (touchActive) {
        if (g_screenAsleep) {
            wakeScreen(now);
            g_swallowTouchUntilRelease = true;
            g_ui.setTouchSwallow(true);
        } else if (!g_swallowTouchUntilRelease) {
            g_lastActivityMs = now;
        }
    } else if (g_swallowTouchUntilRelease) {
        g_swallowTouchUntilRelease = false;
        g_ui.setTouchSwallow(false);
    }

    // Restore midpoint defaults when BLE disconnects until user inputs current volume
    const bool bleConn = g_bleHid.isConnected();
    if (bleConn != g_wasBleConnected) {
        wakeScreen(now);
    }
    if (g_wasBleConnected && !bleConn) {
        g_volCalibrated = false;
        g_volStepPhone = 8;
        g_volStepR7 = 60;
    }
    g_wasBleConnected = bleConn;

    // 1. Poll FACES Gamepad (0x08 via M5.In_I2C)
    const GamepadEvents gpEvents = g_gamepad.update(now, g_speedMode);
    const uint8_t curGamepadRaw = g_gamepad.rawByte();
    if (g_gamepad.isPresent() && curGamepadRaw != g_prevGamepadRawByte) {
        g_prevGamepadRawByte = curGamepadRaw;
        wakeScreen(now);
    } else {
        g_prevGamepadRawByte = curGamepadRaw;
    }
    if (gpEvents.unbondTriggered) {
        wakeScreen(now);
        g_bleHid.clearAllBonds();
        g_volCalibrated = false;
        g_volStepPhone = 8;
        g_volStepR7 = 60;
        g_ui.showBannerMessage("BONDS CLEARED", now);
    } else if (gpEvents.brightnessToggle) {
        cycleBrightness(now);
    } else if (gpEvents.mediaAction != MediaAction::None) {
        dispatchMediaAction(gpEvents.mediaAction, "Gamepad");
    }

    // 2. Auto-off screen backlight when idle
    if (!g_screenAsleep && g_screenSleepSec > 0 &&
        (now - g_lastActivityMs >= static_cast<uint32_t>(g_screenSleepSec) * 1000UL)) {
        sleepScreen();
    }

    // 3. Drive non-blocking BLE HID press/release state machine
    g_bleHid.update(now);

    // 4. Periodically update battery percentage & charging status
    if (now - g_lastBatteryPollMs >= kPowerPollIntervalMs) {
        g_lastBatteryPollMs = now;
        refreshPowerState();
        g_bleHid.setBatteryLevel(g_batteryPct);
    }

    // 5. Refresh LVGL UI and handle rendering
    UiStatusSnapshot snap;
    snap.bleConnected = bleConn;
    snap.bondedCount = g_bleHid.bondedCount();
    snap.gamepadPresent = g_gamepad.isPresent();
    snap.gamepadRawByte = g_gamepad.rawByte();
    snap.gamepadDevId = g_gamepad.deviceId();
    snap.gamepadFwVer = g_gamepad.fwVersion();
    snap.batteryPct = g_batteryPct;
    snap.isCharging = g_isCharging;
    snap.speedMode = g_speedMode;
    snap.unbondProgressPct = g_gamepad.unbondProgressPct();
    snap.isPlaying = g_isPlaying;
    snap.isMuted = g_isMuted;
    snap.volCalibrated = g_volCalibrated;
    snap.volJump = g_volJump;
    snap.volStep = activeVolStepRef();
    snap.volMaxSteps = activeVolMax();
    snap.estVolumePct = activeVolPct();
    snap.brightness = g_brightness;
    snap.screenSleepSec = g_screenSleepSec;

    g_ui.update(now, snap);
    lv_timer_handler();

    delay(2);
}
