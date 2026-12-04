(function (global) {
  const KEY = "m5kids_english_eink_v1";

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
      mastered: {},
      mistakes: {},
      settings: {
        theme: "eink", // "eink" | "color"
        orientation: "auto", // "auto" | "portrait" | "landscape"
        sfx: true,
        semester: "all" // "all" | "5a" | "5b"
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
    } catch (_) {
      // Ignore storage quota errors
    }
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

  global.AppStorage = {
    getState: () => state,
    addXp(amount) {
      state.xp += amount;
      touchStreak();
      save();
    },
    isMastered(wordId) {
      return !!state.mastered[wordId];
    },
    toggleMastered(wordId) {
      if (state.mastered[wordId]) {
        delete state.mastered[wordId];
      } else {
        state.mastered[wordId] = true;
        touchStreak();
      }
      save();
      return !!state.mastered[wordId];
    },
    markMastered(wordId) {
      state.mastered[wordId] = true;
      touchStreak();
      save();
    },
    addMistake(wordId) {
      state.mistakes[wordId] = (state.mistakes[wordId] || 0) + 1;
      save();
    },
    clearMistake(wordId) {
      if (state.mistakes[wordId]) {
        delete state.mistakes[wordId];
        save();
      }
    },
    getMistakeIds() {
      return Object.keys(state.mistakes);
    },
    getMasteredCount() {
      return Object.keys(state.mastered).length;
    },
    updateSetting(key, value) {
      state.settings[key] = value;
      save();
    }
  };
})(window);
