#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "tray_logic.h"

// Tray icon and menu module. It has no dependency on GUI internals: eq_gui fills
// TrayMenuHost with a state snapshot and callbacks for the menu actions.

enum {
    WM_TRAY_CALLBACK = WM_APP + 10
};

struct TrayMenuHost {
    HWND hwnd = nullptr;
    TrayMenuFlags flags = {};
    const std::vector<std::string>* profiles = nullptr;
    const std::string* profile = nullptr;

    void (*show_window)(HWND hwnd) = nullptr;
    void (*open_update)(HWND hwnd) = nullptr;
    void (*toggle_eq)(HWND hwnd) = nullptr;
    void (*toggle_clip_guard)(HWND hwnd) = nullptr;
    void (*set_limiter_enabled)(HWND hwnd, bool enabled) = nullptr;
    void (*set_limiter_ceiling)(HWND hwnd, double ceiling_db) = nullptr;
    void (*set_limiter_release)(HWND hwnd, double release_ms) = nullptr;
    void (*open_presets)(HWND hwnd) = nullptr;
    void (*open_mixer)(HWND hwnd) = nullptr;
    void (*open_settings)(HWND hwnd) = nullptr;
    void (*open_recordings)(HWND hwnd) = nullptr;
    void (*toggle_record)(HWND hwnd) = nullptr;
    void (*toggle_pause)(HWND hwnd) = nullptr;
    void (*set_auto_level)(HWND hwnd, bool enabled) = nullptr;
    void (*set_rec_source)(HWND hwnd, int source) = nullptr;
    bool (*select_profile)(HWND hwnd, const std::string& name) = nullptr;
    void (*toggle_show_quick_panel)(HWND hwnd) = nullptr;
    void (*quit)(HWND hwnd) = nullptr;
};

void update_tray_icon(HWND hwnd, bool eq_enabled, bool recording);
void show_tray_menu(const TrayMenuHost& host);
void add_tray_icon(HWND hwnd, bool eq_enabled, bool recording);
void remove_tray_icon();
void show_tray_notification(const char* title, const char* body);
void init_tray_state_icons(HICON base_icon);
void destroy_tray_state_icons();
