#include <M5Unified.h>
#include <Preferences.h>
#include <esp_camera.h>
#include <esp_wifi.h>
#include <img_converters.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "audio_ptt.h"
#include "intercom_config.h"
#include "intercom_signaling.h"
#include "led_bar.h"
#include "video_receiver.h"
#include "video_streamer.h"
#include "wifi_credentials.h"

namespace {

struct Rect {
  int x;
  int y;
  int w;
  int h;
};

// Idle main screen buttons
constexpr Rect kIdleCallBtn = {10, 116, 146, 52};
constexpr Rect kIdlePttBtn = {164, 116, 146, 52};
constexpr Rect kIdleNetBtn = {10, 176, 94, 52};
constexpr Rect kIdleCamBtn = {112, 176, 96, 52};
constexpr Rect kIdleSetBtn = {216, 176, 94, 52};

// Calling / Ringing / Connected layout (320x240)
constexpr Rect kCallingCancelBtn = {40, 142, 240, 56};
constexpr Rect kRingAcceptBtn = {12, 142, 142, 56};
constexpr Rect kRingRejectBtn = {166, 142, 142, 56};
constexpr Rect kConnVideoRect = {0, 24, 320, 176};
constexpr Rect kConnPttBtn = {4, 202, 140, 36};
constexpr Rect kConnCamBtn = {148, 202, 84, 36};
constexpr Rect kConnHangupBtn = {236, 202, 80, 36};
constexpr uint32_t kConnVideoDrawVoiceMs = 250;
constexpr uint32_t kRssiPollMs = 1000;
constexpr int kRssiWeakEnterDbm = -80;
constexpr int kRssiWeakExitDbm = -73;
constexpr uint8_t kWeakEnterStreak = 3;
constexpr uint8_t kWeakExitStreak = 5;
constexpr uint32_t kWeakMinHoldMs = 6000;
constexpr uint32_t kCamRetryCooldownMs = 3000;

// Settings screen layout (320x240)
constexpr Rect kSetBarRect = {24, 70, 272, 24};
constexpr Rect kSetDefCamBtn = {22, 102, 276, 36};
constexpr Rect kSetDimBtn = {10, 176, 90, 54};
constexpr Rect kSetBackBtn = {108, 176, 104, 54};
constexpr Rect kSetBrightBtn = {220, 176, 90, 54};

// Live camera HUD & buttons
constexpr Rect kLiveJpgBtn = {12, 194, 136, 38};
constexpr Rect kLiveStopBtn = {172, 194, 136, 38};
constexpr int kHudWidth = 320;
constexpr int kHudHeight = 24;
constexpr uint32_t kPttHudRefreshMs = 150;
constexpr uint32_t kScreenTouchGuardMs = 400;
constexpr uint32_t kBatteryPollMs = 2000;
constexpr uint32_t kBrightnessSaveDebounceMs = 1500;

constexpr uint8_t kBrightnessLevels[8] = {32, 64, 96, 128, 160, 192, 224, 255};
constexpr uint8_t kBrightnessPercents[8] = {15, 25, 40, 50, 65, 75, 90, 100};
constexpr size_t kDefaultBrightnessIdx = 5;
constexpr bool kDefaultCallCamEnabled = false;
constexpr const char* kPrefsNamespace = "intercom";
constexpr const char* kPrefsBrightnessKey = "bright_idx";
constexpr const char* kPrefsDefaultCamKey = "def_cam_on";

// Kawaii Pastel Candy RGB565 Palette ("小熊波波對講機")
constexpr uint16_t kColorCreamBg = 0xFFDD;      // #FFF8EA warm cream
constexpr uint16_t kColorSkyHeader = 0x5DFD;    // #5BC0EB sky blue
constexpr uint16_t kColorCardShadow = 0xE6F9;   // #EADCC8 soft warm shadow
constexpr uint16_t kColorCocoa = 0x49A5;        // #4A342E warm cocoa text
constexpr uint16_t kColorCocoaSoft = 0x7B2D;    // #7A645D secondary text
constexpr uint16_t kColorMint = 0x4E51;         // #4CC98A mint call/accept
constexpr uint16_t kColorMintDark = 0x34CC;
constexpr uint16_t kColorCoral = 0xFB70;        // #FF6B81 coral hangup/reject
constexpr uint16_t kColorCoralDark = 0xD22B;
constexpr uint16_t kColorOrange = 0xFD47;       // #FFA93A sunny talk
constexpr uint16_t kColorOrangeDark = 0xD423;
constexpr uint16_t kColorCherry = 0xFA6D;       // #FF4D6D active recording
constexpr uint16_t kColorCherryDark = 0xC1C8;
constexpr uint16_t kColorGrape = 0x9BF7;        // #9B7EDE lavender camera
constexpr uint16_t kColorGrapeDark = 0x6B15;
constexpr uint16_t kColorBabyBlue = 0x55BD;     // #56B4E9 soft blue net
constexpr uint16_t kColorBabyBlueDark = 0x3416;
constexpr uint16_t kColorButter = 0xFE8C;       // #FFD166 butter yellow
constexpr uint16_t kColorButterDark = 0xDCA4;
constexpr uint16_t kColorSkyCyan = 0x469E;      // #48D1F5 playing cyan
constexpr uint16_t kColorSkyCyanDark = 0x2498;
constexpr uint16_t kColorSoftGray = 0xB596;
constexpr uint16_t kColorSoftGrayDark = 0x8C71;

// Bear Mascot Colors
constexpr uint16_t kBearEar = 0xD4E8;           // #D69E46 caramel ear
constexpr uint16_t kBearFace = 0xE5CA;          // #E6B856 bear face
constexpr uint16_t kBearEarPink = 0xFD79;       // #FFAECC inner ear pink
constexpr uint16_t kBearCheek = 0xFCBA;         // #FF97B7 rosy cheek
constexpr uint16_t kBearSnout = 0xFFFB;         // #FFFDF5 cream snout

enum class IconKind {
  None,
  Phone,
  Signal,
  Camera,
  Mic,
  Cross,
  Back,
  Sun
};

enum class ScreenMode {
  Main,
  LiveCamera,
  Settings
};

struct CoreS3BatteryState {
  bool valid = false;
  bool usbOnly = false;
  bool charging = false;
  bool vbusPresent = false;
  int displayedPct = -1;
  uint32_t lastPollMs = 0;

  bool update(uint32_t nowMs, bool force = false)
  {
    if (!force && (nowMs - lastPollMs) < kBatteryPollMs) {
      return false;
    }
    lastPollMs = nowMs;

    const bool batPresent = M5.Power.Axp2101.getBatState();
    const bool nowVbus = M5.Power.Axp2101.isVBUS();
    const bool nowCharging = M5.Power.Axp2101.isCharging();

    bool nextUsbOnly = false;
    int nextPct = displayedPct;
    if (!batPresent && nowVbus) {
      nextUsbOnly = true;
      nextPct = -1;
    } else {
      int32_t rawPct = M5.Power.getBatteryLevel();
      if (rawPct < 0 || rawPct > 100) {
        const int16_t batMv = M5.Power.getBatteryVoltage();
        if (batMv > 2500) {
          const int mapped = ((batMv - 3300) * 100) / 850;
          rawPct = (mapped < 0) ? 0 : (mapped > 100 ? 100 : mapped);
        } else {
          rawPct = -1;
        }
      }
      if (rawPct >= 0) {
        if (displayedPct < 0
            || usbOnly
            || nowCharging != charging
            || rawPct == 0
            || rawPct == 100
            || std::abs(static_cast<int>(rawPct) - displayedPct) >= 2) {
          nextPct = static_cast<int>(rawPct);
        }
      }
    }

    const bool changed = !valid
        || (nextUsbOnly != usbOnly)
        || (nowCharging != charging)
        || (nowVbus != vbusPresent)
        || (nextPct != displayedPct);

    valid = true;
    usbOnly = nextUsbOnly;
    charging = nowCharging;
    vbusPresent = nowVbus;
    displayedPct = nextPct;
    return changed;
  }
};

struct CoreS3SignalMonitor {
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

