#pragma once

#include <windows.h>

#include <string>

#include "ui_theme.h"

// Recent recordings window: saved MP3/MP4 recordings with per-row Copy and Play/Stop.

struct RecordingsHost {
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    const Theme* theme = nullptr;
    const float* scale = nullptr;
    const HFONT* font = nullptr;
    const HFONT* small_font = nullptr;
    const HFONT* small_bold_font = nullptr;
    const HFONT* header_font = nullptr;
    void (*fill_round)(HDC, float, float, float, float, float, COLORREF, const COLORREF*) = nullptr;
    void (*draw_text)(HDC, const std::string&, int, int, int, int, UINT, HFONT, COLORREF) = nullptr;
    void (*draw_plain_button)(HDC, int, int, int, int, const char*, bool, bool, bool) = nullptr;
    void (*draw_action_button)(HDC, int, int, int, int, const char*, COLORREF, bool, bool) = nullptr;
    void (*style_title_bar)(HWND) = nullptr;
    bool embedded_windows = false;
    std::string (*wide_to_utf8)(const std::wstring&) = nullptr;
};

// Copies one file to the clipboard as CF_HDROP with the copy drop effect.
bool copy_file_to_clipboard(HWND owner, const std::wstring& path);
void open_recordings_window(HWND owner, const RecordingsHost& host);
// Non-null only while Recent recordings runs as an embedded child of the main window.
HWND recordings_window_hwnd();
