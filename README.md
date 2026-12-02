# M5KidsProjects

專為親子與兒童互動設計的 **M5Stack CoreS3 (ESP32-S3)** 與 **M5Stack Tab5 (ESP32-P4)** 韌體專案集，獨立於工作用專案管理。

## 網頁下載與燒錄入口 (GitHub Pages)

開啟專案網頁即可直接下載 **M5Launcher SD 卡專用 `.bin`**，或使用 **Chrome / Edge Web Serial** 直接燒錄：

👉 **https://vincenthsu0708-blip.github.io/M5KidsProjects/**

> **日常使用建議（保留 M5Launcher）**：
> CoreS3 與 Tab5 皆已安裝 **M5Launcher**。建議從網頁下載「**M5Launcher SD 卡專用 `.bin`**」（純 App `firmware.bin`）存進 microSD 卡，小朋友就能直接在螢幕選單自由切換對講機、英文單字練習等不同程式，不必每次接 USB 線重燒！

---

## 專案列表

| 專案資料夾 | 名稱 | 支援裝置 | 說明 |
|---|---|---|---|
| `projects/cores3-intercom` | 親子視訊對講機 (Intercom) | CoreS3 + Tab5 | 雙向 PTT 語音＋即時影像對講機，支援 SoftAP 直連與區網 Wi-Fi |
| `projects/tab5-english-trainer` | 國小五年級英文單字樂園 | Tab5 | 教育部 108 課綱小五 160 字、離線真人標準/慢速發音、例句填空與 Duolingo 風闖關測驗 |
| `projects/cores3-ble-media` | CoreS3 BLE 藍牙多媒體遙控器 | CoreS3 | BLE HID 藍牙媒體遙控器（LVGL 介面＋FACES Gamepad3 實體按鍵支援） |

---

## 編譯與匯出韌體

本倉庫統一鎖定 `platform = espressif32@54.3.21`（pioarduino `54.03.21`）。

執行一鍵建置並同步更新 `docs/firmware/`（自動產生 M5Launcher SD 檔、Web Serial `0x0` 合併檔、ESP Web Tools manifest 與目錄清單）：

```bash
python3 scripts/build_and_export.py
```

若只要編譯單一專案，例如：

```bash
python3 scripts/build_and_export.py --app intercom
```

---

## 檔案產出結構 (`docs/firmware/`)

- `<app>_<device>.bin`：純 App 韌體（即 PlatformIO 編譯出的 `firmware.bin`），**直接複製到 microSD 卡給 M5Launcher 載入**。
- `<app>_<device>_merged.bin`：使用 `esptool merge-bin` 合併 bootloader + partition table + boot_app0 + app 的單一 `0x0` 映像檔，供 **ESP Web Tools / esptool-js** 透過 Chrome USB 直接燒錄（注意：會覆蓋 M5Launcher）。
- `manifest_<app>_<device>.json`：ESP Web Tools 清單檔。
- `catalog.json`：GitHub Pages 網頁自動讀取的韌體總表。
