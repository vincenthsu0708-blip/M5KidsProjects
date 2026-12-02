#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "tab5_camera.h"

namespace intercom {

/// Streams Tab5 SC202CS 320x176 HW JPEGs on Core 0 (below AudCore0 priority) over UDP 8082.
class Tab5VideoStreamer {
 public:
  struct Stats {
    uint32_t framesSent = 0;
    uint32_t bytesSent = 0;
    uint32_t captureFail = 0;
    uint32_t encodeFail = 0;
  };

  bool start(const IPAddress& peerIp, Tab5Camera& camera);
  void stop();
  void setVoiceActive(bool active) { voiceActive_.store(active, std::memory_order_relaxed); }
  void servicePendingI2c();
  bool takePipFrame(uint16_t* dstRgb565, size_t maxPixels);
  Stats takeStats();
  bool active() const { return active_; }

 private:
  static void taskEntry(void* arg);
  void taskLoop();
  bool sendChunkedFrame(const uint8_t* jpgBuf, size_t jpgLen, uint16_t frameId);

  WiFiUDP udp_;
  IPAddress peerIp_;
  Tab5Camera* camera_ = nullptr;
  TaskHandle_t taskHandle_ = nullptr;
  SemaphoreHandle_t pipMutex_ = nullptr;
  portMUX_TYPE statsMux_ = portMUX_INITIALIZER_UNLOCKED;

  uint16_t* pipBuf_ = nullptr;
  uint16_t* pipWorkBuf_ = nullptr;
  bool pipFresh_ = false;

  bool active_ = false;
  std::atomic<bool> taskRunning_{false};
  std::atomic<bool> stopRequested_{false};
  std::atomic<bool> voiceActive_{false};
  uint16_t nextFrameId_ = 1;
  Stats windowStats_ = {};
};

} // namespace intercom
