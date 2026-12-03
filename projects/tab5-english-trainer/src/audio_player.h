#pragma once

#include <Arduino.h>
#include <FS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace trainer {

class AudioPlayer {
 public:
  bool init();
  fs::FS* sdFs() const { return card_; }
  bool hasSdCard() const { return card_ != nullptr; }
  bool hasAudioPack() const { return hasAudioPack_; }

  // Switch active audio directory (supports multi-textbook course packs on SD)
  void setAudioBaseDir(const String& dir);
  const String& audioBaseDir() const { return audioBaseDir_; }

  // 0..10 (0 = mute, 1..10 = 10 volume steps)
  void setVolumeStep(uint8_t step);
  uint8_t volumeStep() const { return volumeStep_.load(); }

  // Non-blocking playback dispatched to FreeRTOS Core 1 worker task
  void stop();
  void playWord(const String& wordId, bool slow = false);
  void playSentence(const String& wordId);
  void playSfxOk();
  void playSfxErr();
  void playSfxWin();

 private:
  enum class CmdType : uint8_t {
    kStop = 0,
    kWav = 1,
    kSfxOk = 2,
    kSfxErr = 3,
    kSfxWin = 4,
  };

  struct AudioCmd {
    CmdType type = CmdType::kStop;
    uint16_t fallbackFreq = 660;
    uint16_t fallbackMs = 80;
    char path[96] = {0};
  };

  fs::FS* mountCard();
  void enqueue(const AudioCmd& cmd);
  static void workerEntry(void* arg);
  void workerLoop();
  bool playWavSync(const char* path);

  fs::FS* card_ = nullptr;
  bool hasAudioPack_ = false;
  String audioBaseDir_ = "/english_trainer/audio";
  std::atomic<uint8_t> volumeStep_{8};
  uint8_t* wavBuf_ = nullptr;
  size_t wavBufCap_ = 0;
  QueueHandle_t cmdQueue_ = nullptr;
  TaskHandle_t workerTask_ = nullptr;
};

}  // namespace trainer
