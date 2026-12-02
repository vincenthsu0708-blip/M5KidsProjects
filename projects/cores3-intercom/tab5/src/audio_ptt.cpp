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
constexpr uint32_t kTaskStopTimeoutMs = 600;
constexpr uint32_t kAudioTaskStackBytes = 6144;
constexpr UBaseType_t kAudioTaskPriority = 3;
constexpr BaseType_t kAudioTaskCore = 0;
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
  playKind_ = PlayKind::None;
  callStreamActive_ = false;
  publishedState_.store(static_cast<uint8_t>(State::Idle), std::memory_order_release);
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
  if (!ready() || callStreamActive_) {
    return false;
  }

  releaseSpeaker();
  if (!M5.Mic.begin()) {
    state_ = State::Idle;
    playKind_ = PlayKind::None;
    return false;
  }

  recordedSamples_ = 0;
  state_ = State::Recording;
  playKind_ = PlayKind::None;
  return true;
}

bool AudioPtt::recordStep()
{
  if (callStreamActive_ || state_ != State::Recording || buffer_ == nullptr) {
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
  if (callStreamActive_ || state_ != State::Recording) {
    return false;
  }

  releaseMic();

  if (recordedSamples_ < kMinPttSamples) {
    state_ = State::Idle;
    playKind_ = PlayKind::None;
    messageOut = "要按久一點再放開喔！";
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
    playKind_ = PlayKind::None;
    messageOut = "喇叭沒辦法播放喔";
    return false;
  }

  M5.Speaker.setVolume(kSpeakerVolume);
  if (!M5.Speaker.playRaw(buffer_, recordedSamples_, kAudioSampleRateHz, false, 1, kAudioPlayChannel, true)) {
    M5.Speaker.end();
    state_ = State::Idle;
    playKind_ = PlayKind::None;
    messageOut = "喇叭沒辦法播放喔";
    return false;
  }

  state_ = State::Playing;
  playKind_ = PlayKind::PttPlayback;
  messageOut = String("正在播放剛才的聲音 (") + String(durationSec, 1) + "秒)";
  Serial.printf("PTT recorded %u samples (%.2fs), peak=%d\n",
      static_cast<unsigned>(recordedSamples_), durationSec, static_cast<int>(peakAbs));
  return true;
}

bool AudioPtt::playBeep(bool ringChime)
{
  if (callStreamActive_ || !speakerEnabled_ || state_ != State::Idle) {
    return false;
  }

  releaseMic();
  if (!M5.Speaker.begin()) {
    return false;
  }

  M5.Speaker.setVolume(ringChime ? static_cast<uint8_t>(kSpeakerVolume - 20) : kSpeakerVolume);
  const bool okFirst = ringChime
      ? M5.Speaker.tone(784.0f, 110, kAudioPlayChannel, true)
      : M5.Speaker.tone(880.0f, 120, kAudioPlayChannel, true);
  const bool okSecond = ringChime
      ? M5.Speaker.tone(1046.5f, 130, kAudioPlayChannel, false)
      : M5.Speaker.tone(1174.7f, 140, kAudioPlayChannel, false);
  if (!okFirst || !okSecond) {
    M5.Speaker.end();
    return false;
  }

  state_ = State::Playing;
  playKind_ = PlayKind::Beep;
  return true;
}

bool AudioPtt::pollPlaybackFinished(bool& wasPttPlaybackOut)
{
  wasPttPlaybackOut = false;
  if (callStreamActive_ || state_ != State::Playing) {
    return false;
  }
  if (!M5.Speaker.isPlaying()) {
    wasPttPlaybackOut = (playKind_ == PlayKind::PttPlayback);
    M5.Speaker.end();
    state_ = State::Idle;
    playKind_ = PlayKind::None;
    return true;
  }
  return false;
}

void AudioPtt::stopAll()
{
  releaseMic();
  releaseSpeaker();
  state_ = State::Idle;
  playKind_ = PlayKind::None;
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

  portENTER_CRITICAL(&statsMux_);
  ++txPacketsSent_;
  portEXIT_CRITICAL(&statsMux_);
  return true;
}

bool AudioPtt::startCallStream(const IPAddress& peerIp)
{
  stopCallStream();
  stopAll();

  streamPeerIp_ = peerIp;
  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  rxFirstQueuedMs_ = 0;
  lastRemoteRxMs_ = 0;
  txSeq_ = 0;
  portENTER_CRITICAL(&statsMux_);
  txPacketsSent_ = 0;
  rxPacketsRecv_ = 0;
  portEXIT_CRITICAL(&statsMux_);

  if (!udp_.begin(intercom_media::kAudioUdpPort)) {
    Serial.println("[AUD] Failed to bind UDP 8081");
    callStreamActive_ = false;
    return false;
  }

  txRequested_.store(false, std::memory_order_release);
  stopTaskRequested_.store(false, std::memory_order_release);
  publishedState_.store(static_cast<uint8_t>(State::Idle), std::memory_order_release);
  taskRunning_.store(true, std::memory_order_release);

  const BaseType_t created = xTaskCreatePinnedToCore(
      audioTaskEntry,
      "AudCore0",
      kAudioTaskStackBytes,
      this,
      kAudioTaskPriority,
      &taskHandle_,
      kAudioTaskCore);
  if (created != pdPASS) {
    Serial.println("[AUD] Failed to spawn AudCore0 task");
    taskRunning_.store(false, std::memory_order_release);
    udp_.stop();
    taskHandle_ = nullptr;
    callStreamActive_ = false;
    return false;
  }

  callStreamActive_ = true;
  Serial.printf("[AUD] Core 0 UDP 8081 stream ready -> peer %s\n", streamPeerIp_.toString().c_str());
  return true;
}

void AudioPtt::stopCallStream()
{
  txRequested_.store(false, std::memory_order_release);
  stopTaskRequested_.store(true, std::memory_order_release);

  const uint32_t waitStartMs = millis();
  while (taskRunning_.load(std::memory_order_acquire) && (millis() - waitStartMs) < kTaskStopTimeoutMs) {
    M5.delay(5);
  }
  taskHandle_ = nullptr;

  callStreamActive_ = false;
  state_ = State::Idle;
  playKind_ = PlayKind::None;
  publishedState_.store(static_cast<uint8_t>(State::Idle), std::memory_order_release);
  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  streamPeerIp_ = IPAddress(0, 0, 0, 0);
}

void AudioPtt::setStreamTxEnabled(bool enabled)
{
  txRequested_.store(enabled, std::memory_order_release);
}

bool AudioPtt::enterStreamTxInternal(uint32_t nowMs)
{
  if (!ready() || streamPeerIp_ == IPAddress(0, 0, 0, 0)) {
    return false;
  }

  rxWriteIdx_ = 0;
  rxReadIdx_ = 0;
  rxQueued_ = 0;
  playKind_ = PlayKind::None;
  releaseSpeaker();

  if (!M5.Mic.begin()) {
    state_ = State::Idle;
    return false;
  }

  txReadyIdx_ = 0;
  txSubmitIdx_ = 2;
  txStartMsAtomic_.store(nowMs, std::memory_order_release);
  M5.Mic.record(txBuf_[0], intercom_media::kAudioChunkSamples, intercom_media::kAudioSampleRateHz, false);
  M5.Mic.record(txBuf_[1], intercom_media::kAudioChunkSamples, intercom_media::kAudioSampleRateHz, false);
  state_ = State::StreamTx;
  return true;
}

void AudioPtt::exitStreamTxInternal()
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

void AudioPtt::stepCallStreamInternal(uint32_t nowMs)
{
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
    return;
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
    portENTER_CRITICAL(&statsMux_);
    ++rxPacketsRecv_;
    portEXIT_CRITICAL(&statsMux_);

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
    }
  }
}

