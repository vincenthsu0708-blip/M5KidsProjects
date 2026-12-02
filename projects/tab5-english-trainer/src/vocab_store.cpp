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
    const char* colorStr = uObj["color"] | "0x2563EB";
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
    if (uIdx >= 20) break;  // Reasonable cap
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
  volumeLevel_ = prefs.getUChar("vol", 2);
  if (volumeLevel_ > 2) volumeLevel_ = 2;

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

void VocabStore::saveProgress() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNs, false)) {
    return;
  }
  prefs.putUInt("xp", totalXp_);
  prefs.putUInt("streak", streak_);
  prefs.putUChar("vol", volumeLevel_);

  std::vector<uint8_t> masteryBuf(words_.size(), 0);
  std::vector<uint8_t> wrongBuf(words_.size(), 0);
  for (size_t i = 0; i < words_.size(); ++i) {
    masteryBuf[i] = progress_[i].mastery;
    wrongBuf[i] = progress_[i].wrongCount;
  }
  prefs.putBytes("mastery", masteryBuf.data(), masteryBuf.size());
  prefs.putBytes("wrong", wrongBuf.data(), wrongBuf.size());
  prefs.end();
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
  saveProgress();
}

void VocabStore::recordCorrect(size_t wordIdx) {
  if (wordIdx >= progress_.size()) return;
  if (progress_[wordIdx].mastery < 3) {
    ++progress_[wordIdx].mastery;
  }
  if (progress_[wordIdx].wrongCount > 0) {
    --progress_[wordIdx].wrongCount;
  }
}

void VocabStore::recordWrong(size_t wordIdx) {
  if (wordIdx >= progress_.size()) return;
  if (progress_[wordIdx].mastery > 1) {
    --progress_[wordIdx].mastery;
  }
  if (progress_[wordIdx].wrongCount < 20) {
    ++progress_[wordIdx].wrongCount;
  }
}

void VocabStore::addSessionReward(uint32_t xpDelta, bool completedSession) {
  totalXp_ += xpDelta;
  if (completedSession) {
    ++streak_;
  }
  saveProgress();
}

void VocabStore::setVolumeLevel(uint8_t level) {
  volumeLevel_ = std::min<uint8_t>(level, 2);
  saveProgress();
}

}  // namespace trainer
