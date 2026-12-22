#pragma once

#include <string>
#include <vector>

// Pure presets/history rules shared by the presets window and tests (no Win32/UI calls).

struct PresetHistoryEntry {
    std::string path;
    std::string label;
};

// Preset window layout in logical pixels (96 DPI).
static const int kPresetWinW = 680;
static const int kPresetWinH = 568;
static const int kPresetListY = 86;
static const int kPresetLeftX = 20;
static const int kPresetLeftW = 306;
static const int kPresetRightX = 354;
static const int kPresetRightW = 306;
static const int kPresetRowH = 42;
static const int kPresetRowPitch = 48;
static const int kPresetVisibleRows = 8;
static const int kPresetScrollX = 336;
static const int kPresetHistoryScrollX = 666;
static const int kPresetScrollW = 8;
static const int kPresetScrollTop = kPresetListY;
static const int kPresetScrollH = kPresetVisibleRows * kPresetRowPitch;
static const int PA_SAVE = 1;
static const int PA_SAVE_AS = 2;
static const int PA_RENAME = 3;
static const int PA_DELETE = 4;

enum class PresetActionResult { Done, Cancelled, Failed };

struct PresetListRow {
    bool header = false;
    std::string label;
    int profile_index = -1;
};

bool preset_close_hit(int x, int y);
int preset_btn_at(int x, int y);
bool preset_btn_disabled(const std::string& profile, int btn);
// Feedback for the presets window; error is shown only when the action failed.
std::string preset_action_status(int btn, PresetActionResult result, const std::string& error);
int preset_slot_at(int x, int y, int list_x, int list_w);
int preset_clamp_scroll(int count, int scroll);
bool preset_scrollbar_hit(int x, int y, int count, int scroll_x);
int preset_scroll_thumb_h(int count);
int preset_scroll_thumb_y(int count, int scroll);
int preset_scroll_from_y(int y, int count);
std::vector<PresetHistoryEntry> build_preset_history(const std::string& profile,
                                                     const std::vector<std::string>& paths,
                                                     int max_entries = 20);
void sort_profile_names(std::vector<std::string>& names);
void sort_profile_names_sectioned(std::vector<std::string>& names, std::vector<char>& user_flags);
std::vector<PresetListRow> build_preset_rows(const std::vector<std::string>& profiles,
                                             const std::vector<char>& user_flags);
void sort_history_file_names(std::vector<std::wstring>& names);
bool profile_file_path(const std::wstring& profiles_dir, const std::wstring& name,
                       std::wstring* out);
std::wstring history_snapshot_file_name(const std::wstring& dir, int year, int month, int day,
                                        int hour, int minute, int second, int collision);
