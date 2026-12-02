#include <M5Unified.h>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "audio_player.h"
#include "quiz_engine.h"
#include "vocab_store.h"

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;

// Duolingo-inspired bright kid-friendly palette (RGB888)
constexpr uint32_t kColBg = 0xF4F7FB;
constexpr uint32_t kColCard = 0xFFFFFF;
constexpr uint32_t kColCardBorder = 0xDCE4F0;
constexpr uint32_t kColInk = 0x1E293B;
constexpr uint32_t kColMuted = 0x64748B;
constexpr uint32_t kColGreen = 0x58CC02;
constexpr uint32_t kColGreenDark = 0x46A302;
constexpr uint32_t kColGreenBg = 0xE7F9D7;
constexpr uint32_t kColBlue = 0x1CB0F6;
constexpr uint32_t kColBlueDark = 0x148DC7;
constexpr uint32_t kColBlueBg = 0xE0F5FE;
constexpr uint32_t kColAmber = 0xF59E0B;
constexpr uint32_t kColAmberBg = 0xFEF3C7;
constexpr uint32_t kColRed = 0xEF4444;
constexpr uint32_t kColRedDark = 0xDC2626;
constexpr uint32_t kColRedBg = 0xFEE2E2;
constexpr uint32_t kColPurple = 0x8B5CF6;
constexpr uint32_t kColTopBar = 0xFFFFFF;

