#pragma once

#include <windows.h>

#include <string>

#include "meter_shared.h"
#include "ui_theme.h"

// Normalizer window: loudness leveling module (separate from the mixer).

struct NormalizerSettings {
    bool enabled = false;
    double target_db = 0.0;
    double max_boost_db = 10.0;
    double max_cut_db = 25.0;
    double response_ms = 1000.0;
};

struct NormalizerHost {
    HWND owner = nullptr;
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    const LightEqMeterShared* (*meter)() = nullptr;
    NormalizerSettings (*get_settings)() = nullptr;
    bool (*set_settings)(const NormalizerSettings&) = nullptr;
    const std::string* (*profile)() = nullptr;
    bool (*unsaved)() = nullptr;
    void (*open_presets)(HWND owner) = nullptr;
    void (*save_prompt)(HWND owner) = nullptr;
    void (*reload_profile)(HWND owner) = nullptr;
    void (*style_title_bar)(HWND) = nullptr;
};

void normalizer_open(const NormalizerHost& host, const Theme& theme);
void normalizer_set_theme(const Theme& theme);
// Saves pending changes and closes the window.
void normalizer_shutdown();
