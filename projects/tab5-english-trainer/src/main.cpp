#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "audio_player.h"
#include "quiz_engine.h"
#include "vocab_store.h"

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kTopBarH = 92;
constexpr uint32_t kBatteryPollMs = 500;
constexpr size_t kUnitsPerPage = 4;

// Kawaii Strawberry-Milk & Macaron Pastel Palette (Grade 5 Girls V2)
constexpr uint32_t kColBg = 0xFFF4F8;          // 草莓牛奶淡粉底
constexpr uint32_t kColCard = 0xFFFFFF;        // 純白圓角卡片
constexpr uint32_t kColCardBorder = 0xF7C6DC;  // 櫻花粉邊框
constexpr uint32_t kColShadow = 0xEEBED4;      // 柔粉立體陰影
constexpr uint32_t kColInk = 0x4A2E3B;         // 溫柔可可紫棕文字
constexpr uint32_t kColMuted = 0x8A6778;       // 柔和次要文字
constexpr uint32_t kColPink = 0xF472B6;        // 櫻花粉主色
constexpr uint32_t kColPinkDark = 0xDB2777;    // 莓果粉陰影
constexpr uint32_t kColPinkBg = 0xFCE7F3;      // 淡粉底
constexpr uint32_t kColMint = 0x34D399;        // 馬卡龍薄荷綠
constexpr uint32_t kColMintDark = 0x059669;    // 深薄荷
constexpr uint32_t kColMintBg = 0xD1FAE5;      // 淡薄荷底
constexpr uint32_t kColSky = 0x38BDF8;         // 天空糖果藍
constexpr uint32_t kColSkyDark = 0x0284C7;     // 深天藍
constexpr uint32_t kColSkyBg = 0xE0F2FE;       // 淡天藍底
constexpr uint32_t kColLav = 0xA78BFA;         // 薰衣草紫
constexpr uint32_t kColLavDark = 0x7C3AED;     // 深薰衣草
constexpr uint32_t kColLavBg = 0xEDE9FE;       // 淡紫底
constexpr uint32_t kColPeach = 0xFB923C;       // 蜜桃橘
constexpr uint32_t kColPeachDark = 0xEA580C;   // 深蜜桃
constexpr uint32_t kColHoney = 0xFBBF24;       // 蜂蜜星星黃
constexpr uint32_t kColHoneyBg = 0xFEF3C7;     // 奶油黃底
constexpr uint32_t kColCoral = 0xFB7185;       // 珊瑚紅
constexpr uint32_t kColCoralDark = 0xE11D48;   // 深珊瑚紅
constexpr uint32_t kColCoralBg = 0xFFE4E6;     // 淡珊瑚底

// Proven Tab5 Battery Monitor (matching cores3-intercom/tab5 INA226 + 2S voltage logic)
struct Tab5BatteryMonitor {
  enum class State : uint8_t {
    Detecting,
    UsbNoBattery,
    BatteryCharging,
    BatteryDischarging,
    BatteryFullUsb,
  };

  State state = State::Detecting;
  uint32_t lastPollMs = 0;
  uint32_t sawtoothCooldownUntilMs = 0;
  float filteredMv = 0.0f;
  bool hasFiltered = false;
  int16_t prevMv = 0;
  bool hasPrevMv = false;
  uint8_t chargeStreak = 0;
  uint8_t absentStreak = 0;
  uint8_t steadyIdleStreak = 0;
  int displayedPct = -1;
  char lastBadge[36] = "電量中";
  uint32_t lastBg = kColCard;
  uint32_t lastFg = kColInk;

  static int clampPct(int v) {
    if (v < 0) return 0;
    if (v > 100) return 100;
    return v;
  }

  void formatBadge(char* out, size_t len, uint32_t& bgOut, uint32_t& fgOut) const {
    switch (state) {
      case State::Detecting:
        bgOut = kColCard;
        fgOut = kColMuted;
        std::snprintf(out, len, "偵測中");
        break;
      case State::UsbNoBattery:
        bgOut = kColSkyBg;
        fgOut = kColSkyDark;
        std::snprintf(out, len, "USB供電");
        break;
      case State::BatteryCharging:
        bgOut = kColMintBg;
        fgOut = kColMintDark;
        std::snprintf(out, len, "%d%% 充", displayedPct >= 0 ? displayedPct : 0);
        break;
      case State::BatteryFullUsb:
        bgOut = kColMintBg;
        fgOut = kColMintDark;
        if (displayedPct >= 98) {
          std::snprintf(out, len, "滿電中");
        } else {
          std::snprintf(out, len, "%d%% 插", displayedPct >= 0 ? displayedPct : 0);
        }
        break;
      case State::BatteryDischarging:
        if (displayedPct >= 0 && displayedPct <= 20) {
          bgOut = kColCoralBg;
          fgOut = kColCoralDark;
        } else {
          bgOut = kColCard;
          fgOut = kColInk;
        }
        std::snprintf(out, len, "%d%%", displayedPct >= 0 ? displayedPct : 0);
        break;
    }
  }

  bool update(uint32_t nowMs, bool force = false) {
    if (!force && (nowMs - lastPollMs) < kBatteryPollMs) {
      return false;
    }
    lastPollMs = nowMs;

    float amp = 0.0f;
    if (!M5.Power.Ina226.readShuntCurrent(&amp)) {
      return false;
    }
    const int32_t mA = static_cast<int32_t>(-1000.0f * amp);
    const int16_t rawMv = M5.Power.getBatteryVoltage();

    const State prevState = state;
    if (mA < -25 && rawMv >= 5400 && rawMv <= 8800) {
      state = State::BatteryDischarging;
      chargeStreak = 0;
      absentStreak = 0;
      steadyIdleStreak = 0;
    } else if (mA > 30 && rawMv >= 5400 && rawMv <= 8800) {
      if (chargeStreak < 255) ++chargeStreak;
      absentStreak = 0;
      steadyIdleStreak = 0;
      if (chargeStreak >= 2) state = State::BatteryCharging;
    } else {
      chargeStreak = 0;
      const bool sawtooth = hasPrevMv && (std::abs(rawMv - prevMv) > 350);
      if (sawtooth) {
        state = State::UsbNoBattery;
        steadyIdleStreak = 0;
        absentStreak = 0;
        sawtoothCooldownUntilMs = nowMs + 30000;
      } else if (rawMv < 5600 || rawMv > 8650) {
        if (absentStreak < 255) ++absentStreak;
        steadyIdleStreak = 0;
        sawtoothCooldownUntilMs = nowMs + 30000;
        if (absentStreak >= 2 || state == State::Detecting) {
          state = State::UsbNoBattery;
        }
      } else if (rawMv >= 6000 && rawMv <= 8550 &&
                 (!hasPrevMv || std::abs(rawMv - prevMv) <= 60)) {
        absentStreak = 0;
        if (steadyIdleStreak < 255) ++steadyIdleStreak;
        if (state == State::BatteryCharging || state == State::BatteryDischarging) {
          state = State::BatteryFullUsb;
        } else if (state == State::Detecting && steadyIdleStreak >= 6) {
          state = State::BatteryFullUsb;
        } else if (state == State::UsbNoBattery &&
                   static_cast<int32_t>(nowMs - sawtoothCooldownUntilMs) >= 0 &&
                   steadyIdleStreak >= 40) {
          state = State::BatteryFullUsb;
        }
      } else {
        steadyIdleStreak = 0;
      }
    }

    prevMv = rawMv;
    hasPrevMv = true;

    const bool hasBattery = (state == State::BatteryDischarging ||
                             state == State::BatteryCharging ||
                             state == State::BatteryFullUsb);
    if (hasBattery && rawMv >= 5400 && rawMv <= 8800) {
      filteredMv = hasFiltered
                       ? (filteredMv * 0.75f + static_cast<float>(rawMv) * 0.25f)
                       : static_cast<float>(rawMv);
      hasFiltered = true;

      const float compMv = filteredMv - ((mA > 50) ? (static_cast<float>(mA) * 0.15f) : 0.0f);
      const float cellMv = compMv * 0.5f;
      const int rawPct = clampPct(static_cast<int>((cellMv - 3300.0f) * 100.0f / 850.0f + 0.5f));
      if (displayedPct < 0 || state != prevState || rawPct == 0 || rawPct == 100 ||
          std::abs(rawPct - displayedPct) >= 2) {
        displayedPct = rawPct;
      }
    } else if (state == State::UsbNoBattery) {
      hasFiltered = false;
      displayedPct = -1;
    }

    char nextBadge[36];
    uint32_t nextBg = kColCard;
    uint32_t nextFg = kColInk;
    formatBadge(nextBadge, sizeof(nextBadge), nextBg, nextFg);

    const bool changed = (std::strcmp(nextBadge, lastBadge) != 0) ||
                         (nextBg != lastBg) || (nextFg != lastFg);
    if (changed) {
      std::snprintf(lastBadge, sizeof(lastBadge), "%s", nextBadge);
      lastBg = nextBg;
      lastFg = nextFg;
    }
    return changed;
  }
};

enum class Screen : uint8_t {
  kHome = 0,
  kUnitHub = 1,
  kFlashcard = 2,
  kQuiz = 3,
  kResult = 4,
};

enum class OverlayModal : uint8_t {
  kNone = 0,
  kVolume = 1,
  kSettings = 2,
  kBookshelf = 3,
};

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(int px, int py) const {
    return px >= x && px < (x + w) && py >= y && py < (y + h);
  }
};

struct HitZone {
  Rect rect;
  int id = 0;
  int arg = 0;
};

enum ActionId : int {
  kActNone = 0,
  kActOpenVolumeModal,
  kActOpenSettingsModal,
  kActOpenBookshelfModal,
  kActSelectPack,
  kActCloseModal,
  kActSetVolume,
  kActStepVolume,
  kActSetBrightness,
  kActStepBrightness,
  kActToggleAutoRotate,
  kActManualFlip,
  kActPetBunny,
  kActHomePrevPage,
  kActHomeNextPage,
  kActHomeGotoPage,
  kActMistakes,
  kActOpenUnit,
  kActBackHome,
  kActBackUnit,
  kActStartFlashcard,
  kActStartQuiz,
  kActPlayWord,
  kActPlaySlow,
  kActPlaySentence,
  kActToggleHideZh,
  kActToggleMastered,
  kActPrevCard,
  kActNextCard,
  kActQuizOption,
  kActQuizTile,
  kActQuizBackspace,
  kActQuizClear,
  kActQuizCheckSpell,
  kActQuizNext,
  kActRetryQuiz,
};

enum class DirtyMode : uint8_t {
  kNone = 0,
  kFull = 1,
  kModalOnly = 2,
  kHomeCarousel = 3,
  kHomeBunny = 4,
};

// Direct MIPI-DSI rendering (avoids slow 1280x720 90-degree software sprite transpose!)
auto& canvas = M5.Display;
trainer::AudioPlayer audioPlayer;
trainer::VocabStore store;
trainer::QuizEngine quiz;
Tab5BatteryMonitor batteryMonitor;

Screen currentScreen = Screen::kHome;
OverlayModal activeModal = OverlayModal::kNone;
DirtyMode dirtyMode = DirtyMode::kFull;
bool headerBatteryDirty = false;
std::vector<HitZone> hitZones;

size_t homePage = 0;
size_t activeUnitIdx = 0;
bool isMistakeSession = false;
trainer::QuizMode lastQuizMode = trainer::QuizMode::kMixed;

