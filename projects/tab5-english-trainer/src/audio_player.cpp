#include "audio_player.h"

#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <cstdio>
#include <cstring>
#include <esp_heap_caps.h>
#include <soc/soc_caps.h>

#if __has_include(<SD_MMC.h>) && defined(SOC_SDMMC_HOST_SUPPORTED)
#include <SD_MMC.h>
#define TRAINER_HAS_SD_MMC
#endif

namespace trainer {

namespace {
constexpr size_t kWavBufCapacity = 512 * 1024;
constexpr uint8_t kVolumeCurve[11] = {
    0, 32, 56, 80, 104, 128, 152, 176, 200, 224, 248
};
}  // namespace

fs::FS* AudioPlayer::mountCard() {
#if defined(TRAINER_HAS_SD_MMC)
  if (M5.hasSDMMC()) {
    const int clk = M5.getPin(m5::pin_name_t::sd_mmc_clk);
    const int cmd = M5.getPin(m5::pin_name_t::sd_mmc_cmd);
    const int d0 = M5.getPin(m5::pin_name_t::sd_mmc_d0);
    const int d1 = M5.getPin(m5::pin_name_t::sd_mmc_d1);
    const int d2 = M5.getPin(m5::pin_name_t::sd_mmc_d2);
    const int d3 = M5.getPin(m5::pin_name_t::sd_mmc_d3);
    if (SD_MMC.setPins(clk, cmd, d0, d1, d2, d3)) {
      if (SD_MMC.begin("/sdcard", false)) {
        Serial.println("[SD] Mounted 4-bit SD_MMC successfully.");
        return &SD_MMC;
      }
      if (SD_MMC.begin("/sdcard", true)) {
        Serial.println("[SD] Mounted 1-bit SD_MMC successfully.");
        return &SD_MMC;
      }
    }
  }
#endif
  int cs = M5.getPin(m5::pin_name_t::sd_spi_cs);
  if (cs < 0) cs = GPIO_NUM_4;
  if (M5.hasSD()) {
    SPI.begin(M5.getPin(m5::pin_name_t::sd_spi_sclk),
              M5.getPin(m5::pin_name_t::sd_spi_miso),
              M5.getPin(m5::pin_name_t::sd_spi_mosi),
              cs);
  }
  if (SD.begin(cs, SPI, 25000000)) {
    Serial.println("[SD] Mounted SPI SD successfully.");
    return &SD;
  }
  Serial.println("[SD] No microSD card detected.");
  return nullptr;
}

bool AudioPlayer::init() {
  wavBuf_ = static_cast<uint8_t*>(
      heap_caps_malloc(kWavBufCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!wavBuf_) {
    wavBuf_ = static_cast<uint8_t*>(malloc(128 * 1024));
    wavBufCap_ = wavBuf_ ? (128 * 1024) : 0;
  } else {
    wavBufCap_ = kWavBufCapacity;
  }

  auto spkCfg = M5.Speaker.config();
  spkCfg.task_priority = 4;
  spkCfg.task_pinned_core = 1;
  M5.Speaker.config(spkCfg);
  if (!M5.Speaker.isRunning()) {
    M5.Speaker.begin();
  }
  setVolumeStep(volumeStep_.load());

  card_ = mountCard();
  setAudioBaseDir("/english_trainer/audio");

  cmdQueue_ = xQueueCreate(1, sizeof(AudioCmd));
  if (cmdQueue_) {
    xTaskCreatePinnedToCore(
        workerEntry,
        "AudioWorker",
        6144,
        this,
        3,
        &workerTask_,
        1);
  }
  return card_ != nullptr;
}

void AudioPlayer::setAudioBaseDir(const String& dir) {
  audioBaseDir_ = dir.length() > 0 ? dir : String("/english_trainer/audio");
  hasAudioPack_ = false;
  if (!card_) return;
  // Detect either u01_01.wav or sfx_ok.wav inside the chosen pack audio folder
  if (card_->exists((audioBaseDir_ + "/u01_01.wav").c_str()) ||
      card_->exists((audioBaseDir_ + "/sfx_ok.wav").c_str())) {
    hasAudioPack_ = true;
  }
  Serial.printf("[AUDIO] BaseDir=%s pack=%s\n",
                audioBaseDir_.c_str(),
                hasAudioPack_ ? "FOUND" : "MISSING");
}

void AudioPlayer::setVolumeStep(uint8_t step) {
  if (step > 10) step = 10;
  volumeStep_.store(step);
  M5.Speaker.setVolume(kVolumeCurve[step]);
}

void AudioPlayer::enqueue(const AudioCmd& cmd) {
  if (!cmdQueue_) return;
  xQueueOverwrite(cmdQueue_, &cmd);
}

void AudioPlayer::stop() {
  AudioCmd cmd;
  cmd.type = CmdType::kStop;
  enqueue(cmd);
}

void AudioPlayer::playWord(const String& wordId, bool slow) {
  if (volumeStep_.load() == 0) return;
  AudioCmd cmd;
  cmd.type = CmdType::kWav;
  cmd.fallbackFreq = slow ? 520 : 660;
  cmd.fallbackMs = 70;
  std::snprintf(cmd.path, sizeof(cmd.path), "%s/%s%s.wav",
                audioBaseDir_.c_str(), wordId.c_str(), slow ? "_slow" : "");
  enqueue(cmd);
}

void AudioPlayer::playSentence(const String& wordId) {
  if (volumeStep_.load() == 0) return;
  AudioCmd cmd;
  cmd.type = CmdType::kWav;
  cmd.fallbackFreq = 587;
  cmd.fallbackMs = 80;
  std::snprintf(cmd.path, sizeof(cmd.path), "%s/%s_sent.wav",
                audioBaseDir_.c_str(), wordId.c_str());
  enqueue(cmd);
}

void AudioPlayer::playSfxOk() {
  if (volumeStep_.load() == 0) return;
  AudioCmd cmd;
  cmd.type = CmdType::kSfxOk;
  cmd.fallbackFreq = 784;
  cmd.fallbackMs = 80;
  std::snprintf(cmd.path, sizeof(cmd.path), "%s/sfx_ok.wav", audioBaseDir_.c_str());
  enqueue(cmd);
}

void AudioPlayer::playSfxErr() {
  if (volumeStep_.load() == 0) return;
  AudioCmd cmd;
  cmd.type = CmdType::kSfxErr;
  cmd.fallbackFreq = 262;
  cmd.fallbackMs = 120;
  std::snprintf(cmd.path, sizeof(cmd.path), "%s/sfx_err.wav", audioBaseDir_.c_str());
  enqueue(cmd);
}

void AudioPlayer::playSfxWin() {
  if (volumeStep_.load() == 0) return;
  AudioCmd cmd;
  cmd.type = CmdType::kSfxWin;
  cmd.fallbackFreq = 1046;
  cmd.fallbackMs = 160;
  std::snprintf(cmd.path, sizeof(cmd.path), "%s/sfx_win.wav", audioBaseDir_.c_str());
  enqueue(cmd);
}

void AudioPlayer::workerEntry(void* arg) {
  static_cast<AudioPlayer*>(arg)->workerLoop();
}

void AudioPlayer::workerLoop() {
  AudioCmd cmd;
  for (;;) {
    if (xQueueReceive(cmdQueue_, &cmd, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    if (cmd.type == CmdType::kStop) {
      if (M5.Speaker.isPlaying()) {
        M5.Speaker.stop();
      }
      continue;
    }

    if (volumeStep_.load() == 0) {
      continue;
    }

    if (!playWavSync(cmd.path)) {
      // Fallback: try legacy root audio dir for shared SFX
      if (cmd.type == CmdType::kSfxOk && playWavSync("/english_trainer/audio/sfx_ok.wav")) continue;
      if (cmd.type == CmdType::kSfxErr && playWavSync("/english_trainer/audio/sfx_err.wav")) continue;
      if (cmd.type == CmdType::kSfxWin && playWavSync("/english_trainer/audio/sfx_win.wav")) continue;
      M5.Speaker.tone(cmd.fallbackFreq, cmd.fallbackMs);
    }
  }
}

bool AudioPlayer::playWavSync(const char* path) {
  if (!card_ || !wavBuf_ || wavBufCap_ == 0 || !path || path[0] == '\0') {
    return false;
  }

  File f = card_->open(path, FILE_READ);
  if (!f) {
    return false;
  }

  const size_t fileSize = f.size();
  if (fileSize < 44 || fileSize > wavBufCap_) {
    f.close();
    return false;
  }

  if (M5.Speaker.isPlaying()) {
    M5.Speaker.stop();
    const uint32_t t0 = millis();
    while (M5.Speaker.isPlaying() && (millis() - t0) < 80) {
      vTaskDelay(1);
    }
  }

  const size_t nRead = f.read(wavBuf_, fileSize);
  f.close();
  if (nRead != fileSize) {
    return false;
  }

  M5.Speaker.setVolume(kVolumeCurve[volumeStep_.load()]);
  return M5.Speaker.playWav(wavBuf_, fileSize, 1, 0, true);
}

}  // namespace trainer
