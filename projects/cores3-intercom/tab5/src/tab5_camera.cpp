#include "tab5_camera.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <driver/isp.h>
#include <driver/jpeg_encode.h>
#include <driver/ledc.h>
#include <driver/ppa.h>
#include <esp_attr.h>
#include <esp_cache.h>
#include <esp_cam_ctlr.h>
#include <esp_cam_ctlr_csi.h>
#include <esp_heap_caps.h>
#include <esp_ldo_regulator.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace intercom {

namespace {

constexpr uint8_t kSc202csAddr = 0x36;
constexpr uint16_t kSc202csExpectedPid = 0xeb52;
constexpr uint32_t kSc202csI2cFreq = 100000;

constexpr uint16_t kRegSleepMode = 0x0100;
constexpr uint16_t kRegSoftReset = 0x0103;
constexpr uint16_t kRegChipIdH = 0x3107;
constexpr uint16_t kRegChipIdL = 0x3108;
constexpr uint16_t kRegExpH = 0x3e00;
constexpr uint16_t kRegExpM = 0x3e01;
constexpr uint16_t kRegExpL = 0x3e02;
constexpr uint16_t kRegDigCoarseGain = 0x3e06;
constexpr uint16_t kRegDigFineGain = 0x3e07;
constexpr uint16_t kRegAnaGain = 0x3e09;

// Tab5 backlight uses Arduino ledcAttach (Timer 0 / Ch 0); camera XCLK uses Timer 3 / Ch 7 cleanly.
constexpr int kCamXclkPin = 36;
constexpr uint32_t kCamXclkHz = 24000000;
constexpr ledc_timer_t kCamLedcTimer = LEDC_TIMER_3;
constexpr ledc_channel_t kCamLedcChannel = LEDC_CHANNEL_7;

constexpr uint8_t kCamRstExpanderPin = 6; // PI4IOE 0x43 bit 6 (CAM_RST)
constexpr int kMipiLdoChan = 3;
constexpr int kMipiLdoMv = 2500;
constexpr int kMipiBitRateMbps = 576;

constexpr uint16_t kMinExpLines = 0x040;
constexpr uint16_t kMaxExpLines = 0x4c0;
constexpr uint16_t kInitExpLines = 0x3dc;
constexpr uint8_t kInitGainStep = 4; // 2.0x

struct ScRegPair {
  uint16_t reg;
  uint8_t val;
};

struct ScGainStep {
  uint8_t dgainFine;
  uint8_t dgainCoarse;
  uint8_t analogGain;
};

// Verified from espressif/esp-video-components: sc202cs_mipi_1lane_24Minput_1280x720_raw8_30fps.h
const ScRegPair kSc202csInit720pRaw8[] = {
    {0x0103, 0x01},
    {0x0100, 0x00},
    {0x36e9, 0x80},
    {0x36ea, 0x06},
    {0x36eb, 0x0a},
    {0x36ec, 0x01},
    {0x36ed, 0x18},
    {0x36e9, 0x24},
    {0x301f, 0x18},
    {0x3031, 0x08},
    {0x3037, 0x00},
    {0x3200, 0x00},
    {0x3201, 0xa0},
    {0x3202, 0x00},
    {0x3203, 0xf0},
    {0x3204, 0x05},
    {0x3205, 0xa7},
    {0x3206, 0x03},
    {0x3207, 0xc7},
    {0x3208, 0x05},
    {0x3209, 0x00},
    {0x320a, 0x02},
    {0x320b, 0xd0},
    {0x3210, 0x00},
    {0x3211, 0x04},
    {0x3212, 0x00},
    {0x3213, 0x04},
    {0x3301, 0xff},
    {0x3304, 0x68},
    {0x3306, 0x40},
    {0x3308, 0x08},
    {0x3309, 0xa8},
    {0x330b, 0xd0},
    {0x330c, 0x18},
    {0x330d, 0xff},
    {0x330e, 0x20},
    {0x331e, 0x59},
    {0x331f, 0x99},
    {0x3333, 0x10},
    {0x335e, 0x06},
    {0x335f, 0x08},
    {0x3364, 0x1f},
    {0x337c, 0x02},
    {0x337d, 0x0a},
    {0x338f, 0xa0},
    {0x3390, 0x01},
    {0x3391, 0x03},
    {0x3392, 0x1f},
    {0x3393, 0xff},
    {0x3394, 0xff},
    {0x3395, 0xff},
    {0x33a2, 0x04},
    {0x33ad, 0x0c},
    {0x33b1, 0x20},
    {0x33b3, 0x38},
    {0x33f9, 0x40},
    {0x33fb, 0x48},
    {0x33fc, 0x0f},
    {0x33fd, 0x1f},
    {0x349f, 0x03},
    {0x34a6, 0x03},
    {0x34a7, 0x1f},
    {0x34a8, 0x38},
    {0x34a9, 0x30},
    {0x34ab, 0xd0},
    {0x34ad, 0xd8},
    {0x34f8, 0x1f},
    {0x34f9, 0x20},
    {0x3630, 0xa0},
    {0x3631, 0x92},
    {0x3632, 0x64},
    {0x3633, 0x43},
    {0x3637, 0x49},
    {0x363a, 0x85},
    {0x363c, 0x0f},
    {0x3650, 0x31},
    {0x3670, 0x0d},
    {0x3674, 0xc0},
    {0x3675, 0xa0},
    {0x3676, 0xa0},
    {0x3677, 0x92},
    {0x3678, 0x96},
    {0x3679, 0x9a},
    {0x367c, 0x03},
    {0x367d, 0x0f},
    {0x367e, 0x01},
    {0x367f, 0x0f},
    {0x3698, 0x83},
    {0x3699, 0x86},
    {0x369a, 0x8c},
    {0x369b, 0x94},
    {0x36a2, 0x01},
    {0x36a3, 0x03},
    {0x36a4, 0x07},
    {0x36ae, 0x0f},
    {0x36af, 0x1f},
    {0x36bd, 0x22},
    {0x36be, 0x22},
    {0x36bf, 0x22},
    {0x36d0, 0x01},
    {0x370f, 0x02},
    {0x3721, 0x6c},
    {0x3722, 0x8d},
    {0x3725, 0xc5},
    {0x3727, 0x14},
    {0x3728, 0x04},
    {0x37b7, 0x04},
    {0x37b8, 0x04},
    {0x37b9, 0x06},
    {0x37bd, 0x07},
    {0x37be, 0x0f},
    {0x3901, 0x02},
    {0x3903, 0x40},
    {0x3905, 0x8d},
    {0x3907, 0x00},
    {0x3908, 0x41},
    {0x391f, 0x41},
    {0x3933, 0x80},
    {0x3934, 0x02},
    {0x3937, 0x6f},
    {0x393a, 0x01},
    {0x393d, 0x01},
    {0x393e, 0xc0},
    {0x39dd, 0x41},
    {0x3e00, 0x00},
    {0x3e01, 0x3d},
    {0x3e02, 0xc0},
    {0x3e09, 0x00},
    {0x4509, 0x28},
    {0x450d, 0x61},
};

// Subset of verified sc202cs_gain_map (1.0x .. 8.0x) from espressif/esp-video-components sc202cs.c.
const ScGainStep kSc202csGainSteps[] = {
    {0x80, 0x00, 0x00}, // 1.00x
    {0xa0, 0x00, 0x00}, // 1.25x
    {0xc0, 0x00, 0x00}, // 1.50x
    {0xe0, 0x00, 0x00}, // 1.75x
    {0x80, 0x00, 0x01}, // 2.00x
    {0xa0, 0x00, 0x01}, // 2.50x
    {0xc0, 0x00, 0x01}, // 3.00x
    {0xe0, 0x00, 0x01}, // 3.50x
    {0x80, 0x00, 0x03}, // 4.00x
    {0xa0, 0x00, 0x03}, // 5.00x
    {0xc0, 0x00, 0x03}, // 6.00x
    {0xe0, 0x00, 0x03}, // 7.00x
    {0x80, 0x00, 0x07}, // 8.00x
};

constexpr size_t kGainStepCount = sizeof(kSc202csGainSteps) / sizeof(kSc202csGainSteps[0]);

struct CsiIsrContext {
  SemaphoreHandle_t frameDoneSem;
  volatile uint32_t* doneCount;
};

CsiIsrContext sCsiIsrCtx = {};

bool IRAM_ATTR onCsiTransFinished(
    esp_cam_ctlr_handle_t handle,
    esp_cam_ctlr_trans_t* trans,
    void* userData)
{
  (void)handle;
  (void)trans;
  const auto* ctx = static_cast<const CsiIsrContext*>(userData);
  BaseType_t hpWoken = pdFALSE;
  if (ctx != nullptr) {
    if (ctx->doneCount != nullptr) {
      *ctx->doneCount = *ctx->doneCount + 1;
    }
    if (ctx->frameDoneSem != nullptr) {
      xSemaphoreGiveFromISR(ctx->frameDoneSem, &hpWoken);
    }
  }
  return hpWoken == pdTRUE;
}

uint32_t gammaCurveFn(uint32_t x)
{
  if (x >= 256) {
    return 256;
  }
  const double norm = static_cast<double>(x) / 256.0;
  uint32_t y = static_cast<uint32_t>(std::lround(std::pow(norm, 0.55) * 256.0));
  if (y > 255) {
    y = 255;
  }
  return y;
}

size_t alignUp128(size_t n)
{
  return (n + 127u) & ~static_cast<size_t>(127u);
}

size_t trimJpegEoi(const uint8_t* buf, size_t len)
{
  if (buf == nullptr || len < 4 || buf[0] != 0xff || buf[1] != 0xd8) {
    return 0;
  }
  if (buf[len - 2] == 0xff && buf[len - 1] == 0xd9) {
    return len;
  }
  for (size_t back = 3; back <= 18 && len - back >= 2; ++back) {
    const size_t idx = len - back;
    if (buf[idx] == 0xff && buf[idx + 1] == 0xd9) {
      return idx + 2;
    }
  }
  return 0;
}

} // namespace

