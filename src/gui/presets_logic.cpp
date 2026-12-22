#include "presets_logic.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "preset_utils.h"

static bool preset_point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

bool preset_close_hit(int x, int y)
{
    return preset_point_in(x, y, 596, 14, 660, 44);
}

int preset_btn_at(int x, int y)
{
    if (preset_point_in(x, y, 20, 482, 104, 514)) return PA_SAVE;
    if (preset_point_in(x, y, 112, 482, 222, 514)) return PA_SAVE_AS;
    if (preset_point_in(x, y, 230, 482, 330, 514)) return PA_RENAME;
    if (preset_point_in(x, y, 338, 482, 422, 514)) return PA_DELETE;
    return 0;
}

bool preset_btn_disabled(const std::string& profile, int btn)
{
    return profile == "Default" && (btn == PA_RENAME || btn == PA_DELETE);
}

int preset_slot_at(int x, int y, int list_x, int list_w)
{
    if (x < list_x || x > list_x + list_w)
        return -1;
    if (y < kPresetListY)
        return -1;
    int rel = y - kPresetListY;
    int slot = rel / kPresetRowPitch;
    int off = rel % kPresetRowPitch;
    if (slot < 0 || slot >= kPresetVisibleRows || off > kPresetRowH)
        return -1;
    return slot;
}

int preset_clamp_scroll(int count, int scroll)
{
    int max_scroll = count - kPresetVisibleRows;
    if (max_scroll < 0) max_scroll = 0;
    if (scroll > max_scroll) scroll = max_scroll;
    if (scroll < 0) scroll = 0;
    return scroll;
}

std::vector<PresetHistoryEntry> build_preset_history(const std::string& profile,
                                                     const std::vector<std::string>& paths,
                                                     int max_entries)
{
    std::vector<PresetHistoryEntry> out;
    int max_count = (int)paths.size();
    if (max_count > max_entries)
        max_count = max_entries;
    if (max_count < 0)
        max_count = 0;
    std::vector<std::string> keys((size_t)max_count);
    for (int i = 0; i < max_count; i++)
        keys[(size_t)i] = history_date_key(paths[(size_t)i]);
    for (int i = 0; i < max_count; i++) {
        int ordinal = 1, same_day = 0;
        for (int j = 0; j < max_count; j++) {
            if (keys[(size_t)j] == keys[(size_t)i]) {
                same_day++;
                if (j < i)
                    ordinal++;
            }
        }
        PresetHistoryEntry e;
        e.path = paths[(size_t)i];
        e.label = history_label(profile, keys[(size_t)i], ordinal, same_day);
        out.push_back(e);
    }
    return out;
}

void sort_profile_names(std::vector<std::string>& names)
{
    std::sort(names.begin(), names.end(),
              [](const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    auto def_it = std::find(names.begin(), names.end(), "Default");
    if (def_it != names.end()) {
        std::rotate(names.begin(), def_it, def_it + 1);
    } else {
        names.insert(names.begin(), "Default");
    }
}

void sort_history_file_names(std::vector<std::wstring>& names)
{
    std::sort(names.begin(), names.end(),
              [](const std::wstring& a, const std::wstring& b) {
                  return _wcsicmp(a.c_str(), b.c_str()) > 0;
              });
}

bool profile_file_path(const std::wstring& profiles_dir, const std::wstring& name,
                       std::wstring* out)
{
    if (name.empty())
        return false;
    if (out)
        *out = profiles_dir + L"\\" + name + L".txt";
    return true;
}

std::wstring history_snapshot_file_name(const std::wstring& dir, int year, int month, int day,
                                        int hour, int minute, int second, int collision)
{
    wchar_t stamp[64];
    if (collision > 0)
        swprintf_s(stamp, L"%04d%02d%02d-%02d%02d%02d-%d",
                   year, month, day, hour, minute, second, collision);
    else
        swprintf_s(stamp, L"%04d%02d%02d-%02d%02d%02d",
                   year, month, day, hour, minute, second);
    return dir + L"\\" + stamp + L".txt";
}
