#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "apo_engine.h"
#include "config_format.h"
#include "preset_utils.h"
#include "presets_logic.h"
#include "update_check.h"
#include "mixer_logic.h"

static const double kTwoPi = 6.28318530717958647692;
static int g_failures = 0;

static void check(bool ok, const char* name, double value)
{
    printf("%s %s (%.6g)\n", ok ? "PASS" : "FAIL", name, value);
    if (!ok)
        g_failures++;
}

static std::vector<float> sine(double hz, double sr, int channels, unsigned frames)
{
    std::vector<float> v((size_t)frames * channels);
    for (size_t i = 0; i < v.size(); i++)
        v[i] = (float)(0.1 * std::sin(kTwoPi * hz * (double)(i / channels) / sr));
    return v;
}

// Steady-state gain at one frequency, measured over the last second.
static double gain_db(const LightEqConfig& cfg, double hz)
{
    const unsigned sr = 48000, frames = 2 * sr;
    EqEngine eng;
    if (!eng.init(cfg, sr, 1))
        return NAN;
    std::vector<float> in = sine(hz, sr, 1, frames), out(frames);
    eng.process(out.data(), in.data(), frames);
    double a = 0.0, b = 0.0;
    for (unsigned i = sr; i < frames; i++) {
        double w = kTwoPi * hz * i / sr;
        a += out[i] * std::sin(w);
        b += out[i] * std::cos(w);
    }
    return 20.0 * std::log10(2.0 * std::sqrt(a * a + b * b) / sr / 0.1);
}

// Highest absolute output sample, or -1 if any sample is not finite.
static double peak(const LightEqConfig& cfg, double sr, float bad_sample = 0.0f)
{
    EqEngine eng;
    if (!eng.init(cfg, sr, 2))
        return -1.0;
    const unsigned frames = 48000;
    std::vector<float> in = sine(sr / 100.0, sr, 2, frames), out(in.size());
    if (bad_sample != 0.0f)
        in[2000] = bad_sample;
    eng.process(out.data(), in.data(), frames);
    double p = 0.0;
    for (float v : out) {
        if (!std::isfinite(v))
            return -1.0;
        p = std::fmax(p, std::fabs(v));
    }
    return p;
}

static bool load_text(const char* text, LightEqConfig* cfg)
{
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, dir) || !GetTempFileNameW(dir, L"leq", 0, path))
        return false;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f)
        return false;
    fputs(text, f);
    fclose(f);
    bool ok = load_lighteq_config(path, cfg);
    DeleteFileW(path);
    return ok;
}

