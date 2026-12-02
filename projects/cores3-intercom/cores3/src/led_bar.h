#pragma once

#include <cstdint>

namespace intercom {

class LedBar {
 public:
  enum class Pattern {
    Off,
    Calling,
    Ringing,
    Connected,
    Talking,
    Playing
  };

  bool init();
  void setPattern(Pattern pattern);
  void update(uint32_t nowMs);
  void invalidate();

  Pattern pattern() const { return pattern_; }
  bool ready() const { return initialized_; }

 private:
  void applyColor(uint8_t r, uint8_t g, uint8_t b);
  bool writeStrip(uint8_t r, uint8_t g, uint8_t b);

  Pattern pattern_ = Pattern::Off;
  bool initialized_ = false;
  uint8_t curR_ = 255;
  uint8_t curG_ = 255;
  uint8_t curB_ = 255;
  bool hasAppliedColor_ = false;
  uint32_t lastOffRefreshMs_ = 0;
};

} // namespace intercom
