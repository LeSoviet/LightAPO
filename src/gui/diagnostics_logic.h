#pragma once

#include <cstddef>
#include <string>
#include <vector>

// The text of a problem report, without Windows calls so it can be tested.

struct DiagnosticsSnapshot {
    std::string os;               // "Windows 11 Pro 25H2, build 26200.1"
    std::string language;
    double ui_scale = 1.0;
    std::string theme;

    std::string output;           // empty without one
    int output_rate = 0, output_bits = 0, output_channels = 0;
    bool effect_registered = false, effect_file = false, effect_working = false;
    int outputs = 0, outputs_with_effect = 0;
    bool effect_on_output = false; // on the one in use
    std::vector<std::string> cards;
    std::string realtek_driver;   // version, empty without it

    bool eq_enabled = true;
    std::string eq_mode;
    int band_count = 0;
    double preamp_db = 0.0, bass_db = 0.0, bass_hz = 0.0;
    bool auto_clip = false;
    bool limiter_enabled = false;
    double limiter_ceiling_db = -1.0, limiter_release_ms = 0.0;
    std::string recorder_source;
    std::string latest_version;   // empty when it was not checked

    std::string log_tail, install_tail;
    std::string user_profile;     // its path is never shown
};

// Hides the folder of any user, whoever it is.
std::string hide_user_folders(const std::string& text, const std::string& profile_path);
// What the installer wrote, without the lines that PowerShell adds around it: they have the names
// of the user and of the computer.
std::string installer_lines(const std::string& log);
std::string trim_log_tail(std::string data, bool truncated, int max_lines);

// Ready to paste in a GitHub issue. "what" are the words of the user.
std::string build_report(const DiagnosticsSnapshot& s, const std::string& what, bool with_log);

// Opens a draft in the mail app. Some of them cut long links, so a long text does not go in it:
// then "copied" is true, and the text has to be in the clipboard for the user to paste it.
std::string mail_link(const std::string& address, const std::string& subject, const std::string& body, bool* copied);
