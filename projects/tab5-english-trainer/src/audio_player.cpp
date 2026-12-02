#include "audio_player.h"

#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <soc/soc_caps.h>

#if __has_include(<SD_MMC.h>) && defined(SOC_SDMMC_HOST_SUPPORTED)
#include <SD_MMC.h>
#define TRAINER_HAS_SD_MMC
#endif

namespace trainer {

namespace {
constexpr size_t kWavBufCapacity = 512 * 1024;  // 512 KB in PSRAM (~16 sec @ 16kHz 16-bit mono)
constexpr uint8_t kVolumeTable[3] = {0, 155, 225};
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
    Serial.printf("[SD] Trying 4-bit SD_MMC (CLK=%d CMD=%d D0=%d D1=%d D2=%d D3=%d)\n",
                  clk, cmd, d0, d1, d2, d3);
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
  M5.Speaker.config(spkCfg);
  if (!M5.Speaker.isRunning()) {
    M5.Speaker.begin();
  }
  setVolumeLevel(volumeLevel_);

  card_ = mountCard();
  if (card_) {
    hasAudioPack_ = card_->exists("/english_trainer/audio/u01_01.wav");
    Serial.printf("[AUDIO] Offline audio pack: %s\n",
                  hasAudioPack_ ? "FOUND" : "NOT FOUND (/english_trainer/audio)");
  }
  return card_ != nullptr;
}

void AudioPlayer::setVolumeLevel(uint8_t level) {
  volumeLevel_ = level > 2 ? 2 : level;
  M5.Speaker.setVolume(kVolumeTable[volumeLevel_]);
}

void AudioPlayer::stop() {
  if (M5.Speaker.isPlaying()) {
    M5.Speaker.stop();
  }
}

bool AudioPlayer::playWavFile(const String& path) {
  if (volumeLevel_ == 0 || !card_ || !wavBuf_ || wavBufCap_ == 0) {
    return false;
  }
  if (!card_->exists(path.c_str())) {
    Serial.printf("[AUDIO] Missing WAV: %s\n", path.c_str());
    return false;
  }

  File f = card_->open(path.c_str(), FILE_READ);
  if (!f) {
    return false;
  }

  const size_t fileSize = f.size();
  if (fileSize < 44 || fileSize > wavBufCap_) {
    Serial.printf("[AUDIO] Invalid WAV size (%u B) for %s\n",
                  static_cast<unsigned>(fileSize), path.c_str());
    f.close();
    return false;
  }

  // Stop any current playback before overwriting the shared PSRAM buffer.
  if (M5.Speaker.isPlaying()) {
    M5.Speaker.stop();
    const uint32_t t0 = millis();
    while (M5.Speaker.isPlaying() && (millis() - t0) < 120) {
      delay(2);
    }
  }

  const size_t nRead = f.read(wavBuf_, fileSize);
  f.close();
  if (nRead != fileSize) {
    return false;
  }

  return M5.Speaker.playWav(wavBuf_, fileSize, 1, 0, true);
}

bool AudioPlayer::playWord(const String& wordId, bool slow) {
  String path = "/english_trainer/audio/" + wordId + (slow ? "_slow.wav" : ".wav");
  if (playWavFile(path)) {
    return true;
  }
  // Gentle beep fallback if audio pack is not installed yet
  if (volumeLevel_ > 0) {
    M5.Speaker.tone(slow ? 520 : 660, 80);
  }
  return false;
}

bool AudioPlayer::playSentence(const String& wordId) {
  String path = "/english_trainer/audio/" + wordId + "_sent.wav";
  if (playWavFile(path)) {
    return true;
  }
  if (volumeLevel_ > 0) {
    M5.Speaker.tone(587, 90);
  }
  return false;
}

void AudioPlayer::playSfxOk() {
  if (volumeLevel_ == 0) return;
  if (!playWavFile("/english_trainer/audio/sfx_ok.wav")) {
    M5.Speaker.tone(784, 90);
  }
}

void AudioPlayer::playSfxErr() {
  if (volumeLevel_ == 0) return;
  if (!playWavFile("/english_trainer/audio/sfx_err.wav")) {
    M5.Speaker.tone(262, 140);
  }
}

void AudioPlayer::playSfxWin() {
  if (volumeLevel_ == 0) return;
  if (!playWavFile("/english_trainer/audio/sfx_win.wav")) {
    M5.Speaker.tone(1046, 180);
  }
}

}  // namespace trainer
