#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "audio_ptt.h"
#include "intercom_config.h"
#include "intercom_signaling.h"
#include "tab5_camera.h"
#include "tab5_video_streamer.h"
#include "video_receiver.h"
#include "wifi_credentials.h"

// Prevent M5GFX 0.3.0's unused Panel_LT8912B HDMI driver from pulling in legacy/ng I2C conflict.
extern "C" esp_err_t __wrap_esp_lcd_new_panel_io_i2c_v2(
    void* bus,
    const void* io_config,
    void* ret_io)
{
  (void)bus;
  (void)io_config;
  (void)ret_io;
  return ESP_ERR_NOT_SUPPORTED;
}

namespace {

struct Rect {
  int x;
  int y;
  int w;
  int h;
};

constexpr Rect kHeaderRect = {0, 0, intercom::kScreenWidth, 78};
constexpr Rect kStageRect = {24, 98, 760, 598};
constexpr Rect kBannerRect = {44, 114, 720, 108};
constexpr Rect kMascotAreaRect = {44, 236, 300, 348};
constexpr Rect kBubbleRect = {356, 238, 408, 126};
constexpr Rect kLogBoxRect = {356, 378, 408, 206};
constexpr Rect kAudioBarRect = {44, 598, 720, 80};

// Connected live video stage regions (inside kStageRect)
constexpr Rect kVideoTopBarRect = {44, 108, 720, 48};
constexpr Rect kVideoRect = {84, 162, 640, 480};
constexpr Rect kVideoBottomRect = {44, 650, 720, 36};

constexpr Rect kPrimaryCallRect = {808, 98, 448, 220};
constexpr Rect kConnHangupBtnRect = {808, 98, 214, 220};
constexpr Rect kConnSelfCardRect = {1036, 98, 220, 220};
constexpr Rect kConnSelfPreviewRect = {1066, 144, 160, 88};
constexpr Rect kAcceptBtnRect = {808, 98, 214, 220};
constexpr Rect kRejectBtnRect = {1042, 98, 214, 220};
constexpr Rect kPttBtnRect = {808, 338, 448, 130};
constexpr Rect kBeepBtnRect = {808, 480, 214, 60};
constexpr Rect kSettingsBtnRect = {1042, 480, 214, 60};
constexpr Rect kNetBtnRect = {808, 554, 214, 142};
constexpr Rect kReconnBtnRect = {1042, 554, 214, 142};

// Settings screen layout (below 78 px header)
constexpr Rect kSetCardRect = {140, 104, 1000, 588};
constexpr Rect kSetBarRect = {200, 282, 880, 62};
constexpr Rect kSetDimBtnRect = {190, 404, 260, 96};
constexpr Rect kSetBackBtnRect = {480, 404, 320, 96};
constexpr Rect kSetBrightBtnRect = {830, 404, 260, 96};
constexpr Rect kSetDefCamBtnRect = {190, 524, 436, 136};
constexpr Rect kSetCamTestBtnRect = {654, 524, 436, 136};

// Front camera independent verification screen layout (below 78 px header)
constexpr Rect kCamCardRect = {24, 96, 700, 598};
constexpr Rect kCamPreviewRect = {54, 168, 640, 360};
constexpr Rect kCamMetricRect = {44, 544, 660, 134};
constexpr Rect kCamCheckCardRect = {748, 96, 508, 250};
constexpr Rect kCamMirrorBtnRect = {748, 364, 244, 140};
constexpr Rect kCamRestartBtnRect = {1012, 364, 244, 140};
constexpr Rect kCamBackBtnRect = {748, 524, 508, 170};

constexpr uint32_t kTouchGuardMs = 350;
constexpr uint32_t kPttHudRefreshMs = 150;
constexpr uint32_t kRingBlinkMs = 300;
constexpr uint32_t kBatteryPollMs = 500;
constexpr uint32_t kBatteryLogIntervalMs = 30000;
constexpr uint32_t kBrightnessSaveDebounceMs = 1500;
constexpr uint32_t kRssiPollMs = 1000;
constexpr int kRssiWeakEnterDbm = -80;
constexpr int kRssiWeakExitDbm = -73;
constexpr uint8_t kWeakEnterStreak = 3;
constexpr uint8_t kWeakExitStreak = 5;
constexpr uint32_t kWeakMinHoldMs = 6000;
constexpr uint32_t kCamRetryCooldownMs = 3000;

constexpr uint8_t kBrightnessLevels[8] = {32, 64, 96, 128, 160, 192, 224, 255};
constexpr uint8_t kBrightnessPercents[8] = {15, 25, 40, 50, 65, 75, 90, 100};
constexpr size_t kDefaultBrightnessIdx = 5;
constexpr bool kDefaultCallCamEnabled = false;
constexpr const char* kPrefsNamespace = "intercom";
constexpr const char* kPrefsBrightnessKey = "bright_idx";
constexpr const char* kPrefsDefaultCamKey = "def_cam_on";

// Kawaii Pastel Candy RGB565 Palette ("小熊波波對講機")
constexpr uint16_t kColorBg = 0xFFDD;          // #FFF8EA warm cream
constexpr uint16_t kColorPanel = 0xFFFF;       // #FFFFFF pure card white
constexpr uint16_t kColorCardShadow = 0xE6F9;  // #EADCC8 soft warm shadow
constexpr uint16_t kColorHeader = 0x5DFD;      // #5BC0EB sky blue header
constexpr uint16_t kColorBorder = 0xE6D7;      // #E5DAB8 gentle border
constexpr uint16_t kColorCocoa = 0x49A5;       // #4A342E primary warm dark text
constexpr uint16_t kColorCocoaSoft = 0x7B2D;   // #7A645D secondary text
constexpr uint16_t kColorCreamInset = 0xFFFA;  // #FFFDF0 soft cream log box

constexpr uint16_t kColorMint = 0x4E51;        // #4CC98A mint call/accept
constexpr uint16_t kColorMintDark = 0x34CC;
constexpr uint16_t kColorCoral = 0xFB70;       // #FF6B81 coral hangup/reject
constexpr uint16_t kColorCoralDark = 0xD22B;
constexpr uint16_t kColorOrange = 0xFD47;      // #FFA93A sunny talk
constexpr uint16_t kColorOrangeDark = 0xD423;
constexpr uint16_t kColorCherry = 0xFA6D;      // #FF4D6D active recording
constexpr uint16_t kColorCherryDark = 0xC1C8;
constexpr uint16_t kColorButter = 0xFE8C;      // #FFD166 butter yellow beep
constexpr uint16_t kColorButterDark = 0xDCA4;
constexpr uint16_t kColorBabyBlue = 0x55BD;    // #56B4E9 soft blue net
constexpr uint16_t kColorBabyBlueDark = 0x3416;
constexpr uint16_t kColorLavender = 0xA57F;    // #A6AEFF lavender reconnect
constexpr uint16_t kColorLavenderDark = 0x7419;
constexpr uint16_t kColorSkyCyan = 0x469E;      // #48D1F5 remote speaking cyan
constexpr uint16_t kColorSkyCyanDark = 0x2498;
constexpr uint16_t kColorGrape = 0x9BF7;        // #9B7EDE lavender-purple settings
constexpr uint16_t kColorGrapeDark = 0x6B15;
constexpr uint16_t kColorSoftGray = 0xB596;
constexpr uint16_t kColorSoftGrayDark = 0x8C71;

// Bear Mascot Colors
constexpr uint16_t kBearEar = 0xD4E8;          // #D69E46 caramel ear
constexpr uint16_t kBearFace = 0xE5CA;         // #E6B856 bear fur
constexpr uint16_t kBearEarPink = 0xFD79;      // #FFAECC inner ear pink
constexpr uint16_t kBearCheek = 0xFCBA;        // #FF97B7 rosy cheek
constexpr uint16_t kBearSnout = 0xFFFB;        // #FFFDF5 cream muzzle

enum class IconKind {
  None,
  Phone,
  Cross,
  Mic,
  Note,
  Wifi,
  Refresh,
  Sun,
  Camera
};

enum class ScreenMode {
  Main,
  Settings,
  CameraTest
};

struct Tab5BatteryMonitor {
  enum class State {
    Detecting,
    BatteryDischarging,
    BatteryCharging,
    BatteryFullUsb,
    UsbNoBattery
  };

  State state = State::Detecting;
  uint32_t lastPollMs = 0;
  uint32_t lastLogMs = 0;
  uint32_t sawtoothCooldownUntilMs = 0;
  bool hasPrevMv = false;
  int16_t prevMv = 0;
  bool hasFiltered = false;
  float filteredMv = 0.0f;
  int32_t lastCurrentMa = 0;
  int16_t lastRawMv = 0;
  int displayedPct = -1;
  uint8_t chargeStreak = 0;
  uint8_t absentStreak = 0;
  uint8_t steadyIdleStreak = 0;
  char lastBadge[40] = "電源偵測中";
  uint16_t lastBg = TFT_WHITE;
  uint16_t lastFg = kColorCocoaSoft;

  static int clampPct(int pct)
  {
    return (pct < 0) ? 0 : (pct > 100 ? 100 : pct);
  }

  void formatBadge(char* out, size_t len, uint16_t& bgOut, uint16_t& fgOut) const
  {
    switch (state) {
      case State::Detecting:
        bgOut = TFT_WHITE;
        fgOut = kColorCocoaSoft;
        std::snprintf(out, len, "電源偵測中");
        break;
      case State::UsbNoBattery:
        bgOut = 0xEFFD;
        fgOut = kColorBabyBlueDark;
        std::snprintf(out, len, "USB 供電中");
        break;
      case State::BatteryCharging:
        bgOut = 0xE7FA;
        fgOut = kColorMintDark;
        std::snprintf(out, len, "電量 %d%% 充電", displayedPct >= 0 ? displayedPct : 0);
        break;
      case State::BatteryFullUsb:
        bgOut = 0xE7FA;
        fgOut = kColorMintDark;
        if (displayedPct >= 98) {
          std::snprintf(out, len, "滿電 插電");
        } else {
          std::snprintf(out, len, "電量 %d%% 插電", displayedPct >= 0 ? displayedPct : 0);
        }
        break;
      case State::BatteryDischarging:
        if (displayedPct >= 0 && displayedPct <= 20) {
          bgOut = 0xFEEF;
          fgOut = kColorCoralDark;
        } else {
          bgOut = TFT_WHITE;
          fgOut = kColorCocoa;
        }
        std::snprintf(out, len, "電量 %d%%", displayedPct >= 0 ? displayedPct : 0);
        break;
    }
  }

  bool update(uint32_t nowMs, bool force = false)
  {
    if (!force && (nowMs - lastPollMs) < kBatteryPollMs) {
      return false;
    }
    lastPollMs = nowMs;

    float amp = 0.0f;
    if (!M5.Power.Ina226.readShuntCurrent(&amp)) {
      // Skip corrupted I2C read completely so transient bus glitches never produce 0%.
      return false;
    }
    const int32_t mA = static_cast<int32_t>(-1000.0f * amp);
    const int16_t rawMv = M5.Power.getBatteryVoltage();
    lastCurrentMa = mA;
    lastRawMv = rawMv;

    const State prevState = state;
    if (mA < -25 && rawMv >= 5400 && rawMv <= 8800) {
      state = State::BatteryDischarging;
      chargeStreak = 0;
      absentStreak = 0;
      steadyIdleStreak = 0;
    } else if (mA > 30 && rawMv >= 5400 && rawMv <= 8800) {
      if (chargeStreak < 255) {
        ++chargeStreak;
      }
      absentStreak = 0;
      steadyIdleStreak = 0;
      if (chargeStreak >= 2) {
        state = State::BatteryCharging;
      }
    } else {
      chargeStreak = 0;
      const bool sawtooth = hasPrevMv && (std::abs(rawMv - prevMv) > 350);
      if (sawtooth) {
        state = State::UsbNoBattery;
        steadyIdleStreak = 0;
        absentStreak = 0;
        sawtoothCooldownUntilMs = nowMs + 30000;
      } else if (rawMv < 5600 || rawMv > 8650) {
        if (absentStreak < 255) {
          ++absentStreak;
        }
        steadyIdleStreak = 0;
        sawtoothCooldownUntilMs = nowMs + 30000;
        if (absentStreak >= 2 || state == State::Detecting) {
          state = State::UsbNoBattery;
        }
      } else if (rawMv >= 6000 && rawMv <= 8550
          && (!hasPrevMv || std::abs(rawMv - prevMv) <= 60)) {
        absentStreak = 0;
        if (steadyIdleStreak < 255) {
          ++steadyIdleStreak;
        }
        if (state == State::BatteryCharging || state == State::BatteryDischarging) {
          state = State::BatteryFullUsb;
        } else if (state == State::Detecting && steadyIdleStreak >= 6) {
          state = State::BatteryFullUsb;
        } else if (state == State::UsbNoBattery
            && static_cast<int32_t>(nowMs - sawtoothCooldownUntilMs) >= 0
            && steadyIdleStreak >= 40) {
          state = State::BatteryFullUsb;
        }
      } else {
        // Unstable voltage while idle inside nominal window: do not affirm battery presence.
        steadyIdleStreak = 0;
      }
    }

    prevMv = rawMv;
    hasPrevMv = true;

    const bool hasBattery = (state == State::BatteryDischarging
        || state == State::BatteryCharging
        || state == State::BatteryFullUsb);
    if (hasBattery && rawMv >= 5400 && rawMv <= 8800) {
      filteredMv = hasFiltered
          ? (filteredMv * 0.75f + static_cast<float>(rawMv) * 0.25f)
          : static_cast<float>(rawMv);
      hasFiltered = true;

      const float compMv = filteredMv
          - ((mA > 50) ? (static_cast<float>(mA) * 0.15f) : 0.0f);
      const float cellMv = compMv * 0.5f;
      const int rawPct = clampPct(static_cast<int>((cellMv - 3300.0f) * 100.0f / 850.0f + 0.5f));
      if (displayedPct < 0
          || state != prevState
          || rawPct == 0
          || rawPct == 100
          || std::abs(rawPct - displayedPct) >= 2) {
        displayedPct = rawPct;
      }
    } else if (state == State::UsbNoBattery) {
      hasFiltered = false;
      displayedPct = -1;
    }

    char nextBadge[40];
    uint16_t nextBg = TFT_WHITE;
    uint16_t nextFg = kColorCocoa;
    formatBadge(nextBadge, sizeof(nextBadge), nextBg, nextFg);

    const bool visualChanged = (std::strcmp(nextBadge, lastBadge) != 0)
        || (nextBg != lastBg)
        || (nextFg != lastFg);
    if (visualChanged) {
      std::snprintf(lastBadge, sizeof(lastBadge), "%s", nextBadge);
      lastBg = nextBg;
      lastFg = nextFg;
    }

    if (state != prevState || (nowMs - lastLogMs) >= kBatteryLogIntervalMs) {
      lastLogMs = nowMs;
      Serial.printf("[PWR] mv=%d filt=%d mA=%ld state=%d pct=%d\n",
          static_cast<int>(lastRawMv),
          static_cast<int>(hasFiltered ? filteredMv : 0.0f),
          static_cast<long>(lastCurrentMa),
          static_cast<int>(state),
          displayedPct);
    }

    return visualChanged;
  }
};

struct Tab5SignalMonitor {
  bool valid = false;
  bool hasFiltered = false;
  float filteredRssi = -65.0f;
  int displayedDbm = 0;
  int bars = 0;
  bool weakPaused = false;
  uint8_t weakStreak = 0;
  uint8_t goodStreak = 0;
  uint32_t weakEnteredMs = 0;
  uint32_t lastPollMs = 0;

