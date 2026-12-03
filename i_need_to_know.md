# 兒童英文學習互動遊戲 APK（彩色電子墨水屏閱讀器）開發學習筆記

> 對應專案：`M5KidsProjects`（延伸自 [`projects/tab5-english-trainer`](projects/tab5-english-trainer/README.md) 國小五年級英文單字樂園）  
> 目標裝置：7～8 吋開放式 Android 彩色電子墨水屏閱讀器（如 BOOX Go Color 7 Gen II、Bigme B751CS）

---

## 一、選型決策總結

### 1. 最終推薦路線：**HTML5/CSS/JS 前端 + 離線 MP3 + 輕量 Android WebView 外殼（Kotlin / Gradle）**
- **為什麼不直接寫純原生 Android (Jetpack Compose / XML)？**
  - 前端 HTML/CSS/JS 開發與預覽最快，且可直接複用 `tab5-english-trainer/data/vocab_grade5.json` 的 160 字題庫結構與遊戲邏輯（單元地圖、單字卡、聽音選字、中英配對、字母磚拼字）。
  - 同一套 HTML5 介面未來也能同步部署到 GitHub Pages 供平板／電腦瀏覽器使用。
- **為什麼優先選「極簡 Kotlin WebView Wrapper」，其次才是 Capacitor？**
  - **極簡 Kotlin WebView 外殼**：無需維護龐大的 `node_modules` 與外掛相容性，直接使用本機已就緒的 `Gradle 8.8 + OpenJDK 21 + Android SDK (android-34/35/36)` 即可打包；外殼僅約 1～2 MB，對鎖定導覽、攔截外部連結、沉浸式全螢幕控制最直覺。
  - **Capacitor (`@capacitor/android`)**：適合未來前端導入 Vite / React / Vue 或需要大量原生硬體外掛時使用；本機已有 `Node v22.23.5`，同樣可直接編譯。
- **電子紙專屬 SDK（如 BOOX OnyxAndroidDemo / EPDController）的取捨**：
  - **第一版不建議引入**：BOOX 與 Bigme 各自有私有刷新 API，導入後會喪失跨品牌相容性，且閱讀器系統層本身已提供「App 優化（快速模式 / 普通模式 / Regal / 全刷頻率）」設定。
  - **何時才考慮導入？**：僅在「手寫筆低延遲書寫（如英文字母描紅）」或「需要程式碼強制觸發全刷清除殘影」時，再以反射或可選模組方式接入 BOOX SDK。

---

## 二、關鍵踩坑點與避雷清單

### 1. 彩色電子墨水屏（Kaleido 3）動畫與殘影控制
- **禁用連續 CSS 動畫與漸變**：取消 `transition`、`box-shadow` 柔和陰影、呼吸燈、進度條平滑滑動、彩帶飄落等高幀率動畫；改為**瞬時狀態切換**（按下去立刻變粗框或反白）。
- **高對比配色原則**：Kaleido 3 彩色濾光片解析度為 150 PPI（黑白為 300 PPI），飽和度偏柔和。文字務必維持 **純黑 `#000000` 配純白 `#FFFFFF`**，按鈕與卡片改用 **粗邊框（`2px–3px solid #111`）＋ 淺色底塊** 取代細微灰階陰影。
- **避免長捲動列表**：電子紙捲動容易拖影，比照 Tab5 兒童 UI 標準，採用 **固定分頁（2×2 卡片＋大翻頁按鈕）**，不讓頁面出現捲軸（`overflow: hidden`）。

### 2. 離線發音策略（MP3 vs. WAV vs. Android TTS）
- **不要直接搬運 ESP32 的 WAV**：`tab5-english-trainer` 為了 ESP32-P4 硬體解碼便利使用 483 組 WAV；在 Android APK 內改用 **MP3（64–96 kbps, 24 kHz 單聲道）**，體積可壓縮至約 **8～12 MB**，且 Android WebView 的 HTML5 `<audio>` 原生支援硬體解碼、零延遲。
- **直接複用現有語音腳本**：修改 `projects/tab5-english-trainer/scripts/generate_audio_pack.py`，在 `edge-tts` 輸出階段直接保留 `.mp3`（略過轉 WAV 步驟），即可無痛產出標準語速、0.75x 慢速與完整例句三種音檔。
- **WebView 自動播放權限**：在 Kotlin 中務必設定 `webView.settings.mediaPlaybackRequiresUserGesture = false`，避免測驗題「自動播音」被瀏覽器安全策略擋掉。

### 3. 本機資源載入：`WebViewAssetLoader` 取代 `file://`
- 現代 Android WebView 對 `file:///android_asset/` 施加嚴格的 CORS 限制，會導致 `fetch('data/vocab_grade5.json')` 失敗。
- **正解**：使用 AndroidX `WebViewAssetLoader`，將 `assets/www/` 映射到虛擬網域 `https://appassets.androidplatform.net/assets/index.html`。完全離線、不需網路權限，且 `fetch()`、`localStorage`、`<audio>` 全部正常運作。

### 4. 防誤觸、防跳出與兒童鎖定（Kiosk 模式）
- **攔截外部連結**：覆寫 `WebViewClient.shouldOverrideUrlLoading()`，只允許 `appassets.androidplatform.net` 網域；所有外部網址（`http://`, `https://`, `intent://`）一律攔截不開啟系統瀏覽器。
- **沉浸式全螢幕＋停用返回鍵誤觸**：隱藏系統狀態列與導覽列，攔截硬體/手勢返回鍵（改為「雙擊或家長長按角落 3 秒＋輸入簡易算術題」才可退出）。
- **裝置層級鎖定**：搭配 Android 內建 **「固定螢幕（Screen Pinning）」** 或 `startLockTask()`，即可在不 root 的情況下防止小朋友切去其他 App。

---

## 三、Remote 環境盤點與下一步實作指令

### 已確認可用的 Remote 工具鏈
- **Java**：OpenJDK `21.0.13`
- **Gradle**：`8.8`
- **Android SDK**：`/opt/android-sdk`（`platforms`: `android-34` / `35` / `36`；`build-tools`: `33.0.2` / `34.0.0` / `35.0.0`）
- **Node.js / npm**：`v22.23.5` / `12.2.2`
- **Python**：`3.12.16`

### 下一步實作指令參考
```bash
# 1. 從 main 切出新功能分支（遵守 M5KidsProjects/AGENTS.md）
cd /home/antigravity/vincenthsu0708-blip/M5KidsProjects
git checkout -b feat/eink-english-apk

# 2. 建立專案目錄結構（HTML5 前端 + Android WebView 外殼）
mkdir -p projects/eink-english-apk/web/{data,audio,js,css}
mkdir -p projects/eink-english-apk/android/app/src/main/{java/com/m5kids/englisheink,assets/www}

# 3. 複製既有國小五年級 160 字題庫
cp projects/tab5-english-trainer/data/vocab_grade5.json projects/eink-english-apk/web/data/

# 4. 編譯離線 Debug APK（待建立 Gradle 專案檔後執行）
export ANDROID_HOME=/opt/android-sdk
cd projects/eink-english-apk/android
gradle assembleDebug
# 產出位置：app/build/outputs/apk/debug/app-debug.apk
```
