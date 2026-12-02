# Tab5 Intercom

Tab5 對講端使用 **PlatformIO + Arduino (`M5Unified` + `M5GFX`)**，透過板載 ESP32-C6 SDIO Wi-Fi 與 CoreS3 交換 [`../protocol.md`](../protocol.md) 控制信令（TCP 埠 `8080` NDJSON），並具備本地半雙工 PTT 麥克風／喇叭自測。

---

## Tab5 關鍵硬體與編譯參數（ESP32-P4 + ESP32-C6）

- **主控與記憶體**：ESP32-P4（360 MHz）、16 MB Flash、PSRAM（`BOARD_HAS_PSRAM`，160 KB PTT 緩衝區配置於 PSRAM）。
- **板型與框架基準**：鎖定 `platform = espressif32@54.3.21`（Arduino `3.2.1`），`board = esp32-p4-evboard`。
- **顯示與觸控**：5.0 吋 1280×720（橫向 `setRotation(1)`），直接使用 `M5GFX` 繪製繁體中文可愛粉彩介面（「小熊波波對講機」，內建 `efontTW_24_b` 字型＋向量小熊圖示），保留左側畫面區域供 Phase 4B 放大顯示 CoreS3 QVGA JPEG 即時影像。
  - **編譯必要設定**：`platformio.ini` 須包含 `-Wl,--wrap=esp_lcd_new_panel_io_i2c_v2` 並於 `src/main.cpp` 實作 `__wrap_esp_lcd_new_panel_io_i2c_v2`，避免 `M5GFX 0.3.0` 未使用的 `Panel_LT8912B` HDMI 驅動引入 I2C 符號衝突。
- **無線模組（ESP32-C6 Hosted Wi-Fi SDIO）**：
  - `CLK=12`, `CMD=13`, `D0=11`, `D1=10`, `D2=9`, `D3=8`, `RST=15`（於 `WiFi.mode(WIFI_STA)` 前透過 `WiFi.setPins()` 註冊）。
  - `WiFiServer(8080)` 於 `WL_CONNECTED` 成功後才啟動。
  - **純軟體 RF 調校**：啟動與切換設定檔時關閉休眠（`WiFi.setSleep(false)` ＋ `esp_wifi_set_ps(WIFI_PS_NONE)`）、強制 `WIFI_BW_HT20`（20 MHz 頻寬）、請求最高 TX 功率 `20.0 dBm`（`80 × 0.25 dBm`）；`DirectAp` 模式試啟混合 `11B | 11G | 11N | LR`（若 C6 `esp_wifi_remote` 拒絕 `LR` 則安全退回 `11B | 11G | 11N`），`HomeLan` 則維持標準 `11B | 11G | 11N (| 11AX)` 以確保路由器相容性，並於串口印出 `[RF]` 回讀日誌。
- **音訊編解碼與功放（共用 `I2S_NUM_0`）**：
  - 喇叭：`ES8388`（`I2S DOUT = GPIO 26`），PI4IO1 功放開關由 `M5Unified` 自動控制。
  - 麥克風：`ES7210`（`I2S DIN = GPIO 28`）。
  - 採**半雙工（Half-duplex）PTT 互斥切換**（16 kHz / 16-bit 單聲道），與 CoreS3 音訊規格一致以利 Phase 4B UDP 互通，接通後於 Core 0 專屬 `AudCore0` 任務執行。
- **電源電量過濾與螢幕亮度記憶**：
  - 透過 `INA226` `readShuntCurrent()` 驗證 I2C 成功並結合充放電流向、`>350 mV` 鋸齒波偵測（30 秒冷卻＋連 40 次平穩才轉回電池）與 `EMA` 平滑，避免接 USB 無電池或浮充時電量在 `0%`／`100%` 跳動。
  - 右側面板提供 `功能設定` 鍵調整 8 段螢幕亮度（最低保留基本可視度）與「通話預設鏡頭：開／關」（出廠預設「關（純語音起步）」），皆透過 `Preferences` (NVS) 斷電記憶；來電時自動儲存並切回接聽畫面。
  - 頂部標題列透過 PSRAM `1280×78` `LGFX_Sprite` (`headerSprite`) 僅在狀態實際變動時離屏更新，消除 3 秒週期閃爍。
