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

  // -------------------- SVG HELPERS FOR GEOMETRY --------------------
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

  // -------------------- 10 GRADE 5 UNITS (108 課綱 / 均一對齊) --------------------
  const UNITS = [
    {
      id: "u01",
      title: "多位小數與加減",
      sub: "位值、對齊小數點",
      emoji: "🔢",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "小數的位值家族",
          formula: "個位 . 十分位(0.1) 百分位(0.01) 千分位(0.001)",
          example: "例：3.408 裡面的 8 在千分位，表示 0.008。",
          steps: [
            "小數點右邊第 1 位是「十分位」（1 個 0.1）",
            "小數點右邊第 2 位是「百分位」（1 個 0.01）",
            "小數點右邊第 3 位是「千分位」（1 個 0.001）"
          ],
          tip: "🐰 小數點像門牌分界線，往右依序唸：十、百、千分位！"
        },
        {
          title: "小數加減「排排站」",
          formula: "小數點對齊 → 空位補 0 → 從右往左算",
          example: "例：4.5 - 1.28 = 4.50 - 1.28 = 3.22",
          steps: [
            "把兩個數的小數點上下對齊。",
            "4.5 小數點後面只有 1 位，補上 0 變成 4.50。",
            "照整數減法借位計算，最後把小數點直接點下來！"
          ],
          tip: "🐰 小數減法最容易忘記「補 0」，先補 0 就不會算錯！"
        }
      ],
      generate() {
        const type = randInt(0, 2);
        if (type === 0) {
          // Addition of 2- or 3-decimal numbers
          const a = randInt(120, 890) * 10 + randInt(1, 9); // e.g., 1.234 .. 8.909 (scale 3)
          const b = randInt(11, 59) * 100 + randInt(1, 9) * 10; // scale 3 but trailing 0 -> 2 decimals
          const sum = a + b;
          const sa = fmtDec(a, 3);
          const sb = fmtDec(b, 3);
          const ans = fmtDec(sum, 3);
          const options = makeUniqueOptions(
            ans,
            [fmtDec(sum + 100, 3), fmtDec(sum - 10, 3), fmtDec(sum + 10, 3)],
            (k) => fmtDec(sum + k * 20, 3)
          );
          return {
            unitId: "u01",
            tag: "多位小數加法",
            question: `算算看：${sa} ＋ ${sb} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先把兩個數的小數點對齊，把 ${sb} 補 0 變成小數點後三位：${(b / 1000).toFixed(3)}。`,
              `步驟 2：從最右邊（千分位）開始相加：${a} ＋ ${b} ＝ ${sum}。`,
              `步驟 3：把小數點對齊點下來，得到答案 ${ans}！`
            ],
            tip: "🐰 記住口訣：小數點排排站，位數不夠就補 0！"
          };
        } else if (type === 1) {
          // Subtraction requiring borrowing & zero-padding
          const aBase = randInt(4, 9) * 1000 + randInt(1, 8) * 100; // e.g., 5.300 (displays 5.3)
          const b = randInt(1, 3) * 1000 + randInt(25, 95) * 10 + randInt(1, 9);
          const diff = aBase - b;
          const sa = fmtDec(aBase, 3);
          const sb = fmtDec(b, 3);
          const ans = fmtDec(diff, 3);
          const options = makeUniqueOptions(
            ans,
            [fmtDec(diff + 100, 3), fmtDec(diff - 100, 3), fmtDec(diff + 10, 3)],
            (k) => fmtDec(diff + k * 15, 3)
          );
          return {
            unitId: "u01",
            tag: "多位小數減法",
            question: `小晴有一條長 ${sa} 公尺的緞帶，剪掉 ${sb} 公尺做蝴蝶結，還剩幾公尺？`,
            answer: `${ans} 公尺`,
            options: options.map((x) => `${x} 公尺`),
            steps: [
              `步驟 1：剩下的長度要用減法：${sa} － ${sb}。`,
              `步驟 2：把 ${sa} 後面補 0 變成 ${(aBase / 1000).toFixed(3)}，和 ${sb} 的小數點對齊。`,
              `步驟 3：從千分位開始借位相減：${aBase} － ${b} ＝ ${diff}，點回小數點就是 ${ans} 公尺！`
            ],
            tip: "🐰 被減數小數位數比較少時，一定要先補 0 再借位喔！"
          };
        } else {
          // Place value question
          const d1 = randInt(1, 9);
          const d2 = randInt(0, 9);
          const d3 = randInt(1, 9);
          const d4 = randInt(1, 9);
          const numStr = `${d1}.${d2}${d3}${d4}`;
          const askPos = pick([
            { name: "十分位", digit: d2, val: `0.${d2}`, desc: "小數點右邊第 1 位" },
            { name: "百分位", digit: d3, val: `0.0${d3}`, desc: "小數點右邊第 2 位" },
            { name: "千分位", digit: d4, val: `0.00${d4}`, desc: "小數點右邊第 3 位" }
          ]);
          const ans = `${askPos.digit}`;
          const options = makeUniqueOptions(
            ans,
            [String(d1), String(d2), String(d3), String(d4)],
            (k) => String((askPos.digit + k) % 10)
          );
          return {
            unitId: "u01",
            tag: "小數位值判讀",
            question: `在小數 ${numStr} 中，「${askPos.name}」的數字是多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先找到小數點「.」，往右邊數過去。`,
              `步驟 2：第 1 位十分位是 ${d2}、第 2 位百分位是 ${d3}、第 3 位千分位是 ${d4}。`,
              `步驟 3：題目問的是「${askPos.name}」（${askPos.desc}），所以答案是 ${ans}（代表 ${askPos.val}）！`
            ],
            tip: "🐰 小數點右邊依序是：十分位 → 百分位 → 千分位！"
          };
        }
      }
    },

    {
      id: "u02",
      title: "因數與倍數",
      sub: "公因數、公倍數、倍數判別",
      emoji: "🧩",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "因數 vs. 倍數怎麼分？",
          formula: "12 ÷ 3 = 4（整除）→ 3 是 12 的因數，12 是 3 的倍數",
          example: "例：12 的因數有 1, 2, 3, 4, 6, 12（有限個）；倍數有 12, 24, 36...（無限多個）。",
          steps: [
            "「因數」比較小（或一樣大）：可以整除別人的數。",
            "「倍數」比較大（或一樣大）：乘以 1, 2, 3... 變出來的數。"
          ],
          tip: "🐰 記法：因數「藏在裡面」小小的，倍數「成倍長大」大大的！"
        },
        {
          title: "2、3、5 倍數秒殺判別法",
          formula: "2 的倍數看偶數｜5 的倍數看 0 或 5｜3 的倍數看各位數字和",
          example: "例：126 → 1+2+6 = 9（是 3 的倍數），所以 126 是 3 的倍數！",
          steps: [
            "個位數是 0, 2, 4, 6, 8 → 一定是 2 的倍數。",
            "個位數是 0 或 5 → 一定是 5 的倍數。",
            "把每個位數加起來能被 3 整除 → 一定是 3 的倍數！"
          ],
          tip: "🐰 檢查 3 的倍數不用真的除，把全部數字加起來最快！"
        }
      ],
      generate() {
        const type = randInt(0, 2);
        if (type === 0) {
          // GCD word problem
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
            unitId: "u02",
            tag: "最大公因數應用",
            question: `有 ${a} 顆草莓和 ${b} 顆藍莓，想平分裝進禮盒，每盒草莓一樣多、藍莓也一樣多，最多可以裝成幾盒？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：「平分」且要找「最多幾盒」，就是找 ${a} 和 ${b} 的「最大公因數」。`,
              `步驟 2：檢查共同能整除的數：${a} ＝ ${g} × ${pair[0]}，${b} ＝ ${g} × ${pair[1]}。`,
              `步驟 3：${pair[0]} 和 ${pair[1]} 不能再一起除以更大的數了，所以最大公因數是 ${g}，最多裝 ${g} 盒！`
            ],
            tip: "🐰 看到題目說「平分、裝袋、最多可以分給幾人」→ 找最大公因數！"
          };
        } else if (type === 1) {
          // LCM word problem
          const pair = pick([[4, 6], [6, 8], [6, 9], [4, 10], [8, 12], [6, 10]]);
          const a = pair[0];
          const b = pair[1];
          const L = lcm(a, b);
          const ans = `${L} 天後`;
          const options = makeUniqueOptions(
            ans,
            [`${a * b} 天後`, `${a + b} 天後`, `${L + a} 天後`],
            (k) => `${L + k * 2} 天後`
          );
          return {
            unitId: "u02",
            tag: "最小公倍數應用",
            question: `小兔每 ${a} 天去一次圖書館，小熊每 ${b} 天去一次。今天兩人一起去，最快幾天後會再同時遇到？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：「每幾天一次、最快再同時遇到」就是找 ${a} 和 ${b} 的「最小公倍數」。`,
              `步驟 2：把 ${b} 的倍數列出來：${b}, ${b * 2}, ${b * 3}, ${b * 4}...`,
              `步驟 3：第一個也能被 ${a} 整除的數就是 ${L}（${L} ÷ ${a} ＝ ${L / a}，${L} ÷ ${b} ＝ ${L / b}），所以最快 ${L} 天後再相遇！`
            ],
            tip: "🐰 看到「每隔幾天、同時發車、最快再相遇」→ 找最小公倍數！"
          };
        } else {
          // Divisibility by 3
          const base = randInt(40, 120) * 3; // guaranteed multiple of 3
          const d1 = base + 1;
          const d2 = base + 2;
          const d3 = base + 4;
          const sumDigits = String(base).split("").reduce((s, c) => s + Number(c), 0);
          const ans = String(base);
          const options = shuffle([String(base), String(d1), String(d2), String(d3)]);
          return {
            unitId: "u02",
            tag: "3 的倍數判別",
            question: `下面哪一個數是「3 的倍數」？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：判斷是不是 3 的倍數，只要把「每個位數的數字加起來」！`,
              `步驟 2：檢查 ${base}：${String(base).split("").join(" ＋ ")} ＝ ${sumDigits}。`,
              `步驟 3：${sumDigits} ÷ 3 ＝ ${sumDigits / 3}（剛好整除！），其他選項加起來都不能被 3 整除，所以答案是 ${base}！`
            ],
            tip: "🐰 3 的倍數超好判：全部數字加起來能被 3 整除就是了！"
          };
        }
      }
    },

    {
      id: "u03",
      title: "擴分、約分與通分",
      sub: "等值分數、分數比大小",
      emoji: "🍕",
      bg: "#D1FAE5",
      border: "#059669",
      concepts: [
        {
          title: "擴分與約分：披薩份量不變",
          formula: "分子、分母同時「乘以」或「除以」同一個數，大小不變！",
          example: "例：2/3 = (2×4)/(3×4) = 8/12；12/18 = (12÷6)/(18÷6) = 2/3。",
          steps: [
            "擴分：分子分母同時乘以相同的數（越切越細，總量不變）。",
            "約分：分子分母同時除以公因數（越變越簡潔）。"
          ],
          tip: "🐰 分子分母是雙胞胎，乘除一定要「一起做」才公平！"
        },
        {
          title: "異分母比大小：先通分！",
          formula: "找兩個分母的公倍數 → 擴分成同分母 → 比分子誰大",
          example: "例：比 2/3 和 3/5 → 通分成 10/15 和 9/15 → 所以 2/3 > 3/5。",
          steps: [
            "找 3 和 5 的最小公倍數 15。",
            "2/3 = 10/15，3/5 = 9/15。",
            "10 片 > 9 片，所以 2/3 比較大！"
          ],
          tip: "🐰 披薩先切得一樣大片（同分母），再看誰拿的片數多！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          // Equivalent fraction fill-in
          const pairs = [[2, 3], [3, 4], [2, 5], [3, 5], [4, 5], [5, 6], [3, 7], [5, 8]];
          const [n, d] = pick(pairs);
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
            unitId: "u03",
            tag: "擴分找等值分數",
            question: `擴分填空：${n}/${d} ＝ ( ？ ) / ${targetD}，請問括號裡應該填多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先看分母怎麼變：原本分母是 ${d}，變成 ${targetD}，是乘以 ${mul}（${d} × ${mul} ＝ ${targetD}）。`,
              `步驟 2：分子也要公平地一起乘以 ${mul}：${n} × ${mul} ＝ ${targetN}。`,
              `步驟 3：所以 ${n}/${d} ＝ ${targetN}/${targetD}，括號裡填 ${targetN}！`
            ],
            tip: "🐰 分母乘幾倍，分子也要跟著乘幾倍喔！"
          };
        } else {
          // Compare two fractions with different denominators
          const pairs = [
            [2, 3, 3, 5],
            [3, 4, 5, 6],
            [2, 5, 3, 8],
            [3, 5, 4, 7],
            [5, 6, 7, 8],
            [4, 9, 1, 2],
            [5, 8, 2, 3]
          ];
          const [n1, d1, n2, d2] = pick(pairs);
          const L = lcm(d1, d2);
          const c1 = n1 * (L / d1);
          const c2 = n2 * (L / d2);
          const bigger = c1 > c2 ? `${n1}/${d1}` : `${n2}/${d2}`;
          const options = shuffle([`${n1}/${d1}`, `${n2}/${d2}`, "兩個一樣大", "無法比較"]);
          return {
            unitId: "u03",
            tag: "異分母比大小",
            question: `小美吃了 ${n1}/${d1} 盒蛋糕，小華吃了 ${n2}/${d2} 盒蛋糕，誰吃的比較多（哪個分數比較大）？`,
            answer: bigger,
            options,
            steps: [
              `步驟 1：分母 ${d1} 和 ${d2} 不一樣，先找最小公倍數 ${L} 來通分。`,
              `步驟 2：${n1}/${d1} ＝ ${c1}/${L}；${n2}/${d2} ＝ ${c2}/${L}。`,
              `步驟 3：比較分子：${c1} ${c1 > c2 ? "＞" : "＜"} ${c2}，所以 ${bigger} 比較大！`
            ],
            tip: "🐰 分母不同不能直接比，先通分成一樣的分母就一目了然！"
          };
        }
      }
    },

    {
      id: "u04",
      title: "異分母分數加減",
      sub: "通分加減與約成最簡",
      emoji: "🍰",
      bg: "#FEF3C7",
      border: "#D97706",
      concepts: [
        {
          title: "異分母加減三步驟",
          formula: "1. 先通分 → 2. 分子加減（分母不變）→ 3. 約分到最簡",
          example: "例：1/2 + 1/6 = 3/6 + 1/6 = 4/6 = 2/3。",
          steps: [
            "千萬不能把分母直接相加！（1/2 + 1/3 不是 2/5！）",
            "先通分成相同分母，再只把「分子」相加或相減。",
            "最後檢查答案能不能約分，變成最簡分數。"
          ],
          tip: "🐰 口訣：分母不同先通分，分母不動算分子！"
        }
      ],
      generate() {
        const isAdd = randInt(0, 1) === 0;
        const combos = [
          [1, 2, 1, 3],
          [1, 2, 1, 4],
          [2, 3, 1, 4],
          [3, 4, 1, 6],
          [2, 3, 1, 6],
          [3, 5, 1, 2],
          [5, 6, 1, 4],
          [4, 5, 1, 2],
          [3, 4, 2, 5]
        ];
        const [n1, d1, n2, d2] = pick(combos);
        const L = lcm(d1, d2);
        const a1 = n1 * (L / d1);
        const a2 = n2 * (L / d2);
        const bigN = Math.max(a1, a2);
        const smallN = Math.min(a1, a2);
        const resN = isAdd ? a1 + a2 : bigN - smallN;
        const ans = fmtFrac(resN, L);

        const wrong1 = fmtFrac(isAdd ? n1 + n2 : Math.abs(n1 - n2) || 1, d1 + d2);
        const wrong2 = fmtFrac(resN + 1, L);
        const wrong3 = fmtFrac(Math.max(1, resN - 1), L);
        const options = makeUniqueOptions(ans, [wrong1, wrong2, wrong3], (k) => fmtFrac(resN + k + 1, L));

        const leftStr = isAdd ? `${n1}/${d1}` : (a1 >= a2 ? `${n1}/${d1}` : `${n2}/${d2}`);
        const rightStr = isAdd ? `${n2}/${d2}` : (a1 >= a2 ? `${n2}/${d2}` : `${n1}/${d1}`);
        const opChar = isAdd ? "＋" : "－";
        const stepN1 = isAdd ? a1 : bigN;
        const stepN2 = isAdd ? a2 : smallN;

        return {
          unitId: "u04",
          tag: isAdd ? "異分母分數加法" : "異分母分數減法",
          question: `算算看：${leftStr} ${opChar} ${rightStr} ＝ ？（請化成最簡分數）`,
          answer: ans,
          options,
          steps: [
            `步驟 1：分母 ${d1} 和 ${d2} 的最小公倍數是 ${L}，先把兩個分數通分。`,
            `步驟 2：${leftStr} ＝ ${stepN1}/${L}，${rightStr} ＝ ${stepN2}/${L}。`,
            `步驟 3：分母保持 ${L}，分子相${isAdd ? "加" : "減"}：${stepN1} ${opChar} ${stepN2} ＝ ${resN}，得到 ${resN}/${L}${ans !== `${resN}/${L}` ? `，約分（或換成帶分數）就是 ${ans}` : ""}！`
          ],
          tip: "🐰 分母絕對不能直接加減！記得先通分，最後檢查能不能約分喔！"
        };
      }
    },

    {
      id: "u05",
      title: "整數四則運算",
      sub: "先乘除後加減、巧算分配律",
      emoji: "🧮",
      bg: "#EDE9FE",
      border: "#7C3AED",
      concepts: [
        {
          title: "四則運算排隊順序",
          formula: "1. 括號 ( ) 最先算 → 2. 先乘除 → 3. 後加減 → 4. 由左到右",
          example: "例：30 - 4 × 5 = 30 - 20 = 10（不能先算 30 - 4！）",
          steps: [
            "有括號 ( ) 時，括號裡面的算式優先算完。",
            "沒有括號時，乘法和除法比加法、減法更優先。",
            "如果只剩加減或只剩乘除，就乖乖從左邊算到右邊。"
          ],
          tip: "🐰 口訣：括號最大、乘除老大、加減最後由左往右！"
        },
        {
          title: "好朋友湊整巧算",
          formula: "25 × 4 = 100｜125 × 8 = 1000｜分配律：a×c + b×c = (a+b)×c",
          example: "例：25 × 17 × 4 = (25 × 4) × 17 = 100 × 17 = 1700！",
          steps: [
            "連乘時可以交換位置，先把 25 和 4 牽手變成 100。",
            "看到兩組乘法有相同數字，可以把它提出來先相加再乘！"
          ],
          tip: "🐰 記住黃金好朋友：25×4＝100、125×8＝1000，算得又快又準！"
        }
      ],
      generate() {
        const type = randInt(0, 2);
        if (type === 0) {
          // Order of operations: a + b * c or a - b * c
          const b = randInt(3, 9);
          const c = randInt(4, 9);
          const prod = b * c;
          const a = randInt(prod + 10, prod + 60);
          const ansVal = a - prod;
          const wrongTrap = (a - b) * c;
          const ans = String(ansVal);
          const options = makeUniqueOptions(
            ans,
            [String(wrongTrap), String(ansVal + 10), String(Math.max(1, ansVal - 10))],
            (k) => String(ansVal + k * 3)
          );
          return {
            unitId: "u05",
            tag: "先乘除後加減",
            question: `算算看：${a} － ${b} × ${c} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：這裡有減法和乘法，規則是「先乘除，後加減」。`,
              `步驟 2：先算後面的乘法：${b} × ${c} ＝ ${prod}。`,
              `步驟 3：再算減法：${a} － ${prod} ＝ ${ansVal}！`
            ],
            tip: "🐰 千萬不要從左邊先算減法，乘法比減法更優先喔！"
          };
        } else if (type === 1) {
          // Parentheses first
          const x = randInt(12, 28);
          const y = randInt(8, 22);
          const k = randInt(3, 7);
          const sum = x + y;
          const ansVal = sum * k;
          const wrongTrap = x + y * k;
          const ans = String(ansVal);
          const options = makeUniqueOptions(
            ans,
            [String(wrongTrap), String(ansVal + k), String(ansVal - k)],
            (i) => String(ansVal + i * 5)
          );
          return {
            unitId: "u05",
            tag: "括號優先運算",
            question: `算算看：(${x} ＋ ${y}) × ${k} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：有括號 ( ) 時，括號裡面最優先計算！`,
              `步驟 2：先算括號內：${x} ＋ ${y} ＝ ${sum}。`,
              `步驟 3：再乘以 ${k}：${sum} × ${k} ＝ ${ansVal}！`
            ],
            tip: "🐰 括號是 VIP，不管裡面是加還是減都要最先算！"
          };
        } else {
          // Distributive law smart calculation: a*c + b*c where a+b = 100
          const a = pick([27, 34, 42, 63, 76, 81]);
          const b = 100 - a;
          const c = randInt(6, 15);
          const ansVal = 100 * c;
          const ans = String(ansVal);
          const options = makeUniqueOptions(
            ans,
            [String(ansVal + c), String(ansVal - c), String(10 * c)],
            (i) => String(ansVal + i * 10)
          );
          return {
            unitId: "u05",
            tag: "分配律巧算",
            question: `用巧算算算看：${a} × ${c} ＋ ${b} × ${c} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：觀察一下，前後兩組乘法都有共同的「× ${c}」！`,
              `步驟 2：用分配律把 × ${c} 提出來：(${a} ＋ ${b}) × ${c}。`,
              `步驟 3：${a} ＋ ${b} 剛好湊成 100！所以 100 × ${c} ＝ ${ansVal}，超快就算出來了！`
            ],
            tip: "🐰 看到相同乘數就把它提出來，湊成 100 或 1000 最省力！"
          };
        }
      }
    },

    {
      id: "u06",
      title: "多邊形面積",
      sub: "平行四邊形、三角形、梯形",
      emoji: "📐",
      bg: "#FFE4E6",
      border: "#E11D48",
      concepts: [
        {
          title: "三大面積公式總整理",
          formula: "平行四邊形 = 底×高｜三角形 = 底×高÷2｜梯形 = (上底+下底)×高÷2",
          example: "例：底 10、高 6 的三角形面積 = 10 × 6 ÷ 2 = 30 平方公分。",
          steps: [
            "平行四邊形剪一塊補過去就變長方形，所以是「底 × 高」。",
            "兩個一樣的三角形可以拼成一個平行四邊形，所以三角形要「÷ 2」。",
            "兩個一樣的梯形也可以拼成一個大平行四邊形，所以梯形也要「÷ 2」！"
          ],
          tip: "🐰 三角形跟梯形最容易忘記「÷ 2」，算完一定要檢查！"
        }
      ],
      generate() {
        const shape = randInt(0, 2);
        if (shape === 0) {
          const base = randInt(6, 16);
          const height = randInt(4, 12);
          const area = base * height;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${(area / 2)} 平方公分`, `${(base + height) * 2} 平方公分`, `${area + base} 平方公分`],
            (k) => `${area + k * 4} 平方公分`
          );
          return {
            unitId: "u06",
            tag: "平行四邊形面積",
            question: `看圖算面積：這個平行四邊形的底是 ${base} 公分、高是 ${height} 公分，面積是多少？`,
            svg: svgParallelogram(base, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：平行四邊形的面積公式是「底 × 高」。`,
              `步驟 2：代入數字：${base} × ${height} ＝ ${area}。`,
              `步驟 3：面積單位是平方公分，所以答案是 ${area} 平方公分！`
            ],
            tip: "🐰 平行四邊形面積 ＝ 底 × 高（不用 ÷ 2 喔！）"
          };
        } else if (shape === 1) {
          const base = randInt(3, 9) * 2; // even so area is clean integer
          const height = randInt(5, 13);
          const area = (base * height) / 2;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${base * height} 平方公分`, `${base + height} 平方公分`, `${area + height} 平方公分`],
            (k) => `${area + k * 3} 平方公分`
          );
          return {
            unitId: "u06",
            tag: "三角形面積",
            question: `看圖算面積：這個三角形的底是 ${base} 公分、高是 ${height} 公分，面積是多少？`,
            svg: svgTriangle(base, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：三角形面積公式是「底 × 高 ÷ 2」。`,
              `步驟 2：先算底 × 高：${base} × ${height} ＝ ${base * height}。`,
              `步驟 3：再除以 2：${base * height} ÷ 2 ＝ ${area}，所以面積是 ${area} 平方公分！`
            ],
            tip: "🐰 兩個三角形才能拼成一個平行四邊形，所以一定要記得 ÷ 2！"
          };
        } else {
          const top = randInt(4, 10);
          const bottom = top + randInt(2, 8);
          const height = randInt(2, 6) * 2; // even
          const area = ((top + bottom) * height) / 2;
          const ans = `${area} 平方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${(top + bottom) * height} 平方公分`, `${top * bottom} 平方公分`, `${area + height} 平方公分`],
            (k) => `${area + k * 4} 平方公分`
          );
          return {
            unitId: "u06",
            tag: "梯形面積",
            question: `看圖算面積：梯形上底 ${top} 公分、下底 ${bottom} 公分、高 ${height} 公分，面積是多少？`,
            svg: svgTrapezoid(top, bottom, height),
            answer: ans,
            options,
            steps: [
              `步驟 1：梯形面積公式是「(上底 ＋ 下底) × 高 ÷ 2」。`,
              `步驟 2：先算括號內的上底 ＋ 下底：${top} ＋ ${bottom} ＝ ${top + bottom}。`,
              `步驟 3：再乘以高除以 2：${top + bottom} × ${height} ÷ 2 ＝ ${area} 平方公分！`
            ],
            tip: "🐰 梯形口訣：上底加下底，乘高除以二！"
          };
        }
      }
    },

    {
      id: "u07",
      title: "小數乘法與除法",
      sub: "點回小數點、生活購物計算",
      emoji: "🛒",
      bg: "#FFEDD5",
      border: "#EA580C",
      concepts: [
        {
          title: "小數乘法不害怕",
          formula: "先當整數相乘 → 數兩個數共有幾位小數 → 從右邊點回去",
          example: "例：1.2 × 0.4 → 先算 12 × 4 = 48 → 共有 1+1=2 位小數 → 0.48！",
          steps: [
            "先假裝沒有小數點，用熟悉的整數直式乘法算出來。",
            "數一數「被乘數」和「乘數」小數點後面總共有幾位。",
            "從答案的最右邊往左數相同位數，點上小數點！"
          ],
          tip: "🐰 先乘再點！如果小數點後面最後是 0 可以劃掉喔！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          // Decimal * decimal (1 dec * 1 dec -> 2 dec)
          const a = randInt(12, 45); // 1.2 .. 4.5
          const b = randInt(3, 9);   // 0.3 .. 0.9
          const prod = a * b;
          const sa = fmtDec(a, 1);
          const sb = fmtDec(b, 1);
          const ans = fmtDec(prod, 2);
          const options = makeUniqueOptions(
            ans,
            [fmtDec(prod, 1), fmtDec(prod, 3), fmtDec(prod + 10, 2)],
            (k) => fmtDec(prod + k * 5, 2)
          );
          return {
            unitId: "u07",
            tag: "小數乘法",
            question: `算算看：${sa} × ${sb} ＝ ？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先當成整數來乘：${a} × ${b} ＝ ${prod}。`,
              `步驟 2：數一數小數位數：${sa} 有 1 位小數，${sb} 有 1 位小數，總共 1 ＋ 1 ＝ 2 位小數。`,
              `步驟 3：從 ${prod} 的最右邊往左數 2 位點上小數點，就是 ${ans}！`
            ],
            tip: "🐰 小數乘法看「總共有幾位小數」，從右邊往左數就對了！"
          };
        } else {
          // Decimal / integer (exact clean result)
          const divisor = pick([2, 4, 5, 6, 8]);
          const qInt = randInt(12, 48); // quotient * 10 -> 1.2 .. 4.8
          const dividend = qInt * divisor; // scale 1
          const sDiv = fmtDec(dividend, 1);
          const ans = fmtDec(qInt, 1);
          const options = makeUniqueOptions(
            ans,
            [fmtDec(qInt, 0), fmtDec(qInt + 10, 1), fmtDec(Math.max(1, qInt - 5), 1)],
            (k) => fmtDec(qInt + k * 2, 1)
          );
          return {
            unitId: "u07",
            tag: "小數除以整數",
            question: `一盒餅乾重 ${sDiv} 公斤，平分裝成 ${divisor} 小包，每小包重幾公斤？`,
            answer: `${ans} 公斤`,
            options: options.map((x) => `${x} 公斤`),
            steps: [
              `步驟 1：平分要用除法：${sDiv} ÷ ${divisor}。`,
              `步驟 2：照整數除法直式算：${dividend} ÷ ${divisor} ＝ ${qInt}。`,
              `步驟 3：商的小數點要和被除數 ${sDiv} 的小數點對齊（1 位小數），所以每包重 ${ans} 公斤！`
            ],
            tip: "🐰 小數除以整數時，上面商的小數點要跟下面的小數點「上下對齊」！"
          };
        }
      }
    },

    {
      id: "u08",
      title: "體積與容積",
      sub: "長方體體積、公升與立方公分",
      emoji: "📦",
      bg: "#E0F2FE",
      border: "#0284C7",
      concepts: [
        {
          title: "長方體與正方體體積",
          formula: "長方體體積 = 長 × 寬 × 高｜正方體體積 = 邊長 × 邊長 × 邊長",
          example: "例：長 5、寬 4、高 3 的盒子體積 = 5 × 4 × 3 = 60 立方公分。",
          steps: [
            "長 × 寬 = 最底層可以排幾塊 1 立方公分的小積木。",
            "再乘以高（疊了幾層）就是全部的體積！"
          ],
          tip: "🐰 想像疊樂高積木：底層幾塊 × 疊幾層 ＝ 總體積！"
        },
        {
          title: "容積與水的黃金換算",
          formula: "1 立方公分 (cm³) = 1 毫升 (mL)｜1000 cm³ = 1 公升 (L)",
          example: "例：裡面空間 2500 cm³ 的水族箱，可以裝 2.5 公升的水！",
          steps: [
            "1 立方公分的小方盒剛好可以裝 1 毫升的水。",
            "1000 毫升 ＝ 1 公升，所以把立方公分除以 1000 就是公升！"
          ],
          tip: "🐰 1 cm³ ＝ 1 mL，1000 cm³ ＝ 1 公升，這個超常考一定要記熟！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          const l = randInt(5, 12);
          const w = randInt(3, 8);
          const h = randInt(3, 7);
          const vol = l * w * h;
          const ans = `${vol} 立方公分`;
          const options = makeUniqueOptions(
            ans,
            [`${l * w} 立方公分`, `${(l + w + h) * 4} 立方公分`, `${vol + l * w} 立方公分`],
            (k) => `${vol + k * 6} 立方公分`
          );
          return {
            unitId: "u08",
            tag: "長方體體積",
            question: `看圖算體積：這個長方體紙盒長 ${l} 公分、寬 ${w} 公分、高 ${h} 公分，體積是多少？`,
            svg: svgBox(l, w, h),
            answer: ans,
            options,
            steps: [
              `步驟 1：長方體體積公式是「長 × 寬 × 高」。`,
              `步驟 2：先算底層有幾塊小積木：${l} × ${w} ＝ ${l * w}。`,
              `步驟 3：再乘以高（疊了 ${h} 層）：${l * w} × ${h} ＝ ${vol} 立方公分！`
            ],
            tip: "🐰 體積是三個長度相乘（長 × 寬 × 高），單位是「立方公分」！"
          };
        } else {
          // Capacity conversion (cm3 <-> L)
          const l = pick([10, 20, 25]);
          const w = pick([10, 20]);
          const h = randInt(2, 6) * 5;
          const cm3 = l * w * h; // multiple of 500 or 1000
          const litersStr = fmtDec(cm3 / 100, 1); // cm3 / 1000
          const ans = `${litersStr} 公升`;
          const options = makeUniqueOptions(
            ans,
            [`${cm3 / 100} 公升`, `${cm3} 公升`, `${fmtDec(cm3 / 100 + 10, 1)} 公升`],
            (k) => `${fmtDec(cm3 / 100 + k * 5, 1)} 公升`
          );
          return {
            unitId: "u08",
            tag: "容積與公升換算",
            question: `一個長方體水箱裡面長 ${l} 公分、寬 ${w} 公分、高 ${h} 公分，裝滿水時共有幾公升？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：先算出水箱裡面的容積：${l} × ${w} × ${h} ＝ ${cm3} 立方公分。`,
              `步驟 2：因為 1000 立方公分 ＝ 1 公升，所以要把 ${cm3} ÷ 1000。`,
              `步驟 3：${cm3} ÷ 1000 ＝ ${litersStr}，所以可以裝 ${litersStr} 公升的水！`
            ],
            tip: "🐰 立方公分換成「公升」，就是把小數點往左移 3 位（÷ 1000）！"
          };
        }
      }
    },

    {
      id: "u09",
      title: "比率與百分率",
      sub: "打折、off、命中率計算",
      emoji: "🏷️",
      bg: "#FCE7F3",
      border: "#DB2777",
      concepts: [
        {
          title: "打折 vs. % off 別搞混！",
          formula: "8 折 = 付 80%（× 0.8）｜20% off = 減掉 20% = 付 80%！",
          example: "例：500 元的書包打 8 折 = 500 × 0.8 = 400 元。",
          steps: [
            "「打 8 折」＝ 付原價的 80%（× 0.8）。",
            "「打 75 折」＝ 付原價的 75%（× 0.75）。",
            "「30% off」＝ 便宜 30%，所以要付 100% - 30% = 70%（× 0.7）！"
          ],
          tip: "🐰 看到「off」要記得用 100% 減掉它，才是真正要付的錢喔！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          // Discount word problem
          const price = pick([200, 300, 400, 500, 600, 800, 1000]);
          const disc = pick([
            { label: "8 折", pct: 80, mult: "0.8" },
            { label: "7 折", pct: 70, mult: "0.7" },
            { label: "75 折", pct: 75, mult: "0.75" },
            { label: "85 折", pct: 85, mult: "0.85" },
            { label: "20% off", pct: 80, mult: "0.8", isOff: true, offPct: 20 },
            { label: "30% off", pct: 70, mult: "0.7", isOff: true, offPct: 30 }
          ]);
          const sale = (price * disc.pct) / 100;
          const saved = price - sale;
          const ans = `${sale} 元`;
          const options = makeUniqueOptions(
            ans,
            [`${saved} 元`, `${sale + 50} 元`, `${Math.max(10, sale - 50)} 元`],
            (k) => `${sale + k * 20} 元`
          );
          const step1 = disc.isOff
            ? `步驟 1：「${disc.label}」意思是減掉 ${disc.offPct}%，所以實際要付 100% － ${disc.offPct}% ＝ ${disc.pct}%（也就是 ${disc.mult}）。`
            : `步驟 1：「打 ${disc.label}」意思是要付原價的 ${disc.pct}%（也就是原價 × ${disc.mult}）。`;
          return {
            unitId: "u09",
            tag: "生活打折百分率",
            question: `一件原價 ${price} 元的可愛外套，週年慶特價「${disc.label}」，請問特價是多少元？`,
            answer: ans,
            options,
            steps: [
              step1,
              `步驟 2：用原價乘以要付的比率：${price} × ${disc.mult} ＝ ${sale}。`,
              `步驟 3：所以這件外套特價是 ${sale} 元（幫荷包省了 ${saved} 元）！`
            ],
            tip: "🐰 打幾折就是付百分之幾十；看到 off 要先用 100% 減掉再乘！"
          };
        } else {
          // Ratio to percentage (e.g. shooting accuracy)
          const total = pick([20, 25, 40, 50]);
          const hit = randInt(Math.floor(total * 0.3), Math.floor(total * 0.9));
          const pct = (hit * 100) / total;
          // Ensure integer percentage
          const cleanHit = Number.isInteger(pct) ? hit : Math.round(pct / 5) * 5 * total / 100;
          const cleanPct = Math.round((cleanHit * 100) / total);
          const ans = `${cleanPct}%`;
          const options = makeUniqueOptions(
            ans,
            [`${100 - cleanPct}%`, `${cleanHit}%`, `${Math.min(100, cleanPct + 10)}%`],
            (k) => `${Math.max(5, (cleanPct + k * 5) % 100)}%`
          );
          return {
            unitId: "u09",
            tag: "比率換算百分率",
            question: `小傑練投籃，共投了 ${total} 球，進了 ${cleanHit} 球，請問他的進球率（百分率）是多少？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：比率 ＝ 部分 ÷ 全部 ＝ ${cleanHit} ÷ ${total}（寫成分數是 ${cleanHit}/${total}）。`,
              `步驟 2：把分母擴分成 100：${total} × ${100 / total} ＝ 100，分子 ${cleanHit} × ${100 / total} ＝ ${cleanPct}。`,
              `步驟 3：${cleanPct}/100 就是 ${cleanPct}%！`
            ],
            tip: "🐰 比率變百分率，只要把分母變成 100（或直接算 部分÷全部×100%）！"
          };
        }
      }
    },

    {
      id: "u10",
      title: "大單位與時間計算",
      sub: "公噸、公頃公畝、時間乘除",
      emoji: "⏱️",
      bg: "#D1FAE5",
      border: "#059669",
      concepts: [
        {
          title: "生活中的大單位階梯",
          formula: "1 公噸 = 1000 公斤｜1 公畝 = 100 m²｜1 公頃 = 100 公畝 = 10000 m²",
          example: "例：3.5 公噸 = 3500 公斤；2 公頃 = 200 公畝。",
          steps: [
            "重量：1 公噸 (t) ＝ 1000 公斤 (kg)。",
            "土地面積每階差 100 倍：平方公尺 → 公畝 → 公頃 → 平方公里！"
          ],
          tip: "🐰 面積大單位口訣：平 → 畝 → 頃 → 公里，每跨一格差 100 倍！"
        },
        {
          title: "時間計算是 60 進位",
          formula: "1 小時 = 60 分鐘｜1 分鐘 = 60 秒",
          example: "例：1 時 25 分 × 3 = 3 時 75 分 = 4 時 15 分。",
          steps: [
            "時和分分開乘（或加減）。",
            "分鐘超過 60 分時，每滿 60 分就要進位成 1 小時！"
          ],
          tip: "🐰 時間不是 100 進位！滿 60 分就要進位給小時喔！"
        }
      ],
      generate() {
        const type = randInt(0, 1);
        if (type === 0) {
          // Time multiplication (hours & minutes)
          const h = randInt(1, 2);
          const m = pick([20, 25, 35, 40, 45]);
          const times = randInt(2, 4);
          const rawH = h * times;
          const rawM = m * times;
          const carryH = Math.floor(rawM / 60);
          const finalH = rawH + carryH;
          const finalM = rawM % 60;
          const ans = finalM === 0 ? `${finalH} 小時` : `${finalH} 小時 ${finalM} 分鐘`;
          const wrong1 = `${rawH} 小時 ${rawM} 分鐘`;
          const wrong2 = `${finalH + 1} 小時 ${finalM} 分鐘`;
          const wrong3 = `${finalH} 小時 ${Math.max(5, (finalM + 15) % 60)} 分鐘`;
          const options = makeUniqueOptions(ans, [wrong1, wrong2, wrong3], (k) => `${finalH + k} 小時 10 分鐘`);
          return {
            unitId: "u10",
            tag: "時間乘法（60進位）",
            question: `做一個手工蛋糕需要 ${h} 小時 ${m} 分鐘，連續做 ${times} 個相同的蛋糕，共需要多少時間？`,
            answer: ans,
            options,
            steps: [
              `步驟 1：把小時和分鐘分開乘以 ${times}：${h} × ${times} ＝ ${rawH} 小時，${m} × ${times} ＝ ${rawM} 分鐘。`,
              `步驟 2：因為 1 小時 ＝ 60 分鐘，${rawM} 分鐘可以進位成 ${carryH} 小時又 ${finalM} 分鐘。`,
              `步驟 3：把小時加起來：${rawH} ＋ ${carryH} ＝ ${finalH} 小時，所以共需 ${ans}！`
            ],
            tip: "🐰 分鐘只要滿 60 就要進位 1 小時，別直接寫成超過 60 分喔！"
          };
        } else {
          // Large units conversion
          const sub = pick([
            {
              q: (v) => `一頭大象重 ${v} 公噸，請問是多少公斤？`,
              val: pick([2.5, 3.2, 4.8, 1.75]),
              calc: (v) => `${Math.round(v * 1000)} 公斤`,
              wrong: (v) => [`${Math.round(v * 100)} 公斤`, `${Math.round(v * 10000)} 公斤`, `${Math.round(v * 10)} 公斤`],
              steps: (v) => [
                `步驟 1：1 公噸 ＝ 1000 公斤（大單位換小單位要「乘以 1000」）。`,
                `步驟 2：${v} × 1000 ＝ ${Math.round(v * 1000)}（小數點往右移 3 位）。`,
                `步驟 3：所以這頭大象重 ${Math.round(v * 1000)} 公斤！`
              ],
              tip: "🐰 1 公噸 ＝ 1000 公斤，乘 1000 就是小數點往右搬 3 格！"
            },
            {
              q: (v) => `一座生態公園面積是 ${v} 公頃，請問是多少公畝？`,
              val: pick([3, 5, 2.5, 4.2, 6]),
              calc: (v) => `${Math.round(v * 100)} 公畝`,
              wrong: (v) => [`${Math.round(v * 1000)} 公畝`, `${Math.round(v * 10)} 公畝`, `${Math.round(v * 10000)} 公畝`],
              steps: (v) => [
                `步驟 1：記住面積階梯：1 公頃 ＝ 100 公畝。`,
                `步驟 2：把公頃換成公畝要乘以 100：${v} × 100 ＝ ${Math.round(v * 100)}。`,
                `步驟 3：所以公園面積是 ${Math.round(v * 100)} 公畝！`
              ],
              tip: "🐰 1 公頃 ＝ 100 公畝 ＝ 10000 平方公尺，別搞混囉！"
            }
          ]);
          const ans = sub.calc(sub.val);
          const options = makeUniqueOptions(ans, sub.wrong(sub.val), (k) => `${k * 500} 單位`);
          return {
            unitId: "u10",
            tag: "生活大單位換算",
            question: sub.q(sub.val),
            answer: ans,
            options,
            steps: sub.steps(sub.val),
            tip: sub.tip
          };
        }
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
