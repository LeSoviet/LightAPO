#pragma once

#include <windows.h>
#include <string>
#include <vector>

#include "config_format.h"
#include "presets_logic.h"
#include "ui_theme.h"

// Presets and history module (moved out of eq_gui.cpp). eq_gui.cpp supplies the
// UI helpers and shared state through PresetsHost before calling any function.

struct PresetsHost {
    const Theme* theme = nullptr;
    HFONT* font = nullptr;
    HFONT* small_font = nullptr;
    HFONT* small_bold_font = nullptr;
    HFONT* title_font = nullptr;
    HFONT* header_font = nullptr;
    HFONT* icon_font = nullptr;
    HFONT* button_font = nullptr;
    HICON* icon_big = nullptr;
    HICON* icon_small = nullptr;
    std::vector<std::string>* profiles = nullptr;
    std::string* profile = nullptr;
    LightEqConfig* cfg = nullptr;
    bool* unsaved = nullptr;
    bool* save_pending = nullptr;
    std::vector<std::string>* history_files = nullptr;
    HWND* main_hwnd = nullptr;
    const bool* embedded_windows = nullptr;
    UINT_PTR save_timer = 0;

    int (*px)(float) = nullptr;
    int (*logical_x)(int) = nullptr;
    void (*text)(HDC, const std::string&, int, int, int, int, UINT, HFONT, COLORREF) = nullptr;
    void (*fill_round)(HDC, float, float, float, float, float, COLORREF, const COLORREF*) = nullptr;
    void (*plain_button)(HDC, int, int, int, int, const char*, bool, bool, bool) = nullptr;
    void (*title_bar)(HWND) = nullptr;
    void (*invalidate)(HWND) = nullptr;
    void (*set_status)(const char*) = nullptr;
    const char* last_status = ""; // text of the latest set_status call
    void (*log)(const char*, ...) = nullptr;
    bool (*write_engine_config)() = nullptr;
    void (*apply_auto_clip)(bool enabled) = nullptr;
    void (*config_loaded)() = nullptr;
    void (*reset_dirty_baseline)(const PresetMixerState* loaded_mixer) = nullptr;
    void (*refresh_dirty)() = nullptr;
    PresetActionResult (*save_prompt)(HWND) = nullptr;
    PresetActionResult (*rename_preset)(HWND) = nullptr;
    PresetActionResult (*delete_preset)(HWND) = nullptr;
    PresetActionResult (*delete_named)(HWND, const std::string&) = nullptr;
    std::string (*wide_to_utf8)(const std::wstring&) = nullptr;
    std::wstring (*utf8_to_wide)(const std::string&) = nullptr;
};

void presets_set_host(const PresetsHost& host);

// Profile and history helpers.
bool profile_path_for(const std::string& name, wchar_t* out);
bool profile_exists(const std::string& name);
bool load_profile_file(const std::string& name, LightEqConfig* out);
bool save_profile_file(const std::string& name, const LightEqConfig& cfg,
                       int scope = kPresetScopeMixer,
                       const PresetMixerState* mixer = nullptr);
// Applies a loaded preset or snapshot to the live config (keeps the limiter when
// the file has none) and applies its mixer section. Loading always applies the full file.
void apply_loaded_preset(LightEqConfig* live, const LightEqConfig& loaded);
void save_active_profile_name();
void scan_profile_dir();
void init_profiles();
bool select_profile(HWND hwnd, const std::string& name);
void snapshot_profile(const std::string& profile);
void list_history_files(const std::string& profile);
bool apply_history_file(HWND hwnd, const std::string& path);

// Presets window.
void open_presets_window(HWND owner);
// Non-null only while Presets runs as an embedded child of the main window.
HWND presets_window_hwnd();
