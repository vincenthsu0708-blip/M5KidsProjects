(function () {
  const $ = (id) => document.getElementById(id);

  let currentView = "home";
  let unitPage = 0;
  let selectedUnit = null;
  let ccIndex = 0;
  let quizSession = null;
  let quizContextUnit = null;
  let quizContextTitle = "";
  let mkPage = 0;
  let parentExpected = 15;
  let solNextAfterClose = false;

  const BUNNY_QUOTES = [
    "嗨！每題都有小兔步驟詳解，一起輕鬆學數學 ✨",
    "答錯沒關係，點開小兔詳解一看就懂 💡",
    "先看「觀念小秘笈」，再闖關拿滿分 ★★★！",
    "記住口訣：先乘除後加減、三角形面積要 ÷ 2 📐",
    "每天練 10 題，小五數學變超強 🌟"
  ];
  let bunnyIdx = 0;

  function unitPageSize() {
    return window.innerWidth >= 1080 && window.innerWidth > window.innerHeight ? 6 : 4;
  }

  function applySettings() {
    const s = MathStorage.getState().settings;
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
    const st = MathStorage.getState();
    $("stat-streak").textContent = `🔥 ${st.streak}天`;
    $("stat-xp").textContent = `⭐ ${st.xp} XP`;
    $("mistake-count").textContent = MathStorage.getMistakes().length;
    $("home-progress-text").textContent =
      `已收集 ${MathStorage.getTotalStars()} / ${MathEngine.UNITS.length * 3} 顆星`;
  }

  function showView(name, titleText) {
    currentView = name;
    ["home", "concept", "quiz", "result", "mistakes"].forEach((v) => {
      $(`view-${v}`).classList.toggle("active", v === name);
    });
    $("btn-back").classList.toggle("hidden", name === "home");
    $("header-title").textContent = titleText || "小五數學樂園";
    refreshHeaderStats();
  }

  function unitSemester(u, globalNum) {
    return u.sem || (globalNum <= 10 ? "5a" : "5b");
  }

  function updateSemesterTabs() {
    const sem = MathStorage.getState().settings.semester || "all";
    $("btn-sem-all").classList.toggle("active", sem === "all");
    $("btn-sem-5a").classList.toggle("active", sem === "5a");
    $("btn-sem-5b").classList.toggle("active", sem === "5b");
  }

  // -------------------- HOME: UNIT MAP --------------------
  function renderHome() {
    updateSemesterTabs();
    const activeSem = MathStorage.getState().settings.semester || "all";
    const indexedUnits = MathEngine.UNITS.map((u, idx) => ({
      unit: u,
      unitNo: u.unitNo || (idx + 1),
      sem: unitSemester(u, idx + 1)
    })).filter((item) => activeSem === "all" || item.sem === activeSem);

    const perPage = unitPageSize();
    const totalPages = Math.max(1, Math.ceil(indexedUnits.length / perPage));
    if (unitPage >= totalPages) unitPage = totalPages - 1;
    if (unitPage < 0) unitPage = 0;

    const slice = indexedUnits.slice(unitPage * perPage, (unitPage + 1) * perPage);
    const grid = $("unit-grid");
    grid.innerHTML = "";

    slice.forEach(({ unit: u, unitNo, sem }) => {
      const starNum = MathStorage.getUnitStars(u.id);
      const stars = "★".repeat(starNum) + "☆".repeat(3 - starNum);
      const solved = MathStorage.getState().unitSolved[u.id] || 0;
      const semLabel = sem === "5a" ? "🌸五上" : "🌻五下";

      const card = document.createElement("button");
      card.className = "unit-card";
      card.style.borderColor = u.border;
      card.innerHTML = `
        <div>
          <div class="unit-card-head">
            <div class="unit-badges">
              <span class="unit-pill" style="background:${u.bg};border-color:${u.border}">U${String(unitNo).padStart(2, "0")}</span>
              <span class="sem-tag">${semLabel}</span>
            </div>
            <span class="unit-emoji">${u.emoji}</span>
          </div>
          <div class="unit-zh">${u.title}</div>
          <div class="unit-en">${u.sub}</div>
        </div>
        <div class="unit-foot">
          <span>已答對 ${solved} 題</span>
          <span>${stars}</span>
        </div>
      `;
      card.addEventListener("click", () => openUnitModal(u, unitNo, semLabel));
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

  function openUnitModal(unit, num, semLabel) {
    selectedUnit = unit;
    $("modal-unit-title").textContent = `${unit.emoji} 單元 ${num}：${unit.title}`;
    $("modal-unit-sub").textContent = `${semLabel || ""} ・ ${unit.sub}`;
    $("modal-unit").classList.remove("hidden");
  }

  function closeUnitModal() {
    $("modal-unit").classList.add("hidden");
  }

  // -------------------- CONCEPT STUDY CARDS --------------------
  function startConcepts(unit) {
    selectedUnit = unit;
    ccIndex = 0;
    showView("concept", `${unit.title}・秘笈`);
    renderConceptCard();
  }

  function renderConceptCard() {
    const list = selectedUnit.concepts;
    const item = list[ccIndex];
    $("cc-counter").textContent = `秘笈 ${ccIndex + 1} / ${list.length}`;
    $("cc-title").textContent = item.title;
    $("cc-formula").textContent = item.formula;
    $("cc-example").textContent = item.example;

    const stepsEl = $("cc-steps");
    stepsEl.innerHTML = "";
    item.steps.forEach((st, i) => {
      const div = document.createElement("div");
      div.className = "step-item";
      div.textContent = `${i + 1}. ${st}`;
      stepsEl.appendChild(div);
    });
    $("cc-tip").textContent = item.tip;

    $("btn-cc-prev").disabled = ccIndex === 0;
    $("btn-cc-next").disabled = ccIndex >= list.length - 1;
  }

  // -------------------- SOLUTION MODAL --------------------
  function openSolutionModal(qObj, isWrong, nextOnClose) {
    solNextAfterClose = !!nextOnClose;
    $("sol-title").textContent = isWrong
      ? "🐰 沒關係！小兔一步一步帶你算"
      : "💡 小兔詳細解題步驟";
    $("sol-answer-badge").textContent = `正解：${qObj.answer}`;
    $("sol-question").textContent = qObj.question;

    const stepsEl = $("sol-steps");
    stepsEl.innerHTML = "";
    (qObj.steps || []).forEach((s) => {
      const div = document.createElement("div");
      div.className = "step-item";
      div.textContent = s;
      stepsEl.appendChild(div);
    });
    $("sol-tip").textContent = qObj.tip || "";
    $("btn-sol-close").textContent = solNextAfterClose ? "我懂了！下一題 ▶" : "我懂了！關閉";
    $("modal-solution").classList.remove("hidden");
  }

  function closeSolutionModal() {
    $("modal-solution").classList.add("hidden");
    if (solNextAfterClose) {
      solNextAfterClose = false;
      nextQuizStep();
    }
  }

  // -------------------- QUIZ --------------------
  function startUnitQuiz(unit) {
    quizContextUnit = unit;
    quizContextTitle = `${unit.title}・闖關`;
    quizSession = MathEngine.createSession(unit, 10);
    showView("quiz", quizContextTitle);
    renderQuizQuestion();
  }

  function startCustomQuiz(questionList, titleText) {
    quizContextUnit = null;
    quizContextTitle = titleText;
    quizSession = MathEngine.createCustomSession(questionList);
    showView("quiz", titleText);
    renderQuizQuestion();
  }

  function renderQuizQuestion() {
    const q = quizSession.questions[quizSession.index];
    quizSession.answered = false;

    $("quiz-progress").textContent = `第 ${quizSession.index + 1} / ${quizSession.questions.length} 題`;
    $("quiz-hearts").textContent =
      "❤️".repeat(Math.max(0, quizSession.hearts)) + "🤍".repeat(Math.max(0, 5 - quizSession.hearts));
    $("quiz-combo").textContent = `Combo ${quizSession.combo}`;

    $("quiz-mode-tag").textContent = q.tag || "小五數學";
    $("quiz-prompt-main").textContent = q.question;

    const svgWrap = $("quiz-svg-wrap");
    if (q.svg) {
      svgWrap.innerHTML = q.svg;
      svgWrap.classList.remove("hidden");
    } else {
      svgWrap.innerHTML = "";
      svgWrap.classList.add("hidden");
    }

    const fb = $("quiz-feedback");
    fb.classList.add("hidden");
    fb.classList.remove("ok", "err");

    const box = $("quiz-choices");
    box.innerHTML = "";
    q.options.forEach((opt) => {
      const btn = document.createElement("button");
      btn.className = "choice-btn";
      btn.textContent = opt;
      btn.addEventListener("click", () => handleChoice(q, opt, btn));
      box.appendChild(btn);
    });
  }

  function handleChoice(q, chosen, btnEl) {
    if (quizSession.answered) return;
    quizSession.answered = true;

    const isCorrect = chosen === q.answer;
    const buttons = $("quiz-choices").querySelectorAll(".choice-btn");
    buttons.forEach((b) => {
      if (b.textContent === q.answer) b.classList.add("correct");
    });
    if (!isCorrect) btnEl.classList.add("wrong");

    const fb = $("quiz-feedback");
    const fbText = $("quiz-feedback-text");

    if (isCorrect) {
      quizSession.correctCount++;
      quizSession.combo++;
      if (quizSession.combo > quizSession.maxCombo) quizSession.maxCombo = quizSession.combo;
      MathStorage.addXp(15 + Math.min(quizSession.combo, 5) * 3);
      if (q.unitId) MathStorage.recordUnitSolve(q.unitId);
      MathStorage.removeMistakeByQuestion(q.question);
      MathSfx.ok();
      fb.classList.add("ok");
      fbText.textContent = `✓ 答對了！答案是 ${q.answer}`;
    } else {
      quizSession.combo = 0;
      quizSession.hearts = Math.max(0, quizSession.hearts - 1);
      quizSession.wrongQuestions.push(q);
      MathStorage.addMistake(q);
      MathSfx.err();
      fb.classList.add("err");
      fbText.textContent = `✗ 正解是 ${q.answer}（快看小兔步驟詳解！）`;
      // Automatically show kid-friendly step-by-step explanation when wrong!
      openSolutionModal(q, true, true);
    }

    $("quiz-hearts").textContent =
      "❤️".repeat(Math.max(0, quizSession.hearts)) + "🤍".repeat(Math.max(0, 5 - quizSession.hearts));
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
    const ratio = total > 0 ? ok / total : 0;
    const stars = ratio >= 0.9 ? 3 : ratio >= 0.7 ? 2 : ratio >= 0.4 ? 1 : 0;
    if (quizSession.unitId && quizSession.unitId !== "mistakes") {
      MathStorage.recordUnitStars(quizSession.unitId, stars);
    }

    const outOfHearts = quizSession.hearts <= 0;
    MathSfx[outOfHearts ? "err" : "win"]();

    $("result-emoji").textContent = outOfHearts ? "💪" : stars === 3 ? "🏆" : "🎉";
    $("result-title").textContent = outOfHearts
      ? "愛心用完囉，看看詳解再挑戰！"
      : stars === 3
      ? "太厲害了！滿星通關！"
      : "闖關完成！";
    $("result-summary").textContent =
      `答對 ${ok} / ${total} 題 ・ 獲得 ${"★".repeat(stars)}${"☆".repeat(3 - stars)} ・ Combo ${quizSession.maxCombo}`;

    const retryBtn = $("btn-result-retry-wrong");
    if (quizSession.wrongQuestions.length > 0) {
      retryBtn.classList.remove("hidden");
      retryBtn.textContent = `🔁 重練本次錯題 (${quizSession.wrongQuestions.length})`;
    } else {
      retryBtn.classList.add("hidden");
    }

    showView("result", "闖關成績");
  }

  // -------------------- MISTAKES NOTEBOOK --------------------
  function renderMistakes() {
    const items = MathStorage.getMistakes();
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
      empty.innerHTML = `<div class="mistake-q">目前沒有數學錯題！小兔給你拍拍手 🌟</div>`;
      listEl.appendChild(empty);
    } else {
      const slice = items.slice(mkPage * perPage, (mkPage + 1) * perPage);
      slice.forEach((m) => {
        const card = document.createElement("div");
        card.className = "mistake-card";
        card.innerHTML = `
          <div>
            <div class="mistake-q">${m.question}</div>
            <div class="mistake-ans">正解：${m.answer}</div>
          </div>
          <button class="candy-btn btn-honey">💡 看詳解</button>
        `;
        card.querySelector("button").addEventListener("click", () => openSolutionModal(m, false, false));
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
          `南一版 v2.0.0 ・ ${info.brand} ${info.model} (${info.widthDp}×${info.heightDp}dp)`;
      } catch (_) {}
    }

    applySettings();
    $("modal-settings").classList.remove("hidden");
  }

  function closeSettings() {
    $("modal-settings").classList.add("hidden");
  }

  function handleBackNavigation() {
    if (!$("modal-solution").classList.contains("hidden")) {
      closeSolutionModal();
      return;
    }
    if (!$("modal-settings").classList.contains("hidden")) {
      closeSettings();
      return;
    }
    if (!$("modal-unit").classList.contains("hidden")) {
      closeUnitModal();
      return;
    }
    if (currentView !== "home") {
      showView("home", "小五數學樂園");
      renderHome();
    }
  }

  window.onAndroidBack = handleBackNavigation;

  function bindSwipe(el, onLeft, onRight) {
    if (!el) return;
    let sx = 0, sy = 0;
    el.addEventListener("touchstart", (e) => {
      if (e.touches.length !== 1) return;
      sx = e.touches[0].clientX;
      sy = e.touches[0].clientY;
    }, { passive: true });
    el.addEventListener("touchend", (e) => {
      if (!e.changedTouches.length) return;
      const dx = e.changedTouches[0].clientX - sx;
      const dy = e.changedTouches[0].clientY - sy;
      if (Math.abs(dx) > 55 && Math.abs(dx) > Math.abs(dy) * 1.4) {
        if (dx < 0) onLeft();
        else onRight();
      }
    }, { passive: true });
  }

  function bindEvents() {
    $("btn-back").addEventListener("click", handleBackNavigation);
    $("btn-settings").addEventListener("click", openSettings);
    $("btn-settings-close").addEventListener("click", closeSettings);
    $("btn-sol-close").addEventListener("click", closeSolutionModal);

    ["all", "5a", "5b"].forEach((sem) => {
      $(`btn-sem-${sem}`).addEventListener("click", () => {
        MathStorage.updateSetting("semester", sem);
        unitPage = 0;
        renderHome();
      });
    });

    $("btn-bunny-tap").addEventListener("click", () => {
      bunnyIdx = (bunnyIdx + 1) % BUNNY_QUOTES.length;
      $("bunny-speech").textContent = BUNNY_QUOTES[bunnyIdx];
      MathSfx.ok();
    });

    $("btn-unit-prev").addEventListener("click", () => { unitPage--; renderHome(); });
    $("btn-unit-next").addEventListener("click", () => { unitPage++; renderHome(); });

    bindSwipe(
      $("unit-grid"),
      () => { if (!$("btn-unit-next").disabled) { unitPage++; renderHome(); } },
      () => { if (!$("btn-unit-prev").disabled) { unitPage--; renderHome(); } }
    );
    bindSwipe(
      $("cc-swipe-area"),
      () => { if (selectedUnit && ccIndex < selectedUnit.concepts.length - 1) { ccIndex++; renderConceptCard(); } },
      () => { if (selectedUnit && ccIndex > 0) { ccIndex--; renderConceptCard(); } }
    );

    $("btn-mistakes").addEventListener("click", () => {
      mkPage = 0;
      showView("mistakes", "數學錯題本");
      renderMistakes();
    });
    $("btn-mk-prev").addEventListener("click", () => { mkPage--; renderMistakes(); });
    $("btn-mk-next").addEventListener("click", () => { mkPage++; renderMistakes(); });
    $("btn-mistakes-quiz").addEventListener("click", () => {
      const items = MathStorage.getMistakes();
      if (items.length > 0) startCustomQuiz(items, "數學錯題總複習");
    });

    $("btn-modal-unit-close").addEventListener("click", closeUnitModal);
    $("btn-mode-concept").addEventListener("click", () => {
      closeUnitModal();
      if (selectedUnit) startConcepts(selectedUnit);
    });
    $("btn-mode-quiz").addEventListener("click", () => {
      closeUnitModal();
      if (selectedUnit) startUnitQuiz(selectedUnit);
    });

    $("btn-cc-prev").addEventListener("click", () => {
      if (ccIndex > 0) { ccIndex--; renderConceptCard(); }
    });
    $("btn-cc-next").addEventListener("click", () => {
      if (selectedUnit && ccIndex < selectedUnit.concepts.length - 1) { ccIndex++; renderConceptCard(); }
    });
    $("btn-cc-start-quiz").addEventListener("click", () => {
      if (selectedUnit) startUnitQuiz(selectedUnit);
    });

    $("btn-quiz-explain").addEventListener("click", () => {
      if (!quizSession) return;
      const q = quizSession.questions[quizSession.index];
      openSolutionModal(q, false, false);
    });
    $("btn-quiz-next").addEventListener("click", nextQuizStep);

    $("btn-result-retry-wrong").addEventListener("click", () => {
      if (quizSession && quizSession.wrongQuestions.length > 0) {
        startCustomQuiz(quizSession.wrongQuestions, "本次錯題重練");
      }
    });
    $("btn-result-again").addEventListener("click", () => {
      if (quizContextUnit) startUnitQuiz(quizContextUnit);
      else startCustomQuiz(MathStorage.getMistakes(), "數學錯題總複習");
    });
    $("btn-result-home").addEventListener("click", () => {
      showView("home", "小五數學樂園");
      renderHome();
    });

    $("btn-theme-eink").addEventListener("click", () => { MathStorage.updateSetting("theme", "eink"); applySettings(); });
    $("btn-theme-color").addEventListener("click", () => { MathStorage.updateSetting("theme", "color"); applySettings(); });
    $("btn-ori-auto").addEventListener("click", () => { MathStorage.updateSetting("orientation", "auto"); applySettings(); });
    $("btn-ori-portrait").addEventListener("click", () => { MathStorage.updateSetting("orientation", "portrait"); applySettings(); });
    $("btn-ori-landscape").addEventListener("click", () => { MathStorage.updateSetting("orientation", "landscape"); applySettings(); });
    $("btn-sfx-on").addEventListener("click", () => { MathStorage.updateSetting("sfx", true); applySettings(); });
    $("btn-sfx-off").addEventListener("click", () => { MathStorage.updateSetting("sfx", false); applySettings(); });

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

  document.addEventListener("DOMContentLoaded", () => {
    applySettings();
    bindEvents();
    renderHome();
  });
})();
