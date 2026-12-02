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
constexpr int kTopBarH = 88;
constexpr uint32_t kBatteryPollMs = 500;

// Kawaii Strawberry-Milk & Macaron Pastel Palette (for Grade 5 Girls)
constexpr uint32_t kColBg = 0xFFF5F8;          // 草莓牛奶淡粉底
constexpr uint32_t kColDot = 0xFCE4EC;         // 淡粉波點裝飾
constexpr uint32_t kColCard = 0xFFFFFF;        // 純白圓角卡片
constexpr uint32_t kColCardBorder = 0xF7CFE0;  // 櫻花粉邊框
constexpr uint32_t kColShadow = 0xF0C4D8;      // 柔粉立體陰影
constexpr uint32_t kColInk = 0x4A2E3B;         // 溫柔可可紫棕文字
constexpr uint32_t kColMuted = 0x8C6B7A;       // 柔和次要文字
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
  char lastBadge[36] = "電量偵測中";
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
        std::snprintf(out, len, "偵測電量");
        break;
      case State::UsbNoBattery:
        bgOut = kColSkyBg;
        fgOut = kColSkyDark;
        std::snprintf(out, len, "USB 供電");
        break;
      case State::BatteryCharging:
        bgOut = kColMintBg;
        fgOut = kColMintDark;
        std::snprintf(out, len, "%d%% 充電", displayedPct >= 0 ? displayedPct : 0);
        break;
      case State::BatteryFullUsb:
        bgOut = kColMintBg;
        fgOut = kColMintDark;
        if (displayedPct >= 98) {
          std::snprintf(out, len, "滿電 插電");
        } else {
          std::snprintf(out, len, "%d%% 插電", displayedPct >= 0 ? displayedPct : 0);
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
        std::snprintf(out, len, "電量 %d%%", displayedPct >= 0 ? displayedPct : 0);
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
  kActCloseModal,
  kActSetVolume,
  kActStepVolume,
  kActSetBrightness,
  kActStepBrightness,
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

M5Canvas canvas(&M5.Display);
trainer::AudioPlayer audioPlayer;
trainer::VocabStore store;
trainer::QuizEngine quiz;
Tab5BatteryMonitor batteryMonitor;

Screen currentScreen = Screen::kHome;
OverlayModal activeModal = OverlayModal::kNone;
bool uiDirty = true;
bool headerOnlyDirty = false;
std::vector<HitZone> hitZones;

size_t activeUnitIdx = 0;
bool isMistakeSession = false;
trainer::QuizMode lastQuizMode = trainer::QuizMode::kMixed;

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

void drawKawaiiBg() {
  canvas.fillScreen(rgb(kColBg));
  // Subtle pastel polka-dot pattern for warm storybook feel
  const uint32_t dot = rgb(kColDot);
  for (int y = 112; y < kScreenH; y += 64) {
    const int offset = ((y / 64) % 2) * 32;
    for (int x = 24 + offset; x < kScreenW; x += 64) {
      canvas.fillCircle(x, y, 4, dot);
    }
  }
}

void drawButton3D(int x, int y, int w, int h, uint32_t faceCol, uint32_t shadowCol,
                  int radius = 20) {
  canvas.fillRoundRect(x, y + 5, w, h, radius, rgb(shadowCol));
  canvas.fillRoundRect(x, y, w, h, radius, rgb(faceCol));
  // Cute glossy highlight strip near top of candy button
  canvas.fillRoundRect(x + 14, y + 5, w - 28, 5, 3, rgb(0xFFFFFF));
}

void drawSoftCard(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol,
                  int radius = 22, int borderW = 3) {
  canvas.fillRoundRect(x, y + 4, w, h, radius, rgb(kColShadow));
  canvas.fillRoundRect(x, y, w, h, radius, rgb(borderCol));
  canvas.fillRoundRect(x + borderW, y + borderW, w - borderW * 2, h - borderW * 2,
                       std::max(4, radius - borderW), rgb(fillCol));
}

void drawPill(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol, int radius = 16) {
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
  canvas.drawRoundRect(x, y, 26, 14, 3, fg);
  canvas.fillRect(x + 26, y + 4, 3, 6, fg);
  if (pct >= 0) {
    const int fillW = std::max(2, (20 * pct) / 100);
    canvas.fillRect(x + 3, y + 3, fillW, 8, fg);
  }
}

// Cute Kawaii Bunny Mascot ("Mimi 兔") drawn in crisp vector shapes
void drawKawaiiBunny(int cx, int cy, int r, bool happy = true) {
  // Long bunny ears
  canvas.fillEllipse(cx - r * 45 / 100, cy - r * 115 / 100, r * 28 / 100, r * 62 / 100, rgb(0xFFFFFF));
  canvas.drawEllipse(cx - r * 45 / 100, cy - r * 115 / 100, r * 28 / 100, r * 62 / 100, rgb(kColPink));
  canvas.fillEllipse(cx - r * 45 / 100, cy - r * 112 / 100, r * 14 / 100, r * 42 / 100, rgb(0xFBCFE8));

  canvas.fillEllipse(cx + r * 45 / 100, cy - r * 115 / 100, r * 28 / 100, r * 62 / 100, rgb(0xFFFFFF));
  canvas.drawEllipse(cx + r * 45 / 100, cy - r * 115 / 100, r * 28 / 100, r * 62 / 100, rgb(kColPink));
  canvas.fillEllipse(cx + r * 45 / 100, cy - r * 112 / 100, r * 14 / 100, r * 42 / 100, rgb(0xFBCFE8));

  // Head
  canvas.fillCircle(cx, cy, r, rgb(0xFFFFFF));
  canvas.drawCircle(cx, cy, r, rgb(kColPink));

  // Little pink bow on right ear
  const int bx = cx + r * 42 / 100;
  const int by = cy - r * 68 / 100;
  canvas.fillTriangle(bx, by, bx - r * 28 / 100, by - r * 16 / 100, bx - r * 28 / 100, by + r * 16 / 100, rgb(kColPinkDark));
  canvas.fillTriangle(bx, by, bx + r * 28 / 100, by - r * 16 / 100, bx + r * 28 / 100, by + r * 16 / 100, rgb(kColPinkDark));
  canvas.fillCircle(bx, by, std::max(2, r / 8), rgb(kColHoney));

  // Eyes
  const int eyeR = std::max(2, r / 7);
  canvas.fillCircle(cx - r * 32 / 100, cy - r * 10 / 100, eyeR, rgb(kColInk));
  canvas.fillCircle(cx + r * 32 / 100, cy - r * 10 / 100, eyeR, rgb(kColInk));
  canvas.fillCircle(cx - r * 32 / 100 - 1, cy - r * 10 / 100 - 1, std::max(1, eyeR / 2), rgb(0xFFFFFF));
  canvas.fillCircle(cx + r * 32 / 100 - 1, cy - r * 10 / 100 - 1, std::max(1, eyeR / 2), rgb(0xFFFFFF));

  // Rosy cheeks
  canvas.fillEllipse(cx - r * 54 / 100, cy + r * 16 / 100, r * 18 / 100, r * 11 / 100, rgb(0xFDA4AF));
  canvas.fillEllipse(cx + r * 54 / 100, cy + r * 16 / 100, r * 18 / 100, r * 11 / 100, rgb(0xFDA4AF));

  // Cute pink nose & mouth
  canvas.fillCircle(cx, cy + r * 8 / 100, std::max(2, r / 9), rgb(kColPink));
  if (happy) {
    canvas.drawArc(cx - r * 10 / 100, cy + r * 18 / 100, r * 10 / 100, r * 12 / 100, 15, 165, rgb(kColInk));
    canvas.drawArc(cx + r * 10 / 100, cy + r * 18 / 100, r * 10 / 100, r * 12 / 100, 15, 165, rgb(kColInk));
  } else {
    canvas.drawLine(cx - r * 14 / 100, cy + r * 26 / 100, cx + r * 14 / 100, cy + r * 26 / 100, rgb(kColInk));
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
  drawPill(x, y, w, h, batteryMonitor.lastBg, kColCardBorder, 16);
  drawBatteryIcon(x + 12, y + h / 2 - 7, batteryMonitor.displayedPct, batteryMonitor.lastFg);
  drawTextLeft(batteryMonitor.lastBadge, x + 48, y + h / 2, &fonts::efontTW_24_b, 0.78f,
               batteryMonitor.lastFg);
}

void drawVolumePill(int x, int y, int w, int h) {
  const uint8_t vol = store.volumeStep();
  const String label = (vol == 0) ? "靜音" : ("音量 " + String(vol));
  const uint32_t bg = (vol == 0) ? 0xF1F5F9 : kColSkyBg;
  const uint32_t bd = (vol == 0) ? 0xCBD5E1 : kColSky;
  const uint32_t ink = (vol == 0) ? kColMuted : kColSkyDark;
  drawPill(x, y, w, h, bg, bd, 16);
  drawSpeakerIcon(x + 24, y + h / 2, 2, ink);
  drawTextLeft(label, x + 44, y + h / 2, &fonts::efontTW_24_b, 0.85f, ink);
  addHit(x, y, w, h, kActOpenVolumeModal);
}

// ========================== SCREEN 1: HOME ==========================
void renderHomeHeader() {
  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 3, kScreenW, 3, rgb(kColCardBorder));

  // Cute Bunny Mascot + Title
  drawKawaiiBunny(52, 54, 22, true);
  drawTextLeft("小五英文單字樂園", 92, 32, &fonts::efontTW_24_b, 1.25f, kColPinkDark);
  String subInfo = "已熟記 " + String(store.totalMasteredCount()) + "/" +
                   String(store.wordCount()) + " 字  |  連勝 " + String(store.streak()) +
                   "  |  " + String(store.totalXp()) + " XP";
  drawTextLeft(subInfo, 94, 65, &fonts::efontTW_24_b, 0.82f, kColMuted);

  // Mistakes Review button
  const size_t mistakes = store.mistakeWords().size();
  const uint32_t mBg = mistakes > 0 ? kColCoralBg : 0xF8FAFC;
  const uint32_t mBd = mistakes > 0 ? kColCoral : 0xE2E8F0;
  const uint32_t mInk = mistakes > 0 ? kColCoralDark : kColMuted;
  drawPill(614, 18, 174, 52, mBg, mBd, 16);
  drawTextCentered("錯題本(" + String(mistakes) + ")", 701, 44, &fonts::efontTW_24_b, 0.88f, mInk);
  if (mistakes > 0) {
    addHit(614, 18, 174, 52, kActMistakes);
  }

  // Battery Pill (matching intercom)
  drawBatteryPill(798, 18, 172, 52);

  // Volume 10-step button
  drawVolumePill(980, 18, 146, 52);

  // Settings button (Brightness + Volume)
  drawPill(1136, 18, 122, 52, kColPinkBg, kColPink, 16);
  drawGearIcon(1162, 44, 11, kColPinkDark);
  drawTextLeft("設定", 1182, 44, &fonts::efontTW_24_b, 0.9f, kColPinkDark);
  addHit(1136, 18, 122, 52, kActOpenSettingsModal);
}

void renderHome() {
  drawKawaiiBg();
  renderHomeHeader();

  // SD Audio Pack status banner
  const int stripY = 98;
  if (audioPlayer.hasAudioPack()) {
    canvas.fillRoundRect(28, stripY, kScreenW - 56, 36, 12, rgb(kColMintBg));
    drawStarIcon(48, stripY + 18, 8, kColMintDark);
    drawTextLeft("SD 離線真人語音包已就緒！點任何單字或例句都會發音喔～",
                 66, stripY + 18, &fonts::efontTW_24_b, 0.8f, kColMintDark);
  } else {
    canvas.fillRoundRect(28, stripY, kScreenW - 56, 36, 12, rgb(kColHoneyBg));
    drawTextLeft("小提示：尚未偵測到 SD 語音包 (/english_trainer/audio)，文字複習與測驗一樣好玩！",
                 46, stripY + 18, &fonts::efontTW_24_b, 0.8f, 0x92400E);
  }

  // 10 Cute Macaron Unit Cards (2 rows x 5 cols)
  const int startX = 28;
  const int startY = 148;
  const int gapX = 18;
  const int gapY = 20;
  const int cardW = (kScreenW - startX * 2 - gapX * 4) / 5;
  const int cardH = 264;

  const size_t nUnits = std::min<size_t>(store.unitCount(), 10);
  for (size_t i = 0; i < nUnits; ++i) {
    const int col = static_cast<int>(i % 5);
    const int row = static_cast<int>(i / 5);
    const int x = startX + col * (cardW + gapX);
    const int y = startY + row * (cardH + gapY);

    const trainer::UnitInfo& u = store.unit(i);
    const auto uWords = store.wordsInUnit(i);
    const size_t totalW = uWords.size();
    const size_t masteredW = store.masteredCountInUnit(i);
    const int pct = totalW > 0 ? static_cast<int>((masteredW * 100) / totalW) : 0;

    drawSoftCard(x, y, cardW, cardH, kColCard, kColCardBorder, 24, 3);

    // Macaron pastel header ribbon
    canvas.fillRoundRect(x + 3, y + 3, cardW - 6, 78, 21, rgb(u.colorRgb));
    canvas.fillRect(x + 3, y + 54, cardW - 6, 27, rgb(u.colorRgb));
    // Cute tiny sparkle dots in header
    canvas.fillCircle(x + 22, y + 22, 4, rgb(0xFFFFFF));
    canvas.fillCircle(x + cardW - 22, y + 22, 4, rgb(0xFFFFFF));

    drawTextCentered("UNIT " + String(i + 1), x + cardW / 2, y + 27,
                     &fonts::FreeSansBold12pt7b, 0.9f, 0xFFFFFF);
    drawTextCentered(u.titleEn, x + cardW / 2, y + 58,
                     &fonts::FreeSans9pt7b, 1.0f, 0xFFF5F8);

    // Chinese title
    drawTextCentered(u.titleZh, x + cardW / 2, y + 120, &fonts::efontTW_24_b, 1.25f, kColInk);

    // 3 cute hearts/stars progress
    const int stars = (pct >= 90) ? 3 : (pct >= 50 ? 2 : (pct >= 20 ? 1 : 0));
    for (int s = 0; s < 3; ++s) {
      drawStarIcon(x + cardW / 2 - 36 + s * 36, y + 168, 13,
                   s < stars ? kColHoney : 0xF3E8EE);
    }

    // Pastel progress bar
    const int barX = x + 20;
    const int barY = y + 202;
    const int barW = cardW - 40;
    canvas.fillRoundRect(barX, barY, barW, 14, 7, rgb(0xF8E7F0));
    if (pct > 0) {
      const int fillW = std::max(14, (barW * pct) / 100);
      canvas.fillRoundRect(barX, barY, fillW, 14, 7, rgb(u.colorRgb));
    }

    drawTextCentered(String(masteredW) + " / " + String(totalW) + " 字",
                     x + cardW / 2, y + 236, &fonts::efontTW_24_b, 0.82f, kColMuted);

    addHit(x, y, cardW, cardH, kActOpenUnit, static_cast<int>(i));
  }
}

// ========================== SCREEN 2: UNIT HUB ==========================
void renderUnitHubHeader() {
  const trainer::UnitInfo& u = store.unit(activeUnitIdx);
  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 3, kScreenW, 3, rgb(kColCardBorder));

  drawButton3D(24, 16, 136, 52, kColPinkBg, kColPink, 16);
  drawTextCentered("< 主頁", 92, 42, &fonts::efontTW_24_b, 1.0f, kColPinkDark);
  addHit(24, 16, 136, 52, kActBackHome);

  drawTextLeft("Unit " + String(activeUnitIdx + 1) + "  " + u.titleZh + "  (" + u.titleEn + ")",
               184, 44, &fonts::efontTW_24_b, 1.2f, kColInk);

  drawBatteryPill(936, 18, 172, 52);
  drawVolumePill(1118, 18, 140, 52);
}

