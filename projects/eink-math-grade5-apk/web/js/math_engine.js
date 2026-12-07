(function (global) {
  function randInt(min, max) {
    return min + Math.floor(Math.random() * (max - min + 1));
  }

  function pick(arr) {
    return arr[Math.floor(Math.random() * arr.length)];
  }

  function shuffle(arr) {
    const a = arr.slice();
    for (let i = a.length - 1; i > 0; i--) {
      const j = Math.floor(Math.random() * (i + 1));
      [a[i], a[j]] = [a[j], a[i]];
    }
    return a;
  }

  function gcd(a, b) {
    a = Math.abs(a);
    b = Math.abs(b);
    while (b !== 0) {
      const t = a % b;
      a = b;
      b = t;
    }
    return a || 1;
  }

  function lcm(a, b) {
    return (a / gcd(a, b)) * b;
  }

  function fmtDec(intVal, scale) {
    const sign = intVal < 0 ? "-" : "";
    const abs = Math.abs(intVal);
    if (scale === 0) return sign + String(abs);
    const s = String(abs).padStart(scale + 1, "0");
    const whole = s.slice(0, s.length - scale);
    const frac = s.slice(s.length - scale).replace(/0+$/, "");
    return frac ? `${sign}${whole}.${frac}` : `${sign}${whole}`;
  }

  function fmtFrac(num, den) {
    const g = gcd(num, den);
    num /= g;
    den /= g;
    if (den === 1) return `${num}`;
    if (num > den) {
      const whole = Math.floor(num / den);
      const rem = num % den;
      return `${whole} 又 ${rem}/${den}`;
    }
    return `${num}/${den}`;
  }

  function makeUniqueOptions(answer, candidates, fallbackFn) {
    const set = new Set([answer]);
    const list = [answer];
    for (const c of candidates) {
      if (c && !set.has(c)) {
        set.add(c);
        list.push(c);
      }
      if (list.length === 4) break;
    }
    let guard = 0;
    while (list.length < 4 && guard < 40) {
      guard++;
      const f = fallbackFn(guard);
      if (f && !set.has(f)) {
        set.add(f);
        list.push(f);
      }
    }
    return shuffle(list);
  }

  // -------------------- SVG HELPERS --------------------
  function svgLineChart(labels, values) {
    const minV = Math.min(...values) - 2;
    const maxV = Math.max(...values) + 2;
    const span = Math.max(1, maxV - minV);
    const pts = values.map((v, i) => {
      const x = 36 + i * 52;
      const y = 84 - Math.round(((v - minV) / span) * 58);
      return { x, y, v, label: labels[i] };
    });
    const poly = pts.map((p) => `${p.x},${p.y}`).join(" ");
    const dots = pts
      .map(
        (p) =>
          `<circle cx="${p.x}" cy="${p.y}" r="4.5" fill="#DB2777" stroke="#2D1B24" stroke-width="2"/>` +
          `<text x="${p.x}" y="${p.y - 8}" font-size="12" font-weight="800" fill="#2D1B24" text-anchor="middle">${p.v}</text>` +
          `<text x="${p.x}" y="102" font-size="12" font-weight="800" fill="#5C3D4C" text-anchor="middle">${p.label}</text>`
      )
      .join("");
    return `<svg class="math-svg" viewBox="0 0 240 110" xmlns="http://www.w3.org/2000/svg">
      <line x1="20" y1="88" x2="225" y2="88" stroke="#2D1B24" stroke-width="2"/>
      <line x1="20" y1="16" x2="20" y2="88" stroke="#2D1B24" stroke-width="2"/>
      <polyline points="${poly}" fill="none" stroke="#0284C7" stroke-width="3"/>
      ${dots}
    </svg>`;
  }

  function svgParallelogram(base, height) {
    return `<svg class="math-svg" viewBox="0 0 240 110" xmlns="http://www.w3.org/2000/svg">
      <polygon points="48,20 205,20 175,86 18,86" fill="#E0F2FE" stroke="#2D1B24" stroke-width="3"/>
      <line x1="48" y1="20" x2="48" y2="86" stroke="#DB2777" stroke-width="2.5" stroke-dasharray="5,4"/>
      <rect x="48" y="76" width="10" height="10" fill="none" stroke="#DB2777" stroke-width="2"/>
      <text x="56" y="58" font-size="15" font-weight="800" fill="#DB2777">高 ${height} cm</text>
      <text x="102" y="104" font-size="15" font-weight="800" fill="#2D1B24" text-anchor="middle">底 ${base} cm</text>
    </svg>`;
  }

  function svgTriangle(base, height) {
    return `<svg class="math-svg" viewBox="0 0 240 110" xmlns="http://www.w3.org/2000/svg">
      <polygon points="115,16 205,86 30,86" fill="#FCE7F3" stroke="#2D1B24" stroke-width="3"/>
      <line x1="115" y1="16" x2="115" y2="86" stroke="#0284C7" stroke-width="2.5" stroke-dasharray="5,4"/>
      <rect x="115" y="76" width="10" height="10" fill="none" stroke="#0284C7" stroke-width="2"/>
      <text x="124" y="58" font-size="15" font-weight="800" fill="#0284C7">高 ${height} cm</text>
      <text x="118" y="104" font-size="15" font-weight="800" fill="#2D1B24" text-anchor="middle">底 ${base} cm</text>
    </svg>`;
  }

  function svgTrapezoid(top, bottom, height) {
    return `<svg class="math-svg" viewBox="0 0 240 116" xmlns="http://www.w3.org/2000/svg">
      <polygon points="68,26 172,26 206,88 34,88" fill="#D1FAE5" stroke="#2D1B24" stroke-width="3"/>
      <line x1="68" y1="26" x2="68" y2="88" stroke="#7C3AED" stroke-width="2.5" stroke-dasharray="5,4"/>
      <rect x="68" y="78" width="10" height="10" fill="none" stroke="#7C3AED" stroke-width="2"/>
      <text x="120" y="18" font-size="14" font-weight="800" fill="#2D1B24" text-anchor="middle">上底 ${top} cm</text>
      <text x="76" y="62" font-size="14" font-weight="800" fill="#7C3AED">高 ${height} cm</text>
      <text x="120" y="108" font-size="14" font-weight="800" fill="#2D1B24" text-anchor="middle">下底 ${bottom} cm</text>
    </svg>`;
  }

  function svgBox(l, w, h) {
    return `<svg class="math-svg" viewBox="0 0 240 116" xmlns="http://www.w3.org/2000/svg">
      <polygon points="52,40 156,40 186,18 82,18" fill="#FEF3C7" stroke="#2D1B24" stroke-width="2.6"/>
      <rect x="52" y="40" width="104" height="54" fill="#FFEDD5" stroke="#2D1B24" stroke-width="2.6"/>
      <polygon points="156,40 186,18 186,72 156,94" fill="#FDE68A" stroke="#2D1B24" stroke-width="2.6"/>
      <text x="104" y="111" font-size="14" font-weight="800" fill="#2D1B24" text-anchor="middle">長 ${l} cm</text>
      <text x="192" y="54" font-size="14" font-weight="800" fill="#DB2777">高 ${h} cm</text>
      <text x="178" y="96" font-size="13" font-weight="800" fill="#0284C7">寬 ${w} cm</text>
    </svg>`;
  }

  function svgSector(deg, fracLabel) {
    const rad = (deg * Math.PI) / 180;
    const cx = 120, cy = 58, r = 44;
    const x2 = (cx + r * Math.cos(-rad)).toFixed(1);
    const y2 = (cy + r * Math.sin(-rad)).toFixed(1);
    const largeArc = deg > 180 ? 1 : 0;
    return `<svg class="math-svg" viewBox="0 0 240 114" xmlns="http://www.w3.org/2000/svg">
      <circle cx="${cx}" cy="${cy}" r="${r}" fill="#F8FAFC" stroke="#94A3B8" stroke-width="2" stroke-dasharray="4,4"/>
      <path d="M ${cx} ${cy} L ${cx + r} ${cy} A ${r} ${r} 0 ${largeArc} 0 ${x2} ${y2} Z" fill="#FCE7F3" stroke="#DB2777" stroke-width="3"/>
      <circle cx="${cx}" cy="${cy}" r="3.5" fill="#2D1B24"/>
      <text x="120" y="110" font-size="14" font-weight="800" fill="#2D1B24" text-anchor="middle">${fracLabel} 圓的扇形</text>
    </svg>`;
  }

  // =========================================================================
  // 南一版國小五年級數學完整 20 單元（五上 10 單元 ＋ 五下 10 單元）
  // =========================================================================
  const UNITS = [
    // ======================= 五上 (10 單元) =======================
    {
      id: "n5a_01",
      sem: "5a",
      unitNo: 1,
      title: "折線圖",
      sub: "判讀折線變化與相差值",
      emoji: "📈",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "折線圖怎麼看最準？",
          formula: "折線往上 = 變多／變高｜折線往下 = 變少／變低｜越陡變化越大",
          example: "例：星期二到星期三的線最斜，表示這兩天溫度變化最大！",
          steps: [
            "先看橫軸（通常是時間：月份、星期）和縱軸（數量或溫度）。",
            "比「相差多少」就用大數減小數。",
            "如果縱軸有波浪線「≈」，那是省略記號，代表跳過前面沒用到的刻度。"
          ],
          tip: "🐰 折線越陡（越直）表示變化越大，越平表示變化越小喔！"
        }
      ],
      generate() {
        const days = ["週一", "週二", "週三", "週四"];
        const base = randInt(18, 25);
        const vals = [base, base + randInt(2, 5), base + randInt(-2, 1), base + randInt(4, 8)];
        const type = randInt(0, 1);
        if (type === 0) {
          const maxV = Math.max(...vals);
          const minV = Math.min(...vals);
          const diff = maxV - minV;
          const ans = `${diff} 度`;
          const options = makeUniqueOptions(
            ans,
            [`${diff + 1} 度`, `${Math.max(1, diff - 1)} 度`, `${diff + 2} 度`],
            (k) => `${diff + k + 2} 度`
          );
          return {
            unitId: "n5a_01",
            tag: "折線圖高低差",
            question: `看折線圖：這四天的最高氣溫和最低氣溫相差幾度？`,
            svg: svgLineChart(days, vals),
            answer: ans,
            options,
            steps: [
              `步驟 1：先從折線圖找出最高點：最高氣溫是 ${maxV} 度。`,
              `步驟 2：再找出最低點：最低氣溫是 ${minV} 度。`,
              `步驟 3：兩者相減：${maxV} － ${minV} ＝ ${diff} 度！`
            ],
            tip: "🐰 看折線圖問「最高和最低相差」，只要找最高點減最低點！"
          };
        } else {
          // Find steepest change between consecutive days
          let bestIdx = 0;
          let bestDiff = -1;
          for (let i = 0; i < 3; i++) {
            const d = Math.abs(vals[i + 1] - vals[i]);
            if (d > bestDiff) {
              bestDiff = d;
              bestIdx = i;
            }
          }
          const ans = `${days[bestIdx]}到${days[bestIdx + 1]}`;
          const options = shuffle([
            `${days[0]}到${days[1]}`,
            `${days[1]}到${days[2]}`,
            `${days[2]}到${days[3]}`,
            "三天變化一樣大"
          ]);
          return {
            unitId: "n5a_01",
            tag: "折線圖變化趨勢",
            question: `看折線圖：哪相鄰兩天之間的氣溫變化最大（折線最陡）？`,
            svg: svgLineChart(days, vals),
            answer: ans,
            options,
            steps: [
              `步驟 1：算出每相鄰兩天的氣溫差：週一→週二差 ${Math.abs(vals[1] - vals[0])} 度、週二→週三差 ${Math.abs(vals[2] - vals[1])} 度、週三→週四差 ${Math.abs(vals[3] - vals[2])} 度。`,
              `步驟 2：比較差值，最大的是 ${bestDiff} 度。`,
              `步驟 3：所以變化最大的是「${ans}」！`
            ],
            tip: "🐰 不只用眼睛看斜度，動手減一減最不容易被騙！"
          };
        }
      }
    },

    {
      id: "n5a_02",
      sem: "5a",
      unitNo: 2,
      title: "因數和倍數",
      sub: "公因數、公倍數、2/3/5倍數",
      emoji: "🧩",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "最大公因數 vs. 最小公倍數",
          formula: "平分／裝袋找「最大公因數」｜每隔幾天再相遇找「最小公倍數」",
          example: "例：12 和 18 的最大公因數是 6，最小公倍數是 36。",
          steps: [
            "因數可以整除原本的數（比較小）；倍數是乘以 1,2,3...（比較大）。",
            "3 的倍數判別：全部位數相加能被 3 整除就是！"
          ],
          tip: "🐰 看到「平分最多幾盒」找公因數；看到「同時再遇到」找公倍數！"
        }
      ],
      generate() {
        const type = randInt(0, 2);
        if (type === 0) {
          const g = pick([4, 6, 8, 9, 12]);
          const pair = pick([[2, 3], [3, 4], [2, 5], [3, 5]]);
          const a = g * pair[0];
          const b = g * pair[1];
          const ans = `${g} 盒`;
          const options = makeUniqueOptions(
            ans,
            [`${g / 2} 盒`, `${g * 2} 盒`, `${pair[0] * pair[1]} 盒`],
            (k) => `${g + k + 1} 盒`
          );
          return {
            unitId: "n5a_02",
            tag: "最大公因數應用",
            question: `有 ${a} 顆草莓和 ${b} 顆藍莓，想平分裝進禮盒，每盒草莓一樣多、藍莓也一樣多，最多可以裝成幾盒？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：「平分」且找「最多幾盒」，就是找 ${a} 和 ${b} 的最大公因數。`,
              `步驟 2：${a} ＝ ${g} × ${pair[0]}，${b} ＝ ${g} × ${pair[1]}。`,
              `步驟 3：${pair[0]} 和 ${pair[1]} 不能再一起約分了，所以最多裝 ${g} 盒！`
            ],
            tip: "🐰 看到「平分、裝袋、最多分給幾人」→ 找最大公因數！"
          };
        } else if (type === 1) {
          const pair = pick([[4, 6], [6, 8], [6, 9], [4, 10], [8, 12], [6, 10]]);
          const a = pair[0], b = pair[1], L = lcm(a, b);
          const ans = `${L} 天後`;
          const options = makeUniqueOptions(
            ans,
            [`${a * b} 天後`, `${a + b} 天後`, `${L + a} 天後`],
            (k) => `${L + k * 2} 天後`
          );
          return {
            unitId: "n5a_02",
            tag: "最小公倍數應用",
            question: `小兔每 ${a} 天去一次圖書館，小熊每 ${b} 天去一次。今天兩人一起去，最快幾天後會再同時遇到？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：「每隔幾天、最快同時相遇」就是找 ${a} 和 ${b} 的最小公倍數。`,
              `步驟 2：列出 ${b} 的倍數：${b}, ${b * 2}, ${b * 3}, ${b * 4}...`,
              `步驟 3：第一個也能被 ${a} 整除的數是 ${L}，所以最快 ${L} 天後再相遇！`
            ],
            tip: "🐰 看到「同時發車、最快再相遇」→ 找最小公倍數！"
          };
        } else {
          const base = randInt(40, 120) * 3;
          const sumDigits = String(base).split("").reduce((s, c) => s + Number(c), 0);
          const ans = String(base);
          const options = shuffle([String(base), String(base + 1), String(base + 2), String(base + 4)]);
          return {
            unitId: "n5a_02",
            tag: "3 的倍數判別",
            question: `下面哪一個數是「3 的倍數」？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：判斷 3 的倍數，把所有位數的數字加起來就好！`,
              `步驟 2：檢查 ${base}：${String(base).split("").join(" ＋ ")} ＝ ${sumDigits}。`,
              `步驟 3：${sumDigits} ÷ 3 ＝ ${sumDigits / 3}（剛好整除！），所以答案是 ${base}！`
            ],
            tip: "🐰 3 的倍數超好判：全部數字加起來能被 3 整除就是了！"
          };
        }
      }
    },

    {
      id: "n5a_03",
      sem: "5a",
      unitNo: 3,
      title: "多邊形",
      sub: "三角形三邊性質、多邊形內角和",
      emoji: "🔷",
      bg: "#D1FAE5",
      border: "#059669",
      concepts: [
        {
          title: "三角形三邊長秘密",
          formula: "任意兩邊的和 ＞ 第三邊（較短兩邊加起來一定要大於最長邊！）",
          example: "例：3 cm、4 cm、8 cm 不能圍成三角形，因為 3 + 4 = 7 < 8！",
          steps: [
            "把最短的兩條邊加起來，跟最長邊比一比。",
            "一定要「嚴格大於」最長邊，等於或小於都圍不起來！"
          ],
          tip: "🐰 最快檢查法：最短兩邊相加 ＞ 最長邊，就能圍成三角形！"
        },
        {
          title: "多邊形內角和公式",
          formula: "n 邊形內角和 ＝ (n － 2) × 180°",
          example: "例：五邊形可以切成 3 個三角形 → 3 × 180° = 540°！",
          steps: [
            "三角形 ＝ 180°、四邊形 ＝ 360°、五邊形 ＝ 540°、六邊形 ＝ 720°。",
            "每多一條邊，內角和就多加一個 180°！"
          ],
          tip: "🐰 從一個頂點切三角形，邊數減 2 再乘 180° 就是內角和！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const poly = pick([
            { name: "四邊形", n: 4 },
            { name: "五邊形", n: 5 },
            { name: "六邊形", n: 6 },
            { name: "七邊形", n: 7 },
            { name: "八邊形", n: 8 }
          ]);
          const sum = (poly.n - 2) * 180;
          const ans = `${sum}°`;
          const options = makeUniqueOptions(
            ans,
            [`${poly.n * 180}°`, `${sum - 180}°`, `${sum + 180}°`],
            (k) => `${sum + k * 90}°`
          );
          return {
            unitId: "n5a_03",
            tag: "多邊形內角和",
            question: `請問一個「${poly.name}」的內角和總共是幾度？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：${poly.name}從一個頂點出發，可以切割成 (${poly.n} － 2) ＝ ${poly.n - 2} 個三角形。`,
              `步驟 2：每個三角形的內角和都是 180°。`,
              `步驟 3：所以 ${poly.name}內角和 ＝ ${poly.n - 2} × 180° ＝ ${sum}°！`
            ],
            tip: "🐰 記住公式：(邊數 － 2) × 180°，任何多邊形都能秒算！"
          };
        } else {
          // Triangle inequality: which 3 sticks can form a triangle?
          const good = pick([[4, 5, 7], [5, 6, 9], [6, 7, 10], [5, 8, 11]]);
          const bad1 = [3, 4, 8];
          const bad2 = [4, 5, 9];
          const bad3 = [2, 6, 9];
          const fmt = (a) => `${a[0]} cm、${a[1]} cm、${a[2]} cm`;
          const ans = fmt(good);
          const options = shuffle([fmt(good), fmt(bad1), fmt(bad2), fmt(bad3)]);
          return {
            unitId: "n5a_03",
            tag: "三角形三邊長性質",
            question: `下面哪一組木棒的長度「可以」圍成一個三角形？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：三角形的規則是「較短兩邊相加 ＞ 最長邊」。`,
              `步驟 2：檢查 ${ans}：${good[0]} ＋ ${good[1]} ＝ ${good[0] + good[1]}，大於最長邊 ${good[2]}！`,
              `步驟 3：其他三組較短兩邊相加都小於或等於最長邊，圍不起來，所以答案是 ${ans}！`
            ],
            tip: "🐰 較短兩邊加起來一定要「大於」最長邊（相等也不行喔）！"
          };
        }
      }
    },

    {
      id: "n5a_04",
      sem: "5a",
      unitNo: 4,
      title: "擴分、約分和通分",
      sub: "等值分數、異分母比大小",
      emoji: "🍕",
      bg: "#FEF3C7",
      border: "#D97706",
      concepts: [
        {
          title: "擴分、約分與通分比大小",
          formula: "分子分母同乘或同除一個數，分數大小不變！",
          example: "例：比 2/3 和 3/5 → 通分成 10/15 和 9/15 → 2/3 比較大。",
          steps: [
            "擴分：分子分母同時乘以相同的數。",
            "約分：分子分母同時除以公因數。",
            "比大小：先通分成同分母，再比分子誰大！"
          ],
          tip: "🐰 披薩先切一樣大片（通分），再看誰拿的片數多！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const [n, d] = pick([[2, 3], [3, 4], [2, 5], [3, 5], [4, 5], [5, 6], [5, 8]]);
          const mul = randInt(3, 7);
          const targetD = d * mul;
          const targetN = n * mul;
          const ans = String(targetN);
          const options = makeUniqueOptions(
            ans,
            [String(n + mul), String(targetN + 1), String(targetN - 1)],
            (k) => String(targetN + k + 2)
          );
          return {
            unitId: "n5a_04",
            tag: "擴分找等值分數",
            question: `擴分填空：${n}/${d} ＝ ( ？ ) / ${targetD}，請問括號裡應該填多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：分母從 ${d} 變成 ${targetD}，是乘以 ${mul}（${d} × ${mul} ＝ ${targetD}）。`,
              `步驟 2：分子也要一起乘以 ${mul}：${n} × ${mul} ＝ ${targetN}。`,
              `步驟 3：所以 ${n}/${d} ＝ ${targetN}/${targetD}，答案是 ${targetN}！`
            ],
            tip: "🐰 分子分母是雙胞胎，乘以幾倍都要一起乘！"
          };
        } else {
          const [n1, d1, n2, d2] = pick([
            [2, 3, 3, 5], [3, 4, 5, 6], [2, 5, 3, 8], [5, 6, 7, 8], [5, 8, 2, 3]
          ]);
          const L = lcm(d1, d2);
          const c1 = n1 * (L / d1), c2 = n2 * (L / d2);
          const bigger = c1 > c2 ? `${n1}/${d1}` : `${n2}/${d2}`;
          const options = shuffle([`${n1}/${d1}`, `${n2}/${d2}`, "兩個一樣大", "無法比較"]);
          return {
            unitId: "n5a_04",
            tag: "異分母比大小",
            question: `小美吃了 ${n1}/${d1} 盒蛋糕，小華吃了 ${n2}/${d2} 盒蛋糕，哪個分數比較大？`,
            answer: bigger,
            options,
            steps: [
              `步驟 1：先找分母 ${d1} 和 ${d2} 的最小公倍數 ${L} 來通分。`,
              `步驟 2：${n1}/${d1} ＝ ${c1}/${L}；${n2}/${d2} ＝ ${c2}/${L}。`,
              `步驟 3：比較分子：${c1} ${c1 > c2 ? "＞" : "＜"} ${c2}，所以 ${bigger} 比較大！`
            ],
            tip: "🐰 分母不同不能直接比，先通分成同分母就一看就懂！"
          };
        }
      }
    },

    {
      id: "n5a_05",
      sem: "5a",
      unitNo: 5,
      title: "線對稱圖形",
      sub: "對稱軸數量、對稱點邊角",
      emoji: "🦋",
      bg: "#EDE9FE",
      border: "#7C3AED",
      concepts: [
        {
          title: "常見圖形有幾條對稱軸？",
          formula: "正方形 4 條｜長方形 2 條｜正三角形 3 條｜圓形 無限多條｜一般平行四邊形 0 條",
          example: "例：蝴蝶對摺後左右完全重合，中間的摺線就是「對稱軸」。",
          steps: [
            "沿著一條直線對摺，兩邊能「完全重合」就是線對稱圖形。",
            "特別陷阱：一般平行四邊形對摺無法重合，所以有 0 條對稱軸！"
          ],
          tip: "🐰 正 n 邊形就有 n 條對稱軸；但一般平行四邊形是 0 條，超愛考！"
        }
      ],
      generate() {
        const items = [
          { name: "正方形", axes: "4 條", why: "上下對摺、左右對摺，加上兩條斜對角線，共有 4 條對稱軸！" },
          { name: "長方形（非正方形）", axes: "2 條", why: "只有上下對摺、左右對摺這 2 條（斜對角線對摺不會重合喔）！" },
          { name: "正三角形", axes: "3 條", why: "從 3 個頂點往對邊中點對摺，共有 3 條對稱軸！" },
          { name: "正五邊形", axes: "5 條", why: "正 n 邊形就有 n 條對稱軸，所以正五邊形有 5 條！" },
          { name: "一般平行四邊形", axes: "0 條", why: "不管怎麼對摺，兩邊都無法完全重合，所以它不是線對稱圖形（0 條）！" },
          { name: "圓形", axes: "無限多條", why: "任何一條通過圓心的直徑都是對稱軸，所以有無限多條！" }
        ];
        const target = pick(items);
        const ans = target.axes;
        const options = makeUniqueOptions(
          ans,
          ["0 條", "2 條", "3 條", "4 條", "5 條", "無限多條"].filter((x) => x !== ans),
          (k) => `${k} 條`
        );
        return {
          unitId: "n5a_05",
          tag: "線對稱軸數量",
          question: `請問「${target.name}」有幾條對稱軸？`,
          answer: ans,
          options,
          steps: [
            `步驟 1：想想看把「${target.name}」沿著直線對摺，哪幾條摺線能讓兩邊完全重合。`,
            `步驟 2：${target.why}`,
            `步驟 3：所以「${target.name}」共有 ${ans} 對稱軸！`
          ],
          tip: "🐰 最常考的兩大陷阱：長方形只有 2 條、一般平行四邊形是 0 條！"
        };
      }
    },

    {
      id: "n5a_06",
      sem: "5a",
      unitNo: 6,
      title: "異分母分數的加減",
      sub: "通分加減與化成最簡分數",
      emoji: "🍰",
      bg: "#FFE4E6",
      border: "#E11D48",
      concepts: [
        {
          title: "異分母加減三步驟",
          formula: "1. 先通分 → 2. 分母不動算分子 → 3. 約分到最簡",
          example: "例：1/2 + 1/6 = 3/6 + 1/6 = 4/6 = 2/3。",
          steps: [
            "千萬不能把分母直接相加減！",
            "先通分成相同分母，再把分子相加或相減。",
            "最後檢查能不能約分或化成帶分數。"
          ],
          tip: "🐰 口訣：分母不同先通分，分母不動算分子！"
        }
      ],
      generate() {
        const isAdd = randInt(0, 1) === 0;
        const [n1, d1, n2, d2] = pick([
          [1, 2, 1, 3], [1, 2, 1, 4], [2, 3, 1, 4], [3, 4, 1, 6],
          [2, 3, 1, 6], [3, 5, 1, 2], [5, 6, 1, 4], [3, 4, 2, 5]
        ]);
        const L = lcm(d1, d2);
        const a1 = n1 * (L / d1), a2 = n2 * (L / d2);
        const bigN = Math.max(a1, a2), smallN = Math.min(a1, a2);
        const resN = isAdd ? a1 + a2 : bigN - smallN;
        const ans = fmtFrac(resN, L);
        const options = makeUniqueOptions(
          ans,
          [fmtFrac(isAdd ? n1 + n2 : Math.abs(n1 - n2) || 1, d1 + d2), fmtFrac(resN + 1, L), fmtFrac(Math.max(1, resN - 1), L)],
          (k) => fmtFrac(resN + k + 1, L)
        );
        const leftStr = isAdd ? `${n1}/${d1}` : (a1 >= a2 ? `${n1}/${d1}` : `${n2}/${d2}`);
        const rightStr = isAdd ? `${n2}/${d2}` : (a1 >= a2 ? `${n2}/${d2}` : `${n1}/${d1}`);
        const opChar = isAdd ? "＋" : "－";
        const stepN1 = isAdd ? a1 : bigN, stepN2 = isAdd ? a2 : smallN;
        return {
          unitId: "n5a_06",
          tag: isAdd ? "異分母分數加法" : "異分母分數減法",
          question: `算算看：${leftStr} ${opChar} ${rightStr} ＝ ？（化成最簡分數）`,
          answer: ans,
          options,
          steps: [
            `步驟 1：分母 ${d1} 和 ${d2} 的最小公倍數是 ${L}，先通分。`,
            `步驟 2：${leftStr} ＝ ${stepN1}/${L}，${rightStr} ＝ ${stepN2}/${L}。`,
            `步驟 3：分母保持 ${L}，分子相${isAdd ? "加" : "減"}得 ${resN}/${L}${ans !== `${resN}/${L}` ? `，化簡就是 ${ans}` : ""}！`
          ],
          tip: "🐰 分母絕對不能直接加減！記得先通分再約分！"
        };
      }
    },

    {
      id: "n5a_07",
      sem: "5a",
      unitNo: 7,
      title: "整數四則計算",
      sub: "先乘除後加減、分配律巧算",
      emoji: "🧮",
      bg: "#FFEDD5",
      border: "#EA580C",
      concepts: [
        {
          title: "四則運算與分配律",
          formula: "括號 ( ) 最先算 → 先乘除 → 後加減｜a×c + b×c = (a+b)×c",
          example: "例：34 × 8 + 66 × 8 = (34 + 66) × 8 = 100 × 8 = 800！",
          steps: [
            "括號最大優先算，沒有括號就先乘除、後加減。",
            "連除兩數 ＝ 除以兩數的積（例如 360 ÷ 4 ÷ 9 = 360 ÷ 36 = 10）。"
          ],
          tip: "🐰 看到相同乘數提出來湊 100，算得又快又不容易錯！"
        }
      ],
      generate() {
        const type = randInt(0, 2);
        if (type === 0) {
          const b = randInt(3, 9), c = randInt(4, 9), prod = b * c;
          const a = randInt(prod + 10, prod + 60);
          const ansVal = a - prod;
          const options = makeUniqueOptions(
            String(ansVal),
            [String((a - b) * c), String(ansVal + 10), String(Math.max(1, ansVal - 10))],
            (k) => String(ansVal + k * 3)
          );
          return {
            unitId: "n5a_07",
            tag: "先乘除後加減",
            question: `算算看：${a} － ${b} × ${c} ＝ ？`,
            answer: String(ansVal),
            options,
            steps: [
              `步驟 1：規則是「先乘除，後加減」。`,
              `步驟 2：先算乘法：${b} × ${c} ＝ ${prod}。`,
              `步驟 3：再算減法：${a} － ${prod} ＝ ${ansVal}！`
            ],
            tip: "🐰 千萬不要從左邊先減，乘法比減法更優先！"
          };
        } else if (type === 1) {
          const a = pick([27, 34, 42, 63, 76, 81]);
          const b = 100 - a;
          const c = randInt(6, 15);
          const ansVal = 100 * c;
          const options = makeUniqueOptions(
            String(ansVal),
            [String(ansVal + c), String(ansVal - c), String(10 * c)],
            (i) => String(ansVal + i * 10)
          );
          return {
            unitId: "n5a_07",
            tag: "分配律巧算",
            question: `用分配律巧算：${a} × ${c} ＋ ${b} × ${c} ＝ ？`,
            answer: String(ansVal),
            options,
            steps: [
              `步驟 1：前後都有共同的「× ${c}」，把它提出來變成 (${a} ＋ ${b}) × ${c}。`,
              `步驟 2：括號內 ${a} ＋ ${b} 剛好湊成 100！`,
              `步驟 3：100 × ${c} ＝ ${ansVal}，瞬間算出來！`
            ],
            tip: "🐰 看到相同乘數就提出來湊 100 或 1000！"
          };
        } else {
          // Chained division: (k * 100) / 4 / 25
          const k = randInt(3, 18);
          const total = k * 100;
          const ans = String(k);
          const options = makeUniqueOptions(
            ans,
            [String(k * 10), String(k * 4), String(k + 5)],
            (i) => String(k + i * 2)
          );
          return {
            unitId: "n5a_07",
            tag: "連除巧算",
            question: `巧算連除：${total} ÷ 4 ÷ 25 ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：連續除以兩個數，等於「除以這兩個數相乘的積」！`,
              `步驟 2：先算 4 × 25 ＝ 100。`,
              `步驟 3：再算 ${total} ÷ 100 ＝ ${k}，輕鬆秒殺！`
            ],
            tip: "🐰 看到 ÷ 4 ÷ 25 或 ÷ 8 ÷ 125，先把後面兩個除數乘起來！"
          };
        }
      }
    },

    {
      id: "n5a_08",
      sem: "5a",
      unitNo: 8,
      title: "平面圖形的面積",
      sub: "平行四邊形、三角形、梯形",
      emoji: "📐",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "三大面積公式一次記牢",
          formula: "平行四邊形 = 底×高｜三角形 = 底×高÷2｜梯形 = (上底+下底)×高÷2",
          example: "例：上底 4、下底 8、高 6 的梯形 = (4+8)×6÷2 = 36 平方公分。",
          steps: [
            "平行四邊形直接底 × 高（不用 ÷ 2）。",
            "三角形跟梯形都要記得最後 ÷ 2！"
          ],
          tip: "🐰 算三角形跟梯形面積，最後一定要檢查有沒有 ÷ 2！"
        }
      ],
      generate() {
        const shape = randInt(0, 2);
        if (shape === 0) {
          const base = randInt(6, 16), height = randInt(4, 12), area = base * height;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(ans, [`${area / 2} 平方公分`, `${(base + height) * 2} 平方公分`, `${area + base} 平方公分`], (k) => `${area + k * 4} 平方公分`);
          return {
            unitId: "n5a_08",
            tag: "平行四邊形面積",
            question: `看圖算面積：平行四邊形底 ${base} cm、高 ${height} cm，面積是多少？`,
            svg: svgParallelogram(base, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：平行四邊形面積 ＝ 底 × 高。`,
              `步驟 2：${base} × ${height} ＝ ${area}。`,
              `步驟 3：答案是 ${area} 平方公分！`
            ],
            tip: "🐰 平行四邊形面積 ＝ 底 × 高（不用 ÷ 2 喔！）"
          };
        } else if (shape === 1) {
          const base = randInt(3, 9) * 2, height = randInt(5, 13), area = (base * height) / 2;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(ans, [`${base * height} 平方公分`, `${base + height} 平方公分`, `${area + height} 平方公分`], (k) => `${area + k * 3} 平方公分`);
          return {
            unitId: "n5a_08",
            tag: "三角形面積",
            question: `看圖算面積：三角形底 ${base} cm、高 ${height} cm，面積是多少？`,
            svg: svgTriangle(base, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：三角形面積 ＝ 底 × 高 ÷ 2。`,
              `步驟 2：先算 ${base} × ${height} ＝ ${base * height}。`,
              `步驟 3：再除以 2：${base * height} ÷ 2 ＝ ${area} 平方公分！`
            ],
            tip: "🐰 三角形是平行四邊形的一半，一定要記得 ÷ 2！"
          };
        } else {
          const top = randInt(4, 10), bottom = top + randInt(2, 8), height = randInt(2, 6) * 2;
          const area = ((top + bottom) * height) / 2;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(ans, [`${(top + bottom) * height} 平方公分`, `${top * bottom} 平方公分`, `${area + height} 平方公分`], (k) => `${area + k * 4} 平方公分`);
          return {
            unitId: "n5a_08",
            tag: "梯形面積",
            question: `看圖算面積：梯形上底 ${top} cm、下底 ${bottom} cm、高 ${height} cm，面積是多少？`,
            svg: svgTrapezoid(top, bottom, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：梯形面積 ＝ (上底 ＋ 下底) × 高 ÷ 2。`,
              `步驟 2：先算上底 ＋ 下底：${top} ＋ ${bottom} ＝ ${top + bottom}。`,
              `步驟 3：${top + bottom} × ${height} ÷ 2 ＝ ${area} 平方公分！`
            ],
            tip: "🐰 梯形口訣：上底加下底，乘高除以二！"
          };
        }
      }
    },

    {
      id: "n5a_09",
      sem: "5a",
      unitNo: 9,
      title: "時間的乘除",
      sub: "60 進位時間乘法與除法",
      emoji: "⏱️",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "時間計算是 60 進位",
          formula: "1 日 = 24 小時｜1 小時 = 60 分鐘｜1 分鐘 = 60 秒",
          example: "例：1 時 25 分 × 3 = 3 時 75 分 = 4 時 15 分。",
          steps: [
            "乘法：時、分分開乘，分鐘滿 60 就進位 1 小時。",
            "除法：可以先全部換成分鐘再除，最不容易算錯！"
          ],
          tip: "🐰 時間不是 100 進位，滿 60 分就要進位給小時喔！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const h = randInt(1, 2), m = pick([20, 25, 35, 40, 45]), times = randInt(2, 4);
          const rawH = h * times, rawM = m * times;
          const carryH = Math.floor(rawM / 60), finalH = rawH + carryH, finalM = rawM % 60;
          const ans = finalM === 0 ? `${finalH} 小時` : `${finalH} 小時 ${finalM} 分鐘`;
          const options = makeUniqueOptions(
            ans,
            [`${rawH} 小時 ${rawM} 分鐘`, `${finalH + 1} 小時 ${finalM} 分鐘`, `${finalH} 小時 ${(finalM + 15) % 60} 分鐘`],
            (k) => `${finalH + k} 小時 10 分鐘`
          );
          return {
            unitId: "n5a_09",
            tag: "時間乘法（60進位）",
            question: `做一個手工蛋糕需要 ${h} 小時 ${m} 分鐘，連續做 ${times} 個相同的蛋糕，共需要多少時間？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：時和分分開乘以 ${times}：${h} × ${times} ＝ ${rawH} 小時，${m} × ${times} ＝ ${rawM} 分鐘。`,
              `步驟 2：${rawM} 分鐘滿 60 進位成 ${carryH} 小時又 ${finalM} 分鐘。`,
              `步驟 3：${rawH} ＋ ${carryH} ＝ ${finalH} 小時，共需 ${ans}！`
            ],
            tip: "🐰 分鐘只要滿 60 就要進位 1 小時喔！"
          };
        } else {
          // Time division
          const eachMin = pick([25, 35, 40, 45, 50]);
          const count = randInt(3, 5);
          const totalMin = eachMin * count;
          const th = Math.floor(totalMin / 60), tm = totalMin % 60;
          const ans = `${eachMin} 分鐘`;
          const options = makeUniqueOptions(
            ans,
            [`${eachMin + 5} 分鐘`, `${eachMin - 5} 分鐘`, `${eachMin + 10} 分鐘`],
            (k) => `${eachMin + k * 3} 分鐘`
          );
          return {
            unitId: "n5a_09",
            tag: "時間除法",
            question: `姐姐練鋼琴花了 ${th} 小時 ${tm} 分鐘，剛好彈完 ${count} 首一樣長的曲子，平均每首花幾分鐘？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先把 ${th} 小時 ${tm} 分鐘全部換成分鐘：${th} × 60 ＋ ${tm} ＝ ${totalMin} 分鐘。`,
              `步驟 2：平分成 ${count} 首：${totalMin} ÷ ${count} ＝ ${eachMin}。`,
              `步驟 3：所以平均每首花 ${eachMin} 分鐘！`
            ],
            tip: "🐰 時間除法先全部換成「分鐘」再除，又快又不容易錯！"
          };
        }
      }
    },

    {
      id: "n5a_10",
      sem: "5a",
      unitNo: 10,
      title: "正方體和長方體的表面積",
      sub: "6 個面的面積總和",
      emoji: "🎁",
      bg: "#D1FAE5",
      border: "#059669",
      concepts: [
        {
          title: "表面積 ＝ 包裝紙要多大張！",
          formula: "正方體表面積 = 邊長×邊長×6｜長方體 = (長×寬 + 寬×高 + 高×長) × 2",
          example: "例：邊長 5 cm 正方體表面積 = 5 × 5 × 6 = 150 平方公分。",
          steps: [
            "長方體有 6 個面：上下面一樣、前後面一樣、左右面一樣！",
            "先算 3 種不同的面加起來，最後再 × 2 就是 6 個面的總表面積。"
          ],
          tip: "🐰 體積是「裡面裝多少」，表面積是「外面包幾張包裝紙（6 個面）」！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const s = randInt(4, 10);
          const oneFace = s * s;
          const surf = oneFace * 6;
          const ans = `${surf} 平方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${s * s * s} 平方公分`, `${oneFace * 4} 平方公分`, `${s * 12} 平方公分`],
            (k) => `${surf + k * 6} 平方公分`
          );
          return {
            unitId: "n5a_10",
            tag: "正方體表面積",
            question: `一個邊長 ${s} 公分的正方體禮物盒，外面全部貼滿包裝紙，表面積是多少平方公分？`,
            svg: svgBox(s, s, s),
            answer: ans,
            options,
            steps: [
              `步驟 1：先算其中 1 個正方形面的面積：${s} × ${s} ＝ ${oneFace} 平方公分。`,
              `步驟 2：正方體有 6 個完全一樣的面。`,
              `步驟 3：${oneFace} × 6 ＝ ${surf}，所以表面積是 ${surf} 平方公分！`
            ],
            tip: "🐰 正方體表面積 ＝ 邊長 × 邊長 × 6（不要跟體積搞混囉！）"
          };
        } else {
          const l = randInt(6, 10), w = randInt(4, 7), h = randInt(3, 5);
          const f1 = l * w, f2 = w * h, f3 = l * h;
          const half = f1 + f2 + f3;
          const surf = half * 2;
          const ans = `${surf} 平方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${half} 平方公分`, `${l * w * h} 平方公分`, `${surf + 20} 平方公分`],
            (k) => `${surf + k * 4} 平方公分`
          );
          return {
            unitId: "n5a_10",
            tag: "長方體表面積",
            question: `看圖算表面積：長 ${l} cm、寬 ${w} cm、高 ${h} cm 的長方體，表面積是多少？`,
            svg: svgBox(l, w, h),
            answer: ans,
            options,
            steps: [
              `步驟 1：算出 3 種不同的面：長×寬＝${f1}、寬×高＝${f2}、長×高＝${f3}。`,
              `步驟 2：三個面加起來：${f1} ＋ ${f2} ＋ ${f3} ＝ ${half}。`,
              `步驟 3：每種面各有 2 個，所以乘以 2：${half} × 2 ＝ ${surf} 平方公分！`
            ],
            tip: "🐰 長方體表面積：(長×寬 ＋ 寬×高 ＋ 長×高) × 2！"
          };
        }
      }
    },

    // ======================= 五下 (10 單元) =======================
    {
      id: "n5b_01",
      sem: "5b",
      unitNo: 1,
      title: "分數的計算",
      sub: "分數乘法與分數除以整數",
      emoji: "🍓",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "分數乘法 & 分數除以整數",
          formula: "分數 × 分數 = (分子×分子)/(分母×分母)｜分數 ÷ 整數 = 分母 × 整數",
          example: "例：2/3 × 3/5 = 6/15 = 2/5；3/4 ÷ 2 = 3/(4×2) = 3/8。",
          steps: [
            "分數相乘：分子乘分子、分母乘分母（先交叉約分數字更小！）。",
            "分數除以整數：等於乘以這個整數分之一（直接把分母乘以除數）。"
          ],
          tip: "🐰 分數乘法先約分再乘最輕鬆；分數除以整數就是把分母變大！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const [n1, d1, n2, d2] = pick([
            [2, 3, 3, 5], [3, 4, 2, 5], [4, 5, 5, 8], [2, 7, 7, 10], [3, 8, 4, 9]
          ]);
          const ans = fmtFrac(n1 * n2, d1 * d2);
          const options = makeUniqueOptions(
            ans,
            [fmtFrac(n1 + n2, d1 + d2), fmtFrac(n1 * d2, d1 * n2), fmtFrac(n1 * n2 + 1, d1 * d2)],
            (k) => fmtFrac(n1 * n2 + k, d1 * d2)
          );
          return {
            unitId: "n5b_01",
            tag: "分數乘法",
            question: `算算看：${n1}/${d1} × ${n2}/${d2} ＝ ？（化成最簡分數）`,
            answer: ans,
            options,
            steps: [
              `步驟 1：分數相乘規則是「分子 × 分子，分母 × 分母」。`,
              `步驟 2：分子 ${n1} × ${n2} ＝ ${n1 * n2}，分母 ${d1} × ${d2} ＝ ${d1 * d2}，得到 ${n1 * n2}/${d1 * d2}。`,
              `步驟 3：約分成最簡分數就是 ${ans}！`
            ],
            tip: "🐰 分數乘法直接上乘上、下乘下，再約分到最簡！"
          };
        } else {
          const [n, d] = pick([[3, 4], [4, 5], [2, 3], [5, 6], [3, 5]]);
          const k = pick([2, 3, 4]);
          const ans = fmtFrac(n, d * k);
          const options = makeUniqueOptions(
            ans,
            [fmtFrac(n * k, d), fmtFrac(n, d + k), fmtFrac(n + 1, d * k)],
            (i) => fmtFrac(n + i, d * k)
          );
          return {
            unitId: "n5b_01",
            tag: "分數除以整數",
            question: `把 ${n}/${d} 公升的果汁平分給 ${k} 個人，每人分到幾公升？`,
            answer: `${ans} 公升`,
            options: options.map((x) => `${x} 公升`),
            steps: [
              `步驟 1：平分要用除法：${n}/${d} ÷ ${k}。`,
              `步驟 2：分數除以整數 ${k}，等於分母乘以 ${k}：${n} / (${d} × ${k}) ＝ ${n}/${d * k}。`,
              `步驟 3：約分後每人分到 ${ans} 公升！`
            ],
            tip: "🐰 分數 ÷ 整數 ＝ 分子不變、分母乘以除數！"
          };
        }
      }
    },

    {
      id: "n5b_02",
      sem: "5b",
      unitNo: 2,
      title: "數的十進位結構",
      sub: "多位小數、位值與十進位關係",
      emoji: "🔢",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "十進位家族：左大 10 倍、右小 1/10",
          formula: "千分位(0.001) ←×10→ 百分位(0.01) ←×10→ 十分位(0.1) ←×10→ 個位(1)",
          example: "例：3.408 裡的 8 在千分位，代表 0.008；相鄰位值相差 10 倍。",
          steps: [
            "小數點往右依序是：十分位、百分位、千分位。",
            "小數加減時小數點對齊、空位補 0！"
          ],
          tip: "🐰 每往左一格變 10 倍，每往右一格變原來的 1/10！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const d1 = randInt(1, 9), d2 = randInt(0, 9), d3 = randInt(1, 9), d4 = randInt(1, 9);
          const numStr = `${d1}.${d2}${d3}${d4}`;
          const ask = pick([
            { name: "十分位", digit: d2, val: `0.${d2}` },
            { name: "百分位", digit: d3, val: `0.0${d3}` },
            { name: "千分位", digit: d4, val: `0.00${d4}` }
          ]);
          const ans = String(ask.digit);
          const options = makeUniqueOptions(ans, [String(d1), String(d2), String(d3), String(d4)], (k) => String((ask.digit + k) % 10));
          return {
            unitId: "n5b_02",
            tag: "多位小數位值",
            question: `在小數 ${numStr} 中，「${ask.name}」的數字是多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：找到小數點往右數：第 1 位十分位是 ${d2}、第 2 位百分位是 ${d3}、第 3 位千分位是 ${d4}。`,
              `步驟 2：題目問的是「${ask.name}」。`,
              `步驟 3：所以答案是 ${ans}（表示 ${ask.val}）！`
            ],
            tip: "🐰 小數點往右唸口訣：十分位 → 百分位 → 千分位！"
          };
        } else {
          const a = randInt(120, 750) * 10 + randInt(1, 9);
          const b = randInt(12, 45) * 100 + randInt(1, 9) * 10;
          const sum = a + b;
          const sa = fmtDec(a, 3), sb = fmtDec(b, 3), ans = fmtDec(sum, 3);
          const options = makeUniqueOptions(ans, [fmtDec(sum + 100, 3), fmtDec(sum - 10, 3), fmtDec(sum + 10, 3)], (k) => fmtDec(sum + k * 20, 3));
          return {
            unitId: "n5b_02",
            tag: "多位小數加法",
            question: `算算看：${sa} ＋ ${sb} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先把兩個數的小數點上下對齊，把 ${sb} 補 0 變成 ${(b / 1000).toFixed(3)}。`,
              `步驟 2：從最右邊千分位開始相加得 ${sum}。`,
              `步驟 3：把小數點對齊點下來，答案是 ${ans}！`
            ],
            tip: "🐰 小數加減記口訣：小數點排排站，位數不夠就補 0！"
          };
        }
      }
    },

    {
      id: "n5b_03",
      sem: "5b",
      unitNo: 3,
      title: "小數的乘法",
      sub: "小數相乘與積的大小關係",
      emoji: "🛒",
      bg: "#FFEDD5",
      border: "#EA580C",
      concepts: [
        {
          title: "小數乘法兩大重點",
          formula: "1. 先當整數乘再點小數點｜2. 乘數 > 1 積變大、乘數 < 1 積變小",
          example: "例：1.2 × 0.4 → 12 × 4 = 48 → 共 2 位小數 → 0.48（比 1.2 小！）",
          steps: [
            "先當整數相乘，再數兩個數的小數點後面總共有幾位，從右點回去。",
            "不用算也能比大小：乘以比 1 小的數（如 0.8），結果會比原本更小！"
          ],
          tip: "🐰 乘以 0.幾 反而會「變小」，這是五年級超愛考的觀念題！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const a = randInt(12, 45), b = randInt(3, 9), prod = a * b;
          const sa = fmtDec(a, 1), sb = fmtDec(b, 1), ans = fmtDec(prod, 2);
          const options = makeUniqueOptions(ans, [fmtDec(prod, 1), fmtDec(prod, 3), fmtDec(prod + 10, 2)], (k) => fmtDec(prod + k * 5, 2));
          return {
            unitId: "n5b_03",
            tag: "小數乘法計算",
            question: `算算看：${sa} × ${sb} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先當整數乘：${a} × ${b} ＝ ${prod}。`,
              `步驟 2：數小數位數：${sa} 有 1 位，${sb} 有 1 位，共 2 位小數。`,
              `步驟 3：從 ${prod} 右邊往左數 2 位點小數點，就是 ${ans}！`
            ],
            tip: "🐰 小數乘法看「總共有幾位小數」，從右往左數就對了！"
          };
        } else {
          const base = pick(["4.8", "6.5", "12.4", "9.2"]);
          const mul = pick(["0.75", "0.8", "0.95", "1.05", "1.2"]);
          const isBigger = parseFloat(mul) > 1;
          const ans = isBigger ? `比 ${base} 大` : `比 ${base} 小`;
          const options = shuffle([`比 ${base} 大`, `比 ${base} 小`, `等於 ${base}`, "無法判斷"]);
          return {
            unitId: "n5b_03",
            tag: "積與被乘數的關係",
            question: `不用真的算出來！請問 ${base} × ${mul} 的答案會比 ${base} 大還是小？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：只看後面的乘數「${mul}」跟 1 比大小。`,
              `步驟 2：因為 ${mul} ${isBigger ? "＞" : "＜"} 1，乘起來的結果會${isBigger ? "變大" : "變小"}。`,
              `步驟 3：所以 ${base} × ${mul} 一定「${ans}」！`
            ],
            tip: "🐰 乘數 ＞ 1 積變大；乘數 ＜ 1 積變小；乘數 ＝ 1 積不變！"
          };
        }
      }
    },

    {
      id: "n5b_04",
      sem: "5b",
      unitNo: 4,
      title: "扇形",
      sub: "認識扇形與圓心角度計算",
      emoji: "🥧",
      bg: "#FEF3C7",
      border: "#D97706",
      concepts: [
        {
          title: "扇形圓心角秒算秘訣",
          formula: "一個圓 ＝ 360°｜幾分之幾圓的圓心角 ＝ 360° × 分數",
          example: "例：1/4 圓 = 360° ÷ 4 = 90°；1/6 圓 = 360° ÷ 6 = 60°！",
          steps: [
            "扇形是由「兩條半徑」和「一段圓弧」圍成的圖形（像切開的披薩）。",
            "記住常考角度：1/2 圓=180°、1/3 圓=120°、1/4 圓=90°、1/6 圓=60°、1/8 圓=45°！"
          ],
          tip: "🐰 一整圈永遠是 360°，問幾分之幾圓就用 360° 去乘它！"
        }
      ],
      generate() {
        const item = pick([
          { frac: "1/2", deg: 180 },
          { frac: "1/3", deg: 120 },
          { frac: "1/4", deg: 90 },
          { frac: "1/5", deg: 72 },
          { frac: "1/6", deg: 60 },
          { frac: "1/8", deg: 45 },
          { frac: "1/9", deg: 40 },
          { frac: "1/10", deg: 36 },
          { frac: "3/4", deg: 270 }
        ]);
        const ans = `${item.deg}°`;
        const options = makeUniqueOptions(
          ans,
          [`${Math.round(item.deg / 2)}°`, `${Math.min(360, item.deg + 30)}°`, `${Math.max(15, item.deg - 15)}°`],
          (k) => `${item.deg + k * 10}°`
        );
        return {
          unitId: "n5b_04",
          tag: "扇形圓心角",
          question: `看圖算圓心角：一個「${item.frac} 圓」的扇形，它的圓心角是幾度？`,
          svg: svgSector(item.deg, item.frac),
          answer: ans,
          options,
          steps: [
            `步驟 1：一整圈圓形的圓心角是 360°。`,
            `步驟 2：${item.frac} 圓的圓心角 ＝ 360° × ${item.frac}。`,
            `步驟 3：算出來就是 ${item.deg}°！`
          ],
          tip: "🐰 整個圓 ＝ 360°，用 360° 乘上分數就是圓心角度數！"
        };
      }
    },

    {
      id: "n5b_05",
      sem: "5b",
      unitNo: 5,
      title: "體積",
      sub: "長方體體積、立方公尺換算",
      emoji: "📦",
      bg: "#EDE9FE",
      border: "#7C3AED",
      concepts: [
        {
          title: "體積公式與立方公尺換算",
          formula: "長方體 = 長×寬×高｜1 立方公尺 (m³) = 1,000,000 立方公分 (cm³)",
          example: "例：1 公尺 = 100 公分 → 100 × 100 × 100 = 1,000,000 cm³！",
          steps: [
            "長 × 寬是底層有幾塊小積木，再 × 高（疊幾層）就是總體積。",
            "1 立方公尺換立方公分有 6 個 0（一百萬）！"
          ],
          tip: "🐰 1 m³ ＝ 100 × 100 × 100 ＝ 1,000,000 cm³，小心別少寫 0！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const l = randInt(5, 12), w = randInt(3, 8), h = randInt(3, 7), vol = l * w * h;
          const ans = `${vol} 立方公分`;
          const options = makeUniqueOptions(ans, [`${l * w} 立方公分`, `${(l + w + h) * 4} 立方公分`, `${vol + l * w} 立方公分`], (k) => `${vol + k * 6} 立方公分`);
          return {
            unitId: "n5b_05",
            tag: "長方體體積",
            question: `看圖算體積：長 ${l} cm、寬 ${w} cm、高 ${h} cm 的紙盒，體積是多少？`,
            svg: svgBox(l, w, h),
            answer: ans,
            options,
            steps: [
              `步驟 1：長方體體積 ＝ 長 × 寬 × 高。`,
              `步驟 2：底層 ${l} × ${w} ＝ ${l * w}。`,
              `步驟 3：再乘以高 ${h}：${l * w} × ${h} ＝ ${vol} 立方公分！`
            ],
            tip: "🐰 想像疊積木：底層幾塊 × 疊幾層 ＝ 總體積！"
          };
        } else {
          const m3 = pick([2, 3, 4, 5, 6]);
          const ans = `${m3 * 1000000} 立方公分`;
          const options = shuffle([
            `${m3 * 1000000} 立方公分`,
            `${m3 * 10000} 立方公分`,
            `${m3 * 1000} 立方公分`,
            `${m3 * 100} 立方公分`
          ]);
          return {
            unitId: "n5b_05",
            tag: "立方公尺換算",
            question: `一個大貨櫃的體積是 ${m3} 立方公尺，請問等於多少立方公分？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：因為 1 公尺 ＝ 100 公分，所以 1 立方公尺 ＝ 100 × 100 × 100 ＝ 1000000 立方公分（6 個 0）。`,
              `步驟 2：${m3} 立方公尺就是 ${m3} × 1000000。`,
              `步驟 3：答案是 ${m3 * 1000000} 立方公分！`
            ],
            tip: "🐰 1 立方公尺 ＝ 1000000 立方公分（記住後面有 6 個 0）！"
          };
        }
      }
    },

    {
      id: "n5b_06",
      sem: "5b",
      unitNo: 6,
      title: "整數、小數除以整數",
      sub: "小數除法與分數小數互換",
      emoji: "➗",
      bg: "#FFE4E6",
      border: "#E11D48",
      concepts: [
        {
          title: "小數除以整數 & 常用分數小數互換",
          formula: "1/2 = 0.5｜1/4 = 0.25｜3/4 = 0.75｜1/5 = 0.2｜1/8 = 0.125",
          example: "例：3 ÷ 4 = 3/4 = 0.75；12.6 ÷ 3 = 4.2。",
          steps: [
            "小數除以整數：商的小數點要和被除數的小數點上下對齊！",
            "分數換小數：直接用「分子 ÷ 分母」就算出來了！"
          ],
          tip: "🐰 背熟 1/4 = 0.25、3/4 = 0.75、1/8 = 0.125，考試超省時間！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const divisor = pick([2, 4, 5, 6, 8]);
          const qInt = randInt(12, 48);
          const dividend = qInt * divisor;
          const sDiv = fmtDec(dividend, 1), ans = fmtDec(qInt, 1);
          const options = makeUniqueOptions(ans, [fmtDec(qInt, 0), fmtDec(qInt + 10, 1), fmtDec(Math.max(1, qInt - 5), 1)], (k) => fmtDec(qInt + k * 2, 1));
          return {
            unitId: "n5b_06",
            tag: "小數除以整數",
            question: `一盒餅乾重 ${sDiv} 公斤，平分裝成 ${divisor} 小包，每小包重幾公斤？`,
            answer: `${ans} 公斤`,
            options: options.map((x) => `${x} 公斤`),
            steps: [
              `步驟 1：平分要用除法：${sDiv} ÷ ${divisor}。`,
              `步驟 2：照整數直式算：${dividend} ÷ ${divisor} ＝ ${qInt}。`,
              `步驟 3：商的小數點和 ${sDiv} 對齊，所以每包重 ${ans} 公斤！`
            ],
            tip: "🐰 小數除以整數，商的小數點要跟下面被除數上下對齊！"
          };
        } else {
          const pair = pick([
            { f: "1/4", d: "0.25", wrong: ["0.4", "0.2", "0.14"] },
            { f: "3/4", d: "0.75", wrong: ["0.34", "0.7", "0.85"] },
            { f: "2/5", d: "0.4", wrong: ["0.25", "0.2", "0.5"] },
            { f: "3/5", d: "0.6", wrong: ["0.35", "0.3", "0.75"] },
            { f: "1/8", d: "0.125", wrong: ["0.8", "0.25", "0.18"] },
            { f: "3/8", d: "0.375", wrong: ["0.38", "0.35", "0.425"] }
          ]);
          const [n, den] = pair.f.split("/");
          return {
            unitId: "n5b_06",
            tag: "分數換小數",
            question: `把分數 ${pair.f} 換成小數是多少？`,
            answer: pair.d,
            options: shuffle([pair.d, ...pair.wrong]),
            steps: [
              `步驟 1：分數換成小數，就是用「分子 ÷ 分母」。`,
              `步驟 2：計算 ${n} ÷ ${den}。`,
              `步驟 3：算出結果是 ${pair.d}！`
            ],
            tip: "🐰 分數線就是除號，分子 ÷ 分母就能變成小數！"
          };
        }
      }
    },

    {
      id: "n5b_07",
      sem: "5b",
      unitNo: 7,
      title: "生活中的大單位",
      sub: "公噸、公畝、公頃、平方公里",
      emoji: "🌍",
      bg: "#D1FAE5",
      border: "#059669",
      concepts: [
        {
          title: "重量＆土地面積大單位階梯",
          formula: "1 公噸 = 1000 公斤｜1 公畝 = 100 m²｜1 公頃 = 100 公畝｜1 km² = 100 公頃",
          example: "例：3.5 公噸 = 3500 公斤；2 公頃 = 200 公畝。",
          steps: [
            "重量：1 公噸 (t) ＝ 1000 公斤 (kg)。",
            "土地面積：平方公尺 → 公畝 → 公頃 → 平方公里，每進一格都是 100 倍！"
          ],
          tip: "🐰 面積口訣：平 → 畝 → 頃 → 公里，相鄰每格差 100 倍！"
        }
      ],
      generate() {
        const sub = pick([
          {
            q: (v) => `一頭大象重 ${v} 公噸，請問是多少公斤？`,
            val: pick([2.5, 3.2, 4.8, 1.75]),
            calc: (v) => `${Math.round(v * 1000)} 公斤`,
            wrong: (v) => [`${Math.round(v * 100)} 公斤`, `${Math.round(v * 10000)} 公斤`, `${Math.round(v * 10)} 公斤`],
            steps: (v) => [
              `步驟 1：1 公噸 ＝ 1000 公斤（大換小要乘以 1000）。`,
              `步驟 2：${v} × 1000 ＝ ${Math.round(v * 1000)}。`,
              `步驟 3：所以這頭大象重 ${Math.round(v * 1000)} 公斤！`
            ],
            tip: "🐰 1 公噸 ＝ 1000 公斤，小數點往右移 3 位！"
          },
          {
            q: (v) => `一座生態公園面積是 ${v} 公頃，請問是多少公畝？`,
            val: pick([3, 5, 2.5, 4.2, 6]),
            calc: (v) => `${Math.round(v * 100)} 公畝`,
            wrong: (v) => [`${Math.round(v * 1000)} 公畝`, `${Math.round(v * 10)} 公畝`, `${Math.round(v * 10000)} 公畝`],
            steps: (v) => [
              `步驟 1：1 公頃 ＝ 100 公畝。`,
              `步驟 2：${v} × 100 ＝ ${Math.round(v * 100)}。`,
              `步驟 3：所以公園面積是 ${Math.round(v * 100)} 公畝！`
            ],
            tip: "🐰 1 公頃 ＝ 100 公畝 ＝ 10000 平方公尺！"
          }
        ]);
        const ans = sub.calc(sub.val);
        return {
          unitId: "n5b_07",
          tag: "大單位換算",
          question: sub.q(sub.val),
          answer: ans,
          options: makeUniqueOptions(ans, sub.wrong(sub.val), (k) => `${k * 100}`),
          steps: sub.steps(sub.val),
          tip: sub.tip
        };
      }
    },

    {
      id: "n5b_08",
      sem: "5b",
      unitNo: 8,
      title: "比率和百分率",
      sub: "打折、% off、命中率計算",
      emoji: "🏷️",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "打折 vs. % off 一次搞懂",
          formula: "打 8 折 = 付 80%（× 0.8）｜20% off = 減掉 20% = 付 80%！",
          example: "例：500 元外套打 8 折 = 500 × 0.8 = 400 元。",
          steps: [
            "打 75 折 ＝ 付原價的 75%（× 0.75）。",
            "30% off ＝ 便宜 30%，要付 100% - 30% = 70%（× 0.7）！"
          ],
          tip: "🐰 看到「off」要先用 100% 減掉它，才是真正要付的錢！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const price = pick([200, 300, 400, 500, 600, 800, 1000]);
          const disc = pick([
            { label: "8 折", pct: 80, mult: "0.8" },
            { label: "7 折", pct: 70, mult: "0.7" },
            { label: "75 折", pct: 75, mult: "0.75" },
            { label: "20% off", pct: 80, mult: "0.8", isOff: true, offPct: 20 },
            { label: "30% off", pct: 70, mult: "0.7", isOff: true, offPct: 30 }
          ]);
          const sale = (price * disc.pct) / 100, saved = price - sale;
          const ans = `${sale} 元`;
          const options = makeUniqueOptions(ans, [`${saved} 元`, `${sale + 50} 元`, `${Math.max(10, sale - 50)} 元`], (k) => `${sale + k * 20} 元`);
          const step1 = disc.isOff
            ? `步驟 1：「${disc.label}」是減掉 ${disc.offPct}%，所以要付 100% － ${disc.offPct}% ＝ ${disc.pct}%（× ${disc.mult}）。`
            : `步驟 1：「打 ${disc.label}」是付原價的 ${disc.pct}%（× ${disc.mult}）。`;
          return {
            unitId: "n5b_08",
            tag: "生活打折百分率",
            question: `一件原價 ${price} 元的可愛外套，週年慶特價「${disc.label}」，請問特價是多少元？`,
            answer: ans,
            options,
            steps: [
              step1,
              `步驟 2：${price} × ${disc.mult} ＝ ${sale}。`,
              `步驟 3：所以特價是 ${sale} 元（省了 ${saved} 元）！`
            ],
            tip: "🐰 打幾折就是付百分之幾十；看到 off 先用 100% 減掉再乘！"
          };
        } else {
          const total = pick([20, 25, 40, 50]);
          const hit = randInt(Math.floor(total * 0.3), Math.floor(total * 0.9));
          const pct = (hit * 100) / total;
          const cleanHit = Number.isInteger(pct) ? hit : (Math.round(pct / 5) * 5 * total) / 100;
          const cleanPct = Math.round((cleanHit * 100) / total);
          const ans = `${cleanPct}%`;
          const options = makeUniqueOptions(ans, [`${100 - cleanPct}%`, `${cleanHit}%`, `${Math.min(100, cleanPct + 10)}%`], (k) => `${Math.max(5, (cleanPct + k * 5) % 100)}%`);
          return {
            unitId: "n5b_08",
            tag: "比率換百分率",
            question: `小傑練投籃，共投了 ${total} 球，進了 ${cleanHit} 球，進球率（百分率）是多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：進球率 ＝ 進球數 ÷ 總球數 ＝ ${cleanHit}/${total}。`,
              `步驟 2：把分母擴分成 100：分子分母同乘 ${100 / total}，得到 ${cleanPct}/100。`,
              `步驟 3：${cleanPct}/100 就是 ${cleanPct}%！`
            ],
            tip: "🐰 比率變百分率，把分母變成 100（或算 部分÷全部×100%）！"
          };
        }
      }
    },

    {
      id: "n5b_09",
      sem: "5b",
      unitNo: 9,
      title: "容積和容量",
      sub: "水箱容積、公升與毫升換算",
      emoji: "💧",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "容積與水量的黃金等式",
          formula: "1 立方公分 (cm³) = 1 毫升 (mL)｜1000 cm³ = 1 公升 (L)",
          example: "例：裡面空間 2500 cm³ 的水箱，裝滿水就是 2.5 公升！",
          steps: [
            "算容積要用容器「裡面」的長、寬、高相乘。",
            "立方公分換公升：直接除以 1000（小數點往左移 3 位）！"
          ],
          tip: "🐰 1 cm³ ＝ 1 mL，1000 cm³ ＝ 1 公升，段考必考！"
        }
      ],
      generate() {
        const l = pick([10, 20, 25]), w = pick([10, 20]), h = randInt(2, 6) * 5;
        const cm3 = l * w * h;
        const litersStr = fmtDec(cm3 / 100, 1);
        const ans = `${litersStr} 公升`;
        const options = makeUniqueOptions(
          ans,
          [`${cm3 / 100} 公升`, `${cm3} 公升`, `${fmtDec(cm3 / 100 + 10, 1)} 公升`],
          (k) => `${fmtDec(cm3 / 100 + k * 5, 1)} 公升`
        );
        return {
          unitId: "n5b_09",
          tag: "容積與公升換算",
          question: `一個長方體水箱「裡面」長 ${l} cm、寬 ${w} cm、高 ${h} cm，裝滿水時共有幾公升？`,
          answer: ans,
          options,
          steps: [
            `步驟 1：先算水箱裡面的容積：${l} × ${w} × ${h} ＝ ${cm3} 立方公分。`,
            `步驟 2：因為 1000 立方公分 ＝ 1 公升，把 ${cm3} ÷ 1000。`,
            `步驟 3：${cm3} ÷ 1000 ＝ ${litersStr}，所以可以裝 ${litersStr} 公升的水！`
          ],
          tip: "🐰 立方公分換成「公升」，就是把小數點往左移 3 位（÷ 1000）！"
        };
      }
    },

    {
      id: "n5b_10",
      sem: "5b",
      unitNo: 10,
      title: "柱體、錐體和球體",
      sub: "角柱與角錐的面、頂點、邊",
      emoji: "🔺",
      bg: "#FFEDD5",
      border: "#EA580C",
      concepts: [
        {
          title: "角柱 vs. 角錐構成要素秒背表",
          formula: "n 角柱：面 n+2｜頂點 2n｜邊 3n　　n 角錐：面 n+1｜頂點 n+1｜邊 2n",
          example: "例：五角柱有 5+2=7 個面、10 個頂點、15 條邊；五角錐有 6 個面、6 個頂點、10 條邊！",
          steps: [
            "角柱有「上下 2 個底面」＋ n 個長方形側面 → 共 n + 2 個面。",
            "角錐只有「1 個底面」＋ n 個三角形側面（尖尖的頂點） → 共 n + 1 個面。"
          ],
          tip: "🐰 記口訣：角柱「面加2、頂乘2、邊乘3」；角錐「面加1、頂加1、邊乘2」！"
        }
      ],
      generate() {
        const shapes = [
          { n: 3, cname: "三" },
          { n: 4, cname: "四" },
          { n: 5, cname: "五" },
          { n: 6, cname: "六" }
        ];
        const s = pick(shapes);
        const isPrism = randInt(0, 1) === 0;
        const kind = isPrism ? `${s.cname}角柱` : `${s.cname}角錐`;
        const prop = pick(["faces", "vertices", "edges"]);

        let qLabel, val, formula, unitWord;
        if (prop === "faces") {
          qLabel = "幾個面";
          unitWord = "個面";
          val = isPrism ? s.n + 2 : s.n + 1;
          formula = isPrism ? `底面 2 個 ＋ 側面 ${s.n} 個 ＝ ${val} 個面` : `底面 1 個 ＋ 側面 ${s.n} 個 ＝ ${val} 個面`;
        } else if (prop === "vertices") {
          qLabel = "幾個頂點";
          unitWord = "個頂點";
          val = isPrism ? s.n * 2 : s.n + 1;
          formula = isPrism ? `上下底面各 ${s.n} 個頂點：${s.n} × 2 ＝ ${val} 個頂點` : `底面 ${s.n} 個 ＋ 最上面尖尖 1 個 ＝ ${val} 個頂點`;
        } else {
          qLabel = "幾條邊";
          unitWord = "條邊";
          val = isPrism ? s.n * 3 : s.n * 2;
          formula = isPrism ? `上底 ${s.n} ＋ 下底 ${s.n} ＋ 側邊 ${s.n} ＝ ${s.n} × 3 ＝ ${val} 條邊` : `底面 ${s.n} ＋ 側邊 ${s.n} ＝ ${s.n} × 2 ＝ ${val} 條邊`;
        }

        const ans = `${val} ${unitWord}`;
        const options = makeUniqueOptions(
          ans,
          [`${val + 1} ${unitWord}`, `${Math.max(3, val - 1)} ${unitWord}`, `${val + 2} ${unitWord}`],
          (k) => `${val + k + 2} ${unitWord}`
        );
        return {
          unitId: "n5b_10",
          tag: `${kind}構成要素`,
          question: `請問一個「${kind}」總共有${qLabel}？`,
          answer: ans,
          options,
          steps: [
            `步驟 1：先想「${kind}」的底面是 ${s.cname}邊形（有 ${s.n} 條邊）。`,
            `步驟 2：${formula}。`,
            `步驟 3：所以「${kind}」共有 ${ans}！`
          ],
          tip: isPrism
            ? "🐰 角柱口訣：面＝底邊＋2、頂點＝底邊×2、邊＝底邊×3！"
            : "🐰 角錐口訣：面＝底邊＋1、頂點＝底邊＋1、邊＝底邊×2！"
        };
      }
    }
  ];

  function createSession(unitObj, count) {
    const questions = [];
    const seen = new Set();
    let guard = 0;
    while (questions.length < (count || 10) && guard < 80) {
      guard++;
      const q = unitObj.generate();
      if (!seen.has(q.question)) {
        seen.add(q.question);
        questions.push(q);
      }
    }
    return {
      unitId: unitObj.id,
      questions,
      index: 0,
      hearts: 5,
      combo: 0,
      maxCombo: 0,
      correctCount: 0,
      wrongQuestions: [],
      answered: false
    };
  }

  function createCustomSession(questionList) {
    return {
      unitId: "mistakes",
      questions: shuffle(questionList).slice(0, 10),
      index: 0,
      hearts: 5,
      combo: 0,
      maxCombo: 0,
      correctCount: 0,
      wrongQuestions: [],
      answered: false
    };
  }

  global.MathEngine = {
    UNITS,
    getUnitById: (id) => UNITS.find((u) => u.id === id),
    createSession,
    createCustomSession
  };
})(window);
