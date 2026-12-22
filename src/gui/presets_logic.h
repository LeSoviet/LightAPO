#pragma once

#include <string>
#include <vector>

// Rules of the presets and their earlier versions, without Windows calls so they can be tested.

struct PresetHistoryEntry {
    std::string path;
    std::string label;
};

struct PresetListRow {
    bool header = false;
    std::string label;
    int profile_index = -1;
};

std::vector<PresetHistoryEntry> build_preset_history(const std::vector<std::string>& paths, int max_entries = 20);
void sort_profile_names(std::vector<std::string>& names);
void sort_profile_names_sectioned(std::vector<std::string>& names, std::vector<char>& user_flags);
std::vector<PresetListRow> build_preset_rows(const std::vector<std::string>& profiles,
                                             const std::vector<char>& user_flags);
void sort_history_file_names(std::vector<std::wstring>& names);
bool profile_file_path(const std::wstring& profiles_dir, const std::wstring& name,
                       std::wstring* out);
std::wstring history_snapshot_file_name(const std::wstring& dir, int year, int month, int day,
                                        int hour, int minute, int second, int collision);
