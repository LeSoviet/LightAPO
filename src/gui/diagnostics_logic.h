#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Pure diagnostics helpers shared by the GUI and tests (no Win32/UI calls).

struct AudioEndpointSnapshot {
    std::string guid;
    unsigned long state = 0xFFFFFFFF;
    bool lightapo = false;
    std::string name;
    std::string efx;
    std::string sfx;
};

struct DiagnosticsSnapshot {
    // System/header
    std::string exe_path;
    std::string data_dir;
    std::string os_name;
    std::string os_display;
    std::string os_build;
    unsigned long os_ubr = 0;
    std::string locale;
    double ui_scale = 1.0;
    bool dark = false;

    // Settings
    bool eq_enabled = true;
    double preamp_db = 0.0;
    double lowshelf_gain_db = 0.0;
    double lowshelf_fc = 0.0;
    int band_count = 0;
    bool limiter_enabled = false;
    double limiter_ceiling_db = -1.0;
    double limiter_release_ms = 0.0;
    bool normalizer_enabled = false;
    double normalizer_target_db = 0.0;
    double normalizer_max_boost_db = 10.0;
    double normalizer_max_cut_db = 25.0;
    double normalizer_response_ms = 1000.0;
    std::string profile;
    int profile_count = 0;
    bool clip_guard = false;
    bool startup_enabled = false;
    bool minimize_on_close = true;
    bool always_on_top = false;
    bool start_minimized = false;
    bool remember_pos = false;
    bool mpo_disabled = false;

    // Realtek / audio
    bool realtek_detected = false;
    std::string driver_name;
    std::string driver_version;
    bool mic_available = false;
    bool realtek_popup_disabled = false;
    int connector_count = 0;
    bool pin_config_present = false;
    bool mic_format_ok = false;
    int mic_sample_rate = 0;
    int mic_bits = 0;
    int mic_channels = 0;
    double mic_boost_db = 0.0;
    std::string recorder_source;
    bool rec_auto_level = true;
    double rec_mic_db = 0.0;
    double rec_stereo_db = 0.0;

    // APO registration
    bool dll_path_present = false;
    std::string dll_path;
    bool dll_exists = false;
    bool apo_registered = false;
    std::string endpoints_text;

    // Updates
    bool update_auto = true;
    bool update_checking = false;
    bool update_error = false;
    bool update_available = false;
    bool update_checked = false;
    unsigned long update_last_check = 0;
    std::string update_latest;
    std::string update_url;

    // Logs and redaction
    std::string log_tail;
    std::string install_tail;
    std::string user_profile;
};

std::string sanitize_report_paths(const std::string& text, const std::string& profile_path);
std::string format_unix_time(unsigned long t);
std::string trim_log_tail(std::string data, bool truncated, int max_lines);
std::string tail_of_text(const std::string& text, size_t max_bytes, int max_lines);
std::string format_audio_endpoints(const std::vector<AudioEndpointSnapshot>& endpoints);
std::string build_diagnostics_report_text(const DiagnosticsSnapshot& snapshot);