  bool update(uint32_t nowMs, intercom::IntercomSignaling::NetStatus netStatus, bool force = false)
  {
    if (!force && (nowMs - lastPollMs) < kRssiPollMs) {
      return false;
    }
    lastPollMs = nowMs;

    int rawRssi = 0;
    bool gotRaw = false;
    if (netStatus == intercom::IntercomSignaling::NetStatus::Connected
        && WiFi.status() == WL_CONNECTED) {
      const int r = WiFi.RSSI();
      if (r < 0 && r > -120) {
        rawRssi = r;
        gotRaw = true;
      }
    }

    if (!gotRaw) {
      const bool changed = valid || (bars != 0) || weakPaused;
      valid = false;
      hasFiltered = false;
      displayedDbm = 0;
      bars = 0;
      weakPaused = false;
      weakStreak = 0;
      goodStreak = 0;
      return changed;
    }

    filteredRssi = hasFiltered
        ? (filteredRssi * 0.65f + static_cast<float>(rawRssi) * 0.35f)
        : static_cast<float>(rawRssi);
    hasFiltered = true;

    const int roundedDbm = static_cast<int>(std::lround(filteredRssi));
    int nextBars = 1;
    if (roundedDbm >= -60) {
      nextBars = 4;
    } else if (roundedDbm >= -70) {
      nextBars = 3;
    } else if (roundedDbm >= -78) {
      nextBars = 2;
    }

    const bool prevWeak = weakPaused;
    if (!weakPaused) {
      if (roundedDbm <= kRssiWeakEnterDbm) {
        if (weakStreak < 255) {
          ++weakStreak;
        }
        goodStreak = 0;
        if (weakStreak >= kWeakEnterStreak) {
          weakPaused = true;
          weakEnteredMs = nowMs;
          goodStreak = 0;
        }
      } else {
        weakStreak = 0;
      }
    } else {
      if (roundedDbm >= kRssiWeakExitDbm) {
        if (goodStreak < 255) {
          ++goodStreak;
        }
        weakStreak = 0;
        if (goodStreak >= kWeakExitStreak && (nowMs - weakEnteredMs) >= kWeakMinHoldMs) {
          weakPaused = false;
          weakStreak = 0;
        }
      } else {
        goodStreak = 0;
      }
    }

    if (weakPaused != prevWeak) {
      Serial.printf("[RSSI] weak_pause=%d rssi=%ddBm\n",
          weakPaused ? 1 : 0, roundedDbm);
    }

    const bool firstValid = !valid;
    const bool barsChanged = (nextBars != bars);
    const bool weakChanged = (weakPaused != prevWeak);
    const bool dbmChanged = firstValid || (std::abs(roundedDbm - displayedDbm) >= 2);
    valid = true;
    bars = nextBars;
    if (firstValid || barsChanged || weakChanged || dbmChanged) {
      displayedDbm = roundedDbm;
    }
    return firstValid || barsChanged || weakChanged || dbmChanged;
  }
};

intercom::AudioPtt audioPtt;
intercom::IntercomSignaling signaling;
intercom::VideoReceiver videoReceiver;
intercom::Tab5Camera tab5Camera;
intercom::Tab5VideoStreamer tab5VideoStreamer;
Tab5BatteryMonitor batteryMonitor;
Tab5SignalMonitor signalMonitor;
LGFX_Sprite headerSprite(&M5.Display);
uint16_t* uiPipBuf = nullptr;

ScreenMode screenMode = ScreenMode::Main;
size_t brightnessIdx = kDefaultBrightnessIdx;
size_t savedBrightnessIdx = kDefaultBrightnessIdx;
bool defaultCallCamEnabled = kDefaultCallCamEnabled;
bool brightnessDirty = false;
uint32_t lastBrightnessChangeMs = 0;
bool settingsSavedBanner = false;
bool headerDirty = false;
uint32_t lastCamHudMs = 0;

String lastAudioLine = "按住橘色按鈕說話，放開就會學你說話喔！";
intercom::IntercomSignaling::CallState prevCallState =
    intercom::IntercomSignaling::CallState::Idle;

uint32_t touchGuardUntilMs = 0;
uint32_t lastPttUiMs = 0;
uint32_t lastRingChimeMs = 0;
uint32_t lastRingBlinkMs = 0;
uint32_t mediaWindowStartMs = 0;
bool ringBlinkOn = false;
bool prevRemoteTalking = false;
bool videoEverDrawn = false;
bool selfPipEverDrawn = false;
bool userCamEnabled = kDefaultCallCamEnabled;
bool videoStateSyncedOnce = false;
bool lastSentCamOn = false;
bool lastSentWeakPause = false;
bool prevAnyWeakInCall = false;
uint32_t lastCamStartAttemptMs = 0;
float lastSelfTxFps = 0.0f;
bool livePttHeld = false;

void loadBrightnessFromNvs()
{
  Preferences prefs;
  if (prefs.begin(kPrefsNamespace, true)) {
    const uint8_t stored = prefs.getUChar(
        kPrefsBrightnessKey, static_cast<uint8_t>(kDefaultBrightnessIdx));
    defaultCallCamEnabled = prefs.getBool(kPrefsDefaultCamKey, kDefaultCallCamEnabled);
    prefs.end();
    if (stored < sizeof(kBrightnessLevels)) {
      brightnessIdx = stored;
    }
  }
  savedBrightnessIdx = brightnessIdx;
  userCamEnabled = defaultCallCamEnabled;
  brightnessDirty = false;
  M5.Display.setBrightness(kBrightnessLevels[brightnessIdx]);
}

bool saveDefaultCallCamToNvs()
{
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    Serial.println("[NVS] Failed to open Preferences for default_cam.");
    return false;
  }
  prefs.putBool(kPrefsDefaultCamKey, defaultCallCamEnabled);
  prefs.end();
  settingsSavedBanner = !brightnessDirty;
  Serial.printf("[NVS] Saved default_cam=%d\n", defaultCallCamEnabled ? 1 : 0);
  return true;
}

bool saveBrightnessIfDirty()
{
  if (!brightnessDirty) {
    return false;
  }
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    Serial.println("[NVS] Failed to open Preferences for brightness.");
    return false;
  }
  prefs.putUChar(kPrefsBrightnessKey, static_cast<uint8_t>(brightnessIdx));
  prefs.end();
  savedBrightnessIdx = brightnessIdx;
  brightnessDirty = false;
  settingsSavedBanner = true;
  Serial.printf("[NVS] Saved brightness idx=%u (%u%%)\n",
      static_cast<unsigned>(brightnessIdx),
      static_cast<unsigned>(kBrightnessPercents[brightnessIdx]));
  return true;
}

void applyBrightnessIndex(size_t idx, uint32_t nowMs)
{
  if (idx >= sizeof(kBrightnessLevels)) {
    return;
  }
  brightnessIdx = idx;
  M5.Display.setBrightness(kBrightnessLevels[brightnessIdx]);
  brightnessDirty = (brightnessIdx != savedBrightnessIdx);
  lastBrightnessChangeMs = nowMs;
  settingsSavedBanner = false;
}

bool hitRect(const Rect& rect, int x, int y)
{
  return x >= rect.x && x < (rect.x + rect.w)
      && y >= rect.y && y < (rect.y + rect.h);
}

uint16_t callStateAccent(intercom::IntercomSignaling::CallState state)
{
  using CallState = intercom::IntercomSignaling::CallState;
  switch (state) {
    case CallState::Idle:
      return kColorMint;
    case CallState::Calling:
      return kColorOrange;
    case CallState::Ringing:
      return kColorBabyBlue;
    case CallState::Connected:
      return kColorMintDark;
  }
  return kColorMint;
}

void drawCuteHeart(int cx, int cy, int r, uint16_t color)
{
  M5.Display.fillCircle(cx - r / 2, cy - r / 4, r / 2 + 1, color);
  M5.Display.fillCircle(cx + r / 2, cy - r / 4, r / 2 + 1, color);
  M5.Display.fillTriangle(
      cx - r - 1, cy - r / 8,
      cx + r + 1, cy - r / 8,
      cx, cy + r + 2,
      color);
}

void drawCuteStarOn(LovyanGFX& target, int cx, int cy, int r, uint16_t color)
{
  target.fillTriangle(cx, cy - r, cx - r / 2, cy + r / 2, cx + r / 2, cy + r / 2, color);
  target.fillTriangle(cx, cy + r, cx - r / 2, cy - r / 2, cx + r / 2, cy - r / 2, color);
  target.fillTriangle(cx - r, cy, cx + r / 2, cy - r / 2, cx + r / 2, cy + r / 2, color);
  target.fillTriangle(cx + r, cy, cx - r / 2, cy - r / 2, cx - r / 2, cy + r / 2, color);
}

void drawCuteStar(int cx, int cy, int r, uint16_t color)
{
  drawCuteStarOn(M5.Display, cx, cy, r, color);
}

void drawButtonIcon(IconKind icon, int cx, int cy, uint16_t fgColor)
{
  switch (icon) {
    case IconKind::None:
      break;
    case IconKind::Phone:
      M5.Display.fillRoundRect(cx - 14, cy - 10, 28, 9, 4, fgColor);
      M5.Display.fillCircle(cx - 10, cy - 1, 5, fgColor);
      M5.Display.fillCircle(cx + 10, cy - 1, 5, fgColor);
      M5.Display.fillRect(cx - 4, cy - 1, 8, 7, fgColor);
      M5.Display.fillCircle(cx, cy + 8, 5, fgColor);
      break;
    case IconKind::Cross:
      M5.Display.fillCircle(cx, cy, 15, fgColor);
      M5.Display.drawLine(cx - 6, cy - 6, cx + 6, cy + 6, kColorCoral);
      M5.Display.drawLine(cx - 6, cy - 5, cx + 5, cy + 6, kColorCoral);
      M5.Display.drawLine(cx + 6, cy - 6, cx - 6, cy + 6, kColorCoral);
      M5.Display.drawLine(cx + 5, cy - 6, cx - 6, cy + 5, kColorCoral);
      break;
    case IconKind::Mic:
      M5.Display.fillRoundRect(cx - 6, cy - 14, 12, 18, 6, fgColor);
      M5.Display.fillArc(cx, cy + 2, 10, 13, 0, 180, fgColor);
      M5.Display.fillRect(cx - 2, cy + 12, 4, 5, fgColor);
      M5.Display.fillRect(cx - 8, cy + 16, 16, 3, fgColor);
      break;
    case IconKind::Note:
      M5.Display.fillCircle(cx - 6, cy + 6, 5, fgColor);
      M5.Display.fillCircle(cx + 8, cy + 4, 5, fgColor);
      M5.Display.fillRect(cx - 3, cy - 10, 3, 16, fgColor);
      M5.Display.fillRect(cx + 11, cy - 12, 3, 16, fgColor);
      M5.Display.fillRect(cx - 3, cy - 12, 17, 4, fgColor);
      break;
    case IconKind::Wifi:
      M5.Display.fillCircle(cx, cy + 9, 4, fgColor);
      M5.Display.fillArc(cx, cy + 9, 9, 12, 220, 320, fgColor);
      M5.Display.fillArc(cx, cy + 9, 16, 19, 215, 325, fgColor);
      break;
    case IconKind::Refresh:
      M5.Display.fillArc(cx, cy, 10, 14, 40, 320, fgColor);
      M5.Display.fillTriangle(cx + 8, cy - 13, cx + 16, cy - 6, cx + 6, cy - 4, fgColor);
      break;
    case IconKind::Sun:
      M5.Display.fillCircle(cx, cy, 7, fgColor);
      M5.Display.fillRect(cx - 1, cy - 14, 3, 5, fgColor);
      M5.Display.fillRect(cx - 1, cy + 10, 3, 5, fgColor);
      M5.Display.fillRect(cx - 14, cy - 1, 5, 3, fgColor);
      M5.Display.fillRect(cx + 10, cy - 1, 5, 3, fgColor);
      M5.Display.drawLine(cx - 10, cy - 10, cx - 6, cy - 6, fgColor);
      M5.Display.drawLine(cx - 9, cy - 10, cx - 5, cy - 6, fgColor);
      M5.Display.drawLine(cx + 10, cy - 10, cx + 6, cy - 6, fgColor);
      M5.Display.drawLine(cx + 9, cy - 10, cx + 5, cy - 6, fgColor);
      M5.Display.drawLine(cx - 10, cy + 10, cx - 6, cy + 6, fgColor);
      M5.Display.drawLine(cx - 9, cy + 10, cx - 5, cy + 6, fgColor);
      M5.Display.drawLine(cx + 10, cy + 10, cx + 6, cy + 6, fgColor);
      M5.Display.drawLine(cx + 9, cy + 10, cx + 5, cy + 6, fgColor);
      break;
    case IconKind::Camera:
      M5.Display.fillRoundRect(cx - 14, cy - 8, 28, 18, 4, fgColor);
      M5.Display.fillRoundRect(cx - 7, cy - 13, 14, 6, 2, fgColor);
      M5.Display.drawCircle(cx, cy + 1, 6, kColorCocoa);
      M5.Display.fillCircle(cx, cy + 1, 4, kColorBabyBlue);
      break;
  }
}