enum class Screen : uint8_t {
  kHome = 0,
  kUnitHub = 1,
  kFlashcard = 2,
  kQuiz = 3,
  kResult = 4,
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

// Action IDs for touch handling
enum ActionId : int {
  kActNone = 0,
  kActVolume,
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

Screen currentScreen = Screen::kHome;
bool uiDirty = true;
std::vector<HitZone> hitZones;

size_t activeUnitIdx = 0;
bool isMistakeSession = false;
trainer::QuizMode lastQuizMode = trainer::QuizMode::kMixed;

// Flashcard state
std::vector<size_t> cardList;
size_t cardPos = 0;
bool hideChinese = false;
bool revealedChinese = false;

// Helper to convert 0xRRGGBB to M5GFX color
uint32_t rgb(uint32_t hex) {
  return M5.Display.color888((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF);
}

void addHit(int x, int y, int w, int h, ActionId id, int arg = 0) {
  hitZones.push_back(HitZone{{x, y, w, h}, static_cast<int>(id), arg});
}

void drawButton3D(int x, int y, int w, int h, uint32_t faceCol, uint32_t shadowCol,
                  int radius = 16, bool pressed = false) {
  const int depth = pressed ? 2 : 5;
  canvas.fillRoundRect(x, y + depth, w, h, radius, rgb(shadowCol));
  canvas.fillRoundRect(x, y, w, h, radius, rgb(faceCol));
}

void drawOutlineCard(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol,
                     int radius = 18, int borderW = 3) {
  canvas.fillRoundRect(x, y, w, h, radius, rgb(borderCol));
  canvas.fillRoundRect(x + borderW, y + borderW, w - borderW * 2, h - borderW * 2,
                       std::max(4, radius - borderW), rgb(fillCol));
}

void drawSpeakerIcon(int cx, int cy, int scale, uint32_t color) {
  const uint32_t c = rgb(color);
  // Speaker body + cone
  canvas.fillRect(cx - 10 * scale / 2, cy - 5 * scale / 2, 5 * scale / 2, 10 * scale / 2, c);
  canvas.fillTriangle(
      cx - 5 * scale / 2, cy - 5 * scale / 2,
      cx - 5 * scale / 2, cy + 5 * scale / 2,
      cx + 2 * scale / 2, cy - 10 * scale / 2, c);
  canvas.fillTriangle(
      cx - 5 * scale / 2, cy + 5 * scale / 2,
      cx + 2 * scale / 2, cy - 10 * scale / 2,
      cx + 2 * scale / 2, cy + 10 * scale / 2, c);
  // Sound wave arcs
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
  // Simple crisp 5-point-like star using two triangles + center fill
  canvas.fillTriangle(cx, cy - r, cx - r * 7 / 10, cy + r * 6 / 10, cx + r * 7 / 10, cy + r * 6 / 10, c);
  canvas.fillTriangle(cx, cy + r, cx - r * 8 / 10, cy - r * 3 / 10, cx + r * 8 / 10, cy - r * 3 / 10, c);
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

// Wrap ASCII/English text cleanly across lines within maxWidth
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

void drawVolumeBadge(int x, int y, int w, int h) {
  const uint8_t vol = store.volumeLevel();
  const char* label = (vol == 0) ? "靜音" : (vol == 1 ? "音量:中" : "音量:大");
  const uint32_t bg = (vol == 0) ? 0xE2E8F0 : kColBlueBg;
  const uint32_t ink = (vol == 0) ? kColMuted : kColBlueDark;
  drawOutlineCard(x, y, w, h, bg, (vol == 0) ? 0xCBD5E1 : kColBlue, 14, 2);
  drawSpeakerIcon(x + 26, y + h / 2, 2, ink);
  drawTextLeft(label, x + 48, y + h / 2, &fonts::efontTW_24_b, 0.9f, ink);
  addHit(x, y, w, h, kActVolume);
}

// ========================== SCREEN 1: HOME ==========================
void renderHome() {
  canvas.fillScreen(rgb(kColBg));

  // Top Header Bar
  canvas.fillRect(0, 0, kScreenW, 88, rgb(kColTopBar));
  canvas.fillRect(0, 86, kScreenW, 2, rgb(kColCardBorder));

  drawTextLeft("國小五年級英文單字樂園", 28, 32, &fonts::efontTW_24_b, 1.25f, kColInk);
  String subInfo = "教育部核心 " + String(store.wordCount()) + " 字  |  已熟記 " +
                   String(store.totalMasteredCount()) + "/" + String(store.wordCount());
  drawTextLeft(subInfo, 30, 66, &fonts::efontTW_24_b, 0.85f, kColMuted);

  // Streak & XP pills
  drawOutlineCard(560, 18, 142, 52, kColAmberBg, kColAmber, 14, 2);
  drawTextCentered("連勝 " + String(store.streak()), 631, 44, &fonts::efontTW_24_b, 0.95f, 0xB45309);

  drawOutlineCard(714, 18, 158, 52, kColGreenBg, kColGreen, 14, 2);
  drawStarIcon(738, 44, 11, kColGreenDark);
  drawTextLeft(String(store.totalXp()) + " XP", 758, 44, &fonts::efontTW_24_b, 0.95f, kColGreenDark);

  // Mistakes Review button
  const size_t mistakes = store.mistakeWords().size();
  const uint32_t mBg = mistakes > 0 ? kColRedBg : 0xF1F5F9;
  const uint32_t mBd = mistakes > 0 ? kColRed : 0xCBD5E1;
  const uint32_t mInk = mistakes > 0 ? kColRedDark : kColMuted;
  drawOutlineCard(884, 18, 196, 52, mBg, mBd, 14, 2);
  drawTextCentered("錯題複習 (" + String(mistakes) + ")", 982, 44, &fonts::efontTW_24_b, 0.92f, mInk);
  if (mistakes > 0) {
    addHit(884, 18, 196, 52, kActMistakes);
  }

  // Volume toggle
  drawVolumeBadge(1092, 18, 162, 52);

  // SD Audio Pack status banner (thin info strip)
  const int stripY = 98;
  if (audioPlayer.hasAudioPack()) {
    canvas.fillRoundRect(28, stripY, kScreenW - 56, 36, 10, rgb(kColGreenBg));
    drawTextLeft("SD 離線真人語音包已就緒（支援標準語速 / 0.75x 慢速 / 完整例句朗讀）",
                 46, stripY + 18, &fonts::efontTW_24_b, 0.8f, kColGreenDark);
  } else {
    canvas.fillRoundRect(28, stripY, kScreenW - 56, 36, 10, rgb(kColAmberBg));
    drawTextLeft("提示：未偵測到 SD 語音包 (/english_trainer/audio)，文字複習與測驗仍可正常使用！",
                 46, stripY + 18, &fonts::efontTW_24_b, 0.8f, 0x92400E);
  }

  // 10 Unit Cards (2 rows x 5 cols)
  const int startX = 28;
  const int startY = 150;
  const int gapX = 18;
  const int gapY = 20;
  const int cardW = (kScreenW - startX * 2 - gapX * 4) / 5;  // 230 px
  const int cardH = 262;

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

    // Card shell
    drawOutlineCard(x, y, cardW, cardH, kColCard, kColCardBorder, 20, 3);
    // Colored top header band
    canvas.fillRoundRect(x + 3, y + 3, cardW - 6, 74, 17, rgb(u.colorRgb));
    canvas.fillRect(x + 3, y + 54, cardW - 6, 23, rgb(u.colorRgb));

    drawTextCentered("UNIT " + String(i + 1), x + cardW / 2, y + 26,
                     &fonts::FreeSansBold12pt7b, 0.9f, 0xFFFFFF);
    drawTextCentered(u.titleEn, x + cardW / 2, y + 56,
                     &fonts::FreeSans9pt7b, 1.0f, 0xE2E8F0);

    // Chinese title
    drawTextCentered(u.titleZh, x + cardW / 2, y + 118, &fonts::efontTW_24_b, 1.25f, kColInk);

    // 3-star progress indicator
    const int stars = (pct >= 90) ? 3 : (pct >= 50 ? 2 : (pct >= 20 ? 1 : 0));
    for (int s = 0; s < 3; ++s) {
      drawStarIcon(x + cardW / 2 - 34 + s * 34, y + 166, 12,
                   s < stars ? kColAmber : 0xE2E8F0);
    }

    // Progress bar
    const int barX = x + 20;
    const int barY = y + 202;
    const int barW = cardW - 40;
    canvas.fillRoundRect(barX, barY, barW, 14, 7, rgb(0xE2E8F0));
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
void renderUnitHub() {
  canvas.fillScreen(rgb(kColBg));
  const trainer::UnitInfo& u = store.unit(activeUnitIdx);
  const auto uWords = store.wordsInUnit(activeUnitIdx);
  const size_t masteredW = store.masteredCountInUnit(activeUnitIdx);

  // Top Bar
  canvas.fillRect(0, 0, kScreenW, 88, rgb(kColTopBar));
  canvas.fillRect(0, 86, kScreenW, 2, rgb(kColCardBorder));

  drawButton3D(24, 16, 136, 52, 0xF1F5F9, 0xCBD5E1, 14);
  drawTextCentered("< 主頁", 92, 42, &fonts::efontTW_24_b, 1.0f, kColInk);
  addHit(24, 16, 136, 52, kActBackHome);

  drawTextLeft("Unit " + String(activeUnitIdx + 1) + "  " + u.titleZh + "  (" + u.titleEn + ")",
               186, 44, &fonts::efontTW_24_b, 1.25f, kColInk);
  drawVolumeBadge(1092, 18, 162, 52);

  // Left: Unit Summary + Flashcard Big Action
  drawOutlineCard(36, 120, 560, 556, kColCard, kColCardBorder, 24, 3);
  canvas.fillRoundRect(39, 123, 554, 120, 21, rgb(u.colorRgb));
  canvas.fillRect(39, 200, 554, 43, rgb(u.colorRgb));

  drawTextCentered(u.titleZh, 316, 168, &fonts::efontTW_24_b, 1.8f, 0xFFFFFF);
  drawTextCentered(u.titleEn + "  -  " + String(uWords.size()) + " Words",
                   316, 216, &fonts::FreeSansBold12pt7b, 1.0f, 0xE2E8F0);

  drawTextCentered("已熟記進度：" + String(masteredW) + " / " + String(uWords.size()) + " 字",
                   316, 294, &fonts::efontTW_24_b, 1.15f, kColInk);

  // Word preview chips (first 8 words)
  int chipX = 68;
  int chipY = 336;
  for (size_t i = 0; i < std::min<size_t>(uWords.size(), 8); ++i) {
    const String& w = store.word(uWords[i]).word;
    const int cw = 122;
    drawOutlineCard(chipX, chipY, cw, 44, 0xF8FAFC, 0xE2E8F0, 12, 2);
    drawTextCentered(w, chipX + cw / 2, chipY + 22, &fonts::FreeSans9pt7b, 1.0f, kColInk);
    chipX += cw + 8;
    if ((i + 1) % 4 == 0) {
      chipX = 68;
      chipY += 54;
    }
  }
  drawTextCentered("... 共 " + String(uWords.size()) + " 個核心單字與例句",
                   316, 468, &fonts::efontTW_24_b, 0.9f, kColMuted);

  // Big Flashcard Review Button
  drawButton3D(76, 514, 480, 120, kColBlue, kColBlueDark, 20);
  drawSpeakerIcon(142, 574, 3, 0xFFFFFF);
  drawTextLeft("先複習單字卡（點擊發音＋例句）", 184, 558, &fonts::efontTW_24_b, 1.08f, 0xFFFFFF);
  drawTextLeft("標準語速  /  0.75x 慢速  /  翻卡自測", 184, 600, &fonts::efontTW_24_b, 0.85f, 0xE0F2FE);
  addHit(76, 514, 480, 120, kActStartFlashcard);

  // Right: Duolingo-style Quiz Modes
  drawTextLeft("選擇測驗模式（闖關賺 XP！）", 636, 140, &fonts::efontTW_24_b, 1.2f, kColInk);

  // 1. Featured Mixed Challenge
  drawButton3D(636, 174, 604, 126, kColGreen, kColGreenDark, 20);
  drawStarIcon(694, 237, 22, 0xFEF08A);
  drawTextLeft("綜合闖關測驗（推薦・10 題）", 740, 218, &fonts::efontTW_24_b, 1.22f, 0xFFFFFF);
  drawTextLeft("聽音選字 + 中英配對 + 例句選詞 + 拼字填空", 740, 264, &fonts::efontTW_24_b, 0.88f, 0xDCFCE7);
  addHit(636, 174, 604, 126, kActStartQuiz, static_cast<int>(trainer::QuizMode::kMixed));

  // 4 specialized mode buttons (2x2)
  struct ModeBtn {
    const char* title;
    const char* desc;
    uint32_t col;
    uint32_t dark;
    trainer::QuizMode mode;
  };
  const ModeBtn modes[4] = {
      {"聽音選字", "聽英文發音選出單字", 0x0EA5E9, 0x0284C7, trainer::QuizMode::kListening},
      {"中英配對", "快速 4 選 1 詞彙測驗", 0x8B5CF6, 0x6D28D9, trainer::QuizMode::kChoice},
      {"例句選詞填空", "看句子挖空選正確字", 0xF59E0B, 0xD97706, trainer::QuizMode::kClozeChoice},
      {"例句拼字填空", "點字母磚拼出正確字", 0xEC4899, 0xBE185D, trainer::QuizMode::kClozeSpell},
  };

  for (int i = 0; i < 4; ++i) {
    const int col = i % 2;
    const int row = i / 2;
    const int bx = 636 + col * 310;
    const int by = 326 + row * 176;
    drawButton3D(bx, by, 294, 152, modes[i].col, modes[i].dark, 20);
    drawTextCentered(modes[i].title, bx + 147, by + 56, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
    drawTextCentered(modes[i].desc, bx + 147, by + 108, &fonts::efontTW_24_b, 0.85f, 0xF8FAFC);
    addHit(bx, by, 294, 152, kActStartQuiz, static_cast<int>(modes[i].mode));
  }
}

// ========================== SCREEN 3: FLASHCARD ==========================
void renderFlashcard() {
  canvas.fillScreen(rgb(kColBg));
  if (cardList.empty()) return;

  const size_t wordIdx = cardList[cardPos];
  const trainer::WordEntry& w = store.word(wordIdx);
  const trainer::WordProgress& p = store.progress(wordIdx);
  const trainer::UnitInfo& u = store.unit(w.unitIndex);

  // Top Bar
  canvas.fillRect(0, 0, kScreenW, 84, rgb(kColTopBar));
  canvas.fillRect(0, 82, kScreenW, 2, rgb(kColCardBorder));

  drawButton3D(24, 14, 136, 52, 0xF1F5F9, 0xCBD5E1, 14);
  drawTextCentered("< 返回", 92, 40, &fonts::efontTW_24_b, 1.0f, kColInk);
  addHit(24, 14, 136, 52, isMistakeSession ? kActBackHome : kActBackUnit);

  drawTextLeft(u.titleZh + "  單字複習卡", 184, 42, &fonts::efontTW_24_b, 1.15f, kColInk);

  // Progress pill
  drawOutlineCard(610, 18, 150, 48, 0xF1F5F9, 0xCBD5E1, 14, 2);
  drawTextCentered(String(cardPos + 1) + " / " + String(cardList.size()),
                   685, 42, &fonts::FreeSansBold12pt7b, 1.0f, kColInk);

  // Hide Chinese toggle
  drawOutlineCard(780, 18, 292, 48, hideChinese ? kColAmberBg : 0xF8FAFC,
                  hideChinese ? kColAmber : 0xCBD5E1, 14, 2);
  drawTextCentered(hideChinese ? "自測模式：隱藏中文(開)" : "自測模式：顯示中文",
                   926, 42, &fonts::efontTW_24_b, 0.88f, hideChinese ? 0x92400E : kColMuted);
  addHit(780, 18, 292, 48, kActToggleHideZh);

  drawVolumeBadge(1092, 16, 162, 50);

  // Main Flashcard Box
  const int cx = 64;
  const int cy = 108;
  const int cw = kScreenW - 128;
  const int ch = 480;
  drawOutlineCard(cx, cy, cw, ch, kColCard, kColCardBorder, 26, 3);

  // Mastery badge top-left inside card
  const bool isMastered = (p.mastery >= 3);
  drawOutlineCard(cx + 28, cy + 24, 164, 44,
                  isMastered ? kColGreenBg : 0xF1F5F9,
                  isMastered ? kColGreen : 0xCBD5E1, 12, 2);
  drawTextCentered(isMastered ? "已熟記 ★" : "學習中",
                   cx + 110, cy + 46, &fonts::efontTW_24_b, 0.9f,
                   isMastered ? kColGreenDark : kColMuted);

  // Pronunciation buttons top-right inside card
  drawButton3D(cx + cw - 416, cy + 20, 190, 56, kColBlue, kColBlueDark, 16);
  drawSpeakerIcon(cx + cw - 384, cy + 48, 2, 0xFFFFFF);
  drawTextLeft("標準發音", cx + cw - 356, cy + 48, &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
  addHit(cx + cw - 416, cy + 20, 190, 56, kActPlayWord);

  drawButton3D(cx + cw - 210, cy + 20, 182, 56, 0x0EA5A4, 0x0F766E, 16);
  drawTextCentered("0.75x 慢速", cx + cw - 119, cy + 48, &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
  addHit(cx + cw - 210, cy + 20, 182, 56, kActPlaySlow);

  // Big English Word (tap word area also plays pronunciation!)
  const float wordScale = (w.word.length() > 11) ? 1.55f : 2.0f;
  drawTextCentered(w.word, kScreenW / 2, cy + 150, &fonts::FreeSansBold24pt7b, wordScale, kColInk);
  addHit(cx + 120, cy + 88, cw - 240, 118, kActPlayWord);

  // POS pill + Traditional Chinese meaning
  if (!hideChinese || revealedChinese) {
    drawOutlineCard(kScreenW / 2 - 220, cy + 216, 440, 62, 0xF8FAFC, 0xE2E8F0, 16, 2);
    drawTextCentered("(" + w.pos + ")  " + w.zh, kScreenW / 2, cy + 247,
                     &fonts::efontTW_24_b, 1.35f, u.colorRgb);
  } else {
    drawOutlineCard(kScreenW / 2 - 220, cy + 216, 440, 62, kColAmberBg, kColAmber, 16, 2);
    drawTextCentered("點這裡偷看中文意思", kScreenW / 2, cy + 247,
                     &fonts::efontTW_24_b, 1.05f, 0x92400E);
    addHit(kScreenW / 2 - 220, cy + 216, 440, 62, kActToggleHideZh, 1);
  }

  // Example Sentence Box (tappable to play full sentence WAV!)
  const int sx = cx + 36;
  const int sy = cy + 306;
  const int sw = cw - 72;
  const int sh = 144;
  drawOutlineCard(sx, sy, sw, sh, kColBlueBg, kColBlue, 18, 2);
  drawSpeakerIcon(sx + 44, sy + 48, 2, kColBlueDark);
  drawTextLeft("點例句聽整句朗讀：", sx + 74, sy + 32, &fonts::efontTW_24_b, 0.85f, kColBlueDark);
  drawWrappedEnglish(w.sentence, sx + sw / 2 + 12, sy + 76, sw - 90, 34,
                     &fonts::FreeSansBold12pt7b, 1.08f, kColInk);
  if (!hideChinese || revealedChinese) {
    drawTextCentered(w.sentenceZh, sx + sw / 2, sy + 120, &fonts::efontTW_24_b, 0.92f, kColMuted);
  }
  addHit(sx, sy, sw, sh, kActPlaySentence);

  // Bottom Navigation Bar
  const int by = 612;
  drawButton3D(64, by, 260, 82, 0xFFFFFF, 0xCBD5E1, 18);
  drawTextCentered("< 上一個", 194, by + 41, &fonts::efontTW_24_b, 1.15f, kColInk);
  addHit(64, by, 260, 82, kActPrevCard);

  drawButton3D(364, by, 552, 82,
               isMastered ? kColAmber : kColGreen,
               isMastered ? 0xD97706 : kColGreenDark, 18);
  drawTextCentered(isMastered ? "標記為還不熟（多練習）" : "我背起來了！（標記已熟記）",
                   640, by + 41, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
  addHit(364, by, 552, 82, kActToggleMastered);

  drawButton3D(956, by, 260, 82, kColBlue, kColBlueDark, 18);
  drawTextCentered("下一個 >", 1086, by + 41, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
  addHit(956, by, 260, 82, kActNextCard);
}

// ========================== SCREEN 4: QUIZ ==========================
void renderQuiz() {
  canvas.fillScreen(rgb(kColBg));
  if (!quiz.isActive()) return;

  const trainer::QuizQuestion& q = quiz.current();
  const trainer::WordEntry& w = store.word(q.wordIdx);

  // Top Bar: Exit X, Progress Bar, Combo, Hearts
  canvas.fillRect(0, 0, kScreenW, 82, rgb(kColTopBar));
  canvas.fillRect(0, 80, kScreenW, 2, rgb(kColCardBorder));

  drawButton3D(24, 14, 96, 50, 0xF1F5F9, 0xCBD5E1, 14);
  drawTextCentered("離開", 72, 39, &fonts::efontTW_24_b, 0.95f, kColMuted);
  addHit(24, 14, 96, 50, isMistakeSession ? kActBackHome : kActBackUnit);

  // Progress bar
  const int barX = 148;
  const int barW = 620;
  canvas.fillRoundRect(barX, 28, barW, 24, 12, rgb(0xE2E8F0));
  const int progW = std::max(24, static_cast<int>((barW * quiz.currentNumber()) / std::max<size_t>(1, quiz.totalQuestions())));
  canvas.fillRoundRect(barX, 28, progW, 24, 12, rgb(kColGreen));
  drawTextCentered(String(quiz.currentNumber()) + " / " + String(quiz.totalQuestions()),
                   barX + barW / 2, 40, &fonts::FreeSansBold9pt7b, 1.0f, 0xFFFFFF);

  // Combo pill
  if (quiz.combo() >= 2) {
    drawOutlineCard(788, 18, 152, 44, kColAmberBg, kColAmber, 12, 2);
    drawTextCentered("連對 x" + String(quiz.combo()), 864, 40, &fonts::efontTW_24_b, 0.9f, 0xB45309);
  } else if (q.isRetry) {
    drawOutlineCard(788, 18, 152, 44, kColRedBg, kColRed, 12, 2);
    drawTextCentered("錯題重練", 864, 40, &fonts::efontTW_24_b, 0.9f, kColRedDark);
  }

  // 5 Hearts
  for (uint8_t h = 0; h < quiz.maxHearts(); ++h) {
    drawHeartIcon(986 + h * 50, 40, 14, h < quiz.hearts() ? kColRed : 0xCBD5E1);
  }

  // Prompt Area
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
  drawTextLeft(promptTitle, 56, 114, &fonts::efontTW_24_b, 1.1f, kColMuted);

  // Prompt Card
  if (q.kind == trainer::QuestionKind::kListenPickWord) {
    drawOutlineCard(56, 142, kScreenW - 112, 168, kColCard, kColCardBorder, 22, 3);
    drawButton3D(310, 174, 340, 102, kColBlue, kColBlueDark, 20);
    drawSpeakerIcon(370, 225, 3, 0xFFFFFF);
    drawTextLeft("點我再聽一次", 418, 225, &fonts::efontTW_24_b, 1.2f, 0xFFFFFF);
    addHit(310, 174, 340, 102, kActPlayWord);

    drawButton3D(680, 174, 290, 102, 0x0EA5A4, 0x0F766E, 20);
    drawTextCentered("0.75x 慢速播放", 825, 225, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(680, 174, 290, 102, kActPlaySlow);
  } else if (q.kind == trainer::QuestionKind::kEnToZh) {
    drawOutlineCard(56, 142, kScreenW - 112, 168, kColCard, kColCardBorder, 22, 3);
    drawTextCentered(w.word, kScreenW / 2 - 40, 214, &fonts::FreeSansBold24pt7b, 1.65f, kColInk);
    drawTextCentered("(" + w.pos + ")", kScreenW / 2 - 40, 276, &fonts::efontTW_24_b, 0.95f, kColMuted);
    drawButton3D(kScreenW - 260, 186, 164, 78, kColBlue, kColBlueDark, 16);
    drawSpeakerIcon(kScreenW - 224, 225, 2, 0xFFFFFF);
    drawTextLeft("發音", kScreenW - 196, 225, &fonts::efontTW_24_b, 1.0f, 0xFFFFFF);
    addHit(kScreenW - 260, 186, 164, 78, kActPlayWord);
  } else if (q.kind == trainer::QuestionKind::kZhToEn) {
    drawOutlineCard(56, 142, kScreenW - 112, 168, kColCard, kColCardBorder, 22, 3);
    drawTextCentered(w.zh, kScreenW / 2, 216, &fonts::efontTW_24_b, 2.0f, kColInk);
    drawTextCentered("詞性：" + w.pos, kScreenW / 2, 276, &fonts::efontTW_24_b, 0.95f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeChoice) {
    drawOutlineCard(56, 142, kScreenW - 112, 168, kColCard, kColCardBorder, 22, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2, 206, kScreenW - 220, 42,
                       &fonts::FreeSansBold18pt7b, 1.0f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh, kScreenW / 2, 278, &fonts::efontTW_24_b, 0.98f, kColMuted);
  } else if (q.kind == trainer::QuestionKind::kClozeSpell) {
    drawOutlineCard(56, 138, kScreenW - 112, 146, kColCard, kColCardBorder, 22, 3);
    const String shownSent = quiz.hasAnsweredCurrent() ? w.sentence : w.cloze;
    drawWrappedEnglish(shownSent, kScreenW / 2 - 48, 192, kScreenW - 310, 38,
                       &fonts::FreeSansBold12pt7b, 1.15f, kColInk);
    drawTextCentered("提示：" + w.sentenceZh + "（" + w.zh + "）",
                     kScreenW / 2 - 48, 252, &fonts::efontTW_24_b, 0.92f, kColMuted);
    drawButton3D(kScreenW - 236, 174, 144, 72, kColBlue, kColBlueDark, 14);
    drawSpeakerIcon(kScreenW - 202, 210, 2, 0xFFFFFF);
    drawTextLeft("提示音", kScreenW - 176, 210, &fonts::efontTW_24_b, 0.85f, 0xFFFFFF);
    addHit(kScreenW - 236, 174, 144, 72, kActPlayWord);
  }

  // Answer Interaction Area
  if (q.kind != trainer::QuestionKind::kClozeSpell) {
    // 2x2 Large Option Buttons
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
      uint32_t shadow = 0xCBD5E1;
      uint32_t ink = kColInk;

      if (quiz.hasAnsweredCurrent()) {
        if (i == q.correctOption) {
          face = kColGreen;
          shadow = kColGreenDark;
          ink = 0xFFFFFF;
        } else if (i == quiz.selectedOption()) {
          face = kColRed;
          shadow = kColRedDark;
          ink = 0xFFFFFF;
        }
      }

      drawButton3D(bx, by, optW, optH, face, shadow, 18);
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
    // Cloze Spelling: Typed word display + Letter Tiles (2 rows x 8) + Controls
    const String typed = quiz.currentTypedWord(store);
    drawOutlineCard(190, 298, 900, 74, 0xFFFFFF, kColBlue, 16, 3);
    drawTextCentered(typed, kScreenW / 2, 335, &fonts::FreeSansBold24pt7b, 1.15f, kColInk);

    // Letter tiles grid (max 16 tiles, 8 per row)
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

      const bool used = q.tileUsed[i];
      if (used) {
        drawOutlineCard(tx, ty, tileW, tileH, 0xE2E8F0, 0xCBD5E1, 14, 2);
      } else {
        drawButton3D(tx, ty, tileW, tileH, 0xFFFFFF, 0xCBD5E1, 14);
        String ch(q.tileChars[i]);
        drawTextCentered(ch, tx + tileW / 2, ty + tileH / 2,
                         &fonts::FreeSansBold18pt7b, 1.1f, kColInk);
        if (!quiz.hasAnsweredCurrent()) {
          addHit(tx, ty, tileW, tileH, kActQuizTile, static_cast<int>(i));
        }
      }
    }

    // Action buttons when not yet answered
    if (!quiz.hasAnsweredCurrent()) {
      const int ay = 582;
      drawButton3D(190, ay, 210, 74, 0xF1F5F9, 0xCBD5E1, 16);
      drawTextCentered("退格 <-", 295, ay + 37, &fonts::efontTW_24_b, 1.05f, kColInk);
      addHit(190, ay, 210, 74, kActQuizBackspace);

      drawButton3D(424, ay, 210, 74, 0xF1F5F9, 0xCBD5E1, 16);
      drawTextCentered("全部清除", 529, ay + 37, &fonts::efontTW_24_b, 1.05f, kColMuted);
      addHit(424, ay, 210, 74, kActQuizClear);

      const bool ready = quiz.canSubmitSpelling();
      drawButton3D(666, ay, 424, 74, ready ? kColGreen : 0xCBD5E1,
                   ready ? kColGreenDark : 0x94A3B8, 16);
      drawTextCentered("確認答案", 878, ay + 37, &fonts::efontTW_24_b, 1.2f, 0xFFFFFF);
      if (ready) {
        addHit(666, ay, 424, 74, kActQuizCheckSpell);
      }
    }
  }

  // Bottom Feedback Banner (after answering)
  if (quiz.hasAnsweredCurrent()) {
    const bool ok = quiz.lastAnswerCorrect();
    const int fy = 576;
    canvas.fillRect(0, fy, kScreenW, kScreenH - fy, rgb(ok ? kColGreenBg : kColRedBg));
    canvas.fillRect(0, fy, kScreenW, 4, rgb(ok ? kColGreen : kColRed));

    if (ok) {
      drawTextLeft("太棒了！答對了！ (+10 XP)", 48, fy + 44,
                   &fonts::efontTW_24_b, 1.35f, kColGreenDark);
      drawTextLeft(w.word + "  =  " + w.zh, 48, fy + 96,
                   &fonts::efontTW_24_b, 1.05f, kColInk);
    } else {
      drawTextLeft("加油！正確答案是：" + w.word + " (" + w.zh + ")", 48, fy + 44,
                   &fonts::efontTW_24_b, 1.25f, kColRedDark);
      drawTextLeft("這題已加入錯題重練，稍後會再出現一次喔！", 48, fy + 96,
                   &fonts::efontTW_24_b, 0.95f, kColInk);
    }

    // Listen button inside feedback banner
    const bool isCloze = (q.kind == trainer::QuestionKind::kClozeChoice ||
                          q.kind == trainer::QuestionKind::kClozeSpell);
    drawButton3D(720, fy + 34, 210, 76, kColBlue, kColBlueDark, 16);
    drawSpeakerIcon(756, fy + 72, 2, 0xFFFFFF);
    drawTextLeft(isCloze ? "聽完整例句" : "聽單字發音", 784, fy + 72,
                 &fonts::efontTW_24_b, 0.95f, 0xFFFFFF);
    addHit(720, fy + 34, 210, 76, isCloze ? kActPlaySentence : kActPlayWord);

    // Continue button
    drawButton3D(956, fy + 34, 280, 76, ok ? kColGreen : kColRed,
                 ok ? kColGreenDark : kColRedDark, 16);
    drawTextCentered("繼續下一題 >", 1096, fy + 72, &fonts::efontTW_24_b, 1.15f, 0xFFFFFF);
    addHit(956, fy + 34, 280, 76, kActQuizNext);
  }
}

// ========================== SCREEN 5: RESULT ==========================
void renderResult() {
  canvas.fillScreen(rgb(kColBg));
  const bool passed = quiz.passed();
  const int acc = quiz.answeredCount() > 0
                      ? static_cast<int>((quiz.correctCount() * 100) / quiz.answeredCount())
                      : 0;
  const int stars = !passed ? 0 : (acc >= 90 ? 3 : (acc >= 70 ? 2 : 1));

  drawOutlineCard(180, 72, 920, 576, kColCard, kColCardBorder, 28, 4);
  canvas.fillRoundRect(184, 76, 912, 136, 24, rgb(passed ? kColGreen : kColAmber));
  canvas.fillRect(184, 170, 912, 42, rgb(passed ? kColGreen : kColAmber));

  drawTextCentered(passed ? "太厲害了！闖關成功！" : "愛心用完囉！再接再厲！",
                   kScreenW / 2, 144, &fonts::efontTW_24_b, 1.75f, 0xFFFFFF);

  // Stars
  for (int i = 0; i < 3; ++i) {
    drawStarIcon(kScreenW / 2 - 90 + i * 90, 274, 30, i < stars ? kColAmber : 0xE2E8F0);
  }

  // 3 Stats boxes
  struct StatBox {
    const char* label;
    String value;
    uint32_t col;
  };
  const StatBox stats[3] = {
      {"答對率", String(acc) + "%", kColBlue},
      {"獲得經驗值", "+" + String(quiz.sessionXp()) + " XP", kColGreen},
      {"最高連對", String(quiz.maxCombo()) + " 題", kColPurple},
  };

  for (int i = 0; i < 3; ++i) {
    const int sx = 240 + i * 276;
    drawOutlineCard(sx, 336, 248, 132, 0xF8FAFC, stats[i].col, 18, 3);
    drawTextCentered(stats[i].label, sx + 124, 374, &fonts::efontTW_24_b, 0.95f, kColMuted);
    drawTextCentered(stats[i].value, sx + 124, 428, &fonts::efontTW_24_b, 1.45f, stats[i].col);
  }

  drawButton3D(260, 514, 350, 92, kColBlue, kColBlueDark, 20);
  drawTextCentered("再挑戰一次", 435, 560, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
  addHit(260, 514, 350, 92, kActRetryQuiz);

  drawButton3D(670, 514, 350, 92, kColGreen, kColGreenDark, 20);
  drawTextCentered("回到單元地圖", 845, 560, &fonts::efontTW_24_b, 1.25f, 0xFFFFFF);
  addHit(670, 514, 350, 92, kActBackHome);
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
  canvas.pushSprite(0, 0);
  uiDirty = false;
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

void handleAction(const HitZone& hit) {
  const auto act = static_cast<ActionId>(hit.id);
  switch (act) {
    case kActVolume: {
      uint8_t nextVol = (store.volumeLevel() + 1) % 3;
      store.setVolumeLevel(nextVol);
      audioPlayer.setVolumeLevel(nextVol);
      if (nextVol > 0) audioPlayer.playSfxOk();
      uiDirty = true;
      break;
    }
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
      isMistakeSession = false;
      currentScreen = Screen::kHome;
      uiDirty = true;
      break;
    case kActBackUnit:
      audioPlayer.stop();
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
    default:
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
  M5.Display.setBrightness(210);
  M5.Display.fillScreen(rgb(kColBg));

  canvas.setPsram(true);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(kScreenW, kScreenH)) {
    Serial.println("[UI] Failed to allocate 1280x720 PSRAM sprite!");
  }

  audioPlayer.init();
  store.init(audioPlayer.sdFs());
  audioPlayer.setVolumeLevel(store.volumeLevel());

  uiDirty = true;
  renderCurrentScreen();
}

void loop() {
  M5.update();

  const auto td = M5.Touch.getDetail();
  if (td.wasPressed()) {
    const int tx = td.x;
    const int ty = td.y;
    // Search in reverse so topmost elements win
    for (int i = static_cast<int>(hitZones.size()) - 1; i >= 0; --i) {
      if (hitZones[i].rect.contains(tx, ty)) {
        handleAction(hitZones[i]);
        break;
      }
    }
  }

  if (uiDirty) {
    renderCurrentScreen();
  }

  delay(8);
}
