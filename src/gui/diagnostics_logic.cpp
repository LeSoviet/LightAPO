#include "diagnostics_logic.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "app_version.h"

static std::string format(const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, args);
    va_end(args);
    return buf;
}

static bool same_text(const std::string& text, size_t at, const std::string& other)
{
    const auto plain = [](char c) { return c == '/' ? '\\' : c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; };
    if (other.empty() || at + other.size() > text.size())
        return false;
    for (size_t i = 0; i < other.size(); i++)
        if (plain(text[at + i]) != plain(other[i]))
            return false;
    return true;
}

std::string hide_user_folders(const std::string& text, const std::string& profile_path)
{
    static const std::string kUsers = ":\\Users\\";
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        size_t skip = 0;
        if (same_text(text, i, profile_path)) {
            skip = profile_path.size();
        } else if (same_text(text, i + 1, kUsers)) {
            skip = 1 + kUsers.size();
            while (i + skip < text.size() && !strchr("\\/\r\n\t\"|<>", text[i + skip]))
                skip++;
        }
        if (skip) {
            out += "%USERPROFILE%";
            i += skip;
        } else {
            out += text[i++];
        }
    }
    return out;
}

std::string installer_lines(const std::string& log)
{
    // Rows of asterisks go before and after the header, and before and after the end.
    struct Row { size_t from, to; };
    std::vector<Row> rows;
    for (size_t at = 0; (at = log.find("*****", at)) != std::string::npos;) {
        const size_t end = log.find_first_not_of("*\r\n", at);
        rows.push_back({ at, end == std::string::npos ? log.size() : end });
        at = rows.back().to;
    }
    if (rows.empty())
        return log;
    const size_t n = rows.size();
    if (rows[n - 1].to < log.size()) // it did not finish: one row is the start of the header, with nothing written yet
        return n % 2 ? "" : log.substr(rows[n - 1].to);
    if (n < 2)
        return "";
    const size_t from = n < 3 ? 0 : rows[n - 3].to;
    return log.substr(from, rows[n - 2].from - from);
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

// Inside a block of code, so GitHub shows it as it is.
static std::string code_block(std::string text)
{
    for (size_t at = 0; (at = text.find("```", at)) != std::string::npos;)
        text.replace(at, 3, "'''");
    std::string plain;
    for (char c : text)
        if (c != '\r')
            plain += c;
    return "```\n" + plain + "\n```\n";
}

std::string build_report(const DiagnosticsSnapshot& s, const std::string& what, bool with_log)
{
    const auto on = [](bool value) { return value ? "on" : "off"; };
    std::string out = "### What happened\n" + (what.empty() ? "(describe it here)" : what) + "\n\n### System\n";
    const auto line = [&](const std::string& text) { out += "- " + text + "\n"; };

    line("LightAPO " LIGHTAPO_VERSION_ANSI + (s.latest_version.empty() ? "" : ", latest known " + s.latest_version));
    line(s.os);
    line(format("Screen %.0f %%, theme %s, language %s", s.ui_scale * 100.0, s.theme.c_str(), s.language.c_str()));
    line("Output: " + (s.output.empty() ? "none" : s.output) +
         (s.output_rate ? format(", %.4g kHz, %d-bit, %d channels", s.output_rate / 1000.0, s.output_bits, s.output_channels) : ""));
    line(std::string("Audio effect: ") +
         (!s.effect_registered ? "not registered in Windows" : !s.effect_file ? "its file is missing"
          : !s.effect_on_output ? "not on the output in use" : s.effect_working ? "installed and working" : "installed, no sound now") +
         format(", on %d of %d outputs", s.outputs_with_effect, s.outputs));
    std::string cards;
    for (const std::string& card : s.cards)
        cards += (cards.empty() ? "" : "; ") + card;
    line("Sound cards: " + (cards.empty() ? "none" : cards));
    if (!s.realtek_driver.empty())
        line("Realtek driver: " + s.realtek_driver);
    line(format("Equalizer: %s, %s, %d bands, preamp %.1f dB, bass %.1f dB at %.0f Hz, auto clip %s", on(s.eq_enabled), s.eq_mode.c_str(),
                s.band_count, s.preamp_db, s.bass_db, s.bass_hz, on(s.auto_clip)));
    line(!s.limiter_enabled ? std::string("Limiter: off")
         : format("Limiter: on, ceiling %.1f dB, release ", s.limiter_ceiling_db) +
               (s.limiter_release_ms <= 0.0 ? "auto" : format("%.0f ms", s.limiter_release_ms)));
    line("Recorder: " + s.recorder_source);
    if (with_log)
        out += "\n### Log\n" + code_block(s.log_tail) + "\n### Installation log\n" + code_block(s.install_tail);
    return hide_user_folders(out, s.user_profile);
}

static std::string escaped(const std::string& text)
{
    std::string out;
    for (unsigned char c : text) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '.' || c == '_')
            out += (char)c;
        else
            out += c == '\n' ? "%0D%0A" : format("%%%02X", c);
    }
    return out;
}

std::string mail_link(const std::string& address, const std::string& subject, const std::string& body, bool* copied)
{
    const std::string start = "mailto:" + address + "?subject=" + escaped(subject) + "&body=";
    const std::string whole = start + escaped(body);
    *copied = whole.size() > 1800;
    return *copied ? start + escaped("The report is in the clipboard. Paste it here with Ctrl+V.") : whole;
}
