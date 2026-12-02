#include "tab5_video_streamer.h"

#include <esp_heap_caps.h>
#include <cstring>
#include "media_proto.h"

namespace intercom {

namespace {

constexpr uint32_t kTaskStopTimeoutMs = 900;
constexpr uint32_t kInterFrameIdleMs = 120;
constexpr uint32_t kInterFrameVoiceMs = 320;
constexpr uint32_t kSleepSliceMs = 20;
constexpr uint32_t kInterChunkIdleUs = 500;
constexpr uint32_t kInterChunkVoiceUs = 1200;
constexpr uint32_t kTaskStackBytes = 8192;
constexpr UBaseType_t kTaskPriority = 1;
constexpr BaseType_t kTaskCore = 0;

} // namespace

bool Tab5VideoStreamer::start(const IPAddress& peerIp, Tab5Camera& camera)
{
  stop();
  if (peerIp == IPAddress(0, 0, 0, 0)) {
    return false;
  }

  // Sensor I2C & LDO/CSI setup runs on Core 1 before spawning the Core 0 streaming task.
  if (!camera.start(false)) {
    Serial.println("[VIDTX] Tab5 camera start failed");
    return false;
  }

  const size_t pipBytes = static_cast<size_t>(kCamPipWidth) * kCamPipHeight * sizeof(uint16_t);
  pipBuf_ = static_cast<uint16_t*>(heap_caps_malloc(pipBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  pipWorkBuf_ = static_cast<uint16_t*>(heap_caps_malloc(pipBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  pipMutex_ = xSemaphoreCreateMutex();
  if (pipBuf_ == nullptr || pipWorkBuf_ == nullptr || pipMutex_ == nullptr) {
    Serial.println("[VIDTX] PSRAM PiP or mutex alloc failed");
    if (pipBuf_ != nullptr) {
      heap_caps_free(pipBuf_);
      pipBuf_ = nullptr;
    }
    if (pipWorkBuf_ != nullptr) {
      heap_caps_free(pipWorkBuf_);
      pipWorkBuf_ = nullptr;
    }
    if (pipMutex_ != nullptr) {
      vSemaphoreDelete(pipMutex_);
      pipMutex_ = nullptr;
    }
    camera.stop();
    return false;
  }

  std::memset(pipBuf_, 0, pipBytes);
  std::memset(pipWorkBuf_, 0, pipBytes);

  if (!udp_.begin(0)) {
    Serial.println("[VIDTX] UDP socket init failed");
    heap_caps_free(pipBuf_);
    heap_caps_free(pipWorkBuf_);
    pipBuf_ = nullptr;
    pipWorkBuf_ = nullptr;
    vSemaphoreDelete(pipMutex_);
    pipMutex_ = nullptr;
    camera.stop();
    return false;
  }

  camera_ = &camera;
  peerIp_ = peerIp;
  nextFrameId_ = 1;
  pipFresh_ = false;
  stopRequested_.store(false, std::memory_order_release);
  voiceActive_.store(false, std::memory_order_release);
  portENTER_CRITICAL(&statsMux_);
  windowStats_ = {};
  portEXIT_CRITICAL(&statsMux_);
  taskRunning_.store(true, std::memory_order_release);

  const BaseType_t created = xTaskCreatePinnedToCore(
      taskEntry,
      "Tab5VidTx",
      kTaskStackBytes,
      this,
      kTaskPriority,
      &taskHandle_,
      kTaskCore);
  if (created != pdPASS) {
    Serial.println("[VIDTX] Failed to spawn Tab5VidTx task");
    taskRunning_.store(false, std::memory_order_release);
    taskHandle_ = nullptr;
    udp_.stop();
    heap_caps_free(pipBuf_);
    heap_caps_free(pipWorkBuf_);
    pipBuf_ = nullptr;
    pipWorkBuf_ = nullptr;
    vSemaphoreDelete(pipMutex_);
    pipMutex_ = nullptr;
    camera.stop();
    camera_ = nullptr;
    peerIp_ = IPAddress(0, 0, 0, 0);
    return false;
  }

  active_ = true;
  Serial.printf("[VIDTX] Core 0 UDP 8082 TX started -> %s\n", peerIp_.toString().c_str());
  return true;
}

void Tab5VideoStreamer::stop()
{
  stopRequested_.store(true, std::memory_order_release);
  const uint32_t waitStartMs = millis();
  while (taskRunning_.load(std::memory_order_acquire) && (millis() - waitStartMs) < kTaskStopTimeoutMs) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  taskHandle_ = nullptr;

  if (active_) {
    udp_.stop();
    active_ = false;
  }
  if (camera_ != nullptr) {
    camera_->stop();
    camera_ = nullptr;
  }
  if (pipBuf_ != nullptr) {
    heap_caps_free(pipBuf_);
    pipBuf_ = nullptr;
  }
  if (pipWorkBuf_ != nullptr) {
    heap_caps_free(pipWorkBuf_);
    pipWorkBuf_ = nullptr;
  }
  if (pipMutex_ != nullptr) {
    vSemaphoreDelete(pipMutex_);
    pipMutex_ = nullptr;
  }
  pipFresh_ = false;
  peerIp_ = IPAddress(0, 0, 0, 0);
}

void Tab5VideoStreamer::servicePendingI2c()
{
  if (active_ && camera_ != nullptr) {
    camera_->servicePendingI2c();
  }
}

bool Tab5VideoStreamer::takePipFrame(uint16_t* dstRgb565, size_t maxPixels)
{
  constexpr size_t kPipPixels = static_cast<size_t>(kCamPipWidth) * kCamPipHeight;
  if (!active_ || dstRgb565 == nullptr || maxPixels < kPipPixels
      || pipBuf_ == nullptr || pipMutex_ == nullptr) {
    return false;
  }
  if (xSemaphoreTake(pipMutex_, pdMS_TO_TICKS(4)) != pdTRUE) {
    return false;
  }
  const bool fresh = pipFresh_;
  if (fresh) {
    std::memcpy(dstRgb565, pipBuf_, kPipPixels * sizeof(uint16_t));
    pipFresh_ = false;
  }
  xSemaphoreGive(pipMutex_);
  return fresh;
}

Tab5VideoStreamer::Stats Tab5VideoStreamer::takeStats()
{
  Stats copy;
  portENTER_CRITICAL(&statsMux_);
  copy = windowStats_;
  windowStats_ = {};
  portEXIT_CRITICAL(&statsMux_);
  return copy;
}

void Tab5VideoStreamer::taskEntry(void* arg)
{
  auto* self = static_cast<Tab5VideoStreamer*>(arg);
  if (self != nullptr) {
    self->taskLoop();
  }
  vTaskDelete(nullptr);
}

bool Tab5VideoStreamer::sendChunkedFrame(const uint8_t* jpgBuf, size_t jpgLen, uint16_t frameId)
{
  const size_t totalChunks =
      (jpgLen + intercom_media::kVideoChunkPayloadMax - 1) / intercom_media::kVideoChunkPayloadMax;
  if (totalChunks == 0 || totalChunks > intercom_media::kVideoMaxChunks) {
    return false;
  }

  uint8_t pkt[sizeof(intercom_media::VideoChunkHeader) + intercom_media::kVideoChunkPayloadMax];
  for (size_t idx = 0; idx < totalChunks; ++idx) {
    if (stopRequested_.load(std::memory_order_acquire)) {
      return false;
    }

    const size_t offset = idx * intercom_media::kVideoChunkPayloadMax;
    const size_t remaining = jpgLen - offset;
    const size_t chunkBytes =
        remaining > intercom_media::kVideoChunkPayloadMax
            ? intercom_media::kVideoChunkPayloadMax
            : remaining;

    intercom_media::VideoChunkHeader hdr = {};
    hdr.magic = intercom_media::kVideoMagic;
    hdr.frameId = frameId;
    hdr.chunkIdx = static_cast<uint8_t>(idx);
    hdr.totalChunks = static_cast<uint8_t>(totalChunks);
    hdr.chunkBytes = static_cast<uint16_t>(chunkBytes);
    hdr.frameBytes = static_cast<uint32_t>(jpgLen);

    std::memcpy(pkt, &hdr, sizeof(hdr));
    std::memcpy(pkt + sizeof(hdr), jpgBuf + offset, chunkBytes);

    if (udp_.beginPacket(peerIp_, intercom_media::kVideoUdpPort) != 1) {
      return false;
    }
    udp_.write(pkt, sizeof(hdr) + chunkBytes);
    if (udp_.endPacket() != 1) {
      return false;
    }

    if (idx + 1 < totalChunks) {
      delayMicroseconds(voiceActive_.load(std::memory_order_relaxed)
          ? kInterChunkVoiceUs
          : kInterChunkIdleUs);
    }
  }
  return true;
}

void Tab5VideoStreamer::taskLoop()
{
  constexpr size_t kPipBytes = static_cast<size_t>(kCamPipWidth) * kCamPipHeight * sizeof(uint16_t);

  while (!stopRequested_.load(std::memory_order_acquire)) {
    const uint8_t* jpgBuf = nullptr;
    size_t jpgLen = 0;
    uint32_t encodeUs = 0;
    const bool ok = (camera_ != nullptr)
        && camera_->captureStreamJpeg(jpgBuf, jpgLen, pipWorkBuf_, encodeUs);

    if (ok && jpgBuf != nullptr && jpgLen > 0) {
      if (pipMutex_ != nullptr && xSemaphoreTake(pipMutex_, pdMS_TO_TICKS(5)) == pdTRUE) {
        std::memcpy(pipBuf_, pipWorkBuf_, kPipBytes);
        pipFresh_ = true;
        xSemaphoreGive(pipMutex_);
      }

      const uint16_t frameId = nextFrameId_++;
      if (sendChunkedFrame(jpgBuf, jpgLen, frameId)) {
        portENTER_CRITICAL(&statsMux_);
        ++windowStats_.framesSent;
        windowStats_.bytesSent += static_cast<uint32_t>(jpgLen);
        portEXIT_CRITICAL(&statsMux_);
      }
    } else {
      portENTER_CRITICAL(&statsMux_);
      if (encodeUs == 0) {
        ++windowStats_.captureFail;
      } else {
        ++windowStats_.encodeFail;
      }
      portEXIT_CRITICAL(&statsMux_);
      if (encodeUs == 0) {
        vTaskDelay(pdMS_TO_TICKS(30));
        continue;
      }
    }

    const uint32_t targetDelayMs = voiceActive_.load(std::memory_order_relaxed)
        ? kInterFrameVoiceMs
        : kInterFrameIdleMs;
    for (uint32_t waited = 0; waited < targetDelayMs; waited += kSleepSliceMs) {
      if (stopRequested_.load(std::memory_order_acquire)) {
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(kSleepSliceMs));
    }
  }

  taskHandle_ = nullptr;
  taskRunning_.store(false, std::memory_order_release);
}

} // namespace intercom
