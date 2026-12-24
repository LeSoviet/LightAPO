#include "config_format.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static std::wstring program_data_base()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"ProgramData", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::wstring(buf, n);
    wchar_t win[MAX_PATH];
    DWORD wn = GetWindowsDirectoryW(win, MAX_PATH);
    if (wn > 0 && wn < MAX_PATH) {
        std::wstring s(win, wn);
        size_t colon = s.find(L':');
        if (colon != std::wstring::npos)
            return s.substr(0, colon + 1) + L"\\ProgramData";
    }
    return L"ProgramData";
}

static const std::wstring& data_dir_ref()
{
    static const std::wstring dir = []() {
        std::wstring base = program_data_base();
        std::wstring new_dir = base + L"\\LightAPO";
        if (GetFileAttributesW(new_dir.c_str()) != INVALID_FILE_ATTRIBUTES)
            return new_dir;
        std::wstring legacy_dir = base + L"\\LightEQ";
        if (GetFileAttributesW(legacy_dir.c_str()) != INVALID_FILE_ATTRIBUTES)
            return legacy_dir;
        return new_dir;
    }();
    return dir;
}

const wchar_t* lighteq_data_dir()
{
    return data_dir_ref().c_str();
}

const wchar_t* lighteq_profiles_dir()
{
    static const std::wstring dir = data_dir_ref() + L"\\profiles";
    return dir.c_str();
}

const wchar_t* lighteq_history_dir()
{
    static const std::wstring dir = data_dir_ref() + L"\\history";
    return dir.c_str();
}

const wchar_t* lighteq_active_profile_path()
{
    static const std::wstring path = data_dir_ref() + L"\\active_profile.txt";
    return path.c_str();
}

const wchar_t* lighteq_config_path()
{
    static const std::wstring path = data_dir_ref() + L"\\config.txt";
    return path.c_str();
}

const wchar_t* lighteq_working_path()
{
    static const std::wstring path = data_dir_ref() + L"\\working.txt";
    return path.c_str();
}

const wchar_t* lighteq_meter_path()
{
    static const std::wstring path = data_dir_ref() + L"\\meter.bin";
    return path.c_str();
}

const wchar_t* lighteq_flat_path()
{
    static const std::wstring path = data_dir_ref() + L"\\flat.bin";
    return path.c_str();
}

std::wstring lighteq_flat_path_for_endpoint(const wchar_t* endpoint_guid)
{
    std::wstring safe;
    if (endpoint_guid) {
        for (const wchar_t* p = endpoint_guid; *p && safe.size() < 64; p++) {
            wchar_t c = *p;
            if ((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') ||
                (c >= L'A' && c <= L'F') || c == L'-')
                safe.push_back(c);
        }
    }
    if (safe.empty())
        return lighteq_flat_path();
    return data_dir_ref() + L"\\flat-" + safe + L".bin";
}

LightEqConfig default_lighteq_config()
{
    LightEqConfig cfg;
    cfg.enabled = true;
    cfg.preamp_db = 0.0;
    cfg.lowshelf_fc = 70.0;
    cfg.lowshelf_gain_db = 0.0;

    static const double freqs[] = {
        20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
        630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300,
        8000, 10000, 12500, 16000, 20000,
    };
    for (double f : freqs)
        cfg.bands.push_back({ f, 0.0 });
    return cfg;
}

static std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    return s.substr(a, b - a);
}

static bool parse_double(const std::string& s, double* out)
{
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    if (end == s.c_str())
        return false;
    while (*end == ' ' || *end == '\t')
        end++;
    if (*end != '\0')
        return false;
    if (!std::isfinite(v))
        return false;
    *out = v;
    return true;
}

static double limit(double v, double lo, double hi, double fallback)
{
    if (!std::isfinite(v))
        return fallback;
    return v < lo ? lo : (v > hi ? hi : v);
}

void clamp_lighteq_config(LightEqConfig* cfg)
{
    cfg->preamp_db = limit(cfg->preamp_db, kPreampMin, kPreampMax, 0.0);
    cfg->lowshelf_gain_db = limit(cfg->lowshelf_gain_db, kBassGainMin, kBassGainMax, 0.0);
    cfg->lowshelf_fc = limit(cfg->lowshelf_fc, kBassFreqMin, kBassFreqMax, 70.0);
    for (EqBand& b : cfg->bands)
        b.gain = limit(b.gain, kBandMin, kBandMax, 0.0);
    cfg->limiter_ceiling_db = limit(cfg->limiter_ceiling_db, kLimiterCeilingMin,
                                    kLimiterCeilingMax, -1.0);
    cfg->limiter_release_ms = limit(cfg->limiter_release_ms, kLimiterReleaseMin,
                                    kLimiterReleaseMax, 0.0);
    cfg->limiter_lookahead_ms = limit(cfg->limiter_lookahead_ms, kLimiterLookaheadMin,
                                      kLimiterLookaheadMax, 3.0);
    cfg->mixer.master_volume = (float)limit(cfg->mixer.master_volume, 0.0, 1.0, 1.0);
    for (PresetMixerApp& app : cfg->mixer.apps) {
        app.volume = (float)limit(app.volume, 0.0, 1.0, 1.0);
        app.pan = (float)limit(app.pan, -1.0, 1.0, 0.0);
    }
}

