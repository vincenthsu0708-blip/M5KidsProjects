#include "vocab_store.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <algorithm>
#include <cstdlib>

#include "vocab_builtin.h"

namespace trainer {

namespace {
constexpr const char* kPrefsNs = "eng_g5";
constexpr const char* kSdVocabPath = "/english_trainer/vocab.json";
constexpr uint32_t kSaveDebounceMs = 1200;

// 10 smooth brightness levels (1..10) -> PWM 30..255
constexpr uint8_t kBrightnessPwmTable[10] = {
    30, 52, 76, 102, 128, 154, 180, 205, 230, 255
};

// Harmonious Kawaii Macaron Pastel colors for the 10 units
constexpr uint32_t kKawaiiUnitColors[10] = {
    0xF472B6,  // Unit 1: 櫻花粉 Sakura Pink
    0xA78BFA,  // Unit 2: 薰衣草 Lavender
    0x38BDF8,  // Unit 3: 天空藍 Sky Blue
    0xFB923C,  // Unit 4: 蜜桃橘 Peach Orange
    0x34D399,  // Unit 5: 薄荷綠 Mint Green
    0xFBBF24,  // Unit 6: 蜂蜜黃 Honey Yellow
    0xFB7185,  // Unit 7: 草莓紅 Strawberry Rose
    0x818CF8,  // Unit 8: 藍莓紫 Periwinkle
    0xF43F5E,  // Unit 9: 珊瑚粉 Coral Pink
    0x2DD4BF,  // Unit 10: 奶油青 Tiffany Mint
};
}  // namespace

void VocabStore::init(fs::FS* sdFs) {
  loadedFromSd_ = false;
  if (sdFs && tryLoadFromSd(sdFs)) {
    loadedFromSd_ = true;
    Serial.printf("[VOCAB] Loaded %u units, %u words from SD %s\n",
                  static_cast<unsigned>(units_.size()),
                  static_cast<unsigned>(words_.size()),
                  kSdVocabPath);
  } else {
    loadBuiltin();
    Serial.printf("[VOCAB] Loaded %u units, %u built-in Grade 5 words\n",
                  static_cast<unsigned>(units_.size()),
                  static_cast<unsigned>(words_.size()));
  }

  // Apply Kawaii Macaron Pastel palette consistently across units
  for (size_t i = 0; i < units_.size(); ++i) {
    units_[i].colorRgb = kKawaiiUnitColors[i % 10];
  }

  progress_.assign(words_.size(), WordProgress{});
  loadProgress();
}

void VocabStore::loadBuiltin() {
  units_.clear();
  words_.clear();
  units_.reserve(kBuiltinUnitCount);
  words_.reserve(kBuiltinWordCount);

  for (size_t i = 0; i < kBuiltinUnitCount; ++i) {
    UnitInfo u;
    u.id = kBuiltinUnits[i].id;
    u.titleZh = kBuiltinUnits[i].title_zh;
    u.titleEn = kBuiltinUnits[i].title_en;
    u.colorRgb = kBuiltinUnits[i].color_rgb;
    units_.push_back(std::move(u));
  }

  for (size_t i = 0; i < kBuiltinWordCount; ++i) {
    WordEntry w;
    w.id = kBuiltinWords[i].id;
    w.unitIndex = kBuiltinWords[i].unit_index;
    w.word = kBuiltinWords[i].word;
    w.pos = kBuiltinWords[i].pos;
    w.zh = kBuiltinWords[i].zh;
    w.sentence = kBuiltinWords[i].sentence;
    w.cloze = kBuiltinWords[i].cloze;
    w.sentenceZh = kBuiltinWords[i].sentence_zh;
    words_.push_back(std::move(w));
  }
}

bool VocabStore::tryLoadFromSd(fs::FS* sdFs) {
  if (!sdFs || !sdFs->exists(kSdVocabPath)) {
    return false;
  }

  File f = sdFs->open(kSdVocabPath, FILE_READ);
  if (!f) {
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("[VOCAB] SD vocab.json parse error: %s\n", err.c_str());
    return false;
  }

  JsonArray unitsArr = doc["units"].as<JsonArray>();
  if (unitsArr.isNull() || unitsArr.size() == 0) {
    return false;
  }

  std::vector<UnitInfo> parsedUnits;
  std::vector<WordEntry> parsedWords;

  size_t uIdx = 0;
  for (JsonObject uObj : unitsArr) {
    UnitInfo u;
    const char* idStr = uObj["id"] | "";
    u.id = (idStr[0] != '\0') ? String(idStr) : (String("u") + String(uIdx + 1));
    u.titleZh = uObj["title_zh"] | "單元";
    u.titleEn = uObj["title_en"] | "Unit";
    const char* colorStr = uObj["color"] | "0xF472B6";
    u.colorRgb = static_cast<uint32_t>(std::strtoul(colorStr, nullptr, 0));
    parsedUnits.push_back(std::move(u));

    JsonArray wArr = uObj["words"].as<JsonArray>();
    for (JsonObject wObj : wArr) {
      WordEntry w;
      w.id = wObj["id"] | "";
      w.unitIndex = static_cast<uint8_t>(uIdx);
      w.word = wObj["word"] | "";
      w.pos = wObj["pos"] | "n.";
      w.zh = wObj["zh"] | "";
      w.sentence = wObj["sentence"] | "";
      w.cloze = wObj["cloze"] | "";
      w.sentenceZh = wObj["sentence_zh"] | "";
      if (w.word.length() > 0 && w.zh.length() > 0) {
        if (w.cloze.length() == 0) {
          w.cloze = w.sentence;
        }
        parsedWords.push_back(std::move(w));
      }
    }
    ++uIdx;
    if (uIdx >= 20) break;
  }

  if (parsedUnits.empty() || parsedWords.size() < 4) {
    return false;
  }

  units_ = std::move(parsedUnits);
  words_ = std::move(parsedWords);
  return true;
}

void VocabStore::loadProgress() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNs, true)) {
    return;
  }
  totalXp_ = prefs.getUInt("xp", 0);
  streak_ = prefs.getUInt("streak", 0);
  volumeStep_ = prefs.getUChar("vol10", 8);
  if (volumeStep_ > 10) volumeStep_ = 8;
  brightnessStep_ = prefs.getUChar("bri10", 7);
  if (brightnessStep_ < 1 || brightnessStep_ > 10) brightnessStep_ = 7;

  std::vector<uint8_t> masteryBuf(words_.size(), 0);
  std::vector<uint8_t> wrongBuf(words_.size(), 0);
  const size_t mRead = prefs.getBytes("mastery", masteryBuf.data(), masteryBuf.size());
  const size_t wRead = prefs.getBytes("wrong", wrongBuf.data(), wrongBuf.size());

  for (size_t i = 0; i < words_.size(); ++i) {
    if (i < mRead) progress_[i].mastery = std::min<uint8_t>(masteryBuf[i], 3);
    if (i < wRead) progress_[i].wrongCount = wrongBuf[i];
  }
  prefs.end();
}

