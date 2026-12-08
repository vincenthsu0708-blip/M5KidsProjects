/**
 * @file ui_lvgl.cpp
 * @brief LVGL 9.2.2 display/touch bridge and Now Playing UI for M5Stack CoreS3.
 */

#include "ui_lvgl.h"

#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

constexpr uint32_t kLvglBufLines = 24;
constexpr uint32_t kBannerMessageHoldMs = 1400;
constexpr uint32_t kVolExpandHoldMs = 450;
constexpr uint32_t kEqStepIntervalMs = 60;

constexpr int kAlbumX = 12;
constexpr int kAlbumY = 36;
constexpr int kAlbumSize = 116;

constexpr uint8_t kEqBarCount = 5;
constexpr uint8_t kEqWaveTable[16][kEqBarCount] = {
    { 12, 24, 32, 18, 10 },
    { 18, 30, 22, 26, 14 },
    { 26, 18, 28, 34, 20 },
    { 30, 14, 20, 26, 28 },
    { 22, 28, 14, 18, 32 },
    { 14, 34, 24, 12, 24 },
    { 10, 22, 34, 24, 16 },
    { 20, 14, 26, 30, 12 },
    { 28, 20, 16, 22, 26 },
    { 34, 28, 12, 14, 30 },
    { 24, 32, 20, 28, 20 },
    { 16, 22, 30, 32, 14 },
    { 12, 16, 24, 20, 24 },
    { 20, 26, 18, 14, 34 },
    { 28, 32, 26, 20, 22 },
    { 18, 20, 28, 28, 14 }
};

lv_color16_t* g_buf1 = nullptr;
lv_color16_t* g_buf2 = nullptr;

// Top minimal bar
lv_obj_t* g_pillBle = nullptr;
lv_obj_t* g_dotBle = nullptr;
lv_obj_t* g_lblBle = nullptr;

lv_obj_t* g_pillGp = nullptr;
lv_obj_t* g_lblGp = nullptr;

lv_obj_t* g_btnSettings = nullptr;
lv_obj_t* g_lblChargeIcon = nullptr;
lv_obj_t* g_battBody = nullptr;
lv_obj_t* g_battCap = nullptr;
lv_obj_t* g_battFill = nullptr;
lv_obj_t* g_lblBatt = nullptr;

// Left album stage (reserved for Next Step 3D / Cover Art)
lv_obj_t* g_cardAlbum = nullptr;
lv_obj_t* g_lblAlbumIcon = nullptr;
lv_obj_t* g_eqBars[kEqBarCount] = {};
uint8_t g_eqCurrentH[kEqBarCount] = { 5, 5, 5, 5, 5 };

// Right metadata slot
lv_obj_t* g_lblTitle = nullptr;
lv_obj_t* g_lblSubtitle = nullptr;

// Transport controls
lv_obj_t* g_btnPrev = nullptr;
lv_obj_t* g_btnPlay = nullptr;
lv_obj_t* g_lblPlayIcon = nullptr;
lv_obj_t* g_btnNext = nullptr;

// Bottom volume area
lv_obj_t* g_btnVolDown = nullptr;
lv_obj_t* g_lblVolStep = nullptr;
lv_obj_t* g_lblVolUncal = nullptr;
lv_obj_t* g_barVolume = nullptr;
lv_obj_t* g_btnVolUp = nullptr;
lv_obj_t* g_btnMute = nullptr;

// Bottom hint & unbond countdown bar
lv_obj_t* g_lblHint = nullptr;
lv_obj_t* g_barUnbond = nullptr;

// Settings overlay modal
lv_obj_t* g_settingsScrim = nullptr;
lv_obj_t* g_btnModePhone = nullptr;
lv_obj_t* g_btnModeR7 = nullptr;
lv_obj_t* g_btnJump[3] = {};
lv_obj_t* g_btnSetVol = nullptr;
lv_obj_t* g_lblSetVol = nullptr;
lv_obj_t* g_lblBrightPct = nullptr;
lv_obj_t* g_barBrightness = nullptr;
lv_obj_t* g_btnSleep[4] = {};

// Touch Numeric Keypad overlay modal
lv_obj_t* g_numpadScrim = nullptr;
lv_obj_t* g_lblNumpadTitle = nullptr;
lv_obj_t* g_lblNumpadVal = nullptr;

UiCallbacks g_cb = {};
uint8_t g_cachedBrightness = 80;
uint16_t g_cachedSleepSec = app_cfg::kDefaultScreenSleepSec;
VolumeSpeedMode g_cachedMode = VolumeSpeedMode::FiioR7;
uint8_t g_cachedVolJump = 1;
uint8_t g_cachedMaxSteps = 120;
bool g_cachedVolCal = false;
uint8_t g_cachedVolStep = 0;
bool g_swallowTouch = false;

char g_numpadBuf[8] = {};
uint8_t g_numpadLen = 0;

uint32_t lvTickCb() {
    return millis();
}

void dispFlushCb(lv_display_t* disp, const lv_area_t* area, uint8_t* pxMap) {
    const uint32_t w = static_cast<uint32_t>(area->x2 - area->x1 + 1);
    const uint32_t h = static_cast<uint32_t>(area->y2 - area->y1 + 1);

    M5.Display.startWrite();
    M5.Display.setAddrWindow(area->x1, area->y1, w, h);
    M5.Display.pushPixels(reinterpret_cast<uint16_t*>(pxMap), w * h, true);
    M5.Display.endWrite();

    lv_display_flush_ready(disp);
}

void touchReadCb(lv_indev_t* indev, lv_indev_data_t* data) {
    (void)indev;
    if (g_swallowTouch) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    const auto detail = M5.Touch.getDetail();
    if (detail.isPressed()) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = detail.x;
        data->point.y = detail.y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

void animSetXCb(void* var, int32_t v) {
    lv_obj_set_x(static_cast<lv_obj_t*>(var), v);
}

void styleChoiceButton(lv_obj_t* btn, bool active, uint32_t activeHex = 0xFA243C) {
    if (btn == nullptr) {
        return;
    }
    if (active) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(activeHex), 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFDA4AF), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x1E293B), 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0x475569), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    }
}

void syncSettingsModalWidgets() {
    styleChoiceButton(g_btnModePhone, g_cachedMode == VolumeSpeedMode::Phone, 0x0284C7);
    styleChoiceButton(g_btnModeR7, g_cachedMode == VolumeSpeedMode::FiioR7, 0x7C3AED);

    const uint8_t jumpVals[3] = { 1, 3, 5 };
    for (int i = 0; i < 3; ++i) {
        styleChoiceButton(g_btnJump[i], g_cachedVolJump == jumpVals[i], 0xFA243C);
    }

    if (g_lblSetVol != nullptr) {
        char volBuf[24];
        snprintf(volBuf, sizeof(volBuf), "%s: %u / %u",
                 g_cachedVolCal ? "Set" : "Def",
                 static_cast<unsigned>(g_cachedVolStep),
                 static_cast<unsigned>(g_cachedMaxSteps));
        lv_label_set_text(g_lblSetVol, volBuf);
    }

    if (g_barBrightness != nullptr) {
        lv_bar_set_value(g_barBrightness, g_cachedBrightness, LV_ANIM_OFF);
    }
    if (g_lblBrightPct != nullptr) {
        char buf[12];
        snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(g_cachedBrightness));
        lv_label_set_text(g_lblBrightPct, buf);
    }

    for (int i = 0; i < 4; ++i) {
        styleChoiceButton(g_btnSleep[i], g_cachedSleepSec == app_cfg::kScreenSleepOptionsSec[i], 0x0284C7);
    }
}

