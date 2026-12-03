(function (global) {
  let activeAudio = null;

  function stopCurrent() {
    if (activeAudio) {
      try {
        activeAudio.pause();
        activeAudio.currentTime = 0;
      } catch (_) {}
      activeAudio = null;
    }
  }

  function speakFallback(text, slow) {
    if (!text) return;
    if (global.AndroidBridge && typeof global.AndroidBridge.speakFallback === "function") {
      global.AndroidBridge.speakFallback(text, !!slow);
      return;
    }
    if ("speechSynthesis" in global) {
      try {
        global.speechSynthesis.cancel();
        const u = new SpeechSynthesisUtterance(text);
        u.lang = "en-US";
        u.rate = slow ? 0.72 : 0.95;
        global.speechSynthesis.speak(u);
      } catch (_) {}
    }
  }

  function playFile(baseName, fallbackText, isSlow) {
    stopCurrent();
    const audio = new Audio(`audio/${baseName}.wav`);
    activeAudio = audio;
    audio.onerror = function () {
      // Try .mp3 if .wav does not exist, then fallback to native TTS
      const mp3 = new Audio(`audio/${baseName}.mp3`);
      activeAudio = mp3;
      mp3.onerror = function () {
        speakFallback(fallbackText, isSlow);
      };
      mp3.play().catch(() => speakFallback(fallbackText, isSlow));
    };
    audio.play().catch(() => speakFallback(fallbackText, isSlow));
  }

  global.AppAudio = {
    stop: stopCurrent,
    playWord(item) {
      playFile(item.id, item.word, false);
    },
    playSlow(item) {
      playFile(`${item.id}_slow`, item.word, true);
    },
    playSentence(item) {
      playFile(`${item.id}_sent`, item.sentence, false);
    },
    playSfx(name) {
      const settings = global.AppStorage.getState().settings;
      if (!settings.sfx) return;
      const sfx = new Audio(`audio/${name}.wav`);
      sfx.play().catch(() => {});
    }
  };
})(window);
