#pragma once

#include <Arduino.h>
#include <FS.h>
#include <cstddef>
#include <cstdint>

namespace trainer {

class AudioPlayer {
 public:
  bool init();
  fs::FS* sdFs() const { return card_; }
  bool hasSdCard() const { return card_ != nullptr; }
  bool hasAudioPack() const { return hasAudioPack_; }

  void setVolumeLevel(uint8_t level);  // 0=mute, 1=medium, 2=loud
  void stop();

  bool playWord(const String& wordId, bool slow = false);
  bool playSentence(const String& wordId);
  void playSfxOk();
  void playSfxErr();
  void playSfxWin();

 private:
  fs::FS* mountCard();
  bool playWavFile(const String& path);

  fs::FS* card_ = nullptr;
  bool hasAudioPack_ = false;
  uint8_t volumeLevel_ = 2;
  uint8_t* wavBuf_ = nullptr;
  size_t wavBufCap_ = 0;
};

}  // namespace trainer