void Tab5Camera::setStatusMsg(const char* msg)
{
  std::snprintf(diag_.statusMsg, sizeof(diag_.statusMsg), "%s", msg ? msg : "");
}

bool Tab5Camera::writeReg16(uint16_t reg, uint8_t val)
{
  const uint8_t payload[3] = {
      static_cast<uint8_t>((reg >> 8) & 0xff),
      static_cast<uint8_t>(reg & 0xff),
      val,
  };
  for (int attempt = 0; attempt < 2; ++attempt) {
    const bool ok = M5.In_I2C.start(kSc202csAddr, false, kSc202csI2cFreq)
        && M5.In_I2C.write(payload, sizeof(payload))
        && M5.In_I2C.stop();
    if (ok) {
      return true;
    }
    M5.In_I2C.stop();
    delay(2);
  }
  return false;
}

bool Tab5Camera::readReg16(uint16_t reg, uint8_t& val)
{
  const uint8_t regAddr[2] = {
      static_cast<uint8_t>((reg >> 8) & 0xff),
      static_cast<uint8_t>(reg & 0xff),
  };
  for (int attempt = 0; attempt < 2; ++attempt) {
    const bool wrOk = M5.In_I2C.start(kSc202csAddr, false, kSc202csI2cFreq)
        && M5.In_I2C.write(regAddr, sizeof(regAddr))
        && M5.In_I2C.stop();
    if (wrOk) {
      const bool rdOk = M5.In_I2C.start(kSc202csAddr, true, kSc202csI2cFreq)
          && M5.In_I2C.read(&val, 1, true)
          && M5.In_I2C.stop();
      if (rdOk) {
        return true;
      }
    }
    M5.In_I2C.stop();
    delay(2);
  }
  val = 0;
  return false;
}

bool Tab5Camera::initLdoAndXclk()
{
  esp_ldo_channel_config_t ldoCfg = {};
  ldoCfg.chan_id = kMipiLdoChan;
  ldoCfg.voltage_mv = kMipiLdoMv;
  esp_ldo_channel_handle_t ldo = nullptr;
  const esp_err_t ldoErr = esp_ldo_acquire_channel(&ldoCfg, &ldo);
  if (ldoErr != ESP_OK || ldo == nullptr) {
    Serial.printf("[TAB5CAM] LDO ch%d acquire failed: %d (%s)\n",
        kMipiLdoChan, static_cast<int>(ldoErr), esp_err_to_name(ldoErr));
    setStatusMsg("MIPI LDO Ch3 供電啟動失敗");
    return false;
  }
  ldoChan_ = ldo;
  diag_.ldoOk = true;

  ledc_timer_config_t timerCfg = {};
  timerCfg.speed_mode = LEDC_LOW_SPEED_MODE;
  timerCfg.duty_resolution = LEDC_TIMER_1_BIT;
  timerCfg.timer_num = kCamLedcTimer;
  timerCfg.freq_hz = kCamXclkHz;
  timerCfg.clk_cfg = LEDC_USE_PLL_DIV_CLK;
  timerCfg.deconfigure = false;
  esp_err_t timerErr = ledc_timer_config(&timerCfg);
  if (timerErr != ESP_OK) {
    Serial.printf("[TAB5CAM] LEDC PLL_DIV timer failed (%s), retrying AUTO_CLK\n",
        esp_err_to_name(timerErr));
    timerCfg.clk_cfg = LEDC_AUTO_CLK;
    timerErr = ledc_timer_config(&timerCfg);
  }
  if (timerErr != ESP_OK) {
    Serial.printf("[TAB5CAM] LEDC timer config failed: %d (%s)\n",
        static_cast<int>(timerErr), esp_err_to_name(timerErr));
    setStatusMsg("GPIO 36 時脈計時器啟動失敗");
    return false;
  }

  ledc_channel_config_t chCfg = {};
  chCfg.gpio_num = kCamXclkPin;
  chCfg.speed_mode = LEDC_LOW_SPEED_MODE;
  chCfg.channel = kCamLedcChannel;
  chCfg.intr_type = LEDC_INTR_DISABLE;
  chCfg.timer_sel = kCamLedcTimer;
  chCfg.duty = 1;
  chCfg.hpoint = 0;
  chCfg.sleep_mode = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD;
  const esp_err_t chErr = ledc_channel_config(&chCfg);
  if (chErr != ESP_OK) {
    Serial.printf("[TAB5CAM] LEDC ch config failed: %d (%s)\n",
        static_cast<int>(chErr), esp_err_to_name(chErr));
    setStatusMsg("GPIO 36 24MHz XCLK 輸出失敗");
    return false;
  }

  xclkConfigured_ = true;
  diag_.xclkActualHz = ledc_get_freq(LEDC_LOW_SPEED_MODE, kCamLedcTimer);
  diag_.xclkOk = (diag_.xclkActualHz > 0);
  Serial.printf("[TAB5CAM] LDO ch%d=%dmV ok, XCLK GPIO%d freq=%luHz (timer=%d ch=%d)\n",
      kMipiLdoChan,
      kMipiLdoMv,
      kCamXclkPin,
      static_cast<unsigned long>(diag_.xclkActualHz),
      static_cast<int>(kCamLedcTimer),
      static_cast<int>(kCamLedcChannel));
  delay(10);
  return diag_.xclkOk;
}

