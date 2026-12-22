#include "config_format.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

const wchar_t* lighteq_config_path()
{
    return L"C:\\ProgramData\\LightEQ\\config.txt";
}

const wchar_t* lighteq_meter_path()
{
    return L"C:\\ProgramData\\LightEQ\\meter.bin";
}

const wchar_t* lighteq_flat_path()
{
    return L"C:\\ProgramData\\LightEQ\\flat.bin";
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

bool load_lighteq_config(const wchar_t* path, LightEqConfig* out)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"rb") != 0 || !f)
        return false;

    std::string data;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.append(buf, n);
    fclose(f);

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
    *out = cfg;
    return true;
}

bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg)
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
    out += "graphic_eq=";
    for (size_t i = 0; i < cfg.bands.size(); i++) {
        if (i)
            out += ",";
        snprintf(buf, sizeof(buf), "%.6g:%.6g", cfg.bands[i].freq, cfg.bands[i].gain);
        out += buf;
    }
    out += "\n";

    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f)
        return false;
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}
