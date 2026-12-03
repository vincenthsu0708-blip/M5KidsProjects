# 國小五年級英文單字樂園 — Android 通用離線 APK (`eink-english-apk`)

專為 **7～8 吋彩色電子墨水屏閱讀器（BOOX Go Color 7 Gen II / Bigme B751CS）**、**Android 手機** 與 **11 吋類紙護眼平板（TCL NXTPAPER Plus）** 打造的單一通用離線 `.apk`。

直接複用 [`tab5-english-trainer`](../tab5-english-trainer/README.md) 的 108 課綱國小五年級 160 字核心題庫（`vocab_grade5.json`）與 483 組離線 Microsoft Neural 真人語音包。

## 功能特色
- **100% 離線執行**：不申請 `INTERNET` 權限，透過 AndroidX `WebViewAssetLoader` 載入本機 HTML5 介面與 483 組離線語音檔（含標準、0.75x 慢速、完整例句與音效），無音檔時自動回退至 Android 本機 TTS。
- **三裝置自適應 + 雙主題切換**：
  - **電子紙高對比模式（預設）**：純白底、純黑字、粗黑框、**全面禁用 CSS 動畫與捲軸**，固定分頁切換零拖影。
  - **彩屏馬卡龍模式**：適合手機與 TCL NXTPAPER Plus，於右上角「⚙ 設定」一鍵切換。
- **兒童防誤觸／防跳出鎖定**：
  - 嚴格攔截所有外部網址，避免小朋友點出瀏覽器。
  - 沉浸式全螢幕＋攔截系統返回鍵誤觸退出；需於設定頁通過「家長簡易算術題」方可退出 App。
- **完整學習與測驗模式**：
  - 10 大主題單元地圖、單字複習卡（隱藏中文自測＋熟記標記）。
  - 綜合闖關 10 題（聽音選字、中英配對、例句填空、字母磚拼字）、5 顆愛心、Combo 連對、錯題本與一鍵重練。

## 本機同步資源與編譯 APK

```bash
# 1. 同步 HTML5 前端、vocab_grade5.json 與 483 組離線語音至 Android assets/www/
python3 projects/eink-english-apk/scripts/sync_assets.py

# 2. 使用 Gradle 編譯獨立離線 Debug APK
export ANDROID_HOME=/opt/android-sdk
cd projects/eink-english-apk/android
gradle assembleDebug
```

編譯完成後的 APK 位於：
`projects/eink-english-apk/android/app/build/outputs/apk/debug/app-debug.apk`
