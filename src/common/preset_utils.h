#pragma once

#include <string>

// Pure preset/history helpers shared by the GUI and tests (no Win32/UI calls).

std::string trim_copy(const std::string& s);
bool valid_preset_name(const std::string& raw, std::string* cleaned, const char** err);
std::string history_date_key(const std::string& path);
std::string history_label(const std::string& profile, const std::string& date_key,
                          int ordinal, int same_day_count);
