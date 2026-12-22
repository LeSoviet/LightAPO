#include "diagnostics_logic.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <utility>

#include "app_version.h"

static void append_line(std::string& out, const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, args);
    va_end(args);
    out += buf;
    out += "\n";
}

std::string sanitize_report_paths(const std::string& text, const std::string& profile_path)
{
    const std::string& needle = profile_path;
    if (needle.empty())
        return text;
    const std::string replacement = "%USERPROFILE%";
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        bool match = i + needle.size() <= text.size();
        for (size_t j = 0; match && j < needle.size(); j++) {
            char a = text[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b)
                match = false;
        }
        if (match) {
            out += replacement;
            i += needle.size();
        } else {
            out += text[i++];
        }
    }
    return out;
}

std::string format_unix_time(unsigned long t)
{
    if (t == 0)
        return "never";
    time_t tt = (time_t)t;
    tm local = {};
    if (localtime_s(&local, &tt) != 0)
        return "unknown";
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
    return buf;
}

std::string trim_log_tail(std::string data, bool truncated, int max_lines)
{
    if (truncated) {
        size_t nl = data.find('\n');
        if (nl != std::string::npos)
            data.erase(0, nl + 1);
    }
    if (max_lines > 0) {
        int lines = 0;
        for (size_t i = data.size(); i > 0; i--) {
            if (data[i - 1] == '\n' && ++lines > max_lines) {
                data.erase(0, i);
                break;
            }
        }
    }
    while (!data.empty() && (data.back() == '\n' || data.back() == '\r'))
        data.pop_back();
    return data.empty() ? "(empty)" : data;
}

std::string tail_of_text(const std::string& text, size_t max_bytes, int max_lines)
{
    bool truncated = text.size() > max_bytes;
    std::string data = truncated ? text.substr(text.size() - max_bytes) : text;
    return trim_log_tail(std::move(data), truncated, max_lines);
}

std::string format_audio_endpoints(const std::vector<AudioEndpointSnapshot>& endpoints)
{
    std::string out;
    for (const AudioEndpointSnapshot& ep : endpoints) {
        std::string label = ep.name;
        for (char& c : label) {
            if (c == '\r' || c == '\n' || c == '\t')
                c = ' ';
        }
        append_line(out, "Endpoint %s | state=%lu | LightAPO=%s | name=%s | EFX=%s | SFX=%s",
                    ep.guid.c_str(),
                    ep.state,
                    ep.lightapo ? "yes" : "no",
                    label.empty() ? "(unknown)" : label.c_str(),
                    ep.efx.empty() ? "(none)" : ep.efx.c_str(),
                    ep.sfx.empty() ? "(none)" : ep.sfx.c_str());
    }
    if (endpoints.empty())
        out += "Endpoints: none found\n";
    return out;
}

