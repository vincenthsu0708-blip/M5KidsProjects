# CoreS3 / Tab5 Intercom

兩台設備使用各自獨立的韌體專案；共用的通話流程與控制訊息定義在 [`protocol.md`](protocol.md)。

- CoreS3：PlatformIO / Arduino 專案位於 [`cores3/`](cores3/)。
- Tab5：PlatformIO / Arduino 專案位於 [`tab5/`](tab5/)（ESP32-P4 + ESP32-C6 SDIO Wi-Fi，預設免設定直連 `CoreS3-Intercom` SoftAP，並支援日後切換 `Home LAN` Wi-Fi）。

> 註：本專案目前採用 **PlatformIO + Arduino (`M5Unified` + `M5GFX`)** 實作「CoreS3 ↔ Tab5 區域網路／SoftAP 直連對講機」，並保留未來隨時改刷 ESPHome 接入 Home Assistant (`go2rtc`) 的彈性。

---

## CoreS3 關鍵硬體參數與腳位規範（GC0308 / ES7210 / AW88298）

為避免設定錯誤，所有腳位與介面參數已集中於 [`cores3/src/intercom_config.h`](cores3/src/intercom_config.h)：

- **主控與記憶體**：ESP32-S3（240 MHz 雙核）、16 MB Flash、8 MB Octal PSRAM（鏡頭緩衝區使用 `CAMERA_FB_IN_PSRAM`）。
- **螢幕與觸控**：2.0 吋 ILI9342C（320×240）、FT6336U 電容觸控（由 `M5Unified` 管理）。
- **內部電源與擴充晶片**：AXP2101 PMIC、AW9523B IO 擴充晶片（I2C 位址 `0x58`），由 `M5.begin()` 初始化並透過 `M5.In_I2C` 共用。
- **攝影機模組（GC0308，0.3 MP）**：
  - `VSYNC`: GPIO 46 ｜ `HREF`: GPIO 38 ｜ `PCLK`: GPIO 45
  - `DATA (D0–D7)`: `[39, 40, 41, 42, 15, 16, 48, 47]`
  - **注意**：SCCB I2C 必須複用 `M5.In_I2C.getPort()`（`pin_sccb_sda = -1`、`pin_sccb_scl = -1`、`pin_pwdn = -1`、`pin_reset = -1`、`pin_xclk = -1`），否則會與 `M5Unified` 搶佔 I2C 匯流排或導致 AW9523B 供電喚醒失敗。
- **音訊編解碼與功放**：
  - 雙麥克風：ES7210（I2S DIN: GPIO 14）
  - 喇叭功放：AW88298 16-bit I2S（I2S DOUT: GPIO 13，1W 喇叭）
  - **重要限制**：`M5Unified` 的 `M5.Mic` 與 `M5.Speaker` 共用 I2S 驅動資源，預設僅支援**半雙工（Half-duplex，如按住說話 PTT）**；Arduino 環境亦無內建 ESP-ADF 回音消除（AEC）。
- **底座擴充（M5GO Bottom 實測 M-Bus Pin 23）**：
  - 雙側 10 顆 WS2812/SK6812 RGB LED：實機接線對應 CoreS3 **`GPIO 13`**（M-Bus Pin 23，與 `I2S_DOUT` 共用），採用**分時多工 RMT 驅動**（僅於 `M5.Speaker` 停止時短暫佔用並隨即釋放），啟動後鎖定 **50% 亮度（`128/255`）**：待命熄滅、去電琥珀慢閃、來電藍青快閃、通話中綠燈、按住說話紅燈；喇叭實際發聲期間因 `GPIO 13` 傳輸 I2S 音訊會短暫白光閃爍，播放結束後立即自動歸零或恢復狀態燈色。

---

## 編譯與燒錄步驟（PlatformIO）

1. 進入 `projects/cores3-intercom/cores3` 目錄。
2. 複製 `wifi.ini.example` 為 `wifi.ini`，填入區域網路 Wi-Fi SSID 與密碼（`wifi.ini` 已列入 `.gitignore`，不會被提交）。
3. 編譯：
   ```bash
   pio run
   ```
4. 連接 CoreS3 USB-C 並燒錄與監看序列埠：
   ```bash
   pio run -t upload -t monitor
   ```
   > 若無法自動進入燒錄模式，長按側面 Reset 鍵約 2 秒直到內部綠燈亮起後放開再重試。

---

## 執行計畫（Phase 1 – Phase 4）

