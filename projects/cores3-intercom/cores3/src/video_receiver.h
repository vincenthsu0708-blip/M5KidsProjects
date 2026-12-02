#pragma once

#include <Arduino.h>
#include <WiFiUdp.h>
#include <cstddef>
#include <cstdint>

namespace intercom {

/// Reassembles chunked 320x176 JPEG frames arriving on UDP 8082 for CoreS3 display.
class VideoReceiver {
 public:
  bool init();
  bool start();
  void stop();
  bool pollFrame(const uint8_t*& outJpg, size_t& outLen, uint32_t nowMs);

  bool active() const { return active_; }
  bool hasFrame() const { return totalFramesOk_ > 0; }
  float lastFps() const { return lastFps_; }
  float lastFrameKb() const { return lastFrameKb_; }
  uint32_t lastFrameRxMs() const { return lastFrameRxMs_; }
  uint32_t takeDroppedCount();

 private:
  void resetAssembly();
  void updateFpsWindow(uint32_t nowMs);

  WiFiUDP udp_;
  uint8_t* frameBuf_ = nullptr;
  bool active_ = false;

  bool assembling_ = false;
  bool hasLastCompleted_ = false;
  uint16_t curFrameId_ = 0;
  uint16_t lastCompletedId_ = 0;
  uint8_t curTotalChunks_ = 0;
  uint32_t curFrameBytes_ = 0;
  uint32_t chunkMask_ = 0;
  uint32_t frameStartMs_ = 0;

  uint32_t windowStartMs_ = 0;
  uint32_t framesInWindow_ = 0;
  uint32_t totalFramesOk_ = 0;
  uint32_t droppedFrames_ = 0;
  uint32_t lastFrameRxMs_ = 0;
  float lastFps_ = 0.0f;
  float lastFrameKb_ = 0.0f;
};

} // namespace intercom