void syncNumpadDisplay() {
    if (g_lblNumpadTitle != nullptr) {
        char tbuf[24];
        snprintf(tbuf, sizeof(tbuf), "Set Vol (0-%u)", static_cast<unsigned>(g_cachedMaxSteps));
        lv_label_set_text(g_lblNumpadTitle, tbuf);
    }
    if (g_lblNumpadVal != nullptr) {
        lv_label_set_text(g_lblNumpadVal, (g_numpadLen > 0) ? g_numpadBuf : "_");
    }
}

void applyNewBrightness(uint8_t val) {
    if (val < 10) {
        val = 10;
    } else if (val > 100) {
        val = 100;
    }
    g_cachedBrightness = val;
    syncSettingsModalWidgets();
    if (g_cb.onBrightnessChange != nullptr) {
        g_cb.onBrightnessChange(val);
    }
}

void onMediaBtnShortClicked(lv_event_t* e) {
    if (g_cb.onAction == nullptr) {
        return;
    }
    const uintptr_t raw = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    g_cb.onAction(static_cast<MediaAction>(raw));
}

void onPlayLongPressed(lv_event_t* e) {
    (void)e;
    if (g_cb.onPlaySync != nullptr) {
        g_cb.onPlaySync();
    }
}

void onSettingsOpenClicked(lv_event_t* e) {
    (void)e;
    if (g_settingsScrim != nullptr) {
        syncSettingsModalWidgets();
        lv_obj_clear_flag(g_settingsScrim, LV_OBJ_FLAG_HIDDEN);
    }
}

void onSettingsCloseClicked(lv_event_t* e) {
    (void)e;
    if (g_settingsScrim != nullptr) {
        lv_obj_add_flag(g_settingsScrim, LV_OBJ_FLAG_HIDDEN);
    }
}

void onModeClicked(lv_event_t* e) {
    const VolumeSpeedMode mode = static_cast<VolumeSpeedMode>(
        reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    g_cachedMode = mode;
    g_cachedMaxSteps = (mode == VolumeSpeedMode::FiioR7) ? 120 : 15;
    g_cachedVolCal = false;
    g_cachedVolStep = (mode == VolumeSpeedMode::FiioR7) ? 60 : 8;
    syncSettingsModalWidgets();
    if (g_cb.onSpeedModeChange != nullptr) {
        g_cb.onSpeedModeChange(mode);
    }
}

void onVolJumpClicked(lv_event_t* e) {
    const uint8_t jump = static_cast<uint8_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    g_cachedVolJump = jump;
    syncSettingsModalWidgets();
    if (g_cb.onVolJumpChange != nullptr) {
        g_cb.onVolJumpChange(jump);
    }
}

void onOpenNumpadClicked(lv_event_t* e) {
    (void)e;
    g_numpadLen = 0;
    g_numpadBuf[0] = '\0';
    syncNumpadDisplay();
    if (g_numpadScrim != nullptr) {
        lv_obj_clear_flag(g_numpadScrim, LV_OBJ_FLAG_HIDDEN);
    }
}

void onClearVolCalClicked(lv_event_t* e) {
    (void)e;
    g_cachedVolCal = false;
    g_cachedVolStep = (g_cachedMode == VolumeSpeedMode::FiioR7) ? 60 : 8;
    syncSettingsModalWidgets();
    if (g_cb.onVolManualSet != nullptr) {
        g_cb.onVolManualSet(false, 0);
    }
}

void onNumpadCloseClicked(lv_event_t* e) {
    (void)e;
    if (g_numpadScrim != nullptr) {
        lv_obj_add_flag(g_numpadScrim, LV_OBJ_FLAG_HIDDEN);
    }
}

void onNumpadDigitClicked(lv_event_t* e) {
    const char digit = static_cast<char>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    if (g_numpadLen >= 3) {
        return;
    }
    if (g_numpadLen == 1 && g_numpadBuf[0] == '0') {
        g_numpadBuf[0] = digit;
    } else {
        g_numpadBuf[g_numpadLen++] = digit;
        g_numpadBuf[g_numpadLen] = '\0';
    }
    syncNumpadDisplay();
}

void onNumpadDelClicked(lv_event_t* e) {
    (void)e;
    if (g_numpadLen > 0) {
        g_numpadBuf[--g_numpadLen] = '\0';
    }
    syncNumpadDisplay();
}

void onNumpadOkClicked(lv_event_t* e) {
    (void)e;
    if (g_numpadLen > 0) {
        long parsed = strtol(g_numpadBuf, nullptr, 10);
        if (parsed < 0) {
            parsed = 0;
        }
        if (parsed > static_cast<long>(g_cachedMaxSteps)) {
            parsed = static_cast<long>(g_cachedMaxSteps);
        }
        g_cachedVolCal = true;
        g_cachedVolStep = static_cast<uint8_t>(parsed);
        syncSettingsModalWidgets();
        if (g_cb.onVolManualSet != nullptr) {
            g_cb.onVolManualSet(true, g_cachedVolStep);
        }
    }
    if (g_numpadScrim != nullptr) {
        lv_obj_add_flag(g_numpadScrim, LV_OBJ_FLAG_HIDDEN);
    }
}

void onBrightDeltaClicked(lv_event_t* e) {
    const int delta = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    int next = static_cast<int>(g_cachedBrightness) + delta;
    if (next < 10) {
        next = 10;
    } else if (next > 100) {
        next = 100;
    }
    applyNewBrightness(static_cast<uint8_t>(next));
}

void onSleepOptionClicked(lv_event_t* e) {
    const uint16_t sleepSec = static_cast<uint16_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    g_cachedSleepSec = sleepSec;
    syncSettingsModalWidgets();
    if (g_cb.onScreenSleepChange != nullptr) {
        g_cb.onScreenSleepChange(sleepSec);
    }
}

lv_obj_t* buttonForAction(MediaAction action) {
    switch (action) {
        case MediaAction::PrevTrack: return g_btnPrev;
        case MediaAction::PlayPause: return g_btnPlay;
        case MediaAction::NextTrack: return g_btnNext;
        case MediaAction::VolDown:   return g_btnVolDown;
        case MediaAction::Mute:      return g_btnMute;
        case MediaAction::VolUp:     return g_btnVolUp;
        case MediaAction::None:
        default:                     return nullptr;
    }
}

void styleTransportButton(lv_obj_t* btn, bool isHero, bool highlighted, bool mutedActive) {
    if (btn == nullptr) {
        return;
    }
    if (isHero) {
        lv_obj_set_style_bg_color(btn, highlighted ? lv_color_hex(0xFECDD3) : lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(btn, highlighted ? 2 : 0, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFA243C), 0);
        return;
    }

    if (highlighted) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xFA243C), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_80, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFDA4AF), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    } else if (mutedActive) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xE11D48), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_80, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFDA4AF), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_10, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_20, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    }
}