void VocabStore::markDirty() {
  dirty_ = true;
  lastDirtyMs_ = millis();
}

void VocabStore::flushIfNeeded(uint32_t nowMs, bool force) {
  if (!dirty_) return;
  if (!force && (nowMs - lastDirtyMs_) < kSaveDebounceMs) return;
  saveProgressNow();
}

void VocabStore::saveProgressNow() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNs, false)) {
    return;
  }
  prefs.putUInt("xp", totalXp_);
  prefs.putUInt("streak", streak_);
  prefs.putUChar("vol10", volumeStep_);
  prefs.putUChar("bri10", brightnessStep_);

  std::vector<uint8_t> masteryBuf(words_.size(), 0);
  std::vector<uint8_t> wrongBuf(words_.size(), 0);
  for (size_t i = 0; i < words_.size(); ++i) {
    masteryBuf[i] = progress_[i].mastery;
    wrongBuf[i] = progress_[i].wrongCount;
  }
  prefs.putBytes("mastery", masteryBuf.data(), masteryBuf.size());
  prefs.putBytes("wrong", wrongBuf.data(), wrongBuf.size());
  prefs.end();
  dirty_ = false;
  Serial.printf("[NVS] Saved progress (xp=%lu vol=%u/10 bri=%u/10)\n",
                static_cast<unsigned long>(totalXp_),
                static_cast<unsigned>(volumeStep_),
                static_cast<unsigned>(brightnessStep_));
}

std::vector<size_t> VocabStore::wordsInUnit(size_t unitIdx) const {
  std::vector<size_t> out;
  for (size_t i = 0; i < words_.size(); ++i) {
    if (words_[i].unitIndex == unitIdx) {
      out.push_back(i);
    }
  }
  return out;
}

std::vector<size_t> VocabStore::mistakeWords() const {
  std::vector<size_t> out;
  for (size_t i = 0; i < words_.size(); ++i) {
    if (progress_[i].wrongCount > 0) {
      out.push_back(i);
    }
  }
  return out;
}

size_t VocabStore::masteredCountInUnit(size_t unitIdx) const {
  size_t count = 0;
  for (size_t i = 0; i < words_.size(); ++i) {
    if (words_[i].unitIndex == unitIdx && progress_[i].mastery >= 3) {
      ++count;
    }
  }
  return count;
}

size_t VocabStore::totalMasteredCount() const {
  size_t count = 0;
  for (size_t i = 0; i < progress_.size(); ++i) {
    if (progress_[i].mastery >= 3) {
      ++count;
    }
  }
  return count;
}

void VocabStore::setMastery(size_t wordIdx, uint8_t level) {
  if (wordIdx >= progress_.size()) return;
  progress_[wordIdx].mastery = std::min<uint8_t>(level, 3);
  if (level >= 3 && progress_[wordIdx].wrongCount > 0) {
    progress_[wordIdx].wrongCount = 0;
  }
  markDirty();
}

void VocabStore::recordCorrect(size_t wordIdx) {
  if (wordIdx >= progress_.size()) return;
  if (progress_[wordIdx].mastery < 3) {
    ++progress_[wordIdx].mastery;
  }
  if (progress_[wordIdx].wrongCount > 0) {
    --progress_[wordIdx].wrongCount;
  }
  markDirty();
}

void VocabStore::recordWrong(size_t wordIdx) {
  if (wordIdx >= progress_.size()) return;
  if (progress_[wordIdx].mastery > 1) {
    --progress_[wordIdx].mastery;
  }
  if (progress_[wordIdx].wrongCount < 20) {
    ++progress_[wordIdx].wrongCount;
  }
  markDirty();
}

void VocabStore::addSessionReward(uint32_t xpDelta, bool completedSession) {
  totalXp_ += xpDelta;
  if (completedSession) {
    ++streak_;
  }
  markDirty();
}

void VocabStore::setVolumeStep(uint8_t step) {
  volumeStep_ = std::min<uint8_t>(step, 10);
  markDirty();
}

void VocabStore::setBrightnessStep(uint8_t step) {
  if (step < 1) step = 1;
  if (step > 10) step = 10;
  brightnessStep_ = step;
  markDirty();
}

uint8_t VocabStore::brightnessPwm() const {
  const uint8_t idx = (brightnessStep_ >= 1 && brightnessStep_ <= 10) ? (brightnessStep_ - 1) : 6;
  return kBrightnessPwmTable[idx];
}

}  // namespace trainer