static void run_checks()
{
    const LightEqConfig flat = default_lighteq_config();
    for (double hz : { 31.0, 100.0, 1000.0, 10000.0 }) {
        double g = gain_db(flat, hz);
        check(std::fabs(g) < 0.05, "flat curve is 0 dB", g);
    }
    {
        EqEngine eng;
        const unsigned frames = 4800;
        std::vector<float> in = sine(440.0, 48000.0, 2, frames), out(in.size());
        bool ok = eng.init(flat, 48000.0, 2);
        eng.process(out.data(), in.data(), frames);
        const size_t delay = (size_t)eng.latency_samples() * 2;
        bool same = ok && eng.latency_samples() == 127 && delay > 0;
        for (size_t i = delay; same && i < out.size(); i++)
            same = out[i] == in[i - delay];
        check(same, "flat curve keeps latency and passes audio", (double)eng.latency_samples());
    }

    LightEqConfig cfg = flat;
    for (EqBand& b : cfg.bands)
        if (b.freq == 1000.0)
            b.gain = 6.0;
    double g = gain_db(cfg, 1000.0);
    check(std::fabs(g - 6.0) < 0.2, "+6 dB band at 1 kHz", g);
    g = gain_db(cfg, 100.0);
    check(std::fabs(g) < 0.1, "+6 dB band leaves 100 Hz alone", g);

    cfg = flat;
    cfg.preamp_db = -12.0;
    g = gain_db(cfg, 1000.0);
    check(std::fabs(g + 12.0) < 0.05, "-12 dB preamp", g);

    cfg = flat;
    cfg.lowshelf_gain_db = 6.0;
    g = gain_db(cfg, 20.0);
    check(g > 5.5 && g < 6.2, "+6 dB low shelf at 20 Hz", g);

    // Extreme values reach the engine directly, without the config parser.
    cfg = flat;
    cfg.preamp_db = 1e5;
    double p = peak(cfg, 48000.0);
    check(p > 0.0 && p < 3.3, "huge preamp is limited to +30 dB", p);
    cfg = flat;
    cfg.lowshelf_fc = 30000.0;
    cfg.lowshelf_gain_db = 1e4;
    p = peak(cfg, 48000.0);
    check(p > 0.0 && p < 1.1, "extreme low shelf stays stable", p);
    p = peak(cfg, 400.0);
    check(p > 0.0 && p < 1.1, "low shelf near Nyquist stays stable", p);
    cfg = flat;
    cfg.bands[5].gain = 1e4;
    p = peak(cfg, 48000.0);
    check(p >= 0.0, "extreme band gain stays finite", p);
    cfg = flat;
    cfg.preamp_db = NAN;
    p = peak(cfg, 48000.0);
    check(p > 0.09 && p < 0.11, "NaN preamp falls back to 0 dB", p);
    cfg = flat;
    cfg.lowshelf_gain_db = 6.0;
    p = peak(cfg, 48000.0, NAN);
    check(p > 0.0 && p < 0.3, "NaN input does not poison the filters", p);
    p = peak(cfg, 48000.0, INFINITY);
    check(p > 0.0 && p < 0.3, "Inf input does not poison the filters", p);

    cfg = flat;
    cfg.enabled = false;
    EqEngine eng;
    const unsigned frames = 4800;
    std::vector<float> in = sine(440.0, 48000.0, 2, frames), out(in.size());
    bool same = eng.init(cfg, 48000.0, 2);
    eng.process(out.data(), in.data(), frames);
    const size_t delay = (size_t)eng.latency_samples() * 2;
    for (size_t i = delay; i < out.size(); i++)
        same = same && out[i] == in[i - delay];
    check(same, "bypass equals delayed input", (double)eng.latency_samples());

    bool ok = load_text("preamp_db=60\nlowshelf_fc=30000\nlowshelf_gain_db=-99\ngraphic_eq=1000:99\n", &cfg);
    check(ok && cfg.preamp_db == kPreampMax && cfg.lowshelf_fc == kBassFreqMax &&
          cfg.lowshelf_gain_db == kBassGainMin && cfg.bands.size() == 1 &&
          cfg.bands[0].gain == kBandMax, "parser clamps out-of-range values", cfg.preamp_db);
    ok = load_text("preamp_db=-5.5\nlowshelf_fc=65\nlowshelf_gain_db=7.5\n", &cfg);
    check(ok && cfg.preamp_db == -5.5 && cfg.lowshelf_fc == 65.0 && cfg.lowshelf_gain_db == 7.5,
          "parser keeps valid values", cfg.preamp_db);
    for (const char* bad : { "preamp_db=abc\n", "preamp_db=nan\n", "lowshelf_fc=0\n",
                             "enabled=maybe\n", "graphic_eq=1000\n", "no equals sign\n" })
        check(!load_text(bad, &cfg), "parser rejects invalid config", 0.0);

    ok = load_text("limiter_enabled=1\nlimiter_ceiling_db=-6\nlimiter_release_ms=100\n", &cfg);
    check(ok && cfg.limiter_enabled && cfg.limiter_ceiling_db == -6.0 &&
          cfg.limiter_release_ms == 100.0, "parser reads limiter settings", 0);
    ok = load_text("preamp_db=0\n", &cfg);
    check(ok && !cfg.limiter_enabled && cfg.limiter_ceiling_db == -1.0 &&
          cfg.limiter_release_ms == 0.0, "limiter defaults: off, -1 dB, automatic", 0);
    ok = load_text("limiter_enabled=0\nlimiter_ceiling_db=-99\nlimiter_release_ms=-5\n", &cfg);
    check(ok && !cfg.limiter_enabled && cfg.limiter_ceiling_db == kLimiterCeilingMin &&
          cfg.limiter_release_ms == kLimiterReleaseMin, "parser clamps limiter settings", 0);

    {
        // Limiter: ceiling, linked channels, passthrough below ceiling and latency.
        LightEqConfig lim = default_lighteq_config();
        lim.limiter_enabled = true;
        lim.limiter_ceiling_db = -6.0;
        lim.limiter_release_ms = 50.0;
        EqEngine eng;
        const unsigned sr = 48000, frames = 24000;
        bool ok_init = eng.init(lim, sr, 2);
        std::vector<float> in(frames * 2), out(frames * 2);
        for (unsigned i = 0; i < frames; i++) {
            float v = (float)(0.9 * std::sin(kTwoPi * 440.0 * i / sr));
            in[2 * i] = v;
            in[2 * i + 1] = v * 0.5f;
        }
        eng.process(out.data(), in.data(), frames);
        const double ceiling = std::pow(10.0, -6.0 / 20.0);
        double max_out = 0.0, ratio_err = 0.0;
        for (unsigned i = 2000; i < frames; i++) {
            double l = std::fabs(out[2 * i]);
            double r = std::fabs(out[2 * i + 1]);
            if (l > max_out) max_out = l;
            if (l > 0.01)
                ratio_err = std::fmax(ratio_err, std::fabs(r - 0.5 * l));
        }
        check(ok_init && max_out <= ceiling * 1.001 && max_out > ceiling * 0.5,
              "limiter holds output below ceiling", max_out);
        check(ratio_err < 1e-4, "limiter applies shared gain to both channels", ratio_err);
        check(eng.latency_samples() == 127 + 144, "limiter adds 3 ms lookahead latency",
              (double)eng.latency_samples());

        LightEqConfig pass = lim;
        pass.limiter_ceiling_db = -1.0;
        EqEngine eng2;
        std::vector<float> in_q(frames * 2), out_q(frames * 2);
        for (unsigned i = 0; i < frames; i++) {
            float v = (float)(0.1 * std::sin(kTwoPi * 440.0 * i / sr));
            in_q[2 * i] = v;
            in_q[2 * i + 1] = -v;
        }
        bool ok2 = eng2.init(pass, sr, 2);
        eng2.process(out_q.data(), in_q.data(), frames);
        const size_t delay = (size_t)eng2.latency_samples() * 2;
        double max_diff = 0.0;
        for (size_t i = delay; i < out_q.size(); i++)
            max_diff = std::fmax(max_diff, std::fabs(out_q[i] - in_q[i - delay]));
        check(ok2 && max_diff < 1e-6, "limiter passes quiet signal unchanged",
              max_diff);
    }

    ok = load_text("limiter_lookahead_ms=6\n", &cfg);
    check(ok && cfg.limiter_lookahead_ms == 6.0, "parser reads the limiter lookahead", 0);
    ok = load_text("limiter_lookahead_ms=99\n", &cfg);
    check(ok && cfg.limiter_lookahead_ms == kLimiterLookaheadMax, "parser clamps the limiter lookahead", 0);
    ok = load_text("limiter_enabled=1\n", &cfg);
    check(ok && cfg.limiter_lookahead_ms == 3.0, "lookahead defaults to 3 ms", 0);

    AppVersion current{ 1, 2, 12 };
    check(version_is_newer("1.2.13", current), "update check detects newer patch", 0);
    check(!version_is_newer("1.2.12", current), "update check rejects same version", 0);
    check(!version_is_newer("1.2.11", current), "update check rejects older version", 0);
    check(version_is_newer("v2.0.0", current), "update check accepts v prefix", 0);
    check(!version_is_newer("not-a-version", current), "update check rejects invalid version", 0);
    std::string ver, url;
    bool release_ok = parse_latest_release(
        "{\"tag_name\": \"v1.2.13\", \"html_url\": "
        "\"https://github.com/LeSoviet/LightAPO/releases/tag/v1.2.13\"}",
        &ver, &url);
    check(release_ok && ver == "1.2.13" && url.find("/releases/tag/v1.2.13") != std::string::npos,
          "release JSON parsed", 0);
    check(!parse_latest_release(
              "{\"tag_name\":\"v1.2.13\",\"html_url\":\"https://evil.example/x\"}", &ver, &url),
          "release URL validated", 0);
    check(!parse_latest_release("{\"tag_name\":\"v1.2.13\"}", &ver, &url),
          "missing release URL rejected", 0);

    std::string cleaned;
    const char* err = nullptr;
    bool name_ok = valid_preset_name("  Rock  ", &cleaned, &err);
    check(name_ok && cleaned == "Rock", "preset name trims whitespace", 0);
    check(!valid_preset_name("   ", &cleaned, &err), "preset name rejects empty", 0);
    check(!valid_preset_name(std::string(65, 'a'), &cleaned, &err), "preset name rejects long names", 0);
    check(!valid_preset_name("bad/name", &cleaned, &err), "preset name rejects separators", 0);
    check(!valid_preset_name("name.", &cleaned, &err), "preset name rejects trailing dot", 0);
    check(!valid_preset_name("..", &cleaned, &err), "preset name rejects dot-dot", 0);
    check(history_date_key("C:\\x\\20261222-101010.txt") == "20261222",
          "history date key from timestamp file", 0);
    check(history_label("GPRO", "20261222", 2, 3) == "GPRO - 2026-12-22 *2",
          "history label with duplicate suffix", 0);
    check(history_label("GPRO", "20261222", 1, 1) == "GPRO - 2026-12-22",
          "history label single entry", 0);

    std::wstring ep_path =
        lighteq_flat_path_for_endpoint(L"{19FA7E5E-575C-4D03-B8B2-5AB94650F157}");
    check(ep_path.find(L"flat-19FA7E5E-575C-4D03-B8B2-5AB94650F157.bin") != std::wstring::npos,
          "endpoint flat path uses sanitized GUID", 0);
    check(lighteq_flat_path_for_endpoint(nullptr) == std::wstring(lighteq_flat_path()),
          "endpoint flat path falls back to legacy", 0);
}