  bool update(uint32_t nowMs, intercom::IntercomSignaling::NetMode mode, bool force = false)
  {
    if (!force && (nowMs - lastPollMs) < kRssiPollMs) {
      return false;
    }
    lastPollMs = nowMs;

    int rawRssi = 0;
    bool gotRaw = false;
    if (mode == intercom::IntercomSignaling::NetMode::StaConnected) {
      if (WiFi.status() == WL_CONNECTED) {
        const int r = WiFi.RSSI();
        if (r < 0 && r > -120) {
          rawRssi = r;
          gotRaw = true;
        }
      }
    } else if (mode == intercom::IntercomSignaling::NetMode::SoftAp) {
      wifi_sta_list_t staList = {};
      if (esp_wifi_ap_get_sta_list(&staList) == ESP_OK) {
        for (int i = 0; i < staList.num && i < ESP_WIFI_MAX_CONN_NUM; ++i) {
          const int8_t r = staList.sta[i].rssi;
          if (r < 0 && r > -120 && (!gotRaw || r > rawRssi)) {
            rawRssi = r;
            gotRaw = true;
          }
        }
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

struct JpegBenchStats {
  uint32_t windowStartMs = 0;
  uint32_t framesInWindow = 0;
  uint32_t validInWindow = 0;
  uint32_t failInWindow = 0;
  uint64_t encUsSum = 0;
  uint64_t bytesSum = 0;
  float lastFps = 0.0f;
  float lastAvgMs = 0.0f;
  float lastAvgKb = 0.0f;
  bool hasSummary = false;

  void resetWindow(uint32_t nowMs)
  {
    windowStartMs = nowMs;
    framesInWindow = 0;
    validInWindow = 0;
    failInWindow = 0;
    encUsSum = 0;
    bytesSum = 0;
  }
};

LGFX_Sprite hudSprite(&M5.Display);
LGFX_Sprite jpgToggleSprite(&M5.Display);
LGFX_Sprite stopBtnSprite(&M5.Display);

camera_config_t cameraConfig = {};
intercom::AudioPtt audioPtt;
intercom::LedBar ledBar;
intercom::IntercomSignaling signaling;
intercom::VideoReceiver videoReceiver;
intercom::VideoStreamer videoStreamer;
JpegBenchStats jpegStats;
CoreS3BatteryState batteryState;
CoreS3SignalMonitor signalMonitor;

ScreenMode screenMode = ScreenMode::Main;
intercom::IntercomSignaling::CallState trackedCallState =
    intercom::IntercomSignaling::CallState::Idle;
size_t brightnessIdx = kDefaultBrightnessIdx;
size_t savedBrightnessIdx = kDefaultBrightnessIdx;
bool defaultCallCamEnabled = kDefaultCallCamEnabled;
bool brightnessDirty = false;
bool settingsSavedBanner = false;
uint32_t lastBrightnessChangeMs = 0;

bool cameraReady = false;
bool jpegBenchEnabled = true;
bool psramReady = false;
bool audioReady = false;
bool pttBufReady = false;
bool ledReady = false;
bool prevRemoteTalking = false;
bool connVideoEverDrawn = false;
bool userCamEnabled = kDefaultCallCamEnabled;
bool videoStateSyncedOnce = false;
bool lastSentCamOn = false;
bool lastSentWeakPause = false;
uint32_t lastCamStartAttemptMs = 0;
uint32_t lastConnVideoDrawMs = 0;
float lastVidTxFps = 0.0f;
uint32_t lastPttUiMs = 0;
uint32_t mediaWindowStartMs = 0;
uint32_t touchGuardUntilMs = 0;

String hwSummaryLine = "";
String lastMetricLine = "準備好一起聊天囉！";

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

bool isValidJpegBuffer(const uint8_t* buf, size_t len)
{
  return buf != nullptr && len >= 4
      && buf[0] == 0xFF && buf[1] == 0xD8
      && buf[len - 2] == 0xFF && buf[len - 1] == 0xD9;
}

void drawVectorIcon(LovyanGFX& target, IconKind kind, int cx, int cy, uint16_t fgColor)
{
  switch (kind) {
    case IconKind::None:
      break;
    case IconKind::Phone:
      target.fillRoundRect(cx - 8, cy - 6, 16, 5, 2, fgColor);
      target.fillCircle(cx - 6, cy - 1, 3, fgColor);
      target.fillCircle(cx + 6, cy - 1, 3, fgColor);
      target.fillRect(cx - 2, cy - 1, 4, 4, fgColor);
      target.fillCircle(cx, cy + 4, 3, fgColor);
      break;
    case IconKind::Signal:
      target.fillCircle(cx, cy + 5, 2, fgColor);
      target.drawArc(cx, cy + 5, 5, 6, 225, 315, fgColor);
      target.drawArc(cx, cy + 5, 9, 10, 220, 320, fgColor);
      break;
    case IconKind::Camera:
      target.fillRoundRect(cx - 9, cy - 4, 18, 12, 3, fgColor);
      target.fillRoundRect(cx - 4, cy - 7, 8, 4, 1, fgColor);
      target.fillCircle(cx, cy + 2, 4, kColorGrape);
      target.fillCircle(cx, cy + 2, 2, fgColor);
      break;
    case IconKind::Mic:
      target.fillRoundRect(cx - 3, cy - 7, 6, 9, 3, fgColor);
      target.drawArc(cx, cy + 1, 6, 7, 0, 180, fgColor);
      target.fillRect(cx - 1, cy + 7, 2, 3, fgColor);
      target.fillRect(cx - 4, cy + 9, 8, 2, fgColor);
      break;
    case IconKind::Cross:
      target.drawLine(cx - 5, cy - 5, cx + 5, cy + 5, fgColor);
      target.drawLine(cx - 5, cy - 4, cx + 4, cy + 5, fgColor);
      target.drawLine(cx - 4, cy - 5, cx + 5, cy + 4, fgColor);
      target.drawLine(cx + 5, cy - 5, cx - 5, cy + 5, fgColor);
      target.drawLine(cx + 4, cy - 5, cx - 5, cy + 4, fgColor);
      target.drawLine(cx + 5, cy - 4, cx - 4, cy + 5, fgColor);
      break;
    case IconKind::Back:
      target.fillTriangle(cx - 7, cy, cx - 1, cy - 5, cx - 1, cy + 5, fgColor);
      target.fillRect(cx - 1, cy - 2, 8, 4, fgColor);
      break;
    case IconKind::Sun:
      target.fillCircle(cx, cy, 4, fgColor);
      target.fillRect(cx - 1, cy - 8, 2, 3, fgColor);
      target.fillRect(cx - 1, cy + 6, 2, 3, fgColor);
      target.fillRect(cx - 8, cy - 1, 3, 2, fgColor);
      target.fillRect(cx + 6, cy - 1, 3, 2, fgColor);
      target.drawPixel(cx - 5, cy - 5, fgColor);
      target.drawPixel(cx + 5, cy - 5, fgColor);
      target.drawPixel(cx - 5, cy + 5, fgColor);
      target.drawPixel(cx + 5, cy + 5, fgColor);
      break;
  }
}

void drawSpriteButton(
    LGFX_Sprite& sprite,
    const char* label,
    IconKind icon,
    uint16_t fillColor,
    uint16_t shadowColor)
{
  if (sprite.getBuffer() == nullptr) {
    return;
  }
  const int w = sprite.width();
  const int h = sprite.height();
  // TFT_BLACK is transparency key in overlaySprite; do not use TFT_BLACK inside button body.
  sprite.fillSprite(TFT_BLACK);
  sprite.fillRoundRect(0, 3, w, h - 3, 12, shadowColor);
  sprite.fillRoundRect(0, 0, w, h - 4, 12, fillColor);
  sprite.drawRoundRect(0, 0, w, h - 4, 12, TFT_WHITE);
  sprite.fillRoundRect(8, 4, 14, 3, 1, TFT_WHITE);

  sprite.setFont(&fonts::efontTW_16_b);
  sprite.setTextSize(1);
  sprite.setTextDatum(middle_center);
  sprite.setTextColor(TFT_WHITE, fillColor);
  if (icon != IconKind::None) {
    drawVectorIcon(sprite, icon, 20, (h - 4) / 2, TFT_WHITE);
    sprite.drawString(label, w / 2 + 10, (h - 4) / 2);
  } else {
    sprite.drawString(label, w / 2, (h - 4) / 2);
  }
}

void updateJpgToggleSprite()
{
  drawSpriteButton(
      jpgToggleSprite,
      jpegBenchEnabled ? "畫質:高" : "原圖檔",
      IconKind::Camera,
      jpegBenchEnabled ? kColorGrape : kColorSoftGray,
      jpegBenchEnabled ? kColorGrapeDark : kColorSoftGrayDark);
}

void updateHudSprite()
{
  if (hudSprite.getBuffer() == nullptr) {
    return;
  }
  hudSprite.fillSprite(kColorSkyHeader);
  hudSprite.setFont(&fonts::efontTW_16_b);
  hudSprite.setTextSize(1);
  hudSprite.setTextDatum(middle_left);
  hudSprite.setTextColor(kColorCocoa, kColorSkyHeader);

  char line[64];
  if (!jpegBenchEnabled) {
    snprintf(line, sizeof(line), "原圖模式 | %.1f 張/秒", jpegStats.lastFps);
  } else if (jpegStats.hasSummary) {
    snprintf(line, sizeof(line), "畫質高 %.1fKB | %.1f張/秒",
        jpegStats.lastAvgKb,
        jpegStats.lastFps);
  } else {
    snprintf(line, sizeof(line), "小熊相機準備中...");
  }
  hudSprite.drawString(line, 10, kHudHeight / 2);
}

void prepareLiveSprites()
{
  hudSprite.setColorDepth(16);
  if (hudSprite.createSprite(kHudWidth, kHudHeight) == nullptr) {
    Serial.println("HUD sprite allocation failed.");
  }

  jpgToggleSprite.setColorDepth(16);
  if (jpgToggleSprite.createSprite(kLiveJpgBtn.w, kLiveJpgBtn.h) == nullptr) {
    Serial.println("JPG toggle sprite allocation failed.");
  }

  stopBtnSprite.setColorDepth(16);
  if (stopBtnSprite.createSprite(kLiveStopBtn.w, kLiveStopBtn.h) == nullptr) {
    Serial.println("Stop button sprite allocation failed.");
  }

  updateJpgToggleSprite();
  drawSpriteButton(stopBtnSprite, "返回主畫面", IconKind::Back, kColorCoral, kColorCoralDark);
  updateHudSprite();
}

void overlaySprite(camera_fb_t* frame, LGFX_Sprite& sprite, int dstX, int dstY, bool transparentBlack)
{
  if (sprite.getBuffer() == nullptr
      || dstX < 0 || dstY < 0
      || dstX + sprite.width() > frame->width
      || dstY + sprite.height() > frame->height) {
    return;
  }

  const auto* srcPixels = static_cast<const uint16_t*>(sprite.getBuffer());
  auto* dstPixels = reinterpret_cast<uint16_t*>(frame->buf);
  const int w = sprite.width();
  const int h = sprite.height();

  for (int y = 0; y < h; ++y) {
    auto* dstRow = dstPixels + (dstY + y) * frame->width + dstX;
    const auto* srcRow = srcPixels + y * w;
    if (!transparentBlack) {
      std::memcpy(dstRow, srcRow, static_cast<size_t>(w) * sizeof(uint16_t));
    } else {
      for (int x = 0; x < w; ++x) {
        if (srcRow[x] != TFT_BLACK) {
          dstRow[x] = srcRow[x];
        }
      }
    }
  }
}

void drawJellyButton(
    const Rect& rect,
    const char* label,
    IconKind icon,
    uint16_t fillColor,
    uint16_t shadowColor,
    uint16_t textColor = TFT_WHITE)
{
  M5.Display.fillRoundRect(rect.x, rect.y + 4, rect.w, rect.h - 2, 12, shadowColor);
  M5.Display.fillRoundRect(rect.x, rect.y, rect.w, rect.h - 4, 12, fillColor);
  M5.Display.drawRoundRect(rect.x, rect.y, rect.w, rect.h - 4, 12, TFT_WHITE);
  M5.Display.fillRoundRect(rect.x + 10, rect.y + 4, 16, 4, 2, TFT_WHITE);

  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(textColor, fillColor);

  const int midY = rect.y + (rect.h - 4) / 2;
  if (icon != IconKind::None) {
    const int iconX = (rect.w <= 105) ? (rect.x + 20) : (rect.x + 22);
    const int textOffset = (rect.w <= 105) ? 12 : 10;
    drawVectorIcon(M5.Display, icon, iconX, midY, textColor);
    M5.Display.drawString(label, rect.x + rect.w / 2 + textOffset, midY);
  } else {
    M5.Display.drawString(label, rect.x + rect.w / 2, midY);
  }
}

void drawMiniBear(
    int cx,
    int cy,
    intercom::IntercomSignaling::CallState callState,
    intercom::AudioPtt::State pttState)
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;

  // Fluffy ears + pink inner ears
  M5.Display.fillCircle(cx - 14, cy - 14, 7, kBearEar);
  M5.Display.fillCircle(cx + 14, cy - 14, 7, kBearEar);
  M5.Display.fillCircle(cx - 14, cy - 14, 4, kBearEarPink);
  M5.Display.fillCircle(cx + 14, cy - 14, 4, kBearEarPink);

  // Caramel face + cream snout + rosy cheeks
  M5.Display.fillCircle(cx, cy, 19, kBearFace);
  M5.Display.fillCircle(cx - 11, cy + 4, 4, kBearCheek);
  M5.Display.fillCircle(cx + 11, cy + 4, 4, kBearCheek);
  M5.Display.fillEllipse(cx, cy + 5, 8, 6, kBearSnout);
  M5.Display.fillEllipse(cx, cy + 2, 4, 2, kColorCocoa);

  // Eyes & mouth expression by live state
  if (callState == CallState::Ringing) {
    M5.Display.drawArc(cx - 7, cy - 3, 3, 4, 190, 350, kColorCocoa);
    M5.Display.drawArc(cx + 7, cy - 3, 3, 4, 190, 350, kColorCocoa);
    M5.Display.fillCircle(cx + 18, cy - 15, 3, kColorCoral);
  } else {
    M5.Display.fillCircle(cx - 7, cy - 4, 2, kColorCocoa);
    M5.Display.fillCircle(cx + 7, cy - 4, 2, kColorCocoa);
    M5.Display.drawPixel(cx - 8, cy - 5, TFT_WHITE);
    M5.Display.drawPixel(cx + 6, cy - 5, TFT_WHITE);
  }

  if (pttState == PttState::Recording || pttState == PttState::StreamTx) {
    M5.Display.fillCircle(cx, cy + 8, 3, kColorCherry);
    M5.Display.drawArc(cx + 22, cy - 2, 4, 5, 315, 45, kColorCherry);
    M5.Display.drawArc(cx + 22, cy - 2, 7, 8, 315, 45, kColorOrange);
  } else if (callState == CallState::Connected || callState == CallState::Ringing) {
    M5.Display.fillCircle(cx, cy + 7, 2, kColorCoral);
  } else if (callState == CallState::Calling) {
    M5.Display.fillCircle(cx, cy + 7, 2, kColorCocoa);
    M5.Display.fillCircle(cx, cy - 23, 2, kColorButter);
    M5.Display.fillCircle(cx + 6, cy - 24, 2, kColorButter);
  } else {
    M5.Display.drawArc(cx, cy + 5, 3, 4, 20, 160, kColorCocoa);
  }
}

const Rect& activePttRect()
{
  return (signaling.callState() == intercom::IntercomSignaling::CallState::Connected)
      ? kConnPttBtn
      : kIdlePttBtn;
}

void drawPttButton()
{
  using PttState = intercom::AudioPtt::State;
  const bool inCall =
      (signaling.callState() == intercom::IntercomSignaling::CallState::Connected);
  const Rect& rect = activePttRect();
  const PttState st = audioPtt.state();
  if (st == PttState::Recording) {
    char label[24];
    snprintf(label, sizeof(label), "說話 %.1f秒", audioPtt.recordedSeconds());
    drawJellyButton(rect, label, IconKind::Mic, kColorCherry, kColorCherryDark);
  } else if (st == PttState::StreamTx) {
    drawJellyButton(rect, inCall ? "正在說話" : "即時通話中！",
        IconKind::Mic, kColorCherry, kColorCherryDark);
  } else if (st == PttState::Playing) {
    drawJellyButton(rect, "播放中...", IconKind::Mic, kColorSkyCyan, kColorSkyCyanDark);
  } else if (st == PttState::StreamRx) {
    drawJellyButton(rect, inCall ? "對方說話" : "對方說話中",
        IconKind::Mic, kColorSkyCyan, kColorSkyCyanDark);
  } else if (pttBufReady) {
    drawJellyButton(rect, "按住說話", IconKind::Mic, kColorOrange, kColorOrangeDark);
  } else {
    drawJellyButton(rect, "喇叭沒好", IconKind::Mic, kColorSoftGray, kColorSoftGrayDark);
  }
}

void drawConnCamButton()
{
  if (signaling.callState() != intercom::IntercomSignaling::CallState::Connected) {
    return;
  }
  if (!userCamEnabled) {
    drawJellyButton(kConnCamBtn, "鏡頭關", IconKind::None, kColorSoftGray, kColorSoftGrayDark);
  } else if (signalMonitor.weakPaused || signaling.peerWeakPause()) {
    drawJellyButton(kConnCamBtn, "弱訊停", IconKind::None, kColorButter, kColorButterDark, kColorCocoa);
  } else {
    drawJellyButton(kConnCamBtn, "鏡頭開", IconKind::None, kColorGrape, kColorGrapeDark);
  }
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

void drawSignalBars(
    LovyanGFX& target,
    int x,
    int y,
    int bars,
    uint16_t activeColor,
    uint16_t dimColor)
{
  constexpr int kHeights[4] = {3, 5, 8, 10};
  for (int i = 0; i < 4; ++i) {
    const int bx = x + i * 4;
    const int bh = kHeights[i];
    const int by = y + (10 - bh);
    target.fillRect(bx, by, 2, bh, (i < bars) ? activeColor : dimColor);
  }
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

void drawMiniBatteryIcon(
    LovyanGFX& target,
    int x,
    int y,
    int pct,
    bool charging,
    uint16_t outlineColor,
    uint16_t bgColor)
{
  // Outer 14x10 battery shell + 2x4 positive nub
  target.drawRect(x, y, 14, 10, outlineColor);
  target.fillRect(x + 1, y + 1, 12, 8, bgColor);
  target.fillRect(x + 14, y + 3, 2, 4, outlineColor);

  int fillW = (pct >= 0) ? ((pct * 10 + 50) / 100) : 0;
  if (pct > 0 && fillW < 1) {
    fillW = 1;
  } else if (fillW > 10) {
    fillW = 10;
  }
  const uint16_t fillColor = charging ? kColorMint : ((pct >= 0 && pct <= 20) ? kColorCoral : kColorMintDark);
  if (fillW > 0) {
    target.fillRect(x + 2, y + 2, fillW, 6, fillColor);
  }
  if (charging) {
    // Cute lightning accent inside center
    target.fillTriangle(x + 8, y + 1, x + 5, y + 5, x + 8, y + 5, kColorButter);
    target.fillTriangle(x + 6, y + 9, x + 9, y + 5, x + 6, y + 5, kColorButter);
  }
}

void drawHeaderBar(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
    M5.Display.fillRect(0, 30, 320, 6, kColorCreamBg);
  }

  // Cute sky-blue header with fluffy white clouds & 3 status pills
  M5.Display.fillRect(0, 0, 320, 30, kColorSkyHeader);
  M5.Display.fillCircle(28, 27, 7, TFT_WHITE);
  M5.Display.fillCircle(38, 28, 5, TFT_WHITE);
  M5.Display.fillCircle(276, 28, 5, TFT_WHITE);

  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);

  // Pill 1 (x=6..152): Net mode + IP
  M5.Display.fillRoundRect(6, 4, 146, 22, 11, TFT_WHITE);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(kColorCocoa, TFT_WHITE);
  const String ipStr = signaling.ipAddress();
  const String headerLeft = (ipStr.length() <= 12)
      ? (String(signaling.netModeText()) + " " + ipStr)
      : ipStr;
  M5.Display.drawString(headerLeft, 79, 15);

  // Pill 2 (x=156..234): Peer link status + RSSI bars
  const bool linked = signaling.peerConnected();
  if (linked && signalMonitor.valid) {
    const uint16_t peerPill =
        (signalMonitor.bars <= 1 || signalMonitor.weakPaused) ? kColorOrange : kColorMint;
    const uint16_t dimBar =
        (signalMonitor.bars <= 1 || signalMonitor.weakPaused) ? kColorOrangeDark : kColorMintDark;
    M5.Display.fillRoundRect(156, 4, 78, 22, 11, peerPill);
    drawSignalBars(M5.Display, 162, 10, signalMonitor.bars, TFT_WHITE, dimBar);
    char dbmBuf[12];
    snprintf(dbmBuf, sizeof(dbmBuf), "%ddB", signalMonitor.displayedDbm);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(TFT_WHITE, peerPill);
    M5.Display.drawString(dbmBuf, 204, 15);
  } else {
    const uint16_t peerPill = linked ? kColorMint : kColorButter;
    const uint16_t peerText = linked ? TFT_WHITE : kColorCocoa;
    M5.Display.fillRoundRect(156, 4, 78, 22, 11, peerPill);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(peerText, peerPill);
    M5.Display.drawString(signaling.peerLabel(), 195, 15);
  }

  // Pill 3 (x=238..314): CoreS3 AXP2101 battery / USB status
  uint16_t batBg = TFT_WHITE;
  uint16_t batFg = kColorCocoa;
  if (batteryState.usbOnly) {
    batBg = 0xEFFD;
    batFg = kColorBabyBlueDark;
  } else if (batteryState.charging) {
    batBg = 0xE7FA;
    batFg = kColorMintDark;
  } else if (batteryState.displayedPct >= 0 && batteryState.displayedPct <= 20) {
    batBg = 0xFEEF;
    batFg = kColorCoralDark;
  }
  M5.Display.fillRoundRect(238, 4, 76, 22, 11, batBg);
  M5.Display.drawRoundRect(238, 4, 76, 22, 11, TFT_WHITE);

  if (batteryState.usbOnly) {
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(batFg, batBg);
    M5.Display.drawString("USB插電", 276, 15);
  } else if (batteryState.displayedPct >= 0) {
    drawMiniBatteryIcon(M5.Display, 244, 10, batteryState.displayedPct, batteryState.charging, batFg, batBg);
    char pctBuf[12];
    snprintf(pctBuf, sizeof(pctBuf), "%d%%", batteryState.displayedPct);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(batFg, batBg);
    M5.Display.drawString(pctBuf, 286, 15);
  } else {
    M5.Display.setTextDatum(middle_center);
    M5.Display.setTextColor(kColorCocoaSoft, batBg);
    M5.Display.drawString("--%", 276, 15);
  }

  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawConnectedHud()
{
  using PttState = intercom::AudioPtt::State;
  if (hudSprite.getBuffer() == nullptr) {
    return;
  }

  hudSprite.fillSprite(kColorSkyHeader);
  hudSprite.setFont(&fonts::efontTW_16_b);
  hudSprite.setTextSize(1);
  hudSprite.setTextDatum(middle_center);

  // Pill 1 (x=4..98): Live talk / pure-voice / weak-signal status
  const PttState ptt = audioPtt.state();
  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  const char* stateLabel = "視訊通話";
  uint16_t stateBg = kColorMint;
  if (ptt == PttState::StreamTx) {
    stateLabel = "你說話中";
    stateBg = kColorCherry;
  } else if (ptt == PttState::StreamRx) {
    stateLabel = "對方說話";
    stateBg = kColorSkyCyan;
  } else if (anyWeak) {
    stateLabel = "弱訊純音";
    stateBg = kColorOrange;
  } else if (!videoStreamer.active() && !signaling.peerCamOn()) {
    stateLabel = "純語音中";
    stateBg = kColorBabyBlue;
  }
  hudSprite.fillRoundRect(4, 2, 94, 20, 10, stateBg);
  hudSprite.setTextColor(TFT_WHITE, stateBg);
  hudSprite.drawString(stateLabel, 51, 12);

  // Pill 2 (x=102..236): Wi-Fi signal bars + dBm + RX status/FPS
  hudSprite.fillRoundRect(102, 2, 134, 20, 10, TFT_WHITE);
  const int drawBars = signalMonitor.valid ? signalMonitor.bars : 0;
  drawSignalBars(hudSprite, 108, 7, drawBars, signalBarColor(drawBars), 0xDEFB);

  char midBuf[28];
  if (signalMonitor.valid) {
    if (anyWeak) {
      snprintf(midBuf, sizeof(midBuf), "%ddB 弱訊", signalMonitor.displayedDbm);
    } else if (!signaling.peerCamOn()) {
      snprintf(midBuf, sizeof(midBuf), "%ddB 對方關", signalMonitor.displayedDbm);
    } else if (videoReceiver.hasFrame()) {
      snprintf(midBuf, sizeof(midBuf), "%ddB %.1f張",
          signalMonitor.displayedDbm, videoReceiver.lastFps());
    } else {
      snprintf(midBuf, sizeof(midBuf), "%ddB 等圖", signalMonitor.displayedDbm);
    }
  } else {
    snprintf(midBuf, sizeof(midBuf), "搜尋訊號...");
  }
  hudSprite.setTextColor(kColorCocoa, TFT_WHITE);
  hudSprite.drawString(midBuf, 179, 12);

  // Pill 3 (x=240..316): Battery / USB status
  uint16_t batBg = TFT_WHITE;
  uint16_t batFg = kColorCocoa;
  if (batteryState.usbOnly) {
    batBg = 0xEFFD;
    batFg = kColorBabyBlueDark;
  } else if (batteryState.charging) {
    batBg = 0xE7FA;
    batFg = kColorMintDark;
  } else if (batteryState.displayedPct >= 0 && batteryState.displayedPct <= 20) {
    batBg = 0xFEEF;
    batFg = kColorCoralDark;
  }
  hudSprite.fillRoundRect(240, 2, 76, 20, 10, batBg);
  hudSprite.drawRoundRect(240, 2, 76, 20, 10, TFT_WHITE);
  if (batteryState.usbOnly) {
    hudSprite.setTextColor(batFg, batBg);
    hudSprite.drawString("USB插電", 278, 12);
  } else if (batteryState.displayedPct >= 0) {
    drawMiniBatteryIcon(hudSprite, 246, 7, batteryState.displayedPct, batteryState.charging, batFg, batBg);
    char pctBuf[12];
    snprintf(pctBuf, sizeof(pctBuf), "%d%%", batteryState.displayedPct);
    hudSprite.setTextColor(batFg, batBg);
    hudSprite.drawString(pctBuf, 288, 12);
  } else {
    hudSprite.setTextColor(kColorCocoaSoft, batBg);
    hudSprite.drawString("--%", 278, 12);
  }

  hudSprite.pushSprite(0, 0);
}

void drawConnectedVideoPlaceholder()
{
  const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
  const bool peerOff = !signaling.peerCamOn();
  const uint16_t borderCol = anyWeak ? kColorOrange : (peerOff ? kColorButterDark : kColorBabyBlue);

  M5.Display.fillRect(
      kConnVideoRect.x, kConnVideoRect.y, kConnVideoRect.w, kConnVideoRect.h, kColorCreamBg);
  M5.Display.fillRoundRect(16, 34, 288, 156, 14, TFT_WHITE);
  M5.Display.drawRoundRect(16, 34, 288, 156, 14, borderCol);
  drawMiniBear(160, 88, intercom::IntercomSignaling::CallState::Connected, audioPtt.state());

  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  if (anyWeak) {
    M5.Display.setTextColor(kColorOrangeDark, TFT_WHITE);
    M5.Display.drawString("訊號偏弱，暫停畫面保通話", 160, 136);
    M5.Display.setTextColor(kColorCocoaSoft, TFT_WHITE);
    M5.Display.drawString("變穩就會自動恢復喔！", 160, 160);
  } else if (peerOff) {
    M5.Display.setTextColor(kColorCocoa, TFT_WHITE);
    M5.Display.drawString("對方已關閉鏡頭", 160, 136);
    M5.Display.setTextColor(kColorCocoaSoft, TFT_WHITE);
    M5.Display.drawString("現在是省電純語音通話喔！", 160, 160);
  } else {
    M5.Display.setTextColor(kColorCocoaSoft, TFT_WHITE);
    M5.Display.drawString("等待 Tab5 鏡頭畫面...", 160, 148);
  }
}

void drawConnectedScreen()
{
  drawConnectedHud();

  M5.Display.startWrite();
  if (!connVideoEverDrawn) {
    drawConnectedVideoPlaceholder();
  }
  M5.Display.fillRect(0, 200, 320, 40, kColorCreamBg);
  drawPttButton();
  drawConnCamButton();
  drawJellyButton(kConnHangupBtn, "掛電話", IconKind::None, kColorCoral, kColorCoralDark);
  M5.Display.endWrite();
}

void drawStatusMetricLine(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
  }
  M5.Display.fillRect(76, 85, 224, 18, TFT_WHITE);
  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(top_left);
  M5.Display.setTextColor(kColorCocoaSoft, TFT_WHITE);
  M5.Display.drawString(
      lastMetricLine.length() > 0 ? lastMetricLine : hwSummaryLine,
      76, 86);
  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawConnectedTalkStateUpdate()
{
  if (signaling.callState() == intercom::IntercomSignaling::CallState::Connected) {
    drawConnectedHud();
    M5.Display.startWrite();
    drawPttButton();
    M5.Display.endWrite();
    return;
  }
  M5.Display.startWrite();
  M5.Display.fillRect(16, 40, 60, 64, TFT_WHITE);
  drawMiniBear(44, 72, signaling.callState(), audioPtt.state());
  drawStatusMetricLine(false);
  drawPttButton();
  M5.Display.endWrite();
}

void drawMainScreen()
{
  using CallState = intercom::IntercomSignaling::CallState;
  const CallState callState = signaling.callState();
  if (callState == CallState::Connected) {
    drawConnectedScreen();
    return;
  }

  M5.Display.startWrite();
  M5.Display.fillScreen(kColorCreamBg);

  drawHeaderBar(false);

  // Status card with soft shadow & Bear mascot
  const uint16_t accentColor = callStateAccent(callState);
  M5.Display.fillRoundRect(12, 39, 300, 72, 14, kColorCardShadow);
  M5.Display.fillRoundRect(10, 36, 300, 72, 14, TFT_WHITE);
  M5.Display.drawRoundRect(10, 36, 300, 72, 14, accentColor);
  M5.Display.drawRoundRect(11, 37, 298, 70, 13, accentColor);

  drawMiniBear(44, 72, callState, audioPtt.state());

  M5.Display.setTextDatum(top_left);
  M5.Display.setTextColor(accentColor, TFT_WHITE);
  M5.Display.drawString(signaling.callStateText(), 76, 43);

  M5.Display.setTextColor(kColorCocoa, TFT_WHITE);
  M5.Display.drawString(signaling.lastEvent(), 76, 65);

  drawStatusMetricLine(false);

  // Squishy Jelly Context Buttons
  switch (callState) {
    case CallState::Idle:
      drawJellyButton(kIdleCallBtn, "打電話", IconKind::Phone, kColorMint, kColorMintDark);
      drawPttButton();
      drawJellyButton(kIdleNetBtn,
          signaling.netMode() == intercom::IntercomSignaling::NetMode::SoftAp
              ? "直連" : "家網",
          IconKind::Signal,
          kColorBabyBlue, kColorBabyBlueDark);
      drawJellyButton(kIdleCamBtn, "鏡頭", IconKind::Camera, kColorGrape, kColorGrapeDark);
      drawJellyButton(kIdleSetBtn, "設定", IconKind::Sun, kColorButter, kColorButterDark, kColorCocoa);
      break;
    case CallState::Calling:
      drawJellyButton(kCallingCancelBtn, "取消呼叫", IconKind::Cross, kColorCoral, kColorCoralDark);
      break;
    case CallState::Ringing:
      drawJellyButton(kRingAcceptBtn, "接聽！", IconKind::Phone, kColorMint, kColorMintDark);
      drawJellyButton(kRingRejectBtn, "不接", IconKind::Cross, kColorCoral, kColorCoralDark);
      break;
    case CallState::Connected:
      drawPttButton();
      drawJellyButton(kConnHangupBtn, "掛電話", IconKind::Cross, kColorCoral, kColorCoralDark);
      break;
  }

  M5.Display.endWrite();
}

void drawSettingsHint(bool standalone)
{
  if (standalone) {
    M5.Display.startWrite();
  }
  M5.Display.fillRect(20, 142, 280, 22, TFT_WHITE);
  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_center);
  const bool isSaved = (!brightnessDirty) || settingsSavedBanner;
  M5.Display.setTextColor(isSaved ? kColorMintDark : kColorCocoaSoft, TFT_WHITE);
  M5.Display.drawString(
      isSaved ? "設定已自動記住囉！" : "調好放手就會自動記住喔！",
      160, 153);
  if (standalone) {
    M5.Display.endWrite();
  }
}

void drawSettingsDynamic()
{
  M5.Display.startWrite();
  M5.Display.fillRect(18, 42, 280, 122, TFT_WHITE);

  drawVectorIcon(M5.Display, IconKind::Sun, 92, 54, kColorOrange);
  char label[28];
  snprintf(label, sizeof(label), "螢幕亮度：%u%%",
      static_cast<unsigned>(kBrightnessPercents[brightnessIdx]));
  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_left);
  M5.Display.setTextColor(kColorCocoa, TFT_WHITE);
  M5.Display.drawString(label, 110, 54);

  // 8-segment interactive brightness bar
  M5.Display.fillRoundRect(kSetBarRect.x - 4, kSetBarRect.y - 3,
      kSetBarRect.w + 8, kSetBarRect.h + 6, 8, kColorCreamBg);
  const int segSlotW = kSetBarRect.w / 8;
  for (size_t i = 0; i < 8; ++i) {
    const int sx = kSetBarRect.x + static_cast<int>(i) * segSlotW + 2;
    const int sw = segSlotW - 4;
    const int sy = kSetBarRect.y + 2;
    const int sh = kSetBarRect.h - 4;
    const bool active = (i <= brightnessIdx);
    const uint16_t fill = active ? ((i >= 5) ? kColorOrange : kColorButter) : 0xF79E;
    const uint16_t shadow = active ? ((i >= 5) ? kColorOrangeDark : kColorButterDark) : kColorCardShadow;
    M5.Display.fillRoundRect(sx, sy + 2, sw, sh, 6, shadow);
    M5.Display.fillRoundRect(sx, sy, sw, sh - 2, 6, fill);
  }

  // Default call camera toggle (NVS persisted; factory default OFF for pure voice / max range)
  drawJellyButton(
      kSetDefCamBtn,
      defaultCallCamEnabled ? "通話預設鏡頭：開 (視訊)" : "通話預設鏡頭：關 (純語音)",
      IconKind::Camera,
      defaultCallCamEnabled ? kColorGrape : kColorSoftGray,
      defaultCallCamEnabled ? kColorGrapeDark : kColorSoftGrayDark,
      TFT_WHITE);

  drawSettingsHint(false);
  M5.Display.endWrite();
}

void drawSettingsScreen()
{
  M5.Display.startWrite();
  M5.Display.fillScreen(kColorCreamBg);

  M5.Display.fillRect(0, 0, 320, 30, kColorSkyHeader);
  drawVectorIcon(M5.Display, IconKind::Sun, 92, 15, kColorButter);
  M5.Display.setFont(&fonts::efontTW_16_b);
  M5.Display.setTextSize(1);
  M5.Display.setTextDatum(middle_left);
  M5.Display.setTextColor(TFT_WHITE, kColorSkyHeader);
  M5.Display.drawString("功能設定", 110, 15);

  M5.Display.fillRoundRect(12, 39, 296, 132, 14, kColorCardShadow);
  M5.Display.fillRoundRect(10, 36, 296, 132, 14, TFT_WHITE);
  M5.Display.drawRoundRect(10, 36, 296, 132, 14, kColorButterDark);

  drawJellyButton(kSetDimBtn, "變暗 -", IconKind::None, kColorBabyBlue, kColorBabyBlueDark);
  drawJellyButton(kSetBackBtn, "完成", IconKind::None, kColorMint, kColorMintDark);
  drawJellyButton(kSetBrightBtn, "變亮 +", IconKind::None, kColorOrange, kColorOrangeDark);
  M5.Display.endWrite();

  drawSettingsDynamic();
}

void enterSettingsScreen(uint32_t nowMs)
{
  screenMode = ScreenMode::Settings;
  settingsSavedBanner = !brightnessDirty;
  touchGuardUntilMs = nowMs + kScreenTouchGuardMs;
  drawSettingsScreen();
}

void exitSettingsScreen(uint32_t nowMs)
{
  saveBrightnessIfDirty();
  screenMode = ScreenMode::Main;
  touchGuardUntilMs = nowMs + kScreenTouchGuardMs;
  drawMainScreen();
}

void syncLedBar()
{
  using PttState = intercom::AudioPtt::State;
  using CallState = intercom::IntercomSignaling::CallState;
  using Pattern = intercom::LedBar::Pattern;

  const PttState pttState = audioPtt.state();
  if (pttState == PttState::Recording || pttState == PttState::StreamTx) {
    ledBar.setPattern(Pattern::Talking);
    return;
  }
  if (pttState == PttState::Playing || pttState == PttState::StreamRx) {
    ledBar.setPattern(Pattern::Playing);
    return;
  }

  switch (signaling.callState()) {
    case CallState::Calling:
      ledBar.setPattern(Pattern::Calling);
      break;
    case CallState::Ringing:
      ledBar.setPattern(Pattern::Ringing);
      break;
    case CallState::Connected:
      ledBar.setPattern(Pattern::Connected);
      break;
    case CallState::Idle:
      ledBar.setPattern(Pattern::Off);
      break;
  }
}

bool startPreview()
{
  if (audioPtt.state() != intercom::AudioPtt::State::Idle) {
    return false;
  }
  if (!psramReady) {
    lastMetricLine = "找不到大記憶體喔";
    drawMainScreen();
    return false;
  }

  const esp_err_t err = esp_camera_init(&cameraConfig);
  if (err != ESP_OK) {
    cameraReady = false;
    lastMetricLine = String("鏡頭沒開好 0x") + String(err, HEX);
    Serial.printf("Camera init failed: 0x%x\n", err);
    drawMainScreen();
    return false;
  }

  cameraReady = true;
  jpegBenchEnabled = true;
  screenMode = ScreenMode::LiveCamera;
  jpegStats.hasSummary = false;
  jpegStats.resetWindow(millis());
  touchGuardUntilMs = millis() + kScreenTouchGuardMs;
  updateJpgToggleSprite();
  updateHudSprite();
  Serial.println("Camera + JPEG benchmark started.");
  return true;
}

void stopPreview()
{
  if (cameraReady) {
    const esp_err_t err = esp_camera_deinit();
    if (err != ESP_OK) {
      Serial.printf("Camera deinit failed: 0x%x\n", err);
    }
    cameraReady = false;
  }
  screenMode = ScreenMode::Main;
  touchGuardUntilMs = millis() + kScreenTouchGuardMs;
  if (jpegStats.hasSummary) {
    char buf[64];
    snprintf(buf, sizeof(buf), "剛才相機 %.1fKB %.1f張/秒",
        jpegStats.lastAvgKb,
        jpegStats.lastFps);
    lastMetricLine = buf;
  }
  drawMainScreen();
}

void runJpegBenchForFrame(camera_fb_t* frame)
{
  uint8_t* jpgBuf = nullptr;
  size_t jpgLen = 0;
  const uint32_t t0 = micros();
  const bool ok = frame2jpg(frame, intercom::kJpegQuality, &jpgBuf, &jpgLen);
  const uint32_t encUs = micros() - t0;

  const bool valid = ok && isValidJpegBuffer(jpgBuf, jpgLen);
  if (valid) {
    ++jpegStats.validInWindow;
    jpegStats.encUsSum += encUs;
    jpegStats.bytesSum += jpgLen;
  } else {
    ++jpegStats.failInWindow;
  }

  if (jpgBuf != nullptr) {
    free(jpgBuf);
  }
}

void flushBenchWindowIfDue(uint32_t nowMs)
{
  const uint32_t elapsedMs = nowMs - jpegStats.windowStartMs;
  if (elapsedMs < 1000) {
    return;
  }

  jpegStats.lastFps = (static_cast<float>(jpegStats.framesInWindow) * 1000.0f)
      / static_cast<float>(elapsedMs);
  if (jpegBenchEnabled && jpegStats.validInWindow > 0) {
    jpegStats.lastAvgMs = (static_cast<float>(jpegStats.encUsSum) / 1000.0f)
        / static_cast<float>(jpegStats.validInWindow);
    jpegStats.lastAvgKb = (static_cast<float>(jpegStats.bytesSum) / 1024.0f)
        / static_cast<float>(jpegStats.validInWindow);
    jpegStats.hasSummary = true;
  }

  updateHudSprite();
  Serial.printf("[CAM] mode=%s fps=%.1f avg_kb=%.1f avg_ms=%.1f valid=%u fail=%u heap=%u psram=%u\n",
      jpegBenchEnabled ? "JPG" : "RAW",
      jpegStats.lastFps,
      jpegStats.lastAvgKb,
      jpegStats.lastAvgMs,
      static_cast<unsigned>(jpegStats.validInWindow),
      static_cast<unsigned>(jpegStats.failInWindow),
      static_cast<unsigned>(ESP.getFreeHeap()),
      static_cast<unsigned>(ESP.getFreePsram()));

  jpegStats.resetWindow(nowMs);
}

void renderCameraFrame()
{
  camera_fb_t* frame = esp_camera_fb_get();
  if (frame == nullptr) {
    Serial.println("Camera frame capture failed.");
    M5.delay(20);
    return;
  }

  if (jpegBenchEnabled) {
    runJpegBenchForFrame(frame);
  }
  ++jpegStats.framesInWindow;
  flushBenchWindowIfDue(millis());

  overlaySprite(frame, hudSprite, 0, 0, false);
  overlaySprite(frame, jpgToggleSprite, kLiveJpgBtn.x, kLiveJpgBtn.y, true);
  overlaySprite(frame, stopBtnSprite, kLiveStopBtn.x, kLiveStopBtn.y, true);

  M5.Display.pushImage(0, 0, frame->width, frame->height,
      reinterpret_cast<uint16_t*>(frame->buf));
  esp_camera_fb_return(frame);
}

void beginPttRecording()
{
  if (audioPtt.startRecording()) {
    lastPttUiMs = millis();
    lastMetricLine = "錄音中...放開就會播";
    drawMainScreen();
  } else {
    lastMetricLine = "麥克風沒開好喔";
    drawMainScreen();
  }
}

void beginConnectedVoiceTx()
{
  if (audioPtt.startStreamTx()) {
    lastPttUiMs = millis();
    lastMetricLine = "正在把聲音傳給對方...";
    drawConnectedTalkStateUpdate();
  } else {
    lastMetricLine = "麥克風沒開好喔";
    drawConnectedTalkStateUpdate();
  }
}

void syncEffectiveVideoTx(uint32_t nowMs, bool refreshUi)
{
  using PttState = intercom::AudioPtt::State;
  const bool localWeak = signalMonitor.weakPaused;
  const bool peerWeak = signaling.peerWeakPause();
  const bool wantTx = userCamEnabled && !localWeak && !peerWeak;
  const bool wasTx = videoStreamer.active();

  if (!wantTx && wasTx) {
    videoStreamer.stop();
    lastVidTxFps = 0.0f;
  } else if (wantTx
      && !wasTx
      && psramReady
      && audioPtt.state() == PttState::Idle
      && (lastCamStartAttemptMs == 0 || (nowMs - lastCamStartAttemptMs) >= kCamRetryCooldownMs)) {
    lastCamStartAttemptMs = nowMs;
    videoStreamer.start(signaling.peerIpAddress(), cameraConfig);
  }

  const bool nowTx = videoStreamer.active();
  if (!videoStateSyncedOnce || nowTx != lastSentCamOn || localWeak != lastSentWeakPause) {
    if (signaling.sendVideoState(nowTx, localWeak)) {
      videoStateSyncedOnce = true;
      lastSentCamOn = nowTx;
      lastSentWeakPause = localWeak;
    }
  }

  if (refreshUi
      && (nowTx != wasTx)
      && screenMode == ScreenMode::Main
      && audioPtt.state() != PttState::StreamTx) {
    drawConnectedHud();
    M5.Display.startWrite();
    drawConnCamButton();
    M5.Display.endWrite();
  }
}

void handleIdleTouch(const m5::touch_detail_t& touch)
{
  if (hitRect(kIdleCallBtn, touch.x, touch.y)) {
    Serial.println("[UI] Call pressed");
    signaling.startCall();
    drawMainScreen();
  } else if (hitRect(kIdlePttBtn, touch.x, touch.y)) {
    beginPttRecording();
  } else if (hitRect(kIdleNetBtn, touch.x, touch.y)) {
    signaling.toggleNetMode();
    drawMainScreen();
  } else if (hitRect(kIdleCamBtn, touch.x, touch.y)) {
    startPreview();
  } else if (hitRect(kIdleSetBtn, touch.x, touch.y)) {
    Serial.println("[UI] Settings pressed");
    enterSettingsScreen(millis());
  }
}

void handleSettingsLoop(bool hasTouch, const m5::touch_detail_t& touch, uint32_t nowMs)
{
  if (hasTouch && touch.wasPressed()
      && static_cast<int32_t>(nowMs - touchGuardUntilMs) >= 0) {
    if (hitRect(kSetBackBtn, touch.x, touch.y)) {
      Serial.println("[UI] Settings Done pressed");
      exitSettingsScreen(nowMs);
      return;
    }
    if (hitRect(kSetDefCamBtn, touch.x, touch.y)) {
      defaultCallCamEnabled = !defaultCallCamEnabled;
      saveDefaultCallCamToNvs();
      Serial.printf("[UI] Settings DefaultCam=%d\n", defaultCallCamEnabled ? 1 : 0);
      drawSettingsDynamic();
      touchGuardUntilMs = nowMs + 250;
      return;
    }
    if (hitRect(kSetDimBtn, touch.x, touch.y)) {
      if (brightnessIdx > 0) {
        applyBrightnessIndex(brightnessIdx - 1, nowMs);
        drawSettingsDynamic();
      }
      touchGuardUntilMs = nowMs + 150;
      return;
    }
    if (hitRect(kSetBrightBtn, touch.x, touch.y)) {
      if (brightnessIdx + 1 < sizeof(kBrightnessLevels)) {
        applyBrightnessIndex(brightnessIdx + 1, nowMs);
        drawSettingsDynamic();
      }
      touchGuardUntilMs = nowMs + 150;
      return;
    }
    if (hitRect(kSetBarRect, touch.x, touch.y)) {
      int idx = ((touch.x - kSetBarRect.x) * 8) / kSetBarRect.w;
      if (idx < 0) {
        idx = 0;
      } else if (idx > 7) {
        idx = 7;
      }
      if (static_cast<size_t>(idx) != brightnessIdx) {
        applyBrightnessIndex(static_cast<size_t>(idx), nowMs);
        drawSettingsDynamic();
      }
      touchGuardUntilMs = nowMs + 150;
      return;
    }
  }

  if (brightnessDirty
      && (nowMs - lastBrightnessChangeMs >= kBrightnessSaveDebounceMs)
      && saveBrightnessIfDirty()) {
    drawSettingsHint(true);
  }
}

void handleMainLoop(bool hasTouch, const m5::touch_detail_t& touch)
{
  using PttState = intercom::AudioPtt::State;
  using CallState = intercom::IntercomSignaling::CallState;

  const PttState pttState = audioPtt.state();
  const CallState callState = signaling.callState();

  if (pttState == PttState::StreamTx) {
    const bool stillHolding = hasTouch && touch.isPressed() && hitRect(kConnPttBtn, touch.x, touch.y);
    if (!stillHolding || callState != CallState::Connected) {
      audioPtt.stopStreamTx();
      if (callState == CallState::Connected) {
        lastMetricLine = "即時影音連線中！";
        drawConnectedTalkStateUpdate();
      }
    }
    return;
  }

  if (pttState == PttState::Recording) {
    const Rect& pttRect = activePttRect();
    const bool stillHolding = hasTouch && touch.isPressed() && hitRect(pttRect, touch.x, touch.y);
    const bool hasRoom = audioPtt.recordStep();
    const uint32_t nowMs = millis();

    if (nowMs - lastPttUiMs >= kPttHudRefreshMs) {
      lastPttUiMs = nowMs;
      drawPttButton();
    }

    if (!stillHolding || !hasRoom) {
      audioPtt.finishRecordingAndPlay(lastMetricLine);
      drawMainScreen();
    }
    return;
  }

  if (pttState == PttState::Playing && audioPtt.pollPlaybackFinished()) {
    delay(10);
    ledBar.invalidate();
    const auto& summary = audioPtt.lastSummary();
    if (summary.valid) {
      char buf[64];
      snprintf(buf, sizeof(buf), "剛才錄 %.1f秒 音量:%d",
          summary.durationSec, static_cast<int>(summary.peakAbs));
      lastMetricLine = buf;
    } else {
      lastMetricLine = "聲音播放完畢囉！";
    }
    drawMainScreen();
    return;
  }

  if (!hasTouch || !touch.wasPressed()
      || pttState == PttState::Recording
      || pttState == PttState::StreamTx
      || pttState == PttState::Playing
      || static_cast<int32_t>(millis() - touchGuardUntilMs) < 0) {
    return;
  }

  switch (callState) {
    case CallState::Idle:
      handleIdleTouch(touch);
      break;
    case CallState::Calling:
      if (hitRect(kCallingCancelBtn, touch.x, touch.y)) {
        signaling.hangup();
        drawMainScreen();
      }
      break;
    case CallState::Ringing:
      if (hitRect(kRingAcceptBtn, touch.x, touch.y)) {
        signaling.acceptCall();
      } else if (hitRect(kRingRejectBtn, touch.x, touch.y)) {
        signaling.rejectCall();
        drawMainScreen();
      }
      break;
    case CallState::Connected:
      if (hitRect(kConnPttBtn, touch.x, touch.y)) {
        beginConnectedVoiceTx();
      } else if (hitRect(kConnCamBtn, touch.x, touch.y)) {
        userCamEnabled = !userCamEnabled;
        Serial.printf("[UI] CoreS3 CamBtn userCam=%d\n", userCamEnabled ? 1 : 0);
        const uint32_t clickMs = millis();
        syncEffectiveVideoTx(clickMs, false);
        drawConnectedHud();
        M5.Display.startWrite();
        drawConnCamButton();
        M5.Display.endWrite();
        touchGuardUntilMs = clickMs + 250;
      } else if (hitRect(kConnHangupBtn, touch.x, touch.y)) {
        signaling.hangup();
      }
      break;
  }
}

void handleLiveCameraLoop(bool hasTouch, const m5::touch_detail_t& touch)
{
  if (hasTouch && touch.wasPressed()
      && static_cast<int32_t>(millis() - touchGuardUntilMs) >= 0) {
    if (hitRect(kLiveStopBtn, touch.x, touch.y)) {
      stopPreview();
      return;
    }
    if (hitRect(kLiveJpgBtn, touch.x, touch.y)) {
      jpegBenchEnabled = !jpegBenchEnabled;
      jpegStats.hasSummary = false;
      jpegStats.resetWindow(millis());
      updateJpgToggleSprite();
      updateHudSprite();
    }
  }

  renderCameraFrame();
}

} // namespace

void setup()
{
  Serial.begin(115200);
  auto cfg = M5.config();
  M5.begin(cfg);
  loadBrightnessFromNvs();
  batteryState.update(millis(), true);

  cameraConfig = intercom::buildCameraConfig();
  prepareLiveSprites();

  psramReady = psramFound() && ESP.getPsramSize() > 0;
  const bool micEnabled = M5.Mic.isEnabled();
  const bool speakerEnabled = M5.Speaker.isEnabled();
  audioReady = micEnabled && speakerEnabled;
  pttBufReady = audioPtt.init(micEnabled, speakerEnabled);
  const bool vidRxBufOk = videoReceiver.init();
  ledReady = ledBar.init();

  char hwBuf[72];
  snprintf(hwBuf, sizeof(hwBuf), "系統:%s 聲音:%s 燈條:%s",
      psramReady ? "好" : "缺",
      (audioReady && pttBufReady) ? "好" : "缺",
      ledReady ? "好" : "缺");
  hwSummaryLine = hwBuf;
  lastMetricLine = hwSummaryLine;

  signaling.begin(
      WIFI_SSID,
      WIFI_PASSWORD,
      INTERCOM_SOFTAP_SSID,
      INTERCOM_SOFTAP_PASSWORD,
      INTERCOM_DEVICE_ID,
      INTERCOM_PEER_ID,
      INTERCOM_PEER_IP);

  Serial.printf(
      "CoreS3 Intercom Phase 4D | PSRAM=%d Audio=%d VidRxBuf=%d LED50=%d Bright=%u%% DefCam=%d | IP=%s\n",
      psramReady ? 1 : 0,
      (audioReady && pttBufReady) ? 1 : 0,
      vidRxBufOk ? 1 : 0,
      ledReady ? 1 : 0,
      static_cast<unsigned>(kBrightnessPercents[brightnessIdx]),
      defaultCallCamEnabled ? 1 : 0,
      signaling.ipAddress().c_str());

  trackedCallState = signaling.callState();
  drawMainScreen();
}

bool syncCallStateTransition(uint32_t nowMs)
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;

