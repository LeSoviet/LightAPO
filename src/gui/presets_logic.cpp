#include "presets_logic.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "preset_utils.h"

static bool preset_point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

int preset_btn_at(int x, int y)
{
    if (preset_point_in(x, y, 28, 494, 132, 526)) return PA_SAVE;
    if (preset_point_in(x, y, 140, 494, 252, 526)) return PA_RENAME;
    if (preset_point_in(x, y, 260, 494, 360, 526)) return PA_DELETE;
    if (preset_point_in(x, y, 592, 494, 700, 526)) return PA_HISTORY;
    return 0;
}

bool preset_btn_disabled(const std::string& profile, int btn)
{
    return profile == "Default" && (btn == PA_RENAME || btn == PA_DELETE);
}

std::string preset_action_status(int btn, PresetActionResult result, const std::string& error)
{
    if (result == PresetActionResult::Cancelled)
        return std::string();
    if (result == PresetActionResult::Failed)
        return error;
    switch (btn) {
    case PA_SAVE:
    case PA_SAVE_AS: return "Preset saved";
    case PA_RENAME: return "Preset renamed";
    case PA_DELETE: return "Preset deleted";
    }
    return std::string();
}

int preset_slot_at(int x, int y, int list_x, int list_w, int visible_rows, int list_y)
{
    if (x < list_x || x > list_x + list_w)
        return -1;
    if (y < list_y)
        return -1;
    int rel = y - list_y;
    int slot = rel / kPresetRowPitch;
    int off = rel % kPresetRowPitch;
    if (slot < 0 || slot >= visible_rows || off > kPresetRowH)
        return -1;
    return slot;
}

int preset_clamp_scroll(int count, int scroll, int visible_rows)
{
    int max_scroll = count - visible_rows;
    if (max_scroll < 0) max_scroll = 0;
    if (scroll > max_scroll) scroll = max_scroll;
    if (scroll < 0) scroll = 0;
    return scroll;
}

bool preset_scrollbar_hit(int x, int y, int count, int scroll_x, int visible_rows,
                          int scroll_top)
{
    return count > visible_rows &&
           preset_point_in(x, y, scroll_x - 4, scroll_top,
                           scroll_x + kPresetScrollW + 4,
                           scroll_top + visible_rows * kPresetRowPitch);
}

int preset_scroll_thumb_h(int count, int visible_rows)
{
    const int scroll_h = visible_rows * kPresetRowPitch;
    if (count <= visible_rows)
        return scroll_h;
    int h = scroll_h * visible_rows / count;
    if (h < 28)
        h = 28;
    if (h > scroll_h)
        h = scroll_h;
    return h;
}

int preset_scroll_thumb_y(int count, int scroll, int visible_rows, int scroll_top)
{
    int range = count - visible_rows;
    if (range <= 0)
        return scroll_top;
    int travel = visible_rows * kPresetRowPitch - preset_scroll_thumb_h(count, visible_rows);
    return scroll_top + (travel * scroll + range / 2) / range;
}

int preset_scroll_from_y(int y, int count, int visible_rows, int scroll_top)
{
    int range = count - visible_rows;
    if (range <= 0)
        return 0;
    const int scroll_h = visible_rows * kPresetRowPitch;
    int thumb_h = preset_scroll_thumb_h(count, visible_rows);
    int travel = scroll_h - thumb_h;
    if (travel <= 0)
        return 0;
    int pos = y - scroll_top - thumb_h / 2;
    if (pos < 0) pos = 0;
    if (pos > travel) pos = travel;
    int scroll = (pos * range + travel / 2) / travel;
    return preset_clamp_scroll(count, scroll, visible_rows);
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

void sort_profile_names_sectioned(std::vector<std::string>& names, std::vector<char>& user_flags)
{
    size_t n = names.size();
    if (user_flags.size() != n)
        user_flags.resize(n, 0);
    std::vector<size_t> user_idx, default_idx;
    for (size_t i = 0; i < n; i++) {
        if (user_flags[i])
            user_idx.push_back(i);
        else
            default_idx.push_back(i);
    }
    auto cmp_name = [&names](size_t a, size_t b) {
        return _stricmp(names[a].c_str(), names[b].c_str()) < 0;
    };
    std::sort(user_idx.begin(), user_idx.end(), cmp_name);
    std::sort(default_idx.begin(), default_idx.end(), cmp_name);
    for (size_t i = 0; i < default_idx.size(); i++) {
        if (names[default_idx[i]] == "Default") {
            std::rotate(default_idx.begin(), default_idx.begin() + (ptrdiff_t)i, default_idx.begin() + (ptrdiff_t)i + 1);
            break;
        }
    }
    std::vector<std::string> new_names;
    std::vector<char> new_flags;
    new_names.reserve(n);
    new_flags.reserve(n);
    for (size_t i : user_idx) {
        new_names.push_back(names[i]);
        new_flags.push_back(1);
    }
    for (size_t i : default_idx) {
        new_names.push_back(names[i]);
        new_flags.push_back(0);
    }
    names.swap(new_names);
    user_flags.swap(new_flags);
}

std::vector<PresetListRow> build_preset_column(const std::vector<std::string>& profiles,
                                               const std::vector<char>& user_flags,
                                               bool user_section)
{
    std::vector<PresetListRow> rows;
    for (size_t i = 0; i < profiles.size(); i++) {
        bool is_user = i < user_flags.size() && user_flags[i] != 0;
        if (is_user == user_section)
            rows.push_back({ false, profiles[i], (int)i });
    }
    return rows;
}

std::vector<PresetListRow> build_preset_rows(const std::vector<std::string>& profiles,
                                             const std::vector<char>& user_flags)
{
    int user_count = 0;
    for (size_t i = 0; i < profiles.size(); i++) {
        if (i < user_flags.size() && user_flags[i])
            user_count++;
    }
    int default_count = (int)profiles.size() - user_count;
    std::vector<PresetListRow> rows;
    rows.reserve(profiles.size() + 2);
    if (user_count > 0) {
        char label[64];
        snprintf(label, sizeof(label), "YOUR PRESETS (%d)", user_count);
        rows.push_back({ true, label, -1 });
        for (size_t i = 0; i < profiles.size(); i++) {
            if (i < user_flags.size() && user_flags[i])
                rows.push_back({ false, profiles[i], (int)i });
        }
    }
    if (default_count > 0) {
        char label[64];
        snprintf(label, sizeof(label), "DEFAULT PRESETS (%d)", default_count);
        rows.push_back({ true, label, -1 });
        for (size_t i = 0; i < profiles.size(); i++) {
            if (!(i < user_flags.size() && user_flags[i]))
                rows.push_back({ false, profiles[i], (int)i });
        }
    }
    return rows;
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
