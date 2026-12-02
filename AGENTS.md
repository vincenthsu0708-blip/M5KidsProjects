# M5KidsProjects 工作規則 (AGENTS.md)

本倉庫專門管理給小孩使用的 M5Stack **CoreS3 (ESP32-S3)** 與 **Tab5 (ESP32-P4)** 互動應用程式（如親子視訊對講機、國小英文單字練習等），並透過 GitHub Pages 提供 **M5Launcher SD 卡韌體下載** 與 **Chrome Web Serial 網頁燒錄器**。

## 一、 分支與版本控管原則
- 日常新增功能或修改程式時，請從 `main` 切出獨立功能分支（例如 `feat/kids-english-trainer`），經確認後再合併至 `main`。
- 禁止將真實家用 Wi-Fi SSID/密碼或任何個人敏感資訊寫入程式碼或提交至公開倉庫（`wifi.ini` 已列入 `.gitignore`）。

## 二、 PlatformIO 框架版本鎖定
- 所有專案的 `platformio.ini` 統一鎖定 **`platform = espressif32@54.3.21`**（對應 pioarduino `54.03.21` / Arduino-ESP32 `3.2.1` / IDF `5.4.0`），禁止使用未鎖版本的 `platform = espressif32`。
- 禁止同時平行執行兩個 `pio run`，避免套件目錄鎖衝突。

## 三、 M5Launcher 與網頁燒錄產出規範
- CoreS3 與 Tab5 兩台裝置皆已安裝 **M5Launcher**。
- 每次完成韌體修改後，請執行 `python3 scripts/build_and_export.py`：
  1. 驗證各目標（`cores3` / `tab5`）編譯通過。
  2. 產出 **M5Launcher SD 卡專用**純 App 映像檔（`docs/firmware/<app>/<app>_<device>.bin`，直接複製自 `.pio/build/<env>/firmware.bin`），放入 microSD 卡即可在螢幕上切換不同程式。
  3. 產出 **Chrome Web Serial (ESP Web Tools / esptool-js)** 用的 `0x0` 單一合併檔（`docs/firmware/<app>/<app>_<device>_merged.bin`）與 `manifest_*.json`，並更新 `docs/firmware/catalog.json`。
- 提醒：透過 USB 燒錄 `merged.bin` 至 `0x0` 會覆蓋整顆 Flash（含 M5Launcher）；日常切換多個小孩程式請優先使用 M5Launcher SD 卡載入純 App `.bin`。