void drawJellyButton(
    const Rect& rect,
    uint16_t fillColor,
    uint16_t shadowColor,
    IconKind icon,
    const char* line1,
    const char* line2 = nullptr,
    bool largeTitle = false,
    uint16_t textColor = TFT_WHITE,
    uint16_t subTextColor = 0xFFF8)
{
  // Bottom 3D jelly lip
  M5.Display.fillRoundRect(rect.x, rect.y + 6, rect.w, rect.h - 2, 22, shadowColor);
  // Top squishy candy body
  M5.Display.fillRoundRect(rect.x, rect.y, rect.w, rect.h - 6, 22, fillColor);
  M5.Display.drawRoundRect(rect.x, rect.y, rect.w, rect.h - 6, 22, TFT_WHITE);
  // Cute glossy highlight pill at top-left
  M5.Display.fillRoundRect(rect.x + 18, rect.y + 10, 36, 7, 3, TFT_WHITE);

  const int bodyCenterY = rect.y + (rect.h - 6) / 2;
  int textCenterX = rect.x + rect.w / 2;
  if (icon != IconKind::None && (rect.w > 260 || (rect.h <= 70 && rect.w >= 180))) {
    const int iconX = (rect.w > 260) ? (rect.x + 54) : (rect.x + 36);
    drawButtonIcon(icon, iconX, bodyCenterY, textColor);
    textCenterX = rect.x + rect.w / 2 + ((rect.w > 260) ? 20 : 16);
  }

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextDatum(MC_DATUM);

  if (line2 != nullptr && line2[0] != '\0') {
    M5.Display.setTextColor(textColor, fillColor);
    M5.Display.setTextSize(largeTitle ? 2 : 1);
    M5.Display.drawString(line1, textCenterX, bodyCenterY - (largeTitle ? 24 : 18));
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(subTextColor, fillColor);
    M5.Display.drawString(line2, textCenterX, bodyCenterY + (largeTitle ? 32 : 22));
  } else {
    M5.Display.setTextColor(textColor, fillColor);
    M5.Display.setTextSize(largeTitle ? 2 : 1);
    M5.Display.drawString(line1, textCenterX, bodyCenterY);
  }
  M5.Display.setTextSize(1);
}

uint16_t signalBarColor(int bars)
{
  if (bars >= 4) {
    return kColorMintDark;
  }
  if (bars == 3) {
    return kColorMint;
  }
  if (bars == 2) {
    return kColorOrange;
  }
  if (bars == 1) {
    return kColorCoral;
  }
  return kColorSoftGray;
}

void drawSignalBarsOn(
    LovyanGFX& target,
    int x,
    int y,
    int bars,
    uint16_t activeColor,
    uint16_t dimColor)
{
  constexpr int kHeights[4] = {6, 10, 15, 20};
  for (int i = 0; i < 4; ++i) {
    const int bx = x + i * 7;
    const int bh = kHeights[i];
    const int by = y + (20 - bh);
    target.fillRect(bx, by, 4, bh, (i < bars) ? activeColor : dimColor);
  }
}

void renderHeaderContents(LovyanGFX& target)
{
  target.fillRect(0, 0, kHeaderRect.w, kHeaderRect.h, kColorHeader);
  target.drawFastHLine(0, kHeaderRect.h - 1, intercom::kScreenWidth, kColorBorder);

  // Cute white clouds along header bottom
  target.fillCircle(72, 74, 16, TFT_WHITE);
  target.fillCircle(94, 76, 12, TFT_WHITE);
  target.fillCircle(1180, 75, 14, TFT_WHITE);

  drawCuteStarOn(target, 38, 39, 13, kColorButter);
  target.setFont(&fonts::efontTW_24_b);
  target.setTextSize(1);
  target.setTextDatum(ML_DATUM);
  target.setTextColor(TFT_WHITE, kColorHeader);
  target.drawString("小熊波波對講機", 58, 39);

  // Profile pill
  const bool isDirect =
      signaling.netProfile() == intercom::IntercomSignaling::NetProfile::DirectAp;
  const bool wifiOk =
      signaling.netStatus() == intercom::IntercomSignaling::NetStatus::Connected;
  const uint16_t netPill = wifiOk ? TFT_WHITE : kColorButter;
  target.fillRoundRect(238, 16, 124, 46, 22, netPill);
  target.setTextDatum(MC_DATUM);
  target.setTextColor(kColorCocoa, netPill);
  target.drawString(signaling.profileText(), 300, 39);

  // Wi-Fi SSID + IP text (bounded left of x=672 so RSSI pill never collides)
  char wifiInfo[96];
  if (wifiOk) {
    std::snprintf(wifiInfo, sizeof(wifiInfo), "%s (%s)",
        isDirect ? "小熊熱點" : signaling.activeSsid().c_str(),
        signaling.ipAddress().c_str());
    if (target.textWidth(wifiInfo) > 292) {
      std::snprintf(wifiInfo, sizeof(wifiInfo), "%s", signaling.ipAddress().c_str());
    }
  } else {
    std::snprintf(wifiInfo, sizeof(wifiInfo), "正在找 %s...", signaling.activeSsid().c_str());
    if (target.textWidth(wifiInfo) > 292) {
      std::snprintf(wifiInfo, sizeof(wifiInfo), "正在找熱點...");
    }
  }
  target.setTextDatum(ML_DATUM);
  target.setTextColor(TFT_WHITE, kColorHeader);
  target.drawString(wifiInfo, 374, 39);

  // RSSI Wi-Fi signal pill (x=678..812)
  const uint16_t sigBg = (signalMonitor.weakPaused || (signalMonitor.valid && signalMonitor.bars <= 1))
      ? 0xFFF2
      : TFT_WHITE;
  target.fillRoundRect(678, 16, 134, 46, 22, sigBg);
  target.drawRoundRect(678, 16, 134, 46, 22, kColorBorder);
  const int drawBars = signalMonitor.valid ? signalMonitor.bars : 0;
  drawSignalBarsOn(target, 690, 29, drawBars, signalBarColor(drawBars), 0xDEFB);
  char sigBuf[16];
  if (signalMonitor.valid) {
    std::snprintf(sigBuf, sizeof(sigBuf), "%ddB", signalMonitor.displayedDbm);
  } else {
    std::snprintf(sigBuf, sizeof(sigBuf), "--dB");
  }
  target.setTextDatum(MC_DATUM);
  target.setTextColor(signalMonitor.weakPaused ? kColorOrangeDark : kColorCocoa, sigBg);
  target.drawString(sigBuf, 766, 39);

  // Peer status pill (x=822..1052)
  const bool peerOk = signaling.peerConnected();
  const uint16_t peerBg = peerOk ? kColorMint : kColorButter;
  const uint16_t peerFg = peerOk ? TFT_WHITE : kColorCocoa;
  const String peerStr = signaling.peerAddressText();
  target.fillRoundRect(822, 16, 230, 46, 22, peerBg);
  target.drawRoundRect(822, 16, 230, 46, 22, TFT_WHITE);
  target.setTextDatum(MC_DATUM);
  target.setTextColor(peerFg, peerBg);
  target.drawString(peerStr.c_str(), 937, 39);

  // Battery pill (filtered INA226 voltage/current telemetry, x=1066..1256)
  char batBuf[40];
  uint16_t batBg = TFT_WHITE;
  uint16_t batFg = kColorCocoa;
  batteryMonitor.formatBadge(batBuf, sizeof(batBuf), batBg, batFg);
  target.fillRoundRect(1066, 16, 190, 46, 22, batBg);
  target.drawRoundRect(1066, 16, 190, 46, 22, TFT_WHITE);
  target.setTextDatum(MC_DATUM);
  target.setTextColor(batFg, batBg);
  target.drawString(batBuf, 1161, 39);
}

void drawHeader()
{
  headerDirty = false;
  if (headerSprite.getBuffer() != nullptr) {
    renderHeaderContents(headerSprite);
    headerSprite.pushSprite(0, 0);
    return;
  }
  M5.Display.startWrite();
  renderHeaderContents(M5.Display);
  M5.Display.endWrite();
}

void drawStageCallBanner()
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState state = signaling.callState();

  uint16_t fill = 0xF7BE;   // Soft mint cream
  uint16_t titleColor = kColorCocoa;
  if (state == CallState::Calling) {
    fill = 0xFFF2;          // Soft butter cream
    titleColor = kColorOrangeDark;
  } else if (state == CallState::Ringing) {
    fill = ringBlinkOn ? 0xFEEF : 0xEFFD;
    titleColor = ringBlinkOn ? kColorCoralDark : kColorBabyBlueDark;
  } else if (state == CallState::Connected) {
    fill = 0xDF79;          // Soft pastel mint
    titleColor = kColorMintDark;
  }

  const uint16_t border =
      (state == CallState::Ringing && ringBlinkOn) ? kColorButter : callStateAccent(state);

  M5.Display.fillRoundRect(
      kBannerRect.x, kBannerRect.y, kBannerRect.w, kBannerRect.h, 20, fill);
  M5.Display.drawRoundRect(
      kBannerRect.x, kBannerRect.y, kBannerRect.w, kBannerRect.h, 20, border);
  M5.Display.drawRoundRect(
      kBannerRect.x + 1, kBannerRect.y + 1, kBannerRect.w - 2, kBannerRect.h - 2, 19, border);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextSize(2);
  M5.Display.setTextColor(titleColor, fill);
  M5.Display.drawString(
      signaling.callStateText(),
      kBannerRect.x + kBannerRect.w / 2,
      kBannerRect.y + 38);
  M5.Display.setTextSize(1);

  M5.Display.setTextColor(kColorCocoaSoft, fill);
  M5.Display.drawString(
      signaling.lastEvent().c_str(),
      kBannerRect.x + kBannerRect.w / 2,
      kBannerRect.y + 86);
}

void drawBigBearMascot()
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;
  const CallState callState = signaling.callState();
  const PttState pttState = audioPtt.state();

  // Clear mascot zone cleanly so state animations never leave artifacts.
  M5.Display.fillRect(
      kMascotAreaRect.x + 2,
      kMascotAreaRect.y + 2,
      kMascotAreaRect.w - 4,
      kMascotAreaRect.h - 4,
      kColorPanel);

  const int cx = 192;
  const int cy = 412;

  // Soft pastel backdrop circle behind Bear Bobo
  const uint16_t haloColor =
      (pttState == PttState::Recording) ? 0xFEEF
      : (callState == CallState::Connected ? 0xE7FA : 0xFFF4);
  M5.Display.fillCircle(cx, cy + 12, 118, haloColor);

  // Cute bear shoulders & bow tie
  M5.Display.fillEllipse(cx, cy + 92, 68, 42, kBearFace);
  const uint16_t tieColor = (callState == CallState::Connected) ? kColorCoral : kColorMint;
  M5.Display.fillTriangle(cx - 24, cy + 68, cx - 24, cy + 88, cx - 2, cy + 78, tieColor);
  M5.Display.fillTriangle(cx + 24, cy + 68, cx + 24, cy + 88, cx + 2, cy + 78, tieColor);
  M5.Display.fillCircle(cx, cy + 78, 7, kColorButter);

  // Fluffy bear ears
  M5.Display.fillCircle(cx - 52, cy - 52, 26, kBearEar);
  M5.Display.fillCircle(cx + 52, cy - 52, 26, kBearEar);
  M5.Display.fillCircle(cx - 52, cy - 52, 15, kBearEarPink);
  M5.Display.fillCircle(cx + 52, cy - 52, 15, kBearEarPink);

  // Caramel head + rosy cheeks + cream snout + cocoa nose
  M5.Display.fillCircle(cx, cy, 70, kBearFace);
  M5.Display.fillCircle(cx - 42, cy + 14, 15, kBearCheek);
  M5.Display.fillCircle(cx + 42, cy + 14, 15, kBearCheek);
  M5.Display.fillEllipse(cx, cy + 20, 29, 22, kBearSnout);
  M5.Display.fillEllipse(cx, cy + 10, 12, 8, kColorCocoa);

  // Eyes expression
  if (callState == CallState::Ringing || callState == CallState::Connected) {
    M5.Display.fillArc(cx - 26, cy - 10, 9, 13, 195, 345, kColorCocoa);
    M5.Display.fillArc(cx + 26, cy - 10, 9, 13, 195, 345, kColorCocoa);
  } else {
    M5.Display.fillCircle(cx - 26, cy - 14, 8, kColorCocoa);
    M5.Display.fillCircle(cx + 26, cy - 14, 8, kColorCocoa);
    M5.Display.fillCircle(cx - 29, cy - 17, 3, TFT_WHITE);
    M5.Display.fillCircle(cx + 23, cy - 17, 3, TFT_WHITE);
  }

  // Mouth & live state props
  if (pttState == PttState::Recording) {
    M5.Display.fillCircle(cx, cy + 28, 10, kColorCherry);
    M5.Display.fillArc(cx + 80, cy + 2, 10, 14, 315, 45, kColorCherry);
    M5.Display.fillArc(cx + 80, cy + 2, 20, 24, 315, 45, kColorOrange);
  } else if (callState == CallState::Ringing) {
    M5.Display.fillCircle(cx, cy + 28, 9, kColorCoral);
    drawCuteHeart(cx + 76, cy - 72, ringBlinkOn ? 11 : 8, kColorCoral);
    drawButtonIcon(IconKind::Note, cx - 78, cy - 68, kColorBabyBlue);
  } else if (callState == CallState::Connected) {
    M5.Display.fillArc(cx, cy + 18, 12, 16, 15, 165, kColorCoral);
    drawCuteHeart(cx + 74, cy - 66, 10, kColorCoral);
  } else if (callState == CallState::Calling) {
    M5.Display.fillCircle(cx, cy + 26, 5, kColorCocoa);
    M5.Display.fillCircle(cx - 18, cy - 92, 6, kColorButter);
    M5.Display.fillCircle(cx, cy - 100, 8, kColorOrange);
    M5.Display.fillCircle(cx + 18, cy - 92, 6, kColorButter);
  } else {
    M5.Display.fillArc(cx, cy + 18, 10, 14, 20, 160, kColorCocoa);
    drawCuteStar(cx - 72, cy - 64, 9, kColorButter);
  }
}

