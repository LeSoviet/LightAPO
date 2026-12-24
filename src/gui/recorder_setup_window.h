#pragma once

#include <windows.h>

#include <string>

#include "ui_theme.h"

// Recorder setup window: source/application selectors, auto-level, Apply EQ and output format.

struct RecorderSetupHost {
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    const Theme* theme = nullptr;
    const float* scale = nullptr;
    const HFONT* font = nullptr;
    const HFONT* small_font = nullptr;
    const HFONT* small_bold_font = nullptr;
    const HFONT* header_font = nullptr;
    const HFONT* button_font = nullptr;
    const HFONT* icon_font = nullptr;
    void (*fill_round)(HDC, float, float, float, float, float, COLORREF, const COLORREF*) = nullptr;
    void (*draw_text)(HDC, const std::string&, int, int, int, int, UINT, HFONT, COLORREF) = nullptr;
    void (*draw_plain_button)(HDC, int, int, int, int, const char*, bool, bool, bool) = nullptr;
    void (*style_title_bar)(HWND) = nullptr;
    int (*get_source)() = nullptr;
    void (*set_source)(int source) = nullptr;
    bool (*get_auto_level)() = nullptr;
    void (*toggle_auto_level)() = nullptr;
    bool (*get_stereo_eq)() = nullptr;
    void (*toggle_stereo_eq)() = nullptr;
    bool (*get_output_mp4)() = nullptr;
    void (*toggle_output_mp4)() = nullptr;
    void (*set_app)(const std::string& exe, const std::string& name) = nullptr;
    const char* (*status)() = nullptr;
    bool embedded_windows = false;
};

void open_recorder_setup_window(HWND owner, const RecorderSetupHost& host);
void recorder_setup_refresh();
bool recorder_setup_is_open();
// Non-null only while Recorder setup runs as an embedded child of the main window.
HWND recorder_setup_window_hwnd();
