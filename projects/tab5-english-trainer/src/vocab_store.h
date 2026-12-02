#pragma once

#include <Arduino.h>
#include <FS.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace trainer {

struct UnitInfo {
  String id;
  String titleZh;
  String titleEn;
  uint32_t colorRgb = 0x2563EB;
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
  uint8_t volumeLevel() const { return volumeLevel_; }
  void setVolumeLevel(uint8_t level);

  void saveProgress();

 private:
  void loadBuiltin();
  bool tryLoadFromSd(fs::FS* sdFs);
  void loadProgress();

  std::vector<UnitInfo> units_;
  std::vector<WordEntry> words_;
  std::vector<WordProgress> progress_;
  bool loadedFromSd_ = false;
  uint32_t totalXp_ = 0;
  uint32_t streak_ = 0;
  uint8_t volumeLevel_ = 2;  // 0=mute, 1=med, 2=high
};

}  // namespace trainer