void drawBearSpeechBubble()
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;
  const CallState callState = signaling.callState();
  const PttState pttState = audioPtt.state();

  M5.Display.fillRoundRect(
      kBubbleRect.x, kBubbleRect.y, kBubbleRect.w, kBubbleRect.h, 20, kColorCreamInset);
  M5.Display.drawRoundRect(
      kBubbleRect.x, kBubbleRect.y, kBubbleRect.w, kBubbleRect.h, 20, kColorBabyBlue);
  M5.Display.drawRoundRect(
      kBubbleRect.x + 1, kBubbleRect.y + 1, kBubbleRect.w - 2, kBubbleRect.h - 2, 19, kColorBabyBlue);

  // Speech bubble pointer triangle pointing toward Bear Bobo
  M5.Display.fillTriangle(
      kBubbleRect.x - 16, kBubbleRect.y + 68,
      kBubbleRect.x + 2, kBubbleRect.y + 52,
      kBubbleRect.x + 2, kBubbleRect.y + 84,
      kColorCreamInset);
  M5.Display.drawLine(
      kBubbleRect.x - 16, kBubbleRect.y + 68,
      kBubbleRect.x, kBubbleRect.y + 52,
      kColorBabyBlue);
  M5.Display.drawLine(
      kBubbleRect.x - 16, kBubbleRect.y + 68,
      kBubbleRect.x, kBubbleRect.y + 84,
      kColorBabyBlue);

  const char* line1 = "先試按橘色「按住說話」";
  const char* line2 = "波波會學你講話給你看喔！";

  if (pttState == PttState::Recording) {
    line1 = "波波正在認真聽你說喔～";
    line2 = "放開手指就會播出來！";
  } else if (callState == CallState::Ringing) {
    line1 = "叮咚叮咚！好朋友打來了";
    line2 = "快點右邊綠色的「接聽！」";
  } else if (callState == CallState::Calling) {
    line1 = "波波正在幫你呼叫朋友喔";
    line2 = "再等一下下就接通囉～";
  } else if (callState == CallState::Connected) {
    line1 = "太棒啦！已經接通囉～";
    line2 = "快跟對面的朋友打招呼吧！";
  } else if (signaling.peerConnected()) {
    line1 = "已經跟好朋友連上線囉！";
    line2 = "按綠色「打電話」找他吧！";
  }

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(ML_DATUM);
  M5.Display.setTextColor(kColorCocoa, kColorCreamInset);
  M5.Display.drawString(line1, kBubbleRect.x + 24, kBubbleRect.y + 42);
  M5.Display.drawString(line2, kBubbleRect.x + 24, kBubbleRect.y + 84);
}

void drawStageLogBox()
{
  M5.Display.fillRoundRect(
      kLogBoxRect.x, kLogBoxRect.y, kLogBoxRect.w, kLogBoxRect.h, 18, kColorCreamInset);
  M5.Display.drawRoundRect(
      kLogBoxRect.x, kLogBoxRect.y, kLogBoxRect.w, kLogBoxRect.h, 18, kColorBorder);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(TL_DATUM);
  M5.Display.setTextColor(kColorBabyBlueDark, kColorCreamInset);
  M5.Display.drawString("小熊對話筆記：", kLogBoxRect.x + 20, kLogBoxRect.y + 14);

  const size_t count = signaling.logCount();
  for (size_t i = 0; i < count; ++i) {
    M5.Display.setTextColor(kColorCocoa, kColorCreamInset);
    M5.Display.drawString(
        signaling.logEntry(i),
        kLogBoxRect.x + 20,
        kLogBoxRect.y + 46 + static_cast<int>(i) * 32);
  }
  if (count == 0) {
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString("正在等待好玩的事情發生...", kLogBoxRect.x + 20, kLogBoxRect.y + 46);
  }

  char hwBuf[64];
  std::snprintf(hwBuf, sizeof(hwBuf), "麥克風:%s  喇叭:%s",
      M5.Mic.isEnabled() ? "好" : "缺",
      M5.Speaker.isEnabled() ? "好" : "缺");
  M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
  M5.Display.drawString(hwBuf, kLogBoxRect.x + 20, kLogBoxRect.y + 174);
}

void drawStageAudioBar()
{
  using PttState = intercom::AudioPtt::State;
  const PttState pttState = audioPtt.state();
  const uint16_t fill = (pttState == PttState::Recording) ? 0xFEEF : 0xFFF5;
  const uint16_t border =
      (pttState == PttState::Recording) ? kColorCherry : kColorButter;

  M5.Display.fillRoundRect(
      kAudioBarRect.x, kAudioBarRect.y, kAudioBarRect.w, kAudioBarRect.h, 18, fill);
  M5.Display.drawRoundRect(
      kAudioBarRect.x, kAudioBarRect.y, kAudioBarRect.w, kAudioBarRect.h, 18, border);
  M5.Display.drawRoundRect(
      kAudioBarRect.x + 1, kAudioBarRect.y + 1, kAudioBarRect.w - 2, kAudioBarRect.h - 2, 17, border);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(ML_DATUM);

  if (pttState == PttState::Recording) {
    const float sec = audioPtt.recordedSeconds();
    const float ratio = sec / static_cast<float>(intercom::kMaxPttSeconds);
    const int barW = 680;
    const int barFill = static_cast<int>(ratio * static_cast<float>(barW));
    char recBuf[72];
    std::snprintf(recBuf, sizeof(recBuf), "正在錄音說話：%.1f秒 / %u秒（放開就會播出來喔！）",
        sec, static_cast<unsigned>(intercom::kMaxPttSeconds));
    M5.Display.setTextColor(kColorCherryDark, fill);
    M5.Display.drawString(recBuf, kAudioBarRect.x + 20, kAudioBarRect.y + 24);
    M5.Display.fillRoundRect(kAudioBarRect.x + 20, kAudioBarRect.y + 52, barW, 14, 7, 0xFDD7);
    if (barFill > 6) {
      M5.Display.fillRoundRect(
          kAudioBarRect.x + 20,
          kAudioBarRect.y + 52,
          barFill > barW ? barW : barFill,
          14,
          7,
          kColorCherry);
    }
  } else {
    M5.Display.setTextColor(kColorCocoa, fill);
    M5.Display.drawString(lastAudioLine.c_str(), kAudioBarRect.x + 24, kAudioBarRect.y + 40);
  }
}

void drawVideoTopBar()
{
  using PttState = intercom::AudioPtt::State;
  const PttState pttState = audioPtt.state();
  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  const bool pureVoice = !tab5VideoStreamer.active() && !signaling.peerCamOn();

  const uint16_t barFill = anyWeak ? 0xFFF2 : (pureVoice ? 0xEFFD : 0xE7FA);
  const uint16_t barBorder = anyWeak ? kColorOrange : (pureVoice ? kColorBabyBlue : kColorMint);
  const uint16_t titleColor = anyWeak ? kColorOrangeDark : (pureVoice ? kColorBabyBlueDark : kColorMintDark);
  const char* barTitle = anyWeak ? "弱訊純語音" : (pureVoice ? "純語音通話" : "雙向視訊通話");

  M5.Display.fillRoundRect(
      kVideoTopBarRect.x, kVideoTopBarRect.y,
      kVideoTopBarRect.w, kVideoTopBarRect.h, 16, barFill);
  M5.Display.drawRoundRect(
      kVideoTopBarRect.x, kVideoTopBarRect.y,
      kVideoTopBarRect.w, kVideoTopBarRect.h, 16, barBorder);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(ML_DATUM);
  M5.Display.setTextColor(titleColor, barFill);
  M5.Display.drawString(barTitle, kVideoTopBarRect.x + 18, kVideoTopBarRect.y + 24);

  // Voice status pill
  const char* voiceText = "待命中";
  uint16_t voiceBg = TFT_WHITE;
  uint16_t voiceFg = kColorCocoaSoft;
  if (livePttHeld || pttState == PttState::StreamTx) {
    voiceText = "你正在說話";
    voiceBg = kColorCherry;
    voiceFg = TFT_WHITE;
  } else if (pttState == PttState::StreamRx) {
    voiceText = "對方正在說";
    voiceBg = kColorSkyCyan;
    voiceFg = TFT_WHITE;
  }

  M5.Display.fillRoundRect(kVideoTopBarRect.x + 280, kVideoTopBarRect.y + 8, 170, 32, 16, voiceBg);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextColor(voiceFg, voiceBg);
  M5.Display.drawString(voiceText, kVideoTopBarRect.x + 365, kVideoTopBarRect.y + 24);

  // Video FPS / weak / peer-off badge
  char fpsText[36];
  if (anyWeak) {
    if (signalMonitor.valid) {
      std::snprintf(fpsText, sizeof(fpsText), "弱訊 %ddB 保音", signalMonitor.displayedDbm);
    } else {
      std::snprintf(fpsText, sizeof(fpsText), "弱訊暫停保語音");
    }
  } else if (!signaling.peerCamOn()) {
    std::snprintf(fpsText, sizeof(fpsText), "對方已關鏡頭");
  } else if (videoReceiver.hasFrame()) {
    std::snprintf(fpsText, sizeof(fpsText), "%.1f張/秒 %.1fK",
        videoReceiver.lastFps(), videoReceiver.lastFrameKb());
  } else {
    std::snprintf(fpsText, sizeof(fpsText), "等鏡頭畫面...");
  }
  M5.Display.fillRoundRect(kVideoTopBarRect.x + 464, kVideoTopBarRect.y + 8, 240, 32, 16, TFT_WHITE);
  M5.Display.setTextColor(anyWeak ? kColorOrangeDark : kColorCocoa, TFT_WHITE);
  M5.Display.drawString(fpsText, kVideoTopBarRect.x + 584, kVideoTopBarRect.y + 24);
}

void drawVideoBottomBar()
{
  using PttState = intercom::AudioPtt::State;
  const PttState pttState = audioPtt.state();

  uint16_t fill = kColorCreamInset;
  uint16_t fg = kColorCocoa;
  const char* text = "按住右邊橘色按鈕就能跟對方說話喔！";

  if (livePttHeld || pttState == PttState::StreamTx) {
    fill = 0xFEEF;
    fg = kColorCherryDark;
    text = "正在把你的聲音傳給對方，放開就換對方說喔！";
  } else if (pttState == PttState::StreamRx) {
    fill = 0xEFFD;
    fg = kColorBabyBlueDark;
    text = "正在聽好朋友說話...（按住按鈕也可輪你講）";
  }

  M5.Display.fillRoundRect(
      kVideoBottomRect.x, kVideoBottomRect.y,
      kVideoBottomRect.w, kVideoBottomRect.h, 14, fill);
  M5.Display.drawRoundRect(
      kVideoBottomRect.x, kVideoBottomRect.y,
      kVideoBottomRect.w, kVideoBottomRect.h, 14, kColorBorder);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextColor(fg, fill);
  M5.Display.drawString(
      text,
      kVideoBottomRect.x + kVideoBottomRect.w / 2,
      kVideoBottomRect.y + kVideoBottomRect.h / 2);
}

void drawVideoPlaceholder()
{
  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  const bool peerOff = !signaling.peerCamOn();
  const uint16_t borderCol = anyWeak ? kColorOrange : (peerOff ? kColorButterDark : kColorBabyBlue);

  M5.Display.fillRoundRect(
      kVideoRect.x - 2, kVideoRect.y - 2, kVideoRect.w + 4, kVideoRect.h + 4, 12, borderCol);
  M5.Display.fillRect(kVideoRect.x, kVideoRect.y, kVideoRect.w, kVideoRect.h, kColorCreamInset);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);
  if (anyWeak) {
    M5.Display.setTextColor(kColorOrangeDark, kColorCreamInset);
    M5.Display.drawString("訊號偏弱，已自動暫停畫面保語音！",
        kVideoRect.x + kVideoRect.w / 2, kVideoRect.y + kVideoRect.h / 2 - 22);
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString("走近一點訊號變好會自動恢復喔",
        kVideoRect.x + kVideoRect.w / 2, kVideoRect.y + kVideoRect.h / 2 + 22);
  } else if (peerOff) {
    M5.Display.setTextColor(kColorCocoa, kColorCreamInset);
    M5.Display.drawString("好朋友已關閉鏡頭（省電純語音中）",
        kVideoRect.x + kVideoRect.w / 2, kVideoRect.y + kVideoRect.h / 2 - 22);
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString("可以繼續按住橘色按鈕聊天喔！",
        kVideoRect.x + kVideoRect.w / 2, kVideoRect.y + kVideoRect.h / 2 + 22);
  } else {
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString(
        "正在打開小熊的鏡頭...",
        kVideoRect.x + kVideoRect.w / 2,
        kVideoRect.y + kVideoRect.h / 2);
  }
}

void drawStageCard()
{
  M5.Display.startWrite();
  M5.Display.fillRoundRect(
      kStageRect.x + 4, kStageRect.y + 6, kStageRect.w, kStageRect.h, 24, kColorCardShadow);
  M5.Display.fillRoundRect(
      kStageRect.x, kStageRect.y, kStageRect.w, kStageRect.h, 24, kColorPanel);
  M5.Display.drawRoundRect(
      kStageRect.x, kStageRect.y, kStageRect.w, kStageRect.h, 24, kColorBorder);

  if (signaling.callState() == intercom::IntercomSignaling::CallState::Connected) {
    drawVideoTopBar();
    if (!videoEverDrawn) {
      drawVideoPlaceholder();
    } else {
      M5.Display.drawRect(
          kVideoRect.x - 1, kVideoRect.y - 1, kVideoRect.w + 2, kVideoRect.h + 2, kColorBabyBlue);
    }
    drawVideoBottomBar();
  } else {
    drawStageCallBanner();
    drawBigBearMascot();
    drawBearSpeechBubble();
    drawStageLogBox();
    drawStageAudioBar();
  }
  M5.Display.endWrite();
}

