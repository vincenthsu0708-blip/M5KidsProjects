#include "vocab_store.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "vocab_builtin.h"

namespace trainer {

namespace {
constexpr const char* kGlobalPrefsNs = "eng_g5";
constexpr const char* kSdRootDir = "/english_trainer";
constexpr uint32_t kSaveDebounceMs = 1200;

constexpr uint8_t kBrightnessPwmTable[10] = {
    30, 52, 76, 102, 128, 154, 180, 205, 230, 255
};

constexpr uint32_t kKawaiiUnitColors[10] = {
    0xF472B6,  // 櫻花粉
    0xA78BFA,  // 薰衣草紫
    0x38BDF8,  // 天空藍
    0xFB923C,  // 蜜桃橘
    0x34D399,  // 薄荷綠
    0xFBBF24,  // 蜂蜜黃
    0xFB7185,  // 草莓紅
    0x818CF8,  // 藍莓紫
    0xF43F5E,  // 珊瑚粉
    0x2DD4BF,  // 奶油青
};
}  // namespace

void VocabStore::init(fs::FS* sdFs) {
  sdFs_ = sdFs;
  loadGlobalPrefs();
  discoverPacks();

  activePackIdx_ = 0;
  for (size_t i = 0; i < packs_.size(); ++i) {
    if (packs_[i].id == savedActivePackId_) {
      activePackIdx_ = i;
      break;
    }
  }

  loadActivePackData();
}

void VocabStore::discoverPacks() {
  packs_.clear();

  // Always register built-in MOE Grade 5 Core 160 pack first
  CoursePackInfo builtinPack;
  builtinPack.id = "moe_g5";
  builtinPack.titleZh = "小五・教育部核心";
  builtinPack.subtitle = "跨版本 160 核心單字 (內建)";
  builtinPack.vocabPath = "";
  builtinPack.audioDir = "/english_trainer/audio";
  builtinPack.isBuiltin = true;

  // Backward-compatible detection of legacy root /english_trainer/vocab.json
  if (sdFs_ && sdFs_->exists("/english_trainer/vocab.json")) {
    builtinPack.vocabPath = "/english_trainer/vocab.json";
    builtinPack.subtitle = "跨版本 160 核心單字 (SD 卡)";
  }
  packs_.push_back(builtinPack);

  if (!sdFs_ || !sdFs_->exists(kSdRootDir)) {
    return;
  }

  File root = sdFs_->open(kSdRootDir);
  if (!root || !root.isDirectory()) {
    return;
  }

  File entry = root.openNextFile();
  while (entry) {
    if (entry.isDirectory()) {
      String rawName = entry.name();
      int slash = rawName.lastIndexOf('/');
      String dirName = (slash >= 0) ? rawName.substring(slash + 1) : rawName;

      if (dirName.length() > 0 && dirName != "audio" && dirName[0] != '.') {
        String vocabPath = String(kSdRootDir) + "/" + dirName + "/vocab.json";
        if (sdFs_->exists(vocabPath.c_str())) {
          CoursePackInfo p;
          p.id = dirName;
          p.titleZh = dirName;
          p.subtitle = "SD 卡擴充教材包";
          p.vocabPath = vocabPath;
          p.audioDir = String(kSdRootDir) + "/" + dirName + "/audio";
          p.isBuiltin = false;

          // Read lightweight metadata header from vocab.json
          File vf = sdFs_->open(vocabPath.c_str(), FILE_READ);
          if (vf) {
            JsonDocument filter;
            filter["pack_id"] = true;
            filter["title_zh"] = true;
            filter["subtitle"] = true;
            filter["grade"] = true;
            filter["word_count"] = true;

            JsonDocument meta;
            if (!deserializeJson(meta, vf, DeserializationOption::Filter(filter))) {
              const char* pid = meta["pack_id"] | "";
              if (pid[0] != '\0') p.id = pid;
              const char* tzh = meta["title_zh"] | "";
              if (tzh[0] != '\0') p.titleZh = tzh;
              const char* sub = meta["subtitle"] | "";
              const char* grd = meta["grade"] | "";
              const int wc = meta["word_count"] | 0;
              if (sub[0] != '\0') {
                p.subtitle = sub;
              } else if (wc > 0) {
                p.subtitle = String(wc) + " 個單字 (SD 擴充)";
              } else if (grd[0] != '\0') {
                p.subtitle = grd;
              }
            }
            vf.close();
          }

          // Merge with built-in if same pack_id, otherwise append
          bool merged = false;
          for (auto& existing : packs_) {
            if (existing.id == p.id) {
              existing.vocabPath = p.vocabPath;
              existing.audioDir = p.audioDir;
              existing.subtitle = p.subtitle;
              merged = true;
              break;
            }
          }
          if (!merged && packs_.size() < 12) {
            packs_.push_back(std::move(p));
          }
        }
      }
    }
    entry = root.openNextFile();
  }
  root.close();

  Serial.printf("[BOOKSHELF] Discovered %u course pack(s).\n",
                static_cast<unsigned>(packs_.size()));
}

bool VocabStore::selectPack(size_t packIdx) {
  if (packIdx >= packs_.size()) return false;
  if (packIdx == activePackIdx_) return true;

  // Flush current pack progress before switching
  flushIfNeeded(millis(), true);

  activePackIdx_ = packIdx;
  savedActivePackId_ = packs_[packIdx].id;
  loadActivePackData();
  markDirty();
  flushIfNeeded(millis(), true);
  return true;
}

void VocabStore::loadActivePackData() {
  loadedFromSd_ = false;
  const CoursePackInfo& pk = packs_[activePackIdx_];
  if (sdFs_ && pk.vocabPath.length() > 0 && tryLoadFromSdFile(pk.vocabPath)) {
    loadedFromSd_ = true;
    Serial.printf("[VOCAB] Loaded pack '%s' (%u units, %u words) from SD %s\n",
                  pk.id.c_str(),
                  static_cast<unsigned>(units_.size()),
                  static_cast<unsigned>(words_.size()),
                  pk.vocabPath.c_str());
  } else {
    loadBuiltin();
    Serial.printf("[VOCAB] Loaded built-in pack '%s' (%u units, %u words)\n",
                  pk.id.c_str(),
                  static_cast<unsigned>(units_.size()),
                  static_cast<unsigned>(words_.size()));
  }

  for (size_t i = 0; i < units_.size(); ++i) {
    units_[i].colorRgb = kKawaiiUnitColors[i % 10];
  }

  progress_.assign(words_.size(), WordProgress{});
  loadPackProgress();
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

bool VocabStore::tryLoadFromSdFile(const String& path) {
  if (!sdFs_ || !sdFs_->exists(path.c_str())) {
    return false;
  }

  File f = sdFs_->open(path.c_str(), FILE_READ);
  if (!f) {
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("[VOCAB] SD JSON parse error (%s): %s\n", path.c_str(), err.c_str());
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
    if (uIdx >= 24) break;
  }

  if (parsedUnits.empty() || parsedWords.size() < 4) {
    return false;
  }

  units_ = std::move(parsedUnits);
  words_ = std::move(parsedWords);
  return true;
}

String VocabStore::packPrefsNamespace(const String& packId) const {
  if (packId == "moe_g5") {
    return String(kGlobalPrefsNs);  // Keep existing learner progress seamlessly
  }
  String ns = "ep_";
  for (size_t i = 0; i < packId.length() && ns.length() < 15; ++i) {
    char c = packId[i];
    if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
      ns += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
  }
  return ns;
}

void VocabStore::loadGlobalPrefs() {
  Preferences prefs;
  if (!prefs.begin(kGlobalPrefsNs, true)) {
    return;
  }
  totalXp_ = prefs.getUInt("xp", 0);
  streak_ = prefs.getUInt("streak", 0);
  volumeStep_ = prefs.getUChar("vol10", 8);
  if (volumeStep_ > 10) volumeStep_ = 8;
  brightnessStep_ = prefs.getUChar("bri10", 7);
  if (brightnessStep_ < 1 || brightnessStep_ > 10) brightnessStep_ = 7;
  autoRotate_ = prefs.getBool("auto_rot", true);
  screenRotation_ = prefs.getUChar("scr_rot", 3);
  if (screenRotation_ != 1 && screenRotation_ != 3) screenRotation_ = 3;
  savedActivePackId_ = prefs.getString("pack_id", "moe_g5");
  prefs.end();
}

void VocabStore::loadPackProgress() {
  const String ns = packPrefsNamespace(packs_[activePackIdx_].id);
  Preferences prefs;
  if (!prefs.begin(ns.c_str(), true)) {
    return;
  }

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
  saveAllNow();
}

void VocabStore::saveAllNow() {
  {
    Preferences prefs;
    if (prefs.begin(kGlobalPrefsNs, false)) {
      prefs.putUInt("xp", totalXp_);
      prefs.putUInt("streak", streak_);
      prefs.putUChar("vol10", volumeStep_);
      prefs.putUChar("bri10", brightnessStep_);
      prefs.putBool("auto_rot", autoRotate_);
      prefs.putUChar("scr_rot", screenRotation_);
      prefs.putString("pack_id", packs_[activePackIdx_].id);
      prefs.end();
    }
  }
  {
    const String ns = packPrefsNamespace(packs_[activePackIdx_].id);
    Preferences prefs;
    if (prefs.begin(ns.c_str(), false)) {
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
  }
  dirty_ = false;
  Serial.printf("[NVS] Saved pack=%s xp=%lu vol=%u/10 bri=%u/10\n",
                packs_[activePackIdx_].id.c_str(),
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

void VocabStore::setAutoRotate(bool enabled) {
  autoRotate_ = enabled;
  markDirty();
}

void VocabStore::setScreenRotation(uint8_t rot) {
  screenRotation_ = (rot == 1) ? 1 : 3;
  markDirty();
}

}  // namespace trainer
