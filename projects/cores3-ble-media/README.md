# CoreS3 BLE Media Remote (`cores3-ble-media`)

以 **M5Stack CoreS3 (ESP32-S3)** 搭配 **FACES Bottom3 + Gamepad3 面板 (`0x08`)**，透過標準 **BLE HID Consumer Control (Usage Page `0x0C`)** 無線控制任何支援藍牙媒體鍵的裝置，**免 Root、免裝手機端 App**，並搭載 **LVGL 9.2.2** 雙模觸控介面。

## 支援平台與 App（不限 Apple Music）

| 連線主機 | 適用 App / 軟體 | 建議模式 | 說明 |
| :--- | :--- | :--- | :--- |
| **Android 手機 / 平板**（如 S24+） | Apple Music、Spotify、YouTube Music、KKBOX、YouTube、Netflix | `PHONE` (`0..15`) | 純 `0x0C` 協定不隱藏手機虛擬鍵盤 |
| **Android Hi-Fi 播放器**（如 FiiO R7） | Apple Music、Tidal、Qobuz、Roon ARC、FiiO Music | `R7` (`0..120`) | 需處於 Android 模式且輸出為 `PO` 或 `PRE OUT` |
| **Windows 10 / 11 電腦** | Spotify、Apple Music、YouTube、VLC、foobar2000、系統音量 | `R7` | 鎖定畫面仍可切歌與調主音量 |
| **macOS / iPadOS / iPhone** | Apple Music、Spotify、QuickTime、Safari 影音 | `PHONE` | 標準 HID 媒體鍵原生支援 |

## 硬體與畫面配置圖解

```text
+-------------------------------------------------------+
|  [● BLE]  [GP]                 [⚙]   ⚡ [████ ] 85%  |  <-- 狀態 / 放大設定鈕 / 充電電量緊貼%
|  +--------------+   Now Playing                       |
|  |  ♫  唱片舞台  |   Playing · BLE HID                 |  <-- 預留曲名 & 3D/封面槽位
|  |  | ||| ||    |   [ |< ]  (( ▶ / ❚❚ ))  [ >| ]      |  <-- 長按 ▶/❚❚ 0.6s 僅校正圖示
|  +--------------+                                     |
|          VOL 60 / 120   (預設中間值，或 Key 入校準值)    |
|  [🔈]  [═════════════        ]   [🔊]   [🔇]          |  <-- 膠囊音量條 + 格數顯示 + 靜音
|         Hold Play:Sync  D-Pad:Vol/Trk  S+S:Unbond     |
+=======================================================+  <-- M5-Bus (In_I2C: G12/G11, 0x08)
|         [ ▲ ] (Vol+)                                  |
|   [ ◀ ] (●) [ ▶ ] (Prev / Next)          ( A ) Play   |
|         [ ▼ ] (Vol-)                 ( B ) Mute       |
|                                                       |
|          [SELECT] 亮度切換     [START] 播放/暫停        |
|          └──── 同時按住 3 秒：清除 BLE 配對 ────┘        |
+-------------------------------------------------------+
```

---

## 硬體規格與腳位架構

| 項目 | 規格 / 腳位 | 說明 |
| :--- | :--- | :--- |
| **主控** | M5Stack CoreS3 (ESP32-S3) | 16 MB Flash / 8 MB Octal PSRAM / 320×240 觸控螢幕 |
| **擴充底座** | FACES Bottom3 + Gamepad3 | 透過 30-pin M5-Bus 連接 |
| **內部 I2C 匯流排** | `GPIO12` (SDA) / `GPIO11` (SCL) | 由 `M5.In_I2C` 統一管理（與 AXP2101、AW9523、觸控共用），**嚴禁額外呼叫 `Wire.begin(12, 11)`** |
| **Gamepad I2C 位址** | `0x08` (`100 kHz` 輪詢) | 每 20 ms 非阻塞讀取 1 Byte Active-LOW 按鍵遮罩（`0xFF` = 未按下） |
| **BLE 協定位址與外觀** | `NimBLE-Arduino 2.x` / Appearance `0x0180` | 宣告為 Generic Remote Control，僅含 Consumer Control (`0x0C`)，避免 Android 誤判為實體鍵盤而隱藏螢幕虛擬鍵盤 |

