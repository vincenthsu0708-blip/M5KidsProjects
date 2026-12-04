(function () {
  const $ = (id) => document.getElementById(id);

  let vocabData = null;
  let allWords = [];
  let wordById = {};

  // Navigation & UI state
  let currentView = "home";
  let unitPage = 0;
  let selectedUnit = null;
  let fcIndex = 0;
  let hideZh = false;
  let quizSession = null;
  let quizContextWords = [];
  let quizContextTitle = "";
  let spellPicked = [];
  let mkPage = 0;
  let parentExpected = 15;

  const UNIT_THEMES = [
    { emoji: "⏰", bg: "#FCE7F3", border: "#DB2777" },
    { emoji: "🎒", bg: "#E0F2FE", border: "#0284C7" },
    { emoji: "✈️", bg: "#D1FAE5", border: "#059669" },
    { emoji: "☀️", bg: "#FEF3C7", border: "#D97706" },
    { emoji: "🏃", bg: "#EDE9FE", border: "#7C3AED" },
    { emoji: "🍓", bg: "#FFE4E6", border: "#E11D48" },
    { emoji: "🏫", bg: "#FFEDD5", border: "#EA580C" },
    { emoji: "🚲", bg: "#E0F2FE", border: "#0284C7" },
    { emoji: "😊", bg: "#FCE7F3", border: "#DB2777" },
    { emoji: "👗", bg: "#D1FAE5", border: "#059669" }
  ];

  const BUNNY_QUOTES = [
    "嗨！點單元卡片一起玩英文吧 ✨",
    "每天練一點點，英文變超厲害 🌟",
    "點單字可以聽標準跟烏龜慢速發音 🐢",
    "答錯沒關係，去錯題本複習就會了 💪",
    "你超棒的！小兔幫你加油打氣 🎀"
  ];
  let bunnyQuoteIdx = 0;

  function unitPageSize() {
    return window.innerWidth >= 1080 && window.innerWidth > window.innerHeight ? 6 : 4;
  }

  function applySettings() {
    const s = AppStorage.getState().settings;
    document.body.classList.toggle("theme-eink", s.theme !== "color");
    document.body.classList.toggle("theme-color", s.theme === "color");

    $("btn-theme-eink").classList.toggle("active", s.theme !== "color");
    $("btn-theme-color").classList.toggle("active", s.theme === "color");

    $("btn-ori-auto").classList.toggle("active", s.orientation === "auto");
    $("btn-ori-portrait").classList.toggle("active", s.orientation === "portrait");
    $("btn-ori-landscape").classList.toggle("active", s.orientation === "landscape");

    $("btn-sfx-on").classList.toggle("active", !!s.sfx);
    $("btn-sfx-off").classList.toggle("active", !s.sfx);

    if (window.AndroidBridge && typeof window.AndroidBridge.setOrientation === "function") {
      window.AndroidBridge.setOrientation(s.orientation);
    }
  }

  function refreshHeaderStats() {
    const st = AppStorage.getState();
    $("stat-streak").textContent = `🔥 ${st.streak}天`;
    $("stat-xp").textContent = `⭐ ${st.xp} XP`;
    $("mistake-count").textContent = AppStorage.getMistakeIds().length;
    if (vocabData) {
      $("home-progress-text").textContent =
        `已熟記 ${AppStorage.getMasteredCount()} / ${vocabData.word_count} 字`;
    }
  }

  function showView(name, titleText) {
    AppAudio.stop();
    currentView = name;
    ["home", "flashcard", "quiz", "result", "mistakes"].forEach((v) => {
      $(`view-${v}`).classList.toggle("active", v === name);
    });
    $("btn-back").classList.toggle("hidden", name === "home");
    $("header-title").textContent = titleText || "英文單字樂園";
    refreshHeaderStats();
  }

  function updateSemesterTabs() {
    const sem = AppStorage.getState().settings.semester || "all";
    $("btn-sem-all").classList.toggle("active", sem === "all");
    $("btn-sem-5a").classList.toggle("active", sem === "5a");
    $("btn-sem-5b").classList.toggle("active", sem === "5b");
  }

  // -------------------- HOME: UNIT MAP --------------------
  function renderHome() {
    if (!vocabData) return;
    updateSemesterTabs();
    const activeSem = AppStorage.getState().settings.semester || "all";
    const indexedUnits = vocabData.units
      .map((u, idx) => ({ unit: u, globalIdx: idx + 1, sem: idx + 1 <= 5 ? "5a" : "5b" }))
      .filter((item) => activeSem === "all" || item.sem === activeSem);

    const perPage = unitPageSize();
    const totalPages = Math.max(1, Math.ceil(indexedUnits.length / perPage));
    if (unitPage >= totalPages) unitPage = totalPages - 1;
    if (unitPage < 0) unitPage = 0;

    const slice = indexedUnits.slice(unitPage * perPage, (unitPage + 1) * perPage);
    const grid = $("unit-grid");
    grid.innerHTML = "";

    slice.forEach(({ unit: u, globalIdx, sem }) => {
      const theme = UNIT_THEMES[(globalIdx - 1) % UNIT_THEMES.length];
      const semLabel = sem === "5a" ? "🌸五上" : "🌻五下";
      const masteredInUnit = u.words.filter((w) => AppStorage.isMastered(w.id)).length;
      const stars =
        masteredInUnit === u.words.length
          ? "★★★"
          : masteredInUnit >= Math.ceil(u.words.length / 2)
          ? "★★☆"
          : masteredInUnit > 0
          ? "★☆☆"
          : "☆☆☆";

      const card = document.createElement("button");
      card.className = "unit-card";
      card.style.borderColor = theme.border;
      card.innerHTML = `
        <div>
          <div class="unit-card-head">
            <div class="unit-badges">
              <span class="unit-pill" style="background:${theme.bg};border-color:${theme.border}">UNIT ${String(globalIdx).padStart(2, "0")}</span>
              <span class="sem-tag">${semLabel}</span>
            </div>
            <span class="unit-emoji">${theme.emoji}</span>
          </div>
          <div class="unit-zh">${u.title_zh}</div>
          <div class="unit-en">${u.title_en}</div>
        </div>
        <div class="unit-foot">
          <span>${masteredInUnit} / ${u.words.length} 字</span>
          <span>${stars}</span>
        </div>
      `;
      card.addEventListener("click", () => openUnitModal(u, globalIdx, theme.emoji, semLabel));
      grid.appendChild(card);
    });

    $("btn-unit-prev").disabled = unitPage === 0;
    $("btn-unit-next").disabled = unitPage >= totalPages - 1;

    const dots = $("unit-dots");
    dots.innerHTML = "";
    for (let i = 0; i < totalPages; i++) {
      const d = document.createElement("span");
      d.className = "dot" + (i === unitPage ? " active" : "");
      dots.appendChild(d);
    }
    refreshHeaderStats();
  }

  function openUnitModal(unit, num, emoji, semLabel) {
    selectedUnit = unit;
    const masteredInUnit = unit.words.filter((w) => AppStorage.isMastered(w.id)).length;
    $("modal-unit-title").textContent = `${emoji || "🐰"} 單元 ${num}：${unit.title_zh}`;
    $("modal-unit-sub").textContent = `${semLabel || ""} ・ ${unit.title_en} ・ 已熟記 ${masteredInUnit} / ${unit.words.length} 字`;
    $("modal-unit").classList.remove("hidden");
  }

  function closeUnitModal() {
    $("modal-unit").classList.add("hidden");
  }

  // -------------------- FLASHCARDS --------------------
  function startFlashcards(unit) {
    selectedUnit = unit;
    fcIndex = 0;
    hideZh = false;
    $("btn-hide-zh").textContent = "👁 隱藏中文";
    showView("flashcard", `${unit.title_zh}・單字卡`);
    renderFlashcard(true);
  }

  function renderFlashcard(autoPlay) {
    const words = selectedUnit.words;
    const item = words[fcIndex];
    $("fc-counter").textContent = `${fcIndex + 1} / ${words.length}`;
    $("fc-word").textContent = item.word;
    $("fc-pos").textContent = item.pos || "";

    const zhEl = $("fc-zh");
    if (hideZh) {
      zhEl.textContent = "點擊顯示中文";
      zhEl.classList.add("masked");
    } else {
      zhEl.textContent = item.zh;
      zhEl.classList.remove("masked");
    }

    $("fc-sent").textContent = item.sentence;
    $("fc-sent-zh").textContent = hideZh ? "（已隱藏中文翻譯）" : item.sentence_zh;

    const mastered = AppStorage.isMastered(item.id);
    $("btn-mastered").textContent = mastered ? "★ 已熟記" : "☆ 標記熟記";
    $("btn-mastered").classList.toggle("primary", mastered);

    $("btn-fc-prev").disabled = fcIndex === 0;
    $("btn-fc-next").disabled = fcIndex >= words.length - 1;

    if (autoPlay) {
      AppAudio.playWord(item);
    }
  }

  // -------------------- QUIZ --------------------
  function startQuiz(targetWords, titleText) {
    quizContextWords = targetWords.slice();
    quizContextTitle = titleText;
    quizSession = QuizEngine.createSession(targetWords, allWords, 10);
    showView("quiz", titleText);
    renderQuizQuestion();
  }

  function renderQuizQuestion() {
    const q = quizSession.questions[quizSession.index];
    quizSession.answered = false;
    spellPicked = [];

    $("quiz-progress").textContent = `第 ${quizSession.index + 1} / ${quizSession.questions.length} 題`;
    $("quiz-hearts").textContent = "❤️".repeat(Math.max(0, quizSession.hearts)) + "🤍".repeat(Math.max(0, 5 - quizSession.hearts));
    $("quiz-combo").textContent = `Combo ${quizSession.combo}`;

    $("quiz-feedback").classList.add("hidden");
    $("quiz-feedback").classList.remove("ok", "err");

    const modeLabels = {
      listen: "🎧 聽音選字",
      zh2en: "🔤 中英配對",
      cloze: "📖 例句選詞填空",
      spell: "✏️ 字母磚拼字"
    };
    $("quiz-mode-tag").textContent = modeLabels[q.mode] || "測驗";

    const audioBox = $("quiz-audio-controls");
    const choicesBox = $("quiz-choices");
    const spellBox = $("quiz-spelling");

    if (q.mode === "listen") {
      $("quiz-prompt-main").textContent = "聽聽看，這是哪一個單字？";
      $("quiz-prompt-sub").textContent = `提示詞性：${q.wordObj.pos}`;
      audioBox.classList.remove("hidden");
      choicesBox.classList.remove("hidden");
      spellBox.classList.add("hidden");
      renderChoiceButtons(q, (opt) => `${opt.word}`);
      AppAudio.playWord(q.wordObj);
    } else if (q.mode === "zh2en") {
      $("quiz-prompt-main").textContent = q.wordObj.zh;
      $("quiz-prompt-sub").textContent = `請選出正確的英文單字（${q.wordObj.pos}）`;
      audioBox.classList.add("hidden");
      choicesBox.classList.remove("hidden");
      spellBox.classList.add("hidden");
      renderChoiceButtons(q, (opt) => opt.word);
    } else if (q.mode === "cloze") {
      $("quiz-prompt-main").textContent = q.wordObj.cloze;
      $("quiz-prompt-sub").textContent = q.wordObj.sentence_zh;
      audioBox.classList.add("hidden");
      choicesBox.classList.remove("hidden");
      spellBox.classList.add("hidden");
      renderChoiceButtons(q, (opt) => opt.word);
    } else if (q.mode === "spell") {
      $("quiz-prompt-main").textContent = `${q.wordObj.zh}（${q.wordObj.pos}）`;
      $("quiz-prompt-sub").textContent = q.wordObj.cloze;
      audioBox.classList.remove("hidden");
      choicesBox.classList.add("hidden");
      spellBox.classList.remove("hidden");
      renderSpellingBoard(q);
      AppAudio.playWord(q.wordObj);
    }
  }

  function renderChoiceButtons(q, labelFn) {
    const box = $("quiz-choices");
    box.innerHTML = "";
    q.options.forEach((opt) => {
      const btn = document.createElement("button");
      btn.className = "choice-btn";
      btn.textContent = labelFn(opt);
      btn.dataset.id = opt.id;
      btn.addEventListener("click", () => handleChoiceAnswer(q, opt, btn));
      box.appendChild(btn);
    });
  }

  function handleChoiceAnswer(q, chosen, btnEl) {
    if (quizSession.answered) return;
    const isCorrect = chosen.id === q.wordObj.id;
    const buttons = $("quiz-choices").querySelectorAll(".choice-btn");
    buttons.forEach((b) => {
      if (b.dataset.id === q.wordObj.id) b.classList.add("correct");
    });
    if (!isCorrect) btnEl.classList.add("wrong");
    finalizeQuestion(q, isCorrect);
  }

  function renderSpellingBoard(q) {
    const slotsEl = $("spell-slots");
    slotsEl.innerHTML = "";
    let pickCursor = 0;
    q.chars.forEach((ch, idx) => {
      const span = document.createElement("span");
      const isEditable = q.editableIndices.includes(idx);
      span.className = "spell-slot" + (isEditable ? "" : " fixed");
      if (!isEditable) {
        span.textContent = ch === " " ? "\u00A0" : ch;
      } else {
        const pickedObj = spellPicked[pickCursor];
        span.textContent = pickedObj ? pickedObj.ch : "";
        pickCursor++;
      }
      slotsEl.appendChild(span);
    });

    const tilesEl = $("spell-tiles");
    tilesEl.innerHTML = "";
    const pickedIds = new Set(spellPicked.map((p) => p.id));
    q.tiles.forEach((tile) => {
      const btn = document.createElement("button");
      btn.className = "tile-btn" + (pickedIds.has(tile.id) ? " used" : "");
      btn.textContent = tile.ch;
      btn.disabled = pickedIds.has(tile.id) || quizSession.answered;
      btn.addEventListener("click", () => {
        if (quizSession.answered) return;
        if (spellPicked.length >= q.editableIndices.length) return;
        spellPicked.push(tile);
        renderSpellingBoard(q);
      });
      tilesEl.appendChild(btn);
    });
  }

  function checkSpellingAnswer() {
    if (quizSession.answered) return;
    const q = quizSession.questions[quizSession.index];
    if (spellPicked.length < q.editableIndices.length) return;

    let built = "";
    let cursor = 0;
    q.chars.forEach((ch, idx) => {
      if (q.editableIndices.includes(idx)) {
        built += spellPicked[cursor++].ch;
      } else {
        built += ch;
      }
    });
    const isCorrect = built.toLowerCase() === q.wordObj.word.toLowerCase();
    finalizeQuestion(q, isCorrect);
  }

  function finalizeQuestion(q, isCorrect) {
    quizSession.answered = true;
    const fb = $("quiz-feedback");
    const fbText = $("quiz-feedback-text");

    if (isCorrect) {
      quizSession.correctCount++;
      quizSession.combo++;
      if (quizSession.combo > quizSession.maxCombo) quizSession.maxCombo = quizSession.combo;
      AppStorage.addXp(10 + Math.min(quizSession.combo, 5) * 2);
      AppStorage.clearMistake(q.wordObj.id);
      AppStorage.markMastered(q.wordObj.id);
      AppAudio.playSfx("sfx_ok");
      fb.classList.add("ok");
      fbText.textContent = `✓ 答對了！${q.wordObj.word}（${q.wordObj.zh}）`;
    } else {
      quizSession.combo = 0;
      quizSession.hearts = Math.max(0, quizSession.hearts - 1);
      if (!quizSession.wrongWords.some((w) => w.id === q.wordObj.id)) {
        quizSession.wrongWords.push(q.wordObj);
      }
      AppStorage.addMistake(q.wordObj.id);
      AppAudio.playSfx("sfx_err");
      fb.classList.add("err");
      fbText.textContent = `✗ 正解：${q.wordObj.word}（${q.wordObj.zh}）`;
    }

    $("quiz-hearts").textContent = "❤️".repeat(Math.max(0, quizSession.hearts)) + "🤍".repeat(Math.max(0, 5 - quizSession.hearts));
    $("quiz-combo").textContent = `Combo ${quizSession.combo}`;
    fb.classList.remove("hidden");
    refreshHeaderStats();
  }

  function nextQuizStep() {
    if (!quizSession) return;
    const isLast = quizSession.index >= quizSession.questions.length - 1;
    if (isLast || quizSession.hearts <= 0) {
      showQuizResult();
    } else {
      quizSession.index++;
      renderQuizQuestion();
    }
  }

  function showQuizResult() {
    const total = quizSession.questions.length;
    const ok = quizSession.correctCount;
    const outOfHearts = quizSession.hearts <= 0;
    AppAudio.playSfx(outOfHearts ? "sfx_err" : "sfx_win");

    $("result-emoji").textContent = outOfHearts ? "💪" : ok === total ? "🏆" : "🎉";
    $("result-title").textContent = outOfHearts ? "愛心用完囉，再接再厲！" : ok === total ? "滿分通關！太棒了！" : "闖關完成！";
    $("result-summary").textContent = `答對 ${ok} / ${total} 題 ・ 最高連對 Combo ${quizSession.maxCombo}`;

    const retryBtn = $("btn-result-retry-wrong");
    if (quizSession.wrongWords.length > 0) {
      retryBtn.classList.remove("hidden");
      retryBtn.textContent = `🔁 重練本次錯題 (${quizSession.wrongWords.length})`;
    } else {
      retryBtn.classList.add("hidden");
    }

    showView("result", "闖關成績");
  }

  // -------------------- MISTAKES NOTEBOOK --------------------
  function renderMistakes() {
    const ids = AppStorage.getMistakeIds();
    const items = ids.map((id) => wordById[id]).filter(Boolean);
    $("mistakes-header-count").textContent = `共 ${items.length} 個錯題`;
    $("btn-mistakes-quiz").disabled = items.length === 0;

    const perPage = 4;
    const totalPages = Math.max(1, Math.ceil(items.length / perPage));
    if (mkPage >= totalPages) mkPage = totalPages - 1;
    if (mkPage < 0) mkPage = 0;

    const listEl = $("mistakes-list");
    listEl.innerHTML = "";

    if (items.length === 0) {
      const empty = document.createElement("div");
      empty.className = "mistake-card";
      empty.innerHTML = `<div class="mistake-word">目前沒有錯題！繼續保持 🌟</div>`;
      listEl.appendChild(empty);
    } else {
      const slice = items.slice(mkPage * perPage, (mkPage + 1) * perPage);
      slice.forEach((w) => {
        const card = document.createElement("div");
        card.className = "mistake-card";
        card.innerHTML = `
          <div>
            <div class="mistake-word">${w.word} <small>(${w.pos})</small></div>
            <div class="mistake-zh">${w.zh}</div>
          </div>
          <button class="pill-btn">🔊 發音</button>
        `;
        card.querySelector("button").addEventListener("click", () => AppAudio.playWord(w));
        listEl.appendChild(card);
      });
    }

    $("mk-page-info").textContent = `${mkPage + 1} / ${totalPages}`;
    $("btn-mk-prev").disabled = mkPage === 0;
    $("btn-mk-next").disabled = mkPage >= totalPages - 1;
  }

  // -------------------- SETTINGS & PARENT GATE --------------------
  function openSettings() {
    const a = 6 + Math.floor(Math.random() * 9);
    const b = 5 + Math.floor(Math.random() * 9);
    parentExpected = a + b;
    $("parent-question").textContent = `${a} + ${b} = ?`;
    $("parent-answer").value = "";

    if (window.AndroidBridge && typeof window.AndroidBridge.getDeviceInfo === "function") {
      try {
        const info = JSON.parse(window.AndroidBridge.getDeviceInfo());
        $("device-info-text").textContent =
          `離線可愛版 v1.2.0 ・ ${info.brand} ${info.model} (${info.widthDp}×${info.heightDp}dp)`;
      } catch (_) {}
    }

    applySettings();
    $("modal-settings").classList.remove("hidden");
  }

  function closeSettings() {
    $("modal-settings").classList.add("hidden");
  }

  function handleBackNavigation() {
    if (!$("modal-settings").classList.contains("hidden")) {
      closeSettings();
      return;
    }
    if (!$("modal-unit").classList.contains("hidden")) {
      closeUnitModal();
      return;
    }
    if (currentView !== "home") {
      showView("home", "英文單字樂園");
      renderHome();
    }
    // On home screen: intentionally stay inside app (prevent accidental kid exit)
  }

  // Expose Android hardware/gesture back hook
  window.onAndroidBack = handleBackNavigation;

  function bindSwipe(el, onLeft, onRight) {
    if (!el) return;
    let startX = 0;
    let startY = 0;
    el.addEventListener("touchstart", (e) => {
      if (e.touches.length !== 1) return;
      startX = e.touches[0].clientX;
      startY = e.touches[0].clientY;
    }, { passive: true });
    el.addEventListener("touchend", (e) => {
      if (!e.changedTouches.length) return;
      const dx = e.changedTouches[0].clientX - startX;
      const dy = e.changedTouches[0].clientY - startY;
      if (Math.abs(dx) > 55 && Math.abs(dx) > Math.abs(dy) * 1.4) {
        if (dx < 0) onLeft();
        else onRight();
      }
    }, { passive: true });
  }

  // -------------------- EVENT BINDING --------------------
  function bindEvents() {
    $("btn-back").addEventListener("click", handleBackNavigation);
    $("btn-settings").addEventListener("click", openSettings);
    $("btn-settings-close").addEventListener("click", closeSettings);

    ["all", "5a", "5b"].forEach((sem) => {
      $(`btn-sem-${sem}`).addEventListener("click", () => {
        AppStorage.updateSetting("semester", sem);
        unitPage = 0;
        renderHome();
      });
    });

    $("btn-bunny-tap").addEventListener("click", () => {
      bunnyQuoteIdx = (bunnyQuoteIdx + 1) % BUNNY_QUOTES.length;
      $("bunny-speech").textContent = BUNNY_QUOTES[bunnyQuoteIdx];
      AppAudio.playSfx("sfx_ok");
    });

    $("btn-unit-prev").addEventListener("click", () => { unitPage--; renderHome(); });
    $("btn-unit-next").addEventListener("click", () => { unitPage++; renderHome(); });

    bindSwipe(
      $("unit-grid"),
      () => { if (!$("btn-unit-next").disabled) { unitPage++; renderHome(); } },
      () => { if (!$("btn-unit-prev").disabled) { unitPage--; renderHome(); } }
    );
    bindSwipe(
      $("fc-swipe-area"),
      () => { if (selectedUnit && fcIndex < selectedUnit.words.length - 1) { fcIndex++; renderFlashcard(true); } },
      () => { if (selectedUnit && fcIndex > 0) { fcIndex--; renderFlashcard(true); } }
    );

    $("btn-mistakes").addEventListener("click", () => {
      mkPage = 0;
      showView("mistakes", "錯題本");
      renderMistakes();
    });
    $("btn-mk-prev").addEventListener("click", () => { mkPage--; renderMistakes(); });
    $("btn-mk-next").addEventListener("click", () => { mkPage++; renderMistakes(); });
    $("btn-mistakes-quiz").addEventListener("click", () => {
      const items = AppStorage.getMistakeIds().map((id) => wordById[id]).filter(Boolean);
      if (items.length > 0) startQuiz(items, "錯題總複習");
    });

    // Unit modal
    $("btn-modal-unit-close").addEventListener("click", closeUnitModal);
    $("btn-mode-flashcard").addEventListener("click", () => {
      closeUnitModal();
      if (selectedUnit) startFlashcards(selectedUnit);
    });
    $("btn-mode-quiz").addEventListener("click", () => {
      closeUnitModal();
      if (selectedUnit) startQuiz(selectedUnit.words, `${selectedUnit.title_zh}・闖關`);
    });

    // Flashcard controls
    $("btn-fc-prev").addEventListener("click", () => {
      if (fcIndex > 0) { fcIndex--; renderFlashcard(true); }
    });
    $("btn-fc-next").addEventListener("click", () => {
      if (fcIndex < selectedUnit.words.length - 1) { fcIndex++; renderFlashcard(true); }
    });
    $("btn-speak-normal").addEventListener("click", () => AppAudio.playWord(selectedUnit.words[fcIndex]));
    $("btn-speak-slow").addEventListener("click", () => AppAudio.playSlow(selectedUnit.words[fcIndex]));
    $("btn-speak-sent").addEventListener("click", () => AppAudio.playSentence(selectedUnit.words[fcIndex]));
    $("fc-zh").addEventListener("click", () => {
      if (hideZh) {
        $("fc-zh").textContent = selectedUnit.words[fcIndex].zh;
        $("fc-zh").classList.remove("masked");
      }
    });
    $("btn-hide-zh").addEventListener("click", () => {
      hideZh = !hideZh;
      $("btn-hide-zh").textContent = hideZh ? "👁 顯示中文" : "👁 隱藏中文";
      renderFlashcard(false);
    });
    $("btn-mastered").addEventListener("click", () => {
      AppStorage.toggleMastered(selectedUnit.words[fcIndex].id);
      renderFlashcard(false);
      refreshHeaderStats();
    });
    $("btn-fc-start-quiz").addEventListener("click", () => {
      if (selectedUnit) startQuiz(selectedUnit.words, `${selectedUnit.title_zh}・闖關`);
    });

    // Quiz controls
    $("btn-quiz-play").addEventListener("click", () => {
      if (quizSession) AppAudio.playWord(quizSession.questions[quizSession.index].wordObj);
    });
    $("btn-quiz-slow").addEventListener("click", () => {
      if (quizSession) AppAudio.playSlow(quizSession.questions[quizSession.index].wordObj);
    });
    $("btn-spell-clear").addEventListener("click", () => {
      if (!quizSession || quizSession.answered) return;
      spellPicked = [];
      renderSpellingBoard(quizSession.questions[quizSession.index]);
    });
    $("btn-spell-check").addEventListener("click", checkSpellingAnswer);
    $("btn-quiz-next").addEventListener("click", nextQuizStep);

    // Result controls
    $("btn-result-retry-wrong").addEventListener("click", () => {
      if (quizSession && quizSession.wrongWords.length > 0) {
        startQuiz(quizSession.wrongWords, "本次錯題重練");
      }
    });
    $("btn-result-again").addEventListener("click", () => startQuiz(quizContextWords, quizContextTitle));
    $("btn-result-home").addEventListener("click", () => {
      showView("home", "國小英文單字樂園");
      renderHome();
    });

    // Settings buttons
    $("btn-theme-eink").addEventListener("click", () => { AppStorage.updateSetting("theme", "eink"); applySettings(); });
    $("btn-theme-color").addEventListener("click", () => { AppStorage.updateSetting("theme", "color"); applySettings(); });
    $("btn-ori-auto").addEventListener("click", () => { AppStorage.updateSetting("orientation", "auto"); applySettings(); });
    $("btn-ori-portrait").addEventListener("click", () => { AppStorage.updateSetting("orientation", "portrait"); applySettings(); });
    $("btn-ori-landscape").addEventListener("click", () => { AppStorage.updateSetting("orientation", "landscape"); applySettings(); });
    $("btn-sfx-on").addEventListener("click", () => { AppStorage.updateSetting("sfx", true); applySettings(); });
    $("btn-sfx-off").addEventListener("click", () => { AppStorage.updateSetting("sfx", false); applySettings(); });

    $("btn-parent-exit").addEventListener("click", () => {
      const val = parseInt($("parent-answer").value, 10);
      if (val === parentExpected) {
        if (window.AndroidBridge && typeof window.AndroidBridge.exitApp === "function") {
          window.AndroidBridge.exitApp();
        } else {
          closeSettings();
        }
      } else {
        $("parent-answer").value = "";
        $("parent-answer").placeholder = "再試一次";
      }
    });

    window.addEventListener("resize", () => {
      if (currentView === "home") renderHome();
    });
  }

  async function init() {
    applySettings();
    bindEvents();
    try {
      const resp = await fetch("data/vocab_grade5.json");
      vocabData = await resp.json();
      allWords = [];
      wordById = {};
      vocabData.units.forEach((u) => {
        u.words.forEach((w) => {
          allWords.push(w);
          wordById[w.id] = w;
        });
      });
      renderHome();
    } catch (err) {
      $("home-progress-text").textContent = "載入題庫失敗：" + err.message;
    }
  }

  document.addEventListener("DOMContentLoaded", init);
})();
