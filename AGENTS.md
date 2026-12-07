# M5KidsProjects 工作規則 (AGENTS.md)

本倉庫專門管理給小孩使用的 M5Stack **CoreS3 (ESP32-S3)** 與 **Tab5 (ESP32-P4)** 互動應用程式（如親子視訊對講機、國小英文單字練習等），並透過 GitHub Pages 提供 **M5Launcher SD 卡韌體下載** 與 **Chrome Web Serial 網頁燒錄器**。

## 一、 分支與版本控管原則
- 日常新增功能或修改程式時，請從 `main` 切出獨立功能分支（例如 `feat/kids-english-trainer`），經確認後再合併至 `main`。
- 禁止將真實家用 Wi-Fi SSID/密碼或任何個人敏感資訊寫入程式碼或提交至公開倉庫（`wifi.ini` 已列入 `.gitignore`）。

## 二、 PlatformIO 框架版本鎖定
- 所有專案的 `platformio.ini` 統一鎖定 **`platform = espressif32@54.3.21`**（對應 pioarduino `54.03.21` / Arduino-ESP32 `3.2.1` / IDF `5.4.0`），禁止使用未鎖版本的 `platform = espressif32`。
- 禁止同時平行執行兩個 `pio run`，避免套件目錄鎖衝突。

## 三、 M5Launcher、Android APK 與 GitHub Pages 同步規範
- **強制同步網頁**：**若任何專案修改到程式或新增新的功能，必須同步更新 `https://vincenthsu0708-blip.github.io/M5KidsProjects/` 網頁**（包含 `docs/firmware/` 內的 `.bin` / `.apk`、`docs/firmware/catalog.json` 與 `docs/index.html` 快捷導覽），確保網頁下載與版本資訊一致。
- CoreS3 與 Tab5 兩台裝置皆已安裝 **M5Launcher**。
- 每次完成 ESP 韌體修改後，請執行 `python3 scripts/build_and_export.py`：
  1. 驗證各目標（`cores3` / `tab5`）編譯通過。
  2. 產出 **M5Launcher SD 卡專用**純 App 映像檔（`docs/firmware/<app>/<app>_<device>.bin`，直接複製自 `.pio/build/<env>/firmware.bin`），放入 microSD 卡即可在螢幕上切換不同程式。
  3. 產出 **Chrome Web Serial (ESP Web Tools / esptool-js)** 用的 `0x0` 單一合併檔（`docs/firmware/<app>/<app>_<device>_merged.bin`）與 `manifest_*.json`，並更新 `docs/firmware/catalog.json`。
- 每次完成 `projects/eink-english-apk` 修改後，請執行 `python3 projects/eink-english-apk/scripts/sync_assets.py` 並以 Gradle 重新編譯 `.apk`，同步更新 `docs/firmware/english_trainer/` 內的 APK 與 `docs/firmware/catalog.json`（版本號、大小、SHA256）。
- 提醒：透過 USB 燒錄 `merged.bin` 至 `0x0` 會覆蓋整顆 Flash（含 M5Launcher）；日常切換多個小孩程式請優先使用 M5Launcher SD 卡載入純 App `.bin`。

## 四、 Tab5 繪圖效能、FreeRTOS 與兒童 UI 標準（後續專案強制遵守）
- **嚴禁全螢幕 `1280×720` PSRAM Sprite 軟體轉置**：移除 `1.84 MB` 全螢幕 `M5Canvas` `pushSprite(0, 0)` 做法，一律改以 **`M5.Display.startWrite()` / `M5.Display.endWrite()` 直接繪製**，搭配**局部重繪（Partial Redraw）**與**開機背光先關後亮**（先 `setBrightness(0)` 畫完首幀再恢復 NVS 亮度）。
- **FreeRTOS 雙核防卡頓**：音訊播放與 SD 卡讀取必須放在 Core 1 獨立任務（搭配 `xQueueOverwrite`），NVS 寫入須做延遲防抖（~1.2s），主迴圈使用 `vTaskDelay(1)` 維持觸控即時跟手。
- **方向對齊與自動旋轉**：Tab5 預設使用 `setRotation(3)` 對齊 M5Launcher，並以低耗電 BMI270 加速度計輪詢（`350 ms`）實作 `3 ↔ 1` 自動旋轉＋設定頁手動翻轉／開關。
- **兒童向 UI 與擴充性**：字體配合 5 吋 `294 PPI` 放大（主標題/卡片 `1.45x~1.95x`、按鈕 `1.2x~1.65x`）、避免單頁硬塞卡片（改用 2×2 寬敞滑動卡片＋左右圓形翻頁鍵＋底部圓點頁碼）、維持可愛馬卡龍粉彩與大吉祥物風格，並採用 SD 卡資料驅動多教材書架架構。

## 五、 每階段進度同步與雲端保存規範
- **同步更新 `README.md` / `AGENTS.md`**：每完成一個階段或功能修改，必須同步更新對應專案或根目錄的 `README.md`（記錄最新進度、功能變更與待辦事項）；若開發流程或規範有調整，同步更新本 `AGENTS.md`，方便下次開啟新對話無縫接軌。
- **強制 `git commit` 與 `git push`**：雲端 VM 非永久儲存，每完成一個階段任務並驗證編譯與匯出通過後，必須執行 `git commit` 並 `git push` 至 GitHub，確保所有修改與韌體產出真正保存。