void renderUnitHub() {
  drawKawaiiBg();
  renderUnitHubHeader();

  const trainer::UnitInfo& u = store.unit(activeUnitIdx);
  const auto uWords = store.wordsInUnit(activeUnitIdx);
  const size_t masteredW = store.masteredCountInUnit(activeUnitIdx);

  // Left: Cute Unit Summary + Flashcard Big Action
  drawSoftCard(36, 118, 560, 560, kColCard, kColCardBorder, 26, 3);
  canvas.fillRoundRect(39, 121, 554, 124, 23, rgb(u.colorRgb));
  canvas.fillRect(39, 200, 554, 45, rgb(u.colorRgb));

  drawKawaiiBunny(110, 194, 26, true);
  drawTextLeft(u.titleZh, 158, 166, &fonts::efontTW_24_b, 1.7f, 0xFFFFFF);
  drawTextLeft(u.titleEn + "  -  " + String(uWords.size()) + " Words",
               160, 216, &fonts::FreeSansBold12pt7b, 1.0f, 0xFFF5F8);

  drawTextCentered("已熟記進度：" + String(masteredW) + " / " + String(uWords.size()) + " 字",
                   316, 294, &fonts::efontTW_24_b, 1.15f, kColInk);

  int chipX = 68;
  int chipY = 336;
  for (size_t i = 0; i < std::min<size_t>(uWords.size(), 8); ++i) {
    const String& w = store.word(uWords[i]).word;
    const int cw = 122;
    drawPill(chipX, chipY, cw, 44, kColBg, kColCardBorder, 14);
    drawTextCentered(w, chipX + cw / 2, chipY + 22, &fonts::FreeSans9pt7b, 1.0f, kColInk);
    chipX += cw + 8;
    if ((i + 1) % 4 == 0) {
      chipX = 68;
      chipY += 54;
    }
  }
  drawTextCentered("... 共 " + String(uWords.size()) + " 個小五必學單字與例句",
                   316, 468, &fonts::efontTW_24_b, 0.9f, kColMuted);

  drawButton3D(76, 514, 480, 124, kColSky, kColSkyDark, 22);
  drawSpeakerIcon(138, 576, 3, 0xFFFFFF);
  drawTextLeft("先複習單字卡（點字發音）", 180, 558, &fonts::efontTW_24_b, 1.12f, 0xFFFFFF);
  drawTextLeft("標準語速  /  0.75x 慢速  /  翻卡自測", 180, 602, &fonts::efontTW_24_b, 0.85f, 0xE0F2FE);
  addHit(76, 514, 480, 124, kActStartFlashcard);

  // Right: Duolingo-style Quiz Modes
  drawTextLeft("選擇可愛闖關模式（賺星星與 XP！）", 636, 138, &fonts::efontTW_24_b, 1.15f, kColPinkDark);

  drawButton3D(636, 174, 604, 126, kColMint, kColMintDark, 22);
  drawStarIcon(694, 237, 22, kColHoney);
  drawTextLeft("綜合闖關測驗（推薦・10 題）", 740, 218, &fonts::efontTW_24_b, 1.22f, 0xFFFFFF);
  drawTextLeft("聽音選字 + 中英配對 + 例句選詞 + 拼字填空", 740, 264, &fonts::efontTW_24_b, 0.88f, 0xECFDF5);
  addHit(636, 174, 604, 126, kActStartQuiz, static_cast<int>(trainer::QuizMode::kMixed));

  struct ModeBtn {
    const char* title;
    const char* desc;
    uint32_t col;
    uint32_t dark;
    trainer::QuizMode mode;
  };
  const ModeBtn modes[4] = {
      {"聽音選字", "聽真人發音選出單字", kColSky, kColSkyDark, trainer::QuizMode::kListening},
      {"中英配對", "快速 4 選 1 詞彙測驗", kColLav, kColLavDark, trainer::QuizMode::kChoice},
      {"例句選詞填空", "看句子挖空選正確字", kColPeach, kColPeachDark, trainer::QuizMode::kClozeChoice},
      {"例句拼字填空", "點字母磚拼出正確字", kColPink, kColPinkDark, trainer::QuizMode::kClozeSpell},
  };

  for (int i = 0; i < 4; ++i) {
    const int col = i % 2;
    const int row = i / 2;
    const int bx = 636 + col * 310;
    const int by = 326 + row * 176;
    drawButton3D(bx, by, 294, 152, modes[i].col, modes[i].dark, 22);
    drawTextCentered(modes[i].title, bx + 147, by + 56, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
    drawTextCentered(modes[i].desc, bx + 147, by + 108, &fonts::efontTW_24_b, 0.85f, 0xFFF5F8);
    addHit(bx, by, 294, 152, kActStartQuiz, static_cast<int>(modes[i].mode));
  }
}

// ========================== SCREEN 3: FLASHCARD ==========================
void renderFlashcardHeader() {
  if (cardList.empty()) return;
  const trainer::WordEntry& w = store.word(cardList[cardPos]);
  const trainer::UnitInfo& u = store.unit(w.unitIndex);

  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 3, kScreenW, 3, rgb(kColCardBorder));

  drawButton3D(24, 16, 136, 52, kColPinkBg, kColPink, 16);
  drawTextCentered("< 返回", 92, 42, &fonts::efontTW_24_b, 1.0f, kColPinkDark);
  addHit(24, 16, 136, 52, isMistakeSession ? kActBackHome : kActBackUnit);

  drawTextLeft(u.titleZh + " 單字卡", 180, 44, &fonts::efontTW_24_b, 1.15f, kColInk);

  drawPill(458, 18, 128, 52, kColBg, kColCardBorder, 16);
  drawTextCentered(String(cardPos + 1) + " / " + String(cardList.size()),
                   522, 44, &fonts::FreeSansBold12pt7b, 1.0f, kColPinkDark);

  drawPill(598, 18, 250, 52, hideChinese ? kColHoneyBg : kColBg,
           hideChinese ? kColHoney : kColCardBorder, 16);
  drawTextCentered(hideChinese ? "隱藏中文(開)" : "顯示中文",
                   723, 44, &fonts::efontTW_24_b, 0.88f, hideChinese ? 0x92400E : kColMuted);
  addHit(598, 18, 250, 52, kActToggleHideZh);

  drawBatteryPill(860, 18, 172, 52);
  drawVolumePill(1044, 18, 214, 52);
}

