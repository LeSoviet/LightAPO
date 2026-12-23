#include "config_format.h"
#include "eq_modes.h"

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

// "<name>-<guid>.bin" in the data folder, or "<name>.bin" without a usable id.
static std::wstring endpoint_file(const wchar_t* name, const wchar_t* endpoint_guid)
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
    return data_dir_ref() + L"\\" + name + (safe.empty() ? L"" : L"-") + safe + L".bin";
}

std::wstring lighteq_flat_path_for_endpoint(const wchar_t* endpoint_guid)
{
    return endpoint_file(L"flat", endpoint_guid);
}

std::wstring lighteq_meter_path_for_endpoint(const wchar_t* endpoint_guid)
{
    return endpoint_file(L"meter", endpoint_guid);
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
    for (EqBand& b : cfg->curve)
        b.gain = limit(b.gain, kBandMin, kBandMax, 0.0);
    if (cfg->mode < EQ_ORIGINAL || cfg->mode > EQ_ADVANCED)
        cfg->mode = EQ_ORIGINAL;
    eq_clamp_points(&cfg->simple, 8);
    eq_clamp_points(&cfg->advanced, (size_t)kEqAdvancedMax);
    cfg->limiter_ceiling_db = limit(cfg->limiter_ceiling_db, kLimiterCeilingMin,
                                    kLimiterCeilingMax, -1.0);
    cfg->limiter_release_ms = limit(cfg->limiter_release_ms, kLimiterReleaseMin,
                                    kLimiterReleaseMax, 0.0);
    cfg->limiter_lookahead_ms = limit(cfg->limiter_lookahead_ms, kLimiterLookaheadMin,
                                      kLimiterLookaheadMax, 3.0);
}

// "freq:gain,freq:gain". Any damaged item makes the whole file invalid.
static bool parse_bands(const std::string& val, std::vector<EqBand>* out)
{
    out->clear();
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
        out->push_back({ freq, gain });
    }
    std::sort(out->begin(), out->end(),
              [](const EqBand& a, const EqBand& b) { return a.freq < b.freq; });
    return true;
}

static const char* const kShapeKeys[] = { "bell", "lowshelf", "highshelf", "lowcut", "highcut", "notch" };

// "shape:freq:gain:q:on". The sound is already in graphic_eq, so a damaged point is only skipped.
static void parse_points(const std::string& val, std::vector<EqPoint>* out)
{
    out->clear();
    size_t start = 0;
    while (start < val.size()) {
        size_t cut = val.find(',', start);
        if (cut == std::string::npos)
            cut = val.size();
        std::string item = trim(val.substr(start, cut - start));
        start = cut + 1;
        char shape[16] = {};
        EqPoint p;
        int on = 1;
        if (sscanf(item.c_str(), "%15[a-z]:%lf:%lf:%lf:%d", shape, &p.freq, &p.gain, &p.q, &on) != 5)
            continue;
        p.on = on != 0;
        for (int i = 0; i < 6; i++)
            if (strcmp(shape, kShapeKeys[i]) == 0) {
                p.shape = (EqShape)i;
                out->push_back(p);
            }
    }
}

static void write_bands(const char* key, const std::vector<EqBand>& bands, std::string* out)
{
    char buf[64];
    *out += key;
    *out += '=';
    for (size_t i = 0; i < bands.size(); i++) {
        snprintf(buf, sizeof(buf), "%s%.6g:%.6g", i ? "," : "", bands[i].freq, bands[i].gain);
        *out += buf;
    }
    *out += '\n';
}

static void write_points(const char* key, const std::vector<EqPoint>& points, std::string* out)
{
    if (points.empty())
        return;
    char buf[96];
    *out += key;
    *out += '=';
    for (size_t i = 0; i < points.size(); i++) {
        const EqPoint& p = points[i];
        snprintf(buf, sizeof(buf), "%s%s:%.6g:%.6g:%.6g:%d", i ? "," : "", kShapeKeys[(int)p.shape],
                 p.freq, p.gain, p.q, p.on ? 1 : 0);
        *out += buf;
    }
    *out += '\n';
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
    std::vector<EqBand> original;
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
        } else if (key == "limiter_enabled") {
            if (val == "0" || _stricmp(val.c_str(), "false") == 0)
                cfg.limiter_enabled = false;
            else if (val == "1" || _stricmp(val.c_str(), "true") == 0)
                cfg.limiter_enabled = true;
            else
                return false;
        } else if (key == "limiter_ceiling_db") {
            if (!parse_double(val, &cfg.limiter_ceiling_db))
                return false;
        } else if (key == "limiter_release_ms") {
            if (!parse_double(val, &cfg.limiter_release_ms))
                return false;
        } else if (key == "limiter_lookahead_ms") {
            if (!parse_double(val, &cfg.limiter_lookahead_ms))
                return false;
        } else if (key == "graphic_eq") {
            saw_graphic = true;
            if (!parse_bands(val, &cfg.curve))
                return false;
        } else if (key == "original_eq") {
            if (!parse_bands(val, &original))
                return false;
        } else if (key == "eq_mode") {
            if (_stricmp(val.c_str(), "simple") == 0)
                cfg.mode = EQ_SIMPLE;
            else if (_stricmp(val.c_str(), "advanced") == 0)
                cfg.mode = EQ_ADVANCED;
        } else if (key == "simple_eq") {
            parse_points(val, &cfg.simple);
        } else if (key == "advanced_eq") {
            parse_points(val, &cfg.advanced);
        }
    }

    if (cfg.mode == EQ_ORIGINAL) {
        if (saw_graphic)
            cfg.bands.swap(cfg.curve);
        cfg.curve.clear();
    } else {
        if (!original.empty())
            cfg.bands = original;
        if (cfg.mode == EQ_SIMPLE && cfg.simple.empty())
            cfg.simple = eq_simple_defaults(6);
    }
    clamp_lighteq_config(&cfg);
    *out = cfg;
    return true;
}

static std::string config_text(const LightEqConfig& cfg)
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
    snprintf(buf, sizeof(buf), "limiter_enabled=%d\n", cfg.limiter_enabled ? 1 : 0);
    out += buf;
    snprintf(buf, sizeof(buf), "limiter_ceiling_db=%.6g\n", cfg.limiter_ceiling_db);
    out += buf;
    snprintf(buf, sizeof(buf), "limiter_release_ms=%.6g\n", cfg.limiter_release_ms);
    out += buf;
    snprintf(buf, sizeof(buf), "limiter_lookahead_ms=%.6g\n", cfg.limiter_lookahead_ms);
    out += buf;
    write_bands("graphic_eq", eq_played_bands(cfg), &out);
    if (cfg.mode != EQ_ORIGINAL) {
        out += cfg.mode == EQ_SIMPLE ? "eq_mode=simple\n" : "eq_mode=advanced\n";
        write_bands("original_eq", cfg.bands, &out);
    }
    write_points("simple_eq", cfg.simple, &out);
    write_points("advanced_eq", cfg.advanced, &out);
    return out;
}

bool same_lighteq_settings(LightEqConfig a, LightEqConfig b)
{
    if (a.mode != b.mode)
        return false;
    a.mode = b.mode = EQ_ORIGINAL; // the curve of the other modes comes from their points
    a.enabled = b.enabled;
    return config_text(a) == config_text(b);
}

bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg)
{
    const std::string out = config_text(cfg);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f)
        return false;
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}
