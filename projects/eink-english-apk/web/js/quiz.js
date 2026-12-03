(function (global) {
  function shuffle(arr) {
    const a = arr.slice();
    for (let i = a.length - 1; i > 0; i--) {
      const j = Math.floor(Math.random() * (i + 1));
      [a[i], a[j]] = [a[j], a[i]];
    }
    return a;
  }

  function pickDistractors(target, pool, count) {
    const others = shuffle(pool.filter((w) => w.id !== target.id));
    return others.slice(0, count);
  }

  function buildQuestion(wordObj, mode, pool) {
    if (mode === "spell") {
      // Preserve spaces, apostrophes, hyphens as fixed slots
      const chars = Array.from(wordObj.word);
      const editableIndices = [];
      const letters = [];
      chars.forEach((ch, idx) => {
        if (/[A-Za-z]/.test(ch)) {
          editableIndices.push(idx);
          letters.push(ch);
        }
      });
      return {
        mode: "spell",
        wordObj,
        chars,
        editableIndices,
        tiles: shuffle(letters.map((ch, idx) => ({ id: idx, ch })))
      };
    }

    const distractors = pickDistractors(wordObj, pool, 3);
    const options = shuffle([wordObj, ...distractors]);
    return {
      mode,
      wordObj,
      options
    };
  }

  function createSession(targetWords, fullPool, maxQuestions) {
    const count = Math.min(maxQuestions || 10, targetWords.length);
    const selected = shuffle(targetWords).slice(0, count);
    const modes = ["listen", "zh2en", "cloze", "spell"];
    const questions = selected.map((w, idx) => {
      // Mix 4 modes evenly; avoid spelling very long multi-word phrases > 12 letters
      let mode = modes[idx % modes.length];
      if (mode === "spell" && w.word.replace(/[^A-Za-z]/g, "").length > 12) {
        mode = "cloze";
      }
      return buildQuestion(w, mode, fullPool);
    });

    return {
      questions,
      index: 0,
      hearts: 5,
      combo: 0,
      maxCombo: 0,
      correctCount: 0,
      wrongWords: [],
      answered: false
    };
  }

  global.QuizEngine = {
    createSession
  };
})(window);