static std::vector<float> run_limiter(double release_ms, const std::vector<float>& in)
{
    LightEqConfig cfg = default_lighteq_config();
    cfg.limiter_enabled = true;
    cfg.limiter_ceiling_db = -1.0;
    cfg.limiter_release_ms = release_ms;
    EqEngine eng;
    std::vector<float> out(in.size());
    if (eng.init(cfg, 48000, 2))
        eng.process(out.data(), in.data(), (unsigned)(in.size() / 2));
    return out;
}

static double peak_db(const std::vector<float>& v)
{
    double p = 1e-9;
    for (float x : v)
        p = std::fmax(p, std::fabs(x));
    return 20.0 * std::log10(p);
}

static void run_limiter_checks()
{
    const int sr = 48000;
    for (double release : { 0.0, 50.0, 400.0 }) {
        // A second peak arrives while the gain is held for the first one.
        std::vector<float> v(sr * 2, 0.0f);
        v[sr] = v[sr + 1] = 2.0f;
        v[sr + 192] = v[sr + 193] = 1.99f;
        double p = peak_db(run_limiter(release, v));
        check(p > -1.1 && p <= -0.9999, "limiter holds the ceiling for close peaks, dBFS", p);

        unsigned s = 1;
        for (float& x : v) {
            s = s * 1664525u + 1013904223u;
            x = (float)(((s >> 8) % 2000 / 1000.0 - 1.0) * ((s >> 20) % 50 == 0 ? 8.0 : 0.7));
        }
        p = peak_db(run_limiter(release, v));
        check(p > -1.1 && p <= -0.9999, "limiter holds the ceiling for noise, dBFS", p);
    }
    for (double hz : { 40.0, 100.0, 1000.0 }) {
        std::vector<float> v(sr * 2 * 4);
        for (size_t i = 0; i < v.size(); i++)
            v[i] = (float)(2.0 * std::sin(kTwoPi * hz * (double)(i / 2) / sr));
        std::vector<float> o = run_limiter(0.0, v);
        double a = 0.0, b = 0.0, rest = 0.0;
        for (int i = 0; i < sr; i++) {
            a += o[2 * (sr * 3 + i)] * std::sin(kTwoPi * hz * i / sr) * 2.0 / sr;
            b += o[2 * (sr * 3 + i)] * std::cos(kTwoPi * hz * i / sr) * 2.0 / sr;
        }
        for (int i = 0; i < sr; i++) {
            double e = o[2 * (sr * 3 + i)] - a * std::sin(kTwoPi * hz * i / sr)
                       - b * std::cos(kTwoPi * hz * i / sr);
            rest += e * e;
        }
        double d = 100.0 * std::sqrt(rest / sr) / std::sqrt((a * a + b * b) / 2.0);
        check(d < 0.01, "limiter distortion on a sustained tone, percent", d);
    }
    {
        // The right channel is constant, so it shows the shared gain directly.
        std::vector<float> v(sr * 2 * 5);
        for (size_t i = 0; i < v.size() / 2; i++) {
            v[2 * i] = i > sr && i < sr * 1.05 ? 3.0f : 0.0f;
            v[2 * i + 1] = 0.5f;
        }
        std::vector<float> o = run_limiter(0.0, v);
        double jump = 0.0;
        for (size_t i = sr / 2; i + 1 < o.size() / 2; i++)
            jump = std::fmax(jump, std::fabs(20.0 * std::log10(o[2 * i + 3] / o[2 * i + 1])));
        check(jump < 0.4, "limiter gain moves gradually, dB per sample", jump);
        check(o.back() > 0.497f, "limiter gain recovers after the peak", o.back());
    }
    {
        // Loud hits of 120 ms at 120 BPM: automatic release must not stay pressed down.
        const int beat = sr / 2;
        std::vector<float> v(beat * 2 * 16);
        for (int i = 0; i < beat * 16; i++) {
            const double t = (double)(i % beat) / sr;
            v[2 * i] = t < 0.12 ? (float)(3.5 * std::sin(kTwoPi * 60.0 * t) * (1.0 - t / 0.12)) : 0.0f;
            v[2 * i + 1] = 0.1f;
        }
        std::vector<float> o = run_limiter(0.0, v);
        const double db = 20.0 * std::log10(o[2 * (beat * 15 + sr / 5) + 1] / 0.1);
        check(db > -1.0, "automatic release recovers between beats, dB", db);
    }
}

