#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_camera.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cstdint>

namespace intercom {

/// Captures GC0308 frames and streams chunked QVGA JPEGs on Core 0 over UDP 8082.
class VideoStreamer {
 public:
  struct Stats {
    uint32_t framesSent = 0;
    uint32_t bytesSent = 0;
    uint32_t captureFail = 0;
    uint32_t encodeFail = 0;
  };

  bool start(const IPAddress& peerIp, const camera_config_t& camConfig);
  void stop();
  void setVoiceActive(bool active) { voiceActive_ = active; }
  Stats takeStats();
  bool active() const { return active_; }

 private:
  static void taskEntry(void* arg);
  void taskLoop();
  bool sendChunkedFrame(const uint8_t* jpgBuf, size_t jpgLen, uint16_t frameId);

  WiFiUDP udp_;
  IPAddress peerIp_;
  TaskHandle_t taskHandle_ = nullptr;
  portMUX_TYPE statsMux_ = portMUX_INITIALIZER_UNLOCKED;

  bool active_ = false;
  bool cameraInitialized_ = false;
  volatile bool stopRequested_ = false;
  volatile bool voiceActive_ = false;
  uint16_t nextFrameId_ = 1;
  Stats windowStats_ = {};
};

} // namespace intercom