---

## 按鍵配置（佈局一）

### 1. FACES Gamepad 實體按鍵

| 實體按鍵 | Active-LOW Bit | 觸發方式 | HID Consumer Code | 功能說明 |
| :--- | :--- | :--- | :--- | :--- |
| **`UP`** | Bit 0 (`0xFE`) | 短按 / **長按連發** | `0xE9` (Volume Up) | 音量加大；長按 300 ms 後自動連發（Phone: 180 ms / R7: 75 ms） |
| **`DOWN`** | Bit 1 (`0xFD`) | 短按 / **長按連發** | `0xEA` (Volume Down) | 音量減小；長按連發，含十字鍵單軸鎖定防誤觸切歌 |
| **`RIGHT`** | Bit 3 (`0xF7`) | 單次邊緣觸發 | `0xB5` (Scan Next Track) | 下一首（不連發） |
| **`LEFT`** | Bit 2 (`0xFB`) | 單次邊緣觸發 | `0xB6` (Scan Previous Track) | 上一首 / 回到曲目開頭（不連發） |
| **`A`** | Bit 4 (`0xEF`) | 單次邊緣觸發 | `0xCD` (Play / Pause) | 播放 / 暫停 |
| **`B`** | Bit 5 (`0xDF`) | 單次邊緣觸發 | `0xE2` (Mute) | 靜音切換 |
| **`START`** | Bit 7 (`0x7F`) | 單次邊緣觸發 | `0xCD` (Play / Pause) | 播放 / 暫停（與 `SELECT` 同按時改進入清除配對） |
| **`SELECT`** | Bit 6 (`0xBF`) | 放開時觸發（非組合鍵） | 本機功能 | 循環切換螢幕亮度（`80%` → `30%` → `10%`），並立即喚醒螢幕 |
| **`SELECT + START`** | Bit 6 + 7 | **同時按住 3 秒** | 本機功能 | 清除所有 BLE Bonding 配對資訊並重新廣播，方便切換主機（例如 S24+ ↔ FiiO R7） |

### 2. CoreS3 螢幕觸控介面（Now Playing / LVGL 9.2.2）
- 頂部極簡浮動列：顯示 `BLE / WAIT` 狀態燈、`GP / TCH`、放大後的 **設定齒輪圖示（`⚙`）**，以及緊貼電量百分比的 **電池圖示＋充電閃電狀態（每 2 秒更新）**。
- **閒置自動熄屏省電與即時喚醒**：
  - 無任何按鍵或觸控操作達設定時間後（預設 **8 秒**），自動將螢幕背光關閉（`0%`）並暫停 EQ 動畫重繪以節省電力，BLE 連線與 Gamepad 100 Hz 輪詢維持背景運作不中斷。
  - **輕觸螢幕**：立即喚醒背光並忽略該次喚醒點擊（防黑屏誤觸切歌或播暫停），放開後即可正常操作觸控介面。
  - **按下 Gamepad 任一實體鍵**（音量上下、上下首、播放/暫停、靜音、`SELECT` 調亮度等）：立即執行對應動作並同步點亮螢幕，重新開始倒數。
- **設定頁面（點擊頂部 `⚙` 開啟）**：
  - **Mode**：切換 `PHONE (15)` 或 `R7 (120)`（**開機預設為 `R7`**）。
  - **Step**：切換每按一次音量鍵送出的步數（`+1` / `+3` / `+5` 格）。
  - **Vol**：點擊 `Set` 開啟 **觸控數字鍵盤** 輸入目前主機音量（`0..120` 或 `0..15`），或按 `CLR` 清除校準。
  - **Bright**：`-` / `+` 微調螢幕亮度（`10%..100%`）並顯示即時百分比。
  - **Sleep**：切換閒置自動熄屏時間（`5s` / **`8s`（預設）** / `15s` / `OFF`）。