- [x] **Phase 1 — 專案骨架與硬體基準**：建立 `platformio.ini`、`load_wifi_config.py`、`intercom_config.h` 與硬體自檢／鏡頭預覽測試畫面，實機驗證通過。
- [x] **Phase 2 — 本地影音自測**：實機驗證通過（`frame2jpg()` Q60 約 `8.5 fps`、`4.6–5.5 KB/幀`、`70 ms/幀`、`fail=0`、Heap/PSRAM 無洩漏；PTT 錄放切換正常，峰值 `3538`/`3624`）。
- [x] **Phase 3 — CoreS3 Wi-Fi／SoftAP、控制信令與 LED 狀態燈**：實機驗證通過（`CoreS3-Intercom` SoftAP / STA 切換、TCP `8080` NDJSON 狀態機、`Call` / `Cam + JPG` 觸控防誤觸與 M5GO Bottom3 `GPIO 13` 分時多工 50% LED Bar 皆於實機通過）。
- [x] **Phase 4A — Tab5 對講端建立與雙機 TCP `8080` 信令互通**：實機驗證通過（Tab5 `Direct SoftAP` 連入 CoreS3、TCP `8080` 雙向呼叫／接聽／拒接／掛斷同步與可愛繁體中文小熊介面無裁切）。
- [x] **Phase 4B — 即時影音 UDP 串流整合**：實機驗證通過（雙向 UDP `8081` 40 ms PCM 半雙工語音清晰無斷音、UDP `8082` QVGA JPEG 即時畫面顯示於 Tab5，雙核分工運作穩定）。
  - 共用封包標頭位於 [`shared/media_proto.h`](shared/media_proto.h)。
  - **UDP `8081` 雙向半雙工 PTT 語音**：16 kHz / 16-bit PCM、每 `40 ms` 一包 `1292 bytes`（Tab5 獨立於 Core 0 `AudCore0` 任務執行），`3`-buffer Mic ping-pong 與 `8`-slot 喇叭環形緩衝。
  - **UDP `8082` CoreS3 → Tab5 即時影像**：CoreS3 Core 0 分片傳送 QVGA Q60 JPEG，Tab5 重組並放大 `2x`（`640×480`）顯示於通話舞台。
- [x] **電源電量修正與 NVS 亮度設定功能（雙機已編譯通過；CoreS3 電量／亮度已實機確認）**：
  - **Tab5 USB 電量穩定化**：針對 INA226 進行 I2C 成功檢查、充放電電流狀態機、空電容鋸齒波（`>350 mV` 跳變）與 `30 秒`冷卻＋連 `40 次`平穩（`20 秒`）保護，搭配 `EMA` 平滑消除插 USB 時 `0%`↔`100%` 亂跳，顯示 `USB 供電中`／`電量 XX% 充電`／`滿電 插電`。
  - **Tab5 頂部標題列雙緩衝消閃**：取消每 3 秒重畫，改於 PSRAM 建立 `1280×78` `LGFX_Sprite`，僅在內容變化時離屏渲染一次貼上。
  - **CoreS3 頂部電量圖示＋通話防晃動閃爍修復**：透過 AXP2101 顯示百分比＋迷你電池圖示或 `USB插電`；通話與待命狀態更新改採局部／離屏重繪，不再觸發 `fillScreen()` 造成螢幕晃動閃爍。
  - **雙機專屬「設定／功能設定」亮度頁**：支援 8 段亮度條與增減按鈕（最低亮度安全限制防黑屏），並以 `Preferences` 寫入 NVS 斷電記憶；來電時自動儲存並切回接聽畫面。
- [x] **Phase 4C 前置驗證 — Tab5 前鏡頭 (`SC202CS`) 獨立驗證（實機驗收通過）**：
  - 於 `COM6` 實機測得：`LDO Ch3 = 2500 mV`、`XCLK GPIO 36 = 23,981,265 Hz`（背光無影響）、`I2C 0x36 = 0xEB52`、連續 `147` 幀零逾時（`tout=0`、`fps=6.4–6.8`）、`320×176` 硬體 JPEG Q60 `2,091–4,567 bytes`（`45.0–45.8 ms`、`ok=1`），停止後空餘 PSRAM 完整歸還為 `31,308,084 bytes`（`0 B` 洩漏）。