std::string build_diagnostics_report_text(const DiagnosticsSnapshot& s)
{
    std::string out;
    out += "LightAPO diagnostics\n";
    out += "====================\n";
    append_line(out, "Version: %s", LIGHTAPO_VERSION_ANSI);
    append_line(out, "Executable: %s", s.exe_path.c_str());
    append_line(out, "Data directory: %s", s.data_dir.c_str());
    append_line(out, "OS: %s %s build %s.%lu",
                s.os_name.c_str(), s.os_display.c_str(),
                s.os_build.c_str(), s.os_ubr);
    append_line(out, "Locale: %s | UI scale: %.2f | Theme: %s | DPI-aware x64",
                s.locale.c_str(), s.ui_scale, s.dark ? "dark" : "light");

    out += "\n[Settings]\n";
    append_line(out, "EQ: %s | preamp=%.2f dB | low shelf=%.2f dB @ %.0f Hz | bands=%d",
                s.eq_enabled ? "enabled" : "bypassed", s.preamp_db,
                s.lowshelf_gain_db, s.lowshelf_fc, s.band_count);
    char rel_buf[32];
    if (s.limiter_release_ms <= 0.0)
        snprintf(rel_buf, sizeof(rel_buf), "auto");
    else
        snprintf(rel_buf, sizeof(rel_buf), "%.0f ms", s.limiter_release_ms);
    append_line(out, "Limiter: %s | ceiling=%.0f dB | release=%s",
                s.limiter_enabled ? "on" : "off", s.limiter_ceiling_db, rel_buf);
    append_line(out, "Normalizer: %s | target=%.1f dB | boost=+%.1f dB | cut=-%.1f dB | response=%.0f ms",
                s.normalizer_enabled ? "on" : "off", s.normalizer_target_db,
                s.normalizer_max_boost_db, s.normalizer_max_cut_db,
                s.normalizer_response_ms);
    append_line(out, "Profile: %s | profiles available: %d", s.profile.c_str(), s.profile_count);
    append_line(out, "Auto clip: %s | Startup: %s | Close to tray: %s | Always on top: %s",
                s.clip_guard ? "on" : "off", s.startup_enabled ? "on" : "off",
                s.minimize_on_close ? "on" : "off", s.always_on_top ? "on" : "off");
    append_line(out, "Start minimized: %s | Remember position: %s | MPO disabled: %s",
                s.start_minimized ? "on" : "off", s.remember_pos ? "on" : "off",
                s.mpo_disabled ? "yes" : "no");

    out += "\n[Realtek / audio]\n";
    append_line(out, "Realtek driver detected: %s | name=%s | version=%s",
                s.realtek_detected ? "yes" : "no",
                s.driver_name.empty() ? "(none)" : s.driver_name.c_str(),
                s.driver_version.empty() ? "(none)" : s.driver_version.c_str());
    append_line(out, "Mic page available: %s | popup disabled: %s | connectors: %d",
                s.mic_available ? "yes" : "no",
                s.realtek_detected ? (s.realtek_popup_disabled ? "yes" : "no") : "n/a",
                s.connector_count);
    append_line(out, "PinConfigOverrideVerbs key: %s",
                s.pin_config_present ? "present" : "missing");
    if (s.mic_format_ok)
        append_line(out, "Mic format: %d Hz %d-bit %d ch | mic boost: %.1f dB",
                    s.mic_sample_rate, s.mic_bits, s.mic_channels,
                    s.mic_boost_db);
    append_line(out, "Recorder: source=%s | auto-level=%s | mic=%.1f dB | stereo=%.1f dB",
                s.recorder_source.c_str(), s.rec_auto_level ? "on" : "off",
                s.rec_mic_db, s.rec_stereo_db);

    out += "\n[APO registration]\n";
    append_line(out, "CLSID DLL: %s | exists: %s",
                s.dll_path_present ? s.dll_path.c_str() : "(none)",
                s.dll_exists ? "yes" : "no");
    append_line(out, "AudioProcessingObjects key: %s", s.apo_registered ? "present" : "missing");
    out += s.endpoints_text;

    out += "\n[Updates]\n";
    append_line(out, "Auto check: %s | checking: %s | last result: %s",
                s.update_auto ? "on" : "off", s.update_checking ? "yes" : "no",
                s.update_error ? "error" : (s.update_available ? "update available"
                                          : (s.update_checked ? "up to date" : "not checked")));
    append_line(out, "Last check: %s | latest known: %s | current: %s",
                format_unix_time(s.update_last_check).c_str(),
                s.update_latest.empty() ? "(none)" : s.update_latest.c_str(),
                LIGHTAPO_VERSION_ANSI);
    if (!s.update_url.empty())
        append_line(out, "Release URL: %s", s.update_url.c_str());

    out += "\n[lightapo.log tail]\n";
    out += s.log_tail;
    out += "\n\n[install.log tail]\n";
    out += s.install_tail;
    out += "\n";
    return sanitize_report_paths(out, s.user_profile);
}