static void run_mixer_checks()
{
    float l = 0.0f, r = 0.0f;
    pan_to_gains(0.0f, &l, &r);
    check(l == 1.0f && r == 1.0f, "centered pan keeps both sides", 0.0);
    pan_to_gains(-1.0f, &l, &r);
    check(l == 1.0f && r == 0.0f, "full left pan silences the right", r);
    bool same = true;
    for (float p : { -1.0f, -0.4f, 0.0f, 0.25f, 1.0f }) {
        pan_to_gains(p, &l, &r);
        same = same && std::fabs(gains_to_pan(l, r) - p) < 1e-5f;
    }
    check(same, "pan survives a round trip", 0.0);
    check(std::fabs(volume_to_fader(fader_to_volume(0.37f)) - 0.37f) < 1e-5f,
          "fader survives a round trip", 0.0);

    const SoloState::Keys all = { L"a", L"b", L"c" };
    SoloState s;
    s.observe(L"a", false);
    s.observe(L"b", false);
    s.observe(L"c", true); // muted by the user
    s.click(L"a", false);
    s.update_held(all);
    check(!s.should_mute(L"a") && s.should_mute(L"b") && s.should_mute(L"c"), "solo mutes the rest", 0.0);
    check(s.held() == SoloState::Keys({ L"b" }), "only solo mutes are held", 0.0);
    s.click(L"b", true);
    s.update_held(all);
    check(!s.should_mute(L"a") && !s.should_mute(L"b") && s.held().empty(), "ctrl+click adds to the solo", 0.0);
    s.click(L"b", false);
    check(s.should_mute(L"a") && !s.should_mute(L"b"), "plain click solos only one", 0.0);
    s.click(L"b", false);
    s.update_held(all);
    check(!s.any_solo() && !s.should_mute(L"a") && s.should_mute(L"c"), "clearing keeps the user's mute", 0.0);

    // "b" closes while silenced by a solo and opens again later.
    s.click(L"a", false);
    s.update_held(all);
    s.keep_only({ L"a" });
    s.clear();
    s.update_held({ L"a" });
    check(s.held().count(L"b") == 1, "a closed app stays listed to be unmuted", 0.0);
    s.observe(L"b", true); // Windows remembered the mute
    s.update_held({ L"a", L"b" });
    check(!s.should_mute(L"b") && s.held().count(L"b") == 0, "and is unmuted when it returns", 0.0);

    // LightAPO closed unexpectedly during a solo.
    SoloState next;
    next.set_held({ L"b" });
    next.observe(L"b", true);
    next.observe(L"c", true);
    check(!next.should_mute(L"b") && next.should_mute(L"c"), "restart undoes solo mutes only", 0.0);

    s = SoloState();
    s.observe(L"a", false);
    s.observe(L"b", false);
    s.click(L"a", false);
    s.keep_only({ L"b" });
    check(!s.should_mute(L"b"), "closing the soloed app ends the solo", 0.0);
}

