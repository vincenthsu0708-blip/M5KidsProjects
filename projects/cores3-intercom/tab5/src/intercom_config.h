#pragma once

#include <cstddef>
#include <cstdint>

namespace intercom {

// Tab5 landscape display resolution (M5Unified setRotation(1)).
constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;

// Tab5 onboard ESP32-C6 SDIO Wi-Fi pins (proven in tab5-display-demo).
constexpr int kWifiSdioClk = 12;
constexpr int kWifiSdioCmd = 13;
constexpr int kWifiSdioD0 = 11;
constexpr int kWifiSdioD1 = 10;
constexpr int kWifiSdioD2 = 9;
constexpr int kWifiSdioD3 = 8;
constexpr int kWifiSdioRst = 15;

// Half-duplex audio defaults (matching CoreS3 for Phase 4B wire compatibility).
// Tab5 ES8388 speaker (GPIO 26) and ES7210 mic (GPIO 28) share I2S_NUM_0.
constexpr uint32_t kAudioSampleRateHz = 16000;
constexpr size_t kAudioChunkSamples = 640; // 40 ms @ 16 kHz
constexpr uint32_t kMaxPttSeconds = 5;
constexpr size_t kMaxPttSamples = kAudioSampleRateHz * kMaxPttSeconds;
constexpr size_t kMinPttSamples = 1600; // 100 ms minimum hold
constexpr uint8_t kSpeakerVolume = 220;
constexpr uint8_t kMicMagnification = 5;
constexpr uint8_t kMicNoiseFilterLevel = 8;
constexpr uint8_t kAudioDmaTaskPriority = 4;

// Network ports & signaling timers (aligned with protocol.md and CoreS3).
constexpr uint16_t kControlPort = 8080;
constexpr uint16_t kAudioUdpPort = 8081;
constexpr uint16_t kVideoUdpPort = 8082;
constexpr uint32_t kWifiReconnectIntervalMs = 5000;
constexpr uint32_t kPeerDialIntervalMs = 2500;
constexpr uint32_t kPeerConnectTimeoutMs = 350;
constexpr uint32_t kHeartbeatIntervalMs = 3000;
constexpr uint32_t kPeerTimeoutMs = 10000;
constexpr uint32_t kRingTimeoutMs = 30000;
constexpr uint32_t kRingChimeIntervalMs = 2200;

// Pure software RF tuning defaults (Phase 4D RF tuning).
constexpr int8_t kWifiMaxTxPowerQuarterDbm = 80; // 20.0 dBm (unit: 0.25 dBm; clamped by chip/domain)

} // namespace intercom
