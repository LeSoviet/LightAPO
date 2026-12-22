#include "preset_utils.h"

#include <cstdio>
#include <cstring>

std::string trim_copy(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    return s.substr(a, b - a);
}

bool valid_preset_name(const std::string& raw, std::string* cleaned, const char** err)
{
    std::string n = trim_copy(raw);
    if (n.empty()) {
        if (err) *err = "Preset name cannot be empty";
        return false;
    }
    if (n.size() > 64) {
        if (err) *err = "Preset name is too long";
        return false;
    }
    if (n == "." || n == ".." || n.back() == '.') {
        if (err) *err = "Invalid preset name";
        return false;
    }
    static const char* bad = "<>:\"/\\|?*";
    for (unsigned char c : n) {
        if (c < 32 || strchr(bad, (int)c)) {
            if (err) *err = "Preset name contains invalid characters";
            return false;
        }
    }
    if (cleaned)
        *cleaned = n;
    return true;
}

std::string history_date_key(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    std::string fn = (slash == std::string::npos) ? path : path.substr(slash + 1);
    if (fn.size() >= 8) {
        bool digits = true;
        for (int i = 0; i < 8; i++) {
            if (fn[i] < '0' || fn[i] > '9') {
                digits = false;
                break;
            }
        }
        if (digits)
            return fn.substr(0, 8);
    }
    if (fn.size() > 4 && _stricmp(fn.c_str() + fn.size() - 4, ".txt") == 0)
        fn = fn.substr(0, fn.size() - 4);
    return fn;
}

std::string history_label(const std::string& profile, const std::string& date_key,
                          int ordinal, int same_day_count)
{
    std::string date = date_key;
    if (date_key.size() == 8) {
        for (int i = 0; i < 8; i++) {
            if (date_key[i] < '0' || date_key[i] > '9') {
                date = date_key;
                break;
            }
        }
        if (date.size() == 8 && date_key[0] >= '0' && date_key[0] <= '9')
            date = date_key.substr(0, 4) + "-" + date_key.substr(4, 2) + "-" + date_key.substr(6, 2);
    }
    std::string label = profile + " - " + date;
    if (same_day_count > 1) {
        char suffix[16];
        snprintf(suffix, sizeof(suffix), " *%d", ordinal);
        label += suffix;
    }
    return label;
}
