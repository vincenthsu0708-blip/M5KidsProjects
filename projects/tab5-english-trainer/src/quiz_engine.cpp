#include "quiz_engine.h"

#include <algorithm>
#include <cctype>

namespace trainer {

namespace {

uint32_t rngNext() {
  return static_cast<uint32_t>(esp_random());
}

template <typename T>
void shuffleVec(std::vector<T>& v) {
  if (v.size() < 2) return;
  for (size_t i = v.size() - 1; i > 0; --i) {
    const size_t j = rngNext() % (i + 1);
    std::swap(v[i], v[j]);
  }
}

bool isAlphaChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

String extractLettersLower(const String& s) {
  String out;
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    if (isAlphaChar(c)) {
      out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
  }
  return out;
}

}  // namespace

void QuizEngine::startSession(VocabStore& store,
                              const std::vector<size_t>& pool,
                              QuizMode mode,
                              size_t maxQuestions) {
  mode_ = mode;
  queue_.clear();
  currentIndex_ = 0;
  hearts_ = 5;
  sessionXp_ = 0;
  combo_ = 0;
  maxCombo_ = 0;
  correctCount_ = 0;
  answeredCount_ = 0;
  answeredCurrent_ = false;
  lastCorrect_ = false;
  selectedOption_ = -1;
  finished_ = false;

  if (pool.empty()) {
    finished_ = true;
    return;
  }

  std::vector<size_t> picked = pool;
  shuffleVec(picked);
  if (picked.size() > maxQuestions) {
    picked.resize(maxQuestions);
  }

  for (size_t i = 0; i < picked.size(); ++i) {
    QuestionKind kind = QuestionKind::kEnToZh;
    switch (mode) {
      case QuizMode::kListening:
        kind = QuestionKind::kListenPickWord;
        break;
      case QuizMode::kChoice:
        kind = (i % 2 == 0) ? QuestionKind::kEnToZh : QuestionKind::kZhToEn;
        break;
      case QuizMode::kClozeChoice:
        kind = QuestionKind::kClozeChoice;
        break;
      case QuizMode::kClozeSpell:
        kind = QuestionKind::kClozeSpell;
        break;
      case QuizMode::kMixed: {
        // Balanced Duolingo-like progression: Listening, Choice, Cloze Choice, Cloze Spell
        const size_t slot = i % 5;
        if (slot == 0) kind = QuestionKind::kListenPickWord;
        else if (slot == 1) kind = QuestionKind::kEnToZh;
        else if (slot == 2) kind = QuestionKind::kClozeChoice;
        else if (slot == 3) kind = QuestionKind::kZhToEn;
        else kind = QuestionKind::kClozeSpell;
        break;
      }
    }

    // For spelling mode, keep words reasonably sized (<= 14 letters) so tiles fit neatly in 2 rows
    if (kind == QuestionKind::kClozeSpell) {
      const String letters = extractLettersLower(store.word(picked[i]).word);
      if (letters.length() == 0 || letters.length() > 14) {
        kind = QuestionKind::kClozeChoice;
      }
    }

    queue_.push_back(buildQuestion(store, picked[i], kind, false));
  }
}

QuizQuestion QuizEngine::buildQuestion(const VocabStore& store,
                                       size_t wordIdx,
                                       QuestionKind kind,
                                       bool isRetry) {
  QuizQuestion q;
  q.wordIdx = wordIdx;
  q.kind = kind;
  q.isRetry = isRetry;

  const WordEntry& target = store.word(wordIdx);

  if (kind == QuestionKind::kClozeSpell) {
    q.targetLetters = extractLettersLower(target.word);
    q.tileChars.clear();
    for (size_t i = 0; i < q.targetLetters.length(); ++i) {
      q.tileChars.push_back(q.targetLetters[i]);
    }
    // Add 2 distractor letters (up to max 16 tiles total)
    static const char kCommonLetters[] = "aeiourstnlcdmpbg";
    while (q.tileChars.size() < 16 && q.tileChars.size() < q.targetLetters.length() + 2) {
      q.tileChars.push_back(kCommonLetters[rngNext() % (sizeof(kCommonLetters) - 1)]);
    }
    shuffleVec(q.tileChars);
    q.tileUsed.assign(q.tileChars.size(), false);
    q.pickedTileIndices.clear();
    return q;
  }

  // Build 3 unique distractors (preferring same unit first)
  std::vector<size_t> sameUnit = store.wordsInUnit(target.unitIndex);
  shuffleVec(sameUnit);

  std::vector<size_t> chosen;
  chosen.push_back(wordIdx);

  auto alreadyChosen = [&](size_t idx) -> bool {
    for (size_t c : chosen) {
      if (c == idx) return true;
      if (store.word(c).word.equalsIgnoreCase(store.word(idx).word)) return true;
      if (store.word(c).zh == store.word(idx).zh) return true;
    }
    return false;
  };

  for (size_t idx : sameUnit) {
    if (chosen.size() >= 4) break;
    if (!alreadyChosen(idx)) chosen.push_back(idx);
  }
  // Fallback across all units if needed
  for (size_t tries = 0; tries < store.wordCount() * 2 && chosen.size() < 4; ++tries) {
    const size_t idx = rngNext() % store.wordCount();
    if (!alreadyChosen(idx)) chosen.push_back(idx);
  }

  shuffleVec(chosen);
  for (size_t i = 0; i < 4 && i < chosen.size(); ++i) {
    const WordEntry& w = store.word(chosen[i]);
    if (kind == QuestionKind::kEnToZh) {
      q.options[i] = w.zh;
    } else {
      q.options[i] = w.word;
    }
    if (chosen[i] == wordIdx) {
      q.correctOption = static_cast<int>(i);
    }
  }

  return q;
}

bool QuizEngine::submitOption(VocabStore& store, int optionIndex) {
  if (!isActive() || answeredCurrent_ || optionIndex < 0 || optionIndex >= 4) {
    return false;
  }
  selectedOption_ = optionIndex;
  const bool correct = (optionIndex == queue_[currentIndex_].correctOption);
  finalizeAnswer(store, correct);
  return correct;
}

bool QuizEngine::tapTile(size_t tileIdx) {
  if (!isActive() || answeredCurrent_) return false;
  QuizQuestion& q = queue_[currentIndex_];
  if (q.kind != QuestionKind::kClozeSpell) return false;
  if (tileIdx >= q.tileChars.size() || q.tileUsed[tileIdx]) return false;
  if (q.pickedTileIndices.size() >= q.targetLetters.length()) return false;

  q.tileUsed[tileIdx] = true;
  q.pickedTileIndices.push_back(static_cast<int>(tileIdx));
  return true;
}

void QuizEngine::backspaceTile() {
  if (!isActive() || answeredCurrent_) return;
  QuizQuestion& q = queue_[currentIndex_];
  if (q.kind != QuestionKind::kClozeSpell || q.pickedTileIndices.empty()) return;
  const int lastTile = q.pickedTileIndices.back();
  q.pickedTileIndices.pop_back();
  if (lastTile >= 0 && static_cast<size_t>(lastTile) < q.tileUsed.size()) {
    q.tileUsed[lastTile] = false;
  }
}

void QuizEngine::clearTiles() {
  if (!isActive() || answeredCurrent_) return;
  QuizQuestion& q = queue_[currentIndex_];
  if (q.kind != QuestionKind::kClozeSpell) return;
  q.pickedTileIndices.clear();
  std::fill(q.tileUsed.begin(), q.tileUsed.end(), false);
}

String QuizEngine::currentTypedWord(const VocabStore& store) const {
  if (!isActive()) return "";
  const QuizQuestion& q = queue_[currentIndex_];
  const String& full = store.word(q.wordIdx).word;
  String display;
  size_t letterCursor = 0;
  for (size_t i = 0; i < full.length(); ++i) {
    const char c = full[i];
    if (isAlphaChar(c)) {
      if (letterCursor < q.pickedTileIndices.size()) {
        char typed = q.tileChars[q.pickedTileIndices[letterCursor]];
        // Preserve uppercase for proper nouns (Taiwan, Monday, PE, MRT)
        if (c >= 'A' && c <= 'Z') {
          typed = static_cast<char>(std::toupper(static_cast<unsigned char>(typed)));
        }
        display += typed;
      } else {
        display += '_';
      }
      ++letterCursor;
    } else {
      // Auto-fill spaces or apostrophes (e.g. "wake up", "o'clock")
      display += c;
    }
  }
  return display;
}

bool QuizEngine::canSubmitSpelling() const {
  if (!isActive() || answeredCurrent_) return false;
  const QuizQuestion& q = queue_[currentIndex_];
  return q.kind == QuestionKind::kClozeSpell &&
         q.pickedTileIndices.size() == q.targetLetters.length();
}

bool QuizEngine::submitSpelling(VocabStore& store) {
  if (!canSubmitSpelling()) return false;
  const QuizQuestion& q = queue_[currentIndex_];
  String typed;
  for (int tileIdx : q.pickedTileIndices) {
    typed += q.tileChars[tileIdx];
  }
  const bool correct = typed.equalsIgnoreCase(q.targetLetters);
  finalizeAnswer(store, correct);
  return correct;
}

void QuizEngine::finalizeAnswer(VocabStore& store, bool correct) {
  answeredCurrent_ = true;
  lastCorrect_ = correct;
  ++answeredCount_;

  QuizQuestion& q = queue_[currentIndex_];
  if (correct) {
    ++correctCount_;
    ++combo_;
    if (combo_ > maxCombo_) maxCombo_ = combo_;
    sessionXp_ += 10 + (combo_ >= 3 ? 5 : 0);
    store.recordCorrect(q.wordIdx);
  } else {
    combo_ = 0;
    if (hearts_ > 0) --hearts_;
    store.recordWrong(q.wordIdx);
    // Duolingo-style: re-queue missed question at end of session (once) if still alive
    if (!q.isRetry && hearts_ > 0 && queue_.size() < 16) {
      queue_.push_back(buildQuestion(store, q.wordIdx, q.kind, true));
    }
  }
}

void QuizEngine::nextQuestion(VocabStore& store) {
  if (finished_) return;
  answeredCurrent_ = false;
  selectedOption_ = -1;

  if (hearts_ == 0 || (currentIndex_ + 1) >= queue_.size()) {
    finished_ = true;
    store.addSessionReward(sessionXp_, hearts_ > 0);
    return;
  }

  ++currentIndex_;
}

}  // namespace trainer
