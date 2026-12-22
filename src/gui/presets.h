#pragma once

#include <string>
#include <vector>

#include "config_format.h"
#include "presets_logic.h"

// Presets and their earlier versions on disk.

extern std::vector<std::string> g_profiles; // the ones of the user first
std::vector<PresetListRow> preset_rows();   // the same, with the name of each part

bool profile_path_for(const std::string& name, wchar_t* out);
bool profile_exists(const std::string& name);
bool load_profile_file(const std::string& name, LightEqConfig* out);
bool save_profile_file(const std::string& name, const LightEqConfig& cfg);
bool rename_profile(const std::string& from, const std::string& to);
void save_active_profile_name();
void scan_profile_dir();
void init_profiles();
void snapshot_profile(const std::string& profile);
std::vector<PresetHistoryEntry> preset_history(const std::string& profile);