lv_obj_t* createCircleIconButton(lv_obj_t* parent, int x, int y, int size,
                                 const char* symbol, const lv_font_t* font,
                                 MediaAction action) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    styleTransportButton(btn, false, false, false);

    lv_obj_set_style_bg_color(btn, lv_color_hex(0xFA243C), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, LV_STATE_PRESSED);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, symbol);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xF8FAFC), 0);
    lv_obj_center(lbl);

    lv_obj_add_event_cb(btn, onMediaBtnShortClicked, LV_EVENT_SHORT_CLICKED,
                        reinterpret_cast<void*>(static_cast<uintptr_t>(action)));
    return btn;
}

lv_obj_t* createModalButton(lv_obj_t* parent, int x, int y, int w, int h,
                            const char* text, const lv_font_t* font,
                            lv_event_cb_t cb, void* userData, lv_obj_t** outLabel = nullptr) {
    lv_obj_t* btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_radius(btn, 8, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    styleChoiceButton(btn, false);
    if (cb != nullptr) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, userData);
    }

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xF8FAFC), 0);
    lv_obj_center(lbl);
    if (outLabel != nullptr) {
        *outLabel = lbl;
    }
    return btn;
}

} // namespace

bool UiLvgl::begin(const UiCallbacks& callbacks) {
    callbacks_ = callbacks;
    g_cb = callbacks;

    lv_init();
    lv_tick_set_cb(lvTickCb);

    const size_t bufBytes = static_cast<size_t>(app_cfg::kScreenWidth) * kLvglBufLines * sizeof(lv_color16_t);
    g_buf1 = static_cast<lv_color16_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    g_buf2 = static_cast<lv_color16_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (g_buf1 == nullptr) {
        g_buf1 = static_cast<lv_color16_t*>(malloc(bufBytes));
    }
    if (g_buf2 == nullptr) {
        g_buf2 = static_cast<lv_color16_t*>(malloc(bufBytes));
    }
    if (g_buf1 == nullptr) {
        Serial.println("[UI] Failed to allocate LVGL draw buffer!");
        return false;
    }

    lv_display_t* disp = lv_display_create(app_cfg::kScreenWidth, app_cfg::kScreenHeight);
    lv_display_set_buffers(disp, g_buf1, g_buf2, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, dispFlushCb);

    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touchReadCb);

    buildUi();
    return true;
}