void drawSelfViewCardStatus(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
  }

  M5.Display.fillRect(
      kConnSelfCardRect.x + 8,
      238,
      kConnSelfCardRect.w - 16,
      74,
      kColorPanel);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);

  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  char line1[28];
  const char* line2 = tab5Camera.mirrorEnabled() ? "鏡像開(點翻轉)" : "鏡像關(點翻轉)";
  uint16_t line1Color = kColorBabyBlueDark;

  if (!userCamEnabled) {
    std::snprintf(line1, sizeof(line1), "省電純語音");
    line1Color = kColorCocoaSoft;
    line2 = "按下方開啟鏡頭";
  } else if (anyWeak) {
    if (signalMonitor.valid) {
      std::snprintf(line1, sizeof(line1), "%ddB 保語音", signalMonitor.displayedDbm);
    } else {
      std::snprintf(line1, sizeof(line1), "弱訊暫停中");
    }
    line1Color = kColorOrangeDark;
    line2 = "變穩自動恢復";
  } else if (!tab5VideoStreamer.active()) {
    std::snprintf(line1, sizeof(line1), "前鏡頭啟動中");
  } else if (lastSelfTxFps > 0.05f) {
    std::snprintf(line1, sizeof(line1), "送 %.1f張/秒", lastSelfTxFps);
    line1Color = kColorMintDark;
  } else {
    std::snprintf(line1, sizeof(line1), "前鏡頭啟動中");
  }
  M5.Display.setTextColor(line1Color, kColorPanel);
  M5.Display.drawString(line1, kConnSelfCardRect.x + kConnSelfCardRect.w / 2, 256);

  M5.Display.setTextColor(kColorCocoaSoft, kColorPanel);
  M5.Display.drawString(line2, kConnSelfCardRect.x + kConnSelfCardRect.w / 2, 290);

  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawSelfViewCard(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
  }

  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  const uint16_t cardBorder = !userCamEnabled
      ? kColorBorder
      : (anyWeak ? kColorOrange : kColorMint);

  M5.Display.fillRoundRect(
      kConnSelfCardRect.x + 3, kConnSelfCardRect.y + 4,
      kConnSelfCardRect.w, kConnSelfCardRect.h, 20, kColorCardShadow);
  M5.Display.fillRoundRect(
      kConnSelfCardRect.x, kConnSelfCardRect.y,
      kConnSelfCardRect.w, kConnSelfCardRect.h, 20, kColorPanel);
  M5.Display.drawRoundRect(
      kConnSelfCardRect.x, kConnSelfCardRect.y,
      kConnSelfCardRect.w, kConnSelfCardRect.h, 20, cardBorder);

  M5.Display.fillRoundRect(
      kConnSelfCardRect.x + 26, kConnSelfCardRect.y + 8,
      kConnSelfCardRect.w - 52, 28, 12, 0xEFFD);
  M5.Display.drawRoundRect(
      kConnSelfCardRect.x + 26, kConnSelfCardRect.y + 8,
      kConnSelfCardRect.w - 52, 28, 12, kColorBabyBlue);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextColor(kColorCocoa, 0xEFFD);
  M5.Display.drawString("我的畫面", kConnSelfCardRect.x + kConnSelfCardRect.w / 2,
      kConnSelfCardRect.y + 22);

  M5.Display.drawRect(
      kConnSelfPreviewRect.x - 1, kConnSelfPreviewRect.y - 1,
      kConnSelfPreviewRect.w + 2, kConnSelfPreviewRect.h + 2, cardBorder);
  if (!userCamEnabled) {
    M5.Display.fillRect(
        kConnSelfPreviewRect.x, kConnSelfPreviewRect.y,
        kConnSelfPreviewRect.w, kConnSelfPreviewRect.h, kColorCreamInset);
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString("已關閉",
        kConnSelfPreviewRect.x + kConnSelfPreviewRect.w / 2,
        kConnSelfPreviewRect.y + kConnSelfPreviewRect.h / 2);
  } else if (anyWeak) {
    M5.Display.fillRect(
        kConnSelfPreviewRect.x, kConnSelfPreviewRect.y,
        kConnSelfPreviewRect.w, kConnSelfPreviewRect.h, 0xFFF2);
    M5.Display.setTextColor(kColorOrangeDark, 0xFFF2);
    M5.Display.drawString("弱訊暫停",
        kConnSelfPreviewRect.x + kConnSelfPreviewRect.w / 2,
        kConnSelfPreviewRect.y + kConnSelfPreviewRect.h / 2);
  } else if (!selfPipEverDrawn || !tab5VideoStreamer.active()) {
    M5.Display.fillRect(
        kConnSelfPreviewRect.x, kConnSelfPreviewRect.y,
        kConnSelfPreviewRect.w, kConnSelfPreviewRect.h, kColorCreamInset);
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString("等待中",
        kConnSelfPreviewRect.x + kConnSelfPreviewRect.w / 2,
        kConnSelfPreviewRect.y + kConnSelfPreviewRect.h / 2);
  } else if (uiPipBuf != nullptr) {
    M5.Display.pushImage(
        kConnSelfPreviewRect.x,
        kConnSelfPreviewRect.y,
        intercom::kCamPipWidth,
        intercom::kCamPipHeight,
        reinterpret_cast<const lgfx::rgb565_t*>(uiPipBuf));
  }

  drawSelfViewCardStatus(false);

  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawCallControls()
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState state = signaling.callState();

  M5.Display.startWrite();
  M5.Display.fillRect(
      kPrimaryCallRect.x - 2,
      kPrimaryCallRect.y - 2,
      kPrimaryCallRect.w + 8,
      kPrimaryCallRect.h + 10,
      kColorBg);

  if (state == CallState::Idle) {
    drawJellyButton(
        kPrimaryCallRect,
        kColorMint, kColorMintDark,
        IconKind::Phone,
        "打電話", "呼叫對面的好朋友",
        true);
  } else if (state == CallState::Calling) {
    drawJellyButton(
        kPrimaryCallRect,
        kColorCoral, kColorCoralDark,
        IconKind::Cross,
        "取消呼叫", "先不要打了",
        true);
  } else if (state == CallState::Ringing) {
    drawJellyButton(
        kAcceptBtnRect,
        kColorMint, kColorMintDark,
        IconKind::None,
        "接聽！", "開始聊聊天",
        true);
    drawJellyButton(
        kRejectBtnRect,
        kColorCoral, kColorCoralDark,
        IconKind::None,
        "不接", "等一下再聊",
        true);
  } else {
    drawJellyButton(
        kConnHangupBtnRect,
        kColorCoral, kColorCoralDark,
        IconKind::None,
        "掛電話", "聊完說掰掰",
        true);
    drawSelfViewCard(false);
  }
  M5.Display.endWrite();
}

void drawPttControls()
{
  using PttState = intercom::AudioPtt::State;
  const PttState pttState = audioPtt.state();
  const bool inCall =
      (signaling.callState() == intercom::IntercomSignaling::CallState::Connected);

  M5.Display.startWrite();
  if (!audioPtt.ready()) {
    drawJellyButton(
        kPttBtnRect,
        kColorSoftGray, kColorSoftGrayDark,
        IconKind::Mic,
        "聲音沒開好", "請檢查麥克風與喇叭");
  } else if (pttState == PttState::Recording) {
    char secBuf[32];
    std::snprintf(secBuf, sizeof(secBuf), "已經錄了 %.1f秒 / %u秒",
        audioPtt.recordedSeconds(), static_cast<unsigned>(intercom::kMaxPttSeconds));
    drawJellyButton(
        kPttBtnRect,
        kColorCherry, kColorCherryDark,
        IconKind::Mic,
        "正在說話喔...", secBuf,
        false,
        TFT_WHITE, TFT_WHITE);
  } else if (livePttHeld || (inCall && pttState == PttState::StreamTx)) {
    drawJellyButton(
        kPttBtnRect,
        kColorCherry, kColorCherryDark,
        IconKind::Mic,
        "即時通話中！", "放開手指就換對方說喔！",
        false,
        TFT_WHITE, TFT_WHITE);
  } else if (pttState == PttState::StreamRx) {
    drawJellyButton(
        kPttBtnRect,
        kColorSkyCyan, kColorSkyCyanDark,
        IconKind::Mic,
        "對方正在說話", "按住這裡可輪到你講喔！",
        false,
        TFT_WHITE, TFT_WHITE);
  } else {
    drawJellyButton(
        kPttBtnRect,
        kColorOrange, kColorOrangeDark,
        IconKind::Mic,
        "按住說話",
        inCall ? "按住就能讓對方聽你講話！" : "放開就會學你說話喔！",
        false,
        TFT_WHITE, TFT_WHITE);
  }
  M5.Display.endWrite();
}

void drawBeepButton()
{
  M5.Display.startWrite();
  if (signaling.callState() == intercom::IntercomSignaling::CallState::Connected) {
    const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
    if (!userCamEnabled) {
      drawJellyButton(
          kBeepBtnRect,
          kColorSoftGray, kColorSoftGrayDark,
          IconKind::Camera,
          "開啟鏡頭",
          nullptr,
          false,
          TFT_WHITE);
    } else if (anyWeak) {
      drawJellyButton(
          kBeepBtnRect,
          kColorButter, kColorButterDark,
          IconKind::Camera,
          "弱訊暫停",
          nullptr,
          false,
          kColorCocoa);
    } else {
      drawJellyButton(
          kBeepBtnRect,
          kColorGrape, kColorGrapeDark,
          IconKind::Camera,
          "關閉鏡頭",
          nullptr,
          false,
          TFT_WHITE);
    }
  } else {
    const bool spkOk = M5.Speaker.isEnabled();
    drawJellyButton(
        kBeepBtnRect,
        spkOk ? kColorButter : kColorSoftGray,
        spkOk ? kColorButterDark : kColorSoftGrayDark,
        IconKind::Note,
        "叮咚測試",
        nullptr,
        false,
        kColorCocoa);
  }
  drawJellyButton(
      kSettingsBtnRect,
      kColorGrape,
      kColorGrapeDark,
      IconKind::Sun,
      "功能設定",
      nullptr,
      false,
      TFT_WHITE);
  M5.Display.endWrite();
}

void drawSettingsSunHero(int cx, int cy, size_t levelIdx)
{
  const int glowR = 26 + static_cast<int>(levelIdx) * 3;
  M5.Display.fillCircle(cx, cy, glowR + 10, 0xFFF3);
  M5.Display.fillCircle(cx, cy, glowR, kColorButter);

  // Outer rays
  const int rayInner = glowR + 4;
  const int rayOuter = glowR + 14;
  M5.Display.fillRect(cx - 3, cy - rayOuter, 6, rayOuter - rayInner, kColorOrange);
  M5.Display.fillRect(cx - 3, cy + rayInner, 6, rayOuter - rayInner, kColorOrange);
  M5.Display.fillRect(cx - rayOuter, cy - 3, rayOuter - rayInner, 6, kColorOrange);
  M5.Display.fillRect(cx + rayInner, cy - 3, rayOuter - rayInner, 6, kColorOrange);

  // Happy sun face inside
  M5.Display.fillCircle(cx - 8, cy - 4, 3, kColorCocoa);
  M5.Display.fillCircle(cx + 8, cy - 4, 3, kColorCocoa);
  M5.Display.fillCircle(cx - 13, cy + 3, 4, kBearCheek);
  M5.Display.fillCircle(cx + 13, cy + 3, 4, kBearCheek);
  M5.Display.fillArc(cx, cy + 2, 5, 7, 20, 160, kColorCocoa);
}

void drawSettingsHint()
{
  M5.Display.fillRect(kSetCardRect.x + 80, 354, kSetCardRect.w - 160, 40, kColorPanel);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);
  const bool isSaved = (!brightnessDirty) || settingsSavedBanner;
  M5.Display.setTextColor(isSaved ? kColorMintDark : kColorCocoaSoft, kColorPanel);
  M5.Display.drawString(
      isSaved ? "已記住目前設定，下次開機也有效喔！" : "放開手過一下就會自動記住喔！",
      kSetCardRect.x + kSetCardRect.w / 2,
      374);
}

void drawSettingsDefaultCamButton(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
  }
  drawJellyButton(
      kSetDefCamBtnRect,
      defaultCallCamEnabled ? kColorGrape : kColorSoftGray,
      defaultCallCamEnabled ? kColorGrapeDark : kColorSoftGrayDark,
      IconKind::Camera,
      defaultCallCamEnabled ? "通話預設鏡頭：開" : "通話預設鏡頭：關",
      defaultCallCamEnabled ? "接通即開雙向視訊" : "純語音起步 (省電最遠)",
      false);
  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawSettingsDynamicArea()
{
  M5.Display.startWrite();
  // Clear sun + label + bar + hint zone cleanly inside white card
  M5.Display.fillRect(kSetCardRect.x + 24, 178, kSetCardRect.w - 48, 220, kColorPanel);

  drawSettingsSunHero(310, 226, brightnessIdx);

  char pctBuf[32];
  std::snprintf(pctBuf, sizeof(pctBuf), "目前亮度：%u%%",
      static_cast<unsigned>(kBrightnessPercents[brightnessIdx]));
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(2);
  M5.Display.setTextDatum(ML_DATUM);
  M5.Display.setTextColor(kColorCocoa, kColorPanel);
  M5.Display.drawString(pctBuf, 410, 226);
  M5.Display.setTextSize(1);

  // Interactive 8-segment jelly brightness bar
  M5.Display.fillRoundRect(kSetBarRect.x - 10, kSetBarRect.y - 8,
      kSetBarRect.w + 20, kSetBarRect.h + 16, 22, kColorCreamInset);
  M5.Display.drawRoundRect(kSetBarRect.x - 10, kSetBarRect.y - 8,
      kSetBarRect.w + 20, kSetBarRect.h + 16, 22, kColorBorder);

  const int segSlotW = kSetBarRect.w / 8;
  for (size_t i = 0; i < 8; ++i) {
    const int sx = kSetBarRect.x + static_cast<int>(i) * segSlotW + 6;
    const int sw = segSlotW - 12;
    const int sy = kSetBarRect.y + 7;
    const int sh = kSetBarRect.h - 14;
    const bool active = (i <= brightnessIdx);
    const uint16_t segFill = active ? ((i >= 5) ? kColorOrange : kColorButter) : 0xF79E;
    const uint16_t segShadow = active ? ((i >= 5) ? kColorOrangeDark : kColorButterDark) : kColorBorder;
    M5.Display.fillRoundRect(sx, sy + 4, sw, sh, 12, segShadow);
    M5.Display.fillRoundRect(sx, sy, sw, sh, 12, segFill);
    M5.Display.drawRoundRect(sx, sy, sw, sh, 12, TFT_WHITE);
  }

  drawSettingsHint();
  M5.Display.endWrite();
}