  const CallState newCallState = signaling.callState();
  if (newCallState == trackedCallState) {
    return false;
  }

  const CallState prevState = trackedCallState;
  trackedCallState = newCallState;

  if (prevState == CallState::Connected && newCallState != CallState::Connected) {
    videoStreamer.stop();
    videoReceiver.stop();
    audioPtt.stopCallStream();
    connVideoEverDrawn = false;
    userCamEnabled = defaultCallCamEnabled;
    videoStateSyncedOnce = false;
    lastSentCamOn = false;
    lastSentWeakPause = false;
    lastCamStartAttemptMs = 0;
    lastVidTxFps = 0.0f;
    prevRemoteTalking = false;
    delay(10);
    ledBar.invalidate();
    lastMetricLine = "通話結束囉！";
  } else if (prevState != CallState::Connected && newCallState == CallState::Connected) {
    if (screenMode == ScreenMode::LiveCamera) {
      stopPreview();
    } else if (screenMode == ScreenMode::Settings) {
      saveBrightnessIfDirty();
      screenMode = ScreenMode::Main;
      touchGuardUntilMs = nowMs + kScreenTouchGuardMs;
    }
    connVideoEverDrawn = false;
    userCamEnabled = defaultCallCamEnabled;
    videoStateSyncedOnce = false;
    lastSentCamOn = false;
    lastSentWeakPause = false;
    lastCamStartAttemptMs = 0;
    lastConnVideoDrawMs = 0;
    lastVidTxFps = 0.0f;
    const IPAddress peerIp = signaling.peerIpAddress();
    const bool audOk = audioPtt.startCallStream(peerIp);
    const bool vidRxOk = psramReady && videoReceiver.start();
    syncEffectiveVideoTx(nowMs, false);
    mediaWindowStartMs = nowMs;
    prevRemoteTalking = false;
    lastMetricLine = (audOk && videoStreamer.active() && vidRxOk)
        ? "雙向視訊通話中！"
        : (audOk ? (!userCamEnabled ? "純語音通話中！" : "語音已連線") : "聲音連線失敗");
  } else if (newCallState == CallState::Idle) {
    if (audioPtt.state() != PttState::Idle) {
      audioPtt.stopAll();
      delay(10);
      ledBar.invalidate();
    }
  }
  return true;
}

void loop()
{
  using CallState = intercom::IntercomSignaling::CallState;
  using PttState = intercom::AudioPtt::State;

  M5.update();
  const uint32_t nowMs = millis();
  const bool batteryChanged = batteryState.update(nowMs);

  const bool sigChanged = signaling.update(nowMs);
  const bool rssiChanged = signalMonitor.update(nowMs, signaling.netMode());
  const bool sigTransitioned = syncCallStateTransition(nowMs);
  CallState curCallState = signaling.callState();

  if (curCallState == CallState::Ringing && screenMode == ScreenMode::LiveCamera) {
    stopPreview();
  } else if (curCallState == CallState::Ringing && screenMode == ScreenMode::Settings) {
    exitSettingsScreen(nowMs);
  } else if ((sigChanged || sigTransitioned) && screenMode == ScreenMode::Main) {
    drawMainScreen();
  }

  const bool hasTouch = M5.Touch.getCount() > 0;
  const m5::touch_detail_t touch = hasTouch ? M5.Touch.getDetail() : m5::touch_detail_t{};

  if (screenMode == ScreenMode::Main) {
    handleMainLoop(hasTouch, touch);
    if (syncCallStateTransition(nowMs)) {
      drawMainScreen();
    }
  } else if (screenMode == ScreenMode::Settings) {
    handleSettingsLoop(hasTouch, touch, nowMs);
  } else {
    handleLiveCameraLoop(hasTouch, touch);
  }

  curCallState = signaling.callState();
  if (curCallState == CallState::Connected) {
    bool speakerReleased = false;
    audioPtt.updateCallStream(nowMs, speakerReleased);
    if (speakerReleased) {
      delay(10);
      ledBar.invalidate();
    }

    syncEffectiveVideoTx(nowMs, true);
    const bool peerVidChanged = signaling.takePeerVideoStateChanged();
    const bool anyWeak = signalMonitor.weakPaused || signaling.peerWeakPause();
    const PttState curPtt = audioPtt.state();
    const bool voiceBusy = (curPtt == PttState::StreamTx || curPtt == PttState::StreamRx);
    videoStreamer.setVoiceActive(voiceBusy);

    if ((peerVidChanged || rssiChanged)
        && screenMode == ScreenMode::Main
        && curPtt != PttState::StreamTx) {
      if (anyWeak || !signaling.peerCamOn()) {
        if (peerVidChanged || connVideoEverDrawn || (rssiChanged && signalMonitor.weakPaused)) {
          connVideoEverDrawn = false;
          M5.Display.startWrite();
          drawConnectedVideoPlaceholder();
          drawConnCamButton();
          M5.Display.endWrite();
          drawConnectedHud();
        }
      } else {
        M5.Display.startWrite();
        drawConnCamButton();
        M5.Display.endWrite();
        drawConnectedHud();
      }
    }

    const uint8_t* rxJpg = nullptr;
    size_t rxJpgLen = 0;
    if (videoReceiver.pollFrame(rxJpg, rxJpgLen, nowMs)
        && screenMode == ScreenMode::Main
        && !anyWeak) {
      const uint32_t drawNowMs = millis();
      const bool allowDraw = !connVideoEverDrawn
          || !voiceBusy
          || (drawNowMs - lastConnVideoDrawMs >= kConnVideoDrawVoiceMs);
      if (allowDraw) {
        M5.Display.startWrite();
        M5.Display.drawJpg(
            rxJpg,
            static_cast<uint32_t>(rxJpgLen),
            kConnVideoRect.x,
            kConnVideoRect.y,
            kConnVideoRect.w,
            kConnVideoRect.h,
            0,
            0,
            1.0f,
            1.0f);
        M5.Display.endWrite();
        connVideoEverDrawn = true;
        lastConnVideoDrawMs = millis();

        bool postDrawReleased = false;
        audioPtt.updateCallStream(lastConnVideoDrawMs, postDrawReleased);
        if (postDrawReleased) {
          delay(10);
          ledBar.invalidate();
        }
      }
    }

    const bool nowRemoteTalking = audioPtt.isRemoteTalking();
    if (nowRemoteTalking != prevRemoteTalking) {
      prevRemoteTalking = nowRemoteTalking;
      if (audioPtt.state() != PttState::StreamTx && screenMode == ScreenMode::Main) {
        lastMetricLine = nowRemoteTalking ? "正在聽好朋友說話..." : "雙向視訊通話中！";
        drawConnectedTalkStateUpdate();
      }
    }

    const uint32_t elapsedMs = nowMs - mediaWindowStartMs;
    if (elapsedMs >= 1000) {
      mediaWindowStartMs = nowMs;
      const auto vStats = videoStreamer.takeStats();
      const uint32_t rxDrop = videoReceiver.takeDroppedCount();
      const uint32_t audTx = audioPtt.takeTxPacketCount();
      const uint32_t audRx = audioPtt.takeRxPacketCount();
      const float vidFps = (static_cast<float>(vStats.framesSent) * 1000.0f)
          / static_cast<float>(elapsedMs);
      lastVidTxFps = vidFps;
      const float avgKb = vStats.framesSent > 0
          ? (static_cast<float>(vStats.bytesSent) / 1024.0f)
              / static_cast<float>(vStats.framesSent)
          : 0.0f;

      Serial.printf(
          "[MEDIA] tx_fps=%.1f tx_kb=%.1f tx_fail=%u | rx_fps=%.1f rx_kb=%.1f rx_drop=%u | aud_tx=%u aud_rx=%u rssi=%d cam=%d heap=%u psram=%u\n",
          vidFps,
          avgKb,
          static_cast<unsigned>(vStats.captureFail + vStats.encodeFail),
          videoReceiver.lastFps(),
          videoReceiver.lastFrameKb(),
          static_cast<unsigned>(rxDrop),
          static_cast<unsigned>(audTx),
          static_cast<unsigned>(audRx),
          signalMonitor.valid ? signalMonitor.displayedDbm : 0,
          videoStreamer.active() ? 1 : 0,
          static_cast<unsigned>(ESP.getFreeHeap()),
          static_cast<unsigned>(ESP.getFreePsram()));

      if (screenMode == ScreenMode::Main && audioPtt.state() != PttState::StreamTx) {
        drawConnectedHud();
      }
    }
  }

  if ((batteryChanged || rssiChanged)
      && screenMode == ScreenMode::Main
      && audioPtt.state() != PttState::Recording
      && audioPtt.state() != PttState::StreamTx) {
    if (curCallState == CallState::Connected) {
      drawConnectedHud();
    } else {
      drawHeaderBar(true);
    }
  }

  syncLedBar();
  ledBar.update(millis());

  if (screenMode == ScreenMode::LiveCamera) {
    M5.delay(10);
  } else if (curCallState == CallState::Connected || audioPtt.state() == PttState::Recording) {
    M5.delay(2);
  } else {
    M5.delay(20);
  }
}