static void run_presets_checks()
{
    check(preset_close_hit(596, 14) && preset_close_hit(660, 44) && !preset_close_hit(595, 14) &&
          !preset_close_hit(660, 45), "preset close button hit area", 0.0);
    check(preset_btn_at(20, 482) == PA_SAVE && preset_btn_at(104, 514) == PA_SAVE &&
          preset_btn_at(105, 514) == 0 && preset_btn_at(112, 482) == PA_SAVE_AS &&
          preset_btn_at(230, 482) == PA_RENAME && preset_btn_at(422, 514) == PA_DELETE &&
          preset_btn_at(430, 490) == 0, "preset action buttons hit area", 0.0);
    check(preset_btn_disabled("Default", PA_RENAME) && preset_btn_disabled("Default", PA_DELETE) &&
          !preset_btn_disabled("Default", PA_SAVE) && !preset_btn_disabled("Rock", PA_RENAME),
          "preset buttons disabled on Default", 0.0);
    check(preset_slot_at(20, kPresetListY, kPresetLeftX, kPresetLeftW) == 0 &&
          preset_slot_at(326, kPresetListY + kPresetRowPitch, kPresetLeftX, kPresetLeftW) == 1 &&
          preset_slot_at(327, kPresetListY, kPresetLeftX, kPresetLeftW) == -1 &&
          preset_slot_at(100, kPresetListY + kPresetRowH, kPresetLeftX, kPresetLeftW) == 0 &&
          preset_slot_at(100, kPresetListY + kPresetRowH + 1, kPresetLeftX, kPresetLeftW) == -1 &&
          preset_slot_at(100, kPresetListY + 7 * kPresetRowPitch, kPresetLeftX, kPresetLeftW) == 7 &&
          preset_slot_at(100, kPresetListY + 8 * kPresetRowPitch, kPresetLeftX, kPresetLeftW) == -1,
          "preset list slots map click rows", 0.0);
    check(preset_clamp_scroll(20, 99) == 12 && preset_clamp_scroll(20, -3) == 0 &&
          preset_clamp_scroll(5, 4) == 0 && preset_clamp_scroll(8, 0) == 0,
          "preset scroll clamps to list bounds", 0.0);

    std::vector<std::string> paths = {
        "C:\\h\\Rock\\20261222-101010.txt",
        "C:\\h\\Rock\\20261222-111111.txt",
        "C:\\h\\Rock\\20261221-090000.txt",
    };
    std::vector<PresetHistoryEntry> hist = build_preset_history("Rock", paths);
    check(hist.size() == 3 && hist[0].path == paths[0] &&
          hist[0].label == "Rock - 2026-12-22 *1" &&
          hist[1].label == "Rock - 2026-12-22 *2" &&
          hist[2].label == "Rock - 2026-12-21",
          "preset history labels duplicate days", (double)hist.size());
    std::vector<std::string> many(25);
    for (int i = 0; i < 25; i++)
        many[(size_t)i] = "C:\\h\\Rock\\20261222-1010" + std::to_string(i) + ".txt";
    check(build_preset_history("Rock", many).size() == 20, "preset history caps at 20 entries", 0.0);

    std::vector<std::string> profiles = { "rock", "Default", "Ambient", "bass" };
    sort_profile_names(profiles);
    check(profiles.size() == 4 && profiles[0] == "Default" && profiles[1] == "Ambient" &&
          profiles[2] == "bass" && profiles[3] == "rock",
          "profile names sort case-insensitively with Default first", 0.0);
    profiles = { "zeta", "Alpha" };
    sort_profile_names(profiles);
    check(profiles.size() == 3 && profiles[0] == "Default" && profiles[1] == "Alpha" &&
          profiles[2] == "zeta", "missing Default profile is inserted first", 0.0);

    std::vector<std::wstring> names = {
        L"20261221-090000.txt", L"20261222-101010.txt", L"20261222-111111.txt"
    };
    sort_history_file_names(names);
    check(names[0] == L"20261222-111111.txt" && names[1] == L"20261222-101010.txt" &&
          names[2] == L"20261221-090000.txt", "history files sort newest first", 0.0);

    std::wstring path;
    check(!profile_file_path(L"C:\\data\\profiles", L"", &path) &&
          profile_file_path(L"C:\\data\\profiles", L"Rock", &path) &&
          path == L"C:\\data\\profiles\\Rock.txt" &&
          profile_file_path(L"C:\\data\\profiles", L"\u00dc", &path) &&
          path == L"C:\\data\\profiles\\\u00dc.txt",
          "profile path resolves name to profiles folder", 0.0);
    check(history_snapshot_file_name(L"C:\\data\\history\\Rock", 2026, 12, 22, 10, 10, 10, 0) ==
              L"C:\\data\\history\\Rock\\20261222-101010.txt" &&
          history_snapshot_file_name(L"C:\\data\\history\\Rock", 2026, 12, 22, 10, 10, 10, 2) ==
              L"C:\\data\\history\\Rock\\20261222-101010-2.txt",
          "history snapshot names carry timestamp and collision suffix", 0.0);
}