bool Tab5Camera::resetAndProbeSensor()
{
  const auto board = M5.getBoard();
  if (board == m5::board_t::board_M5Tab5 || board == m5::board_t::board_M5Tab5X) {
    auto& ioe0 = M5.getIOExpander(0);
    bool ok = ioe0.setHighImpedance(kCamRstExpanderPin, false);
    ok = ioe0.setDirection(kCamRstExpanderPin, true) && ok;
    ok = ioe0.digitalWrite(kCamRstExpanderPin, false) && ok;
    delay(10);
    ok = ioe0.digitalWrite(kCamRstExpanderPin, true) && ok;
    delay(25);
    diag_.resetOk = ok;
    Serial.printf("[TAB5CAM] PI4IOE(0) bit%u CAM_RST pulse: %s\n",
        static_cast<unsigned>(kCamRstExpanderPin),
        ok ? "OK" : "FAIL");
    if (!ok) {
      setStatusMsg("PI4IOE CAM_RST 重置控制失敗");
      return false;
    }
  } else {
    diag_.resetOk = true;
  }

  uint8_t idH = 0;
  uint8_t idL = 0;
  const bool idOk = readReg16(kRegChipIdH, idH) && readReg16(kRegChipIdL, idL);
  diag_.chipId = static_cast<uint16_t>((static_cast<uint16_t>(idH) << 8) | idL);
  diag_.i2cOk = idOk && (diag_.chipId == kSc202csExpectedPid);

  Serial.printf("[TAB5CAM] I2C 0x%02X probe: read=%d chip_id=0x%04X (expected 0x%04X)\n",
      kSc202csAddr,
      idOk ? 1 : 0,
      static_cast<unsigned>(diag_.chipId),
      static_cast<unsigned>(kSc202csExpectedPid));

  if (!idOk) {
    setStatusMsg("I2C 0x36 無回應（請檢查前鏡頭或 XCLK）");
    return false;
  }
  if (diag_.chipId != kSc202csExpectedPid) {
    char msg[96];
    std::snprintf(msg, sizeof(msg), "鏡頭 ID 不符：0x%04X（預期 0xEB52）",
        static_cast<unsigned>(diag_.chipId));
    setStatusMsg(msg);
    return false;
  }
  return true;
}

bool Tab5Camera::configureSensor1280x720Raw8()
{
  const size_t regCount = sizeof(kSc202csInit720pRaw8) / sizeof(kSc202csInit720pRaw8[0]);
  for (size_t i = 0; i < regCount; ++i) {
    if (!writeReg16(kSc202csInit720pRaw8[i].reg, kSc202csInit720pRaw8[i].val)) {
      Serial.printf("[TAB5CAM] Reg write failed at idx=%u (0x%04X=0x%02X)\n",
          static_cast<unsigned>(i),
          kSc202csInit720pRaw8[i].reg,
          kSc202csInit720pRaw8[i].val);
      setStatusMsg("寫入 SC202CS 720p 暫存器失敗");
      return false;
    }
    if (kSc202csInit720pRaw8[i].reg == kRegSoftReset) {
      delay(10);
    }
  }

  diag_.curExpLines = kInitExpLines;
  diag_.curGainStep = kInitGainStep;
  applySensorExposureAndGain(diag_.curExpLines, diag_.curGainStep);
  diag_.sensorInitOk = true;
  Serial.printf("[TAB5CAM] Wrote %u SC202CS 1280x720 RAW8 1-lane regs\n",
      static_cast<unsigned>(regCount));
  return true;
}