void AudioPtt::audioTaskEntry(void* arg)
{
  auto* self = static_cast<AudioPtt*>(arg);
  if (self != nullptr) {
    self->audioTaskLoop();
  }
  vTaskDelete(nullptr);
}

void AudioPtt::audioTaskLoop()
{
  bool txActive = false;

  while (!stopTaskRequested_.load(std::memory_order_acquire)) {
    const uint32_t nowMs = millis();
    const bool wantTx = txRequested_.load(std::memory_order_acquire);

    if (wantTx && !txActive) {
      if (enterStreamTxInternal(nowMs)) {
        txActive = true;
      }
    } else if (!wantTx && txActive) {
      exitStreamTxInternal();
      txActive = false;
    }

    stepCallStreamInternal(nowMs);
    publishedState_.store(static_cast<uint8_t>(state_), std::memory_order_release);
    vTaskDelay(pdMS_TO_TICKS(2));
  }

  stopAll();
  udp_.stop();
  publishedState_.store(static_cast<uint8_t>(State::Idle), std::memory_order_release);
  taskRunning_.store(false, std::memory_order_release);
}

float AudioPtt::recordedSeconds() const
{
  return static_cast<float>(recordedSamples_) / static_cast<float>(kAudioSampleRateHz);
}

float AudioPtt::streamTxSeconds(uint32_t nowMs) const
{
  if (state() != State::StreamTx) {
    return 0.0f;
  }
  return static_cast<float>(nowMs - txStartMsAtomic_.load(std::memory_order_acquire)) / 1000.0f;
}

uint32_t AudioPtt::takeTxPacketCount()
{
  portENTER_CRITICAL(&statsMux_);
  const uint32_t count = txPacketsSent_;
  txPacketsSent_ = 0;
  portEXIT_CRITICAL(&statsMux_);
  return count;
}

uint32_t AudioPtt::takeRxPacketCount()
{
  portENTER_CRITICAL(&statsMux_);
  const uint32_t count = rxPacketsRecv_;
  rxPacketsRecv_ = 0;
  portEXIT_CRITICAL(&statsMux_);
  return count;
}

} // namespace intercom