// Lightweight BMI270 auto-rotate state (polls every 350 ms, <0.2 ms I2C, zero lag)
constexpr uint32_t kImuPollMs = 350;
uint32_t lastImuPollMs = 0;
uint8_t currentRot = 3;  // Default 3 matches M5Launcher landscape orientation
uint8_t pendingRot = 3;
uint8_t pendingRotStreak = 0;

// Cute Mimi Bunny interactive quotes
constexpr const char* kBunnyQuotes[5] = {
    "一起加油喔！",
    "妳超棒的！",
    "左右滑看單元",
    "天天進步！",
    "點字聽發音～",
};
size_t bunnyQuoteIdx = 0;
bool bunnyWink = false;

// Touch swipe tracking for Home 2x2 unit carousel
bool touchDown = false;
int touchStartX = 0;
int touchStartY = 0;
int touchLastX = 0;
int touchLastY = 0;

// Flashcard state
std::vector<size_t> cardList;
size_t cardPos = 0;
bool hideChinese = false;
bool revealedChinese = false;

uint32_t rgb(uint32_t hex) {
  return M5.Display.color888((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF);
}

void addHit(int x, int y, int w, int h, ActionId id, int arg = 0) {
  hitZones.push_back(HitZone{{x, y, w, h}, static_cast<int>(id), arg});
}

size_t homeTotalPages() {
  const size_t n = store.unitCount();
  return std::max<size_t>(1, (n + kUnitsPerPage - 1) / kUnitsPerPage);
}

// Cute multi-color pastel polka-dot background (supports clipped partial regions!)
void drawKawaiiBgRect(int rx, int ry, int rw, int rh) {
  canvas.setClipRect(rx, ry, rw, rh);
  canvas.fillRect(rx, ry, rw, rh, rgb(kColBg));
  static const uint32_t kDotColors[5] = {
      0xFCE1EE, 0xEDE9FE, 0xE0F2FE, 0xFEF3C7, 0xDCFCE7
  };
  int idx = 0;
  for (int y = 114; y < kScreenH; y += 58) {
    const int offset = ((y / 58) % 2) * 34;
    for (int x = 22 + offset; x < kScreenW; x += 68) {
      if (x + 10 >= rx && x - 10 < rx + rw && y + 10 >= ry && y - 10 < ry + rh) {
        const int r = (idx % 3 == 0) ? 7 : 4;
        canvas.fillCircle(x, y, r, rgb(kDotColors[idx % 5]));
      }
      ++idx;
    }
  }
  canvas.clearClipRect();
}

void drawKawaiiBg() {
  drawKawaiiBgRect(0, 0, kScreenW, kScreenH);
}

void drawButton3D(int x, int y, int w, int h, uint32_t faceCol, uint32_t shadowCol,
                  int radius = 22) {
  canvas.fillRoundRect(x, y + 6, w, h, radius, rgb(shadowCol));
  canvas.fillRoundRect(x, y, w, h, radius, rgb(faceCol));
  canvas.fillRoundRect(x + 16, y + 6, w - 32, 6, 3, rgb(0xFFFFFF));
}

void drawSoftCard(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol,
                  int radius = 24, int borderW = 3) {
  canvas.fillRoundRect(x, y + 5, w, h, radius, rgb(kColShadow));
  canvas.fillRoundRect(x, y, w, h, radius, rgb(borderCol));
  canvas.fillRoundRect(x + borderW, y + borderW, w - borderW * 2, h - borderW * 2,
                       std::max(4, radius - borderW), rgb(fillCol));
}

void drawPill(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol, int radius = 18) {
  canvas.fillRoundRect(x, y, w, h, radius, rgb(borderCol));
  canvas.fillRoundRect(x + 2, y + 2, w - 4, h - 4, std::max(4, radius - 2), rgb(fillCol));
}

void drawSpeakerIcon(int cx, int cy, int scale, uint32_t color) {
  const uint32_t c = rgb(color);
  canvas.fillRect(cx - 10 * scale / 2, cy - 5 * scale / 2, 5 * scale / 2, 10 * scale / 2, c);
  canvas.fillTriangle(cx - 5 * scale / 2, cy - 5 * scale / 2,
                      cx - 5 * scale / 2, cy + 5 * scale / 2,
                      cx + 2 * scale / 2, cy - 10 * scale / 2, c);
  canvas.fillTriangle(cx - 5 * scale / 2, cy + 5 * scale / 2,
                      cx + 2 * scale / 2, cy - 10 * scale / 2,
                      cx + 2 * scale / 2, cy + 10 * scale / 2, c);
  canvas.drawArc(cx + 3 * scale / 2, cy, 5 * scale / 2, 7 * scale / 2, -45, 45, c);
  canvas.drawArc(cx + 3 * scale / 2, cy, 9 * scale / 2, 11 * scale / 2, -50, 50, c);
}

void drawHeartIcon(int cx, int cy, int r, uint32_t color) {
  const uint32_t c = rgb(color);
  canvas.fillCircle(cx - r / 2, cy - r / 3, r / 2 + 1, c);
  canvas.fillCircle(cx + r / 2, cy - r / 3, r / 2 + 1, c);
  canvas.fillTriangle(cx - r - 1, cy - r / 6, cx + r + 1, cy - r / 6, cx, cy + r, c);
}

void drawStarIcon(int cx, int cy, int r, uint32_t color) {
  const uint32_t c = rgb(color);
  canvas.fillTriangle(cx, cy - r, cx - r * 7 / 10, cy + r * 6 / 10, cx + r * 7 / 10, cy + r * 6 / 10, c);
  canvas.fillTriangle(cx, cy + r, cx - r * 8 / 10, cy - r * 3 / 10, cx + r * 8 / 10, cy - r * 3 / 10, c);
}

void drawSparkle(int cx, int cy, int r, uint32_t color) {
  const uint32_t c = rgb(color);
  canvas.fillTriangle(cx, cy - r, cx - r / 3, cy, cx + r / 3, cy, c);
  canvas.fillTriangle(cx, cy + r, cx - r / 3, cy, cx + r / 3, cy, c);
  canvas.fillTriangle(cx - r, cy, cx, cy - r / 3, cx, cy + r / 3, c);
  canvas.fillTriangle(cx + r, cy, cx, cy - r / 3, cx, cy + r / 3, c);
}

void drawGearIcon(int cx, int cy, int r, uint32_t color) {
  const uint32_t c = rgb(color);
  for (int i = 0; i < 8; ++i) {
    const float ang = i * 3.1415926f / 4.0f;
    const int tx = cx + static_cast<int>(std::cos(ang) * r);
    const int ty = cy + static_cast<int>(std::sin(ang) * r);
    canvas.fillCircle(tx, ty, 3, c);
  }
  canvas.fillCircle(cx, cy, r - 2, c);
  canvas.fillCircle(cx, cy, r / 2 - 1, rgb(kColCard));
}

void drawSunIcon(int cx, int cy, int r, uint32_t color) {
  const uint32_t c = rgb(color);
  canvas.fillCircle(cx, cy, r - 4, c);
  for (int i = 0; i < 8; ++i) {
    const float ang = i * 3.1415926f / 4.0f;
    const int x1 = cx + static_cast<int>(std::cos(ang) * (r - 1));
    const int y1 = cy + static_cast<int>(std::sin(ang) * (r - 1));
    const int x2 = cx + static_cast<int>(std::cos(ang) * (r + 5));
    const int y2 = cy + static_cast<int>(std::sin(ang) * (r + 5));
    canvas.drawLine(x1, y1, x2, y2, c);
  }
}

void drawBatteryIcon(int x, int y, int pct, uint32_t fgColor) {
  const uint32_t fg = rgb(fgColor);
  canvas.drawRoundRect(x, y, 28, 16, 4, fg);
  canvas.fillRect(x + 28, y + 4, 3, 8, fg);
  if (pct >= 0) {
    const int fillW = std::max(2, (22 * pct) / 100);
    canvas.fillRect(x + 3, y + 3, fillW, 10, fg);
  }
}

// Large Adorable Kawaii Bunny Mascot ("Mimi 小兔兔") with big ears, pink bow, rosy cheeks & sparkles
void drawKawaiiBunny(int cx, int cy, int r, bool happy = true, bool wink = false) {
  // Soft pink aura halo behind large bunny
  if (r >= 40) {
    canvas.fillCircle(cx, cy + 4, r + 14, rgb(kColPinkBg));
    drawSparkle(cx - r - 12, cy - r + 6, 10, kColHoney);
    drawHeartIcon(cx + r + 10, cy - r + 14, 9, kColPink);
  }

  // Long bunny ears (outer white + pink outline + inner strawberry pink)
  const int earDx = r * 42 / 100;
  const int earY = cy - r * 112 / 100;
  const int earRx = r * 28 / 100;
  const int earRy = r * 66 / 100;

  canvas.fillEllipse(cx - earDx, earY, earRx + 2, earRy + 2, rgb(kColPink));
  canvas.fillEllipse(cx - earDx, earY, earRx - 1, earRy - 1, rgb(0xFFFFFF));
  canvas.fillEllipse(cx - earDx, earY + 3, earRx / 2, earRy * 65 / 100, rgb(0xFBCFE8));

  canvas.fillEllipse(cx + earDx, earY, earRx + 2, earRy + 2, rgb(kColPink));
  canvas.fillEllipse(cx + earDx, earY, earRx - 1, earRy - 1, rgb(0xFFFFFF));
  canvas.fillEllipse(cx + earDx, earY + 3, earRx / 2, earRy * 65 / 100, rgb(0xFBCFE8));

  // Fluffy head with warm outline
  canvas.fillCircle(cx, cy, r + 2, rgb(kColPink));
  canvas.fillCircle(cx, cy, r - 1, rgb(0xFFFFFF));

  // Cute big ribbon bow on right ear base
  const int bx = cx + r * 46 / 100;
  const int by = cy - r * 66 / 100;
  const int bw = r * 34 / 100;
  const int bh = r * 20 / 100;
  canvas.fillTriangle(bx, by, bx - bw, by - bh, bx - bw, by + bh, rgb(kColPinkDark));
  canvas.fillTriangle(bx, by, bx + bw, by - bh, bx + bw, by + bh, rgb(kColPinkDark));
  canvas.fillCircle(bx, by, std::max(3, r / 7), rgb(kColHoney));

  // Sparkling eyes (or cute wink!)
  const int eyeDx = r * 33 / 100;
  const int eyeY = cy - r * 8 / 100;
  const int eyeR = std::max(3, r / 7);

  canvas.fillCircle(cx - eyeDx, eyeY, eyeR, rgb(kColInk));
  canvas.fillCircle(cx - eyeDx - eyeR / 3, eyeY - eyeR / 3, std::max(1, eyeR / 2), rgb(0xFFFFFF));
  if (wink) {
    canvas.drawArc(cx + eyeDx, eyeY + 2, eyeR, eyeR + 2, 195, 345, rgb(kColInk));
  } else {
    canvas.fillCircle(cx + eyeDx, eyeY, eyeR, rgb(kColInk));
    canvas.fillCircle(cx + eyeDx - eyeR / 3, eyeY - eyeR / 3, std::max(1, eyeR / 2), rgb(0xFFFFFF));
  }

  // Big rosy blush cheeks
  canvas.fillEllipse(cx - r * 54 / 100, cy + r * 18 / 100, r * 20 / 100, r * 12 / 100, rgb(0xFDA4AF));
  canvas.fillEllipse(cx + r * 54 / 100, cy + r * 18 / 100, r * 20 / 100, r * 12 / 100, rgb(0xFDA4AF));

  // Pink button nose & cute "w" smile
  canvas.fillEllipse(cx, cy + r * 8 / 100, std::max(3, r / 8), std::max(2, r / 11), rgb(kColPink));
  if (happy) {
    canvas.drawArc(cx - r * 11 / 100, cy + r * 19 / 100, r * 10 / 100, r * 13 / 100, 15, 165, rgb(kColInk));
    canvas.drawArc(cx + r * 11 / 100, cy + r * 19 / 100, r * 10 / 100, r * 13 / 100, 15, 165, rgb(kColInk));
  } else {
    canvas.drawLine(cx - r * 14 / 100, cy + r * 28 / 100, cx + r * 14 / 100, cy + r * 28 / 100, rgb(kColInk));
  }
}

void drawTextCentered(const String& text, int cx, int cy, const lgfx::IFont* font,
                      float scale, uint32_t color) {
  canvas.setFont(font);
  canvas.setTextSize(scale);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(rgb(color));
  canvas.drawString(text, cx, cy);
}

void drawTextLeft(const String& text, int x, int cy, const lgfx::IFont* font,
                  float scale, uint32_t color) {
  canvas.setFont(font);
  canvas.setTextSize(scale);
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextColor(rgb(color));
  canvas.drawString(text, x, cy);
}

void drawWrappedEnglish(const String& text, int cx, int startY, int maxWidth,
                        int lineHeight, const lgfx::IFont* font, float scale, uint32_t color) {
  canvas.setFont(font);
  canvas.setTextSize(scale);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(rgb(color));

  std::vector<String> lines;
  String current;
  int start = 0;
  while (start < static_cast<int>(text.length())) {
    int space = text.indexOf(' ', start);
    String word = (space < 0) ? text.substring(start) : text.substring(start, space);
    String candidate = current.length() == 0 ? word : (current + " " + word);
    if (canvas.textWidth(candidate) <= maxWidth || current.length() == 0) {
      current = candidate;
    } else {
      lines.push_back(current);
      current = word;
    }
    if (space < 0) break;
    start = space + 1;
  }
  if (current.length() > 0) lines.push_back(current);

  const int totalH = static_cast<int>(lines.size()) * lineHeight;
  int y = startY - totalH / 2 + lineHeight / 2;
  for (const String& line : lines) {
    canvas.drawString(line, cx, y);
    y += lineHeight;
  }
}

void drawBatteryPill(int x, int y, int w, int h) {
  drawPill(x, y, w, h, batteryMonitor.lastBg, kColCardBorder, 18);
  drawBatteryIcon(x + 12, y + h / 2 - 8, batteryMonitor.displayedPct, batteryMonitor.lastFg);
  drawTextLeft(batteryMonitor.lastBadge, x + 50, y + h / 2, &fonts::efontTW_24_b, 1.0f,
               batteryMonitor.lastFg);
}

void drawVolumePill(int x, int y, int w, int h) {
  const uint8_t vol = store.volumeStep();
  const String label = (vol == 0) ? "靜音" : ("音量" + String(vol));
  const uint32_t bg = (vol == 0) ? 0xF1F5F9 : kColSkyBg;
  const uint32_t bd = (vol == 0) ? 0xCBD5E1 : kColSky;
  const uint32_t ink = (vol == 0) ? kColMuted : kColSkyDark;
  drawPill(x, y, w, h, bg, bd, 18);
  drawSpeakerIcon(x + 24, y + h / 2, 2, ink);
  drawTextLeft(label, x + 46, y + h / 2, &fonts::efontTW_24_b, 1.05f, ink);
  addHit(x, y, w, h, kActOpenVolumeModal);
}

// ========================== SCREEN 1: HOME (KAWAII V2 + 2x2 SWIPE CAROUSEL) ==========================
void renderHomeHeader() {
  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 4, kScreenW, 4, rgb(kColCardBorder));

  // Decorative pastel hearts on header left
  drawHeartIcon(34, 46, 13, kColPink);
  drawTextLeft("英文單字樂園", 60, 46, &fonts::efontTW_24_b, 1.45f, kColPinkDark);

  // Course Pack Switcher Pill (Bookshelf)
  const String& packTitle = store.activePack().titleZh;
  drawPill(322, 16, 368, 58, kColLavBg, kColLav, 20);
  drawStarIcon(350, 45, 11, kColLavDark);
  drawTextLeft(packTitle + " v", 374, 45, &fonts::efontTW_24_b, 1.12f, kColLavDark);
  addHit(322, 16, 368, 58, kActOpenBookshelfModal);

  // Battery Pill
  drawBatteryPill(706, 16, 178, 58);

  // Volume 10-step Pill
  drawVolumePill(898, 16, 168, 58);

  // Settings Pill (Brightness + Volume)
  drawPill(1080, 16, 176, 58, kColPinkBg, kColPink, 20);
  drawGearIcon(1114, 45, 13, kColPinkDark);
  drawTextLeft("設定", 1140, 45, &fonts::efontTW_24_b, 1.2f, kColPinkDark);
  addHit(1080, 16, 176, 58, kActOpenSettingsModal);
}

