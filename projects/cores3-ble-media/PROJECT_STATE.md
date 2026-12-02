# PROJECT_STATE — `cores3-ble-media`

- **最後更新**：2026-11-26
- **專案路徑**：`projects/cores3-ble-media/`
- **目標硬體**：M5Stack CoreS3 (ESP32-S3) + FACES Bottom3 + Gamepad3 (`0x08`)
- **目標主機**：Samsung Galaxy S24+（先行試測）→ FiiO R7 Android 模式（正式目標）

---

## 階段進度總覽

| 階段 | 內容 | 狀態 | 備註 |
| :--- | :--- | :--- | :--- |
| **Phase 0** | 專案骨架建置、鎖定 `espressif32@54.3.21`、`M5.In_I2C` 讀取 `0x08` | **已實作並編譯通過** | `pio run` 成功（RAM 31.3% / Flash 18.1%） |
| **Phase 1** | `NimBLE-Arduino 2.x` 純 Consumer Control (`0x0C`) 非阻塞佇列與配對管理 | **已實作並編譯通過** | 含 Just Works Bonding 與 3 秒 `SELECT+START` 清除綁定 |
| **Phase 2** | Gamepad 狀態機（去彈跳、單軸鎖定、`Phone`/`R7` 兩段長按連發） | **已實作並編譯通過** | 連發間隔 `180 ms` (Phone) / `75 ms` (R7) |
| **Phase 3** | `Now Playing` UI、設定頁（`PHONE/R7` 預設 R7、`+1/+3/+5`、觸控數字鍵盤校準、10% 步進亮度）、Gamepad I2C 除錯修復 | **已實作並編譯通過** | 修正 `M5.In_I2C.read(..., true)` NACK 協議與 8 次容錯防止漏按／雙擊；亮度改為 `10%..100%` |
| **實機驗證** | S24+ BLE 配對連線（已確認成功）；Gamepad `0x08` 穩定度與新版亮度重測、FiiO R7 | **S24+ 連線通過；修復版待實測** | 需燒錄修復版確認不再出現 `Lost I2C 0x08 connection` 與連跳兩格 |

---

## 已完成驗證證據

- **編譯命令**：`pio run -d "d:\VS Code\m5stack\M5DeviceProjects\projects\cores3-ble-media"`
- **編譯結果**：`[SUCCESS]`（exit code `0`）
- **套件版本**：`platform-espressif32 @ 54.3.21` (`framework-arduinoespressif32 @ 3.2.1`)、`M5GFX @ 0.2.36`、`lvgl @ 9.6.0`、`NimBLE-Arduino @ 2.5.2`、`M5Unified`（本地 `../../../M5Unified`）
- **記憶體使用**：
  - **RAM**：`31.4%` (`102,880 / 327,680` bytes)
  - **Flash**：`19.0%` (`1,242,838 / 6,553,600` bytes)
- **實機回報**：使用者確認初版韌體可成功與 **Samsung S24+** 完成 BLE 連線配對。

---

## 待實機驗證清單 (Pending Hardware Verification)

- [ ] 燒錄至 CoreS3 + FACES Bottom3 Gamepad，於螢幕橫幅確認 `GP 0x08` 與 8 顆按鍵原始位元碼（`0xFE`, `0xFD`, `0xFB`, `0xF7`, `0xEF`, `0xDF`, `0xBF`, `0x7F`）。
- [ ] 配對 **Samsung Galaxy S24+**，驗證 Apple Music 背景播放之 `VOL+`、`VOL-`、`MUTE`、`PLAY/PAUSE`、`NEXT`、`PREV`，以及開啟輸入法確認虛擬鍵盤未被隱藏。
- [ ] 長按 `SELECT + START` 3 秒確認 `BONDS CLEARED` 並清除 S24+ 配對紀錄。
- [ ] 切換至 **`SPD: R7`** 並配對 **FiiO R7（Android 模式，`PO` / `PRE OUT`）**，微調 `kRepeatIntervalR7Ms`（目前預設 `75 ms`）以符合 120 級音量手感。
