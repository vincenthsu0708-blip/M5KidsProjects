#include "audio_ptt.h"

#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <cstring>
#include "intercom_config.h"

namespace intercom {

namespace {

constexpr uint32_t kDrainTimeoutMs = 300;
constexpr uint32_t kI2sSwitchDelayMs = 10;
constexpr uint32_t kJitterMaxWaitMs = 70;
constexpr uint32_t kRemoteSilenceReleaseMs = 450;
constexpr uint8_t kAudioPlayChannel = 0;

int16_t computePeakAbs(const int16_t* samples, size_t count)
{
  int32_t peak = 0;
  for (size_t i = 0; i < count; ++i) {
    const int32_t val = static_cast<int32_t>(samples[i]);
    const int32_t mag = val < 0 ? -val : val;
    if (mag > peak) {
      peak = mag;
    }
  }
  return static_cast<int16_t>(peak > 32767 ? 32767 : peak);
}

} // namespace

bool AudioPtt::init(bool micEnabled, bool speakerEnabled)
{
  micEnabled_ = micEnabled;
  speakerEnabled_ = speakerEnabled;

  if (buffer_ == nullptr) {
    const size_t bytes = kMaxPttSamples * sizeof(int16_t);
    buffer_ = static_cast<int16_t*>(
        heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buffer_ == nullptr) {
      buffer_ = static_cast<int16_t*>(
          heap_caps_malloc(bytes, MALLOC_CAP_8BIT));
    }
    if (buffer_ != nullptr) {
      std::memset(buffer_, 0, bytes);
    }
  }

  M5.Mic.end();
  M5.Speaker.end();

  auto micCfg = M5.Mic.config();
  micCfg.magnification = kMicMagnification;
  micCfg.noise_filter_level = kMicNoiseFilterLevel;
  micCfg.task_priority = kAudioDmaTaskPriority;
  M5.Mic.config(micCfg);

  auto spkCfg = M5.Speaker.config();
  spkCfg.task_priority = kAudioDmaTaskPriority;
  spkCfg.dma_buf_count = 8;
  M5.Speaker.config(spkCfg);
  M5.Speaker.setVolume(kSpeakerVolume);

  state_ = State::Idle;
  callStreamActive_ = false;
  return ready();
}

void AudioPtt::releaseSpeaker()
{
  if (M5.Speaker.isRunning()) {
    M5.Speaker.stop();
    const uint32_t startMs = millis();
    while (M5.Speaker.isPlaying() && (millis() - startMs) < kDrainTimeoutMs) {
      M5.delay(1);
    }
    M5.Speaker.end();
    M5.delay(kI2sSwitchDelayMs);
  }
}

void AudioPtt::releaseMic()
{
  if (M5.Mic.isRunning()) {
    const uint32_t startMs = millis();
    while (M5.Mic.isRecording() && (millis() - startMs) < kDrainTimeoutMs) {
      M5.delay(1);
    }
    M5.Mic.end();
    M5.delay(kI2sSwitchDelayMs);
  }
}

bool AudioPtt::startRecording()
{
  if (!ready()) {
    return false;
  }

  releaseSpeaker();
  if (!M5.Mic.begin()) {
    state_ = State::Idle;
    return false;
  }

  recordedSamples_ = 0;
  state_ = State::Recording;
  return true;
}

bool AudioPtt::recordStep()
{
  if (state_ != State::Recording || buffer_ == nullptr) {
    return false;
  }

  const size_t remaining = kMaxPttSamples - recordedSamples_;
  const size_t toRecord = std::min(kAudioChunkSamples, remaining);
  if (toRecord == 0) {
    return false;
  }

  if (M5.Mic.record(buffer_ + recordedSamples_, toRecord, kAudioSampleRateHz, false)) {
    recordedSamples_ += toRecord;
  }
  return recordedSamples_ < kMaxPttSamples;
}

bool AudioPtt::finishRecordingAndPlay(String& messageOut)
{
  if (state_ != State::Recording) {
    return false;
  }

  releaseMic();

  if (recordedSamples_ < kMinPttSamples) {
    state_ = State::Idle;
    messageOut = "要按久一點再放開喔";
    return false;
  }

  const int16_t peakAbs = computePeakAbs(buffer_, recordedSamples_);
  const float durationSec = static_cast<float>(recordedSamples_) / static_cast<float>(kAudioSampleRateHz);
  lastSummary_.samples = recordedSamples_;
  lastSummary_.durationSec = durationSec;
  lastSummary_.peakAbs = peakAbs;
  lastSummary_.valid = true;

  if (!M5.Speaker.begin()) {
    state_ = State::Idle;
    messageOut = "喇叭沒辦法播放喔";
    return false;
  }

  M5.Speaker.setVolume(kSpeakerVolume);
  if (!M5.Speaker.playRaw(buffer_, recordedSamples_, kAudioSampleRateHz, false, 1, kAudioPlayChannel, true)) {
    M5.Speaker.end();
    state_ = State::Idle;
    messageOut = "喇叭沒辦法播放喔";
    return false;
  }

  state_ = State::Playing;
  messageOut = String("播放 ") + String(durationSec, 1) + "秒 音量:" + String(peakAbs);
  Serial.printf("PTT recorded %u samples (%.2fs), peak=%d\n",
      static_cast<unsigned>(recordedSamples_), durationSec, static_cast<int>(peakAbs));
  return true;
}

bool AudioPtt::pollPlaybackFinished()
{
  if (state_ != State::Playing) {
    return false;
  }
  if (!M5.Speaker.isPlaying()) {
    M5.Speaker.end();
    state_ = State::Idle;
    return true;
  }
  return false;
}

void AudioPtt::stopAll()
{
  releaseMic();
  releaseSpeaker();
  state_ = State::Idle;
}

void AudioPtt::drainUdpRx()
{
  while (udp_.parsePacket() > 0) {
    udp_.clear();
  }
}

bool AudioPtt::sendAudioPacket(const int16_t* samples, size_t sampleCount)
{
  if (streamPeerIp_ == IPAddress(0, 0, 0, 0) || sampleCount == 0
      || sampleCount > intercom_media::kAudioChunkSamples) {
    return false;
  }

  uint8_t pkt[sizeof(intercom_media::AudioPacketHeader) + intercom_media::kAudioPayloadMaxBytes];
  intercom_media::AudioPacketHeader hdr = {};
  hdr.magic = intercom_media::kAudioMagic;
  hdr.seq = txSeq_++;
  hdr.sampleRate = static_cast<uint16_t>(intercom_media::kAudioSampleRateHz);
  hdr.sampleCount = static_cast<uint16_t>(sampleCount);
  hdr.timestampMs = millis();

  const size_t payloadBytes = sampleCount * sizeof(int16_t);
  std::memcpy(pkt, &hdr, sizeof(hdr));
  std::memcpy(pkt + sizeof(hdr), samples, payloadBytes);

  if (udp_.beginPacket(streamPeerIp_, intercom_media::kAudioUdpPort) != 1) {
    return false;
  }
  udp_.write(pkt, sizeof(hdr) + payloadBytes);
  if (udp_.endPacket() != 1) {
    return false;
  }
  ++txPacketsSent_;
  return true;
}

bool AudioPtt::startCallStream(const IPAddress& peerIp)
{
  stopAll();
  udp_.stop();

  streamPeerIp_ = peerIp;
  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  rxFirstQueuedMs_ = 0;
  lastRemoteRxMs_ = 0;
  txSeq_ = 0;
  txPacketsSent_ = 0;
  rxPacketsRecv_ = 0;

  if (!udp_.begin(intercom_media::kAudioUdpPort)) {
    Serial.println("[AUD] Failed to bind UDP 8081");
    callStreamActive_ = false;
    return false;
  }

  callStreamActive_ = true;
  Serial.printf("[AUD] UDP 8081 stream ready -> peer %s\n", streamPeerIp_.toString().c_str());
  return true;
}

void AudioPtt::stopCallStream()
{
  stopAll();
  if (callStreamActive_) {
    udp_.stop();
    callStreamActive_ = false;
  }
  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  streamPeerIp_ = IPAddress(0, 0, 0, 0);
}

bool AudioPtt::startStreamTx()
{
  if (!callStreamActive_ || !ready() || streamPeerIp_ == IPAddress(0, 0, 0, 0)) {
    return false;
  }

  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  releaseSpeaker();

  if (!M5.Mic.begin()) {
    state_ = State::Idle;
    return false;
  }

  txReadyIdx_ = 0;
  txSubmitIdx_ = 2;
  txStartMs_ = millis();
  M5.Mic.record(txBuf_[0], intercom_media::kAudioChunkSamples, intercom_media::kAudioSampleRateHz, false);
  M5.Mic.record(txBuf_[1], intercom_media::kAudioChunkSamples, intercom_media::kAudioSampleRateHz, false);
  state_ = State::StreamTx;
  return true;
}

void AudioPtt::stopStreamTx()
{
  if (state_ != State::StreamTx) {
    return;
  }
  releaseMic();
  drainUdpRx();
  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  state_ = State::Idle;
}

bool AudioPtt::updateCallStream(uint32_t nowMs, bool& speakerReleasedOut)
{
  speakerReleasedOut = false;
  if (!callStreamActive_) {
    return false;
  }

  if (state_ == State::StreamTx) {
    drainUdpRx();
    uint8_t guard = 0;
    while (M5.Mic.isRecording() < 2 && guard < 2) {
      sendAudioPacket(txBuf_[txReadyIdx_], intercom_media::kAudioChunkSamples);
      if (!M5.Mic.record(
              txBuf_[txSubmitIdx_],
              intercom_media::kAudioChunkSamples,
              intercom_media::kAudioSampleRateHz,
              false)) {
        break;
      }
      txReadyIdx_ = static_cast<uint8_t>((txReadyIdx_ + 1) % kTxBufCount);
      txSubmitIdx_ = static_cast<uint8_t>((txSubmitIdx_ + 1) % kTxBufCount);
      ++guard;
    }
    return true;
  }

  uint8_t rxHandled = 0;
  int pktLen = 0;
  while (rxHandled < 8 && (pktLen = udp_.parsePacket()) > 0) {
    ++rxHandled;
    constexpr size_t kMaxPktBytes =
        sizeof(intercom_media::AudioPacketHeader) + intercom_media::kAudioPayloadMaxBytes;
    if (pktLen < static_cast<int>(sizeof(intercom_media::AudioPacketHeader))
        || pktLen > static_cast<int>(kMaxPktBytes)) {
      udp_.clear();
      continue;
    }

    uint8_t pktBuf[kMaxPktBytes];
    const int readLen = udp_.read(pktBuf, static_cast<size_t>(pktLen));
    if (readLen < static_cast<int>(sizeof(intercom_media::AudioPacketHeader))) {
      continue;
    }

    intercom_media::AudioPacketHeader hdr = {};
    std::memcpy(&hdr, pktBuf, sizeof(hdr));
    const size_t expectedLen =
        sizeof(hdr) + static_cast<size_t>(hdr.sampleCount) * sizeof(int16_t);
    if (hdr.magic != intercom_media::kAudioMagic
        || hdr.sampleCount == 0
        || hdr.sampleCount > intercom_media::kAudioChunkSamples
        || static_cast<size_t>(readLen) != expectedLen) {
      continue;
    }

    lastRemoteRxMs_ = nowMs;
    ++rxPacketsRecv_;

    if (rxQueued_ >= kRxMaxQueue) {
      // Tail-drop overflow so rxWriteIdx_ never catches active DMA slots (R-2, R-1).
      continue;
    }

    std::memcpy(
        rxSlots_[rxWriteIdx_],
        pktBuf + sizeof(hdr),
        static_cast<size_t>(hdr.sampleCount) * sizeof(int16_t));
    rxLens_[rxWriteIdx_] = hdr.sampleCount;
    rxWriteIdx_ = (rxWriteIdx_ + 1) % kRxRingSlots;
    if (rxQueued_ == 0) {
      rxFirstQueuedMs_ = nowMs;
    }
    ++rxQueued_;
  }

  if (state_ == State::Playing || state_ == State::Recording) {
    return true;
  }

  const bool shouldStartPlayback =
      (rxQueued_ >= 2) || (rxQueued_ >= 1 && (nowMs - rxFirstQueuedMs_) >= kJitterMaxWaitMs);

  if (state_ != State::StreamRx && shouldStartPlayback && speakerEnabled_) {
    releaseMic();
    if (M5.Speaker.begin()) {
      M5.Speaker.setVolume(kSpeakerVolume);
      state_ = State::StreamRx;
    }
  }

  if (state_ == State::StreamRx) {
    while (rxQueued_ > 0 && M5.Speaker.isPlaying(kAudioPlayChannel) < 2) {
      if (!M5.Speaker.playRaw(
              rxSlots_[rxReadIdx_],
              rxLens_[rxReadIdx_],
              intercom_media::kAudioSampleRateHz,
              false,
              1,
              kAudioPlayChannel,
              false)) {
        break;
      }
      rxReadIdx_ = (rxReadIdx_ + 1) % kRxRingSlots;
      --rxQueued_;
    }

    if (rxQueued_ == 0
        && !M5.Speaker.isPlaying()
        && (nowMs - lastRemoteRxMs_ >= kRemoteSilenceReleaseMs)) {
      M5.Speaker.end();
      state_ = State::Idle;
      speakerReleasedOut = true;
    }
  }

  return true;
}

float AudioPtt::recordedSeconds() const
{
  return static_cast<float>(recordedSamples_) / static_cast<float>(kAudioSampleRateHz);
}

float AudioPtt::streamTxSeconds(uint32_t nowMs) const
{
  if (state_ != State::StreamTx) {
    return 0.0f;
  }
  return static_cast<float>(nowMs - txStartMs_) / 1000.0f;
}

uint32_t AudioPtt::takeTxPacketCount()
{
  const uint32_t count = txPacketsSent_;
  txPacketsSent_ = 0;
  return count;
}

uint32_t AudioPtt::takeRxPacketCount()
{
  const uint32_t count = rxPacketsRecv_;
  rxPacketsRecv_ = 0;
  return count;
}

} // namespace intercom