void drawSettingsScreen()
{
  drawHeader();
  M5.Display.startWrite();
  M5.Display.fillRect(0, kHeaderRect.h, intercom::kScreenWidth,
      intercom::kScreenHeight - kHeaderRect.h, kColorBg);

  M5.Display.fillRoundRect(kSetCardRect.x + 4, kSetCardRect.y + 6,
      kSetCardRect.w, kSetCardRect.h, 26, kColorCardShadow);
  M5.Display.fillRoundRect(kSetCardRect.x, kSetCardRect.y,
      kSetCardRect.w, kSetCardRect.h, 26, kColorPanel);
  M5.Display.drawRoundRect(kSetCardRect.x, kSetCardRect.y,
      kSetCardRect.w, kSetCardRect.h, 26, kColorBorder);

  // Cute lavender pill banner inside settings card
  M5.Display.fillRoundRect(kSetCardRect.x + 180, kSetCardRect.y + 18, 640, 52, 22, 0xEFFD);
  M5.Display.drawRoundRect(kSetCardRect.x + 180, kSetCardRect.y + 18, 640, 52, 22, kColorBabyBlue);
  drawButtonIcon(IconKind::Sun, kSetCardRect.x + 280, kSetCardRect.y + 44, kColorOrange);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextColor(kColorCocoa, 0xEFFD);
  M5.Display.drawString("功能設定 — 亮度與預設鏡頭", kSetCardRect.x + 520, kSetCardRect.y + 44);

  drawJellyButton(
      kSetDimBtnRect,
      kColorBabyBlue, kColorBabyBlueDark,
      IconKind::None,
      "變暗一點", "亮度減一格 (-)",
      true);
  drawJellyButton(
      kSetBackBtnRect,
      kColorMint, kColorMintDark,
      IconKind::None,
      "完成並記住", "回到小熊對講機",
      true);
  drawJellyButton(
      kSetBrightBtnRect,
      kColorOrange, kColorOrangeDark,
      IconKind::None,
      "變亮一點", "亮度加一格 (+)",
      true);

  drawSettingsDefaultCamButton(false);

  const bool canTestCam =
      (signaling.callState() == intercom::IntercomSignaling::CallState::Idle);
  drawJellyButton(
      kSetCamTestBtnRect,
      canTestCam ? kColorGrape : kColorSoftGray,
      canTestCam ? kColorGrapeDark : kColorSoftGrayDark,
      IconKind::Camera,
      canTestCam ? "前鏡頭測試" : "請先結束通話",
      "SC202CS 獨立驗證",
      false);
  M5.Display.endWrite();

  drawSettingsDynamicArea();
}

void drawCameraPreviewStatus(const char* title, const char* detail, uint16_t accent)
{
  M5.Display.startWrite();
  M5.Display.fillRect(kCamPreviewRect.x, kCamPreviewRect.y,
      kCamPreviewRect.w, kCamPreviewRect.h, kColorCreamInset);
  M5.Display.drawRoundRect(kCamPreviewRect.x - 2, kCamPreviewRect.y - 2,
      kCamPreviewRect.w + 4, kCamPreviewRect.h + 4, 8, accent);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextSize(1);
  M5.Display.setTextColor(accent, kColorCreamInset);
  M5.Display.drawString(title,
      kCamPreviewRect.x + kCamPreviewRect.w / 2,
      kCamPreviewRect.y + kCamPreviewRect.h / 2 - 20);
  if (detail != nullptr && detail[0] != '\0') {
    M5.Display.setTextColor(kColorCocoaSoft, kColorCreamInset);
    M5.Display.drawString(detail,
        kCamPreviewRect.x + kCamPreviewRect.w / 2,
        kCamPreviewRect.y + kCamPreviewRect.h / 2 + 22);
  }
  M5.Display.endWrite();
}

void drawCameraChecklistCard()
{
  const auto& d = tab5Camera.diag();
  const bool step1 = d.ldoOk && d.xclkOk && d.resetOk;
  const bool step2 = d.i2cOk && d.sensorInitOk;
  const bool step3 = d.csiOk && d.ispOk && (d.frameCount > 0);
  const bool step4 = d.ppaOk && (d.frameCount > 0);
  const bool step5 = d.jpegOk && d.lastJpgOk;

  struct CheckRow {
    const char* label;
    bool ok;
    bool pending;
  };
  const CheckRow rows[5] = {
      {"1. XCLK 24MHz + CAM_RST", step1, false},
      {"2. I2C 0x36 / ID 0xEB52", step2, step1 && !step2},
      {"3. MIPI-CSI + ISP (BGGR)", step3, d.csiOk && d.frameCount == 0},
      {"4. PPA 縮放鏡像 640x360", step4, d.ppaOk && d.frameCount == 0},
      {"5. 硬體 JPEG 320x176 Q60", step5, d.jpegOk && !d.lastJpgOk},
  };

  M5.Display.startWrite();
  M5.Display.fillRoundRect(kCamCheckCardRect.x + 12, kCamCheckCardRect.y + 52,
      kCamCheckCardRect.w - 24, kCamCheckCardRect.h - 62, 14, kColorCreamInset);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  for (int i = 0; i < 5; ++i) {
    const int ry = kCamCheckCardRect.y + 72 + i * 36;
    const uint16_t dotColor = rows[i].ok
        ? kColorMintDark
        : (rows[i].pending ? kColorOrange : kColorCoralDark);
    const char* tagText = rows[i].ok ? "OK" : (rows[i].pending ? "等待" : "失敗");

    M5.Display.fillCircle(kCamCheckCardRect.x + 34, ry, 9, dotColor);
    M5.Display.setTextDatum(ML_DATUM);
    M5.Display.setTextColor(kColorCocoa, kColorCreamInset);
    M5.Display.drawString(rows[i].label, kCamCheckCardRect.x + 54, ry);

    M5.Display.setTextDatum(MR_DATUM);
    M5.Display.setTextColor(dotColor, kColorCreamInset);
    M5.Display.drawString(tagText, kCamCheckCardRect.x + kCamCheckCardRect.w - 26, ry);
  }
  M5.Display.endWrite();
}

void drawCameraTestMetrics()
{
  const auto& d = tab5Camera.diag();

  M5.Display.startWrite();
  M5.Display.fillRoundRect(kCamMetricRect.x, kCamMetricRect.y,
      kCamMetricRect.w, kCamMetricRect.h, 16, kColorCreamInset);
  M5.Display.drawRoundRect(kCamMetricRect.x, kCamMetricRect.y,
      kCamMetricRect.w, kCamMetricRect.h, 16, kColorBorder);

  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(ML_DATUM);

  char line1[96];
  std::snprintf(line1, sizeof(line1), "ID:0x%04X  FPS:%.1f  影格:%lu  逾時:%lu",
      static_cast<unsigned>(d.chipId),
      d.fps,
      static_cast<unsigned long>(d.frameCount),
      static_cast<unsigned long>(d.timeoutCount));
  M5.Display.setTextColor(kColorCocoa, kColorCreamInset);
  M5.Display.drawString(line1, kCamMetricRect.x + 18, kCamMetricRect.y + 26);

  char line2[96];
  if (d.lastJpgOk) {
    std::snprintf(line2, sizeof(line2), "HW JPEG 320x176: %.1f ms / %.1f KB (%.0f%% 壓縮)",
        d.lastJpgMs,
        static_cast<float>(d.lastJpgBytes) / 1024.0f,
        100.0f * (1.0f - static_cast<float>(d.lastJpgBytes) / 112640.0f));
  } else {
    std::snprintf(line2, sizeof(line2), "HW JPEG: %s",
        d.jpegOk ? "等待首張基準編碼..." : "未就緒");
  }
  M5.Display.setTextColor(d.lastJpgOk ? kColorMintDark : kColorCocoaSoft, kColorCreamInset);
  M5.Display.drawString(line2, kCamMetricRect.x + 18, kCamMetricRect.y + 66);

  char line3[96];
  std::snprintf(line3, sizeof(line3), "狀態:%s  空餘PSRAM:%.1fMB",
      d.statusMsg,
      static_cast<float>(ESP.getFreePsram()) / (1024.0f * 1024.0f));
  M5.Display.setTextColor(tab5Camera.isRunning() ? kColorBabyBlueDark : kColorCoralDark,
      kColorCreamInset);
  M5.Display.drawString(line3, kCamMetricRect.x + 18, kCamMetricRect.y + 106);
  M5.Display.endWrite();
}

void drawCameraMirrorButton()
{
  const bool mirror = tab5Camera.mirrorEnabled();
  M5.Display.startWrite();
  drawJellyButton(
      kCamMirrorBtnRect,
      mirror ? kColorBabyBlue : kColorButter,
      mirror ? kColorBabyBlueDark : kColorButterDark,
      IconKind::None,
      "左右鏡像",
      mirror ? "目前：開啟 (自拍)" : "目前：關閉 (原向)",
      false,
      mirror ? TFT_WHITE : kColorCocoa,
      mirror ? 0xFFF8 : kColorCocoaSoft);
  M5.Display.endWrite();
}