// The audio service reads this file and any user can write it. A real one is under 1 KB.
static const size_t kMaxConfigBytes = 256 * 1024;

bool load_lighteq_config(const wchar_t* path, LightEqConfig* out)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"rb") != 0 || !f)
        return false;

    std::string data;
    char buf[4096];
    size_t n;
    while (data.size() <= kMaxConfigBytes && (n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.append(buf, n);
    fclose(f);
    if (data.size() > kMaxConfigBytes)
        return false;

    LightEqConfig cfg = default_lighteq_config();
    bool saw_graphic = false;

    size_t pos = 0;
    while (pos <= data.size()) {
        size_t eol = data.find('\n', pos);
        if (eol == std::string::npos)
            eol = data.size();
        std::string line = trim(data.substr(pos, eol - pos));
        pos = eol + 1;

        if (line.empty() || line[0] == '#')
            continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos)
            return false;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));

        if (key == "enabled") {
            if (val == "0" || _stricmp(val.c_str(), "false") == 0)
                cfg.enabled = false;
            else if (val == "1" || _stricmp(val.c_str(), "true") == 0)
                cfg.enabled = true;
            else
                return false;
        } else if (key == "preamp_db") {
            if (!parse_double(val, &cfg.preamp_db))
                return false;
        } else if (key == "lowshelf_fc") {
            if (!parse_double(val, &cfg.lowshelf_fc) || cfg.lowshelf_fc <= 0.0)
                return false;
        } else if (key == "lowshelf_gain_db") {
            if (!parse_double(val, &cfg.lowshelf_gain_db))
                return false;
        } else if (key == "limiter_enabled" || key == "limiter_ceiling_db" ||
                   key == "limiter_release_ms" || key == "limiter_lookahead_ms") {
            cfg.limiter_present = true;
            if (key == "limiter_enabled") {
                if (val == "0" || _stricmp(val.c_str(), "false") == 0)
                    cfg.limiter_enabled = false;
                else if (val == "1" || _stricmp(val.c_str(), "true") == 0)
                    cfg.limiter_enabled = true;
                else
                    return false;
            } else {
                double* target = key == "limiter_ceiling_db" ? &cfg.limiter_ceiling_db
                               : key == "limiter_release_ms" ? &cfg.limiter_release_ms
                                                             : &cfg.limiter_lookahead_ms;
                if (!parse_double(val, target))
                    return false;
            }
        } else if (key == "auto_clip") {
            if (val == "0" || _stricmp(val.c_str(), "false") == 0)
                cfg.auto_clip = false;
            else if (val == "1" || _stricmp(val.c_str(), "true") == 0)
                cfg.auto_clip = true;
            else
                return false;
            cfg.clip_present = true;
        } else if (key == "preset_mixer") {
            if (val == "0" || _stricmp(val.c_str(), "false") == 0)
                cfg.mixer.present = false;
            else if (val == "1" || _stricmp(val.c_str(), "true") == 0)
                cfg.mixer.present = true;
            else
                return false;
        } else if (key == "master_volume") {
            double v = 0.0;
            if (!parse_double(val, &v))
                return false;
            cfg.mixer.has_master = true;
            cfg.mixer.master_volume = (float)v;
        } else if (key == "mixer_app") {
            size_t cut1 = val.find('|');
            size_t cut2 = cut1 == std::string::npos ? cut1 : val.find('|', cut1 + 1);
            size_t cut3 = cut2 == std::string::npos ? cut2 : val.find('|', cut2 + 1);
            if (cut3 == std::string::npos)
                return false;
            std::string app = trim(val.substr(0, cut1));
            double volume = 0.0, pan = 0.0;
            if (app.empty() || !parse_double(trim(val.substr(cut1 + 1, cut2 - cut1 - 1)), &volume) ||
                !parse_double(trim(val.substr(cut2 + 1, cut3 - cut2 - 1)), &pan))
                return false;
            std::string muted = trim(val.substr(cut3 + 1));
            PresetMixerApp entry;
            entry.app = app;
            entry.volume = (float)volume;
            entry.pan = (float)pan;
            if (muted == "0" || _stricmp(muted.c_str(), "false") == 0)
                entry.muted = false;
            else if (muted == "1" || _stricmp(muted.c_str(), "true") == 0)
                entry.muted = true;
            else
                return false;
            cfg.mixer.apps.push_back(entry);
        } else if (key == "graphic_eq") {
            saw_graphic = true;
            cfg.bands.clear();
            size_t start = 0;
            while (start <= val.size()) {
                size_t cut = val.find_first_of(",;", start);
                if (cut == std::string::npos)
                    cut = val.size();
                std::string item = trim(val.substr(start, cut - start));
                start = cut + 1;
                if (item.empty())
                    continue;
                char* end = nullptr;
                double freq = strtod(item.c_str(), &end);
                if (end == item.c_str() || !(freq > 0.0))
                    return false;
                while (*end == ' ' || *end == '\t')
                    end++;
                if (*end != ':' && *end != ' ')
                    return false;
                char* end2 = nullptr;
                double gain = strtod(end + 1, &end2);
                if (end2 == end + 1)
                    return false;
                while (*end2 == ' ' || *end2 == '\t')
                    end2++;
                if (*end2 != '\0')
                    return false;
                if (!std::isfinite(freq) || !std::isfinite(gain))
                    return false;
                cfg.bands.push_back({ freq, gain });
            }
            std::sort(cfg.bands.begin(), cfg.bands.end(),
                      [](const EqBand& a, const EqBand& b) { return a.freq < b.freq; });
        }
    }

    (void)saw_graphic;
    clamp_lighteq_config(&cfg);
    *out = cfg;
    return true;
}

