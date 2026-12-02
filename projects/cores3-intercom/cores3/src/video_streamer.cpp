#include "video_streamer.h"

#include <img_converters.h>
#include <cstdlib>
#include <cstring>
#include "intercom_config.h"
#include "media_proto.h"

namespace intercom {

namespace {

constexpr uint32_t kTaskStopTimeoutMs = 500;
constexpr uint32_t kInterFrameDelayIdleMs = 30;
constexpr uint32_t kInterFrameDelayVoiceMs = 110;
constexpr uint32_t kInterChunkDelayIdleUs = 500;
constexpr uint32_t kInterChunkDelayVoiceUs = 1000;
constexpr uint32_t kVideoTaskStackBytes = 8192;
constexpr UBaseType_t kVideoTaskPriority = 1;
constexpr BaseType_t kVideoTaskCore = 0;

bool isValidJpeg(const uint8_t* buf, size_t len)
{
  return buf != nullptr && len >= 4
      && buf[0] == 0xFF && buf[1] == 0xD8
      && buf[len - 2] == 0xFF && buf[len - 1] == 0xD9;
}

} // namespace

bool VideoStreamer::start(const IPAddress& peerIp, const camera_config_t& camConfig)
{
  stop();
  if (peerIp == IPAddress(0, 0, 0, 0)) {
    return false;
  }

  // Camera I2C init shares M5.In_I2C and must run on Core 1 before spawning Core 0 capture task.
  const esp_err_t err = esp_camera_init(&camConfig);
  if (err != ESP_OK) {
    Serial.printf("[VID] Camera init failed: 0x%x\n", err);
    return false;
  }
  cameraInitialized_ = true;

  if (!udp_.begin(0)) {
    Serial.println("[VID] UDP socket init failed");
    esp_camera_deinit();
    cameraInitialized_ = false;
    return false;
  }

  peerIp_ = peerIp;
  nextFrameId_ = 1;
  stopRequested_ = false;
  voiceActive_ = false;
  portENTER_CRITICAL(&statsMux_);
  windowStats_ = {};
  portEXIT_CRITICAL(&statsMux_);

  const BaseType_t created = xTaskCreatePinnedToCore(
      taskEntry,
      "VidTx",
      kVideoTaskStackBytes,
      this,
      kVideoTaskPriority,
      &taskHandle_,
      kVideoTaskCore);
  if (created != pdPASS) {
    Serial.println("[VID] Task creation failed");
    udp_.stop();
    esp_camera_deinit();
    cameraInitialized_ = false;
    taskHandle_ = nullptr;
    return false;
  }

  active_ = true;
  Serial.printf("[VID] UDP 8082 TX started -> %s\n", peerIp_.toString().c_str());
  return true;
}

void VideoStreamer::stop()
{
  stopRequested_ = true;
  if (taskHandle_ != nullptr) {
    const uint32_t waitStartMs = millis();
    while (taskHandle_ != nullptr && (millis() - waitStartMs) < kTaskStopTimeoutMs) {
      M5.delay(5);
    }
  }

  udp_.stop();
  if (cameraInitialized_) {
    esp_camera_deinit();
    cameraInitialized_ = false;
  }
  active_ = false;
  peerIp_ = IPAddress(0, 0, 0, 0);
}

VideoStreamer::Stats VideoStreamer::takeStats()
{
  Stats copy;
  portENTER_CRITICAL(&statsMux_);
  copy = windowStats_;
  windowStats_ = {};
  portEXIT_CRITICAL(&statsMux_);
  return copy;
}

void VideoStreamer::taskEntry(void* arg)
{
  auto* self = static_cast<VideoStreamer*>(arg);
  if (self != nullptr) {
    self->taskLoop();
  }
  vTaskDelete(nullptr);
}

bool VideoStreamer::sendChunkedFrame(const uint8_t* jpgBuf, size_t jpgLen, uint16_t frameId)
{
  const size_t totalChunks =
      (jpgLen + intercom_media::kVideoChunkPayloadMax - 1) / intercom_media::kVideoChunkPayloadMax;
  if (totalChunks == 0 || totalChunks > intercom_media::kVideoMaxChunks) {
    return false;
  }

  uint8_t pkt[sizeof(intercom_media::VideoChunkHeader) + intercom_media::kVideoChunkPayloadMax];
  for (size_t idx = 0; idx < totalChunks; ++idx) {
    if (stopRequested_) {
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
      delayMicroseconds(voiceActive_ ? kInterChunkDelayVoiceUs : kInterChunkDelayIdleUs);
    }
  }
  return true;
}

void VideoStreamer::taskLoop()
{
  while (!stopRequested_) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (fb == nullptr) {
      portENTER_CRITICAL(&statsMux_);
      ++windowStats_.captureFail;
      portEXIT_CRITICAL(&statsMux_);
      vTaskDelay(pdMS_TO_TICKS(15));
      continue;
    }

    uint8_t* jpgBuf = nullptr;
    size_t jpgLen = 0;
    const bool encoded = frame2jpg(fb, kJpegQuality, &jpgBuf, &jpgLen);
    // Return framebuffer immediately before UDP transmission so capture DMA never stalls.
    esp_camera_fb_return(fb);

    if (encoded && isValidJpeg(jpgBuf, jpgLen) && jpgLen <= intercom_media::kVideoMaxFrameBytes) {
      const uint16_t frameId = nextFrameId_++;
      if (sendChunkedFrame(jpgBuf, jpgLen, frameId)) {
        portENTER_CRITICAL(&statsMux_);
        ++windowStats_.framesSent;
        windowStats_.bytesSent += static_cast<uint32_t>(jpgLen);
        portEXIT_CRITICAL(&statsMux_);
      }
    } else {
      portENTER_CRITICAL(&statsMux_);
      ++windowStats_.encodeFail;
      portEXIT_CRITICAL(&statsMux_);
    }

    if (jpgBuf != nullptr) {
      std::free(jpgBuf);
    }

    vTaskDelay(pdMS_TO_TICKS(voiceActive_ ? kInterFrameDelayVoiceMs : kInterFrameDelayIdleMs));
  }

  taskHandle_ = nullptr;
}

} // namespace intercom
