#pragma once

#include <windows.h>

#include <string>

#include "meter_shared.h"
#include "ui_theme.h"

// Mixer window: one strip per app plus a master strip with the limiter.

struct MixerLimiter {
    bool enabled = false;
    double ceiling_db = -1.0;
    double lookahead_ms = 3.0;
    double release_ms = 50.0; // 0 = automatic
};

struct MixerHost {
    HWND owner = nullptr;
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    const LightEqMeterShared* (*meter)() = nullptr;
    MixerLimiter (*get_limiter)() = nullptr;
    bool (*set_limiter)(const MixerLimiter&) = nullptr;
    const std::string* (*profile)() = nullptr;
    bool (*unsaved)() = nullptr;
    void (*open_presets)(HWND owner) = nullptr;
    void (*save_prompt)(HWND owner) = nullptr;
    void (*reload_profile)(HWND owner) = nullptr;
    void (*style_title_bar)(HWND) = nullptr;
    bool embedded_windows = false;
};

// Call once at startup: unmutes apps left silent by a solo that was active when LightAPO closed unexpectedly.
void mixer_init();
// Call every couple of seconds from the main window.
void mixer_service();
void mixer_open(const MixerHost& host, const Theme& theme);
// Non-null only while the Mixer runs as an embedded child of the main window.
HWND mixer_window_hwnd();
void mixer_set_theme(const Theme& theme);
// Ends any solo and closes the window.
void mixer_shutdown();
