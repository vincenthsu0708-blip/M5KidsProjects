(function (global) {
  let ctx = null;

  function getCtx() {
    if (!ctx) {
      const AudioCtx = global.AudioContext || global.webkitAudioContext;
      if (AudioCtx) ctx = new AudioCtx();
    }
    if (ctx && ctx.state === "suspended") {
      ctx.resume().catch(() => {});
    }
    return ctx;
  }

  function playNotes(notes) {
    const settings = global.MathStorage.getState().settings;
    if (!settings.sfx) return;
    const ac = getCtx();
    if (!ac) return;
    let t = ac.currentTime + 0.01;
    notes.forEach(([freq, dur, vol]) => {
      const osc = ac.createOscillator();
      const gain = ac.createGain();
      osc.type = "triangle";
      osc.frequency.setValueAtTime(freq, t);
      gain.gain.setValueAtTime(0.001, t);
      gain.gain.exponentialRampToValueAtTime(vol, t + 0.015);
      gain.gain.exponentialRampToValueAtTime(0.001, t + dur);
      osc.connect(gain);
      gain.connect(ac.destination);
      osc.start(t);
      osc.stop(t + dur + 0.02);
      t += dur * 0.85;
    });
  }

  global.MathSfx = {
    ok() {
      playNotes([[523.25, 0.09, 0.2], [659.25, 0.09, 0.2], [783.99, 0.2, 0.24]]);
    },
    err() {
      playNotes([[329.63, 0.13, 0.16], [261.63, 0.22, 0.16]]);
    },
    win() {
      playNotes([
        [523.25, 0.1, 0.2],
        [659.25, 0.1, 0.2],
        [783.99, 0.1, 0.22],
        [1046.5, 0.36, 0.26]
      ]);
    }
  };
})(window);
