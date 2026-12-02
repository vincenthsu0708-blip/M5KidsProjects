#include "video_receiver.h"

#include <esp_heap_caps.h>
#include <cstring>
#include "media_proto.h"

namespace intercom {

namespace {

constexpr uint32_t kAssemblyStaleMs = 300;
constexpr uint32_t kCompletedGraceMs = 500;
constexpr uint8_t kMaxPacketsPerPoll = 16;

bool isValidJpeg(const uint8_t* buf, size_t len)
{
  return buf != nullptr && len >= 4
      && buf[0] == 0xff && buf[1] == 0xd8
      && buf[len - 2] == 0xff && buf[len - 1] == 0xd9;
}

} // namespace

bool VideoReceiver::init()
{
  if (frameBuf_ == nullptr) {
    frameBuf_ = static_cast<uint8_t*>(
        heap_caps_malloc(intercom_media::kVideoMaxFrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (frameBuf_ == nullptr) {
      frameBuf_ = static_cast<uint8_t*>(
          heap_caps_malloc(intercom_media::kVideoMaxFrameBytes, MALLOC_CAP_8BIT));
    }
  }
  return frameBuf_ != nullptr;
}

void VideoReceiver::resetAssembly()
{
  assembling_ = false;
  curFrameId_ = 0;
  curTotalChunks_ = 0;
  curFrameBytes_ = 0;
  chunkMask_ = 0;
  frameStartMs_ = 0;
}

bool VideoReceiver::start()
{
  if (frameBuf_ == nullptr && !init()) {
    return false;
  }

  udp_.stop();
  resetAssembly();
  hasLastCompleted_ = false;
  lastCompletedId_ = 0;
  windowStartMs_ = millis();
  framesInWindow_ = 0;
  totalFramesOk_ = 0;
  droppedFrames_ = 0;
  lastFrameRxMs_ = 0;
  lastFps_ = 0.0f;
  lastFrameKb_ = 0.0f;

  if (!udp_.begin(intercom_media::kVideoUdpPort)) {
    Serial.println("[VIDRX] Failed to bind UDP 8082");
    active_ = false;
    return false;
  }

  active_ = true;
  Serial.println("[VIDRX] UDP 8082 RX listening");
  return true;
}

void VideoReceiver::stop()
{
  if (active_) {
    udp_.stop();
    active_ = false;
  }
  resetAssembly();
}

void VideoReceiver::updateFpsWindow(uint32_t nowMs)
{
  const uint32_t elapsedMs = nowMs - windowStartMs_;
  if (elapsedMs >= 1000) {
    lastFps_ = (static_cast<float>(framesInWindow_) * 1000.0f) / static_cast<float>(elapsedMs);
    framesInWindow_ = 0;
    windowStartMs_ = nowMs;
  }
}

bool VideoReceiver::pollFrame(const uint8_t*& outJpg, size_t& outLen, uint32_t nowMs)
{
  outJpg = nullptr;
  outLen = 0;
  if (!active_ || frameBuf_ == nullptr) {
    return false;
  }

  updateFpsWindow(nowMs);
  if (assembling_ && (nowMs - frameStartMs_ >= kAssemblyStaleMs)) {
    ++droppedFrames_;
    resetAssembly();
  }

  constexpr size_t kMaxChunkPkt =
      sizeof(intercom_media::VideoChunkHeader) + intercom_media::kVideoChunkPayloadMax;
  uint8_t pkt[kMaxChunkPkt];

  uint8_t handled = 0;
  int pktLen = 0;
  while (handled < kMaxPacketsPerPoll && (pktLen = udp_.parsePacket()) > 0) {
    ++handled;
    if (pktLen < static_cast<int>(sizeof(intercom_media::VideoChunkHeader))
        || pktLen > static_cast<int>(kMaxChunkPkt)) {
      udp_.clear();
      continue;
    }

    const int readLen = udp_.read(pkt, static_cast<size_t>(pktLen));
    if (readLen < static_cast<int>(sizeof(intercom_media::VideoChunkHeader))) {
      continue;
    }

    intercom_media::VideoChunkHeader hdr = {};
    std::memcpy(&hdr, pkt, sizeof(hdr));
    if (hdr.magic != intercom_media::kVideoMagic
        || hdr.totalChunks == 0
        || hdr.totalChunks > intercom_media::kVideoMaxChunks
        || hdr.chunkIdx >= hdr.totalChunks
        || hdr.frameBytes < 4
        || hdr.frameBytes > intercom_media::kVideoMaxFrameBytes
        || hdr.chunkBytes == 0
        || hdr.chunkBytes > intercom_media::kVideoChunkPayloadMax
        || static_cast<size_t>(readLen) != sizeof(hdr) + hdr.chunkBytes) {
      continue;
    }

    const size_t offset = static_cast<size_t>(hdr.chunkIdx) * intercom_media::kVideoChunkPayloadMax;
    if (offset + hdr.chunkBytes > hdr.frameBytes) {
      continue;
    }

    if (assembling_) {
      const int16_t delta = static_cast<int16_t>(hdr.frameId - curFrameId_);
      if (delta < 0) {
        continue;
      }
      if (delta > 0) {
        ++droppedFrames_;
        resetAssembly();
      }
    } else if (hasLastCompleted_) {
      const int16_t delta = static_cast<int16_t>(hdr.frameId - lastCompletedId_);
      if (delta <= 0 && (nowMs - lastFrameRxMs_) < kCompletedGraceMs) {
        continue;
      }
    }

    if (!assembling_) {
      assembling_ = true;
      curFrameId_ = hdr.frameId;
      curTotalChunks_ = hdr.totalChunks;
      curFrameBytes_ = hdr.frameBytes;
      chunkMask_ = 0;
      frameStartMs_ = nowMs;
    } else if (hdr.totalChunks != curTotalChunks_ || hdr.frameBytes != curFrameBytes_) {
      ++droppedFrames_;
      resetAssembly();
      continue;
    }

    std::memcpy(frameBuf_ + offset, pkt + sizeof(hdr), hdr.chunkBytes);
    chunkMask_ |= (1u << hdr.chunkIdx);

    const uint32_t targetMask =
        (curTotalChunks_ == 32) ? 0xFFFFFFFFu : ((1u << curTotalChunks_) - 1u);
    if (chunkMask_ == targetMask) {
      const size_t completedBytes = curFrameBytes_;
      const uint16_t completedId = curFrameId_;
      resetAssembly();
      if (isValidJpeg(frameBuf_, completedBytes)) {
        hasLastCompleted_ = true;
        lastCompletedId_ = completedId;
        lastFrameRxMs_ = nowMs;
        lastFrameKb_ = static_cast<float>(completedBytes) / 1024.0f;
        ++framesInWindow_;
        ++totalFramesOk_;
        outJpg = frameBuf_;
        outLen = completedBytes;
        updateFpsWindow(nowMs);
        return true;
      }
      ++droppedFrames_;
    }
  }

  return false;
}

uint32_t VideoReceiver::takeDroppedCount()
{
  const uint32_t dropped = droppedFrames_;
  droppedFrames_ = 0;
  return dropped;
}

} // namespace intercom