void UiLvgl::buildUi() {
    lv_obj_t* scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x2C0A18), 0);
    lv_obj_set_style_bg_grad_color(scr, lv_color_hex(0x0E0D14), 0);
    lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // 1. Top Minimal Status Bar (y = 0..32)
    g_pillBle = lv_obj_create(scr);
    lv_obj_set_pos(g_pillBle, 8, 5);
    lv_obj_set_size(g_pillBle, 58, 22);
    lv_obj_set_style_radius(g_pillBle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_pillBle, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(g_pillBle, LV_OPA_10, 0);
    lv_obj_set_style_border_width(g_pillBle, 0, 0);
    lv_obj_set_style_pad_all(g_pillBle, 0, 0);
    lv_obj_clear_flag(g_pillBle, LV_OBJ_FLAG_SCROLLABLE);

    g_dotBle = lv_obj_create(g_pillBle);
    lv_obj_set_pos(g_dotBle, 7, 7);
    lv_obj_set_size(g_dotBle, 8, 8);
    lv_obj_set_style_radius(g_dotBle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(g_dotBle, 0, 0);
    lv_obj_set_style_pad_all(g_dotBle, 0, 0);

    g_lblBle = lv_label_create(g_pillBle);
    lv_obj_set_pos(g_lblBle, 18, 4);
    lv_obj_set_style_text_font(g_lblBle, &lv_font_montserrat_12, 0);
    lv_label_set_text(g_lblBle, "WAIT");

    g_pillGp = lv_obj_create(scr);
    lv_obj_set_pos(g_pillGp, 70, 5);
    lv_obj_set_size(g_pillGp, 48, 22);
    lv_obj_set_style_radius(g_pillGp, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_pillGp, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(g_pillGp, LV_OPA_10, 0);
    lv_obj_set_style_border_width(g_pillGp, 0, 0);
    lv_obj_set_style_pad_all(g_pillGp, 0, 0);
    lv_obj_clear_flag(g_pillGp, LV_OBJ_FLAG_SCROLLABLE);

    g_lblGp = lv_label_create(g_pillGp);
    lv_obj_set_style_text_font(g_lblGp, &lv_font_montserrat_12, 0);
    lv_obj_center(g_lblGp);

    // Enlarged Settings gear icon + tightly aligned Battery group on the right
    g_btnSettings = lv_btn_create(scr);
    lv_obj_set_pos(g_btnSettings, 196, 2);
    lv_obj_set_size(g_btnSettings, 28, 28);
    lv_obj_set_style_radius(g_btnSettings, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(g_btnSettings, 0, 0);
    lv_obj_set_style_pad_all(g_btnSettings, 0, 0);
    lv_obj_set_style_bg_color(g_btnSettings, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(g_btnSettings, LV_OPA_10, 0);
    lv_obj_set_style_border_color(g_btnSettings, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(g_btnSettings, LV_OPA_20, 0);
    lv_obj_set_style_border_width(g_btnSettings, 1, 0);
    lv_obj_set_style_bg_color(g_btnSettings, lv_color_hex(0xFA243C), LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(g_btnSettings, 6);
    lv_obj_add_event_cb(g_btnSettings, onSettingsOpenClicked, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* lblGear = lv_label_create(g_btnSettings);
    lv_label_set_text(lblGear, LV_SYMBOL_SETTINGS);
    lv_obj_set_style_text_font(lblGear, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lblGear, lv_color_hex(0xF8FAFC), 0);
    lv_obj_center(lblGear);

    // Battery group tightly flush next to % text (x = 232..312)
    g_lblChargeIcon = lv_label_create(scr);
    lv_obj_set_pos(g_lblChargeIcon, 232, 8);
    lv_obj_set_size(g_lblChargeIcon, 12, 16);
    lv_obj_set_style_text_font(g_lblChargeIcon, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblChargeIcon, lv_color_hex(0x4ADE80), 0);
    lv_label_set_text(g_lblChargeIcon, LV_SYMBOL_CHARGE);
    lv_obj_add_flag(g_lblChargeIcon, LV_OBJ_FLAG_HIDDEN);

    g_battBody = lv_obj_create(scr);
    lv_obj_set_pos(g_battBody, 245, 9);
    lv_obj_set_size(g_battBody, 24, 12);
    lv_obj_set_style_radius(g_battBody, 3, 0);
    lv_obj_set_style_bg_color(g_battBody, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(g_battBody, LV_OPA_10, 0);
    lv_obj_set_style_border_color(g_battBody, lv_color_hex(0xCBD5E1), 0);
    lv_obj_set_style_border_width(g_battBody, 1, 0);
    lv_obj_set_style_pad_all(g_battBody, 0, 0);
    lv_obj_clear_flag(g_battBody, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    g_battFill = lv_obj_create(g_battBody);
    lv_obj_set_pos(g_battFill, 2, 2);
    lv_obj_set_size(g_battFill, 18, 6);
    lv_obj_set_style_radius(g_battFill, 1, 0);
    lv_obj_set_style_bg_color(g_battFill, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_bg_opa(g_battFill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_battFill, 0, 0);
    lv_obj_set_style_pad_all(g_battFill, 0, 0);
    lv_obj_clear_flag(g_battFill, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    g_battCap = lv_obj_create(scr);
    lv_obj_set_pos(g_battCap, 269, 12);
    lv_obj_set_size(g_battCap, 2, 6);
    lv_obj_set_style_radius(g_battCap, 1, 0);
    lv_obj_set_style_bg_color(g_battCap, lv_color_hex(0xCBD5E1), 0);
    lv_obj_set_style_bg_opa(g_battCap, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_battCap, 0, 0);
    lv_obj_set_style_pad_all(g_battCap, 0, 0);
    lv_obj_clear_flag(g_battCap, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    g_lblBatt = lv_label_create(scr);
    lv_obj_set_pos(g_lblBatt, 274, 8);
    lv_obj_set_size(g_lblBatt, 38, 16);
    lv_obj_set_style_text_font(g_lblBatt, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblBatt, lv_color_hex(0xCBD5E1), 0);
    lv_obj_set_style_text_align(g_lblBatt, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(g_lblBatt, "100%");

    // 2. Left Album Art Stage (reserved for Next Step 3D / Cover Art)
    g_cardAlbum = lv_obj_create(scr);
    lv_obj_set_pos(g_cardAlbum, kAlbumX, kAlbumY);
    lv_obj_set_size(g_cardAlbum, kAlbumSize, kAlbumSize);
    lv_obj_set_style_radius(g_cardAlbum, 16, 0);
    lv_obj_set_style_bg_color(g_cardAlbum, lv_color_hex(0xFA243C), 0);
    lv_obj_set_style_bg_grad_color(g_cardAlbum, lv_color_hex(0x4C1D4F), 0);
    lv_obj_set_style_bg_grad_dir(g_cardAlbum, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_color(g_cardAlbum, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(g_cardAlbum, LV_OPA_20, 0);
    lv_obj_set_style_border_width(g_cardAlbum, 1, 0);
    lv_obj_set_style_shadow_width(g_cardAlbum, 18, 0);
    lv_obj_set_style_shadow_color(g_cardAlbum, lv_color_hex(0xFA243C), 0);
    lv_obj_set_style_shadow_opa(g_cardAlbum, LV_OPA_30, 0);
    lv_obj_set_style_pad_all(g_cardAlbum, 0, 0);
    lv_obj_clear_flag(g_cardAlbum, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* ringOuter = lv_obj_create(g_cardAlbum);
    lv_obj_set_pos(ringOuter, 22, 12);
    lv_obj_set_size(ringOuter, 72, 72);
    lv_obj_set_style_radius(ringOuter, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ringOuter, LV_OPA_10, 0);
    lv_obj_set_style_bg_color(ringOuter, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_color(ringOuter, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(ringOuter, LV_OPA_20, 0);
    lv_obj_set_style_border_width(ringOuter, 1, 0);
    lv_obj_clear_flag(ringOuter, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    lv_obj_t* discHub = lv_obj_create(g_cardAlbum);
    lv_obj_set_pos(discHub, 38, 28);
    lv_obj_set_size(discHub, 40, 40);
    lv_obj_set_style_radius(discHub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(discHub, lv_color_hex(0x111827), 0);
    lv_obj_set_style_bg_opa(discHub, LV_OPA_50, 0);
    lv_obj_set_style_border_color(discHub, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(discHub, LV_OPA_30, 0);
    lv_obj_set_style_border_width(discHub, 1, 0);
    lv_obj_clear_flag(discHub, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    g_lblAlbumIcon = lv_label_create(discHub);
    lv_label_set_text(g_lblAlbumIcon, LV_SYMBOL_AUDIO);
    lv_obj_set_style_text_font(g_lblAlbumIcon, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_lblAlbumIcon, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(g_lblAlbumIcon);

    const int barBaseX = 28;
    const int barGap = 13;
    const int barBottomY = 108;
    for (uint8_t i = 0; i < kEqBarCount; ++i) {
        lv_obj_t* bar = lv_obj_create(g_cardAlbum);
        lv_obj_set_pos(bar, barBaseX + i * barGap, barBottomY - 5);
        lv_obj_set_size(bar, 7, 5);
        lv_obj_set_style_radius(bar, 3, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_80, 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        lv_obj_clear_flag(bar, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
        g_eqBars[i] = bar;
    }

    // 3. Right Metadata Slot (y = 38..88)
    g_lblTitle = lv_label_create(scr);
    lv_obj_set_pos(g_lblTitle, 140, 38);
    lv_obj_set_width(g_lblTitle, 170);
    lv_label_set_long_mode(g_lblTitle, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(g_lblTitle, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_lblTitle, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(g_lblTitle, "Now Playing");

    g_lblSubtitle = lv_label_create(scr);
    lv_obj_set_pos(g_lblSubtitle, 140, 66);
    lv_obj_set_width(g_lblSubtitle, 170);
    lv_label_set_long_mode(g_lblSubtitle, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(g_lblSubtitle, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblSubtitle, lv_color_hex(0x94A3B8), 0);
    lv_label_set_text(g_lblSubtitle, "Paused · BLE HID");

    // 4. Right Transport Row (Prev, Merged Hero Play/Pause, Next)
    g_btnPrev = createCircleIconButton(scr, 140, 104, 44, LV_SYMBOL_PREV, &lv_font_montserrat_16,
                                       MediaAction::PrevTrack);

    g_btnPlay = lv_btn_create(scr);
    lv_obj_set_pos(g_btnPlay, 194, 94);
    lv_obj_set_size(g_btnPlay, 62, 62);
    lv_obj_set_style_radius(g_btnPlay, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(g_btnPlay, 16, 0);
    lv_obj_set_style_shadow_color(g_btnPlay, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_shadow_opa(g_btnPlay, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(g_btnPlay, 0, 0);
    styleTransportButton(g_btnPlay, true, false, false);
    lv_obj_set_style_bg_color(g_btnPlay, lv_color_hex(0xE2E8F0), LV_STATE_PRESSED);

    g_lblPlayIcon = lv_label_create(g_btnPlay);
    lv_label_set_text(g_lblPlayIcon, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(g_lblPlayIcon, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(g_lblPlayIcon, lv_color_hex(0x111827), 0);
    lv_obj_center(g_lblPlayIcon);

    lv_obj_add_event_cb(g_btnPlay, onMediaBtnShortClicked, LV_EVENT_SHORT_CLICKED,
                        reinterpret_cast<void*>(static_cast<uintptr_t>(MediaAction::PlayPause)));
    lv_obj_add_event_cb(g_btnPlay, onPlayLongPressed, LV_EVENT_LONG_PRESSED, nullptr);

    g_btnNext = createCircleIconButton(scr, 266, 104, 44, LV_SYMBOL_NEXT, &lv_font_montserrat_16,
                                       MediaAction::NextTrack);

    // 5. Bottom Volume Area (y = 166..212) — starts at midpoint default, updates live on key-in
    g_btnVolDown = createCircleIconButton(scr, 10, 174, 36, LV_SYMBOL_VOLUME_MID, &lv_font_montserrat_14,
                                          MediaAction::VolDown);

    g_lblVolStep = lv_label_create(scr);
    lv_obj_set_pos(g_lblVolStep, 52, 166);
    lv_obj_set_size(g_lblVolStep, 176, 16);
    lv_obj_set_style_text_font(g_lblVolStep, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblVolStep, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_text_align(g_lblVolStep, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(g_lblVolStep, "VOL 60 / 120");

    g_barVolume = lv_bar_create(scr);
    lv_obj_set_pos(g_barVolume, 52, 187);
    lv_obj_set_size(g_barVolume, 176, 10);
    lv_bar_set_range(g_barVolume, 0, 100);
    lv_bar_set_value(g_barVolume, 50, LV_ANIM_OFF);
    lv_obj_set_style_radius(g_barVolume, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(g_barVolume, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_barVolume, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_barVolume, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_barVolume, lv_color_hex(0xFFFFFF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_barVolume, LV_OPA_COVER, LV_PART_INDICATOR);

    g_btnVolUp = createCircleIconButton(scr, 234, 174, 36, LV_SYMBOL_VOLUME_MAX, &lv_font_montserrat_14,
                                        MediaAction::VolUp);
    g_btnMute = createCircleIconButton(scr, 275, 174, 36, LV_SYMBOL_MUTE, &lv_font_montserrat_14,
                                       MediaAction::Mute);

    // 6. Bottom Hint Strip & Unbond Progress Bar
    g_lblHint = lv_label_create(scr);
    lv_obj_set_pos(g_lblHint, 10, 218);
    lv_obj_set_size(g_lblHint, 300, 16);
    lv_obj_set_style_text_font(g_lblHint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblHint, lv_color_hex(0x64748B), 0);
    lv_obj_set_style_text_align(g_lblHint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(g_lblHint, "Hold Play:Sync  D-Pad:Vol/Trk  S+S:Unbond");

    g_barUnbond = lv_bar_create(scr);
    lv_obj_set_pos(g_barUnbond, 12, 223);
    lv_obj_set_size(g_barUnbond, 296, 6);
    lv_bar_set_range(g_barUnbond, 0, 100);
    lv_bar_set_value(g_barUnbond, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(g_barUnbond, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(g_barUnbond, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_barUnbond, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_barUnbond, lv_color_hex(0xEF4444), LV_PART_INDICATOR);
    lv_obj_add_flag(g_barUnbond, LV_OBJ_FLAG_HIDDEN);

    // 7. Settings & Numeric Keypad Modals
    buildSettingsOverlay(scr);
    buildNumpadOverlay(scr);
}

void UiLvgl::buildSettingsOverlay(void* scrPtr) {
    lv_obj_t* scr = static_cast<lv_obj_t*>(scrPtr);

    g_settingsScrim = lv_obj_create(scr);
    lv_obj_set_pos(g_settingsScrim, 0, 0);
    lv_obj_set_size(g_settingsScrim, app_cfg::kScreenWidth, app_cfg::kScreenHeight);
    lv_obj_set_style_bg_color(g_settingsScrim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_settingsScrim, LV_OPA_70, 0);
    lv_obj_set_style_border_width(g_settingsScrim, 0, 0);
    lv_obj_set_style_pad_all(g_settingsScrim, 0, 0);
    lv_obj_clear_flag(g_settingsScrim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_settingsScrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_settingsScrim, onSettingsCloseClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_flag(g_settingsScrim, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* card = lv_obj_create(g_settingsScrim);
    lv_obj_set_pos(card, 14, 8);
    lv_obj_set_size(card, 292, 224);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x161B22), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* lblTitle = lv_label_create(card);
    lv_obj_set_pos(lblTitle, 14, 10);
    lv_obj_set_style_text_font(lblTitle, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lblTitle, lv_color_hex(0xF8FAFC), 0);
    lv_label_set_text(lblTitle, LV_SYMBOL_SETTINGS "  Settings");

    createModalButton(card, 254, 6, 28, 26, LV_SYMBOL_CLOSE, &lv_font_montserrat_12,
                      onSettingsCloseClicked, nullptr);

    auto makeRowLabel = [&](int y, const char* txt) {
        lv_obj_t* l = lv_label_create(card);
        lv_obj_set_pos(l, 14, y);
        lv_obj_set_size(l, 50, 16);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x94A3B8), 0);
        lv_label_set_text(l, txt);
    };

    // Row 1: Target Mode (Phone 15 / R7 120)
    makeRowLabel(45, "Mode");
    g_btnModePhone = createModalButton(card, 68, 38, 100, 28, "PHONE (15)", &lv_font_montserrat_12,
                                       onModeClicked,
                                       reinterpret_cast<void*>(static_cast<uintptr_t>(VolumeSpeedMode::Phone)));
    g_btnModeR7 = createModalButton(card, 174, 38, 104, 28, "R7 (120)", &lv_font_montserrat_12,
                                    onModeClicked,
                                    reinterpret_cast<void*>(static_cast<uintptr_t>(VolumeSpeedMode::FiioR7)));

    // Row 2: Volume step per click (+1 / +3 / +5)
    makeRowLabel(81, "Step");
    const char* jumpLabels[3] = { "+1", "+3", "+5" };
    const uint8_t jumpVals[3] = { 1, 3, 5 };
    for (int i = 0; i < 3; ++i) {
        g_btnJump[i] = createModalButton(card, 68 + i * 72, 74, 66, 28, jumpLabels[i], &lv_font_montserrat_12,
                                         onVolJumpClicked,
                                         reinterpret_cast<void*>(static_cast<uintptr_t>(jumpVals[i])));
    }

    // Row 3: Manual Volume Input (opens Numeric Keypad) + Clear
    makeRowLabel(117, "Vol");
    g_btnSetVol = createModalButton(card, 68, 110, 150, 28, "Def: 60 / 120", &lv_font_montserrat_12,
                                    onOpenNumpadClicked, nullptr, &g_lblSetVol);
    createModalButton(card, 224, 110, 54, 28, "CLR", &lv_font_montserrat_12,
                      onClearVolCalClicked, nullptr);

    // Row 4: Brightness (-10% / bar / +10% / %)
    makeRowLabel(153, "Bright");
    lv_obj_t* btnBriMinus = createModalButton(card, 68, 146, 34, 28, LV_SYMBOL_MINUS, &lv_font_montserrat_12,
                                              onBrightDeltaClicked, reinterpret_cast<void*>(static_cast<intptr_t>(-10)));
    lv_obj_set_ext_click_area(btnBriMinus, 4);

    g_barBrightness = lv_bar_create(card);
    lv_obj_set_pos(g_barBrightness, 108, 154);
    lv_obj_set_size(g_barBrightness, 86, 12);
    lv_bar_set_range(g_barBrightness, 10, 100);
    lv_bar_set_value(g_barBrightness, 80, LV_ANIM_OFF);
    lv_obj_set_style_radius(g_barBrightness, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(g_barBrightness, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_barBrightness, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_barBrightness, lv_color_hex(0xFA243C), LV_PART_INDICATOR);

    lv_obj_t* btnBriPlus = createModalButton(card, 200, 146, 34, 28, LV_SYMBOL_PLUS, &lv_font_montserrat_12,
                                             onBrightDeltaClicked, reinterpret_cast<void*>(static_cast<intptr_t>(10)));
    lv_obj_set_ext_click_area(btnBriPlus, 4);

    g_lblBrightPct = lv_label_create(card);
    lv_obj_set_pos(g_lblBrightPct, 238, 153);
    lv_obj_set_size(g_lblBrightPct, 42, 16);
    lv_obj_set_style_text_font(g_lblBrightPct, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(g_lblBrightPct, lv_color_hex(0xCBD5E1), 0);
    lv_obj_set_style_text_align(g_lblBrightPct, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text(g_lblBrightPct, "80%");

    // Row 5: Auto Screen Sleep (5s / 8s / 15s / OFF)
    makeRowLabel(189, "Sleep");
    const char* sleepLabels[4] = { "5s", "8s", "15s", "OFF" };
    for (int i = 0; i < 4; ++i) {
        g_btnSleep[i] = createModalButton(card, 68 + i * 54, 182, 50, 28, sleepLabels[i], &lv_font_montserrat_12,
                                          onSleepOptionClicked,
                                          reinterpret_cast<void*>(static_cast<uintptr_t>(app_cfg::kScreenSleepOptionsSec[i])));
    }
}

void UiLvgl::buildNumpadOverlay(void* scrPtr) {
    lv_obj_t* scr = static_cast<lv_obj_t*>(scrPtr);

    g_numpadScrim = lv_obj_create(scr);
    lv_obj_set_pos(g_numpadScrim, 0, 0);
    lv_obj_set_size(g_numpadScrim, app_cfg::kScreenWidth, app_cfg::kScreenHeight);
    lv_obj_set_style_bg_color(g_numpadScrim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_numpadScrim, LV_OPA_80, 0);
    lv_obj_set_style_border_width(g_numpadScrim, 0, 0);
    lv_obj_set_style_pad_all(g_numpadScrim, 0, 0);
    lv_obj_clear_flag(g_numpadScrim, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_numpadScrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_numpadScrim, onNumpadCloseClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_flag(g_numpadScrim, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* card = lv_obj_create(g_numpadScrim);
    lv_obj_set_pos(card, 34, 10);
    lv_obj_set_size(card, 252, 220);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x161B22), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x475569), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    g_lblNumpadTitle = lv_label_create(card);
    lv_obj_set_pos(g_lblNumpadTitle, 12, 12);
    lv_obj_set_style_text_font(g_lblNumpadTitle, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(g_lblNumpadTitle, lv_color_hex(0xF8FAFC), 0);
    lv_label_set_text(g_lblNumpadTitle, "Set Vol (0-120)");

    createModalButton(card, 214, 8, 26, 26, LV_SYMBOL_CLOSE, &lv_font_montserrat_12,
                      onNumpadCloseClicked, nullptr);

    lv_obj_t* dispBox = lv_obj_create(card);
    lv_obj_set_pos(dispBox, 12, 38);
    lv_obj_set_size(dispBox, 228, 32);
    lv_obj_set_style_radius(dispBox, 8, 0);
    lv_obj_set_style_bg_color(dispBox, lv_color_hex(0x0D1117), 0);
    lv_obj_set_style_border_color(dispBox, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(dispBox, 1, 0);
    lv_obj_set_style_pad_all(dispBox, 0, 0);
    lv_obj_clear_flag(dispBox, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

    g_lblNumpadVal = lv_label_create(dispBox);
    lv_obj_set_style_text_font(g_lblNumpadVal, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_lblNumpadVal, lv_color_hex(0x38BDF8), 0);
    lv_label_set_text(g_lblNumpadVal, "_");
    lv_obj_center(g_lblNumpadVal);

    const char* keys[12] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "DEL", "0", "OK" };
    for (int i = 0; i < 12; ++i) {
        const int row = i / 3;
        const int col = i % 3;
        const int bx = 12 + col * 78;
        const int by = 76 + row * 34;

        if (i == 9) {
            lv_obj_t* b = createModalButton(card, bx, by, 72, 30, keys[i], &lv_font_montserrat_12,
                                            onNumpadDelClicked, nullptr);
            lv_obj_set_style_bg_color(b, lv_color_hex(0x334155), 0);
        } else if (i == 11) {
            lv_obj_t* b = createModalButton(card, bx, by, 72, 30, keys[i], &lv_font_montserrat_12,
                                            onNumpadOkClicked, nullptr);
            lv_obj_set_style_bg_color(b, lv_color_hex(0xFA243C), 0);
            lv_obj_set_style_border_color(b, lv_color_hex(0xFDA4AF), 0);
        } else {
            createModalButton(card, bx, by, 72, 30, keys[i], &lv_font_montserrat_14,
                              onNumpadDigitClicked,
                              reinterpret_cast<void*>(static_cast<uintptr_t>(keys[i][0])));
        }
    }
}

void UiLvgl::update(uint32_t nowMs, const UiStatusSnapshot& status) {
    updateActionButtonHighlight(nowMs);
    updateVolumeBarExpand(nowMs);
    if (!screenAsleep_) {
        updateEqualizerAnimation(nowMs, status.isPlaying && !status.isMuted);
    }

    if (bannerOverrideActive_ && nowMs >= bannerOverrideExpireMs_) {
        bannerOverrideActive_ = false;
        refreshMetadataLabels(status);
    }

    const bool changed = !hasRenderedInitial_ ||
                         status.bleConnected != lastStatus_.bleConnected ||
                         status.bondedCount != lastStatus_.bondedCount ||
                         status.gamepadPresent != lastStatus_.gamepadPresent ||
                         status.gamepadRawByte != lastStatus_.gamepadRawByte ||
                         status.batteryPct != lastStatus_.batteryPct ||
                         status.isCharging != lastStatus_.isCharging ||
                         status.speedMode != lastStatus_.speedMode ||
                         status.unbondProgressPct != lastStatus_.unbondProgressPct ||
                         status.isPlaying != lastStatus_.isPlaying ||
                         status.isMuted != lastStatus_.isMuted ||
                         status.volCalibrated != lastStatus_.volCalibrated ||
                         status.volJump != lastStatus_.volJump ||
                         status.estVolumePct != lastStatus_.estVolumePct ||
                         status.volStep != lastStatus_.volStep ||
                         status.volMaxSteps != lastStatus_.volMaxSteps ||
                         status.brightness != lastStatus_.brightness ||
                         status.screenSleepSec != lastStatus_.screenSleepSec;

    if (!changed) {
        return;
    }

    // Sync cached settings state
    g_cachedBrightness = status.brightness;
    g_cachedSleepSec = status.screenSleepSec;
    g_cachedMode = status.speedMode;
    g_cachedVolJump = status.volJump;
    g_cachedMaxSteps = status.volMaxSteps;
    g_cachedVolCal = status.volCalibrated;
    g_cachedVolStep = status.volStep;

    if (g_settingsScrim != nullptr && !lv_obj_has_flag(g_settingsScrim, LV_OBJ_FLAG_HIDDEN)) {
        syncSettingsModalWidgets();
    }

    // BLE pill
    if (!hasRenderedInitial_ || status.bleConnected != lastStatus_.bleConnected) {
        if (status.bleConnected) {
            lv_obj_set_style_bg_color(g_dotBle, lv_color_hex(0x4ADE80), 0);
            lv_obj_set_style_text_color(g_lblBle, lv_color_hex(0x86EFAC), 0);
            lv_label_set_text(g_lblBle, "BLE");
        } else {
            lv_obj_set_style_bg_color(g_dotBle, lv_color_hex(0xFBBF24), 0);
            lv_obj_set_style_text_color(g_lblBle, lv_color_hex(0xFDE68A), 0);
            lv_label_set_text(g_lblBle, "WAIT");
        }
    }

    // Gamepad pill
    if (!hasRenderedInitial_ || status.gamepadPresent != lastStatus_.gamepadPresent) {
        if (status.gamepadPresent) {
            lv_obj_set_style_text_color(g_lblGp, lv_color_hex(0x38BDF8), 0);
            lv_label_set_text(g_lblGp, "GP");
        } else {
            lv_obj_set_style_text_color(g_lblGp, lv_color_hex(0x94A3B8), 0);
            lv_label_set_text(g_lblGp, "TCH");
        }
    }

    // Battery icon & charging status
    if (!hasRenderedInitial_ ||
        status.batteryPct != lastStatus_.batteryPct ||
        status.isCharging != lastStatus_.isCharging) {
        char battBuf[12];
        snprintf(battBuf, sizeof(battBuf), "%u%%", static_cast<unsigned>(status.batteryPct));
        lv_label_set_text(g_lblBatt, battBuf);

        uint8_t fillW = static_cast<uint8_t>((static_cast<uint16_t>(status.batteryPct) * 18U + 50U) / 100U);
        if (status.batteryPct > 0 && fillW < 2) {
            fillW = 2;
        }
        if (fillW > 18) {
            fillW = 18;
        }
        lv_obj_set_width(g_battFill, fillW);

        lv_color_t fillColor = lv_color_hex(0xE2E8F0);
        lv_color_t rimColor = lv_color_hex(0xCBD5E1);
        if (status.isCharging) {
            lv_obj_clear_flag(g_lblChargeIcon, LV_OBJ_FLAG_HIDDEN);
            fillColor = lv_color_hex(0x4ADE80);
            rimColor = lv_color_hex(0x86EFAC);
        } else {
            lv_obj_add_flag(g_lblChargeIcon, LV_OBJ_FLAG_HIDDEN);
            if (status.batteryPct <= 20) {
                fillColor = lv_color_hex(0xF87171);
                rimColor = lv_color_hex(0xFCA5A5);
            } else if (status.batteryPct <= 50) {
                fillColor = lv_color_hex(0xFBBF24);
            }
        }
        lv_obj_set_style_bg_color(g_battFill, fillColor, 0);
        lv_obj_set_style_border_color(g_battBody, rimColor, 0);
        lv_obj_set_style_bg_color(g_battCap, rimColor, 0);
        lv_obj_set_style_text_color(g_lblBatt, rimColor, 0);
    }

    // Merged Play/Pause icon & Album card glow
    if (!hasRenderedInitial_ || status.isPlaying != lastStatus_.isPlaying) {
        lv_label_set_text(g_lblPlayIcon, status.isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        lv_obj_set_style_shadow_opa(g_cardAlbum, status.isPlaying ? LV_OPA_50 : LV_OPA_20, 0);
    }

    // Volume display (midpoint default until calibrated, always shows bar & step count)
    if (!hasRenderedInitial_ ||
        status.volCalibrated != lastStatus_.volCalibrated ||
        status.isMuted != lastStatus_.isMuted ||
        status.estVolumePct != lastStatus_.estVolumePct ||
        status.volStep != lastStatus_.volStep ||
        status.volMaxSteps != lastStatus_.volMaxSteps ||
        status.volJump != lastStatus_.volJump) {
        lv_bar_set_value(g_barVolume, status.estVolumePct, LV_ANIM_ON);

        char volBuf[24];
        if (status.isMuted) {
            snprintf(volBuf, sizeof(volBuf), "MUTE (%u / %u)",
                     static_cast<unsigned>(status.volStep),
                     static_cast<unsigned>(status.volMaxSteps));
            lv_obj_set_style_text_color(g_lblVolStep, lv_color_hex(0xFDA4AF), 0);
            lv_obj_set_style_bg_color(g_barVolume, lv_color_hex(0xF87171), LV_PART_INDICATOR);
            lv_obj_set_style_bg_opa(g_barVolume, LV_OPA_60, LV_PART_INDICATOR);
        } else {
            snprintf(volBuf, sizeof(volBuf), "VOL %u / %u",
                     static_cast<unsigned>(status.volStep),
                     static_cast<unsigned>(status.volMaxSteps));
            lv_obj_set_style_text_color(g_lblVolStep,
                                        volExpanded_ ? lv_color_hex(0xFFFFFF) : lv_color_hex(0xE2E8F0),
                                        0);
            lv_obj_set_style_bg_color(g_barVolume, lv_color_hex(0xFFFFFF), LV_PART_INDICATOR);
            lv_obj_set_style_bg_opa(g_barVolume, LV_OPA_COVER, LV_PART_INDICATOR);
        }
        lv_label_set_text(g_lblVolStep, volBuf);

        if (activeFlashAction_ != MediaAction::Mute) {
            styleTransportButton(g_btnMute, false, false, status.isMuted);
        }
    }

    // Metadata / status labels
    if (!bannerOverrideActive_ &&
        (!hasRenderedInitial_ ||
         status.bleConnected != lastStatus_.bleConnected ||
         status.isPlaying != lastStatus_.isPlaying ||
         status.isMuted != lastStatus_.isMuted ||
         status.gamepadPresent != lastStatus_.gamepadPresent ||
         status.gamepadRawByte != lastStatus_.gamepadRawByte)) {
        refreshMetadataLabels(status);
    }

    // Unbond 3-second countdown bar
    if (!hasRenderedInitial_ || status.unbondProgressPct != lastStatus_.unbondProgressPct) {
        if (status.unbondProgressPct > 0) {
            lv_obj_add_flag(g_lblHint, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(g_barUnbond, LV_OBJ_FLAG_HIDDEN);
            lv_bar_set_value(g_barUnbond, status.unbondProgressPct, LV_ANIM_OFF);
            lv_label_set_text(g_lblTitle, "HOLD UNBOND...");
        } else {
            lv_obj_add_flag(g_barUnbond, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(g_lblHint, LV_OBJ_FLAG_HIDDEN);
            lv_bar_set_value(g_barUnbond, 0, LV_ANIM_OFF);
            if (!bannerOverrideActive_) {
                refreshMetadataLabels(status);
            }
        }
    }

    lastStatus_ = status;
    hasRenderedInitial_ = true;
}

void UiLvgl::flashAction(MediaAction action, const char* sourceTag, uint32_t nowMs) {
    (void)sourceTag;
    if (action == MediaAction::None) {
        return;
    }

    if (activeFlashAction_ != MediaAction::None && activeFlashAction_ != action) {
        styleTransportButton(buttonForAction(activeFlashAction_),
                             activeFlashAction_ == MediaAction::PlayPause,
                             false,
                             (activeFlashAction_ == MediaAction::Mute) && lastStatus_.isMuted);
    }

    activeFlashAction_ = action;
    flashExpireMs_ = nowMs + app_cfg::kActionFlashMs;
    styleTransportButton(buttonForAction(action), action == MediaAction::PlayPause, true, false);

    if (action == MediaAction::VolUp || action == MediaAction::VolDown) {
        lastVolDir_ = action;
        volExpanded_ = true;
        volExpandExpireMs_ = nowMs + kVolExpandHoldMs;

        lv_obj_set_pos(g_barVolume, 52, 185);
        lv_obj_set_size(g_barVolume, 176, 14);
        if (!lastStatus_.isMuted) {
            lv_obj_set_style_text_color(g_lblVolStep, lv_color_hex(0xFFFFFF), 0);
        }
    } else if (action == MediaAction::NextTrack) {
        triggerAlbumSkipAnim(true);
    } else if (action == MediaAction::PrevTrack) {
        triggerAlbumSkipAnim(false);
    }

    if (action == MediaAction::NextTrack || action == MediaAction::PrevTrack || action == MediaAction::Mute) {
        showBannerMessage(mediaActionLabel(action), nowMs);
    }
}

void UiLvgl::showBannerMessage(const char* title, uint32_t nowMs) {
    bannerOverrideActive_ = true;
    bannerOverrideExpireMs_ = nowMs + kBannerMessageHoldMs;
    lv_label_set_text(g_lblTitle, title);
}

void UiLvgl::setTrackMetadata(const char* title, const char* subtitle) {
    if (title == nullptr || title[0] == '\0') {
        hasCustomMetadata_ = false;
        customTitle_[0] = '\0';
        customSubtitle_[0] = '\0';
    } else {
        hasCustomMetadata_ = true;
        snprintf(customTitle_, sizeof(customTitle_), "%s", title);
        snprintf(customSubtitle_, sizeof(customSubtitle_), "%s",
                 (subtitle != nullptr) ? subtitle : "Now Playing");
    }
    if (!bannerOverrideActive_) {
        refreshMetadataLabels(lastStatus_);
    }
}

void UiLvgl::setTouchSwallow(bool swallow) {
    g_swallowTouch = swallow;
}

void UiLvgl::setScreenAsleep(bool asleep) {
    screenAsleep_ = asleep;
}

void UiLvgl::updateActionButtonHighlight(uint32_t nowMs) {
    if (activeFlashAction_ != MediaAction::None && nowMs >= flashExpireMs_) {
        const bool muteActive = (activeFlashAction_ == MediaAction::Mute) && lastStatus_.isMuted;
        styleTransportButton(buttonForAction(activeFlashAction_),
                             activeFlashAction_ == MediaAction::PlayPause,
                             false,
                             muteActive);
        activeFlashAction_ = MediaAction::None;
    }
}

void UiLvgl::updateVolumeBarExpand(uint32_t nowMs) {
    if (volExpanded_ && nowMs >= volExpandExpireMs_) {
        volExpanded_ = false;
        lastVolDir_ = MediaAction::None;
        lv_obj_set_pos(g_barVolume, 52, 187);
        lv_obj_set_size(g_barVolume, 176, 10);
        if (!lastStatus_.isMuted) {
            lv_obj_set_style_text_color(g_lblVolStep, lv_color_hex(0xE2E8F0), 0);
        }
    }
}

void UiLvgl::refreshUncalVolumeLabel(const UiStatusSnapshot& status) {
    if (g_lblVolUncal == nullptr) {
        return;
    }
    if (status.isMuted) {
        lv_label_set_text(g_lblVolUncal, "MUTE");
        lv_obj_set_style_text_color(g_lblVolUncal, lv_color_hex(0xFDA4AF), 0);
    } else if (volExpanded_ && (lastVolDir_ == MediaAction::VolUp || lastVolDir_ == MediaAction::VolDown)) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%c %u",
                 (lastVolDir_ == MediaAction::VolUp) ? '+' : '-',
                 static_cast<unsigned>(status.volJump));
        lv_label_set_text(g_lblVolUncal, buf);
        lv_obj_set_style_text_color(g_lblVolUncal, lv_color_hex(0xFFFFFF), 0);
    } else {
        lv_label_set_text(g_lblVolUncal, "-   /   +");
        lv_obj_set_style_text_color(g_lblVolUncal, lv_color_hex(0xCBD5E1), 0);
    }
}

void UiLvgl::updateEqualizerAnimation(uint32_t nowMs, bool animate) {
    if (nowMs - lastEqStepMs_ < kEqStepIntervalMs) {
        return;
    }
    lastEqStepMs_ = nowMs;

    constexpr int kBarBottomY = 108;
    if (animate) {
        eqPhase_ = (eqPhase_ + 1) % 16;
    }

    for (uint8_t i = 0; i < kEqBarCount; ++i) {
        const uint8_t target = animate ? kEqWaveTable[eqPhase_][i] : 5;
        if (g_eqCurrentH[i] == target) {
            continue;
        }
        int nextH = static_cast<int>(g_eqCurrentH[i]);
        if (nextH < target) {
            nextH = (nextH + 4 > target) ? target : (nextH + 4);
        } else {
            nextH = (nextH - 4 < target) ? target : (nextH - 4);
        }
        g_eqCurrentH[i] = static_cast<uint8_t>(nextH);
        lv_obj_set_y(g_eqBars[i], kBarBottomY - nextH);
        lv_obj_set_height(g_eqBars[i], nextH);
    }
}

void UiLvgl::triggerAlbumSkipAnim(bool forward) {
    if (g_cardAlbum == nullptr) {
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_cardAlbum);
    lv_anim_set_values(&a, forward ? (kAlbumX + 14) : (kAlbumX - 14), kAlbumX);
    lv_anim_set_duration(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, animSetXCb);
    lv_anim_start(&a);
}

void UiLvgl::refreshMetadataLabels(const UiStatusSnapshot& status) {
    if (hasCustomMetadata_) {
        lv_label_set_text(g_lblTitle, customTitle_);
        lv_label_set_text(g_lblSubtitle, customSubtitle_);
        lv_obj_set_style_text_color(g_lblSubtitle, lv_color_hex(0xFDA4AF), 0);
        return;
    }

    lv_label_set_text(g_lblTitle, status.bleConnected ? "Now Playing" : "Pair CoreS3");

    const char* playText = status.isMuted ? "Muted" : (status.isPlaying ? "Playing" : "Paused");
    char subBuf[48];
    if (status.gamepadPresent && status.gamepadRawByte != 0xFF) {
        snprintf(subBuf, sizeof(subBuf), "%s · Key 0x%02X", playText, status.gamepadRawByte);
    } else if (!status.bleConnected) {
        snprintf(subBuf, sizeof(subBuf), "Waiting BLE · Bonds:%d", status.bondedCount);
    } else {
        snprintf(subBuf, sizeof(subBuf), "%s · BLE HID", playText);
    }
    lv_label_set_text(g_lblSubtitle, subBuf);
    lv_obj_set_style_text_color(g_lblSubtitle,
                                (status.isPlaying && !status.isMuted)
                                    ? lv_color_hex(0xFDA4AF)
                                    : lv_color_hex(0x94A3B8),
                                0);
}