static std::string serialize_config(const LightEqConfig& cfg, bool include_limiter,
                                    const PresetMixerState* mixer, bool include_clip)
{
    std::string out;
    char buf[128];
    snprintf(buf, sizeof(buf), "enabled=%d\n", cfg.enabled ? 1 : 0);
    out += buf;
    snprintf(buf, sizeof(buf), "preamp_db=%.6g\n", cfg.preamp_db);
    out += buf;
    snprintf(buf, sizeof(buf), "lowshelf_fc=%.6g\n", cfg.lowshelf_fc);
    out += buf;
    snprintf(buf, sizeof(buf), "lowshelf_gain_db=%.6g\n", cfg.lowshelf_gain_db);
    out += buf;
    if (include_limiter) {
        snprintf(buf, sizeof(buf), "limiter_enabled=%d\n", cfg.limiter_enabled ? 1 : 0);
        out += buf;
        snprintf(buf, sizeof(buf), "limiter_ceiling_db=%.6g\n", cfg.limiter_ceiling_db);
        out += buf;
        snprintf(buf, sizeof(buf), "limiter_release_ms=%.6g\n", cfg.limiter_release_ms);
        out += buf;
        snprintf(buf, sizeof(buf), "limiter_lookahead_ms=%.6g\n", cfg.limiter_lookahead_ms);
        out += buf;
    }
    out += "graphic_eq=";
    for (size_t i = 0; i < cfg.bands.size(); i++) {
        if (i)
            out += ",";
        snprintf(buf, sizeof(buf), "%.6g:%.6g", cfg.bands[i].freq, cfg.bands[i].gain);
        out += buf;
    }
    out += "\n";
    if (include_clip) {
        snprintf(buf, sizeof(buf), "auto_clip=%d\n", cfg.auto_clip ? 1 : 0);
        out += buf;
    }
    if (mixer && mixer->present) {
        out += "preset_mixer=1\n";
        if (mixer->has_master) {
            snprintf(buf, sizeof(buf), "master_volume=%.6g\n", (double)mixer->master_volume);
            out += buf;
        }
        for (const PresetMixerApp& app : mixer->apps) {
            if (app.app.empty() || app.app.find_first_of("|\r\n") != std::string::npos)
                continue;
            out += "mixer_app=" + app.app + "|";
            snprintf(buf, sizeof(buf), "%.6g|%.6g|%d\n", (double)app.volume, (double)app.pan,
                     app.muted ? 1 : 0);
            out += buf;
        }
    }
    return out;
}

static bool write_config_text(const wchar_t* path, const std::string& out)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f)
        return false;
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}

bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg)
{
    return write_config_text(path, serialize_config(cfg, true, nullptr, false));
}

bool save_preset_config(const wchar_t* path, const LightEqConfig& cfg, int scope,
                        const PresetMixerState& mixer)
{
    return write_config_text(path, serialize_config(cfg, scope >= kPresetScopeFull,
                                                    scope >= kPresetScopeMixer ? &mixer : nullptr,
                                                    true));
}