void drawCameraTestScreen(bool startingBanner)
{
  drawHeader();
  M5.Display.startWrite();
  M5.Display.fillRect(0, kHeaderRect.h, intercom::kScreenWidth,
      intercom::kScreenHeight - kHeaderRect.h, kColorBg);

  // Left preview card
  M5.Display.fillRoundRect(kCamCardRect.x + 4, kCamCardRect.y + 6,
      kCamCardRect.w, kCamCardRect.h, 24, kColorCardShadow);
  M5.Display.fillRoundRect(kCamCardRect.x, kCamCardRect.y,
      kCamCardRect.w, kCamCardRect.h, 24, kColorPanel);
  M5.Display.drawRoundRect(kCamCardRect.x, kCamCardRect.y,
      kCamCardRect.w, kCamCardRect.h, 24, kColorBorder);

  M5.Display.fillRoundRect(kCamCardRect.x + 20, kCamCardRect.y + 14,
      kCamCardRect.w - 40, 44, 18, 0xEFFD);
  M5.Display.drawRoundRect(kCamCardRect.x + 20, kCamCardRect.y + 14,
      kCamCardRect.w - 40, 44, 18, kColorBabyBlue);
  drawButtonIcon(IconKind::Camera, kCamCardRect.x + 56, kCamCardRect.y + 36, kColorGrapeDark);
  M5.Display.setFont(&fonts::efontTW_24_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(ML_DATUM);
  M5.Display.setTextColor(kColorCocoa, 0xEFFD);
  M5.Display.drawString("Tab5 前鏡頭驗證 (SC202CS 1280x720 -> 640x360)",
      kCamCardRect.x + 86, kCamCardRect.y + 36);

  // Right checklist card chrome
  M5.Display.fillRoundRect(kCamCheckCardRect.x + 4, kCamCheckCardRect.y + 6,
      kCamCheckCardRect.w, kCamCheckCardRect.h, 24, kColorCardShadow);
  M5.Display.fillRoundRect(kCamCheckCardRect.x, kCamCheckCardRect.y,
      kCamCheckCardRect.w, kCamCheckCardRect.h, 24, kColorPanel);
  M5.Display.drawRoundRect(kCamCheckCardRect.x, kCamCheckCardRect.y,
      kCamCheckCardRect.w, kCamCheckCardRect.h, 24, kColorBorder);
  M5.Display.fillRoundRect(kCamCheckCardRect.x + 16, kCamCheckCardRect.y + 12,
      kCamCheckCardRect.w - 32, 34, 14, 0xE7FA);
  M5.Display.setTextDatum(MC_DATUM);
  M5.Display.setTextColor(kColorMintDark, 0xE7FA);
  M5.Display.drawString("硬體管線檢核清單",
      kCamCheckCardRect.x + kCamCheckCardRect.w / 2, kCamCheckCardRect.y + 29);

  drawJellyButton(
      kCamRestartBtnRect,
      kColorOrange, kColorOrangeDark,
      IconKind::Refresh,
      "重新啟動", "重測資源釋放");
  drawJellyButton(
      kCamBackBtnRect,
      kColorMint, kColorMintDark,
      IconKind::None,
      "完成返回", "關閉鏡頭回主畫面",
      true);
  M5.Display.endWrite();

  drawCameraMirrorButton();
  drawCameraChecklistCard();
  drawCameraTestMetrics();
  if (startingBanner) {
    drawCameraPreviewStatus("正在啟動 SC202CS 前鏡頭...",
        "檢查 GPIO36 XCLK / I2C 0x36 / MIPI-CSI", kColorBabyBlueDark);
  }
}

void drawUtilControls()
{
  const bool isDirect =
      signaling.netProfile() == intercom::IntercomSignaling::NetProfile::DirectAp;
  const bool hasLan = signaling.hasLanCredentials();
  const char* netLine1 = isDirect ? "直連模式" : "家裡網路";
  const char* netLine2 = isDirect
      ? (hasLan ? "點一下切換" : "還沒設家裡網路")
      : "點一下切回直連";

  M5.Display.startWrite();
  drawJellyButton(
      kNetBtnRect,
      kColorBabyBlue, kColorBabyBlueDark,
      IconKind::Wifi,
      netLine1, netLine2);
  drawJellyButton(
      kReconnBtnRect,
      kColorLavender, kColorLavenderDark,
      IconKind::Refresh,
      "重新連線", "再找好朋友");
  M5.Display.endWrite();
}

void redrawAll()
{
  drawHeader();
  drawStageCard();
  drawCallControls();
  drawPttControls();
  drawBeepButton();
  drawUtilControls();
}

void enterSettingsScreen(uint32_t nowMs)
{
  screenMode = ScreenMode::Settings;
  settingsSavedBanner = !brightnessDirty;
  touchGuardUntilMs = nowMs + kTouchGuardMs;
  drawSettingsScreen();
}

void exitSettingsScreen(uint32_t nowMs)
{
  saveBrightnessIfDirty();
  screenMode = ScreenMode::Main;
  videoEverDrawn = false;
  touchGuardUntilMs = nowMs + kTouchGuardMs;
  M5.Display.fillScreen(kColorBg);
  redrawAll();
}

void enterCameraTestScreen(uint32_t nowMs)
{
  saveBrightnessIfDirty();
  audioPtt.stopAll();
  screenMode = ScreenMode::CameraTest;
  touchGuardUntilMs = nowMs + kTouchGuardMs;
  drawCameraTestScreen(true);

  const bool started = tab5Camera.start();
  lastCamHudMs = millis();
  if (!started) {
    drawCameraPreviewStatus("SC202CS 前鏡頭啟動失敗",
        tab5Camera.diag().statusMsg, kColorCoralDark);
  }
  drawCameraChecklistCard();
  drawCameraTestMetrics();
}

void exitCameraTestScreen(uint32_t nowMs)
{
  tab5Camera.stop();
  screenMode = ScreenMode::Main;
  videoEverDrawn = false;
  touchGuardUntilMs = nowMs + kTouchGuardMs;
  M5.Display.fillScreen(kColorBg);
  redrawAll();
}

void handleCameraTestTouch(int x, int y, uint32_t nowMs)
{
  if (hitRect(kCamBackBtnRect, x, y)) {
    Serial.println("[UI] CameraTest Back pressed");
    exitCameraTestScreen(nowMs);
    return;
  }
  if (hitRect(kCamMirrorBtnRect, x, y)) {
    tab5Camera.setMirrorEnabled(!tab5Camera.mirrorEnabled());
    Serial.printf("[UI] CameraTest Mirror=%d\n", tab5Camera.mirrorEnabled() ? 1 : 0);
    drawCameraMirrorButton();
    touchGuardUntilMs = nowMs + 200;
    return;
  }
  if (hitRect(kCamRestartBtnRect, x, y)) {
    Serial.println("[UI] CameraTest Restart pressed");
    tab5Camera.stop();
    drawCameraPreviewStatus("重新啟動前鏡頭中...", "驗證 PSRAM 完整釋放與重啟", kColorOrangeDark);
    const bool ok = tab5Camera.start();
    lastCamHudMs = millis();
    if (!ok) {
      drawCameraPreviewStatus("SC202CS 前鏡頭啟動失敗",
          tab5Camera.diag().statusMsg, kColorCoralDark);
    }
    drawCameraChecklistCard();
    drawCameraTestMetrics();
    touchGuardUntilMs = nowMs + kTouchGuardMs;
  }
}

void handleSettingsTouch(int x, int y, uint32_t nowMs)
{
  if (hitRect(kSetBackBtnRect, x, y)) {
    Serial.println("[UI] Settings Done pressed");
    exitSettingsScreen(nowMs);
    return;
  }
  if (hitRect(kSetDefCamBtnRect, x, y)) {
    defaultCallCamEnabled = !defaultCallCamEnabled;
    saveDefaultCallCamToNvs();
    Serial.printf("[UI] Settings DefaultCam=%d\n", defaultCallCamEnabled ? 1 : 0);
    M5.Display.startWrite();
    drawSettingsDefaultCamButton(false);
    drawSettingsHint();
    M5.Display.endWrite();
    touchGuardUntilMs = nowMs + 250;
    return;
  }
  if (hitRect(kSetCamTestBtnRect, x, y)) {
    if (signaling.callState() == intercom::IntercomSignaling::CallState::Idle) {
      Serial.println("[UI] Settings CameraTest pressed");
      enterCameraTestScreen(nowMs);
    }
    return;
  }
  if (hitRect(kSetDimBtnRect, x, y)) {
    if (brightnessIdx > 0) {
      applyBrightnessIndex(brightnessIdx - 1, nowMs);
      drawSettingsDynamicArea();
    }
    touchGuardUntilMs = nowMs + 150;
    return;
  }
  if (hitRect(kSetBrightBtnRect, x, y)) {
    if (brightnessIdx + 1 < sizeof(kBrightnessLevels)) {
      applyBrightnessIndex(brightnessIdx + 1, nowMs);
      drawSettingsDynamicArea();
    }
    touchGuardUntilMs = nowMs + 150;
    return;
  }
  if (hitRect(kSetBarRect, x, y)) {
    int idx = ((x - kSetBarRect.x) * 8) / kSetBarRect.w;
    if (idx < 0) {
      idx = 0;
    } else if (idx > 7) {
      idx = 7;
    }
    if (static_cast<size_t>(idx) != brightnessIdx) {
      applyBrightnessIndex(static_cast<size_t>(idx), nowMs);
      drawSettingsDynamicArea();
    }
    touchGuardUntilMs = nowMs + 150;
  }
}

void beginPttRecording()
{
  if (audioPtt.startRecording()) {
    lastPttUiMs = millis();
    drawPttControls();
    M5.Display.startWrite();
    drawBigBearMascot();
    drawBearSpeechBubble();
    drawStageAudioBar();
    M5.Display.endWrite();
  } else {
    lastAudioLine = "麥克風沒開好喔";
    drawStageCard();
  }
}

void beginConnectedVoiceTx()
{
  livePttHeld = true;
  audioPtt.setStreamTxEnabled(true);
  drawPttControls();
  M5.Display.startWrite();
  drawVideoTopBar();
  drawVideoBottomBar();
  M5.Display.endWrite();
}

void syncEffectiveVideoTx(uint32_t nowMs, bool refreshUi)
{
  using PttState = intercom::AudioPtt::State;
  const bool localWeak = signalMonitor.weakPaused;
  const bool peerWeak = signaling.peerWeakPause();
  const bool wantTx = userCamEnabled && !localWeak && !peerWeak;
  const bool wasTx = tab5VideoStreamer.active();

  if (!wantTx && wasTx) {
    tab5VideoStreamer.stop();
    selfPipEverDrawn = false;
    lastSelfTxFps = 0.0f;
  } else if (wantTx
      && !wasTx
      && !livePttHeld
      && audioPtt.state() == PttState::Idle
      && (lastCamStartAttemptMs == 0 || (nowMs - lastCamStartAttemptMs) >= kCamRetryCooldownMs)) {
    lastCamStartAttemptMs = nowMs;
    tab5VideoStreamer.start(signaling.peerIpAddress(), tab5Camera);
  }

  const bool nowTx = tab5VideoStreamer.active();
  if (!videoStateSyncedOnce || nowTx != lastSentCamOn || localWeak != lastSentWeakPause) {
    if (signaling.sendVideoState(nowTx, localWeak)) {
      videoStateSyncedOnce = true;
      lastSentCamOn = nowTx;
      lastSentWeakPause = localWeak;
    }
  }

  if (refreshUi && (nowTx != wasTx) && screenMode == ScreenMode::Main && !livePttHeld) {
    drawSelfViewCard(true);
    drawBeepButton();
    M5.Display.startWrite();
    drawVideoTopBar();
    M5.Display.endWrite();
  }
}

void handleTouchPress(int x, int y)
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState state = signaling.callState();

  if (state == CallState::Idle && hitRect(kPrimaryCallRect, x, y)) {
    Serial.println("[UI] Call pressed");
    signaling.startCall();
    touchGuardUntilMs = millis() + kTouchGuardMs;
    redrawAll();
    return;
  }

  if (state == CallState::Calling && hitRect(kPrimaryCallRect, x, y)) {
    Serial.println("[UI] Cancel Call pressed");
    signaling.hangup();
    touchGuardUntilMs = millis() + kTouchGuardMs;
    redrawAll();
    return;
  }

  if (state == CallState::Ringing) {
    if (hitRect(kAcceptBtnRect, x, y)) {
      Serial.println("[UI] Accept pressed");
      audioPtt.stopAll();
      signaling.acceptCall();
      touchGuardUntilMs = millis() + kTouchGuardMs;
      return;
    }
    if (hitRect(kRejectBtnRect, x, y)) {
      Serial.println("[UI] Reject pressed");
      audioPtt.stopAll();
      signaling.rejectCall();
      touchGuardUntilMs = millis() + kTouchGuardMs;
      redrawAll();
      return;
    }
  }

  if (state == CallState::Connected && hitRect(kConnHangupBtnRect, x, y)) {
    Serial.println("[UI] Hangup pressed");
    signaling.hangup();
    touchGuardUntilMs = millis() + kTouchGuardMs;
    return;
  }

  if (state == CallState::Connected && hitRect(kConnSelfCardRect, x, y)) {
    if (userCamEnabled) {
      tab5Camera.setMirrorEnabled(!tab5Camera.mirrorEnabled());
      Serial.printf("[UI] SelfView Mirror=%d\n", tab5Camera.mirrorEnabled() ? 1 : 0);
      drawSelfViewCardStatus(true);
      touchGuardUntilMs = millis() + 200;
    }
    return;
  }

  if (hitRect(kPttBtnRect, x, y)) {
    if (state == CallState::Connected) {
      beginConnectedVoiceTx();
    } else {
      beginPttRecording();
    }
    return;
  }

  if (hitRect(kBeepBtnRect, x, y)) {
    if (state == CallState::Connected) {
      userCamEnabled = !userCamEnabled;
      Serial.printf("[UI] Tab5 CamToggle userCam=%d\n", userCamEnabled ? 1 : 0);
      const uint32_t clickMs = millis();
      syncEffectiveVideoTx(clickMs, false);
      drawBeepButton();
      drawSelfViewCard(true);
      M5.Display.startWrite();
      drawVideoTopBar();
      M5.Display.endWrite();
      touchGuardUntilMs = clickMs + 250;
      return;
    }
    Serial.println("[UI] Test Speaker Beep pressed");
    audioPtt.stopAll();
    if (audioPtt.playBeep(false)) {
      lastAudioLine = "叮咚！喇叭發出可愛的聲音囉！";
    } else {
      lastAudioLine = "喇叭沒辦法發出聲音喔";
    }
    touchGuardUntilMs = millis() + 250;
    M5.Display.startWrite();
    drawStageAudioBar();
    M5.Display.endWrite();
    return;
  }

  if (hitRect(kSettingsBtnRect, x, y)) {
    if (state == CallState::Ringing) {
      return;
    }
    Serial.println("[UI] Settings pressed");
    enterSettingsScreen(millis());
    return;
  }

  if (hitRect(kNetBtnRect, x, y)) {
    Serial.println("[UI] Toggle Net Profile pressed");
    tab5VideoStreamer.stop();
    videoReceiver.stop();
    audioPtt.stopCallStream();
    signaling.toggleProfile();
    touchGuardUntilMs = millis() + kTouchGuardMs;
    redrawAll();
    return;
  }

  if (hitRect(kReconnBtnRect, x, y)) {
    Serial.println("[UI] Reconnect pressed");
    tab5VideoStreamer.stop();
    videoReceiver.stop();
    audioPtt.stopCallStream();
    signaling.forceReconnect();
    touchGuardUntilMs = millis() + kTouchGuardMs;
    redrawAll();
  }
}

void handlePttLoop(bool hasTouch, const m5::touch_detail_t& touch, uint32_t nowMs)
{
  using PttState = intercom::AudioPtt::State;

  if (livePttHeld) {
    const bool stillHolding = hasTouch && touch.isPressed() && hitRect(kPttBtnRect, touch.x, touch.y);
    if (!stillHolding || signaling.callState() != intercom::IntercomSignaling::CallState::Connected) {
      livePttHeld = false;
      audioPtt.setStreamTxEnabled(false);
      drawPttControls();
      M5.Display.startWrite();
      drawVideoTopBar();
      drawVideoBottomBar();
      M5.Display.endWrite();
    }
    return;
  }

  const PttState pttState = audioPtt.state();

  if (pttState == PttState::Recording) {
    const bool stillHolding = hasTouch && touch.isPressed() && hitRect(kPttBtnRect, touch.x, touch.y);
    const bool hasRoom = audioPtt.recordStep();

    if (nowMs - lastPttUiMs >= kPttHudRefreshMs) {
      lastPttUiMs = nowMs;
      drawPttControls();
      M5.Display.startWrite();
      drawStageAudioBar();
      M5.Display.endWrite();
    }

    if (!stillHolding || !hasRoom) {
      audioPtt.finishRecordingAndPlay(lastAudioLine);
      drawPttControls();
      drawStageCard();
    }
    return;
  }

  bool wasPttPlayback = false;
  if (pttState == PttState::Playing && audioPtt.pollPlaybackFinished(wasPttPlayback)) {
    if (wasPttPlayback) {
      const auto& summary = audioPtt.lastSummary();
      if (summary.valid) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "剛才錄了 %.1f秒！聲音大小：%d",
            summary.durationSec, static_cast<int>(summary.peakAbs));
        lastAudioLine = buf;
      } else {
        lastAudioLine = "聲音播完囉！再按住橘色按鈕玩玩看";
      }
      M5.Display.startWrite();
      drawStageAudioBar();
      M5.Display.endWrite();
    }
  }
}