void renderHomeBunnyArea(bool clearFirst) {
  const int lx = 24;
  const int ly = 112;
  const int lw = 286;
  if (clearFirst) {
    canvas.fillRect(lx + 12, ly + 12, lw - 24, 274, rgb(kColCard));
  }
  // Speech bubble above Mimi Bunny
  drawPill(lx + 18, ly + 18, lw - 36, 58, kColPinkBg, kColPink, 20);
  drawTextCentered(kBunnyQuotes[bunnyQuoteIdx], lx + lw / 2, ly + 47,
                   &fonts::efontTW_24_b, 1.15f, kColPinkDark);

  // Large Mimi Bunny (r = 54 px!) - tappable for fun interaction
  drawKawaiiBunny(lx + lw / 2, ly + 206, 54, true, bunnyWink);
  if (!clearFirst) {
    addHit(lx + 24, ly + 86, lw - 48, 194, kActPetBunny);
  }
}

void renderHomeCarouselArea(bool clearBgFirst) {
  if (clearBgFirst) {
    drawKawaiiBgRect(314, kTopBarH, kScreenW - 314, kScreenH - kTopBarH);
  }
  const size_t totalPages = homeTotalPages();
  if (homePage >= totalPages) homePage = totalPages - 1;

  // Big Round Left / Right Page Arrows
  const int arrowR = 34;
  const int leftArrowCx = 352;
  const int rightArrowCx = 1236;
  const int arrowCy = 374;

  const bool canPrev = (homePage > 0);
  const bool canNext = (homePage + 1 < totalPages);

  canvas.fillCircle(leftArrowCx, arrowCy + 4, arrowR, rgb(canPrev ? kColPinkDark : 0xD8C6D0));
  canvas.fillCircle(leftArrowCx, arrowCy, arrowR, rgb(canPrev ? kColPink : 0xF1E4EC));
  drawTextCentered("<", leftArrowCx - 2, arrowCy, &fonts::FreeSansBold24pt7b, 1.0f, 0xFFFFFF);
  if (canPrev) {
    addHit(leftArrowCx - arrowR - 8, arrowCy - arrowR - 20, arrowR * 2 + 16, arrowR * 2 + 40,
           kActHomePrevPage);
  }

  canvas.fillCircle(rightArrowCx, arrowCy + 4, arrowR, rgb(canNext ? kColPinkDark : 0xD8C6D0));
  canvas.fillCircle(rightArrowCx, arrowCy, arrowR, rgb(canNext ? kColPink : 0xF1E4EC));
  drawTextCentered(">", rightArrowCx + 2, arrowCy, &fonts::FreeSansBold24pt7b, 1.0f, 0xFFFFFF);
  if (canNext) {
    addHit(rightArrowCx - arrowR - 8, arrowCy - arrowR - 20, arrowR * 2 + 16, arrowR * 2 + 40,
           kActHomeNextPage);
  }

  // 2x2 Spacious Unit Cards (each 386 x 246 px!)
  const int gridX = 400;
  const int gridY = 114;
  const int gapX = 22;
  const int gapY = 24;
  const int cardW = 386;
  const int cardH = 246;

  const size_t firstUnit = homePage * kUnitsPerPage;
  const size_t endUnit = std::min(store.unitCount(), firstUnit + kUnitsPerPage);

  for (size_t uIdx = firstUnit; uIdx < endUnit; ++uIdx) {
    const size_t slot = uIdx - firstUnit;
    const int col = static_cast<int>(slot % 2);
    const int row = static_cast<int>(slot / 2);
    const int x = gridX + col * (cardW + gapX);
    const int y = gridY + row * (cardH + gapY);

    const trainer::UnitInfo& u = store.unit(uIdx);
    const auto uWords = store.wordsInUnit(uIdx);
    const size_t totalW = uWords.size();
    const size_t masteredW = store.masteredCountInUnit(uIdx);
    const int pct = totalW > 0 ? static_cast<int>((masteredW * 100) / totalW) : 0;

    drawSoftCard(x, y, cardW, cardH, kColCard, kColCardBorder, 28, 3);

    canvas.fillRoundRect(x + 3, y + 3, cardW - 6, 74, 25, rgb(u.colorRgb));
    canvas.fillRect(x + 3, y + 50, cardW - 6, 27, rgb(u.colorRgb));
    canvas.fillCircle(x + 26, y + 24, 5, rgb(0xFFFFFF));
    canvas.fillCircle(x + 42, y + 36, 3, rgb(0xFFFFFF));
    canvas.fillCircle(x + cardW - 26, y + 24, 5, rgb(0xFFFFFF));
    canvas.fillCircle(x + cardW - 42, y + 36, 3, rgb(0xFFFFFF));

    drawTextCentered("UNIT " + String(uIdx + 1) + "  -  " + u.titleEn,
                     x + cardW / 2, y + 40, &fonts::FreeSansBold12pt7b, 1.05f, 0xFFFFFF);

    drawTextCentered(u.titleZh, x + cardW / 2, y + 126, &fonts::efontTW_24_b, 1.75f, kColInk);

    const int stars = (pct >= 90) ? 3 : (pct >= 50 ? 2 : (pct >= 20 ? 1 : 0));
    for (int s = 0; s < 3; ++s) {
      drawStarIcon(x + 76 + s * 40, y + 182, 15, s < stars ? kColHoney : 0xF3E4EC);
    }
    drawTextLeft(String(masteredW) + " / " + String(totalW) + " 字",
                 x + 220, y + 182, &fonts::efontTW_24_b, 1.15f, kColMuted);

    const int barX = x + 28;
    const int barY = y + 212;
    const int barW = cardW - 56;
    canvas.fillRoundRect(barX, barY, barW, 18, 9, rgb(0xF8E4EE));
    if (pct > 0) {
      const int fillW = std::max(18, (barW * pct) / 100);
      canvas.fillRoundRect(barX, barY, fillW, 18, 9, rgb(u.colorRgb));
    }

    addHit(x, y, cardW, cardH, kActOpenUnit, static_cast<int>(uIdx));
  }

  // Bottom Pastel Page Indicator Dots (● ○ ○) + page number
  const int dotsY = 668;
  const int dotsCenterX = 794;
  const int dotSpacing = 44;
  const int startDotX = dotsCenterX - static_cast<int>((totalPages - 1) * dotSpacing) / 2;

  for (size_t p = 0; p < totalPages; ++p) {
    const int dx = startDotX + static_cast<int>(p) * dotSpacing;
    if (p == homePage) {
      canvas.fillRoundRect(dx - 18, dotsY - 10, 36, 20, 10, rgb(kColPink));
    } else {
      canvas.fillCircle(dx, dotsY, 10, rgb(0xE8C9D8));
    }
    addHit(dx - 20, dotsY - 22, 40, 44, kActHomeGotoPage, static_cast<int>(p));
  }

  drawTextLeft("第 " + String(homePage + 1) + " / " + String(totalPages) + " 頁（可左右滑動）",
               startDotX + static_cast<int>(totalPages) * dotSpacing + 16, dotsY,
               &fonts::efontTW_24_b, 1.0f, kColMuted);
}