- **前鏡頭 (`SC202CS` 2MP MIPI-CSI) 與 Phase 4C 雙向視訊發送**：
  - **硬體管線 (`src/tab5_camera.{h,cpp}`)**：由 `LEDC_TIMER_3` / `LEDC_CHANNEL_7`（全域 `PLL_F80M` 時脈，完全避開背光 `Timer 0/Ch 0`）輸出 `24 MHz` XCLK 至 `GPIO 36`、透過 `PI4IOE(0)` bit 6 (`CAM_RST`) 重置後經 `M5.In_I2C` (`0x36`) 驗證 Chip ID `0xEB52` 與寫入 `1280×720 RAW8 1-lane 576Mbps` 暫存器，再串聯 ESP32-P4 硬體 `CSI → ISP (BGGR→RGB565) → PPA (640×360 預覽／320×176 縮放＋鏡像) → 硬體 JPEG (Q60)`，並於本機「前鏡頭測試」實測 `fps=6.4–6.8`、`tout=0`、`jpg=2.0–4.5 KB (45.1 ms)` 與重啟 `0 B` PSRAM 洩漏。
  - **通話串流、開關鏡頭、弱訊保護與 Wi-Fi 訊號顯示 (`src/tab5_video_streamer.{h,cpp}` & `src/main.cpp`)**：
  - 接通通話時於 Core 0（`priority 1`，低於 `AudCore0` `priority 3`）壓出 `320×176` Q60 JPEG 經 UDP `8082` 送往 CoreS3（有人講話自動降頻至 `320 ms` 讓路給語音），曝光暫存器寫入安全延後回 Core 1 `M5.In_I2C` 執行；右側面板右上角顯示 `160×88` 不遮擋對方畫面的「我的畫面」自拍小窗（點擊切換左右鏡像）。
  - 頂部標題列新增 Wi-Fi `RSSI` `4` 格訊號條＋`dBm` 膠囊（`EMA` 平滑＋`2 dBm` 死區）；通話中左下角原 `叮咚測試` 位即時切換為「關閉鏡頭／開啟鏡頭／弱訊暫停」切換鈕，並與 CoreS3 透過 TCP `8080` `video_state` 協同：若連 `3 秒` `<= -80 dBm` 自動暫停視訊保語音，回穩 `>= -73 dBm` 連 `5 秒`（且滿 `6 秒`）自動恢復。

---

## 連線模式：預設直連 SoftAP（免設定），後續可一鍵切 Home LAN

1. **Direct SoftAP（預設，免建立 `wifi.ini`）**：
   - 開機預設連入 CoreS3 的 `CoreS3-Intercom` SoftAP（密碼 `intercom1234`），並自動撥號 `192.168.4.1:8080`。
2. **Home LAN（日後追加區網 Wi-Fi）**：
   - 複製 `wifi.ini.example` 為 `wifi.ini`（已列入 `.gitignore` 不會被 Git 追蹤），填入家裡路由器 `[wifi]` 的 `ssid` / `password` 與 `[intercom]` 中的 CoreS3 IP（`lan_peer_ip`）。
   - 若要開機直接走家裡 Wi-Fi，可將 `default_profile = lan`；或維持預設開機走 SoftAP，再點擊畫面右下角 `直連模式` 按鈕隨時切換。

---

## 編譯與部署步驟（PlatformIO／M5Launcher）

1. 進入 `projects/cores3-intercom/tab5` 目錄。
2. 編譯產生韌體：
   ```bash
   pio run
   ```
3. **部署方式 A — Tab5 已安裝 M5Launcher（建議）**：
   - **絕對不要**執行 `pio run -t upload`（USB 整機燒錄會直接洗掉 M5Launcher）。
   - 只複製 **`.pio/build/tab5/firmware.bin`**（不要複製 `bootloader.bin` 或 `partitions.bin`）並改名（例如 `Tab5_Intercom_4A.bin`），放入 **FAT32** microSD 卡或透過 M5Launcher **WUI** 網頁上傳安裝至 OTA 槽位。
   - 重開機於啟動畫面點擊螢幕中央 1/3 區域即可從 M5Launcher 啟動，仍可隨時插 USB 純看串口日誌：
     ```bash
     pio device monitor --port COM6 --baud 115200
     ```
4. **部署方式 B — 未使用 M5Launcher（直接 USB 整機燒錄）**：
   ```bash
   pio run -t upload --upload-port COM6
   pio device monitor --port COM6 --baud 115200
   ```
