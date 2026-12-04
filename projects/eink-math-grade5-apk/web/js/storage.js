(function (global) {
  const KEY = "m5kids_math_grade5_v1";

  function todayStr() {
    const d = new Date();
    const y = d.getFullYear();
    const m = String(d.getMonth() + 1).padStart(2, "0");
    const day = String(d.getDate()).padStart(2, "0");
    return `${y}-${m}-${day}`;
  }

  function defaultState() {
    return {
      xp: 0,
      streak: 0,
      lastStudyDate: "",
      unitStars: {},     // unitId -> best star count (0..3)
      unitSolved: {},    // unitId -> total correct answers
      mistakes: [],      // saved full question objects (up to 40) with steps & tip!
      settings: {
        theme: "eink",       // "eink" | "color"
        orientation: "auto", // "auto" | "portrait" | "landscape"
        sfx: true,
        semester: "all"      // "all" | "5a" | "5b"
      }
    };
  }

  function load() {
    try {
      const raw = localStorage.getItem(KEY);
      if (!raw) return defaultState();
      const parsed = JSON.parse(raw);
      return {
        ...defaultState(),
        ...parsed,
        settings: {
          ...defaultState().settings,
          ...(parsed.settings || {})
        }
      };
    } catch (_) {
      return defaultState();
    }
  }

  let state = load();

  function save() {
    try {
      localStorage.setItem(KEY, JSON.stringify(state));
    } catch (_) {}
  }

  function touchStreak() {
    const today = todayStr();
    if (state.lastStudyDate === today) return;
    if (state.lastStudyDate) {
      const prev = new Date(state.lastStudyDate + "T00:00:00");
      const curr = new Date(today + "T00:00:00");
      const diffDays = Math.round((curr - prev) / 86400000);
      state.streak = diffDays === 1 ? state.streak + 1 : 1;
    } else {
      state.streak = 1;
    }
    state.lastStudyDate = today;
    save();
  }

  global.MathStorage = {
    getState: () => state,
    addXp(amount) {
      state.xp += amount;
      touchStreak();
      save();
    },
    recordUnitSolve(unitId) {
      state.unitSolved[unitId] = (state.unitSolved[unitId] || 0) + 1;
      touchStreak();
      save();
    },
    recordUnitStars(unitId, stars) {
      const prev = state.unitStars[unitId] || 0;
      if (stars > prev) state.unitStars[unitId] = stars;
      touchStreak();
      save();
    },
    getUnitStars(unitId) {
      return state.unitStars[unitId] || 0;
    },
    getTotalStars() {
      return Object.values(state.unitStars).reduce((a, b) => a + b, 0);
    },
    addMistake(qObj) {
      // Avoid exact duplicate question text
      state.mistakes = state.mistakes.filter((m) => m.question !== qObj.question);
      state.mistakes.unshift({
        unitId: qObj.unitId,
        tag: qObj.tag,
        question: qObj.question,
        svg: qObj.svg || "",
        answer: qObj.answer,
        options: qObj.options,
        steps: qObj.steps,
        tip: qObj.tip
      });
      if (state.mistakes.length > 40) state.mistakes.length = 40;
      save();
    },
    removeMistakeByQuestion(questionText) {
      state.mistakes = state.mistakes.filter((m) => m.question !== questionText);
      save();
    },
    getMistakes() {
      return state.mistakes || [];
    },
    updateSetting(key, value) {
      state.settings[key] = value;
      save();
    }
  };
})(window);
