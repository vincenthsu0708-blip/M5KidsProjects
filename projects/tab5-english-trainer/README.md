# 國小五年級英文單字樂園 (`tab5-english-trainer`)

專為 **M5Stack Tab5 (ESP32-P4)** 打造的離線互動英文單字學習 App，對齊台灣教育部 108 課綱國小五年級跨版本 160 個核心單字（10 大主題）。

## 功能特色

1. **單元地圖首頁**：10 個生活主題單元（星期時間、學校科目、國家旅遊、季節天氣、日常動作、食物三餐、地點社區、交通方向、情緒健康、職業衣物），即時顯示熟記星等、連勝紀錄、XP 經驗值與錯題本入口。
2. **單字複習卡（點擊即發音）**：
   - 大字英文單字、詞性、繁體中文釋義、生活化例句與中文翻譯。
   - 支援 **標準語速**、**0.75x 烏龜慢速**、**完整例句朗讀**。
   - 支援「隱藏中文自測模式」與「已熟記／還不熟」切換。
3. **仿 Duolingo 多元測驗模式**：
   - **綜合闖關（10 題）**：混合聽音選字、中英配對、例句選詞填空、例句拼字填空。
   - **例句拼字填空**：自動保留空格與撇號（如 `wake up`、`o'clock`），小朋友只需點選打散的字母磚即可拼字。
   - **5 顆愛心 ❤️ ＋ Combo 連對加分 ＋ 錯題結尾重練**，學習進度與錯題本自動存於 NVS。
4. **完全離線真人語音包 + SD 卡自訂擴充**：
   - 內建 160 字編譯於 Flash，不插卡也能直接學習。
   - 將 `english_trainer_sd_pack.zip` 解壓縮，把 `english_trainer/` 資料夾放進 microSD 卡根目錄，即可開啟全離線 Microsoft Neural 真人發音（483 組 WAV）。
   - 家長也可直接編輯 SD 卡中的 `/english_trainer/vocab.json` 擴充或替換為學校段考單字。

## M5Launcher microSD 卡安裝方式

1. 從 GitHub Pages 網頁下載：
   - `EnglishTrainer_Tab5.bin`（放入 microSD 卡供 M5Launcher 載入）
   - `english_trainer_sd_pack.zip`（解壓後將整個 `english_trainer/` 資料夾放至 microSD 卡根目錄）
2. microSD 卡目錄結構範例：
   ```text
   /
   ├── EnglishTrainer_Tab5.bin
   ├── Intercom_Tab5.bin
   └── english_trainer/
       ├── vocab.json
       └── audio/
           ├── u01_01.wav
           ├── u01_01_slow.wav
           ├── u01_01_sent.wav
           └── ...
   ```
3. 在 Tab5 開機進入 **M5Launcher** → 選擇 `EnglishTrainer_Tab5.bin` 啟動即可開始使用！

## 開發與重新產生字庫／語音包

```bash
# 重新由腳本產生 vocab_grade5.json 與 src/vocab_builtin.h
python3 projects/tab5-english-trainer/scripts/build_vocab_data.py

# 重新產生 483 組離線真人語音 WAV 與 SD 卡壓縮包
python3 projects/tab5-english-trainer/scripts/generate_audio_pack.py

# 編譯並匯出至 docs/firmware/
python3 scripts/build_and_export.py --app english_trainer
```
