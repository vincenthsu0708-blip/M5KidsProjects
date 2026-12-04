# M5KidsProjects

專為親子與兒童互動設計的 **M5Stack CoreS3 (ESP32-S3)** 與 **M5Stack Tab5 (ESP32-P4)** 韌體專案集，獨立於工作用專案管理。

## 網頁下載與燒錄入口 (GitHub Pages)

開啟專案網頁即可直接下載 **M5Launcher SD 卡專用 `.bin`**、離線語音包，或使用 **Chrome / Edge Web Serial** 直接燒錄：

👉 **https://vincenthsu0708-blip.github.io/M5KidsProjects/**

> **日常使用建議（保留 M5Launcher）**：
> CoreS3 與 Tab5 皆已安裝 **M5Launcher**。建議從網頁下載「**M5Launcher SD 卡專用 `.bin`**」（純 App `firmware.bin`）存進 microSD 卡，小朋友就能直接在螢幕選單自由切換對講機、英文單字樂園、藍牙遙控器等不同程式，不必每次接 USB 線重燒！
>
> **⚠️ 網頁同步更新規範（強制遵守）**：
> **只要任何專案修改到程式或新增新的功能，請務必同步更新 [https://vincenthsu0708-blip.github.io/M5KidsProjects/](https://vincenthsu0708-blip.github.io/M5KidsProjects/) 網頁**（重新編譯並更新 `docs/firmware/` 內的 `.bin` / `.apk`、`docs/firmware/catalog.json` 與 `docs/index.html` 快捷導覽），確保網頁永遠提供最新版本下載。

---

## 專案列表

| 專案資料夾 | 名稱 | 支援裝置 | 說明 |
|---|---|---|---|
| `projects/cores3-intercom` | 親子視訊對講機 (Intercom) | CoreS3 + Tab5 | 雙向 PTT 語音＋即時影像對講機，支援 SoftAP 直連與區網 Wi-Fi |
| `projects/tab5-english-trainer` | 國小五年級英文單字樂園 | Tab5 | 教育部 108 課綱小五 160 字、離線真人標準/慢速發音、例句填空、Duolingo 風闖關測驗與多教材書架 |
| `projects/eink-english-apk` | 國小五年級英文單字樂園 (Android 離線 APK) | 7～8 吋彩色 E-Ink / 手機 / TCL NXTPAPER 平板 | 複用小五 160 字題庫與 483 組真人語音，100% 離線 WebView APK，支援可愛馬卡龍電子紙高對比／草莓牛奶彩屏雙主題與家長防誤觸鎖定 |
| `projects/eink-math-grade5-apk` | 國小五年級數學樂園 (Android 離線 APK) | 7～8 吋彩色 E-Ink / 手機 / TCL NXTPAPER 平板 | 對齊均一教育平台與 108 課綱小五 10 大單元（跨康軒／翰林／南一），動態出題＋向量幾何圖，每題皆附小五一看就懂的小兔逐步詳解與錯題本 |
| `projects/cores3-ble-media` | CoreS3 BLE 藍牙多媒體遙控器 | CoreS3 | BLE HID 藍牙媒體遙控器（LVGL 介面＋FACES Gamepad3 實體按鍵支援） |

---

## 開發板式樣與 UI / 效能設計規範（後續所有專案統一遵守）

以下為實機驗證總結之標準開發準則，本倉庫未來所有新建或改版專案皆比照執行：

### 1. Tab5 高速繪圖與去卡頓規範（核心鐵律）
- **禁止使用全螢幕 `1280×720`（`1.84 MB`）PSRAM `M5Canvas` 做 `pushSprite(0, 0)`**：
  - Tab5 原生 MIPI-DSI 面板為直向 `720×1280`，橫向旋轉 90° 時全螢幕 Sprite 會迫使 CPU 進行 92 萬像素的軟體 90° 行列轉置，導致肉眼可見的「從左刷到右」掃描感與 100～150 ms 觸控延遲。
- **統一改用直接繪製 + 局部重繪**：
  - 全面以 **`M5.Display.startWrite()` / `M5.Display.endWrite()` 直接繪製**。
  - 互動操作只重繪變動區域（例如：滑動翻頁只重繪右側卡片區、點吉祥物只重繪角色框、調音量/亮度只重繪彈窗本身、電量更新只重繪頂部電量膠囊）。
- **開機無刷圖呈現**：
  - `setup()` 先呼叫 `M5.Display.setBrightness(0)` 關閉背光，完成第一幀完整繪製後再瞬間點亮至 NVS 記憶亮度，消除開機刷圖過程。

### 2. FreeRTOS 雙核防卡頓與硬體周邊規範
- **音訊與 SD 卡讀取獨立於 Core 1**：
  - 透過 `xTaskCreatePinnedToCore(..., 1)` 建立專屬 `AudioWorker` 任務搭配單槽覆寫佇列 `xQueueOverwrite`，所有 microSD WAV 讀取與 `M5.Speaker.playWav()` 都在背景執行，確保 Core 0 觸控輪詢（`vTaskDelay(1)`）零阻塞。
- **NVS 延遲防抖存檔（Debounced Save）**：
  - 音量、亮度、學習進度等設定調整時先即時更新記憶體與畫面，閒置約 `1.2 秒`（或關閉設定／離頁時）再寫入 Flash `Preferences`，避免每次點擊因 Flash 寫入造成停頓。
- **螢幕方向對齊 M5Launcher + 陀螺儀自動旋轉**：
  - Tab5 預設橫向統一採用 **`setRotation(3)`**（與 M5Launcher 方向一致）。
  - 採用低耗電 **BMI270 加速度計** 每 `350 ms` 輪詢一次（`< 0.2 ms` 零卡頓），平放桌面自動鎖定、橫向翻轉防抖後自動切換 `3 ↔ 1`，並於設定頁提供「自動旋轉開關」與「手動翻轉 180°」。
- **電量與系統設定標準配備**：
  - Tab5 電量顯示統一沿用 `cores3-intercom/tab5` 實機驗證過的 **`Tab5BatteryMonitor`**（INA226 電流＋2S 電壓濾波）。
  - 音量（`0～10` 格含靜音）與螢幕亮度（`1～10` 格）提供獨立設定並自動記憶於 NVS。

### 3. 兒童向 UI / UX 與多教材擴充設計方向
- **高 PPI 大字體原則**：
  - Tab5 為 5 吋 `294 PPI` 螢幕，繁中字型（`efontTW_24_b`）建議標題／卡片主字 `1.45x ~ 1.95x`、按鈕與選項 `1.2x ~ 1.65x`、英文主單字 `2.0x ~ 2.4x`，確保兒童閱讀清晰護眼。
- **寬敞分頁／可滑動版面**：
  - 單頁避免塞入過多元件；首頁建議採用「左側大尺寸可愛互動吉祥物＋右側 **2×2 寬敞大卡片**」，同時提供**手指左右滑動（Swipe）**、**大圓形翻頁箭頭 `◀ / ▶`** 與**底部圓點頁碼指示器 `● ○ ○`**。
- **可愛粉彩視覺風格**：
  - 採用草莓牛奶／馬卡龍粉彩配色、多色波點背景、圓角立體糖果按鈕與愛心／星星／大耳小兔等向量裝飾。
- **資料驅動與多教材書架擴充性**：
  - 內建核心資料確保離線即開即用，並支援自動掃描 microSD 卡子資料夾擴充新教材（如小六英文、康軒 / 翰林 / 何嘉仁 / 南一版本），各教材學習進度與錯題本依 `pack_id` 獨立存於 NVS 互不干擾。

---

## 編譯與匯出韌體

本倉庫統一鎖定 `platform = espressif32@54.3.21`（pioarduino `54.03.21`）。

執行一鍵建置並同步更新 `docs/firmware/`（自動產生 M5Launcher SD 檔、Web Serial `0x0` 合併檔、ESP Web Tools manifest 與目錄清單）：

```bash
python3 scripts/build_and_export.py
```

若只要編譯單一專案，例如：

```bash
python3 scripts/build_and_export.py --app english_trainer
```

---

## 檔案產出結構 (`docs/firmware/`)

- `<app>/<Name>_<Device>.bin`：純 App 韌體（即 PlatformIO 編譯出的 `firmware.bin`），**直接複製到 microSD 卡給 M5Launcher 載入**。
- `<app>/<app>_<device>_merged.bin`：使用 `esptool merge-bin` 合併 bootloader + partition table + boot_app0 + app 的單一 `0x0` 映像檔，供 **ESP Web Tools / esptool-js** 透過 Chrome USB 直接燒錄（注意：會覆蓋 M5Launcher）。
- `<app>/manifest_<app>_<device>.json`：ESP Web Tools 清單檔。
- `catalog.json`：GitHub Pages 網頁自動讀取的韌體總表。