void syncRingChimeAndBlink(uint32_t nowMs)
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState state = signaling.callState();

  if (state == CallState::Ringing) {
    if (audioPtt.state() == intercom::AudioPtt::State::Idle
        && (lastRingChimeMs == 0 || (nowMs - lastRingChimeMs) >= intercom::kRingChimeIntervalMs)) {
      lastRingChimeMs = nowMs;
      audioPtt.playBeep(true);
    }

    if (nowMs - lastRingBlinkMs >= kRingBlinkMs) {
      lastRingBlinkMs = nowMs;
      ringBlinkOn = !ringBlinkOn;
      M5.Display.startWrite();
      drawStageCallBanner();
      drawBigBearMascot();
      M5.Display.endWrite();
    }
  } else {
    lastRingChimeMs = 0;
    ringBlinkOn = false;
  }
}

} // namespace

void setup()
{
  Serial.begin(115200);
  delay(200);

  // Share PLL_F80M globally across ESP32-P4 LEDC so 44.1 kHz backlight & 24 MHz XCLK never conflict.
  ledcSetClockSource(LEDC_USE_PLL_DIV_CLK);

  auto cfg = M5.config();
  cfg.internal_mic = true;
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  loadBrightnessFromNvs();
  headerSprite.setPsram(true);
  headerSprite.setColorDepth(16);
  if (headerSprite.createSprite(kHeaderRect.w, kHeaderRect.h) == nullptr) {
    Serial.println("[UI] Header sprite allocation failed; falling back to direct draw.");
  }
  uiPipBuf = static_cast<uint16_t*>(heap_caps_malloc(
      static_cast<size_t>(intercom::kCamPipWidth) * intercom::kCamPipHeight * sizeof(uint16_t),
      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  M5.Display.fillScreen(kColorBg);
  batteryMonitor.update(millis(), true);

  const bool audioOk = audioPtt.init(M5.Mic.isEnabled(), M5.Speaker.isEnabled());
  const bool vidBufOk = videoReceiver.init();
  const bool defaultToLan = (INTERCOM_DEFAULT_LAN != 0);
  signaling.begin(
      WIFI_LAN_SSID,
      WIFI_LAN_PASSWORD,
      INTERCOM_LAN_PEER_IP,
      INTERCOM_DIRECT_SSID,
      INTERCOM_DIRECT_PASSWORD,
      INTERCOM_DIRECT_PEER_IP,
      INTERCOM_DEVICE_ID,
      INTERCOM_PEER_ID,
      defaultToLan);

  Serial.printf(
      "Tab5 Intercom Phase 4D | PSRAM=%u | Mic=%d | Spk=%d | PttBuf=%d | VidBuf=%d | PipBuf=%d | Audio=%d | Bright=%u%% | DefCam=%d | Profile=%s | LanCfg=%d\n",
      static_cast<unsigned>(ESP.getPsramSize()),
      M5.Mic.isEnabled() ? 1 : 0,
      M5.Speaker.isEnabled() ? 1 : 0,
      audioPtt.hasBuffer() ? 1 : 0,
      vidBufOk ? 1 : 0,
      uiPipBuf != nullptr ? 1 : 0,
      audioOk ? 1 : 0,
      static_cast<unsigned>(kBrightnessPercents[brightnessIdx]),
      defaultCallCamEnabled ? 1 : 0,
      signaling.profileText(),
      signaling.hasLanCredentials() ? 1 : 0);

  prevCallState = signaling.callState();
  redrawAll();
}

bool syncCallStateTransition(uint32_t nowMs)
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState curCallState = signaling.callState();
  if (curCallState == prevCallState) {
    return false;
  }

  const CallState oldState = prevCallState;
  prevCallState = curCallState;

  if (oldState == CallState::Ringing) {
    audioPtt.stopAll();
  }

  if (oldState == CallState::Connected && curCallState != CallState::Connected) {
    livePttHeld = false;
    tab5VideoStreamer.stop();
    videoReceiver.stop();
    audioPtt.stopCallStream();
    videoEverDrawn = false;
    selfPipEverDrawn = false;
    userCamEnabled = defaultCallCamEnabled;
    videoStateSyncedOnce = false;
    lastSentCamOn = false;
    lastSentWeakPause = false;
    prevAnyWeakInCall = false;
    lastCamStartAttemptMs = 0;
    lastSelfTxFps = 0.0f;
    prevRemoteTalking = false;
    lastAudioLine = "通話結束囉！再按橘色按鈕或綠色打電話吧";
  } else if (oldState != CallState::Connected && curCallState == CallState::Connected) {
    livePttHeld = false;
    videoEverDrawn = false;
    selfPipEverDrawn = false;
    userCamEnabled = defaultCallCamEnabled;
    videoStateSyncedOnce = false;
    lastSentCamOn = false;
    lastSentWeakPause = false;
    prevAnyWeakInCall = false;
    lastCamStartAttemptMs = 0;
    lastSelfTxFps = 0.0f;
    prevRemoteTalking = false;
    mediaWindowStartMs = nowMs;
    const IPAddress peerIp = signaling.peerIpAddress();
    audioPtt.startCallStream(peerIp);
    videoReceiver.start();
    syncEffectiveVideoTx(nowMs, false);
  }

  touchGuardUntilMs = nowMs + kTouchGuardMs;
  return true;
}

void loop()
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;

  M5.update();
  const uint32_t nowMs = millis();
  if (batteryMonitor.update(nowMs)) {
    headerDirty = true;
  }

  const PttState curPtt = audioPtt.state();
  const bool allowDial =
      (!livePttHeld && curPtt != PttState::Recording && curPtt != PttState::StreamTx);
  const bool sigChanged = signaling.update(nowMs, allowDial);
  if (signalMonitor.update(nowMs, signaling.netStatus())) {
    headerDirty = true;
  }

  // Stop Settings / CameraTest cleanly before syncCallStateTransition() starts Tab5VideoStreamer.
  const CallState rawCallState = signaling.callState();
  bool leftOverlayScreen = false;
  if (screenMode == ScreenMode::Settings
      && (rawCallState == CallState::Ringing || rawCallState == CallState::Connected)) {
    exitSettingsScreen(nowMs);
    leftOverlayScreen = true;
  } else if (screenMode == ScreenMode::CameraTest
      && (rawCallState == CallState::Ringing || rawCallState == CallState::Connected)) {
    exitCameraTestScreen(nowMs);
    leftOverlayScreen = true;
  }

  const bool transitioned = syncCallStateTransition(nowMs);
  const CallState curCallState = signaling.callState();

  if (leftOverlayScreen && transitioned) {
    redrawAll();
  } else if ((sigChanged || transitioned) && !leftOverlayScreen) {
    if (screenMode != ScreenMode::Main) {
      drawHeader();
    } else {
      redrawAll();
    }
  }

  if (screenMode == ScreenMode::Main) {
    syncRingChimeAndBlink(nowMs);
  }

  const auto touch = M5.Touch.getDetail();
  const bool hasTouch = (M5.Touch.getCount() > 0);
  if (screenMode == ScreenMode::Main) {
    handlePttLoop(hasTouch, touch, nowMs);
  }

  const PttState pttAfterLoop = audioPtt.state();
  if (hasTouch
      && touch.wasPressed()
      && !livePttHeld
      && pttAfterLoop != PttState::Recording
      && pttAfterLoop != PttState::StreamTx
      && static_cast<int32_t>(nowMs - touchGuardUntilMs) >= 0) {
    if (screenMode == ScreenMode::Settings) {
      handleSettingsTouch(touch.x, touch.y, nowMs);
    } else if (screenMode == ScreenMode::CameraTest) {
      handleCameraTestTouch(touch.x, touch.y, nowMs);
    } else {
      handleTouchPress(touch.x, touch.y);
      if (screenMode == ScreenMode::Main && syncCallStateTransition(nowMs)) {
        redrawAll();
      }
    }
  }

  if (screenMode == ScreenMode::Settings
      && brightnessDirty
      && (nowMs - lastBrightnessChangeMs >= kBrightnessSaveDebounceMs)
      && saveBrightnessIfDirty()) {
    M5.Display.startWrite();
    drawSettingsHint();
    M5.Display.endWrite();
  }

  if (screenMode == ScreenMode::CameraTest) {
    if (tab5Camera.isRunning() && tab5Camera.pollFrame(nowMs)) {
      M5.Display.startWrite();
      M5.Display.pushImage(
          kCamPreviewRect.x,
          kCamPreviewRect.y,
          intercom::kCamPreviewWidth,
          intercom::kCamPreviewHeight,
          reinterpret_cast<const lgfx::rgb565_t*>(tab5Camera.previewRgb565()));
      M5.Display.drawRect(
          kCamPreviewRect.x - 1, kCamPreviewRect.y - 1,
          kCamPreviewRect.w + 2, kCamPreviewRect.h + 2, kColorBabyBlue);
      M5.Display.endWrite();
    }
    if ((nowMs - lastCamHudMs) >= 500) {
      lastCamHudMs = nowMs;
      drawCameraChecklistCard();
      drawCameraTestMetrics();
    }
  }

  if (signaling.callState() == CallState::Connected) {
    const PttState connPtt = audioPtt.state();
    tab5VideoStreamer.setVoiceActive(
        livePttHeld || connPtt == PttState::StreamTx || connPtt == PttState::StreamRx);
    tab5VideoStreamer.servicePendingI2c();

    syncEffectiveVideoTx(nowMs, true);
    const bool peerVidChanged = signaling.takePeerVideoStateChanged();
    const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
    const bool weakFlipped = (anyWeak != prevAnyWeakInCall);
    prevAnyWeakInCall = anyWeak;

    if ((peerVidChanged || weakFlipped) && screenMode == ScreenMode::Main && !livePttHeld) {
      videoEverDrawn = false;
      M5.Display.startWrite();
      drawVideoPlaceholder();
      drawVideoTopBar();
      drawSelfViewCard(false);
      M5.Display.endWrite();
      drawBeepButton();
    }

    const uint8_t* jpgBuf = nullptr;
    size_t jpgLen = 0;
    if (videoReceiver.pollFrame(jpgBuf, jpgLen, nowMs)
        && screenMode == ScreenMode::Main
        && !anyWeak) {
      M5.Display.startWrite();
      M5.Display.drawJpg(
          jpgBuf,
          static_cast<uint32_t>(jpgLen),
          kVideoRect.x,
          kVideoRect.y,
          kVideoRect.w,
          kVideoRect.h,
          0,
          0,
          2.0f,
          2.0f);
      if (!videoEverDrawn) {
        M5.Display.drawRect(
            kVideoRect.x - 1, kVideoRect.y - 1, kVideoRect.w + 2, kVideoRect.h + 2, kColorBabyBlue);
      }
      M5.Display.endWrite();
      videoEverDrawn = true;
    }

    if (screenMode == ScreenMode::Main
        && !livePttHeld
        && uiPipBuf != nullptr
        && tab5VideoStreamer.takePipFrame(
            uiPipBuf,
            static_cast<size_t>(intercom::kCamPipWidth) * intercom::kCamPipHeight)) {
      M5.Display.startWrite();
      M5.Display.pushImage(
          kConnSelfPreviewRect.x,
          kConnSelfPreviewRect.y,
          intercom::kCamPipWidth,
          intercom::kCamPipHeight,
          reinterpret_cast<const lgfx::rgb565_t*>(uiPipBuf));
      if (!selfPipEverDrawn) {
        M5.Display.drawRect(
            kConnSelfPreviewRect.x - 1,
            kConnSelfPreviewRect.y - 1,
            kConnSelfPreviewRect.w + 2,
            kConnSelfPreviewRect.h + 2,
            kColorMint);
        selfPipEverDrawn = true;
      }
      M5.Display.endWrite();
    }

    const bool nowRemoteTalking = !livePttHeld && audioPtt.isRemoteTalking();
    if (nowRemoteTalking != prevRemoteTalking) {
      prevRemoteTalking = nowRemoteTalking;
      if (!livePttHeld && screenMode == ScreenMode::Main) {
        drawPttControls();
        M5.Display.startWrite();
        drawVideoTopBar();
        drawVideoBottomBar();
        M5.Display.endWrite();
      }
    }

    const uint32_t elapsedMs = nowMs - mediaWindowStartMs;
    if (elapsedMs >= 1000) {
      mediaWindowStartMs = nowMs;
      const uint32_t audTx = audioPtt.takeTxPacketCount();
      const uint32_t audRx = audioPtt.takeRxPacketCount();
      const uint32_t vidDrop = videoReceiver.takeDroppedCount();
      const auto txStats = tab5VideoStreamer.takeStats();
      lastSelfTxFps = (static_cast<float>(txStats.framesSent) * 1000.0f)
          / static_cast<float>(elapsedMs);
      const float txAvgKb = txStats.framesSent > 0
          ? (static_cast<float>(txStats.bytesSent) / 1024.0f)
              / static_cast<float>(txStats.framesSent)
          : 0.0f;

      Serial.printf(
          "[MEDIA] rx_fps=%.1f rx_kb=%.1f rx_drop=%u | tx_fps=%.1f tx_kb=%.1f tx_fail=%u | aud_tx=%u aud_rx=%u rssi=%d cam=%d heap=%u psram=%u\n",
          videoReceiver.lastFps(),
          videoReceiver.lastFrameKb(),
          static_cast<unsigned>(vidDrop),
          lastSelfTxFps,
          txAvgKb,
          static_cast<unsigned>(txStats.captureFail + txStats.encodeFail),
          static_cast<unsigned>(audTx),
          static_cast<unsigned>(audRx),
          signalMonitor.valid ? signalMonitor.displayedDbm : 0,
          tab5VideoStreamer.active() ? 1 : 0,
          static_cast<unsigned>(ESP.getFreeHeap()),
          static_cast<unsigned>(ESP.getFreePsram()));

      if (!livePttHeld && screenMode == ScreenMode::Main) {
        M5.Display.startWrite();
        drawVideoTopBar();
        drawSelfViewCardStatus(false);
        M5.Display.endWrite();
      }
    }
  }

  if (headerDirty
      && !livePttHeld
      && audioPtt.state() != PttState::Recording
      && audioPtt.state() != PttState::StreamTx) {
    drawHeader();
  }

  M5.delay((signaling.callState() == CallState::Connected
      || audioPtt.state() == PttState::Recording) ? 2 : 5);
}
