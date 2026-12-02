#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <cstddef>
#include <cstdint>
#include "media_proto.h"

namespace intercom {

/// Manages CoreS3 half-duplex ES7210 mic and AW88298 speaker (loopback self-test + UDP 8081 live PTT).
class AudioPtt {
 public:
  enum class State {
    Idle,
    Recording,
    Playing,
    StreamTx,
    StreamRx
  };

  struct Summary {
    size_t samples = 0;
    float durationSec = 0.0f;
    int16_t peakAbs = 0;
    bool valid = false;
  };

  bool init(bool micEnabled, bool speakerEnabled);

  // Idle local loopback self-test
  bool startRecording();
  bool recordStep();
  bool finishRecordingAndPlay(String& messageOut);
  bool pollPlaybackFinished();
  void stopAll();

  // Phase 4B live UDP 8081 call streaming
  bool startCallStream(const IPAddress& peerIp);
  void stopCallStream();
  bool startStreamTx();
  void stopStreamTx();
  bool updateCallStream(uint32_t nowMs, bool& speakerReleasedOut);

  State state() const { return state_; }
  bool ready() const { return buffer_ != nullptr && micEnabled_ && speakerEnabled_; }
  bool isCallStreamActive() const { return callStreamActive_; }
  bool isRemoteTalking() const { return state_ == State::StreamRx; }
  size_t recordedSamples() const { return recordedSamples_; }
  float recordedSeconds() const;
  float streamTxSeconds(uint32_t nowMs) const;
  uint32_t takeTxPacketCount();
  uint32_t takeRxPacketCount();
  const Summary& lastSummary() const { return lastSummary_; }

 private:
  void releaseSpeaker();
  void releaseMic();
  void drainUdpRx();
  bool sendAudioPacket(const int16_t* samples, size_t sampleCount);

  static constexpr size_t kTxBufCount = 3;
  static constexpr size_t kRxRingSlots = 8;
  // Keeping rxQueued_ <= 5 ensures rxWriteIdx_ stays disjoint from the 2 active DMA slots (R-2, R-1).
  static constexpr size_t kRxMaxQueue = 5;

  int16_t* buffer_ = nullptr;
  size_t recordedSamples_ = 0;
  bool micEnabled_ = false;
  bool speakerEnabled_ = false;
  State state_ = State::Idle;
  Summary lastSummary_ = {};

  WiFiUDP udp_;
  IPAddress streamPeerIp_;
  bool callStreamActive_ = false;

  int16_t txBuf_[kTxBufCount][intercom_media::kAudioChunkSamples] = {};
  uint8_t txReadyIdx_ = 0;
  uint8_t txSubmitIdx_ = 2;
  uint16_t txSeq_ = 0;
  uint32_t txStartMs_ = 0;

  int16_t rxSlots_[kRxRingSlots][intercom_media::kAudioChunkSamples] = {};
  uint16_t rxLens_[kRxRingSlots] = {};
  size_t rxWriteIdx_ = 0;
  size_t rxReadIdx_ = 0;
  size_t rxQueued_ = 0;
  uint32_t rxFirstQueuedMs_ = 0;
  uint32_t lastRemoteRxMs_ = 0;

  uint32_t txPacketsSent_ = 0;
  uint32_t rxPacketsRecv_ = 0;
};

} // namespace intercom