void renderHome() {
  drawKawaiiBg();
  renderHomeHeader();

  // ---- LEFT SIDEBAR: Big Cute Mimi Bunny Mascot + Stats + Mistakes ----
  const int lx = 24;
  const int ly = 112;
  const int lw = 286;
  const int lh = 584;
  drawSoftCard(lx, ly, lw, lh, kColCard, kColCardBorder, 28, 3);
  renderHomeBunnyArea(false);

  // Audio Pack ready indicator badge
  if (audioPlayer.hasAudioPack()) {
    drawPill(lx + 20, ly + 290, lw - 40, 44, kColMintBg, kColMint, 16);
    drawTextCentered("SD 語音已就緒", lx + lw / 2, ly + 312,
                     &fonts::efontTW_24_b, 1.0f, kColMintDark);
  } else {
    drawPill(lx + 20, ly + 290, lw - 40, 44, kColHoneyBg, kColHoney, 16);
    drawTextCentered("無 SD 語音檔", lx + lw / 2, ly + 312,
                     &fonts::efontTW_24_b, 1.0f, 0x92400E);
  }

  // Mastered + Streak + XP cards
  drawPill(lx + 20, ly + 348, lw - 40, 56, kColBg, kColCardBorder, 16);
  drawTextCentered("熟記 " + String(store.totalMasteredCount()) + "/" + String(store.wordCount()),
                   lx + lw / 2, ly + 376, &fonts::efontTW_24_b, 1.15f, kColInk);

  drawPill(lx + 20, ly + 414, lw - 40, 56, kColHoneyBg, kColHoney, 16);
  drawTextCentered("連勝 " + String(store.streak()) + "  |  " + String(store.totalXp()) + " XP",
                   lx + lw / 2, ly + 442, &fonts::efontTW_24_b, 1.0f, 0x92400E);

  // Mistakes Review big candy button
  const size_t mistakes = store.mistakeWords().size();
  drawButton3D(lx + 20, ly + 486, lw - 40, 74,
               mistakes > 0 ? kColCoral : 0xE2D5DC,
               mistakes > 0 ? kColCoralDark : 0xC4B5BE, 20);
  drawTextCentered("錯題複習 (" + String(mistakes) + ")", lx + lw / 2, ly + 523,
                   &fonts::efontTW_24_b, 1.2f, 0xFFFFFF);
  if (mistakes > 0) {
    addHit(lx + 20, ly + 486, lw - 40, 74, kActMistakes);
  }

  renderHomeCarouselArea(false);
}

// ========================== SCREEN 2: UNIT HUB ==========================
void renderUnitHubHeader() {
  const trainer::UnitInfo& u = store.unit(activeUnitIdx);
  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 4, kScreenW, 4, rgb(kColCardBorder));

  drawButton3D(24, 16, 152, 56, kColPinkBg, kColPink, 18);
  drawTextCentered("< 主頁", 100, 44, &fonts::efontTW_24_b, 1.25f, kColPinkDark);
  addHit(24, 16, 152, 56, kActBackHome);

  drawTextLeft("Unit " + String(activeUnitIdx + 1) + "  " + u.titleZh,
               196, 46, &fonts::efontTW_24_b, 1.45f, kColInk);

  drawBatteryPill(894, 16, 178, 58);
  drawVolumePill(1086, 16, 170, 58);
}

void renderUnitHub() {
  drawKawaiiBg();
  renderUnitHubHeader();

  const trainer::UnitInfo& u = store.unit(activeUnitIdx);
  const auto uWords = store.wordsInUnit(activeUnitIdx);
  const size_t masteredW = store.masteredCountInUnit(activeUnitIdx);

  // Left: Cute Unit Summary + Big Bunny + Flashcard Big Action
  drawSoftCard(32, 114, 564, 580, kColCard, kColCardBorder, 28, 3);
  canvas.fillRoundRect(35, 117, 558, 138, 25, rgb(u.colorRgb));
  canvas.fillRect(35, 204, 558, 51, rgb(u.colorRgb));

  drawKawaiiBunny(114, 198, 34, true, false);
  drawTextLeft(u.titleZh, 172, 166, &fonts::efontTW_24_b, 1.95f, 0xFFFFFF);
  drawTextLeft(u.titleEn + "  (" + String(uWords.size()) + " 字)",
               174, 224, &fonts::efontTW_24_b, 1.1f, 0xFFF5F8);

  drawTextCentered("已熟記：" + String(masteredW) + " / " + String(uWords.size()) + " 字",
                   314, 296, &fonts::efontTW_24_b, 1.35f, kColInk);

  // Word preview chips (6 larger, readable chips)
  int chipX = 62;
  int chipY = 336;
  for (size_t i = 0; i < std::min<size_t>(uWords.size(), 6); ++i) {
    const String& w = store.word(uWords[i]).word;
    const int cw = 160;
    drawPill(chipX, chipY, cw, 52, kColBg, kColCardBorder, 16);
    drawTextCentered(w, chipX + cw / 2, chipY + 26, &fonts::FreeSansBold12pt7b, 0.95f, kColInk);
    chipX += cw + 12;
    if ((i + 1) % 3 == 0) {
      chipX = 62;
      chipY += 64;
    }
  }
  drawTextCentered("共 " + String(uWords.size()) + " 個單字與生活例句",
                   314, 488, &fonts::efontTW_24_b, 1.05f, kColMuted);

  drawButton3D(64, 528, 500, 134, kColSky, kColSkyDark, 24);
  drawSpeakerIcon(126, 595, 3, 0xFFFFFF);
  drawTextLeft("單字複習卡（點字發音）", 170, 574, &fonts::efontTW_24_b, 1.35f, 0xFFFFFF);
  drawTextLeft("標準語速 / 0.75x慢速 / 例句", 170, 624, &fonts::efontTW_24_b, 1.0f, 0xE0F2FE);
  addHit(64, 528, 500, 134, kActStartFlashcard);

  // Right: Duolingo-style Quiz Modes (larger text!)
  drawTextLeft("選擇闖關測驗（賺星星 XP！）", 632, 136, &fonts::efontTW_24_b, 1.35f, kColPinkDark);

  drawButton3D(632, 174, 616, 138, kColMint, kColMintDark, 24);
  drawStarIcon(694, 243, 24, kColHoney);
  drawTextLeft("綜合闖關測驗（推薦 10 題）", 744, 222, &fonts::efontTW_24_b, 1.42f, 0xFFFFFF);
  drawTextLeft("聽音 + 配對 + 例句選詞 + 拼字", 744, 274, &fonts::efontTW_24_b, 1.05f, 0xECFDF5);
  addHit(632, 174, 616, 138, kActStartQuiz, static_cast<int>(trainer::QuizMode::kMixed));

  struct ModeBtn {
    const char* title;
    const char* desc;
    uint32_t col;
    uint32_t dark;
    trainer::QuizMode mode;
  };
  const ModeBtn modes[4] = {
      {"聽音選字", "聽發音選單字", kColSky, kColSkyDark, trainer::QuizMode::kListening},
      {"中英配對", "4 選 1 快答", kColLav, kColLavDark, trainer::QuizMode::kChoice},
      {"例句選詞", "句子挖空選擇", kColPeach, kColPeachDark, trainer::QuizMode::kClozeChoice},
      {"例句拼字", "字母磚拼單字", kColPink, kColPinkDark, trainer::QuizMode::kClozeSpell},
  };

  for (int i = 0; i < 4; ++i) {
    const int col = i % 2;
    const int row = i / 2;
    const int bx = 632 + col * 316;
    const int by = 338 + row * 180;
    drawButton3D(bx, by, 300, 158, modes[i].col, modes[i].dark, 24);
    drawTextCentered(modes[i].title, bx + 150, by + 58, &fonts::efontTW_24_b, 1.55f, 0xFFFFFF);
    drawTextCentered(modes[i].desc, bx + 150, by + 116, &fonts::efontTW_24_b, 1.05f, 0xFFF5F8);
    addHit(bx, by, 300, 158, kActStartQuiz, static_cast<int>(modes[i].mode));
  }
}

// ========================== SCREEN 3: FLASHCARD (BIG READABLE FONTS) ==========================
void renderFlashcardHeader() {
  if (cardList.empty()) return;
  const trainer::WordEntry& w = store.word(cardList[cardPos]);
  const trainer::UnitInfo& u = store.unit(w.unitIndex);

  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 4, kScreenW, 4, rgb(kColCardBorder));

  drawButton3D(24, 16, 146, 56, kColPinkBg, kColPink, 18);
  drawTextCentered("< 返回", 97, 44, &fonts::efontTW_24_b, 1.25f, kColPinkDark);
  addHit(24, 16, 146, 56, isMistakeSession ? kActBackHome : kActBackUnit);

  drawTextLeft(u.titleZh, 188, 46, &fonts::efontTW_24_b, 1.35f, kColInk);

  drawPill(436, 16, 146, 58, kColBg, kColCardBorder, 18);
  drawTextCentered(String(cardPos + 1) + " / " + String(cardList.size()),
                   509, 45, &fonts::FreeSansBold12pt7b, 1.15f, kColPinkDark);

  drawPill(596, 16, 282, 58, hideChinese ? kColHoneyBg : kColBg,
           hideChinese ? kColHoney : kColCardBorder, 18);
  drawTextCentered(hideChinese ? "隱藏中文(開)" : "顯示中文",
                   737, 45, &fonts::efontTW_24_b, 1.15f, hideChinese ? 0x92400E : kColMuted);
  addHit(596, 16, 282, 58, kActToggleHideZh);

  drawBatteryPill(894, 16, 178, 58);
  drawVolumePill(1086, 16, 170, 58);
}

