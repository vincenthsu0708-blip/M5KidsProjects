#pragma once

#include <Arduino.h>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "vocab_store.h"

namespace trainer {

enum class QuizMode : uint8_t {
  kMixed = 0,
  kListening = 1,
  kChoice = 2,
  kClozeChoice = 3,
  kClozeSpell = 4,
};

enum class QuestionKind : uint8_t {
  kListenPickWord = 0,
  kEnToZh = 1,
  kZhToEn = 2,
  kClozeChoice = 3,
  kClozeSpell = 4,
};

struct QuizQuestion {
  size_t wordIdx = 0;
  QuestionKind kind = QuestionKind::kEnToZh;
  bool isRetry = false;

  // For multiple-choice / listening / cloze-choice (4 options)
  String options[4];
  int correctOption = 0;

  // For Cloze Spelling (letter tiles)
  String targetLetters;              // Lowercase alphabetic letters only (spaces/apostrophes auto-filled)
  std::vector<char> tileChars;       // Shuffled tiles (target letters + 2 distractors, max 16)
  std::vector<bool> tileUsed;
  std::vector<int> pickedTileIndices;
};

class QuizEngine {
 public:
  void startSession(VocabStore& store,
                    const std::vector<size_t>& pool,
                    QuizMode mode,
                    size_t maxQuestions = 10);

  bool isActive() const { return !queue_.empty() && currentIndex_ < queue_.size() && !finished_; }
  bool isFinished() const { return finished_; }
  bool passed() const { return hearts_ > 0 && finished_; }

  const QuizQuestion& current() const { return queue_[currentIndex_]; }
  size_t currentNumber() const { return currentIndex_ + 1; }
  size_t totalQuestions() const { return queue_.size(); }
  uint8_t hearts() const { return hearts_; }
  uint8_t maxHearts() const { return 5; }
  uint32_t sessionXp() const { return sessionXp_; }
  uint32_t combo() const { return combo_; }
  uint32_t maxCombo() const { return maxCombo_; }
  uint32_t correctCount() const { return correctCount_; }
  uint32_t answeredCount() const { return answeredCount_; }
  QuizMode mode() const { return mode_; }

  bool hasAnsweredCurrent() const { return answeredCurrent_; }
  bool lastAnswerCorrect() const { return lastCorrect_; }
  int selectedOption() const { return selectedOption_; }

  // Multiple choice answer
  bool submitOption(VocabStore& store, int optionIndex);

  // Spelling tile controls
  bool tapTile(size_t tileIdx);
  void backspaceTile();
  void clearTiles();
  String currentTypedWord(const VocabStore& store) const;
  bool canSubmitSpelling() const;
  bool submitSpelling(VocabStore& store);

  // Advance to next question (or finish session)
  void nextQuestion(VocabStore& store);

 private:
  QuizQuestion buildQuestion(const VocabStore& store, size_t wordIdx, QuestionKind kind, bool isRetry);
  void finalizeAnswer(VocabStore& store, bool correct);

  QuizMode mode_ = QuizMode::kMixed;
  std::vector<QuizQuestion> queue_;
  size_t currentIndex_ = 0;
  uint8_t hearts_ = 5;
  uint32_t sessionXp_ = 0;
  uint32_t combo_ = 0;
  uint32_t maxCombo_ = 0;
  uint32_t correctCount_ = 0;
  uint32_t answeredCount_ = 0;
  bool answeredCurrent_ = false;
  bool lastCorrect_ = false;
  int selectedOption_ = -1;
  bool finished_ = false;
};

}  // namespace trainer