void renderFlashcard() {
  drawKawaiiBg();
  if (cardList.empty()) return;
  renderFlashcardHeader();

  const size_t wordIdx = cardList[cardPos];
  const trainer::WordEntry& w = store.word(wordIdx);
  const trainer::WordProgress& p = store.progress(wordIdx);
  const trainer::UnitInfo& u = store.unit(w.unitIndex);

  const int cx = 64;
  const int cy = 110;
  const int cw = kScreenW - 128;
  const int ch = 480;
  drawSoftCard(cx, cy, cw, ch, kColCard, kColCardBorder, 28, 3);

  const bool isMastered = (p.mastery >= 3);
  drawPill(cx + 28, cy + 24, 174, 46,
           isMastered ? kColMintBg : kColPinkBg,
           isMastered ? kColMint : kColPink, 14);
  if (isMastered) drawStarIcon(cx + 52, cy + 47, 10, kColMintDark);
  drawTextCentered(isMastered ? "已熟記！" : "學習中",
                   cx + (isMastered ? 124 : 115), cy + 47, &fonts::efontTW_24_b, 0.92f,
                   isMastered ? kColMintDark : kColPinkDark);

  drawButton3D(cx + cw - 418, cy + 20, 190, 56, kColSky, kColSkyDark, 18);
  drawSpeakerIcon(cx + cw - 386, cy + 48, 2, 0xFFFFFF);
  drawTextLeft("標準發音", cx + cw - 358, cy + 48, &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
  addHit(cx + cw - 418, cy + 20, 190, 56, kActPlayWord);

  drawButton3D(cx + cw - 212, cy + 20, 184, 56, kColLav, kColLavDark, 18);
  drawTextCentered("0.75x 慢速", cx + cw - 120, cy + 48, &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
  addHit(cx + cw - 212, cy + 20, 184, 56, kActPlaySlow);

  // Big English Word
  const float wordScale = (w.word.length() > 11) ? 1.55f : 2.0f;
  drawTextCentered(w.word, kScreenW / 2, cy + 150, &fonts::FreeSansBold24pt7b, wordScale, kColInk);
  addHit(cx + 120, cy + 88, cw - 240, 118, kActPlayWord);

  // POS + Traditional Chinese
  if (!hideChinese || revealedChinese) {
    drawPill(kScreenW / 2 - 230, cy + 216, 460, 62, kColBg, u.colorRgb, 18);
    drawTextCentered("(" + w.pos + ")  " + w.zh, kScreenW / 2, cy + 247,
                     &fonts::efontTW_24_b, 1.35f, kColInk);
  } else {
    drawPill(kScreenW / 2 - 230, cy + 216, 460, 62, kColHoneyBg, kColHoney, 18);
    drawTextCentered("點這裡偷看中文意思～", kScreenW / 2, cy + 247,
                     &fonts::efontTW_24_b, 1.05f, 0x92400E);
    addHit(kScreenW / 2 - 230, cy + 216, 460, 62, kActToggleHideZh, 1);
  }

  // Example Sentence Box
  const int sx = cx + 36;
  const int sy = cy + 306;
  const int sw = cw - 72;
  const int sh = 144;
  drawPill(sx, sy, sw, sh, kColSkyBg, kColSky, 20);
  drawSpeakerIcon(sx + 44, sy + 48, 2, kColSkyDark);
  drawTextLeft("點例句聽整句真人朗讀：", sx + 74, sy + 30, &fonts::efontTW_24_b, 0.85f, kColSkyDark);
  drawWrappedEnglish(w.sentence, sx + sw / 2 + 12, sy + 76, sw - 90, 34,
                     &fonts::FreeSansBold12pt7b, 1.08f, kColInk);
  if (!hideChinese || revealedChinese) {
    drawTextCentered(w.sentenceZh, sx + sw / 2, sy + 120, &fonts::efontTW_24_b, 0.92f, kColMuted);
  }
  addHit(sx, sy, sw, sh, kActPlaySentence);

  // Bottom Navigation Bar
  const int by = 612;
  drawButton3D(64, by, 260, 82, kColCard, kColShadow, 20);
  drawTextCentered("< 上一個", 194, by + 41, &fonts::efontTW_24_b, 1.15f, kColInk);
  addHit(64, by, 260, 82, kActPrevCard);

  drawButton3D(364, by, 552, 82,
               isMastered ? kColPeach : kColMint,
               isMastered ? kColPeachDark : kColMintDark, 20);
  drawTextCentered(isMastered ? "標記為還不熟（再多練）" : "我背起來了！（標記已熟記）",
                   640, by + 41, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
  addHit(364, by, 552, 82, kActToggleMastered);

  drawButton3D(956, by, 260, 82, kColPink, kColPinkDark, 20);
  drawTextCentered("下一個 >", 1086, by + 41, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
  addHit(956, by, 260, 82, kActNextCard);
}

// ========================== SCREEN 4: QUIZ ==========================
void renderQuizHeader() {
  if (!quiz.isActive()) return;
  const trainer::QuizQuestion& q = quiz.current();

  canvas.fillRect(0, 0, kScreenW, kTopBarH, rgb(kColCard));
  canvas.fillRect(0, kTopBarH - 3, kScreenW, 3, rgb(kColCardBorder));

  drawButton3D(24, 16, 98, 52, kColPinkBg, kColPink, 16);
  drawTextCentered("離開", 73, 42, &fonts::efontTW_24_b, 0.95f, kColPinkDark);
  addHit(24, 16, 98, 52, isMistakeSession ? kActBackHome : kActBackUnit);

  // Cute pink/mint progress bar
  const int barX = 142;
  const int barW = 460;
  canvas.fillRoundRect(barX, 30, barW, 26, 13, rgb(0xF8E7F0));
  const int progW = std::max(26, static_cast<int>((barW * quiz.currentNumber()) /
                                                  std::max<size_t>(1, quiz.totalQuestions())));
  canvas.fillRoundRect(barX, 30, progW, 26, 13, rgb(kColPink));
  drawTextCentered(String(quiz.currentNumber()) + " / " + String(quiz.totalQuestions()),
                   barX + barW / 2, 43, &fonts::FreeSansBold9pt7b, 1.0f, 0xFFFFFF);

  // Combo or Retry badge
  if (quiz.combo() >= 2) {
    drawPill(616, 20, 140, 48, kColHoneyBg, kColHoney, 14);
    drawTextCentered("連對 x" + String(quiz.combo()), 686, 44, &fonts::efontTW_24_b, 0.88f, 0xB45309);
  } else if (q.isRetry) {
    drawPill(616, 20, 140, 48, kColCoralBg, kColCoral, 14);
    drawTextCentered("錯題重練", 686, 44, &fonts::efontTW_24_b, 0.88f, kColCoralDark);
  }

  // 5 Hearts
  for (uint8_t h = 0; h < quiz.maxHearts(); ++h) {
    drawHeartIcon(786 + h * 40, 44, 13, h < quiz.hearts() ? kColCoral : 0xF3E8EE);
  }

  // Battery + Volume
  drawBatteryPill(990, 18, 152, 52);
  drawVolumePill(1150, 18, 114, 52);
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
      promptTitle = "例句拼字填空：點選下方字母拼出單字！";
      break;
  }
  drawTextLeft(promptTitle, 56, 116, &fonts::efontTW_24_b, 1.1f, kColPinkDark);

  // Prompt Card
  if (q.kind == trainer::QuestionKind::kListenPickWord) {
    drawSoftCard(56, 144, kScreenW - 112, 166, kColCard, kColCardBorder, 24, 3);
    drawButton3D(310, 174, 340, 102, kColSky, kColSkyDark, 22);
    drawSpeakerIcon(370, 225, 3, 0xFFFFFF);
    drawTextLeft("點我再聽一次", 418, 225, &fonts::efontTW_24_b, 1.2f, 0xFFFFFF);
    addHit(310, 174, 340, 102, kActPlayWord);

    drawButton3D(680, 174, 290, 102, kColLav, kColLavDark, 22);
    drawTextCentered("0.75x 慢速播放", 825, 225, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(680, 174, 290, 102, kActPlaySlow);
  } else if (q.kind == trainer::QuestionKind::kEnToZh) {
    drawSoftCard(56, 144, kScreenW - 112, 166, kColCard, kColCardBorder, 24, 3);
    drawTextCentered(w.word, kScreenW / 2 - 40, 214, &fonts::FreeSansBold24pt7b, 1.65f, kColInk);
    drawTextCentered("(" + w.pos + ")", kScreenW / 2 - 40, 276, &fonts::efontTW_24_b, 0.95f, kColMuted);
    drawButton3D(kScreenW - 260, 186, 164, 78, kColSky, kColSkyDark, 18);
    drawSpeakerIcon(kScreenW - 224, 225, 2, 0xFFFFFF);
    drawTextLeft("發音", kScreenW - 196, 225, &fonts::efontTW_24_b, 1.0f, 0xFFFFFF);
    addHit(kScreenW - 260, 186, 164, 78, kActPlayWord);
  } else if (q.kind == trainer::QuestionKind::kZhToEn) {
    drawSoftCard(56, 144, kScreenW - 112, 166, kColCard, kColCardBorder, 24, 3);
    drawTextCentered(w.zh, kScreenW / 2, 216, &fonts::efontTW_24_b, 2.0f, kColInk);
    drawTextCentered("詞性：" + w.pos, kScreenW / 2, 276, &fonts::efontTW_24_b, 0.95f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeChoice) {
    drawSoftCard(56, 144, kScreenW - 112, 166, kColCard, kColCardBorder, 24, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2, 206, kScreenW - 220, 42,
                       &fonts::FreeSansBold18pt7b, 1.0f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh, kScreenW / 2, 278, &fonts::efontTW_24_b, 0.98f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeSpell) {
    drawSoftCard(56, 140, kScreenW - 112, 144, kColCard, kColCardBorder, 24, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2 - 48, 192, kScreenW - 310, 38,
                       &fonts::FreeSansBold12pt7b, 1.15f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh + "（" + w.zh + "）",
                     kScreenW / 2 - 48, 252, &fonts::efontTW_24_b, 0.92f, kColMuted);
    drawButton3D(kScreenW - 236, 174, 144, 72, kColSky, kColSkyDark, 16);
    drawSpeakerIcon(kScreenW - 202, 210, 2, 0xFFFFFF);
    drawTextLeft("提示音", kScreenW - 176, 210, &fonts::efontTW_24_b, 0.85f, 0xFFFFFF);
    addHit(kScreenW - 236, 174, 144, 72, kActPlayWord);
  }

  // Answer Area
  if (q.kind != trainer::QuestionKind::kClozeSpell) {
    const int optW = 564;
    const int optH = 104;
    const int gapX = 40;
    const int gapY = 24;
    const int startX = 56;
    const int startY = 336;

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

      drawButton3D(bx, by, optW, optH, face, shadow, 22);
      if (q.kind == trainer::QuestionKind::kEnToZh) {
        drawTextCentered(q.options[i], bx + optW / 2, by + optH / 2,
                         &fonts::efontTW_24_b, 1.35f, ink);
      } else {
        drawTextCentered(q.options[i], bx + optW / 2, by + optH / 2,
                         &fonts::FreeSansBold18pt7b, 1.1f, ink);
      }

      if (!quiz.hasAnsweredCurrent()) {
        addHit(bx, by, optW, optH, kActQuizOption, i);
      }
    }
  } else {
    const String typed = quiz.currentTypedWord(store);
    drawPill(190, 298, 900, 74, kColCard, kColPink, 18);
    drawTextCentered(typed, kScreenW / 2, 335, &fonts::FreeSansBold24pt7b, 1.15f, kColInk);

    const size_t nTiles = q.tileChars.size();
    const int tileW = 104;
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
      const int ty = 392 + row * (tileH + 14);

      if (q.tileUsed[i]) {
        drawPill(tx, ty, tileW, tileH, 0xF3E8EE, kColCardBorder, 16);
      } else {
        drawButton3D(tx, ty, tileW, tileH, kColCard, kColShadow, 16);
        String ch(q.tileChars[i]);
        drawTextCentered(ch, tx + tileW / 2, ty + tileH / 2,
                         &fonts::FreeSansBold18pt7b, 1.1f, kColInk);
        if (!quiz.hasAnsweredCurrent()) {
          addHit(tx, ty, tileW, tileH, kActQuizTile, static_cast<int>(i));
        }
      }
    }

    if (!quiz.hasAnsweredCurrent()) {
      const int ay = 582;
      drawButton3D(190, ay, 210, 74, kColCard, kColShadow, 18);
      drawTextCentered("退格 <-", 295, ay + 37, &fonts::efontTW_24_b, 1.05f, kColInk);
      addHit(190, ay, 210, 74, kActQuizBackspace);

      drawButton3D(424, ay, 210, 74, kColCard, kColShadow, 18);
      drawTextCentered("全部清除", 529, ay + 37, &fonts::efontTW_24_b, 1.05f, kColMuted);
      addHit(424, ay, 210, 74, kActQuizClear);

      const bool ready = quiz.canSubmitSpelling();
      drawButton3D(666, ay, 424, 74, ready ? kColMint : 0xE2D5DC,
                   ready ? kColMintDark : 0xC4B5BE, 18);
      drawTextCentered("確認答案", 878, ay + 37, &fonts::efontTW_24_b, 1.2f, 0xFFFFFF);
      if (ready) {
        addHit(666, ay, 424, 74, kActQuizCheckSpell);
      }
    }
  }

  // Bottom Feedback Banner
  if (quiz.hasAnsweredCurrent()) {
    const bool ok = quiz.lastAnswerCorrect();
    const int fy = 576;
    canvas.fillRect(0, fy, kScreenW, kScreenH - fy, rgb(ok ? kColMintBg : kColCoralBg));
    canvas.fillRect(0, fy, kScreenW, 4, rgb(ok ? kColMint : kColCoral));

    drawKawaiiBunny(62, fy + 82, 24, ok);

    if (ok) {
      drawTextLeft("太棒了！答對了！ (+10 XP)", 110, fy + 44,
                   &fonts::efontTW_24_b, 1.32f, kColMintDark);
      drawTextLeft(w.word + "  =  " + w.zh, 110, fy + 96,
                   &fonts::efontTW_24_b, 1.05f, kColInk);
    } else {
      drawTextLeft("加油喔！正確答案：" + w.word + " (" + w.zh + ")", 110, fy + 44,
                   &fonts::efontTW_24_b, 1.2f, kColCoralDark);
      drawTextLeft("這題已加入錯題重練，稍後會再出現一次！", 110, fy + 96,
                   &fonts::efontTW_24_b, 0.92f, kColInk);
    }

    const bool isCloze = (q.kind == trainer::QuestionKind::kClozeChoice ||
                          q.kind == trainer::QuestionKind::kClozeSpell);
    drawButton3D(724, fy + 34, 210, 76, kColSky, kColSkyDark, 18);
    drawSpeakerIcon(760, fy + 72, 2, 0xFFFFFF);
    drawTextLeft(isCloze ? "聽完整例句" : "聽單字發音", 788, fy + 72,
                 &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
    addHit(724, fy + 34, 210, 76, isCloze ? kActPlaySentence : kActPlayWord);

    drawButton3D(956, fy + 34, 280, 76, ok ? kColMint : kColCoral,
                 ok ? kColMintDark : kColCoralDark, 18);
    drawTextCentered("繼續下一題 >", 1096, fy + 72, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(956, fy + 34, 280, 76, kActQuizNext);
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

  drawSoftCard(180, 68, 920, 584, kColCard, kColCardBorder, 30, 4);
  canvas.fillRoundRect(184, 72, 912, 140, 26, rgb(passed ? kColPink : kColPeach));
  canvas.fillRect(184, 170, 912, 42, rgb(passed ? kColPink : kColPeach));

  drawKawaiiBunny(278, 152, 32, passed);
  drawTextLeft(passed ? "太厲害了！闖關成功！" : "愛心用完囉！下次一定行！",
               336, 142, &fonts::efontTW_24_b, 1.65f, 0xFFFFFF);

  for (int i = 0; i < 3; ++i) {
    drawStarIcon(kScreenW / 2 - 96 + i * 96, 276, 32, i < stars ? kColHoney : 0xF3E8EE);
  }

  struct StatBox {
    const char* label;
    String value;
    uint32_t col;
  };
  const StatBox stats[3] = {
      {"答對率", String(acc) + "%", kColSkyDark},
      {"獲得經驗值", "+" + String(quiz.sessionXp()) + " XP", kColMintDark},
      {"最高連對", String(quiz.maxCombo()) + " 題", kColLavDark},
  };

  for (int i = 0; i < 3; ++i) {
    const int sx = 240 + i * 276;
    drawPill(sx, 338, 248, 132, kColBg, stats[i].col, 20);
    drawTextCentered(stats[i].label, sx + 124, 376, &fonts::efontTW_24_b, 0.95f, kColMuted);
    drawTextCentered(stats[i].value, sx + 124, 430, &fonts::efontTW_24_b, 1.45f, stats[i].col);
  }

  drawButton3D(260, 518, 350, 92, kColSky, kColSkyDark, 22);
  drawTextCentered("再挑戰一次", 435, 564, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
  addHit(260, 518, 350, 92, kActRetryQuiz);

  drawButton3D(670, 518, 350, 92, kColPink, kColPinkDark, 22);
  drawTextCentered("回到單元地圖", 845, 564, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
  addHit(670, 518, 350, 92, kActBackHome);
}

// ========================== OVERLAY MODALS (10-STEP VOLUME & SETTINGS) ==========================
void drawTenStepRow(int x, int y, int currentVal, bool allowZero,
                    uint32_t activeCol, uint32_t activeDark,
                    ActionId setAct, ActionId stepAct) {
  // [-] button
  drawButton3D(x, y, 76, 72, kColCard, kColShadow, 16);
  drawTextCentered("-", x + 38, y + 36, &fonts::FreeSansBold24pt7b, 1.0f, kColInk);
  addHit(x, y, 76, 72, stepAct, -1);

  // 10 clickable step bars (1..10)
  const int barsX = x + 92;
  const int barW = 58;
  const int gap = 10;
  for (int i = 1; i <= 10; ++i) {
    const int bx = barsX + (i - 1) * (barW + gap);
    const bool lit = (i <= currentVal);
    // Slightly taller staircase visual for cute clarity
    const int barH = 38 + (i * 3);
    const int by = y + 72 - barH;
    canvas.fillRoundRect(bx, by, barW, barH, 10, rgb(lit ? activeCol : 0xF3E8EE));
    canvas.drawRoundRect(bx, by, barW, barH, 10, rgb(lit ? activeDark : kColCardBorder));
    drawTextCentered(String(i), bx + barW / 2, by + barH / 2,
                     &fonts::FreeSansBold9pt7b, 0.95f, lit ? 0xFFFFFF : kColMuted);
    addHit(bx, y, barW, 76, setAct, i);
  }

  // [+] button
  const int plusX = barsX + 10 * (barW + gap) + 6;
  drawButton3D(plusX, y, 76, 72, kColCard, kColShadow, 16);
  drawTextCentered("+", plusX + 38, y + 36, &fonts::FreeSansBold24pt7b, 1.0f, kColInk);
  addHit(plusX, y, 76, 72, stepAct, +1);

  if (allowZero) {
    const int muteX = plusX + 90;
    const bool isMuted = (currentVal == 0);
    drawButton3D(muteX, y, 96, 72, isMuted ? kColCoral : kColPinkBg,
                 isMuted ? kColCoralDark : kColPink, 16);
    drawTextCentered("靜音", muteX + 48, y + 36, &fonts::efontTW_24_b, 0.95f,
                     isMuted ? 0xFFFFFF : kColPinkDark);
    addHit(muteX, y, 96, 72, setAct, 0);
  }
}

void renderModalOverlay() {
  if (activeModal == OverlayModal::kNone) return;

  // Clear background hitZones so clicks only interact with the modal (or close backdrop)
  hitZones.clear();
  addHit(0, 0, kScreenW, kScreenH, kActCloseModal);

  if (activeModal == OverlayModal::kVolume) {
    const int mx = 100;
    const int my = 176;
    const int mw = 1080;
    const int mh = 340;
    drawSoftCard(mx, my, mw, mh, kColCard, kColSky, 30, 4);
    addHit(mx, my, mw, mh, kActNone);  // Swallow clicks inside modal box

    drawSpeakerIcon(mx + 56, my + 56, 3, kColSkyDark);
    const uint8_t vol = store.volumeStep();
    drawTextLeft("音量調整（10 格）：" + (vol == 0 ? String("靜音") : (String(vol) + " / 10")),
                 mx + 96, my + 56, &fonts::efontTW_24_b, 1.35f, kColInk);

    drawTenStepRow(mx + 42, my + 126, vol, true, kColSky, kColSkyDark,
                   kActSetVolume, kActStepVolume);

    drawButton3D(kScreenW / 2 - 140, my + 240, 280, 72, kColPink, kColPinkDark, 20);
    drawTextCentered("完成並記憶", kScreenW / 2, my + 276, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(kScreenW / 2 - 140, my + 240, 280, 72, kActCloseModal);
  } else if (activeModal == OverlayModal::kSettings) {
    const int mx = 100;
    const int my = 96;
    const int mw = 1080;
    const int mh = 528;
    drawSoftCard(mx, my, mw, mh, kColCard, kColPink, 30, 4);
    addHit(mx, my, mw, mh, kActNone);

    // Header
    canvas.fillRoundRect(mx + 4, my + 4, mw - 8, 76, 26, rgb(kColPink));
    canvas.fillRect(mx + 4, my + 52, mw - 8, 28, rgb(kColPink));
    drawGearIcon(mx + 48, my + 42, 13, 0xFFFFFF);
    drawTextLeft("系統設定（調整後自動記憶）", mx + 76, my + 42,
                 &fonts::efontTW_24_b, 1.3f, 0xFFFFFF);

    // Row 1: Brightness (10 steps)
    const uint8_t bri = store.brightnessStep();
    drawSunIcon(mx + 54, my + 126, 15, kColPeach);
    drawTextLeft("螢幕亮度：" + String(bri * 10) + "%（第 " + String(bri) + " / 10 格）",
                 mx + 86, my + 126, &fonts::efontTW_24_b, 1.18f, kColInk);
    drawTenStepRow(mx + 76, my + 160, bri, false, kColPeach, kColPeachDark,
                   kActSetBrightness, kActStepBrightness);

    // Row 2: Volume (10 steps)
    const uint8_t vol = store.volumeStep();
    drawSpeakerIcon(mx + 54, my + 286, 2, kColSkyDark);
    drawTextLeft("喇叭音量：" + (vol == 0 ? String("靜音") : (String(vol) + " / 10 格")),
                 mx + 86, my + 286, &fonts::efontTW_24_b, 1.18f, kColInk);
    drawTenStepRow(mx + 42, my + 320, vol, true, kColSky, kColSkyDark,
                   kActSetVolume, kActStepVolume);

    // Done button
    drawButton3D(kScreenW / 2 - 150, my + 428, 300, 74, kColMint, kColMintDark, 20);
    drawTextCentered("完成並記憶設定", kScreenW / 2, my + 465, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(kScreenW / 2 - 150, my + 428, 300, 74, kActCloseModal);
  }
}

void renderCurrentScreen() {
  hitZones.clear();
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
  canvas.pushSprite(0, 0);
  uiDirty = false;
  headerOnlyDirty = false;
}

void renderHeaderPartial() {
  if (activeModal != OverlayModal::kNone || currentScreen == Screen::kResult) {
    headerOnlyDirty = false;
    return;
  }
  // Redraw only the top 88px header band into canvas and clip-push ONLY those 88 lines
  switch (currentScreen) {
    case Screen::kHome:
      renderHomeHeader();
      break;
    case Screen::kUnitHub:
      renderUnitHubHeader();
      break;
    case Screen::kFlashcard:
      renderFlashcardHeader();
      break;
    case Screen::kQuiz:
      renderQuizHeader();
      break;
    default:
      headerOnlyDirty = false;
      return;
  }
  M5.Display.setClipRect(0, 0, kScreenW, kTopBarH);
  canvas.pushSprite(0, 0);
  M5.Display.clearClipRect();
  headerOnlyDirty = false;
}

void openFlashcardsForActiveUnit() {
  cardList = isMistakeSession ? store.mistakeWords() : store.wordsInUnit(activeUnitIdx);
  if (cardList.empty()) {
    currentScreen = Screen::kHome;
    uiDirty = true;
    return;
  }
  cardPos = 0;
  revealedChinese = false;
  currentScreen = Screen::kFlashcard;
  uiDirty = true;
  audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
}

void startQuizWithMode(trainer::QuizMode mode) {
  lastQuizMode = mode;
  auto pool = isMistakeSession ? store.mistakeWords() : store.wordsInUnit(activeUnitIdx);
  if (pool.empty()) {
    currentScreen = Screen::kHome;
    uiDirty = true;
    return;
  }
  quiz.startSession(store, pool, mode, 10);
  currentScreen = Screen::kQuiz;
  uiDirty = true;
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
  uiDirty = true;
}

void applyBrightness(int nextBri) {
  if (nextBri < 1) nextBri = 1;
  if (nextBri > 10) nextBri = 10;
  store.setBrightnessStep(static_cast<uint8_t>(nextBri));
  M5.Display.setBrightness(store.brightnessPwm());
  uiDirty = true;
}

void handleAction(const HitZone& hit) {
  const auto act = static_cast<ActionId>(hit.id);
  switch (act) {
    case kActNone:
      break;
    case kActOpenVolumeModal:
      activeModal = OverlayModal::kVolume;
      uiDirty = true;
      break;
    case kActOpenSettingsModal:
      activeModal = OverlayModal::kSettings;
      uiDirty = true;
      break;
    case kActCloseModal:
      activeModal = OverlayModal::kNone;
      store.flushIfNeeded(millis(), true);
      uiDirty = true;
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
    case kActMistakes:
      isMistakeSession = true;
      startQuizWithMode(trainer::QuizMode::kMixed);
      break;
    case kActOpenUnit:
      isMistakeSession = false;
      activeUnitIdx = static_cast<size_t>(hit.arg);
      currentScreen = Screen::kUnitHub;
      uiDirty = true;
      break;
    case kActBackHome:
      audioPlayer.stop();
      store.flushIfNeeded(millis(), true);
      isMistakeSession = false;
      currentScreen = Screen::kHome;
      uiDirty = true;
      break;
    case kActBackUnit:
      audioPlayer.stop();
      store.flushIfNeeded(millis(), true);
      currentScreen = Screen::kUnitHub;
      uiDirty = true;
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
      uiDirty = true;
      break;
    case kActToggleMastered:
      if (!cardList.empty()) {
        const size_t wIdx = cardList[cardPos];
        const bool wasMastered = store.progress(wIdx).mastery >= 3;
        store.setMastery(wIdx, wasMastered ? 1 : 3);
        if (!wasMastered) audioPlayer.playSfxOk();
        uiDirty = true;
      }
      break;
    case kActPrevCard:
      if (!cardList.empty()) {
        cardPos = (cardPos == 0) ? (cardList.size() - 1) : (cardPos - 1);
        revealedChinese = false;
        uiDirty = true;
        audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
      }
      break;
    case kActNextCard:
      if (!cardList.empty()) {
        cardPos = (cardPos + 1) % cardList.size();
        revealedChinese = false;
        uiDirty = true;
        audioPlayer.playWord(store.word(cardList[cardPos]).id, false);
      }
      break;
    case kActQuizOption: {
      const bool ok = quiz.submitOption(store, hit.arg);
      if (ok) audioPlayer.playSfxOk();
      else audioPlayer.playSfxErr();
      uiDirty = true;
      break;
    }
    case kActQuizTile:
      if (quiz.tapTile(static_cast<size_t>(hit.arg))) {
        uiDirty = true;
      }
      break;
    case kActQuizBackspace:
      quiz.backspaceTile();
      uiDirty = true;
      break;
    case kActQuizClear:
      quiz.clearTiles();
      uiDirty = true;
      break;
    case kActQuizCheckSpell: {
      const bool ok = quiz.submitSpelling(store);
      if (ok) audioPlayer.playSfxOk();
      else audioPlayer.playSfxErr();
      uiDirty = true;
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
      uiDirty = true;
      break;
    case kActRetryQuiz:
      startQuizWithMode(lastQuizMode);
      break;
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  cfg.internal_spk = true;
  cfg.internal_mic = false;
  M5.begin(cfg);

  M5.Display.setRotation(1);
  M5.Display.fillScreen(rgb(kColBg));

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(kScreenW, kScreenH)) {
    Serial.println("[UI] Failed to allocate 1280x720 PSRAM sprite!");
  }

  audioPlayer.init();
  store.init(audioPlayer.sdFs());

  // Restore saved brightness & 10-step volume from NVS
  M5.Display.setBrightness(store.brightnessPwm());
  audioPlayer.setVolumeStep(store.volumeStep());

  batteryMonitor.update(millis(), true);

  uiDirty = true;
  renderCurrentScreen();
}

void loop() {
  M5.update();
  const uint32_t nowMs = millis();

  const auto td = M5.Touch.getDetail();
  if (td.wasPressed()) {
    const int tx = td.x;
    const int ty = td.y;
    for (int i = static_cast<int>(hitZones.size()) - 1; i >= 0; --i) {
      if (hitZones[i].rect.contains(tx, ty)) {
        handleAction(hitZones[i]);
        break;
      }
    }
  }

  if (batteryMonitor.update(nowMs)) {
    headerOnlyDirty = true;
  }

  if (uiDirty) {
    renderCurrentScreen();
  } else if (headerOnlyDirty) {
    renderHeaderPartial();
  }

  // Non-blocking debounced NVS save during idle
  store.flushIfNeeded(nowMs, false);

  vTaskDelay(1);
}