void renderFlashcard() {
  drawKawaiiBg();
  if (cardList.empty()) return;
  renderFlashcardHeader();

  const size_t wordIdx = cardList[cardPos];
  const trainer::WordEntry& w = store.word(wordIdx);
  const trainer::WordProgress& p = store.progress(wordIdx);
  const trainer::UnitInfo& u = store.unit(w.unitIndex);

  const int cx = 48;
  const int cy = 110;
  const int cw = kScreenW - 96;
  const int ch = 484;
  drawSoftCard(cx, cy, cw, ch, kColCard, kColCardBorder, 30, 3);

  const bool isMastered = (p.mastery >= 3);
  drawPill(cx + 28, cy + 22, 192, 54,
           isMastered ? kColMintBg : kColPinkBg,
           isMastered ? kColMint : kColPink, 18);
  if (isMastered) drawStarIcon(cx + 56, cy + 49, 12, kColMintDark);
  drawTextCentered(isMastered ? "已熟記！" : "學習中",
                   cx + (isMastered ? 136 : 124), cy + 49, &fonts::efontTW_24_b, 1.15f,
                   isMastered ? kColMintDark : kColPinkDark);

  drawButton3D(cx + cw - 462, cy + 18, 214, 62, kColSky, kColSkyDark, 20);
  drawSpeakerIcon(cx + cw - 426, cy + 49, 2, 0xFFFFFF);
  drawTextLeft("標準發音", cx + cw - 394, cy + 49, &fonts::efontTW_24_b, 1.18f, 0xFFFFFF);
  addHit(cx + cw - 462, cy + 18, 214, 62, kActPlayWord);

  drawButton3D(cx + cw - 232, cy + 18, 204, 62, kColLav, kColLavDark, 20);
  drawTextCentered("0.75x 慢速", cx + cw - 130, cy + 49, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
  addHit(cx + cw - 232, cy + 18, 204, 62, kActPlaySlow);

  // HUGE Crystal-Clear English Word
  const float wordScale = (w.word.length() > 10) ? 1.85f : 2.35f;
  drawTextCentered(w.word, kScreenW / 2, cy + 150, &fonts::FreeSansBold24pt7b, wordScale, kColInk);
  addHit(cx + 100, cy + 86, cw - 200, 120, kActPlayWord);

  // Big Chinese Meaning Pill
  if (!hideChinese || revealedChinese) {
    drawPill(kScreenW / 2 - 280, cy + 216, 560, 72, kColBg, u.colorRgb, 20);
    drawTextCentered("(" + w.pos + ")  " + w.zh, kScreenW / 2, cy + 252,
                     &fonts::efontTW_24_b, 1.72f, kColInk);
  } else {
    drawPill(kScreenW / 2 - 280, cy + 216, 560, 72, kColHoneyBg, kColHoney, 20);
    drawTextCentered("點這裡偷看中文意思～", kScreenW / 2, cy + 252,
                     &fonts::efontTW_24_b, 1.35f, 0x92400E);
    addHit(kScreenW / 2 - 280, cy + 216, 560, 72, kActToggleHideZh, 1);
  }

  // Big Example Sentence Box
  const int sx = cx + 32;
  const int sy = cy + 306;
  const int sw = cw - 64;
  const int sh = 152;
  drawPill(sx, sy, sw, sh, kColSkyBg, kColSky, 22);
  drawSpeakerIcon(sx + 44, sy + 52, 3, kColSkyDark);
  drawWrappedEnglish(w.sentence, sx + sw / 2 + 24, sy + 58, sw - 120, 40,
                     &fonts::FreeSansBold18pt7b, 1.05f, kColInk);
  if (!hideChinese || revealedChinese) {
    drawTextCentered(w.sentenceZh, sx + sw / 2, sy + 122, &fonts::efontTW_24_b, 1.2f, kColMuted);
  }
  addHit(sx, sy, sw, sh, kActPlaySentence);

  // Bottom Navigation Bar (large text!)
  const int by = 612;
  drawButton3D(48, by, 280, 84, kColCard, kColShadow, 22);
  drawTextCentered("< 上一個", 188, by + 42, &fonts::efontTW_24_b, 1.4f, kColInk);
  addHit(48, by, 280, 84, kActPrevCard);

  drawButton3D(356, by, 568, 84,
               isMastered ? kColPeach : kColMint,
               isMastered ? kColPeachDark : kColMintDark, 22);
  drawTextCentered(isMastered ? "標記還不熟（再練）" : "我背起來了！（已熟記）",
                   640, by + 42, &fonts::efontTW_24_b, 1.38f, 0xFFFFFF);
  addHit(356, by, 568, 84, kActToggleMastered);

  drawButton3D(952, by, 280, 84, kColPink, kColPinkDark, 22);
  drawTextCentered("下一個 >", 1092, by + 42, &fonts::efontTW_24_b, 1.4f, 0xFFFFFF);
  addHit(952, by, 280, 84, kActNextCard);
}

// ========================== SCREEN 4: QUIZ (ENLARGED FONTS) ==========================
void renderQuizHeader() {
  if (!quiz.isActive()) return;
  const trainer::QuizQuestion& q = quiz.current();

  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 4, kScreenW, 4, rgb(kColCardBorder));

  drawButton3D(24, 16, 118, 56, kColPinkBg, kColPink, 18);
  drawTextCentered("離開", 83, 44, &fonts::efontTW_24_b, 1.2f, kColPinkDark);
  addHit(24, 16, 118, 56, isMistakeSession ? kActBackHome : kActBackUnit);

  const int barX = 160;
  const int barW = 390;
  canvas.fillRoundRect(barX, 29, barW, 30, 15, rgb(0xF8E4EE));
  const int progW = std::max(30, static_cast<int>((barW * quiz.currentNumber()) /
                                                  std::max<size_t>(1, quiz.totalQuestions())));
  canvas.fillRoundRect(barX, 29, progW, 30, 15, rgb(kColPink));
  drawTextCentered(String(quiz.currentNumber()) + " / " + String(quiz.totalQuestions()),
                   barX + barW / 2, 44, &fonts::FreeSansBold12pt7b, 0.95f, 0xFFFFFF);

  if (quiz.combo() >= 2) {
    drawPill(566, 18, 154, 52, kColHoneyBg, kColHoney, 16);
    drawTextCentered("連對 x" + String(quiz.combo()), 643, 44, &fonts::efontTW_24_b, 1.1f, 0xB45309);
  } else if (q.isRetry) {
    drawPill(566, 18, 154, 52, kColCoralBg, kColCoral, 16);
    drawTextCentered("錯題重練", 643, 44, &fonts::efontTW_24_b, 1.05f, kColCoralDark);
  }

  for (uint8_t h = 0; h < quiz.maxHearts(); ++h) {
    drawHeartIcon(752 + h * 42, 44, 15, h < quiz.hearts() ? kColCoral : 0xF3E4EC);
  }

  drawBatteryPill(962, 16, 154, 58);
  drawVolumePill(1126, 16, 134, 58);
}