bool Tab5Camera::allocateBuffers(bool allocatePreview)
{
  captureBufSize_ = alignUp128(static_cast<size_t>(kCamSrcWidth) * kCamSrcHeight * 2u);
  jpgInAllocSize_ = alignUp128(static_cast<size_t>(kCamJpgWidth) * kCamJpgHeight * 2u);

  captureBuf_ = static_cast<uint8_t*>(
      heap_caps_aligned_alloc(128, captureBufSize_, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
  if (allocatePreview) {
    previewBufSize_ = alignUp128(static_cast<size_t>(kCamPreviewWidth) * kCamPreviewHeight * 2u);
    previewBuf_ = static_cast<uint16_t*>(
        heap_caps_aligned_alloc(128, previewBufSize_, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
  } else {
    previewBufSize_ = 0;
    previewBuf_ = nullptr;
  }
  // Allocate jpgInBuf_ with 128-byte cache-line alignment so it satisfies both PPA out & HW JPEG in.
  jpgInBuf_ = static_cast<uint8_t*>(
      heap_caps_aligned_alloc(128, jpgInAllocSize_, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
  if (captureBuf_ == nullptr || (allocatePreview && previewBuf_ == nullptr) || jpgInBuf_ == nullptr) {
    Serial.printf("[TAB5CAM] PSRAM alloc failed (free=%u)\n",
        static_cast<unsigned>(ESP.getFreePsram()));
    setStatusMsg("PSRAM 鏡頭緩衝區配置失敗");
    return false;
  }

  std::memset(captureBuf_, 0, captureBufSize_);
  esp_cache_msync(captureBuf_, captureBufSize_,
      ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
  if (previewBuf_ != nullptr) {
    std::memset(previewBuf_, 0, previewBufSize_);
    esp_cache_msync(previewBuf_, previewBufSize_,
        ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
  }
  std::memset(jpgInBuf_, 0, jpgInAllocSize_);
  esp_cache_msync(jpgInBuf_, jpgInAllocSize_,
      ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);

  jpeg_encode_memory_alloc_cfg_t outCfg = {};
  outCfg.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER;
  jpgOutBuf_ = static_cast<uint8_t*>(
      jpeg_alloc_encoder_mem(65536u, &outCfg, &jpgOutAllocSize_));

  if (jpgOutBuf_ == nullptr) {
    Serial.printf("[TAB5CAM] JPEG out DMA alloc failed (free=%u)\n",
        static_cast<unsigned>(ESP.getFreePsram()));
    setStatusMsg("硬體 JPEG 緩衝區配置失敗");
    return false;
  }

  return true;
}

bool Tab5Camera::initCsiAndIsp()
{
  SemaphoreHandle_t sem = xSemaphoreCreateBinary();
  if (sem == nullptr) {
    Serial.println("[TAB5CAM] Failed to create frame semaphore");
    setStatusMsg("影格同步號誌建立失敗");
    return false;
  }
  frameDoneSem_ = sem;

  esp_cam_ctlr_csi_config_t csiCfg = {};
  csiCfg.ctlr_id = 0;
  csiCfg.clk_src = MIPI_CSI_PHY_CLK_SRC_DEFAULT;
  csiCfg.h_res = kCamSrcWidth;
  csiCfg.v_res = kCamSrcHeight;
  csiCfg.data_lane_num = 1;
  csiCfg.lane_bit_rate_mbps = kMipiBitRateMbps;
  csiCfg.input_data_color_type = CAM_CTLR_COLOR_RAW8;
  csiCfg.output_data_color_type = CAM_CTLR_COLOR_RGB565;
  csiCfg.queue_items = 1;
  csiCfg.byte_swap_en = 0;
  csiCfg.bk_buffer_dis = 0;

  esp_cam_ctlr_handle_t csi = nullptr;
  esp_err_t err = esp_cam_new_csi_ctlr(&csiCfg, &csi);
  if (err != ESP_OK || csi == nullptr) {
    Serial.printf("[TAB5CAM] esp_cam_new_csi_ctlr failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("MIPI-CSI 控制器初始化失敗");
    return false;
  }
  csiHandle_ = csi;

  isrDoneCount_ = 0;
  sCsiIsrCtx.frameDoneSem = sem;
  sCsiIsrCtx.doneCount = &isrDoneCount_;

  esp_cam_ctlr_evt_cbs_t cbs = {};
  // Leave on_get_new_trans NULL so CSI ISR dequeues from esp_cam_ctlr_receive()'s queue.
  cbs.on_get_new_trans = nullptr;
  cbs.on_trans_finished = onCsiTransFinished;
  err = esp_cam_ctlr_register_event_callbacks(csi, &cbs, &sCsiIsrCtx);
  if (err != ESP_OK) {
    Serial.printf("[TAB5CAM] csi callback register failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("MIPI-CSI 回呼註冊失敗");
    return false;
  }

  err = esp_cam_ctlr_enable(csi);
  if (err != ESP_OK) {
    Serial.printf("[TAB5CAM] esp_cam_ctlr_enable failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("MIPI-CSI 啟用失敗");
    return false;
  }
  csiEnabled_ = true;

  esp_isp_processor_cfg_t ispCfg = {};
  ispCfg.clk_src = ISP_CLK_SRC_DEFAULT;
  ispCfg.clk_hz = 80 * 1000 * 1000;
  ispCfg.input_data_source = ISP_INPUT_DATA_SOURCE_CSI;
  ispCfg.input_data_color_type = ISP_COLOR_RAW8;
  ispCfg.output_data_color_type = ISP_COLOR_RGB565;
  ispCfg.yuv_range = ISP_COLOR_RANGE_FULL;
  ispCfg.yuv_std = ISP_YUV_CONV_STD_BT601;
  ispCfg.has_line_start_packet = false;
  ispCfg.has_line_end_packet = false;
  ispCfg.h_res = kCamSrcWidth;
  ispCfg.v_res = kCamSrcHeight;
  ispCfg.bayer_order = COLOR_RAW_ELEMENT_ORDER_BGGR;
  ispCfg.intr_priority = 0;

  isp_proc_handle_t isp = nullptr;
  err = esp_isp_new_processor(&ispCfg, &isp);
  if (err != ESP_OK || isp == nullptr) {
    Serial.printf("[TAB5CAM] esp_isp_new_processor failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("ISP 影像處理器初始化失敗");
    return false;
  }
  ispHandle_ = isp;

  err = esp_isp_enable(isp);
  if (err != ESP_OK) {
    Serial.printf("[TAB5CAM] esp_isp_enable failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("ISP 影像處理器啟用失敗");
    return false;
  }
  ispEnabled_ = true;

  // Bayer Filter (BF) denoising
  esp_isp_bf_config_t bfCfg = {};
  bfCfg.padding_mode = ISP_BF_EDGE_PADDING_MODE_SRND_DATA;
  bfCfg.denoising_level = 5;
  const uint8_t bfKernel[3][3] = {
      {1, 2, 1},
      {2, 4, 2},
      {1, 2, 1},
  };
  for (int r = 0; r < ISP_BF_TEMPLATE_Y_NUMS && r < 3; ++r) {
    for (int c = 0; c < ISP_BF_TEMPLATE_X_NUMS && c < 3; ++c) {
      bfCfg.bf_template[c][r] = bfKernel[r][c];
    }
  }
  if (esp_isp_bf_configure(isp, &bfCfg) == ESP_OK && esp_isp_bf_enable(isp) == ESP_OK) {
    ispBfEnabled_ = true;
  } else {
    Serial.println("[TAB5CAM] ISP BF config/enable skipped");
  }

  // Demosaic
  esp_isp_demosaic_config_t dmCfg = {};
  dmCfg.grad_ratio.integer = 2;
  dmCfg.grad_ratio.decimal = 5;
  dmCfg.padding_mode = ISP_DEMOSAIC_EDGE_PADDING_MODE_SRND_DATA;
  if (esp_isp_demosaic_configure(isp, &dmCfg) == ESP_OK
      && esp_isp_demosaic_enable(isp) == ESP_OK) {
    ispDemosaicEnabled_ = true;
  } else {
    Serial.println("[TAB5CAM] ISP Demosaic config/enable skipped");
  }

  // Gamma curve for RAW8 -> RGB565 brightness response
  isp_gamma_curve_points_t gammaPts = {};
  if (esp_isp_gamma_fill_curve_points(gammaCurveFn, &gammaPts) == ESP_OK
      && esp_isp_gamma_configure(isp, COLOR_COMPONENT_R, &gammaPts) == ESP_OK
      && esp_isp_gamma_configure(isp, COLOR_COMPONENT_G, &gammaPts) == ESP_OK
      && esp_isp_gamma_configure(isp, COLOR_COMPONENT_B, &gammaPts) == ESP_OK
      && esp_isp_gamma_enable(isp) == ESP_OK) {
    ispGammaEnabled_ = true;
  } else {
    Serial.println("[TAB5CAM] ISP Gamma config/enable skipped");
  }

  // Color Correction Matrix (AWB balance gains along diagonal)
  diag_.ccmR = 1.0f;
  diag_.ccmG = 1.0f;
  diag_.ccmB = 1.0f;
  if (applyIspCcm(diag_.ccmR, diag_.ccmG, diag_.ccmB) && esp_isp_ccm_enable(isp) == ESP_OK) {
    ispCcmEnabled_ = true;
  } else {
    Serial.println("[TAB5CAM] ISP CCM config/enable skipped");
  }

  diag_.csiOk = true;
  diag_.ispOk = true;
  return true;
}

bool Tab5Camera::initPpaAndJpeg()
{
  ppa_client_config_t ppaCfg = {};
  ppaCfg.oper_type = PPA_OPERATION_SRM;
  ppaCfg.max_pending_trans_num = 1;
  ppaCfg.data_burst_length = PPA_DATA_BURST_LENGTH_128;

  ppa_client_handle_t ppa = nullptr;
  esp_err_t err = ppa_register_client(&ppaCfg, &ppa);
  if (err != ESP_OK || ppa == nullptr) {
    Serial.printf("[TAB5CAM] ppa_register_client failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("PPA 硬體縮放引擎註冊失敗");
    return false;
  }
  ppaHandle_ = ppa;
  diag_.ppaOk = true;

  jpeg_encode_engine_cfg_t jpgEngCfg = {};
  jpgEngCfg.intr_priority = 0;
  jpgEngCfg.timeout_ms = 200;

  jpeg_encoder_handle_t jpg = nullptr;
  err = jpeg_new_encoder_engine(&jpgEngCfg, &jpg);
  if (err != ESP_OK || jpg == nullptr) {
    Serial.printf("[TAB5CAM] jpeg_new_encoder_engine failed: %d (%s)\n",
        static_cast<int>(err), esp_err_to_name(err));
    setStatusMsg("硬體 JPEG 編碼器啟動失敗");
    return false;
  }
  jpegHandle_ = jpg;
  diag_.jpegOk = true;
  return true;
}

bool Tab5Camera::setSensorStreaming(bool enable)
{
  return writeReg16(kRegSleepMode, enable ? 0x01 : 0x00);
}

bool Tab5Camera::applySensorExposureAndGain(uint16_t expLines, uint8_t gainStep)
{
  if (gainStep >= kGainStepCount) {
    gainStep = static_cast<uint8_t>(kGainStepCount - 1);
  }
  expLines = std::max(kMinExpLines, std::min(kMaxExpLines, expLines));

  const uint8_t expH = static_cast<uint8_t>((expLines >> 12) & 0x0f);
  const uint8_t expM = static_cast<uint8_t>((expLines >> 4) & 0xff);
  const uint8_t expL = static_cast<uint8_t>((expLines & 0x0f) << 4);
  const ScGainStep& g = kSc202csGainSteps[gainStep];

  const bool ok = writeReg16(kRegExpH, expH)
      && writeReg16(kRegExpM, expM)
      && writeReg16(kRegExpL, expL)
      && writeReg16(kRegDigFineGain, g.dgainFine)
      && writeReg16(kRegDigCoarseGain, g.dgainCoarse)
      && writeReg16(kRegAnaGain, g.analogGain);
  if (ok) {
    diag_.curExpLines = expLines;
    diag_.curGainStep = gainStep;
  }
  return ok;
}

bool Tab5Camera::applyIspCcm(float rGain, float gGain, float bGain)
{
  if (ispHandle_ == nullptr) {
    return false;
  }
  esp_isp_ccm_config_t ccmCfg = {};
  ccmCfg.matrix[0][0] = rGain;
  ccmCfg.matrix[1][1] = gGain;
  ccmCfg.matrix[2][2] = bGain;
  ccmCfg.saturation = true;
  return esp_isp_ccm_configure(static_cast<isp_proc_handle_t>(ispHandle_), &ccmCfg) == ESP_OK;
}

bool Tab5Camera::start(bool allocatePreview)
{
  if (running_) {
    stop();
  }

  diag_ = Tab5CameraDiagnostics{};
  diag_.psramBeforeStart = ESP.getFreePsram();
  aeExpLines_ = kInitExpLines;
  aeGainStep_ = kInitGainStep;
  pendingAeDirty_.store(false, std::memory_order_relaxed);
  firstJpegLogged_ = false;
  setStatusMsg("正在啟動前鏡頭...");

  if (!initLdoAndXclk()
      || !resetAndProbeSensor()
      || !configureSensor1280x720Raw8()
      || !allocateBuffers(allocatePreview)
      || !initCsiAndIsp()
      || !initPpaAndJpeg()) {
    const Tab5CameraDiagnostics failedDiag = diag_;
    stop();
    diag_ = failedDiag;
    return false;
  }

  const esp_err_t startErr =
      esp_cam_ctlr_start(static_cast<esp_cam_ctlr_handle_t>(csiHandle_));
  if (startErr != ESP_OK) {
    Serial.printf("[TAB5CAM] esp_cam_ctlr_start failed: %d (%s)\n",
        static_cast<int>(startErr), esp_err_to_name(startErr));
    setStatusMsg("MIPI-CSI 串流啟動失敗");
    const Tab5CameraDiagnostics failedDiag = diag_;
    stop();
    diag_ = failedDiag;
    return false;
  }
  csiStarted_ = true;

  if (!setSensorStreaming(true)) {
    Serial.println("[TAB5CAM] SC202CS wakeup stream failed");
    setStatusMsg("SC202CS 喚醒輸出失敗");
    const Tab5CameraDiagnostics failedDiag = diag_;
    stop();
    diag_ = failedDiag;
    return false;
  }

  running_ = true;
  diag_.psramWhileRunning = ESP.getFreePsram();
  fpsWindowStartMs_ = millis();
  fpsWindowFrames_ = 0;
  lastBenchMs_ = fpsWindowStartMs_;
  aeCounter_ = 0;
  setStatusMsg("SC202CS 前鏡頭即時串流中");

  Serial.printf("[TAB5CAM] Started OK | psram_before=%u psram_now=%u used=%u\n",
      static_cast<unsigned>(diag_.psramBeforeStart),
      static_cast<unsigned>(diag_.psramWhileRunning),
      static_cast<unsigned>(diag_.psramBeforeStart - diag_.psramWhileRunning));
  return true;
}

void Tab5Camera::stop()
{
  const bool wasActive = running_ || csiHandle_ != nullptr || ispHandle_ != nullptr
      || ppaHandle_ != nullptr || jpegHandle_ != nullptr || frameDoneSem_ != nullptr
      || captureBuf_ != nullptr || previewBuf_ != nullptr || jpgInBuf_ != nullptr
      || jpgOutBuf_ != nullptr || ldoChan_ != nullptr || xclkConfigured_;

  if (diag_.sensorInitOk) {
    setSensorStreaming(false);
    delay(5);
  }

  if (csiHandle_ != nullptr) {
    auto csi = static_cast<esp_cam_ctlr_handle_t>(csiHandle_);
    if (csiStarted_) {
      esp_cam_ctlr_stop(csi);
      csiStarted_ = false;
    }
    if (csiEnabled_) {
      esp_cam_ctlr_disable(csi);
      csiEnabled_ = false;
    }
    esp_cam_ctlr_del(csi);
    csiHandle_ = nullptr;
  }

  sCsiIsrCtx.frameDoneSem = nullptr;
  sCsiIsrCtx.doneCount = nullptr;
  if (frameDoneSem_ != nullptr) {
    vSemaphoreDelete(static_cast<SemaphoreHandle_t>(frameDoneSem_));
    frameDoneSem_ = nullptr;
  }

  if (ispHandle_ != nullptr) {
    auto isp = static_cast<isp_proc_handle_t>(ispHandle_);
    if (ispCcmEnabled_) {
      esp_isp_ccm_disable(isp);
      ispCcmEnabled_ = false;
    }
    if (ispGammaEnabled_) {
      esp_isp_gamma_disable(isp);
      ispGammaEnabled_ = false;
    }
    if (ispDemosaicEnabled_) {
      esp_isp_demosaic_disable(isp);
      ispDemosaicEnabled_ = false;
    }
    if (ispBfEnabled_) {
      esp_isp_bf_disable(isp);
      ispBfEnabled_ = false;
    }
    if (ispEnabled_) {
      esp_isp_disable(isp);
      ispEnabled_ = false;
    }
    esp_isp_del_processor(isp);
    ispHandle_ = nullptr;
  }

  if (ppaHandle_ != nullptr) {
    ppa_unregister_client(static_cast<ppa_client_handle_t>(ppaHandle_));
    ppaHandle_ = nullptr;
  }

  if (jpegHandle_ != nullptr) {
    jpeg_del_encoder_engine(static_cast<jpeg_encoder_handle_t>(jpegHandle_));
    jpegHandle_ = nullptr;
  }

  if (xclkConfigured_) {
    ledc_stop(LEDC_LOW_SPEED_MODE, kCamLedcChannel, 0);
    ledc_timer_pause(LEDC_LOW_SPEED_MODE, kCamLedcTimer);
    ledc_timer_config_t deconf = {};
    deconf.speed_mode = LEDC_LOW_SPEED_MODE;
    deconf.timer_num = kCamLedcTimer;
    deconf.deconfigure = true;
    ledc_timer_config(&deconf);
    xclkConfigured_ = false;
  }

  if (ldoChan_ != nullptr) {
    esp_ldo_release_channel(static_cast<esp_ldo_channel_handle_t>(ldoChan_));
    ldoChan_ = nullptr;
  }

  if (captureBuf_ != nullptr) {
    heap_caps_free(captureBuf_);
    captureBuf_ = nullptr;
  }
  captureBufSize_ = 0;

  if (previewBuf_ != nullptr) {
    heap_caps_free(previewBuf_);
    previewBuf_ = nullptr;
  }
  previewBufSize_ = 0;

  if (jpgInBuf_ != nullptr) {
    heap_caps_free(jpgInBuf_);
    jpgInBuf_ = nullptr;
  }
  jpgInAllocSize_ = 0;

  if (jpgOutBuf_ != nullptr) {
    heap_caps_free(jpgOutBuf_);
    jpgOutBuf_ = nullptr;
  }
  jpgOutAllocSize_ = 0;

  running_ = false;

  if (wasActive) {
    Serial.printf("[TAB5CAM] Stopped | free_psram=%u\n",
        static_cast<unsigned>(ESP.getFreePsram()));
  }
}

void Tab5Camera::servicePendingI2c()
{
  if (!running_) {
    return;
  }
  if (pendingAeDirty_.exchange(false, std::memory_order_acq_rel)) {
    applySensorExposureAndGain(
        pendingExpLines_.load(std::memory_order_relaxed),
        pendingGainStep_.load(std::memory_order_relaxed));
  }
}

void Tab5Camera::runLightAeAwbFromRgb565(
    const uint16_t* buf,
    uint32_t w,
    uint32_t h,
    bool deferI2c)
{
  if (buf == nullptr || w < 16u || h < 9u) {
    return;
  }
  uint32_t sumR = 0;
  uint32_t sumG = 0;
  uint32_t sumB = 0;
  uint32_t samples = 0;

  const uint32_t stepX = w / 16u;
  const uint32_t stepY = h / 9u;
  for (uint32_t y = stepY / 2u; y < h; y += stepY) {
    const uint16_t* row = buf + y * w;
    for (uint32_t x = stepX / 2u; x < w; x += stepX) {
      const uint16_t px = row[x];
      const uint32_t r = ((px >> 11) & 0x1f) << 3;
      const uint32_t g = ((px >> 5) & 0x3f) << 2;
      const uint32_t b = (px & 0x1f) << 3;
      sumR += r;
      sumG += g;
      sumB += b;
      ++samples;
    }
  }
  if (samples == 0) {
    return;
  }

  const float avgR = static_cast<float>(sumR) / static_cast<float>(samples);
  const float avgG = static_cast<float>(sumG) / static_cast<float>(samples);
  const float avgB = static_cast<float>(sumB) / static_cast<float>(samples);
  const float luma = 0.299f * avgR + 0.587f * avgG + 0.114f * avgB;
  diag_.lastAvgLuma = static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, luma)));

  // Gentle indoor exposure & gain convergence (target luma 95..135)
  uint16_t nextExp = aeExpLines_;
  uint8_t nextGain = aeGainStep_;
  if (luma < 85.0f) {
    const float mult = (luma < 45.0f) ? 1.35f : 1.15f;
    const uint32_t scaled = static_cast<uint32_t>(static_cast<float>(nextExp) * mult);
    if (scaled <= kMaxExpLines) {
      nextExp = static_cast<uint16_t>(scaled);
    } else {
      nextExp = kMaxExpLines;
      if (nextGain + 1 < kGainStepCount) {
        ++nextGain;
      }
    }
  } else if (luma > 145.0f) {
    const float mult = (luma > 195.0f) ? 0.72f : 0.86f;
    if (nextGain > 0 && luma > 175.0f) {
      --nextGain;
    } else {
      const uint32_t scaled = static_cast<uint32_t>(static_cast<float>(nextExp) * mult);
      nextExp = static_cast<uint16_t>(std::max<uint32_t>(kMinExpLines, scaled));
    }
  }
  if (nextExp != aeExpLines_ || nextGain != aeGainStep_) {
    aeExpLines_ = nextExp;
    aeGainStep_ = nextGain;
    if (deferI2c) {
      pendingExpLines_.store(nextExp, std::memory_order_relaxed);
      pendingGainStep_.store(nextGain, std::memory_order_relaxed);
      pendingAeDirty_.store(true, std::memory_order_release);
    } else {
      applySensorExposureAndGain(nextExp, nextGain);
    }
  }

  // Gentle Gray-World AWB via ISP CCM
  if (ispCcmEnabled_ && luma > 25.0f && luma < 235.0f && avgR > 8.0f && avgG > 8.0f && avgB > 8.0f) {
    const float gray = (avgR + avgG + avgB) / 3.0f;
    const float tgtR = std::max(0.75f, std::min(2.0f, diag_.ccmR * (gray / avgR)));
    const float tgtG = std::max(0.75f, std::min(2.0f, diag_.ccmG * (gray / avgG)));
    const float tgtB = std::max(0.75f, std::min(2.0f, diag_.ccmB * (gray / avgB)));
    const float nextR = diag_.ccmR * 0.85f + tgtR * 0.15f;
    const float nextG = diag_.ccmG * 0.85f + tgtG * 0.15f;
    const float nextB = diag_.ccmB * 0.85f + tgtB * 0.15f;
    // Normalize green to ~1.0 to avoid overall brightness drift
    const float invG = (nextG > 0.1f) ? (1.0f / nextG) : 1.0f;
    diag_.ccmR = std::max(0.75f, std::min(2.0f, nextR * invG));
    diag_.ccmG = 1.0f;
    diag_.ccmB = std::max(0.75f, std::min(2.0f, nextB * invG));
    applyIspCcm(diag_.ccmR, diag_.ccmG, diag_.ccmB);
  }
}

void Tab5Camera::runJpegBench()
{
  if (ppaHandle_ == nullptr || jpegHandle_ == nullptr || captureBuf_ == nullptr
      || jpgInBuf_ == nullptr || jpgOutBuf_ == nullptr) {
    return;
  }

  const size_t jpgInBytes = static_cast<size_t>(kCamJpgWidth) * kCamJpgHeight * 2u;

  ppa_srm_oper_config_t srmJpg = {};
  srmJpg.in.buffer = captureBuf_;
  srmJpg.in.pic_w = kCamSrcWidth;
  srmJpg.in.pic_h = kCamSrcHeight;
  srmJpg.in.block_w = kCamJpgCropWidth;
  srmJpg.in.block_h = kCamJpgCropHeight;
  srmJpg.in.block_offset_x = 0;
  srmJpg.in.block_offset_y = (kCamSrcHeight - kCamJpgCropHeight) / 2u; // 8 px top/bottom trim
  srmJpg.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmJpg.out.buffer = jpgInBuf_;
  srmJpg.out.buffer_size = static_cast<uint32_t>(jpgInAllocSize_);
  srmJpg.out.pic_w = kCamJpgWidth;
  srmJpg.out.pic_h = kCamJpgHeight;
  srmJpg.out.block_offset_x = 0;
  srmJpg.out.block_offset_y = 0;
  srmJpg.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmJpg.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
  srmJpg.scale_x = 0.25f;
  srmJpg.scale_y = 0.25f;
  srmJpg.mirror_x = mirrorEnabled_.load(std::memory_order_relaxed);
  srmJpg.mirror_y = false;
  srmJpg.mode = PPA_TRANS_MODE_BLOCKING;

  const int64_t t0 = esp_timer_get_time();
  const esp_err_t ppaErr =
      ppa_do_scale_rotate_mirror(static_cast<ppa_client_handle_t>(ppaHandle_), &srmJpg);
  if (ppaErr != ESP_OK) {
    diag_.lastJpgOk = false;
    Serial.printf("[TAB5CAM] JPEG bench err: ppa=%d (%s)\n",
        static_cast<int>(ppaErr), esp_err_to_name(ppaErr));
    return;
  }
  esp_cache_msync(jpgInBuf_, jpgInAllocSize_,
      ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);

  jpeg_encode_cfg_t encCfg = {};
  encCfg.width = kCamJpgWidth;
  encCfg.height = kCamJpgHeight;
  encCfg.src_type = JPEG_ENCODE_IN_FORMAT_RGB565;
  encCfg.sub_sample = JPEG_DOWN_SAMPLING_YUV420;
  encCfg.image_quality = 60;

  uint32_t outSize = 0;
  const esp_err_t encErr = jpeg_encoder_process(
      static_cast<jpeg_encoder_handle_t>(jpegHandle_),
      &encCfg,
      jpgInBuf_,
      static_cast<uint32_t>(jpgInBytes),
      jpgOutBuf_,
      static_cast<uint32_t>(jpgOutAllocSize_),
      &outSize);
  const int64_t t1 = esp_timer_get_time();

  if (encErr == ESP_OK && outSize > 2) {
    // jpeg_encoder_process already invalidates the DMA output cache before returning.
    const size_t trimmed = trimJpegEoi(jpgOutBuf_, outSize);
    diag_.lastJpgOk = (trimmed > 0);
    diag_.lastJpgBytes = static_cast<uint32_t>(trimmed);
    diag_.lastJpgMs = static_cast<float>(t1 - t0) / 1000.0f;
  } else {
    diag_.lastJpgOk = false;
    Serial.printf("[TAB5CAM] JPEG bench err: enc=%d (%s) out=%lu\n",
        static_cast<int>(encErr),
        esp_err_to_name(encErr),
        static_cast<unsigned long>(outSize));
  }
}

bool Tab5Camera::pollFrame(uint32_t nowMs)
{
  (void)nowMs;
  if (!running_ || csiHandle_ == nullptr || ppaHandle_ == nullptr
      || frameDoneSem_ == nullptr || captureBuf_ == nullptr || previewBuf_ == nullptr) {
    return false;
  }

  SemaphoreHandle_t sem = static_cast<SemaphoreHandle_t>(frameDoneSem_);
  xSemaphoreTake(sem, 0);

  esp_cam_ctlr_trans_t rxTrans = {};
  rxTrans.buffer = captureBuf_;
  rxTrans.buflen = captureBufSize_;
  rxTrans.received_size = captureBufSize_;
  const esp_err_t rxErr = esp_cam_ctlr_receive(
      static_cast<esp_cam_ctlr_handle_t>(csiHandle_), &rxTrans, 100);
  if (rxErr != ESP_OK) {
    ++diag_.timeoutCount;
    if (diag_.timeoutCount == 1 || (diag_.timeoutCount % 10u) == 0u) {
      Serial.printf("[TAB5CAM] CSI queue err=%s count=%lu\n",
          esp_err_to_name(rxErr),
          static_cast<unsigned long>(diag_.timeoutCount));
      setStatusMsg("提交 MIPI-CSI 接收緩衝失敗");
    }
    return false;
  }

  if (xSemaphoreTake(sem, pdMS_TO_TICKS(400)) != pdTRUE) {
    ++diag_.timeoutCount;
    if (diag_.timeoutCount == 1 || (diag_.timeoutCount % 10u) == 0u) {
      Serial.printf("[TAB5CAM] CSI frame wait timeout count=%lu\n",
          static_cast<unsigned long>(diag_.timeoutCount));
      setStatusMsg("等待 MIPI-CSI 影格資料逾時");
    }
    return false;
  }

  ppa_srm_oper_config_t srmPreview = {};
  srmPreview.in.buffer = captureBuf_;
  srmPreview.in.pic_w = kCamSrcWidth;
  srmPreview.in.pic_h = kCamSrcHeight;
  srmPreview.in.block_w = kCamSrcWidth;
  srmPreview.in.block_h = kCamSrcHeight;
  srmPreview.in.block_offset_x = 0;
  srmPreview.in.block_offset_y = 0;
  srmPreview.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmPreview.out.buffer = previewBuf_;
  srmPreview.out.buffer_size = static_cast<uint32_t>(previewBufSize_);
  srmPreview.out.pic_w = kCamPreviewWidth;
  srmPreview.out.pic_h = kCamPreviewHeight;
  srmPreview.out.block_offset_x = 0;
  srmPreview.out.block_offset_y = 0;
  srmPreview.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmPreview.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
  srmPreview.scale_x = 0.5f;
  srmPreview.scale_y = 0.5f;
  srmPreview.mirror_x = mirrorEnabled_.load(std::memory_order_relaxed);
  srmPreview.mirror_y = false;
  srmPreview.mode = PPA_TRANS_MODE_BLOCKING;

  if (ppa_do_scale_rotate_mirror(static_cast<ppa_client_handle_t>(ppaHandle_), &srmPreview) != ESP_OK) {
    return false;
  }
  esp_cache_msync(previewBuf_, previewBufSize_,
      ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);

  ++diag_.frameCount;
  ++fpsWindowFrames_;
  diag_.psramWhileRunning = ESP.getFreePsram();
  setStatusMsg("SC202CS 前鏡頭即時串流正常");

  if ((aeCounter_++ % 5u) == 0u) {
    runLightAeAwbFromRgb565(previewBuf_, kCamPreviewWidth, kCamPreviewHeight, false);
  }

  const uint32_t tsMs = millis();
  if (static_cast<int32_t>(tsMs - lastBenchMs_) >= 500) {
    lastBenchMs_ = tsMs;
    runJpegBench();
  }

  if (static_cast<int32_t>(tsMs - fpsWindowStartMs_) >= 1000) {
    const uint32_t fpsElapsed = tsMs - fpsWindowStartMs_;
    diag_.fps = (fpsElapsed > 0)
        ? (static_cast<float>(fpsWindowFrames_) * 1000.0f) / static_cast<float>(fpsElapsed)
        : 0.0f;
    fpsWindowStartMs_ = tsMs;
    fpsWindowFrames_ = 0;
    Serial.printf(
        "[TAB5CAM] id=0x%04X fps=%.1f frames=%lu tout=%lu jpg=%luB(%.1fms,ok=%d) luma=%u exp=0x%03X gain=%u ccm=(%.2f,%.2f,%.2f) psram=%u\n",
        static_cast<unsigned>(diag_.chipId),
        diag_.fps,
        static_cast<unsigned long>(diag_.frameCount),
        static_cast<unsigned long>(diag_.timeoutCount),
        static_cast<unsigned long>(diag_.lastJpgBytes),
        diag_.lastJpgMs,
        diag_.lastJpgOk ? 1 : 0,
        static_cast<unsigned>(diag_.lastAvgLuma),
        static_cast<unsigned>(diag_.curExpLines),
        static_cast<unsigned>(diag_.curGainStep),
        diag_.ccmR,
        diag_.ccmG,
        diag_.ccmB,
        static_cast<unsigned>(diag_.psramWhileRunning));
  }

  return true;
}

bool Tab5Camera::captureStreamJpeg(
    const uint8_t*& outJpg,
    size_t& outLen,
    uint16_t* outPipRgb565,
    uint32_t& outEncodeUs)
{
  outJpg = nullptr;
  outLen = 0;
  outEncodeUs = 0;

  if (!running_ || csiHandle_ == nullptr || ppaHandle_ == nullptr || jpegHandle_ == nullptr
      || frameDoneSem_ == nullptr || captureBuf_ == nullptr || jpgInBuf_ == nullptr
      || jpgOutBuf_ == nullptr) {
    return false;
  }

  SemaphoreHandle_t sem = static_cast<SemaphoreHandle_t>(frameDoneSem_);
  xSemaphoreTake(sem, 0);

  esp_cam_ctlr_trans_t rxTrans = {};
  rxTrans.buffer = captureBuf_;
  rxTrans.buflen = captureBufSize_;
  rxTrans.received_size = captureBufSize_;
  if (esp_cam_ctlr_receive(static_cast<esp_cam_ctlr_handle_t>(csiHandle_), &rxTrans, 100) != ESP_OK) {
    ++diag_.timeoutCount;
    return false;
  }

  if (xSemaphoreTake(sem, pdMS_TO_TICKS(400)) != pdTRUE) {
    ++diag_.timeoutCount;
    return false;
  }

  const int64_t t0 = esp_timer_get_time();

  ppa_srm_oper_config_t srmJpg = {};
  srmJpg.in.buffer = captureBuf_;
  srmJpg.in.pic_w = kCamSrcWidth;
  srmJpg.in.pic_h = kCamSrcHeight;
  srmJpg.in.block_w = kCamJpgCropWidth;
  srmJpg.in.block_h = kCamJpgCropHeight;
  srmJpg.in.block_offset_x = 0;
  srmJpg.in.block_offset_y = (kCamSrcHeight - kCamJpgCropHeight) / 2u;
  srmJpg.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmJpg.out.buffer = jpgInBuf_;
  srmJpg.out.buffer_size = static_cast<uint32_t>(jpgInAllocSize_);
  srmJpg.out.pic_w = kCamJpgWidth;
  srmJpg.out.pic_h = kCamJpgHeight;
  srmJpg.out.block_offset_x = 0;
  srmJpg.out.block_offset_y = 0;
  srmJpg.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;

  srmJpg.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
  srmJpg.scale_x = 0.25f;
  srmJpg.scale_y = 0.25f;
  srmJpg.mirror_x = mirrorEnabled_.load(std::memory_order_relaxed);
  srmJpg.mirror_y = false;
  srmJpg.mode = PPA_TRANS_MODE_BLOCKING;

  if (ppa_do_scale_rotate_mirror(static_cast<ppa_client_handle_t>(ppaHandle_), &srmJpg) != ESP_OK) {
    return false;
  }
  esp_cache_msync(jpgInBuf_, jpgInAllocSize_,
      ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);

  const uint16_t* rgb320 = reinterpret_cast<const uint16_t*>(jpgInBuf_);
  if (outPipRgb565 != nullptr) {
    for (uint32_t y = 0; y < kCamPipHeight; ++y) {
      const uint16_t* srcRow = rgb320 + (y * 2u) * kCamJpgWidth;
      uint16_t* dstRow = outPipRgb565 + y * kCamPipWidth;
      for (uint32_t x = 0; x < kCamPipWidth; ++x) {
        dstRow[x] = srcRow[x * 2u];
      }
    }
  }

  ++diag_.frameCount;
  if ((aeCounter_++ % 5u) == 0u) {
    // Runs inside Core 0 stream task: defer SC202CS M5.In_I2C register writes to Core 1.
    runLightAeAwbFromRgb565(rgb320, kCamJpgWidth, kCamJpgHeight, true);
  }

  jpeg_encode_cfg_t encCfg = {};
  encCfg.width = kCamJpgWidth;
  encCfg.height = kCamJpgHeight;
  encCfg.src_type = JPEG_ENCODE_IN_FORMAT_RGB565;
  encCfg.sub_sample = JPEG_DOWN_SAMPLING_YUV420;
  encCfg.image_quality = 60;

  uint32_t outSize = 0;
  const size_t jpgInBytes = static_cast<size_t>(kCamJpgWidth) * kCamJpgHeight * 2u;
  const esp_err_t encErr = jpeg_encoder_process(
      static_cast<jpeg_encoder_handle_t>(jpegHandle_),
      &encCfg,
      jpgInBuf_,
      static_cast<uint32_t>(jpgInBytes),
      jpgOutBuf_,
      static_cast<uint32_t>(jpgOutAllocSize_),
      &outSize);
  const int64_t t1 = esp_timer_get_time();
  outEncodeUs = static_cast<uint32_t>(t1 > t0 ? (t1 - t0) : 0);

  if (encErr != ESP_OK || outSize < 4) {
    diag_.lastJpgOk = false;
    return false;
  }

  const size_t trimmed = trimJpegEoi(jpgOutBuf_, outSize);
  if (!firstJpegLogged_) {
    firstJpegLogged_ = true;
    Serial.printf("[TAB5CAM] Stream JPEG first: raw=%lu trimmed=%u tail=%02X%02X\n",
        static_cast<unsigned long>(outSize),
        static_cast<unsigned>(trimmed),
        static_cast<unsigned>(jpgOutBuf_[outSize - 2]),
        static_cast<unsigned>(jpgOutBuf_[outSize - 1]));
  }

  if (trimmed == 0 || trimmed > 32768u) {
    diag_.lastJpgOk = false;
    return false;
  }

  diag_.lastJpgOk = true;
  diag_.lastJpgBytes = static_cast<uint32_t>(trimmed);
  diag_.lastJpgMs = static_cast<float>(outEncodeUs) / 1000.0f;
  outJpg = jpgOutBuf_;
  outLen = trimmed;
  return true;
}

} // namespace intercom
