#pragma once

#include <M5Unified.h>
#include <esp_camera.h>
#include <cstdint>

namespace intercom {

// CoreS3 GC0308 camera pinout (power/reset & SCCB share M5.In_I2C + AW9523B).
constexpr int kCamPinPwdn = -1;
constexpr int kCamPinReset = -1;
constexpr int kCamPinXclk = -1;
constexpr int kCamPinSccbSda = -1;
constexpr int kCamPinSccbScl = -1;

constexpr int kCamPinD7 = 47;
constexpr int kCamPinD6 = 48;
constexpr int kCamPinD5 = 16;
constexpr int kCamPinD4 = 15;
constexpr int kCamPinD3 = 42;
constexpr int kCamPinD2 = 41;
constexpr int kCamPinD1 = 40;
constexpr int kCamPinD0 = 39;

constexpr int kCamPinVsync = 46;
constexpr int kCamPinHref = 38;
constexpr int kCamPinPclk = 45;

constexpr int kCamXclkFreqHz = 20000000;

// Audio defaults for half-duplex (PTT) mode via M5Unified (ES7210 + AW88298).
constexpr uint32_t kAudioSampleRateHz = 16000;
constexpr uint8_t kJpegQuality = 60;
constexpr size_t kAudioChunkSamples = 640; // 40 ms @ 16 kHz
constexpr uint32_t kMaxPttSeconds = 5;
constexpr size_t kMaxPttSamples = kAudioSampleRateHz * kMaxPttSeconds;
constexpr size_t kMinPttSamples = 1600; // 100 ms minimum hold
constexpr uint8_t kSpeakerVolume = 220;
constexpr uint8_t kMicMagnification = 5;
constexpr uint8_t kMicNoiseFilterLevel = 8;
constexpr uint8_t kAudioDmaTaskPriority = 4;

// M5GO Bottom RGB LED Bar (10 WS2812/SK6812 LEDs on M-Bus Pin 23 -> CoreS3 GPIO 13).
// Time-multiplexed with I2S_DOUT: only driven via RMT when M5.Speaker is stopped.
constexpr int8_t kLedBarPin = 13;
constexpr size_t kLedBarCount = 10;
constexpr uint8_t kLedBarBrightness = 128; // ~50% of 255

// Network ports & timing aligned with protocol.md (Phase 3/4).
constexpr uint16_t kControlPort = 8080;
constexpr uint16_t kAudioUdpPort = 8081;
constexpr uint16_t kVideoUdpPort = 8082;
constexpr const char* kSoftApSsid = "CoreS3-Intercom";
constexpr uint32_t kStaConnectTimeoutMs = 10000;
constexpr uint32_t kHeartbeatIntervalMs = 3000;
constexpr uint32_t kPeerTimeoutMs = 10000;
constexpr uint32_t kRingTimeoutMs = 30000;

// Pure software RF tuning defaults (Phase 4D RF tuning).
constexpr uint8_t kSoftApDefaultChannel = 11;
constexpr uint8_t kSoftApMaxConnections = 2;
constexpr uint32_t kSoftApScanMaxMsPerChan = 80;
constexpr int8_t kWifiMaxTxPowerQuarterDbm = 80; // 20.0 dBm (unit: 0.25 dBm; clamped by chip/domain)

inline camera_config_t buildCameraConfig()
{
  camera_config_t config = {};
  config.pin_pwdn = kCamPinPwdn;
  config.pin_reset = kCamPinReset;
  config.pin_xclk = kCamPinXclk;
  config.pin_sccb_sda = kCamPinSccbSda;
  config.pin_sccb_scl = kCamPinSccbScl;
  config.pin_d7 = kCamPinD7;
  config.pin_d6 = kCamPinD6;
  config.pin_d5 = kCamPinD5;
  config.pin_d4 = kCamPinD4;
  config.pin_d3 = kCamPinD3;
  config.pin_d2 = kCamPinD2;
  config.pin_d1 = kCamPinD1;
  config.pin_d0 = kCamPinD0;
  config.pin_vsync = kCamPinVsync;
  config.pin_href = kCamPinHref;
  config.pin_pclk = kCamPinPclk;
  config.xclk_freq_hz = kCamXclkFreqHz;
  config.ledc_timer = LEDC_TIMER_0;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 0;
  config.fb_count = 2;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.sccb_i2c_port = M5.In_I2C.getPort();
  return config;
}

} // namespace intercom