void renderQuiz() {
  drawKawaiiBg();
  if (!quiz.isActive()) return;
  renderQuizHeader();

  const trainer::QuizQuestion& q = quiz.current();
  const trainer::WordEntry& w = store.word(q.wordIdx);

  const char* promptTitle = "";
  switch (q.kind) {
    case trainer::QuestionKind::kListenPickWord:
      promptTitle = "聽英文發音，選出正確的單字！";
      break;
    case trainer::QuestionKind::kEnToZh:
      promptTitle = "這個英文單字是什麼意思？";
      break;
    case trainer::QuestionKind::kZhToEn:
      promptTitle = "選出對應的英文單字！";
      break;
    case trainer::QuestionKind::kClozeChoice:
      promptTitle = "例句填空：選出最適合填入空格的單字！";
      break;
    case trainer::QuestionKind::kClozeSpell:
      promptTitle = "例句拼字：點選下方字母拼出單字！";
      break;
  }
  drawTextLeft(promptTitle, 48, 120, &fonts::efontTW_24_b, 1.3f, kColPinkDark);

  // Prompt Card
  if (q.kind == trainer::QuestionKind::kListenPickWord) {
    drawSoftCard(48, 148, kScreenW - 96, 166, kColCard, kColCardBorder, 26, 3);
    drawButton3D(250, 178, 380, 106, kColSky, kColSkyDark, 24);
    drawSpeakerIcon(316, 231, 3, 0xFFFFFF);
    drawTextLeft("點我再聽一次", 366, 231, &fonts::efontTW_24_b, 1.45f, 0xFFFFFF);
    addHit(250, 178, 380, 106, kActPlayWord);

    drawButton3D(666, 178, 350, 106, kColLav, kColLavDark, 24);
    drawTextCentered("0.75x 慢速播放", 841, 231, &fonts::efontTW_24_b, 1.38f, 0xFFFFFF);
    addHit(666, 178, 350, 106, kActPlaySlow);
  } else if (q.kind == trainer::QuestionKind::kEnToZh) {
    drawSoftCard(48, 148, kScreenW - 96, 166, kColCard, kColCardBorder, 26, 3);
    drawTextCentered(w.word, kScreenW / 2 - 48, 218, &fonts::FreeSansBold24pt7b, 1.95f, kColInk);
    drawTextCentered("(" + w.pos + ")", kScreenW / 2 - 48, 282, &fonts::efontTW_24_b, 1.15f, kColMuted);
    drawButton3D(kScreenW - 270, 188, 190, 84, kColSky, kColSkyDark, 20);
    drawSpeakerIcon(kScreenW - 230, 230, 2, 0xFFFFFF);
    drawTextLeft("發音", kScreenW - 196, 230, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
    addHit(kScreenW - 270, 188, 190, 84, kActPlayWord);
  } else if (q.kind == trainer::QuestionKind::kZhToEn) {
    drawSoftCard(48, 148, kScreenW - 96, 166, kColCard, kColCardBorder, 26, 3);
    drawTextCentered(w.zh, kScreenW / 2, 218, &fonts::efontTW_24_b, 2.3f, kColInk);
    drawTextCentered("詞性：" + w.pos, kScreenW / 2, 282, &fonts::efontTW_24_b, 1.15f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeChoice) {
    drawSoftCard(48, 148, kScreenW - 96, 166, kColCard, kColCardBorder, 26, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2, 206, kScreenW - 180, 44,
                       &fonts::FreeSansBold18pt7b, 1.12f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh, kScreenW / 2, 280, &fonts::efontTW_24_b, 1.2f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeSpell) {
    drawSoftCard(48, 144, kScreenW - 96, 144, kColCard, kColCardBorder, 26, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2 - 58, 194, kScreenW - 320, 40,
                       &fonts::FreeSansBold18pt7b, 0.98f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh + "（" + w.zh + "）",
                     kScreenW / 2 - 58, 256, &fonts::efontTW_24_b, 1.15f, kColMuted);
    drawButton3D(kScreenW - 246, 174, 170, 80, kColSky, kColSkyDark, 18);
    drawSpeakerIcon(kScreenW - 210, 214, 2, 0xFFFFFF);
    drawTextLeft("聽音", kScreenW - 180, 214, &fonts::efontTW_24_b, 1.18f, 0xFFFFFF);
    addHit(kScreenW - 246, 174, 170, 80, kActPlayWord);
  }

  // Answer Area
  if (q.kind != trainer::QuestionKind::kClozeSpell) {
    const int optW = 574;
    const int optH = 108;
    const int gapX = 36;
    const int gapY = 22;
    const int startX = 48;
    const int startY = 338;

    for (int i = 0; i < 4; ++i) {
      const int col = i % 2;
      const int row = i / 2;
      const int bx = startX + col * (optW + gapX);
      const int by = startY + row * (optH + gapY);

      uint32_t face = kColCard;
      uint32_t shadow = kColShadow;
      uint32_t ink = kColInk;

      if (quiz.hasAnsweredCurrent()) {
        if (i == q.correctOption) {
          face = kColMint;
          shadow = kColMintDark;
          ink = 0xFFFFFF;
        } else if (i == quiz.selectedOption()) {
          face = kColCoral;
          shadow = kColCoralDark;
          ink = 0xFFFFFF;
        }
      }

      drawButton3D(bx, by, optW, optH, face, shadow, 24);
      if (q.kind == trainer::QuestionKind::kEnToZh) {
        drawTextCentered(q.options[i], bx + optW / 2, by + optH / 2,
                         &fonts::efontTW_24_b, 1.65f, ink);
      } else {
        drawTextCentered(q.options[i], bx + optW / 2, by + optH / 2,
                         &fonts::FreeSansBold18pt7b, 1.32f, ink);
      }

      if (!quiz.hasAnsweredCurrent()) {
        addHit(bx, by, optW, optH, kActQuizOption, i);
      }
    }
  } else {
    const String typed = quiz.currentTypedWord(store);
    drawPill(170, 300, 940, 76, kColCard, kColPink, 20);
    drawTextCentered(typed, kScreenW / 2, 338, &fonts::FreeSansBold24pt7b, 1.3f, kColInk);

    const size_t nTiles = q.tileChars.size();
    const int tileW = 108;
    const int tileH = 74;
    const int tGap = 14;
    for (size_t i = 0; i < nTiles; ++i) {
      const int row = static_cast<int>(i / 8);
      const int col = static_cast<int>(i % 8);
      const int rowCount = (row == 0) ? std::min<int>(8, static_cast<int>(nTiles))
                                      : static_cast<int>(nTiles) - 8;
      const int rowW = rowCount * tileW + (rowCount - 1) * tGap;
      const int startX = (kScreenW - rowW) / 2;
      const int tx = startX + col * (tileW + tGap);
      const int ty = 394 + row * (tileH + 14);

      if (q.tileUsed[i]) {
        drawPill(tx, ty, tileW, tileH, 0xF3E4EC, kColCardBorder, 16);
      } else {
        drawButton3D(tx, ty, tileW, tileH, kColCard, kColShadow, 18);
        String ch(q.tileChars[i]);
        drawTextCentered(ch, tx + tileW / 2, ty + tileH / 2,
                         &fonts::FreeSansBold18pt7b, 1.25f, kColInk);
        if (!quiz.hasAnsweredCurrent()) {
          addHit(tx, ty, tileW, tileH, kActQuizTile, static_cast<int>(i));
        }
      }
    }

    if (!quiz.hasAnsweredCurrent()) {
      const int ay = 582;
      drawButton3D(170, ay, 224, 78, kColCard, kColShadow, 20);
      drawTextCentered("退格 <-", 282, ay + 39, &fonts::efontTW_24_b, 1.3f, kColInk);
      addHit(170, ay, 224, 78, kActQuizBackspace);

      drawButton3D(414, ay, 224, 78, kColCard, kColShadow, 20);
      drawTextCentered("全部清除", 526, ay + 39, &fonts::efontTW_24_b, 1.3f, kColMuted);
      addHit(414, ay, 224, 78, kActQuizClear);

      const bool ready = quiz.canSubmitSpelling();
      drawButton3D(662, ay, 448, 78, ready ? kColMint : 0xE2D5DC,
                   ready ? kColMintDark : 0xC4B5BE, 20);
      drawTextCentered("確認答案", 886, ay + 39, &fonts::efontTW_24_b, 1.45f, 0xFFFFFF);
      if (ready) {
        addHit(662, ay, 448, 78, kActQuizCheckSpell);
      }
    }
  }

  // Bottom Feedback Banner
  if (quiz.hasAnsweredCurrent()) {
    const bool ok = quiz.lastAnswerCorrect();
    const int fy = 572;
    canvas.fillRect(0, fy, kScreenW, kScreenH - fy, rgb(ok ? kColMintBg : kColCoralBg));
    canvas.fillRect(0, fy, kScreenW, 5, rgb(ok ? kColMint : kColCoral));

    drawKawaiiBunny(66, fy + 86, 28, ok, ok);

    if (ok) {
      drawTextLeft("太棒了！答對囉！ (+10 XP)", 120, fy + 46,
                   &fonts::efontTW_24_b, 1.48f, kColMintDark);
      drawTextLeft(w.word + "  =  " + w.zh, 120, fy + 104,
                   &fonts::efontTW_24_b, 1.25f, kColInk);
    } else {
      drawTextLeft("答案：" + w.word + " (" + w.zh + ")", 120, fy + 46,
                   &fonts::efontTW_24_b, 1.42f, kColCoralDark);
      drawTextLeft("已加入錯題重練，稍後再挑戰一次！", 120, fy + 104,
                   &fonts::efontTW_24_b, 1.12f, kColInk);
    }

    const bool isCloze = (q.kind == trainer::QuestionKind::kClozeChoice ||
                          q.kind == trainer::QuestionKind::kClozeSpell);
    drawButton3D(720, fy + 34, 232, 80, kColSky, kColSkyDark, 20);
    drawSpeakerIcon(756, fy + 74, 2, 0xFFFFFF);
    drawTextLeft(isCloze ? "聽例句" : "聽發音", 788, fy + 74,
                 &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
    addHit(720, fy + 34, 232, 80, isCloze ? kActPlaySentence : kActPlayWord);

    drawButton3D(972, fy + 34, 276, 80, ok ? kColMint : kColCoral,
                 ok ? kColMintDark : kColCoralDark, 20);
    drawTextCentered("下一題 >", 1110, fy + 74, &fonts::efontTW_24_b, 1.4f, 0xFFFFFF);
    addHit(972, fy + 34, 276, 80, kActQuizNext);
  }
}

// ========================== SCREEN 5: RESULT ==========================
void renderResult() {
  drawKawaiiBg();
  const bool passed = quiz.passed();
  const int acc = quiz.answeredCount() > 0
                      ? static_cast<int>((quiz.correctCount() * 100) / quiz.answeredCount())
                      : 0;
  const int stars = !passed ? 0 : (acc >= 90 ? 3 : (acc >= 70 ? 2 : 1));

  drawSoftCard(140, 56, 1000, 608, kColCard, kColCardBorder, 32, 4);
  canvas.fillRoundRect(144, 60, 992, 152, 28, rgb(passed ? kColPink : kColPeach));
  canvas.fillRect(144, 168, 992, 44, rgb(passed ? kColPink : kColPeach));

  drawKawaiiBunny(256, 150, 40, passed, passed);
  drawTextLeft(passed ? "太厲害了！闖關成功！" : "愛心用完囉！下次一定行！",
               334, 138, &fonts::efontTW_24_b, 1.8f, 0xFFFFFF);

  for (int i = 0; i < 3; ++i) {
    drawStarIcon(kScreenW / 2 - 108 + i * 108, 282, 36, i < stars ? kColHoney : 0xF3E4EC);
  }

  struct StatBox {
    const char* label;
    String value;
    uint32_t col;
  };
  const StatBox stats[3] = {
      {"答對率", String(acc) + "%", kColSkyDark},
      {"獲得 XP", "+" + String(quiz.sessionXp()), kColMintDark},
      {"最高連對", String(quiz.maxCombo()) + " 題", kColLavDark},
  };

  for (int i = 0; i < 3; ++i) {
    const int sx = 204 + i * 298;
    drawPill(sx, 344, 272, 144, kColBg, stats[i].col, 22);
    drawTextCentered(stats[i].label, sx + 136, 386, &fonts::efontTW_24_b, 1.2f, kColMuted);
    drawTextCentered(stats[i].value, sx + 136, 446, &fonts::efontTW_24_b, 1.75f, stats[i].col);
  }

  drawButton3D(220, 528, 380, 96, kColSky, kColSkyDark, 24);
  drawTextCentered("再挑戰一次", 410, 576, &fonts::efontTW_24_b, 1.48f, 0xFFFFFF);
  addHit(220, 528, 380, 96, kActRetryQuiz);

  drawButton3D(680, 528, 380, 96, kColPink, kColPinkDark, 24);
  drawTextCentered("回到單元主頁", 870, 576, &fonts::efontTW_24_b, 1.48f, 0xFFFFFF);
  addHit(680, 528, 380, 96, kActBackHome);
}

// ========================== OVERLAY MODALS (VOLUME / SETTINGS / BOOKSHELF) ==========================
void drawTenStepRow(int x, int y, int currentVal, bool allowZero,
                    uint32_t activeCol, uint32_t activeDark,
                    ActionId setAct, ActionId stepAct) {
  drawButton3D(x, y, 76, 76, kColCard, kColShadow, 18);
  drawTextCentered("-", x + 38, y + 38, &fonts::FreeSansBold24pt7b, 1.1f, kColInk);
  addHit(x, y, 76, 76, stepAct, -1);

  const int barsX = x + 92;
  const int barW = 58;
  const int gap = 10;
  for (int i = 1; i <= 10; ++i) {
    const int bx = barsX + (i - 1) * (barW + gap);
    const bool lit = (i <= currentVal);
    const int barH = 40 + (i * 3);
    const int by = y + 76 - barH;
    canvas.fillRoundRect(bx, by, barW, barH, 10, rgb(lit ? activeCol : 0xF3E4EC));
    canvas.drawRoundRect(bx, by, barW, barH, 10, rgb(lit ? activeDark : kColCardBorder));
    drawTextCentered(String(i), bx + barW / 2, by + barH / 2,
                     &fonts::FreeSansBold12pt7b, 0.9f, lit ? 0xFFFFFF : kColMuted);
    addHit(bx, y, barW, 80, setAct, i);
  }

  const int plusX = barsX + 10 * (barW + gap) + 6;
  drawButton3D(plusX, y, 76, 76, kColCard, kColShadow, 18);
  drawTextCentered("+", plusX + 38, y + 38, &fonts::FreeSansBold24pt7b, 1.1f, kColInk);
  addHit(plusX, y, 76, 76, stepAct, +1);

  if (allowZero) {
    const int muteX = plusX + 90;
    const bool isMuted = (currentVal == 0);
    drawButton3D(muteX, y, 102, 76, isMuted ? kColCoral : kColPinkBg,
                 isMuted ? kColCoralDark : kColPink, 18);
    drawTextCentered("靜音", muteX + 51, y + 38, &fonts::efontTW_24_b, 1.15f,
                     isMuted ? 0xFFFFFF : kColPinkDark);
    addHit(muteX, y, 102, 76, setAct, 0);
  }
}

void renderModalOverlay() {
  if (activeModal == OverlayModal::kNone) return;

  hitZones.clear();
  addHit(0, 0, kScreenW, kScreenH, kActCloseModal);

  if (activeModal == OverlayModal::kVolume) {
    const int mx = 96;
    const int my = 164;
    const int mw = 1088;
    const int mh = 368;
    drawSoftCard(mx, my, mw, mh, kColCard, kColSky, 32, 4);
    addHit(mx, my, mw, mh, kActNone);

    drawSpeakerIcon(mx + 56, my + 60, 3, kColSkyDark);
    const uint8_t vol = store.volumeStep();
    drawTextLeft("音量調整（10 格）：" + (vol == 0 ? String("靜音") : (String(vol) + " / 10")),
                 mx + 100, my + 60, &fonts::efontTW_24_b, 1.5f, kColInk);

    drawTenStepRow(mx + 42, my + 132, vol, true, kColSky, kColSkyDark,
                   kActSetVolume, kActStepVolume);

    drawButton3D(kScreenW / 2 - 160, my + 254, 320, 82, kColPink, kColPinkDark, 22);
    drawTextCentered("完成並記憶", kScreenW / 2, my + 295, &fonts::efontTW_24_b, 1.38f, 0xFFFFFF);
    addHit(kScreenW / 2 - 160, my + 254, 320, 82, kActCloseModal);
  } else if (activeModal == OverlayModal::kSettings) {
    const int mx = 96;
    const int my = 46;
    const int mw = 1088;
    const int mh = 628;
    drawSoftCard(mx, my, mw, mh, kColCard, kColPink, 32, 4);
    addHit(mx, my, mw, mh, kActNone);

    canvas.fillRoundRect(mx + 4, my + 4, mw - 8, 76, 28, rgb(kColPink));
    canvas.fillRect(mx + 4, my + 52, mw - 8, 28, rgb(kColPink));
    drawGearIcon(mx + 50, my + 42, 14, 0xFFFFFF);
    drawTextLeft("系統設定（調整後自動記憶）", mx + 82, my + 42,
                 &fonts::efontTW_24_b, 1.45f, 0xFFFFFF);

    // Row 1: Brightness (10 steps)
    const uint8_t bri = store.brightnessStep();
    drawSunIcon(mx + 54, my + 118, 15, kColPeach);
    drawTextLeft("螢幕亮度：" + String(bri * 10) + "%（第 " + String(bri) + " / 10 格）",
                 mx + 90, my + 118, &fonts::efontTW_24_b, 1.32f, kColInk);
    drawTenStepRow(mx + 76, my + 150, bri, false, kColPeach, kColPeachDark,
                   kActSetBrightness, kActStepBrightness);

    // Row 2: Volume (10 steps)
    const uint8_t vol = store.volumeStep();
    drawSpeakerIcon(mx + 54, my + 272, 2, kColSkyDark);
    drawTextLeft("喇叭音量：" + (vol == 0 ? String("靜音") : (String(vol) + " / 10 格")),
                 mx + 90, my + 272, &fonts::efontTW_24_b, 1.32f, kColInk);
    drawTenStepRow(mx + 42, my + 304, vol, true, kColSky, kColSkyDark,
                   kActSetVolume, kActStepVolume);

    // Row 3: Auto-Rotate Toggle + Manual 180-deg Flip
    const bool autoRot = store.autoRotate();
    drawButton3D(mx + 64, my + 414, 460, 78,
                 autoRot ? kColLav : 0xE2D5DC,
                 autoRot ? kColLavDark : 0xC4B5BE, 20);
    drawTextCentered(autoRot ? "陀螺儀自動旋轉：開" : "陀螺儀自動旋轉：關",
                     mx + 294, my + 453, &fonts::efontTW_24_b, 1.28f, 0xFFFFFF);
    addHit(mx + 64, my + 414, 460, 78, kActToggleAutoRotate);

    drawButton3D(mx + 564, my + 414, 460, 78, kColSky, kColSkyDark, 20);
    drawTextCentered("手動翻轉螢幕 180 度", mx + 794, my + 453,
                     &fonts::efontTW_24_b, 1.28f, 0xFFFFFF);
    addHit(mx + 564, my + 414, 460, 78, kActManualFlip);

    // Done button
    drawButton3D(kScreenW / 2 - 170, my + 520, 340, 80, kColMint, kColMintDark, 22);
    drawTextCentered("完成並記憶設定", kScreenW / 2, my + 560, &fonts::efontTW_24_b, 1.38f, 0xFFFFFF);
    addHit(kScreenW / 2 - 170, my + 520, 340, 80, kActCloseModal);
  } else if (activeModal == OverlayModal::kBookshelf) {
    const int mx = 110;
    const int my = 76;
    const int mw = 1060;
    const int mh = 568;
    drawSoftCard(mx, my, mw, mh, kColCard, kColLav, 32, 4);
    addHit(mx, my, mw, mh, kActNone);

    canvas.fillRoundRect(mx + 4, my + 4, mw - 8, 80, 28, rgb(kColLav));
    canvas.fillRect(mx + 4, my + 54, mw - 8, 30, rgb(kColLav));
    drawStarIcon(mx + 48, my + 44, 14, kColHoney);
    drawTextLeft("課程書架（切換年級 / 教科書版本）", mx + 80, my + 44,
                 &fonts::efontTW_24_b, 1.45f, 0xFFFFFF);

    const size_t nPacks = std::min<size_t>(store.packCount(), 4);
    for (size_t i = 0; i < nPacks; ++i) {
      const auto& pk = store.pack(i);
      const bool selected = (i == store.activePackIndex());
      const int col = static_cast<int>(i % 2);
      const int row = static_cast<int>(i / 2);
      const int px = mx + 36 + col * 504;
      const int py = my + 108 + row * 144;
      const int pw = 484;
      const int ph = 124;

      drawSoftCard(px, py, pw, ph, selected ? kColPinkBg : kColBg,
                   selected ? kColPink : kColCardBorder, 22, 3);
      drawTextLeft(pk.titleZh, px + 26, py + 44, &fonts::efontTW_24_b, 1.4f,
                   selected ? kColPinkDark : kColInk);
      drawTextLeft(pk.subtitle, px + 26, py + 90, &fonts::efontTW_24_b, 1.0f, kColMuted);
      if (selected) {
        drawPill(px + pw - 126, py + 20, 106, 40, kColPink, kColPinkDark, 14);
        drawTextCentered("使用中", px + pw - 73, py + 40, &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
      }
      addHit(px, py, pw, ph, kActSelectPack, static_cast<int>(i));
    }

    drawPill(mx + 36, my + 398, mw - 72, 62, kColSkyBg, kColSky, 18);
    drawTextCentered("擴充提示：將小六 / 康軒 / 翰林 / 何嘉仁教材放進 SD 卡 /english_trainer/ 即自動顯示！",
                     kScreenW / 2, my + 429, &fonts::efontTW_24_b, 0.98f, kColSkyDark);

    drawButton3D(kScreenW / 2 - 140, my + 474, 280, 74, kColPink, kColPinkDark, 20);
    drawTextCentered("關閉書架", kScreenW / 2, my + 511, &fonts::efontTW_24_b, 1.32f, 0xFFFFFF);
    addHit(kScreenW / 2 - 140, my + 474, 280, 74, kActCloseModal);
  }
}

void renderFullScreen() {
  hitZones.clear();
  M5.Display.startWrite();
  switch (currentScreen) {
    case Screen::kHome:
      renderHome();
      break;
    case Screen::kUnitHub:
      renderUnitHub();
      break;
    case Screen::kFlashcard:
      renderFlashcard();
      break;
    case Screen::kQuiz:
      renderQuiz();
      break;
    case Screen::kResult:
      renderResult();
      break;
  }
  if (activeModal != OverlayModal::kNone) {
    renderModalOverlay();
  }
  M5.Display.endWrite();
  dirtyMode = DirtyMode::kNone;
  headerBatteryDirty = false;
}

void renderModalOnly() {
  if (activeModal == OverlayModal::kNone) {
    renderFullScreen();
    return;
  }
  M5.Display.startWrite();
  renderModalOverlay();
  M5.Display.endWrite();
  dirtyMode = DirtyMode::kNone;
}

void renderHomeCarouselPartial() {
  if (currentScreen != Screen::kHome || activeModal != OverlayModal::kNone) {
    renderFullScreen();
    return;
  }
  // Remove old right-side carousel hit zones while keeping header & left sidebar hit zones intact
  hitZones.erase(
      std::remove_if(hitZones.begin(), hitZones.end(), [](const HitZone& hz) {
        return hz.id == kActOpenUnit || hz.id == kActHomePrevPage ||
               hz.id == kActHomeNextPage || hz.id == kActHomeGotoPage;
      }),
      hitZones.end());

  M5.Display.startWrite();
  renderHomeCarouselArea(true);
  M5.Display.endWrite();
  dirtyMode = DirtyMode::kNone;
}

void renderHomeBunnyPartial() {
  if (currentScreen != Screen::kHome || activeModal != OverlayModal::kNone) {
    renderFullScreen();
    return;
  }
  M5.Display.startWrite();
  renderHomeBunnyArea(true);
  M5.Display.endWrite();
  dirtyMode = DirtyMode::kNone;
}

void renderHeaderBatteryPartial() {
  headerBatteryDirty = false;
  if (activeModal != OverlayModal::kNone || currentScreen == Screen::kResult) {
    return;
  }
  M5.Display.startWrite();
  switch (currentScreen) {
    case Screen::kHome:
      drawBatteryPill(706, 16, 178, 58);
      break;
    case Screen::kUnitHub:
    case Screen::kFlashcard:
      drawBatteryPill(894, 16, 178, 58);
      break;
    case Screen::kQuiz:
      drawBatteryPill(962, 16, 154, 58);
      break;
    default:
      break;
  }
  M5.Display.endWrite();
}

void applyScreenRotation(uint8_t newRot, bool savePref) {
  if (newRot != 1 && newRot != 3) return;
  if (newRot == currentRot) return;
  currentRot = newRot;
  if (savePref) {
    store.setScreenRotation(currentRot);
  }
  // Hide brief clear during 180-deg flip, redraw cleanly, then restore brightness
  M5.Display.setBrightness(0);
  M5.Display.setRotation(currentRot);
  renderFullScreen();
  M5.Display.setBrightness(store.brightnessPwm());
}

void pollAutoRotate(uint32_t nowMs) {
  if (!store.autoRotate() || !M5.Imu.isEnabled()) return;
  if ((nowMs - lastImuPollMs) < kImuPollMs) return;
  lastImuPollMs = nowMs;

  float ax = 0.0f, ay = 0.0f, az = 0.0f;
  if (!M5.Imu.getAccel(&ax, &ay, &az)) return;

  // Ignore when tablet is lying nearly flat on a desk
  if (std::fabs(az) > 0.78f) {
    pendingRotStreak = 0;
    return;
  }

  // Landscape orientation on Tab5 (native portrait 720x1280): gravity aligns along X axis
  uint8_t detected = currentRot;
  if (ax > 0.58f) {
    detected = 3;
  } else if (ax < -0.58f) {
    detected = 1;
  } else {
    pendingRotStreak = 0;
    return;
  }

  if (detected != currentRot) {
    if (detected == pendingRot) {
      if (++pendingRotStreak >= 2) {
        pendingRotStreak = 0;
        applyScreenRotation(detected, true);
      }
    } else {
      pendingRot = detected;
      pendingRotStreak = 1;
    }
  } else {
    pendingRotStreak = 0;
  }
}

void openFlashcardsForActiveUnit() {
  cardList = isMistakeSession ? store.mistakeWords() : store.wordsInUnit(activeUnitIdx);
  if (cardList.empty()) {
    currentScreen = Screen::kHome;
    dirtyMode = DirtyMode::kFull;
    return;
  }
  cardPos = 0;
  revealedChinese = false;
  currentScreen = Screen::kFlashcard;
  dirtyMode = DirtyMode::kFull;
  audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
}

void startQuizWithMode(trainer::QuizMode mode) {
  lastQuizMode = mode;
  auto pool = isMistakeSession ? store.mistakeWords() : store.wordsInUnit(activeUnitIdx);
  if (pool.empty()) {
    currentScreen = Screen::kHome;
    dirtyMode = DirtyMode::kFull;
    return;
  }
  quiz.startSession(store, pool, mode, 10);
  currentScreen = Screen::kQuiz;
  dirtyMode = DirtyMode::kFull;
  if (quiz.isActive() && quiz.current().kind == trainer::QuestionKind::kListenPickWord) {
    audioPlayer.playWord(store.word(quiz.current().wordIdx).id, false);
  }
}

void applyVolume(int nextVol) {
  if (nextVol < 0) nextVol = 0;
  if (nextVol > 10) nextVol = 10;
  store.setVolumeStep(static_cast<uint8_t>(nextVol));
  audioPlayer.setVolumeStep(static_cast<uint8_t>(nextVol));
  if (nextVol > 0) {
    audioPlayer.playSfxOk();
  } else {
    audioPlayer.stop();
  }
  dirtyMode = (activeModal != OverlayModal::kNone) ? DirtyMode::kModalOnly : DirtyMode::kFull;
}

void applyBrightness(int nextBri) {
  if (nextBri < 1) nextBri = 1;
  if (nextBri > 10) nextBri = 10;
  store.setBrightnessStep(static_cast<uint8_t>(nextBri));
  M5.Display.setBrightness(store.brightnessPwm());
  dirtyMode = (activeModal != OverlayModal::kNone) ? DirtyMode::kModalOnly : DirtyMode::kFull;
}

void handleAction(const HitZone& hit) {
  const auto act = static_cast<ActionId>(hit.id);
  switch (act) {
    case kActNone:
      break;
    case kActOpenVolumeModal:
      activeModal = OverlayModal::kVolume;
      dirtyMode = DirtyMode::kModalOnly;
      break;
    case kActOpenSettingsModal:
      activeModal = OverlayModal::kSettings;
      dirtyMode = DirtyMode::kModalOnly;
      break;
    case kActOpenBookshelfModal:
      activeModal = OverlayModal::kBookshelf;
      dirtyMode = DirtyMode::kModalOnly;
      break;
    case kActSelectPack:
      if (store.selectPack(static_cast<size_t>(hit.arg))) {
        audioPlayer.setAudioBaseDir(store.activePack().audioDir);
        homePage = 0;
        activeUnitIdx = 0;
        activeModal = OverlayModal::kNone;
        audioPlayer.playSfxOk();
        dirtyMode = DirtyMode::kFull;
      }
      break;
    case kActCloseModal:
      activeModal = OverlayModal::kNone;
      store.flushIfNeeded(millis(), true);
      dirtyMode = DirtyMode::kFull;
      break;
    case kActSetVolume:
      applyVolume(hit.arg);
      break;
    case kActStepVolume:
      applyVolume(static_cast<int>(store.volumeStep()) + hit.arg);
      break;
    case kActSetBrightness:
      applyBrightness(hit.arg);
      break;
    case kActStepBrightness:
      applyBrightness(static_cast<int>(store.brightnessStep()) + hit.arg);
      break;
    case kActToggleAutoRotate:
      store.setAutoRotate(!store.autoRotate());
      audioPlayer.playSfxOk();
      dirtyMode = DirtyMode::kModalOnly;
      break;
    case kActManualFlip: {
      const uint8_t flipped = (currentRot == 3) ? 1 : 3;
      store.setAutoRotate(false);  // Lock manual choice until user re-enables auto-rotate
      applyScreenRotation(flipped, true);
      audioPlayer.playSfxOk();
      break;
    }
    case kActPetBunny:
      bunnyQuoteIdx = (bunnyQuoteIdx + 1) % 5;
      bunnyWink = !bunnyWink;
      audioPlayer.playSfxOk();
      dirtyMode = DirtyMode::kHomeBunny;
      break;
    case kActHomePrevPage:
      if (homePage > 0) {
        --homePage;
        dirtyMode = DirtyMode::kHomeCarousel;
      }
      break;
    case kActHomeNextPage:
      if (homePage + 1 < homeTotalPages()) {
        ++homePage;
        dirtyMode = DirtyMode::kHomeCarousel;
      }
      break;
    case kActHomeGotoPage:
      if (hit.arg >= 0 && static_cast<size_t>(hit.arg) < homeTotalPages()) {
        homePage = static_cast<size_t>(hit.arg);
        dirtyMode = DirtyMode::kHomeCarousel;
      }
      break;
    case kActMistakes:
      isMistakeSession = true;
      startQuizWithMode(trainer::QuizMode::kMixed);
      break;
    case kActOpenUnit:
      isMistakeSession = false;
      activeUnitIdx = static_cast<size_t>(hit.arg);
      currentScreen = Screen::kUnitHub;
      dirtyMode = DirtyMode::kFull;
      break;
    case kActBackHome:
      audioPlayer.stop();
      store.flushIfNeeded(millis(), true);
      isMistakeSession = false;
      currentScreen = Screen::kHome;
      dirtyMode = DirtyMode::kFull;
      break;
    case kActBackUnit:
      audioPlayer.stop();
      store.flushIfNeeded(millis(), true);
      currentScreen = Screen::kUnitHub;
      dirtyMode = DirtyMode::kFull;
      break;
    case kActStartFlashcard:
      openFlashcardsForActiveUnit();
      break;
    case kActStartQuiz:
      startQuizWithMode(static_cast<trainer::QuizMode>(hit.arg));
      break;
    case kActPlayWord:
      if (currentScreen == Screen::kFlashcard && !cardList.empty()) {
        audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
      } else if (currentScreen == Screen::kQuiz && quiz.isActive()) {
        audioPlayer.playWord(store.word(quiz.current().wordIdx).id, false);
      }
      break;
    case kActPlaySlow:
      if (currentScreen == Screen::kFlashcard && !cardList.empty()) {
        audioPlayer.playWord(store.word(cardList[cardPos]).id, true);
      } else if (currentScreen == Screen::kQuiz && quiz.isActive()) {
        audioPlayer.playWord(store.word(quiz.current().wordIdx).id, true);
      }
      break;
    case kActPlaySentence:
      if (currentScreen == Screen::kFlashcard && !cardList.empty()) {
        audioPlayer.playSentence(store.word(cardList[cardPos]).id);
      } else if (currentScreen == Screen::kQuiz && quiz.isActive()) {
        audioPlayer.playSentence(store.word(quiz.current().wordIdx).id);
      }
      break;
    case kActToggleHideZh:
      if (hit.arg == 1) {
        revealedChinese = true;
      } else {
        hideChinese = !hideChinese;
        revealedChinese = false;
      }
      dirtyMode = DirtyMode::kFull;
      break;
    case kActToggleMastered:
      if (!cardList.empty()) {
        const size_t wIdx = cardList[cardPos];
        const bool wasMastered = store.progress(wIdx).mastery >= 3;
        store.setMastery(wIdx, wasMastered ? 1 : 3);
        if (!wasMastered) audioPlayer.playSfxOk();
        dirtyMode = DirtyMode::kFull;
      }
      break;
    case kActPrevCard:
      if (!cardList.empty()) {
        cardPos = (cardPos == 0) ? (cardList.size() - 1) : (cardPos - 1);
        revealedChinese = false;
        dirtyMode = DirtyMode::kFull;
        audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
      }
      break;
    case kActNextCard:
      if (!cardList.empty()) {
        cardPos = (cardPos + 1) % cardList.size();
        revealedChinese = false;
        dirtyMode = DirtyMode::kFull;
        audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
      }
      break;
    case kActQuizOption: {
      const bool ok = quiz.submitOption(store, hit.arg);
      if (ok) audioPlayer.playSfxOk();
      else audioPlayer.playSfxErr();
      dirtyMode = DirtyMode::kFull;
      break;
    }
    case kActQuizTile:
      if (quiz.tapTile(static_cast<size_t>(hit.arg))) {
        dirtyMode = DirtyMode::kFull;
      }
      break;
    case kActQuizBackspace:
      quiz.backspaceTile();
      dirtyMode = DirtyMode::kFull;
      break;
    case kActQuizClear:
      quiz.clearTiles();
      dirtyMode = DirtyMode::kFull;
      break;
    case kActQuizCheckSpell: {
      const bool ok = quiz.submitSpelling(store);
      if (ok) audioPlayer.playSfxOk();
      else audioPlayer.playSfxErr();
      dirtyMode = DirtyMode::kFull;
      break;
    }
    case kActQuizNext:
      quiz.nextQuestion(store);
      if (quiz.isFinished()) {
        currentScreen = Screen::kResult;
        store.flushIfNeeded(millis(), true);
        if (quiz.passed()) audioPlayer.playSfxWin();
        else audioPlayer.playSfxErr();
      } else if (quiz.isActive() && quiz.current().kind == trainer::QuestionKind::kListenPickWord) {
        audioPlayer.playWord(store.word(quiz.current().wordIdx).id, false);
      }
      dirtyMode = DirtyMode::kFull;
      break;
    case kActRetryQuiz:
      startQuizWithMode(lastQuizMode);
      break;
  }
}

void triggerTapAt(int tx, int ty) {
  for (int i = static_cast<int>(hitZones.size()) - 1; i >= 0; --i) {
    if (hitZones[i].rect.contains(tx, ty)) {
      handleAction(hitZones[i]);
      return;
    }
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.internal_spk = true;
  cfg.internal_mic = false;
  cfg.internal_imu = true;
  M5.begin(cfg);

  // Boot Backlight Reveal: keep backlight off while drawing first frame so there is zero wipe
  M5.Display.setBrightness(0);

  audioPlayer.init();
  store.init(audioPlayer.sdFs());
  audioPlayer.setAudioBaseDir(store.activePack().audioDir);
  audioPlayer.setVolumeStep(store.volumeStep());

  // Default to rotation 3 (matches M5Launcher) or restored preference, then check IMU once
  currentRot = store.screenRotation();
  if (store.autoRotate() && M5.Imu.isEnabled()) {
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    if (M5.Imu.getAccel(&ax, &ay, &az) && std::fabs(az) <= 0.78f) {
      if (ax > 0.58f) currentRot = 3;
      else if (ax < -0.58f) currentRot = 1;
    }
  }
  M5.Display.setRotation(currentRot);

  batteryMonitor.update(millis(), true);

  renderFullScreen();
  // Instant reveal at saved brightness!
  M5.Display.setBrightness(store.brightnessPwm());
}

void loop() {
  M5.update();
  const uint32_t nowMs = millis();

  const auto td = M5.Touch.getDetail();
  if (td.wasPressed()) {
    touchDown = true;
    touchStartX = td.x;
    touchStartY = td.y;
    touchLastX = td.x;
    touchLastY = td.y;
    if (currentScreen != Screen::kHome || activeModal != OverlayModal::kNone ||
        touchStartY < kTopBarH || touchStartX < 316) {
      triggerTapAt(td.x, td.y);
      touchDown = false;
    }
  } else if (touchDown && td.isPressed()) {
    touchLastX = td.x;
    touchLastY = td.y;
  } else if (touchDown && td.wasReleased()) {
    touchDown = false;
    const int dx = touchLastX - touchStartX;
    const int dy = touchLastY - touchStartY;
    if (currentScreen == Screen::kHome && activeModal == OverlayModal::kNone &&
        std::abs(dx) >= 55 && std::abs(dx) > std::abs(dy)) {
      if (dx < 0 && homePage + 1 < homeTotalPages()) {
        ++homePage;
        dirtyMode = DirtyMode::kHomeCarousel;
      } else if (dx > 0 && homePage > 0) {
        --homePage;
        dirtyMode = DirtyMode::kHomeCarousel;
      }
    } else {
      triggerTapAt(touchStartX, touchStartY);
    }
  }

  pollAutoRotate(nowMs);

  if (batteryMonitor.update(nowMs)) {
    headerBatteryDirty = true;
  }

  switch (dirtyMode) {
    case DirtyMode::kFull:
      renderFullScreen();
      break;
    case DirtyMode::kModalOnly:
      renderModalOnly();
      break;
    case DirtyMode::kHomeCarousel:
      renderHomeCarouselPartial();
      break;
    case DirtyMode::kHomeBunny:
      renderHomeBunnyPartial();
      break;
    case DirtyMode::kNone:
      if (headerBatteryDirty) {
        renderHeaderBatteryPartial();
      }
      break;
  }

  store.flushIfNeeded(nowMs, false);
  vTaskDelay(1);
}