- [x] **Phase 4C — 雙向同步視訊（實機確認雙方畫面正常顯示）**：
  - **UDP `8082` 對稱雙向視訊**：複用既有 `VideoChunkHeader`（[`shared/media_proto.h`](shared/media_proto.h)），雙機皆於本機 `VideoReceiver` 監聽 `8082`，並從獨立臨時埠寄送分片 JPEG 給對端 `8082`。
  - **Tab5 發送與「我的畫面」自拍小窗 (`tab5/src/tab5_video_streamer.{h,cpp}`)**：`Tab5VidTx` 執行於 **Core 0（`priority 1`，低於 `AudCore0` `priority 3`）**，擷取 `320×176` 硬體 JPEG（裁除尾端對齊位元組至 `FF D9`）並將曝光暫存器寫入安全延後回 Core 1 `M5.In_I2C`；右側上方拆出「掛電話」與不遮擋對方畫面的 `160×88`「我的畫面」自拍預覽卡（點擊切換鏡像），且消除 `esp_cache_msync` `UNALIGNED` 錯誤日誌。
  - **CoreS3 接收與滿版通話介面 (`cores3/src/video_receiver.{h,cpp}`)**：CoreS3 通話中採 `24 px` 頂部離屏 HUD Sprite ＋ 中央 `320×176` 1:1 Tab5 即時影像 ＋ 底部 `40 px`「按住說話／掛電話」；於 `drawJpg()` 前後補抽音訊，講話期間繪圖節流至 `250 ms` 以優先確保語音清晰不斷音。
- [ ] **Phase 4D — 通話鏡頭開／關、弱訊協同自動停影保語音與 Wi-Fi 訊號格顯示（雙機已編譯通過，待拉距實測）**：
  - **雙機 Wi-Fi 訊號強度監測與顯示**：Tab5（`WIFI_STA`）讀取 `WiFi.RSSI()` 顯示於頂部標題列新增訊號膠囊（`4 格條 + dBm`）；CoreS3 在 `StaConnected` 讀取 `WiFi.RSSI()`、在 `SoftAp` 改以 `esp_wifi_ap_get_sta_list()` 讀取已連入 Tab5 之真實 `sta[i].rssi`，顯示於待命頂部與通話 `24 px` HUD。採 `EMA`（`0.65/0.35`）與 `2 dBm` 視覺死區濾除抖動。
  - **雙向協同弱訊自動暫停畫面保語音**：任一方連續 `3 秒` `<= -80 dBm` 觸發 `weakPaused`（保留 `7 dB` 遲滯：回穩至 `>= -73 dBm` 連穩 `5 秒`且鎖定至少 `6 秒`才自動恢復），透過 TCP `8080` [`video_state`](protocol.md) 控制訊息協調雙邊暫停視訊傳送／繪圖，把空口頻寬全讓給純語音通話。
  - **通話中「開／關鏡頭」與設定頁「通話預設鏡頭：開／關」（NVS 記憶）**：CoreS3 底部列重排為「按住說話（`140 px`）／鏡頭開關（`84 px`）／掛電話（`80 px`）」；Tab5 通話中將原本不可按的 `叮咚測試` 位（`kBeepBtnRect`）切換為「關閉鏡頭／開啟鏡頭／弱訊暫停」切換鈕，關閉後立即釋放鏡頭硬體進入省電純語音模式，雙方舞台同步顯示可愛狀態提示卡（不殘留凍結舊幀）。雙機設定頁同步新增「通話預設鏡頭：開／關」切換（寫入 NVS `"intercom"` / `"def_cam_on"`，**出廠預設「關（純語音起步）」**以確保遠距接通穩定與省電，通話中仍可隨時手動開啟）。
  - **純軟體 RF 調校（選項 A，實機確認連線距離變遠）**：CoreS3 於啟用 `SoftAp` 前自動掃描 2.4 GHz 挑選最乾淨非重疊頻道（`11 / 6 / 1`）、雙端鎖定 `WIFI_BW_HT20`（20 MHz 頻寬）與明確請求最大 TX 功率 `20.0 dBm`（`80 × 0.25 dBm`，由晶片／區域上限裁切）並由 Tab5 補齊 `WiFi.setSleep(false)` ＋ `esp_wifi_set_ps(WIFI_PS_NONE)`；`SoftAp` / `DirectAp` 試啟混合長距協定 `11B | 11G | 11N | LR`（實測 Tab5 `ESP32-C6` 回報 `bw=1(err=0) proto=0x0F(req_err=0) tx=20.00dBm ps=0`、`ch=11`，且使用者實機確認連線距離變遠；`HomeLan` / CoreS3 `STA` 嚴格維持標準協定不啟 `LR`）。
