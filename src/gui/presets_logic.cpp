#include "presets_logic.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "preset_utils.h"

// "20261222-101010-2.txt" is "22 Dec 2026, 10:10"
static std::string history_label(const std::string& path)
{
    static const char* const kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const std::string name = path.substr(path.find_last_of("\\/") + 1);
    int year, month, day, hour, minute;
    if (sscanf_s(name.c_str(), "%4d%2d%2d-%2d%2d", &year, &month, &day, &hour, &minute) != 5 || month < 1 || month > 12)
        return name;
    char out[48];
    snprintf(out, sizeof(out), "%d %s %d, %02d:%02d", day, kMonths[month - 1], year, hour, minute);
    return out;
}

std::vector<PresetHistoryEntry> build_preset_history(const std::vector<std::string>& paths, int max_entries)
{
    std::vector<PresetHistoryEntry> out;
    for (const std::string& path : paths) {
        if ((int)out.size() >= max_entries)
            break;
        out.push_back({ path, history_label(path) });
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

std::vector<PresetListRow> build_preset_rows(const std::vector<std::string>& profiles,
                                             const std::vector<char>& user_flags)
{
    std::vector<PresetListRow> rows;
    for (int own = 1; own >= 0; own--) {
        bool first = true;
        for (size_t i = 0; i < profiles.size(); i++) {
            if ((i < user_flags.size() && user_flags[i]) != (own == 1))
                continue;
            if (first)
                rows.push_back({ true, own ? "Your presets" : "Included", -1 });
            first = false;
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
