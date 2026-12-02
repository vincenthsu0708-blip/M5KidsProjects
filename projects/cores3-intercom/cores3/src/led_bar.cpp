#include "led_bar.h"

#include <M5Unified.h>
#include <Arduino.h>
#include <esp32-hal-rmt.h>
#include "intercom_config.h"

namespace intercom {

namespace {

constexpr uint32_t kRmtFreqHz = 10000000; // 100 ns tick
constexpr uint32_t kOffRefreshIntervalMs = 2000;
constexpr uint32_t kPowerSettleDelayMs = 60;

uint8_t scaleChannel(uint8_t val)
{
  return static_cast<uint8_t>((static_cast<uint16_t>(val) * kLedBarBrightness) / 255U);
}

} // namespace

bool LedBar::init()
{
  delay(kPowerSettleDelayMs);

  const bool ok = writeStrip(0, 0, 0);
  if (ok) {
    delay(5);
    writeStrip(0, 0, 0);
  }

  initialized_ = ok;
  Serial.printf("[LED] GPIO%d time-mux RMT -> %s\n",
      static_cast<int>(kLedBarPin),
      initialized_ ? "OK" : "FAIL");
  if (!initialized_) {
    return false;
  }

  pattern_ = Pattern::Off;
  curR_ = 0;
  curG_ = 0;
  curB_ = 0;
  hasAppliedColor_ = true;
  lastOffRefreshMs_ = millis();
  return true;
}

bool LedBar::writeStrip(uint8_t r, uint8_t g, uint8_t b)
{
  if (M5.Speaker.isRunning()) {
    return false;
  }

  const uint8_t sr = scaleChannel(r);
  const uint8_t sg = scaleChannel(g);
  const uint8_t sb = scaleChannel(b);
  const uint8_t grb[3] = {sg, sr, sb};

  rmt_data_t symbols[kLedBarCount * 24 + 1];
  size_t idx = 0;

  for (size_t led = 0; led < kLedBarCount; ++led) {
    for (int col = 0; col < 3; ++col) {
      for (int bit = 7; bit >= 0; --bit) {
        if ((grb[col] >> bit) & 0x01U) {
          symbols[idx].level0 = 1;
          symbols[idx].duration0 = 8; // 0.8 us
          symbols[idx].level1 = 0;
          symbols[idx].duration1 = 4; // 0.4 us
        } else {
          symbols[idx].level0 = 1;
          symbols[idx].duration0 = 4; // 0.4 us
          symbols[idx].level1 = 0;
          symbols[idx].duration1 = 8; // 0.8 us
        }
        ++idx;
      }
    }
  }

  // 300 us LOW reset latch at end of frame
  symbols[idx].level0 = 0;
  symbols[idx].duration0 = 1500;
  symbols[idx].level1 = 0;
  symbols[idx].duration1 = 1500;

  if (!rmtInit(kLedBarPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, kRmtFreqHz)) {
    return false;
  }
  rmtSetEOT(kLedBarPin, LOW);
  const bool ok = rmtWrite(kLedBarPin, symbols, kLedBarCount * 24 + 1, 100);
  rmtDeinit(kLedBarPin);
  pinMode(kLedBarPin, OUTPUT);
  digitalWrite(kLedBarPin, LOW);
  return ok;
}

void LedBar::invalidate()
{
  hasAppliedColor_ = false;
}

void LedBar::setPattern(Pattern pattern)
{
  if (pattern_ == pattern) {
    return;
  }
  pattern_ = pattern;
  update(millis());
}

void LedBar::applyColor(uint8_t r, uint8_t g, uint8_t b)
{
  if (!initialized_ || M5.Speaker.isRunning()) {
    return;
  }
  if (hasAppliedColor_ && curR_ == r && curG_ == g && curB_ == b) {
    return;
  }
  if (writeStrip(r, g, b)) {
    curR_ = r;
    curG_ = g;
    curB_ = b;
    hasAppliedColor_ = true;
  }
}

void LedBar::update(uint32_t nowMs)
{
  if (!initialized_) {
    return;
  }
  if (M5.Speaker.isRunning()) {
    hasAppliedColor_ = false;
    return;
  }

  switch (pattern_) {
    case Pattern::Off:
      applyColor(0, 0, 0);
      if (nowMs - lastOffRefreshMs_ >= kOffRefreshIntervalMs) {
        lastOffRefreshMs_ = nowMs;
        writeStrip(0, 0, 0);
      }
      break;
    case Pattern::Calling: {
      const bool on = ((nowMs / 500U) % 2U) == 0U;
      applyColor(on ? 255 : 0, on ? 160 : 0, 0);
      break;
    }
    case Pattern::Ringing: {
      const bool on = ((nowMs / 250U) % 2U) == 0U;
      applyColor(0, on ? 180 : 0, on ? 255 : 0);
      break;
    }
    case Pattern::Connected:
      applyColor(0, 220, 80);
      break;
    case Pattern::Talking:
      applyColor(255, 40, 40);
      break;
    case Pattern::Playing:
      // GPIO 13 is shared with I2S_DOUT; defer until speaker stops.
      hasAppliedColor_ = false;
      break;
  }
}

} // namespace intercom
