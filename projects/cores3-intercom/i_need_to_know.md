# CoreS3 / Tab5 Intercom — 專案知識與決策文件

## 專案目標與目的
- **專案目標**：在 `projects/cores3-intercom` 建立可於區域網路及無路由器戶外環境運作的「雙向通話＋即時影像」對講機韌體（第一階段聚焦 CoreS3 PlatformIO / Arduino 端）。
- **專案目的**：解決家中房間對講（不依賴手機與外部伺服器）及戶外無 Wi-Fi 環境下的即時音視訊通話需求，同時保留未來改刷 ESPHome 接入 Home Assistant 的硬體彈性。

---

## 當前任務
- **目標**：在 **Phase 4D ＋ 選項 A 純軟體 RF 調校**（已實機確認連線距離變遠）基礎上，於雙機設定頁新增 **「通話預設鏡頭：開／關」（NVS 斷電記憶，出廠預設「關（純語音起步）」）**，強化遠距接通瞬間的穩定度與省電續航。
- **目的**：避免在 `-75 ~ -83 dBm` 遠距邊緣接通瞬間因雙邊相機同時啟動電流突波與 UDP `8082` 封包衝擊把脆弱連線擠斷，同時保留在設定頁切回預設視訊與通話中隨時手動開啟鏡頭的彈性。
- **範圍**：[`cores3/src/main.cpp`](cores3/src/main.cpp)、[`tab5/src/main.cpp`](tab5/src/main.cpp)、[`README.md`](README.md)、[`tab5/README.md`](tab5/README.md) 與本文件。
- **不處理事項**：不更動 [`shared/media_proto.h`](shared/media_proto.h) 與 [`protocol.md`](protocol.md)、不更動弱訊自動停影安全網邏輯，暫不涉入外接 MMCX 天線或 ADPCM 壓縮；Google 文件同步待權限開啟後再寫入。
- **最後更新日期**：2026-11-24
- **Google 文件同步**：[[cores3-intercom] i_need_to_know](https://docs.google.com/document/d/18SzIqMNhEBY3ZbF8uCjpQq2CdPJ8xh_9hgk8S-K74dQ/edit)（ID: `18SzIqMNhEBY3ZbF8uCjpQq2CdPJ8xh_9hgk8S-K74dQ`，目前因 `vincenthsu0708@gmail.com` 權限不足遭拒，待授權 Editor 或切換帳號後同步）

---

## 三分鐘導讀（目前最值得知道的三件事）
1. **GC0308 必須借用 `M5.In_I2C`**：CoreS3 的相機與音訊晶片是透過內部 AW9523B（I2C `0x58`）供電與控制，因此 `esp_camera` 不可自己重設 SDA/SCL 腳位，必須設為 `-1` 並傳入 `M5.In_I2C.getPort()`。
2. **Arduino 下 `M5.Mic` 與 `M5.Speaker` 為半雙工互斥**：兩者共用底層 I2S 資源且 Arduino 無內建 ESP-ADF 回音消除（AEC），因此第一版採用 **按住說話（PTT）** 半雙工模式來避免嘯叫。
3. **戶外無網路不走 ESP-NOW 傳影像**：ESP-NOW 單包上限 250 bytes 且頻寬有限，僅適合純語音或信令；戶外雙向視訊改採 **其中一台開 Wi-Fi SoftAP、另一台連入** 的直連模式。

---

## 系統如何運作（Phase 4D 雙向視訊／省電控制／弱訊保護基準）
- **雙機控制與網路基礎（`IntercomSignaling`，TCP `8080` ＋ 純軟體 RF 調校）**：
  - **CoreS3**：STA 連線逾時 `10 秒`自動退回 `CoreS3-Intercom` SoftAP；啟動 SoftAP 前會透過 `selectCleanSoftApChannel()` 快速掃描（每頻道上限 `80 ms`）加權評估鄰近頻道干擾並於 `{11, 6, 1}` 中選出最乾淨頻道（無干擾時預設 `Channel 11`），於 `applyCoreS3RfTuning()` 強制 `WIFI_BW_HT20`、`WIFI_PS_NONE`、`max_tx_power = 80 (20.0 dBm)`，且僅在 `SoftAp` 試啟混合 `11B | 11G | 11N | LR`（失敗自動退回 `11B | 11G | 11N`；`STA` 模式維持標準協定）；啟動 `WiFiServer(8080)` 並以非阻塞 `512B` NDJSON 驅動 `Idle ↔ Calling / Ringing ↔ Connected`，在 `Connected` 期間雙向交換 `video_state`（`cam_on`、`weak_pause`）狀態。
  - **Tab5**：先設定 ESP32-C6 SDIO 腳位（`WiFi.setPins(12,13,11,10,9,8,15)`）並關閉 Wi-Fi 省電休眠（`WiFi.setSleep(false)` ＋ `esp_wifi_set_ps(WIFI_PS_NONE)`），預設免設定走 `DirectAp` 連入 `CoreS3-Intercom`（亦可用 `wifi.ini` 切換同網段 `HomeLan`）；`applyTab5StaRfTuning()` 於每次連線前強制 `WIFI_BW_HT20`、`max_tx_power = 80 (20.0 dBm)`，於 `DirectAp` 試啟 `11B | 11G | 11N | LR`（若 ESP-Hosted C6 從機拒絕則安全退回 `11B | 11G | 11N`），`HomeLan` 維持標準 `11B | 11G | 11N (| 11AX)` 確保家用路由器相容；待 `WL_CONNECTED` 後再次鎖定 `PS_NONE`／TX 功率、啟動 `WiFiServer(8080)` 並每 `2.5 秒`自動撥號目標 IP；進入或離開 `Connected` 時透過 `syncCallStateTransition()` 統一啟停影音模組（若正在 `Settings` 或 `CameraTest` 會先安全退場釋放硬體，再進入 `Connected` 啟動雙向串流）。
  - **異常路徑**：對端斷線、`10 秒`無心跳或 `30 秒`響鈴逾時，兩端皆會強制關閉 UDP 串流、釋放鏡頭與音訊硬體並回到 `Idle`。
- **Wi-Fi RSSI 訊號量測與弱訊協同自動保語音（Phase 4D）**：
  - **雙端量測來源差異（`CoreS3SignalMonitor` / `Tab5SignalMonitor`，`1 Hz` 取樣）**：Tab5 與 `StaConnected` 模式之 CoreS3 透過 `WiFi.RSSI()` 讀取對 AP 訊號強度；**當 CoreS3 跑在 `SoftAp` 時 `WiFi.RSSI()` 會固定回 `0`，必須呼叫 `esp_wifi_ap_get_sta_list(&staList)` 讀取已連入裝置的 `sta[i].rssi`**。
  - **防抖與遅滯狀態機**：採 `EMA` 平滑（`0.65 / 0.35`）與 `2 dBm` 視覺死區避免數字與畫面微抖；當平滑 RSSI 連續 **`3 秒 <= -80 dBm`** 觸發 `weakPaused = true`，必須回穩至 **`>= -73 dBm` 連續 `5 秒`** 且進入弱訊滿 **`6 秒`** 才會自動解除，並於解除前透過 TCP `8080` `video_state` 通知對端同步停送／復送影像。
  - **顯示介面**：Tab5 頂部標題列（`headerSprite` `x=678..812`）新增 `4` 格訊號條＋`dBm` 膠囊（並將 SSID/IP 文字限定於 `x=672` 左側避免重疊）；CoreS3 於待命頂部與通話 `24 px` `hudSprite` 顯示 `4` 格訊號條＋`dBm`（`>=-60` 4 格、`>=-70` 3 格、`>=-78` 2 格、`<-78` 1 格）。
- **即時雙向半雙工 PTT 語音（`AudioPtt`，UDP `8081`，[`shared/media_proto.h`](shared/media_proto.h)）**：
  - **待機狀態（`Idle`）**：保有「按住說話」本地 5 秒 PSRAM 錄放趣味自測（與 Tab5 `叮咚！測試喇叭`）。
  - **通話前音訊調校與雙核隔離**：兩端皆將麥克風增益調為 `magnification = 5`、`noise_filter_level = 8`、`M5.Mic`/`M5.Speaker` DMA 任務優先級提高至 `4`（喇叭 `dma_buf_count = 8`、音量 `220`）；Tab5 接通後將全部 UDP `8081` 與 `I2S_NUM_0` 音訊處理交由 **Core 0 專屬任務 `AudCore0`（優先權 `3`，每 `2 ms` 執行）**，優先權高於視訊發送任務，且兩端按住通話期間取消會搶佔觸控與繪圖的刷新。
  - **通話中發送（`StreamTx`）**：按住畫面「按住說話」時先關閉並排空喇叭，再以 `3`-buffer 乒乓緩衝每 `40 ms` 產出 `640` 樣本 16-bit PCM，加上 `12 bytes` 標頭組成 `1292 bytes`（仍在單一 MTU 內免 IP 分片）寄往對方 UDP `8081`；期間丟棄來話保持半雙工防嘯叫。
  - **通話中接收（`StreamRx`）**：使用 `8`-slot 環形緩衝（上限 `kRxMaxQueue=5` 確保與 DMA 讀取中的 2 槽永遠互斥），累積 `2` 包（`80 ms`）或等逾 `70 ms` 啟動喇叭連續播放；對方靜音滿 `450 ms` 自動 `M5.Speaker.end()` 並觸發 CoreS3 補刷 `GPIO 13` LED 回 50% 綠燈。
- **即時雙向視訊與「開／關鏡頭」省電控制（CoreS3 ↔ Tab5，對稱 UDP `8082`，Phase 4C/4D）**：
  - **有效開鏡規則（`syncEffectiveVideoTx()`）**：每次進入／離開通話皆將 `userCamEnabled` 重設為 NVS 記憶之 `defaultCallCamEnabled`（**出廠預設 `false`＝純語音起步**，可於設定頁切換開／關），僅在 **`userCamEnabled && !localWeak && !peerWeak`** 為真時才啟動該端鏡頭發送任務；任一條件不滿足即刻呼叫 `stop()` 完全釋放相機供電／PSRAM／Wi-Fi 上行，並立即透過 `video_state` 通知對端同步顯示提示卡；恢復開啟則等待未按住 PTT 且遵守 `3000 ms` 重試冷卻時間避免反覆爆衝，確保對端關鏡或弱訊停影時立即清除 `videoEverDrawn`/`connVideoEverDrawn`（不殘留凍結舊幀且持續排空晚到 UDP 封包）。
  - **CoreS3 端（`VideoStreamer` 送 + `VideoReceiver` 收）**：
    - **發送**：在 Core 0 `VidTx` 任務（優先權 `1`）抓 GC0308 `QVGA` 幀、`frame2jpg(Q60)`、立即歸還 `fb`、切成上限 `1200 bytes` 分片從臨時埠寄往 Tab5 UDP `8082`（平時休 `30 ms`；有人講話自動降頻至 `110 ms`／片間 `1000 us`）。
    - **接收與 3 按鈕滿版介面**：`VideoReceiver` 綁定 UDP `8082` 並於 PSRAM 配置 `32 KB` 組裝緩衝區；`Connected` 畫面為 **`24 px` 頂部離屏 HUD Sprite（狀態／`4 格 RSSI + dBm + 幀率或狀態`／電量） ＋ 中央 `320×176`（`y=24..199`）1:1 `drawJpg()` 顯示 Tab5 畫面（關鏡或弱訊時顯示可愛小熊狀態卡） ＋ 底部 `40 px` 三按鈕列（「按住說話 `140 px`／鏡頭開關 `84 px`／掛電話 `80 px`」）**。Core 1 主迴圈在 `drawJpg()` 前後皆補抽 `audioPtt.updateCallStream()`，講話期間繪圖節流至 `250 ms`。
  - **Tab5 端（`Tab5Camera` + `Tab5VideoStreamer` 送 + `VideoReceiver` 收）**：
    - **發送**：於 Core 1 呼叫 `tab5Camera.start(false)`（免配 `640×360` 預覽省約 `460 KB` PSRAM），由 **Core 0 `Tab5VidTx`（優先權 `1`）** 執行 `CSI → ISP → PPA 320×176(+鏡像) → 硬體 JPEG Q60`、`trimJpegEoi()` 裁齊 `FF D9` 後分片送往 CoreS3 UDP `8082`（平時幀間 `120 ms`；講話時降頻 `320 ms`／片間 `1200 us`），曝光暫存器寫入安全延後回 Core 1 `servicePendingI2c()`。
    - **接收、自拍小窗與鏡頭切換鈕**：左側舞台維持 `640×480` 2× 放大繪製 CoreS3 影像（對方關鏡／弱訊時顯示大字提醒）；右側上方為「掛電話」(`214×220`) 與「我的畫面」卡片(`220×220`，開啟時顯示 `160×88` 即時縮圖＋點切換鏡像，關閉／弱訊時顯示清晰文字狀態)，右下原本待機用之 `叮咚測試` 位（`kBeepBtnRect`）於通話中動態化身「關閉鏡頭／開啟鏡頭／弱訊暫停」按鈕。
- **M5GO Bottom 50% 亮度 LED Bar（`LedBar`，分時多工 `GPIO 13`）**：
  - 在 `!M5.Speaker.isRunning()` 時原子執行 `rmtInit` → `rmtWrite` → `rmtDeinit`：`StreamTx`（按住通話紅燈）＞ `Ringing`（藍青快閃）＞ `Calling`（琥珀慢閃）＞ `Connected`（綠燈）＞ `Idle`（熄滅）；對方講話（`StreamRx`）由喇叭暫管 `GPIO 13`（短暫白閃），停話 `350 ms` 後自動恢復綠燈。
- **雙機電量監測與電源防誤判（`Tab5BatteryMonitor` / `CoreS3BatteryState`）**：
  - **Tab5 (`INA226` + `IP2326`)**：每 `500 ms` 讀取前先呼叫 `Ina226.readShuntCurrent(&amp)` 檢查 I2C 回傳是否成功，綜合分流電流方向（`< -25 mA` 放電、`> 30 mA` 連 2 次充電）與無電池空電容鋸齒波／越界（跳變 `> 350 mV` 或電壓 `< 5600 / > 8650 mV` 皆觸發 **`30 秒`冷卻**），需連續 **`40 次`（20 秒）跳動 `<= 60 mV`** 才允許從 `USB 供電中` 轉回電池模式，徹底消除 `state=3 pct=100` 瞬間閃現；搭配 `EMA`（`0.75/0.25`）與 `±2%` 遲滯。
  - **CoreS3 (`AXP2101`)**：每 `2000 ms` 讀取 `Axp2101.getBatState()`、`isVBUS()`、`isCharging()` 與 `getBatteryLevel()`（若無效以 `getBatteryVoltage()` 換算補位），於待命頁頂部膠囊與通話 `24 px` 離屏 HUD 右側顯示迷你電池圖示＋百分比或 `USB插電`。
- **功能設定與 NVS 斷電記憶（`ScreenMode::Settings` / `Preferences`）**：
  - CoreS3 與 Tab5 皆支援 8 段視覺化亮度調整（對齊 `{32..255}`，調整 `1500 ms` 無操作、按 `完成` 或來電自動切換接聽時寫入 NVS `"intercom"` / `"bright_idx"`）與 **「通話預設鏡頭：開／關」** 切換（出廠預設 `false`＝純語音起步，點擊即時寫入 NVS `"intercom"` / `"def_cam_on"`）。
- **Tab5 頂部標題列與 CoreS3 防閃重繪**：
  - Tab5 頂部 `1280×78` PSRAM `headerSprite` 搭配 `headerDirty` 僅在狀態實際改變時單次 `pushSprite`；CoreS3 待命狀態局部更新第 3 行、通話中以 `320×24` 離屏 `hudSprite` 更新狀態與電量，兩機皆不再呼叫整屏 `fillScreen()` 造成晃動閃爍。
- **Tab5 前鏡頭本機驗證模式（`Tab5Camera`，[`tab5/src/tab5_camera.cpp`](tab5/src/tab5_camera.cpp)）**：
  - 入口位於「功能設定」底部按鈕（僅 `CallState::Idle` 可進入；來電時自動先停止鏡頭再進入接聽/通話），並已移除 `runJpegBench()` 內對 `jpgOutBuf_` 冗餘且觸發紅字的 `esp_cache_msync(M2C, UNALIGNED)` 呼叫，改以 `trimJpegEoi()` 檢查標準 JPEG 結尾。

---

## 如果由我自己做需要的知識
- **現在必懂**：
  - **PlatformIO `extra_scripts` 憑證注入**：編譯前執行 `scripts/load_wifi_config.py` 讀取未入版的 `wifi.ini` 產生 `wifi_credentials.h`，避免密碼誤傳 Git。
  - **PSRAM 緩衝與釋放**：`esp_camera_fb_get()` 取得幀指標後，必須成對呼叫 `esp_camera_fb_return(fb)`，否則 2 個緩衝區用盡後相機就會卡死。
- **修改時再懂**：
  - `frame2jpg()` 動態配置 JPEG 緩衝區後必須 `free(out_jpg)`，避免 Heap 洩漏。
  - `M5.Mic.end()` 與 `M5.Speaker.begin()` 的半雙工切換時序。
- **可交給工具**：
  - `M5Unified` 對 AXP2101 / AW9523B / FT6336U 的暫存器初始化細節。

---

## 關鍵決策與原因
| 日期 | 問題 | 選項 | 我的選擇 | 理由與來源 | 限制與驗證方式 |
| --- | --- | --- | --- | --- | --- |
| 2026-11-19 | 房間與戶外對講架構 | 1. CoreS3 ↔ Tab5 直連<br>2. CoreS3 + HA 手機 App | **選項 1（直連）** | 實體螢幕直覺、不依賴伺服器與外網，且可支援戶外無路由器環境；未來仍可改刷 ESPHome 接 HA。 | 暫不支援離家遠端接聽；待 Phase 3/4 實機驗證。 |
| 2026-11-19 | 開發框架選擇 | 1. PlatformIO + Arduino (`M5Unified`)<br>2. ESP-IDF (`esp-adf`)<br>3. ESPHome | **選項 1（Arduino）** | 與本倉庫既有 `cores3-camera-demo` 工具鏈完全一致，可快速複用 GC0308 設定。 | 無內建 AEC，第一版採 PTT 半雙工；以 `pio run` 與實機測試驗證。 |
| 2026-11-19 | PlatformIO `espressif32` 版本鎖定 | 1. 不鎖版本（預設抓最新 `55.3.30` / Arduino `3.3.0`）<br>2. 鎖定 `espressif32@54.3.21`（Arduino `3.2.1`） | **選項 2（鎖定 `54.3.21`）** | `55.3.30` 內建 `esp32-camera` 在 `RGB565` 下會觸發 `Stack canary watchpoint triggered (cam_task)` 重開機；降回 `54.3.21` 後實機相機預覽穩定運作。 | 若未來升級 `espressif32` 版本，必須重新實機驗證 GC0308 預覽穩定度。 |
| 2026-11-19 | 戶外無路由器連線方式 | 1. ESP-NOW<br>2. Wi-Fi SoftAP + STA | **選項 2（SoftAP）** | ESP-NOW 250 bytes 封包上限無法穩定承載即時影像串流；SoftAP 可共用既有 TCP/UDP 程式碼。 | 僅限區域距離直連；Phase 3 已實作 STA 逾時 10 秒自動切回 SoftAP。 |
| 2026-11-19 | M5GO Bottom 狀態指示燈腳位與驅動 | 1. 假設 `GPIO 5` 獨立驅動<br>2. 依實機現象改為 `GPIO 13`（M-Bus Pin 23）分時多工 `rmtInit`/`rmtWrite`/`rmtDeinit`（50% 亮度 `128/255`） | **選項 2（`GPIO 13` 分時多工）** | 實測 `GPIO 5` 無效而喇叭發聲（`GPIO 13`）會觸發底座白光，確認燈條接於 M-Bus Pin 23（`GPIO 13`）；在 `!M5.Speaker.isRunning()` 時原子取得並立即釋放 RMT，既能開機滅燈與顯示狀態，又不干擾喇叭播放。 | 喇叭播放音訊當下燈條會暫時白光閃爍，播放結束後立即恢復目標顏色或熄滅；待重新燒錄實機驗證。 |
| 2026-11-19 | TCP `8080` 信令訊息格式 | 1. 阻塞式 `readStringUntil` + String 拼接<br>2. 非阻塞 `512B` 緩衝區 + NDJSON (`ArduinoJson`) | **選項 2（非阻塞 NDJSON）** | 避免網路卡頓阻塞 UI 觸控與後續即時影音迴圈，且完全對應 `protocol.md` 欄位規範。 | 單行控制訊息上限 `511 bytes`；CoreS3 已驗證觸控互動，待雙機對測。 |
| 2026-11-20 | Tab5 UI 框架與連網設定檔架構 | 1. 引入 LVGL 9<br>2. 直接使用 `M5GFX`，並以 `Direct SoftAP` 為預設開機、預留 `Home LAN` 切換 | **選項 2（純 `M5GFX` + 雙設定檔）** | 依 `tab5-display-demo` 實測，ESP32-P4 必須加上 `-Wl,--wrap=esp_lcd_new_panel_io_i2c_v2` 避開 `M5GFX 0.3.0` 的 `Panel_LT8912B` I2C 衝突；改用純 `M5GFX` 可免除 LVGL 雙緩衝配置並利於 Phase 4B 直接以 `drawJpg()` 顯示畫面，且免建 `wifi.ini` 即可直連 `CoreS3-Intercom`。 | 僅 Tab5 `direct` / `lan` 雙設定切換；若尚未建立 `tab5/wifi.ini` 則點擊 `NET: AP` 會提示尚未設定 Home LAN；待實機驗證。 |
| 2026-11-20 | Tab5 音訊與 ESP32-C6 Wi-Fi 初始化時序 | 1. 開機即啟動 `WiFiServer` 並讓 `Mic`/`Speaker` 常駐<br>2. `WL_CONNECTED` 後才啟動 `WiFiServer`，且 `Mic`/`Speaker`/`Tone` 全經由 `AudioPtt` 互斥切換 | **選項 2（延後 Server + 共用 `I2S_NUM_0` 互斥管理）** | 查證 `M5Unified 0.3.0` (`M5Unified.inl`)，Tab5 的 `ES8388` (`GPIO 26`) 與 `ES7210` (`GPIO 28`) 同樣共用 `I2S_NUM_0`，必須先 `end()` 再切換；且 ESP32-P4 需先呼叫 `WiFi.setPins(12,13,11,10,9,8,15)` 待連上線再啟 `WiFiServer` 較穩。 | 本階段採半雙工 PTT 自測；待實機驗證雙機切換與鈴聲播放穩定度。 |
| 2026-11-20 | 兒童向繁體中文可愛風字型與圖示策略 | 1. 同時混用多組 CJK 字型或在字串中放入 Unicode Emoji<br>2. 每台僅連結單一尺寸 `M5GFX` `efontTW`（CoreS3 用 `efontTW_16_b`、Tab5 用 `efontTW_24_b`），搭配向量小熊「波波」與向量圖示 | **選項 2（單一 `efontTW` ＋ 向量圖示）** | 實測 `efontTW` 點陣字型不支援彩色 Emoji，且多字型表會膨脹數 MB Flash；每台僅連結單一粗體 `efontTW`（搭配 `setTextSize(1/2)`）僅增加約 `0.6–1.1 MB` Flash，且向量圖示能保證粉彩果凍按鈕與小熊表情在雙機完美對齊無缺字，同時維持 `protocol.md` 與串口偵錯全 ASCII。 | CoreS3 實機閃存需由使用者燒錄新韌體驗證小熊字體對齊；字型若再追加第二尺寸須重新評估 Flash 空間。 |
| 2026-11-20 | Tab5 已有 M5Launcher 時之部署方式 | 1. 使用 `pio run -t upload` USB 覆蓋燒錄<br>2. 僅複製 `.pio/build/tab5/firmware.bin` 透過 SD 卡或 WUI 匯入 M5Launcher OTA 槽位 | **選項 2（M5Launcher 匯入純 `firmware.bin`）** | 參考 `../M5Launcher/i_need_to_know.md`，`pio run -t upload` 會覆寫 `bootloader.bin` 與 `partitions.bin` 洗掉 M5Launcher；只匯入 `firmware.bin` 可讓對講機與 `CAN Trace Pro` 等 App 在 16 MB Flash 共存秒切。 | 不可誤將 `bootloader.bin` / `partitions.bin` 複製到 SD 卡；需確認實機重開機進入啟動。 |
| 2026-11-20 | Phase 4B 影音傳輸通道與零拷貝 DMA 緩衝策略 | 1. 走 TCP 同時傳語音與 JPEG<br>2. 音訊採 UDP `8081`（3 槽 TX 乒乓 / 8 槽 RX 環形）；視訊採 UDP `8082`（Core 0 分片發送、Tab5 PSRAM `32KB` 重組、捨棄遲到舊幀） | **選項 2（雙獨立 UDP 通道＋不堵塞策略）** | TCP 隊頭阻塞會造成網路抖動時語音與畫面同時卡頓；`M5.Mic.record()` 與 `M5.Speaker.playRaw()` 為零拷貝背景 DMA，限制 `kRxMaxQueue=5`（總長 8 槽）及 3 槽發送乒乓可在不改 `M5Unified` 前提下保證讀寫絕不撞庫，且 Core 0 獨立鏡頭任務可讓 Core 1 維持 2 ms 輪詢流暢度。 | Wi-Fi 干擾時會有少量視訊掉幀以換取低延遲與不斷音；若日後加入視訊雙向需評估 SoftAP 上行頻寬。 |
| 2026-11-20 | 消除實測語音固定間隔斷音與音量過悶 | 1. 維持 `20 ms` 單包、Tab5 單核輪詢與 `150 ms` 重繪<br>2. 改為 `40 ms` 單包（`1292B < MTU`）、Tab5 語音獨立移至 Core 0 `AudCore0`、關閉通話重繪、調高 Mic `magnification=5`／DMA 優先級 `4` 並於通話時讓視訊降頻讓路 | **選項 2（雙核解耦＋`40 ms` 封包＋音訊調校）** | Phase 4B 初測可看畫面並通話但有週期性斷音：主因是 `20 ms` 下 2 槽硬體緩衝僅撐 `40 ms`，易遭 Tab5 Core 1 `drawJpg()` 與每 `150 ms` 按鈕重繪搶斷，加上 Mic 預設增益 `2` 偏小；搬到 Core 0 與翻倍為 `40 ms` 包長可把抗抖動餘裕拉高至 `80 ms` 且免繪圖卡頓。 | 需確保 Core 1 僅透過原子旗標控制 `AudCore0`，切勿跨核呼叫 `M5.Mic`/`Speaker`；已於雙機實機驗證聲音清晰無斷音。 |
| 2026-11-20 | Tab5 插 USB 電量跳動修正與雙機 NVS 亮度記憶策略 | 1. 直接顯示 `M5.Power.getBatteryLevel()` 原始值並將每次點擊立即寫 NVS（亮度可拉到 `0`）<br>2. Tab5 採 INA226 `readShuntCurrent()` I2C 健康檢查＋充放電流狀態機＋`>350 mV` 鋸齒波冷卻＋`EMA` 平滑；雙機採對齊 CoreS3 AXP2101 DLDO1 硬體步進 `{32..255}` 之 8 階亮度並去抖 `1500 ms` 寫入 NVS | **選項 2（物理特徵狀態機＋硬體對齊 8 階防黑屏 NVS 記憶）** | 查核 `M5Unified` 原始碼發現：`INA226_Class::getBusVoltage()` I2C 失敗會直接回傳 `0`，且 Tab5 無電池插 USB 時 IP2326 升壓充放電容會造成開路鋸齒波（`0%`↔`100%` 彈跳）；另 `Light_M5StackCoreS3` 以 `(brightness + 641) >> 5` 分階，選 `32..255` 可讓 8 階皆實質有感且避免兒童調成 `0` 黑屏鎖死，去抖寫入亦減少 Flash 磨耗。 | 偵測初始狀態最長需 `2 秒`（或剛插拔空充冷卻 `8 秒`）確認是否接上真電池；僅在軟體層濾除未修改 `M5Unified` 本體，待實機驗證。 |
| 2026-11-20 | 消除 CoreS3 通話晃動時螢幕閃爍 | 1. 提高刷新間隔（仍每次都呼叫 `drawMainScreen()` 整屏清除）<br>2. 新增 `drawStatusMetricLine()` 與 `drawConnectedTalkStateUpdate()` 僅局部重繪狀態卡第 3 行／小熊／PTT 鈕 | **選項 2（局部區域重繪，禁止通話中 `fillScreen`）** | 實測追蹤 `cores3/src/main.cpp` 第 1379 行發現：畫面晃動會使 `frame2jpg()` 時間微幅變化（`vidFps` 波動 `0.1`），`lastMetricLine != buf` 每秒觸發一次 `drawMainScreen()` 全屏 `fillScreen(kColorCreamBg)`（第 1345 行對端講話切換亦同）。改為只清 `{76,85,224,18}` 局部白底後，晃動與講話皆零閃屏。 | 需確認小熊頭像清除框 `{16,40,60,64}` 不蓋到左側框線與右側文字；待實機燒錄複測。 |
| 2026-11-20 | Tab5 `SC202CS` 前鏡頭獨立驗證的 LEDC、I2C 與色彩避坑設計 | 1. 直接照 IDF 範例寫 `LEDC_TIMER_0/CH0`、`i2c_new_master_bus()` 與 `pushImage((uint16_t*)buf)`<br>2. 於 `M5.begin()` 前呼叫 `ledcSetClockSource(LEDC_USE_PLL_DIV_CLK)` ＋ 相機 XCLK 用 `LEDC_TIMER_3/CH7` ＋ 複用 `M5.In_I2C` ＋ 轉型 `const lgfx::rgb565_t*` | **選項 2（全晶片 LEDC 共用 `PLL_F80M`＋避開 `Timer0/Ch0` 背光＋複用 `In_I2C`）** | 實查 `M5GFX` `Light_PWM.inl` 與 `Arduino 3.2.1` `esp32-hal-ledc.c`：`ledcAttach(22,44100,9)` 會動態搶佔 **`Timer 0 / Ch 0`** 並把 ESP32-P4 唯一全域 LEDC 時脈鎖在 `40 MHz XTAL`（`40MHz / 2 = 20 MHz < 24 MHz`）；改在 `M5.begin()` 前切 `LEDC_USE_PLL_DIV_CLK`（`80 MHz`）且相機用 `Timer 3 / Ch 7`，可同時保住 44.1 kHz 背光與 24 MHz XCLK；另 `LGFXBase::pushImage(uint16_t*)` 預設 `swap565_t` 會導致藍紅反轉，需轉 `lgfx::rgb565_t*`。 | 目前先獨立於「功能設定 → 前鏡頭測試」驗證硬體穩定性與 JPEG 效能，尚未開啟 UDP 反向視訊傳回 CoreS3；待實機確認。 |
| 2026-11-20 | Tab5 `SC202CS` CSI 連續取幀佇列與 PPA／JPEG `128-byte` 對齊修正 | 1. 保留 `on_get_new_trans` + `jpeg_alloc_encoder_mem` 輸入緩衝<br>2. 將 `on_get_new_trans` 設為 `nullptr` 搭配 `on_trans_finished` 二元號誌等待 `esp_cam_ctlr_receive()`；`jpgInBuf_` 改用 `heap_caps_aligned_alloc(128, alignUp128(...))` | **選項 2（純佇列接幀＋`128-byte` L2 快取對齊）** | 首輪 `COM6` 實測發現 `esp_cam_ctlr_csi.c` 中 `if (on_get_new_trans) ... else if (xQueueReceiveFromISR)` 屬互斥分支，註冊 `on_get_new_trans` 會讓 `esp_cam_ctlr_receive` 第 2 幀起永遠 `ESP_ERR_TIMEOUT`；另 `jpeg_alloc_encoder_mem(..., JPEG_ENC_ALLOC_INPUT_BUFFER)` 僅 16-byte 對齊，被 `ppa_srm.c:178` 擋下 `not aligned to cache line size`。同時改用即時 `millis()` 與有號差值消除 `fps=0.0` 下溢。 | 需確保 `rxTrans.received_size` 在 `esp_cam_ctlr_receive()` 前先填入 128-byte 對齊緩衝區長度，供 CSI ISR 內 `esp_cache_msync` 通過檢查；已於 `15:12` 實機測得 `tout=0`、`fps=6.4–6.8`。 |
| 2026-11-20 | Phase 4C 雙向視訊埠口設計與跨核安全排程 | 1. 新增獨立 UDP `8083` 埠並從 Core 0 直接寫 `SC202CS` 曝光暫存器<br>2. 對稱複用 UDP `8082`（雙機各以 `VideoReceiver` 綁定 `8082` 收圖，各從 `udp_.begin(0)` 送圖）；Tab5 `Tab5VidTx` 跑 Core 0 優先權 `1`（低於 `AudCore0` `3`），`M5.In_I2C` 曝光改由原子旗標延後至 Core 1 執行 | **選項 2（對稱複用 `8082`＋Core 0 低優先權＋延後 Core 1 I2C）** | 每個 `WiFiUDP` 實體綁定獨立本機埠（RX 綁 `8082`、TX 綁臨時埠 `0`）互不搶佔且免改 `shared/media_proto.h`；`Tab5VidTx` 優先權設為 `1` 可確保 `AudCore0` (`3`) 與 DMA (`4`) 永遠先搶到 CPU；`M5.In_I2C` 由 Core 1 獨佔執行可防止與電源 `INA226` 輪詢撞車。 | SoftAP 頻寬需雙向共享，因此設計無人講話約 `5–6 fps`，有人講話自動降頻至 `320 ms`（約 `2.5–3 fps`）；待雙機對測驗證實際流暢度。 |
| 2026-11-20 | Phase 4C 雙機通話 UI 佈局與 CoreS3 音訊優先繪圖策略 | 1. Tab5 將自拍小窗蓋在對方畫面上，CoreS3 直接畫完等下輪才收語音<br>2. Tab5 右上角拆出「掛電話」(`214×220`)＋不遮擋對方的「我的畫面」(`220×220`，含 `160×88` 自拍小窗／點切鏡像)；CoreS3 採 `24 px` `hudSprite` ＋ 中央 `320×176` `drawJpg` ＋ 底部 `40 px` 雙鈕，且 `drawJpg` 前後皆呼叫 `updateCallStream()` 並於講話時將繪圖節流為 `250 ms` | **選項 2（不遮擋自拍卡＋CoreS3 `24+176+40` ＋音訊前後雙抽節流）** | 實測 Tab5 硬體壓出為 `320×176`（16:9 寬螢幕），剛好無縮放 1:1 填入 CoreS3 中央 `320×176` 區域（免雙線性縮放省 CPU）；CoreS3 單核跑 `tjpgd` 軟體解碼會佔住約 `15–25 ms`，講話時節流為 `250 ms` 且前後立刻補餵 UDP `8081` 音訊，可穩保 `80 ms` 硬體緩衝絕不斷音。 | CoreS3 邊說話邊看對方時，畫面幀率刻意限定最高 `4 fps`（`250 ms`）以確保語音清晰；停話後立即回復全速顯示。 |
| 2026-11-20 | 消除 `esp_cache_msync(M2C, UNALIGNED)` 紅字、防 HW JPEG 尾端對齊位元組與收緊電量閃跳 | 1. 保留冗餘 `esp_cache_msync(..., UNALIGNED)`、直接使用 `outSize`、維持 `8s` 冷卻＋`12` 次平穩<br>2. 移除對 `jpgOutBuf_` 冗餘之 `esp_cache_msync`（`jpeg_encoder_process` 已同步）、新增 `trimJpegEoi()` 回溯 `16B` 對齊 `FF D9`、`Tab5BatteryMonitor` 改為越界亦重置 **`30 秒`冷卻**並需連 `40` 次（`20 秒`）`<= 60 mV` 才轉回電池 | **選項 2（移除冗餘快取同步＋`FF D9` 尾標裁切＋`30s/20s` 電源防誤判）** | `esp_cache_msync` ESP-IDF 規定 `M2C`（外設寫入後讓 CPU 讀取）不可傳 `UNALIGNED`，且 `jpeg_encoder_process()` 內部已完成快取失效；部分硬體 JPEG DMA 會在 `FF D9` 後多寫對齊填充，用 `trimJpegEoi()` 裁準可防接收端 `isValidJpeg` 拒收；另從 `15:12` log 可見空電容偶爾在 `8366 mV` 停留超 `6 秒`，改 `30s` 冷卻＋`20s` 連穩可杜絕假 `pct=100`。 | 若日後確實插上滿電 `2S` 鋰電池（`0 mA` 靜置且無接充電器），需等開機或冷卻期滿後連穩才顯示 `滿電 插電`；實測放電/充電 (`|mA| > 25/30`) 仍會即時判定不受影響。 |
| 2026-11-20 | Phase 4D CoreS3 SoftAP RSSI 讀取方式、弱訊遲滯門檻與雙端協同 `video_state` 設計 | 1. 單純用 `WiFi.RSSI()` 配合單次門檻（如 `< -78 dBm` 立刻關／`> -78` 立刻開），且各端只管自己關鏡<br>2. CoreS3 `SoftAp` 改用 `esp_wifi_ap_get_sta_list()` 讀 `sta[i].rssi`；雙端統一採 **`3 秒 <= -80 dBm` 進入／`5 秒 >= -73 dBm` 且鎖定至少 `6 秒`恢復**（`EMA 0.65/0.35` ＋ `2 dBm` 死區），並經 TCP `8080` `video_state` 雙向協調停送/復送 | **選項 2（AP 查 STA 清單＋`7 dB` 遲滯防抖＋雙向協同 `video_state`）** | 查證 Arduino-ESP32 `WiFiSTAClass::RSSI()` 原始碼：在 `WIFI_AP` 模式下未連外部 AP 會回 `0`，必須由 `esp_wifi_ap_get_sta_list()` 讀取已連入 Tab5 之 RSSI；弱訊邊緣若只用單一門檻會造成鏡頭在幾秒內頻繁啟停重配 PSRAM，採 `7 dB` 遲滯＋`6 s` 鎖定與雙向 `video_state` 協同才能讓兩邊空口同時騰給純語音，且對端立即呈現提示卡不卡舊圖。 | 極端牆角震盪時最多延遲 `3 秒`才自動關鏡保語音、回穩需 `5–6 秒`才自動復鏡；若需立即切換可用介面上的手動「開／關鏡頭」按鈕（手動關閉不受 RSSI 影響，維持純語音直到手動重開）。 |
| 2026-11-23 | 改善 `SoftAp` 實測距離過短之純軟體 RF 調校策略（選項 A） | 1. 強制全開純 `WIFI_PROTOCOL_LR` 且固定 Channel 1 + 預設 `HT40` + Tab5 維持預設 `Modem Sleep`<br>2. 關閉 Tab5 休眠（`WiFi.setSleep(false)`＋`PS_NONE`）、雙機強制 `WIFI_BW_HT20`、CoreS3 SoftAP 開台前加權掃描 `{11,6,1}` 避開干擾、明確設定 `80 (20.0 dBm)` 並僅在 `SoftAp`/`DirectAp` 試啟混合 `11B\|11G\|11N\|LR`（失敗回退標準協定；`HomeLan`/CoreS3 `STA` 嚴格禁用 `LR`） | **選項 2（`HT20`＋關休眠＋掃頻避干擾＋混合 `LR` 安全回退）** | 依 ESP-IDF 官方文件：`HT20` 較 `HT40` 具約 `3 dB` 接收靈敏度優勢且減半鄰道干擾；純 `LR` 僅適用 Espressif 互連且速率為 `250/500 kbps`（不敷視訊、亦無法連一般家用路由器），採 `11B\|11G\|11N\|LR` 可相容既有高速視訊並於弱訊邊緣嘗試降階保命；另 Tab5 `ESP32-P4` 經 `esp_wifi_remote` 控制 `C6` 從機，加設回退與 `[RF]` 回讀日誌可避免遠端 RPC 不支援 `LR` 時斷線。 | 仍受限於 CoreS3 機殼內建小天線物理上限；已於 `COM6` 實機證實 Tab5 `C6` 接受 `bw=1`、`proto=0x0F (req_err=0)`、`tx=20.00 dBm`、`ps=0`、`ch=11`，且使用者實測確認連線距離變遠。 |
| 2026-11-24 | 遠距通話起步策略：預設開視訊 vs 設定頁「通話預設鏡頭：開／關」（出廠預設關） | 1. 永遠預設開視訊，靠 `-80 dBm` 連 `3 秒` 自動停影保護<br>2. 保留弱訊停影保護，並於雙機設定頁新增 NVS 記憶開關「通話預設鏡頭：開／關」（`def_cam_on`，出廠預設 `false`＝純語音起步） | **選項 2（設定頁 NVS 記憶開關，出廠預設關）** | 穩態純語音物理極限相同，但在 `-75 ~ -83 dBm` 遠距邊緣接通瞬間，預設開視訊會觸發雙機相機電流突波與前幾秒 UDP `8082` 封包衝擊，容易擠斷脆弱連線且消耗電量；改由出廠預設純語音起步、通話中仍可隨時點按鈕開鏡頭，且在室內可於設定頁切換為預設開啟並斷電記憶，兼顧遠距穩定與近距便利。 | 首次接通時兩端預設僅傳語音、畫面顯示「對方已關閉鏡頭」提示卡，需手動點通話畫面的開鏡頭鍵或進設定頁切換為「開」才自動雙向視訊；待雙機實機驗證 NVS 重開機記憶與通話中手動開關。 |

---

## 白話例子與類比（附邊界）
- **I2C 共用（`M5.In_I2C.getPort()`）就像車用 CAN Bus**：同一條匯流排上掛著 PMIC、IO 擴充器與相機（不同位址）。如果相機驅動自己重新初始化匯流排（像擅自重置 CAN 控制器），原本在線上的節點就會斷線或失敗。
  - *類比邊界*：I2C 是主從式且靠軟體鎖協調存取，不像 CAN 有硬體非破壞性仲裁機制。
- **半雙工 PTT 就像傳統無線電對講機**：同一時間只能「按住講」或「放開聽」，避免自己的聲音從喇叭出來又被麥克風收進去產生無限回授嘯叫。

---

## 程式閱讀入口
1. [`shared/media_proto.h`](shared/media_proto.h) 與 [`protocol.md`](protocol.md)：查看 TCP `8080` 信令格式與 UDP `8081`（語音）／`8082`（Phase 4C 對稱雙向視訊）封包標頭定義。
2. [`cores3/platformio.ini`](cores3/platformio.ini) 與 [`cores3/src/intercom_config.h`](cores3/src/intercom_config.h)：查看 CoreS3 板型設定、GC0308 腳位、音視訊常數、`GPIO 13` LED Bar 與逾時常數。
3. [`cores3/src/led_bar.h`](cores3/src/led_bar.h) / [`cores3/src/led_bar.cpp`](cores3/src/led_bar.cpp)：查看分時多工 `GPIO 13` 50% 亮度 RMT 燈條控制與各狀態閃爍模式。
4. [`cores3/src/video_streamer.h`](cores3/src/video_streamer.h) / [`cores3/src/video_streamer.cpp`](cores3/src/video_streamer.cpp) ＋ [`cores3/src/video_receiver.h`](cores3/src/video_receiver.h) / [`cores3/src/video_receiver.cpp`](cores3/src/video_receiver.cpp)：查看 CoreS3 Core 0 鏡頭發送任務與 UDP `8082` PSRAM `32 KB` 影像接收重組器。
5. [`cores3/src/audio_ptt.h`](cores3/src/audio_ptt.h) / [`cores3/src/audio_ptt.cpp`](cores3/src/audio_ptt.cpp)：查看 CoreS3 半雙工本地自測與 UDP `8081` 即時乒乓/環形語音引擎。
6. [`cores3/src/main.cpp`](cores3/src/main.cpp)：查看 CoreS3 狀態機、`24+176+40` 滿版雙向視訊通話畫面、`drawConnectedHud()` 離屏列、音訊優先前後補抽繪圖與相機測試。
7. [`tab5/platformio.ini`](tab5/platformio.ini) 與 [`tab5/scripts/load_wifi_config.py`](tab5/scripts/load_wifi_config.py)：查看 Tab5 ESP32-P4 建置旗標與 `Direct AP`／`Home LAN` 雙設定檔注入。
8. [`tab5/src/video_receiver.h`](tab5/src/video_receiver.h) / [`tab5/src/video_receiver.cpp`](tab5/src/video_receiver.cpp) 與 [`tab5/src/audio_ptt.cpp`](tab5/src/audio_ptt.cpp)：查看 Tab5 UDP `8082` 影像分片重組器與 Core 0 `AudCore0` 即時半雙工語音。
9. [`tab5/src/tab5_camera.h`](tab5/src/tab5_camera.h) / [`tab5/src/tab5_camera.cpp`](tab5/src/tab5_camera.cpp) ＋ [`tab5/src/tab5_video_streamer.h`](tab5/src/tab5_video_streamer.h) / [`tab5/src/tab5_video_streamer.cpp`](tab5/src/tab5_video_streamer.cpp)：查看 Tab5 `SC202CS` MIPI-CSI + ISP + PPA + 硬體 JPEG、`trimJpegEoi()` 與 Core 0 `Tab5VidTx`（優先權 `1`）分片發送與自拍小窗抽取邏輯。
10. [`tab5/src/intercom_signaling.cpp`](tab5/src/intercom_signaling.cpp) 與 [`tab5/src/main.cpp`](tab5/src/main.cpp)：查看 Tab5 ESP32-C6 SDIO Wi-Fi、電量強化濾波、左側 `640×480` 2× `drawJpg()`、右側「我的畫面」自拍卡片與「前鏡頭測試」獨立驗證頁。

---

## 如何確認有效
- **已執行（實機驗證）**：
  - **Phase 1**：開機自檢 `PSRAM` / `Mic` / `Spk` 皆 `OK`，鏡頭預覽穩定。
  - **Phase 2**：`frame2jpg()` (Q60 QVGA) 實測 `8.5 fps`、`4.6–5.5 KB/幀`、`70.0–70.7 ms/幀`、`fail=0`，連續 9 秒 `heap=249932`、`psram=7913540` 完全持平（零洩漏）；PTT 錄放 `0.16s (peak=3624)`、`0.92s (peak=3538)` 正常切換；並依實機現象確認底座燈條實際位於 M-Bus Pin 23（`GPIO 13`）。
  - **Phase 3（CoreS3 實機完整驗證）**：開機待命熄滅、按住 `Hold Talk` 亮 50% 紅燈、播放亮白燈並自動熄滅；修正觸控防誤觸後，實機確認點擊 `Call` 可進入 `CALLING...`（琥珀慢閃）與 `Cancel`，點擊 `Cam + JPG` 維持 `JPG: ON`。
  - **Phase 4A（Tab5 ＋可愛繁中 UI 雙機信令實機驗證）**：使用者實機確認繁體中文可愛小熊介面顯示無裁切，且 CoreS3（SoftAP `CoreS3-Intercom`）與 Tab5（M5Launcher 執行 `firmware.bin`）雙向撥號、接聽、拒接與掛斷狀態切換完全正常。
  - **Phase 4B（雙機即時影音 UDP 串流實機驗證通過）**：於雙機實機接通測試確認優化後 UDP `8081` 雙向半雙工語音（`40 ms` 單包 ＋ Tab5 Core 0 `AudCore0`）聲音清晰且原固定間隔斷音已消除，UDP `8082` CoreS3 → Tab5 QVGA JPEG 即時畫面於 Tab5 正常顯示。
  - **CoreS3 電量與亮度調整（部分實機驗證）**：使用者實機確認 CoreS3 頂部電量顯示成功且亮度頁可正常調整；通話晃動局部重繪修復與 Tab5 消閃已併入實作。
  - **Tab5 頂部標題列消閃 & 前鏡頭 `SC202CS` 本機驗證全數實機通過（`15:12` `COM6` 日誌實測確認）**：
    - `LDO ch3=2500mV ok`、`XCLK GPIO36 freq=23981265Hz (timer=3 ch=7)`（背光完全不受影響）、`PI4IOE(0) bit6 CAM_RST pulse: OK`、`I2C 0x36 probe: read=1 chip_id=0xEB52`、`Wrote 130 SC202CS 1280x720 RAW8 1-lane regs`。
    - 連續預覽 **`147` 幀零逾時（`tout=0`）**、穩定 **`fps=6.4–6.8`**、切換 `Mirror=0 / Mirror=1` 即時鏡像成功、AE/AWB 收斂（`luma=86–141`, `exp=0x3DC→0x4C0→0x415`, `gain=4→6`, `ccm=(1.05..1.40, 1.00, 1.06..1.57)`）。
    - **`320×176` 硬體 JPEG Q60 實測成功**：`2,091–4,567 bytes`（`2.0–4.5 KB`）、`45.0–45.8 ms`、`ok=1`（`FF D8` 起始）。
    - **記憶體零洩漏實測確認**：啟動前 `psram=31,308,084` → 運行中 `26,980,648` → 停止後完整歸還 **`31,308,084 bytes`（`0 B` 洩漏）**。
  - **Phase 4C（CoreS3 ↔ Tab5 雙向同步視訊實機顯示確認）**：使用者於 `16:26` 實機確認雙方畫面皆可正常同步顯示。
  - **選項 A 純軟體 RF 調校（`2026-11-23` / `11-24` 實機驗證通過）**：於 Tab5 `COM6` 實測取得 `[RF] STA(DirectAp) bw=1(err=0) proto=0x0F(req_err=0) tx=20.00->20.00dBm(err=0) ps=0(err=0)` 與 `[NET] WiFi connected: IP=192.168.4.2 ch=11 rssi=-41dBm tx=20.00dBm(err=0)`、`[SIG] Peer TX connected: 192.168.4.1`（證實 Tab5 `ESP32-C6` 從機支援 `WIFI_PROTOCOL_LR` 且 CoreS3 已切至掃頻頻道 `11`），並由使用者實測確認連線距離明顯變遠。
- **已執行（Phase 4D ＋ 選項 A RF 調校 ＋ 設定頁通話預設鏡頭 NVS 記憶最新編譯驗證，均 `0` 自寫警告）**：
  - **CoreS3 版**：`pio run` 編譯通過（`espressif32@54.3.21`，RAM `24.7%` / `80,964 B`、Flash `29.3%` / `1,918,466 B`，[`cores3/.pio/build/cores3/firmware.bin`](cores3/.pio/build/cores3/firmware.bin) 為 `1,918,864 bytes`）。
  - **Tab5 版**：`pio run` 編譯通過（`espressif32@54.3.21` / `M5Unified 0.3.0` / `M5GFX 0.3.0`，RAM `10.1%` / `51,564 B`、Flash `33.4%` / `2,191,099 B`，[`tab5/.pio/build/tab5/firmware.bin`](tab5/.pio/build/tab5/firmware.bin) 為 `2,257,472 bytes`）。
- **未執行／需實機對測驗證**：
  - 將新版 CoreS3（USB 燒錄）與 Tab5 [`tab5/.pio/build/tab5/firmware.bin`](tab5/.pio/build/tab5/firmware.bin)（`2,257,472 bytes`，透過 M5Launcher microSD / WUI 更新，切勿 `pio run -t upload`）部署後實機驗證：
    1. **設定頁「通話預設鏡頭：開／關」與 NVS 斷電記憶**：確認首次啟動出廠預設為「關（純語音起步）」（串口啟動印出 `DefCam=0`），接通通話時雙邊預設不啟動相機、直接純語音對講；進設定頁切換為「開」、重開機後確認仍維持「開」（`DefCam=1`）且接通即啟動雙向視訊。
    2. **通話中手動「開／關鏡頭」與弱訊自動停影保護**：預設「關」接通後，點擊通話畫面「鏡頭關／開啟鏡頭」可即時啟動該端視訊而不影響 NVS 預設值；當視訊開啟時走遠至 `<= -80 dBm` 連 `3 秒`仍自動觸發弱訊停影保語音、回穩 `>= -73 dBm` 連 `5 秒`（滿 `6 秒`）自動恢復。

---

## 理解檢查
1. **重述題**：為什麼在 `buildCameraConfig()` 中，GC0308 的 `pin_sccb_sda` 與 `pin_sccb_scl` 要填 `-1`，而不是直接寫 CoreS3 的 GPIO 12 與 GPIO 11？
2. **預測題**：如果在 `renderCameraFrame()` 中取得 `fb = esp_camera_fb_get()` 並畫到螢幕後，忘記呼叫 `esp_camera_fb_return(fb)`，畫面大概在第幾幀後會停住？為什麼？
3. **預測題（Tab5 LEDC 共用時脈）**：為什麼在 `tab5/src/main.cpp` 中，必須在 `M5.begin()` **之前**呼叫 `ledcSetClockSource(LEDC_USE_PLL_DIV_CLK)`，而且相機 XCLK 要用 `LEDC_TIMER_3 / LEDC_CHANNEL_7` 而不是 `LEDC_TIMER_0 / LEDC_CHANNEL_0`？
4. **預測題（Phase 4C 雙向視訊同埠與跨核安全）**：為什麼 CoreS3 和 Tab5 都用 UDP `8082` 互相傳送即時畫面卻不會衝突？而且為什麼 `Tab5VideoStreamer` 要把 `Tab5VidTx` 任務放在 Core 0 優先權 `1`，且禁止在裡面直接寫入 `SC202CS` 曝光暫存器？
5. **預測題（Phase 4D 訊號遲滯與 `SoftAp` RSSI）**：為什麼進入弱訊停影的門檻設在 `<= -80 dBm`（連 `3` 秒），但恢復卻要求回到 `>= -73 dBm`（連 `5` 秒且鎖定 `6` 秒），而不是兩個都設 `-80 dBm`？而且為什麼 CoreS3 開 `SoftAp` 時不能只呼叫 `WiFi.RSSI()`？
6. **五分鐘小練習**：複製 `cores3/wifi.ini.example` 為 `cores3/wifi.ini` 並填入測試 SSID/密碼，執行 `pio run`，觀察終端機是否印出 `Wi-Fi credentials loaded from wifi.ini.`，並確認 `git status` 不會追蹤 `wifi.ini`。

<details>
<summary>參考答案</summary>

1. 因為 `M5.begin()` 已經初始化了內部 I2C（`M5.In_I2C`）用來控制 AXP2101 與 AW9523B；若填寫具體 GPIO，`esp_camera` 會重複初始化同一組 I2C 腳位造成衝突。改填 `-1` 並指定 `sccb_i2c_port = M5.In_I2C.getPort()` 即可安全共用。
2. 第 2 幀之後就會停住（`esp_camera_fb_get()` 回傳 `nullptr`），因為 `config.fb_count = 2` 只配置了 2 個幀緩衝區，沒歸還就沒有空緩衝區可寫入下一幀。
3. 因為 Arduino-ESP32 `3.2.1` 下 `M5GFX` 背光 (`GPIO 22`) 會呼叫 `ledcAttach()` 從 `0` 號開始佔用 `Channel 0 / Timer 0` 並把 ESP32-P4 唯一的 LEDC 全域時脈源鎖成 `40 MHz XTAL`（1-bit 最高只能輸出 `20 MHz`，做不出相機需要的 `24 MHz`）。提早在 `M5.begin()` 前切換為 `PLL_F80M` (`80 MHz`) 並把相機 XCLK 放到 `Timer 3 / Channel 7`，背光與相機才會各自獨立且穩定。
4. ① 兩台各自透過 `VideoReceiver`（綁定本機 UDP `8082`）收圖，而發送任務用的是另一個 `WiFiUDP` 物件綁定臨時埠（`udp_.begin(0)`）再送往對方的 `8082`，所以本地 socket 與雙核分工互不撞車。② `AudCore0`（Core 0 優先權 `3`）與音訊 DMA（`4`）優先權嚴格高於 `Tab5VidTx`（`1`），保證語音不斷音；同時 `M5.In_I2C` 由 Core 1 獨佔，若從 Core 0 偷寫鏡頭暫存器會和電源/觸控 I2C 搶匯流排，因此把曝光目標寫進原子變數，等 Core 1 `servicePendingI2c()` 再安全更新。
5. ① 在 `-80 dBm` 邊緣時 RSSI 常因走動與遮擋上下跳動 `2–4 dB`；若開閉門檻相同，鏡頭會在幾秒內反覆開關、重新配置/釋放 PSRAM 造成震盪與螢幕閃動，加入 `7 dB` 遲滯（Hysteresis）與冷卻時間就能徹底消除「乒乓效應」。② 在 Arduino-ESP32 中，`WiFi.RSSI()` 底層只查 STA 連上外部 AP 的紀錄（`esp_wifi_sta_get_ap_info`），在 `SoftAp` 模式下沒有連外部 AP 會永遠回傳 `0`，必須改用 `esp_wifi_ap_get_sta_list()` 讀取已連入 Tab5 之 `sta[i].rssi`。
6. `git status` 應完全看不到 `wifi.ini`，因為倉庫根目錄 `.gitignore` 已包含 `**/wifi.ini`。

</details>

---

## 未解問題與下次可學
- **Phase 4D ＋ 選項 A 純軟體 RF 調校實機拉距測試**：待部署新版後觀察 `[RF]` 串口數值（確認 Tab5 `C6` 從機對 `WIFI_PROTOCOL_LR` 的 `req_err` 與實際 `tx` dBm），並比較相同環境下斷線距離、同點 `dBm` 與 `3s/5s/6s` 弱訊自動停復影效果。
- **若純軟體調校後戶外距離仍不足的後續階梯**：可依序評估「選項 B：Tab5 外接 2.4 GHz MMCX 天線（控制 `PI4IOE 0x43` bit 0 `RF_PTH_L_INT_H_EXT`）」、「選項 C：借用隨身 AP／手機熱點」，或經授權修改 `shared/media_proto.h` 導入「選項 D：IMA-ADPCM 語音壓縮搭配 `LR`」。
- **Google 文件同步權限待排除**：目前本機 [`i_need_to_know.md`](i_need_to_know.md) 已同步至最新內容，但線上 Google 文件（ID: `18SzIqMNhEBY3ZbF8uCjpQq2CdPJ8xh_9hgk8S-K74dQ`）因 `vincenthsu0708@gmail.com` 缺少編輯權限無法寫入，待確認共用權限或切換登入帳號後即可補匯入。
- **後續兒童互動遊戲或 `Home LAN` 免填 IP**：實機驗收完成後，可選擇實作「Home LAN mDNS 自動尋找」或「加入陀螺儀／聲音的雙機兒童小遊戲」。

---

## 歷次任務紀錄
| 日期 | 目標 | 變更 | 影響章節 |
| --- | --- | --- | --- |
| 2026-11-19 | 建立 Phase 1 專案骨架與知識文件 | 更新 `README.md`、`cores3/platformio.ini`、`cores3/src/main.cpp`；新增 `cores3/wifi.ini.example`、`cores3/scripts/load_wifi_config.py`、`cores3/src/intercom_config.h` 與本文件 `i_need_to_know.md`。 | 全文初版建立 |
| 2026-11-19 | 鎖定 `espressif32@54.3.21` 修復 `cam_task` 當機並完成 Phase 1 實機驗證 | `platformio.ini` 改用 `espressif32@54.3.21`，解決 `55.3.30` (`Arduino 3.3.0`) `cam_task` stack canary 溢位問題；實機確認相機預覽成功。 | 關鍵決策與原因、如何確認有效 |
| 2026-11-19 | 實作 Phase 2 本地影音自測並通過編譯 | 新增 `audio_ptt.h` / `audio_ptt.cpp`；更新 `intercom_config.h`、`main.cpp`（加入 `frame2jpg()` 基準與 `Hold Talk` 半雙工 PTT 錄放）、`README.md`。 | 當前任務、系統如何運作、程式閱讀入口、如何確認有效 |
| 2026-11-19 | 記錄 Phase 2 實測數據並完成 Phase 3 實作與編譯 | 記錄 Phase 2 實機基準與 M5GO Bottom3 (`GPIO 5`) 確認；新增 `led_bar.h/.cpp`、`intercom_signaling.h/.cpp`；擴充 `load_wifi_config.py` 與 `main.cpp`（STA/SoftAP、TCP `8080` 信令、50% 亮度 LED Bar）。 | 當前任務、系統如何運作、關鍵決策與原因、程式閱讀入口、如何確認有效 |
| 2026-11-19 | 修復 M5GO Bottom3 LED Bar 燒錄後常亮白光問題 | 將 `led_bar.cpp` 由 `M5Unified` `LedBus_RMT` 改為 Arduino-ESP32 原生 `rmtInit` / `rmtWrite`，修正 ESP32-S3 48-word RMT 區塊不相容並加入 `60 ms` 上電復位延遲與待命自清。 | 系統如何運作、關鍵決策與原因、如何確認有效 |
| 2026-11-19 | 改為 `GPIO 13` 分時多工驅動底座 LED Bar | 依實機驗證結果（`GPIO 5` 無效、喇叭 `GPIO 13` 觸發白光）將 `kLedBarPin` 改為 `13`，實作 `!M5.Speaker.isRunning()` 時原子 `rmtInit`/`rmtWrite`/`rmtDeinit`，並在播放結束後立即清燈。 | 系統如何運作、關鍵決策與原因、程式閱讀入口、如何確認有效 |
| 2026-11-19 | 完成 `GPIO 13` LED Bar 實機驗證並同步經驗至 `cores3-camera-demo` | 實測確認按住 `Hold Talk` 亮紅燈、播放時亮白燈、播畢熄滅；將此硬體接線與原生 RMT 避坑規範補入 `../cores3-camera-demo/README.md`。 | 如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 修復 `Call` 無反應與 `Cam + JPG` 誤觸切換為 OFF | `main.cpp` 加入 `400 ms` 切換畫面觸控防誤觸並強制重置 `JPG: ON`；`intercom_signaling.cpp` 改為無對端時亦可先進入 `Calling`（琥珀慢閃）並在對端連入時補送 `call`。 | 如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 完成 Phase 3 實機驗收並建立 Phase 4A Tab5 專案 | 依實機回報更新 Phase 3 狀態為已驗證；新增 `tab5/` 完整 PlatformIO 專案（`platformio.ini`、`wifi.ini.example`、`load_wifi_config.py`、`intercom_config.h`、`audio_ptt.*`、`intercom_signaling.*`、`main.cpp`）並編譯通過，更新 `README.md` 與 `tab5/README.md`。 | 當前任務、系統如何運作、關鍵決策與原因、程式閱讀入口、如何確認有效、未解問題與下次可學 |
| 2026-11-20 | 雙機 UI 改為兒童向繁體中文可愛粉彩「小熊波波對講機」 | 更新 `cores3/src/{main.cpp,intercom_signaling.cpp,audio_ptt.cpp}` 與 `tab5/src/{main.cpp,intercom_signaling.h,intercom_signaling.cpp,audio_ptt.cpp}`，使用 `efontTW_16_b`/`24_b`、果凍按鈕與動態小熊表情（協定 JSON 與串口日誌維持 ASCII）；雙專案編譯通過並於 `tab5/README.md` 補入 M5Launcher 部署規範。 | 關鍵決策與原因、如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 完成 Phase 4A 實機驗收並實作 Phase 4B UDP 即時影音串流 | 依實機回報更新 Phase 4A 為已驗證；新增 `shared/media_proto.h`、`cores3/src/video_streamer.*`、`tab5/src/video_receiver.*`，升級雙端 `audio_ptt.*` 與 `main.cpp` 支援 UDP `8081` 雙向半雙工語音與 UDP `8082` QVGA JPEG 即時畫面；雙專案編譯通過並更新 `protocol.md` 與 `README.md`。 | 當前任務、系統如何運作、關鍵決策與原因、程式閱讀入口、如何確認有效、未解問題與下次可學 |
| 2026-11-20 | 優化 Phase 4B 語音清晰度並將 Tab5 語音拆至 Core 0 | 依實機斷音回報調整為 `40 ms`（640 樣本/`1292B`）單包、提高麥克風 `magnification=5`／DMA `priority=4`、取消講話中 `150 ms` 重繪、CoreS3 講話時視訊自動降頻讓路，並將 Tab5 UDP `8081` 音訊改為 Core 0 `AudCore0` 獨立任務；雙專案編譯通過並更新 `protocol.md`／`README.md`。 | 系統如何運作、關鍵決策與原因、如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 完成 Phase 4B 實機驗收，實作雙機電量修正與 NVS 亮度設定功能 | 依實機確認「聲音很清楚」將 Phase 4B 改標為已驗證（移除舊待驗證條目並補充本輪編譯指標）；修正 Tab5 INA226 插 USB `0%`↔`100%` 跳動、補上 CoreS3 AXP2101 頂部電量顯示，並於雙機新增 8 段「功能設定／設定」亮度頁與 `Preferences` NVS 斷電記憶；雙專案編譯通過並更新 `README.md`／`tab5/README.md`。 | 當前任務、系統如何運作、關鍵決策與原因、如何確認有效、未解問題與下次可學、歷次任務紀錄 |
| 2026-11-20 | 消除 Tab5 頂部標題列 3 秒規律閃爍 | 移除 `tab5/src/main.cpp` 每 `3 秒`無條件重刷，改以 `headerDirty` 僅於內容改變時透過 `1280×78` PSRAM `LGFX_Sprite` (`headerSprite`) 離屏雙緩衝單次貼上，並更新 CoreS3 實機部分驗證紀錄與最新 Tab5 編譯指標。 | 系統如何運作、如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 修復 CoreS3 通話晃動閃爍並實作 Tab5 `SC202CS` 前鏡頭獨立驗證頁 | 1. [`cores3/src/main.cpp`](cores3/src/main.cpp) 新增 `drawStatusMetricLine()` 與 `drawConnectedTalkStateUpdate()` 取代通話中 `vidFps`/講話切換引發的 `drawMainScreen()` (`fillScreen`) 整屏閃爍。<br>2. 新增 [`tab5/src/tab5_camera.h`](tab5/src/tab5_camera.h) / [`tab5/src/tab5_camera.cpp`](tab5/src/tab5_camera.cpp) 與 `Tab5`「功能設定 → 前鏡頭測試 (SC202CS)」驗證頁，實作全域 `PLL_F80M` LEDC、`Timer 3/Ch 7` `24 MHz` XCLK、`PI4IOE(0)` Bit 6 `CAM_RST`、`M5.In_I2C` `0x36/0xEB52`、`MIPI-CSI + ISP + PPA + 硬體 JPEG Q60` 與來電自動停鏡頭安全保護；移除舊「電源版」待實測舊編譯數字改為本版實測編譯結果。 | 全章節同步更新 |
| 2026-11-20 | 依 `COM6` 實測日誌修復 Tab5 CSI 連續取幀、PPA/JPEG 128B 對齊與時間下溢 | 記錄首輪實機已驗證項目（`23.98 MHz` XCLK、`0xEB52`、`luma=104~118`、重啟 PSRAM `31,308,084 B` 零洩漏），並於 `tab5_camera.{h,cpp}` 移除互斥 `on_get_new_trans` 改採 `on_trans_finished` 號誌配合 `esp_cam_ctlr_receive()`、`jpgInBuf_` 改 `heap_caps_aligned_alloc(128, alignUp128(...))`、計時全面改用即時 `millis()` 與有號差值；更新最新 Tab5 編譯數字為 `2,243,008 B`。 | 關鍵決策與原因、如何確認有效、歷次任務紀錄 |
| 2026-11-20 | 記錄 Tab5 前鏡頭本機實測全數通過，並完成 Phase 4C 雙向同步視訊與兩項修正 | 1. 補記 `15:12` `COM6` 實測成果（連續 `147` 幀 `tout=0`、`fps=6.4–6.8`、HW JPEG `2.0–4.5 KB`、`45.1 ms`、`0 B` PSRAM 洩漏）。<br>2. 新增 [`tab5/src/tab5_video_streamer.{h,cpp}`](tab5/src/tab5_video_streamer.h) 與 [`cores3/src/video_receiver.{h,cpp}`](cores3/src/video_receiver.h)，升級 [`tab5/src/tab5_camera.{h,cpp}`](tab5/src/tab5_camera.cpp)、[`tab5/src/main.cpp`](tab5/src/main.cpp)（Core 0 優先權 `1` 串流、延後 Core 1 I2C、右側「我的畫面」`160×88` 自拍卡、移除 `esp_cache_msync(UNALIGNED)`、`Tab5BatteryMonitor` `30s`/`20s` 防誤跳）與 [`cores3/src/main.cpp`](cores3/src/main.cpp)（`24+176+40` 通話畫面與音訊前後補抽），更新 [`protocol.md`](protocol.md)、[`README.md`](README.md)、[`tab5/README.md`](tab5/README.md) 並通過雙機 `pio run`（`cores3`: `1,911,328 B`；`tab5`: `2,248,944 B`）。 | 全章節同步更新 |
| 2026-11-20 | 記錄 Phase 4C 實機顯示成功並實作 Phase 4D 鏡頭切換、弱訊協同保語音與 RSSI 顯示 | 1. 依實機確認「雙方畫面皆可正常顯示」更新 Phase 4C 狀態。<br>2. 擴充雙端 [`intercom_signaling.{h,cpp}`](cores3/src/intercom_signaling.cpp) 與 [`protocol.md`](protocol.md) 加入 `video_state`（`cam_on`/`weak_pause`）；升級 [`cores3/src/main.cpp`](cores3/src/main.cpp) 與 [`tab5/src/main.cpp`](tab5/src/main.cpp) 加入 `esp_wifi_ap_get_sta_list()`/`WiFi.RSSI()` `1 Hz` 訊號監測、`4 格條 + dBm` 顯示、`-80/-73 dBm`（`3s/5s/6s`）雙端協同自動暫停畫面保語音，以及通話中「開／關鏡頭」按鈕（含純語音狀態提醒卡）。<br>3. 更新 [`README.md`](README.md)、[`tab5/README.md`](tab5/README.md) 與 `i_need_to_know.md`，雙機 `pio run` 編譯通過（`cores3`: `1,915,040 B`；`tab5`: `2,254,336 B`）。 | 全章節同步更新 |
| 2026-11-23 | 依實測 `SoftAp` 距離過短回報實作選項 A 純軟體 Wi-Fi RF 調校 | 1. 於 [`cores3/src/intercom_config.h`](cores3/src/intercom_config.h) 與 [`tab5/src/intercom_config.h`](tab5/src/intercom_config.h) 集中定義 `kSoftApDefaultChannel=11`、`kSoftApMaxConnections=2`、`kSoftApScanMaxMsPerChan=80`、`kWifiMaxTxPowerQuarterDbm=80`。<br>2. [`cores3/src/intercom_signaling.cpp`](cores3/src/intercom_signaling.cpp) 新增 `selectCleanSoftApChannel()`（加權掃描 `{11,6,1}`）、`setCoreS3Protocol()` 與 `applyCoreS3RfTuning()`，於 `SoftAp` 強制 `HT20`、`PS_NONE`、`20.0 dBm` 並試啟 `11B\|11G\|11N\|LR`（失敗回退標準協定；`STA` 嚴格禁用 `LR`），並印出 `[RF]` 回讀日誌。<br>3. [`tab5/src/intercom_signaling.cpp`](tab5/src/intercom_signaling.cpp) 補齊 `WiFi.setSleep(false)` ＋ `esp_wifi_set_ps(WIFI_PS_NONE)` 與 `applyTab5StaRfTuning()`（強制 `HT20`、`20.0 dBm`，`DirectAp` 試啟 `11B\|11G\|11N\|LR` 並保留 `C6` RPC 回退、`HomeLan` 維持標準/`11AX`），同步更新 [`README.md`](README.md)、[`tab5/README.md`](tab5/README.md) 與 `i_need_to_know.md`，雙機 `pio run` 編譯通過（`cores3`: `1,918,256 B`；`tab5`: `2,256,688 B`）。 | 當前任務、系統如何運作、關鍵決策與原因、如何確認有效、未解問題與下次可學、歷次任務紀錄 |
| 2026-11-24 | 記錄選項 A 實機距離改善，並於雙機設定頁新增「通話預設鏡頭：開／關」（NVS 斷電記憶，出廠預設關） | 1. 記錄 Tab5 `COM6` 實機 `[RF]` 驗證通過（`bw=1`, `proto=0x0F`, `tx=20.00 dBm`, `ps=0`, `ch=11`）與使用者確認連線距離變遠。<br>2. 更新 [`cores3/src/main.cpp`](cores3/src/main.cpp) 與 [`tab5/src/main.cpp`](tab5/src/main.cpp)：新增 NVS 鍵 `"def_cam_on"`（`kDefaultCallCamEnabled = false`）、於雙機設定頁加入「通話預設鏡頭：開／關」切換鈕（點擊即時存 NVS），並讓 `syncCallStateTransition()` 每次進出通話皆以 `defaultCallCamEnabled` 初始化 `userCamEnabled`（通話中仍可隨時手動開關鏡頭且保留弱訊停影保護）。<br>3. 更新 [`README.md`](README.md)、[`tab5/README.md`](tab5/README.md) 與 `i_need_to_know.md`，雙機 `pio run` 編譯通過（`cores3`: `1,918,864 B`；`tab5`: `2,257,472 B`）。 | 當前任務、系統如何運作、關鍵決策與原因、如何確認有效、歷次任務紀錄 |
