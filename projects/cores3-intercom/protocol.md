# 對講通訊協定草案

第一版限定兩台設備連接同一個區域 Wi-Fi。控制訊息和影音傳輸分開處理；此文件先定義控制流程，影音格式待音訊硬體測試後再決定。

## 通話狀態

`idle` → `calling` / `ringing` → `connected` → `idle`

- 主叫端按「呼叫」後進入 `calling`。
- 被叫端收到呼叫後進入 `ringing`，顯示「接聽／拒接」。
- 接聽後兩端進入 `connected`。
- 拒接、掛斷、逾時或連線中斷時，兩端回到 `idle`。

## 控制訊息

控制訊息至少包含 `type`、`call_id`、`from`、`to` 和 `timestamp`。第一版訊息類型：

| `type` | 用途 |
| --- | --- |
| `call` | 發起呼叫。 |
| `accept` | 接聽來電。 |
| `reject` | 拒絕來電。 |
| `hangup` | 結束通話。 |
| `heartbeat` | 確認對方仍在線。 |
| `video_state` | 通話中協同回報鏡頭與弱訊狀態（額外欄位：`cam_on` 布林、`weak_pause` 布林，供對端立即切換純語音介面或協調暫停雙向視訊保語音）。 |

建議先以區域網路 TCP 或 WebSocket 實作可靠的控制訊息。即時音訊／影像另行評估 UDP、封包大小、緩衝與丟包處理；不要把 Wi-Fi 密碼寫進協定文件或提交到 Git。

---

## 即時影音串流（Phase 4B / 4C UDP 對稱協定）

控制信令透過 TCP `8080` 進入 `connected` 後，雙機同時開啟共用結構 [`shared/media_proto.h`](shared/media_proto.h) 定義之 UDP 影音通道（離開 `connected` 立即關閉）：

| 通道 | UDP 埠 | 方向 | 封包標頭（`12 bytes`，Packed Little-Endian） | 負載規格與防丟包機制 |
| --- | --- | --- | --- | --- |
| **即時 PTT 語音** | `8081` | 雙向半雙工（誰按住說話誰發送） | `AudioPacketHeader`：`magic=0x4149`、`seq`、`sampleRate=16000`、`sampleCount=640`、`timestampMs` | 每 `40 ms` 一包 `640` 樣本 16-bit 單聲道 PCM（`1280 bytes`，總長 `1292 bytes < MTU` 免 IP 分片）；接收端使用 8 槽環形抖動緩衝（`kRxMaxQueue=5`）搭配 `80 ms` 起播門檻，對方停話 `450 ms` 自動釋放喇叭。 |
| **即時雙向視訊** | `8082` | 對稱雙向（CoreS3 ↔ Tab5，Phase 4C） | `VideoChunkHeader`：`magic=0x5649`、`frameId`、`chunkIdx`、`totalChunks`、`chunkBytes`、`frameBytes` | **CoreS3 → Tab5**：`GC0308` QVGA (`320×240`) JPEG Q60 分片傳送，Tab5 重組驗證 `FF D8..FF D9` 後放大 `2x`（`640×480`）繪製；<br>**Tab5 → CoreS3**：`SC202CS` 經 ESP32-P4 ISP + PPA 裁切縮放＋鏡像並以硬體 JPEG Q60 壓出 `320×176`（約 `2.0–4.5 KB`，裁除尾端對齊位元組至 `FF D9`），CoreS3 以 1:1 繪製於中央區域（`0, 24, 320, 176`）；任一端講話時自動降頻並於 CoreS3 節流繪圖（`250 ms`）與前後補抽音訊，遇到新版 `frameId` 或 `300 ms` 未完整幀即丟棄不阻塞語音。 |