int main(int argc, char** argv)
{
    run_checks();
    run_limiter_checks();
    run_mixer_checks();
    run_presets_checks();
    if (g_failures) {
        fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }

    const wchar_t* cfg_path = lighteq_config_path();
    LightEqConfig cfg = default_lighteq_config();
    if (argc > 1) {
        wchar_t wpath[MAX_PATH] = {};
        MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, wpath, MAX_PATH);
        if (!load_lighteq_config(wpath, &cfg)) {
            fprintf(stderr, "failed to load %s\n", argv[1]);
            return 1;
        }
    } else {
        load_lighteq_config(cfg_path, &cfg);
    }

    const double sr = 48000.0;
    const unsigned frames = 96000;
    const int channels = 2;
    std::vector<float> in(frames * channels);
    unsigned state = 123456789u;
    for (unsigned i = 0; i < frames * channels; i++) {
        state = state * 1664525u + 1013904223u;
        double noise = ((state >> 8) & 0xFFFF) / 65536.0 * 2.0 - 1.0;
        double t = (double)(i / channels) / sr;
        double tone = 0.15 * std::sin(2.0 * 3.14159265358979323846 * (40.0 + 4000.0 * t) * t);
        in[i] = (float)(0.05 * noise + tone * 0.25);
    }

    EqEngine eng;
    if (!eng.init(cfg, sr, channels)) {
        fprintf(stderr, "engine init failed\n");
        return 1;
    }
    std::vector<float> out(frames * channels);
    eng.process(out.data(), in.data(), frames);

    FILE* f = fopen("test_in.raw", "wb");
    if (f) { fwrite(in.data(), sizeof(float), in.size(), f); fclose(f); }
    f = fopen("test_out.raw", "wb");
    if (f) { fwrite(out.data(), sizeof(float), out.size(), f); fclose(f); }

    printf("inited: channels=%d preamp=%.4f ls_fc=%.3f ls_gain=%.3f bands=%zu\n",
           eng.channel_count(), cfg.preamp_db, cfg.lowshelf_fc, cfg.lowshelf_gain_db, cfg.bands.size());
    return 0;
}