- 左側唱片視覺舞台（預留 Next Step 3D / 封面圖擴充）：含黑膠同心環、5 段動態 Equalizer 律動條（播放跳動、暫停收平）與切歌左右滑動過場動畫。
- 右側曲目槽位與單排三鍵控制：
  - 主標題為 **`Now Playing`**（預留給 Wi-Fi 雙向同步後的真實歌曲／專輯名稱）。
  - **合併主鍵 `▶ / ❚❚`**：短按切換播放／暫停並動態變更圖示；若與手機真實狀態相反，**長按該鍵 0.6 秒**可僅翻轉本機圖示狀態（不發送 BLE 指令）。
- 底部音量列：
  - **未連線或未手動輸入目前音量前**：使用預設中間值（`R7: 60 / 120`、`Phone: 8 / 15`）並正常顯示膠囊音量條與 `VOL x / N`；設定頁顯示 **`Def: 60 / 120`**。
  - **透過觸控數字鍵盤 Key 入目前音量後**：立即套用並顯示真實校準值 **`VOL x / 120`**（設定頁切換為 **`Set: x / 120`**），之後按 `+/-` 依 `+1 / +3 / +5` 同步加減；按 `CLR` 或斷線／切換模式時恢復為預設中間值。

---

## 編譯與燒錄指令

本專案依倉庫規範鎖定 `platform = espressif32@54.3.21`：

```powershell
# 編譯
pio run -d "d:\VS Code\m5stack\M5DeviceProjects\projects\cores3-ble-media"

# 燒錄並開啟序列埠監視器
pio run -d "d:\VS Code\m5stack\M5DeviceProjects\projects\cores3-ble-media" -t upload -t monitor
```

---

## 實機配對與測試流程

### A. Samsung Galaxy S24+ 先行驗證
1. 開機後螢幕顯示 `WAIT BLE`。
2. 在 S24+ 開啟 **設定 → 連接 → 藍牙 → 配對新裝置**，選擇 **`CoreS3-Media`** 並確認配對。
3. 確認頂部膠囊轉綠為 **`BLE OK`**，預設步速為 **`SPD: PHONE`**。
4. 背景開啟 Apple Music（或 Spotify），測試 Gamepad 與觸控的音量、上下首、暫停、靜音。
5. 開啟任一聊天軟體／瀏覽器輸入框，確認螢幕虛擬鍵盤可正常彈出。

### B. 切換至 FiiO R7（Android 模式）
1. 在 CoreS3 同時按住 Gamepad **`SELECT + START` 3 秒**，直到進度條滿格顯示 `BONDS CLEARED`（並在 S24+ 藍牙清單取消配對）。
2. 點擊頂部 **`⚙` 設定** 確認模式為 **`R7 (120)`**（預設值），並依需求選擇單次音量步長 **`+1` / `+3` / `+5`**，或於 `Vol -> Set` 用數字鍵盤輸入 R7 當下音量以啟用進度條顯示。
3. 確認 FiiO R7 處於 **Android 模式**、輸出處於 **`PO` 或 `PRE OUT`**（純固定電平 `LO` 預設不吃音量鍵）。
4. 於 FiiO R7 **設定 → 已連結的裝置 → 與新裝置配對** 連接 **`CoreS3-Media`**，即可無線操控 Apple Music。

---

## Next Step 規劃

1. **Wi-Fi 雙向同步（MacroDroid + 區網 HTTP）**：
   - CoreS3 同時開啟輕量 Wi-Fi WebServer（獨立 `wifi_secrets.h` 排除於 Git 版控）。
   - 提供 `/state`（同步真實播放／暫停狀態）、`/meta`（顯示真實曲名與專輯）、以及真實系統音量同步（取代純 BLE 下的手動校準）。
   - 支援 **mDNS（`cores3-media.local`）** 與設定頁顯示區網 IP（搭配路由器 DHCP 綁定），解決家用浮動 IP 問題。
2. **自動抓取官方 116×116 專輯封面**：
   - CoreS3 收到曲名／歌手後直接向 Apple iTunes Search API（免 API Key）請求 `116x116bb.jpg` 封面圖，解碼渲染於左側唱片舞台（後續可視需求加掛中文字型顯示繁體中文歌名）。
3. **3D 渲染／視覺動畫擴充**：
   - 於左側舞台區加入 2.5D 透視翻頁過場或輕量 3D 線框視覺化。
