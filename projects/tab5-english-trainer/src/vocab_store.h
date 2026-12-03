#pragma once

#include <Arduino.h>
#include <FS.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace trainer {

struct CoursePackInfo {
  String id;         // e.g. "moe_g5", "kanghsuan_g5", "hanlin_g5", "moe_g6"
  String titleZh;    // e.g. "小五・教育部核心"
  String subtitle;   // e.g. "跨版本 160 核心單字"
  String vocabPath;  // empty = built-in Flash, or "/english_trainer/<pack>/vocab.json"
  String audioDir;   // e.g. "/english_trainer/audio" or "/english_trainer/<pack>/audio"
  bool isBuiltin = false;
};

struct UnitInfo {
  String id;
  String titleZh;
  String titleEn;
  uint32_t colorRgb = 0xF472B6;
};

struct WordEntry {
  String id;
  uint8_t unitIndex = 0;
  String word;
  String pos;
  String zh;
  String sentence;
  String cloze;
  String sentenceZh;
};

struct WordProgress {
  uint8_t mastery = 0;      // 0=new, 1=seen, 2=good, 3=mastered
  uint8_t wrongCount = 0;   // >0 means appears in Mistakes Review
};

class VocabStore {
 public:
  void init(fs::FS* sdFs);

  // Multi-course bookshelf API
  size_t packCount() const { return packs_.size(); }
  const CoursePackInfo& pack(size_t idx) const { return packs_[idx]; }
  size_t activePackIndex() const { return activePackIdx_; }
  const CoursePackInfo& activePack() const { return packs_[activePackIdx_]; }
  bool selectPack(size_t packIdx);

  size_t unitCount() const { return units_.size(); }
  size_t wordCount() const { return words_.size(); }
  bool loadedFromSd() const { return loadedFromSd_; }

  const UnitInfo& unit(size_t idx) const { return units_[idx]; }
  const WordEntry& word(size_t idx) const { return words_[idx]; }
  const WordProgress& progress(size_t wordIdx) const { return progress_[wordIdx]; }

  std::vector<size_t> wordsInUnit(size_t unitIdx) const;
  std::vector<size_t> mistakeWords() const;
  size_t masteredCountInUnit(size_t unitIdx) const;
  size_t totalMasteredCount() const;

  void setMastery(size_t wordIdx, uint8_t level);
  void recordCorrect(size_t wordIdx);
  void recordWrong(size_t wordIdx);
  void addSessionReward(uint32_t xpDelta, bool completedSession);

  uint32_t totalXp() const { return totalXp_; }
  uint32_t streak() const { return streak_; }

  // 0..10 (0 = mute, 1..10 = 10 volume steps)
  uint8_t volumeStep() const { return volumeStep_; }
  void setVolumeStep(uint8_t step);

  // 1..10 (10 brightness steps: 10%..100%)
  uint8_t brightnessStep() const { return brightnessStep_; }
  void setBrightnessStep(uint8_t step);
  uint8_t brightnessPwm() const;

  // Screen rotation (1 or 3, default 3 to match M5Launcher) & IMU auto-rotate
  bool autoRotate() const { return autoRotate_; }
  void setAutoRotate(bool enabled);
  uint8_t screenRotation() const { return screenRotation_; }
  void setScreenRotation(uint8_t rot);

  // Debounced NVS persistence so UI taps never stall on Flash writes
  bool isDirty() const { return dirty_; }
  void flushIfNeeded(uint32_t nowMs, bool force = false);

 private:
  void discoverPacks();
  void loadGlobalPrefs();
  void loadActivePackData();
  void loadBuiltin();
  bool tryLoadFromSdFile(const String& path);
  String packPrefsNamespace(const String& packId) const;
  void loadPackProgress();
  void saveAllNow();
  void markDirty();

  fs::FS* sdFs_ = nullptr;
  std::vector<CoursePackInfo> packs_;
  size_t activePackIdx_ = 0;
  String savedActivePackId_ = "moe_g5";

  std::vector<UnitInfo> units_;
  std::vector<WordEntry> words_;
  std::vector<WordProgress> progress_;
  bool loadedFromSd_ = false;
  uint32_t totalXp_ = 0;
  uint32_t streak_ = 0;
  uint8_t volumeStep_ = 8;
  uint8_t brightnessStep_ = 7;
  bool autoRotate_ = true;
  uint8_t screenRotation_ = 3;  // Default 3 to match M5Launcher landscape orientation
  bool dirty_ = false;
  uint32_t lastDirtyMs_ = 0;
};

}  // namespace trainer
