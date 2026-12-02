#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace intercom {

constexpr uint32_t kCamSrcWidth = 1280;
constexpr uint32_t kCamSrcHeight = 720;
constexpr uint32_t kCamPreviewWidth = 640;
constexpr uint32_t kCamPreviewHeight = 360;
constexpr uint32_t kCamJpgCropWidth = 1280;
constexpr uint32_t kCamJpgCropHeight = 704;
constexpr uint32_t kCamJpgWidth = 320;
constexpr uint32_t kCamJpgHeight = 176;
constexpr uint32_t kCamPipWidth = 160;
constexpr uint32_t kCamPipHeight = 88;

struct Tab5CameraDiagnostics {
  bool ldoOk = false;
  bool xclkOk = false;
  bool resetOk = false;
  bool i2cOk = false;
  bool sensorInitOk = false;
  bool csiOk = false;
  bool ispOk = false;
  bool ppaOk = false;
  bool jpegOk = false;

  uint16_t chipId = 0;
  uint32_t xclkActualHz = 0;
  uint32_t frameCount = 0;
  uint32_t timeoutCount = 0;
  float fps = 0.0f;

  uint32_t lastJpgBytes = 0;
  float lastJpgMs = 0.0f;
  bool lastJpgOk = false;

  uint8_t lastAvgLuma = 0;
  uint16_t curExpLines = 0x03dc;
  uint8_t curGainStep = 4;
  float ccmR = 1.0f;
  float ccmG = 1.0f;
  float ccmB = 1.0f;

  size_t psramBeforeStart = 0;
  size_t psramWhileRunning = 0;
  char statusMsg[96] = "尚未啟動前鏡頭";
};

/// MIPI-CSI + ISP + PPA + HW JPEG controller for Tab5 front SC202CS (test preview & Phase 4C TX).
class Tab5Camera {
 public:
  bool start(bool allocatePreview = true);
  void stop();

  bool isRunning() const { return running_; }
  bool pollFrame(uint32_t nowMs);
  bool captureStreamJpeg(
      const uint8_t*& outJpg,
      size_t& outLen,
      uint16_t* outPipRgb565,
      uint32_t& outEncodeUs);
  void servicePendingI2c();
  const uint16_t* previewRgb565() const { return previewBuf_; }

  bool mirrorEnabled() const { return mirrorEnabled_.load(std::memory_order_relaxed); }
  void setMirrorEnabled(bool en) { mirrorEnabled_.store(en, std::memory_order_relaxed); }

  const Tab5CameraDiagnostics& diag() const { return diag_; }

 private:
  bool writeReg16(uint16_t reg, uint8_t val);
  bool readReg16(uint16_t reg, uint8_t& val);
  bool initLdoAndXclk();
  bool resetAndProbeSensor();
  bool configureSensor1280x720Raw8();
  bool allocateBuffers(bool allocatePreview);
  bool initCsiAndIsp();
  bool initPpaAndJpeg();
  bool setSensorStreaming(bool enable);
  bool applySensorExposureAndGain(uint16_t expLines, uint8_t gainStep);
  bool applyIspCcm(float rGain, float gGain, float bGain);
  void runLightAeAwbFromRgb565(const uint16_t* buf, uint32_t w, uint32_t h, bool deferI2c);
  void runJpegBench();
  void setStatusMsg(const char* msg);

  Tab5CameraDiagnostics diag_{};
  bool running_ = false;
  std::atomic<bool> mirrorEnabled_{true};
  std::atomic<bool> pendingAeDirty_{false};
  std::atomic<uint16_t> pendingExpLines_{0x03dc};
  std::atomic<uint8_t> pendingGainStep_{4};
  uint16_t aeExpLines_ = 0x03dc;
  uint8_t aeGainStep_ = 4;
  bool firstJpegLogged_ = false;

  void* ldoChan_ = nullptr;
  bool xclkConfigured_ = false;
  void* csiHandle_ = nullptr;
  bool csiEnabled_ = false;
  bool csiStarted_ = false;

  void* ispHandle_ = nullptr;
  bool ispEnabled_ = false;
  bool ispBfEnabled_ = false;
  bool ispDemosaicEnabled_ = false;
  bool ispGammaEnabled_ = false;
  bool ispCcmEnabled_ = false;

  void* ppaHandle_ = nullptr;
  void* jpegHandle_ = nullptr;
  void* frameDoneSem_ = nullptr;

  uint8_t* captureBuf_ = nullptr;
  size_t captureBufSize_ = 0;
  uint16_t* previewBuf_ = nullptr;
  size_t previewBufSize_ = 0;
  uint8_t* jpgInBuf_ = nullptr;
  size_t jpgInAllocSize_ = 0;
  uint8_t* jpgOutBuf_ = nullptr;
  size_t jpgOutAllocSize_ = 0;

  volatile uint32_t isrDoneCount_ = 0;

  uint32_t fpsWindowStartMs_ = 0;
  uint32_t fpsWindowFrames_ = 0;
  uint32_t lastBenchMs_ = 0;
  uint32_t aeCounter_ = 0;
};

} // namespace intercom
