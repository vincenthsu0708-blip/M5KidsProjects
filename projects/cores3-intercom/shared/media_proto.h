#pragma once

#include <cstddef>
#include <cstdint>

namespace intercom_media {

constexpr uint16_t kAudioUdpPort = 8081;
constexpr uint16_t kVideoUdpPort = 8082;

constexpr uint16_t kAudioMagic = 0x4149; // 'I','A' (little-endian)
constexpr uint16_t kVideoMagic = 0x5649; // 'I','V' (little-endian)

constexpr uint32_t kAudioSampleRateHz = 16000;
constexpr size_t kAudioChunkSamples = 640; // 40 ms @ 16 kHz mono (1292B UDP < MTU)
constexpr size_t kAudioPayloadMaxBytes = kAudioChunkSamples * sizeof(int16_t); // 1280 bytes

constexpr size_t kVideoChunkPayloadMax = 1200;
constexpr size_t kVideoMaxChunks = 32;
constexpr size_t kVideoMaxFrameBytes = 32768;

#pragma pack(push, 1)
struct AudioPacketHeader {
  uint16_t magic;
  uint16_t seq;
  uint16_t sampleRate;
  uint16_t sampleCount;
  uint32_t timestampMs;
};

struct VideoChunkHeader {
  uint16_t magic;
  uint16_t frameId;
  uint8_t chunkIdx;
  uint8_t totalChunks;
  uint16_t chunkBytes;
  uint32_t frameBytes;
};
#pragma pack(pop)

static_assert(sizeof(AudioPacketHeader) == 12, "AudioPacketHeader must be 12 bytes");
static_assert(sizeof(VideoChunkHeader) == 12, "VideoChunkHeader must be 12 bytes");

} // namespace intercom_media
