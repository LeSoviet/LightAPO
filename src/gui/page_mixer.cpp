#define NOMINMAX
#include "app.h"
#include "app_identity.h"
#include "mixer_logic.h"
#include "mixer_sessions.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <map>
#include <tuple>

// The folding mixer under the recorder: one strip for each app and the limiter.

static const int kX = 12, kW = 912;
static const int kStripW = 124, kStripH = 212, kStrips = 5;
static const int kFaderTop = 36, kFaderH = 164; // inside a strip
static const double kReleaseMin = 10.0;

static MixerSessions* g_sessions = nullptr;
static int g_first = 0;                 // first app on screen
static double g_manual_release = 0.0;   // comes back when Auto is turned off
static std::vector<int> g_drawn;        // height of the levels on screen, in pixels
static std::map<std::wstring, HICON> g_icons;

static MixerSessions& sessions()
{
    if (!g_sessions) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_sessions = new MixerSessions();
    }
    return *g_sessions;
}

static void clear_icons()
{
    for (const auto& icon : g_icons)
        DestroyIcon(icon.second);
    g_icons.clear();
}

// Asked at the exact size, so it is sharp and costs nothing to paint.
static HICON app_icon(const MixerTrack& track)
{
    static int size = 0;
    if (size != px(16)) {
        clear_icons();
        size = px(16);
    }
    const auto found = g_icons.find(track.key);
    if (found != g_icons.end())
        return found->second;
    HICON icon = nullptr;
    if (!track.exe.empty())
        SHDefExtractIconW(track.exe.c_str(), 0, 0, &icon, nullptr, (UINT)size);
    if (!icon) {
        SHSTOCKICONINFO stock = {};
        stock.cbSize = sizeof(stock);
        if (SUCCEEDED(SHGetStockIconInfo(track.exe.empty() ? SIID_DESKTOPPC : SIID_APPLICATION, SHGSI_ICONLOCATION, &stock)))
            SHDefExtractIconW(stock.szPath, stock.iIcon, 0, &icon, nullptr, (UINT)size);
    }
    return g_icons[track.key] = icon;
}

static void with_app(const std::wstring& key, const std::function<void(size_t)>& action)
{
    // The list can change while a control is held.
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    for (size_t i = 0; i < tracks.size(); i++) {
        if (tracks[i].key == key) {
            action(i);
            break;
        }
    }
    repaint();
}

static int level_height(float level)
{
    return px((float)level_fraction(level) * (kFaderH - 14));
}

static void strip(Ui& ui, const MixerTrack& track, int x, int y)
{
    const std::string name = wide_to_utf8(track.name), key = "app-" + wide_to_utf8(track.key);
    const std::wstring id = track.key;
    ui.inner_card(x, y, kStripW, kStripH);
    if (ui.shows(x + 8, y + 10, x + 24, y + 26))
        if (HICON icon = app_icon(track))
            DrawIconEx(ui.dc, px(x + 8.0f), px(y + 10.0f), icon, px(16), px(16), 0, nullptr, DI_NORMAL);
    ui.text(name, x + 28, y + 9, kStripW - 36, 18, 12, true, track.audible ? g_theme.text : g_theme.text2);

    Control fader = make_value(Look::Fader, key + "-volume", name + " volume (%)", x + 8, y + kFaderTop, 22, kFaderH,
                               std::round(volume_to_fader(track.volume) * 100.0), 0.0, 100.0, 2.0,
                               [id](double v) { with_app(id, [v](size_t i) { sessions().set_volume(i, fader_to_volume((float)v / 100.0f)); }); });
    fader.def = 100.0;
    fader.dim = !track.audible;
    ui.put(fader);
    ui.bar(x + 36, y + kFaderTop + 6, 8, kFaderH - 12, level_fraction(track.level_l), g_theme.green);
    ui.bar(x + 46, y + kFaderTop + 6, 8, kFaderH - 12, level_fraction(track.level_r), g_theme.green);

    const int turn = (int)std::lround(std::fabs(track.pan) * 50.0f);
    Control pan = make_value(Look::Knob, key + "-pan", name + " balance", x + 62, y + 30, 54, 54, track.pan, -1.0, 1.0, 0.02,
                             [id](double v) { with_app(id, [v](size_t i) { sessions().set_pan(i, std::fabs(v) < 0.03 ? 0.0f : (float)v); }); });
    pan.label2 = turn == 0 ? "C" : (track.pan < 0.0f ? "L" : "R") + std::to_string(turn);
    pan.bipolar = true;
    pan.def = 0.0;
    const double now = track.pan;
    pan.wheel = [id, now](int steps) {
        with_app(id, [&](size_t i) { sessions().set_pan(i, (float)std::max(-1.0, std::min(1.0, std::round((now + steps * 0.1) * 50.0) / 50.0))); });
    };
    pan.enabled = track.can_pan;
    pan.dim = !track.can_pan;
    pan.tip = track.can_pan ? "Balance between left and right" : "This app has only one channel";
    ui.put(pan);

    ui.text(track.volume < 0.001f ? "-inf dB" : format_text("%.1f dB", 20.0 * std::log10(track.volume)), x + 58, y + 110, 62, 16, 12, true,
            g_theme.text, DT_CENTER);

    Control mute = make_button(key + "-mute", "Mute " + name, x + 60, y + 172, 24, 28,
                               [id] { with_app(id, [](size_t i) { sessions().toggle_mute(i); }); }, Look::Toggle);
    mute.label = "M";
    mute.on = track.muted;
    mute.tip = "Mute";
    ui.put(mute);
    Control solo = make_button(key + "-solo", "Solo " + name, x + 92, y + 172, 24, 28,
                               [id] { with_app(id, [](size_t i) { sessions().click_solo(i, GetKeyState(VK_CONTROL) < 0); }); }, Look::Toggle);
    solo.label = "S";
    solo.on = track.soloed;
    solo.tip = "Hear only this app. Ctrl adds another one.";
    ui.put(solo);
}

// ---- Limiter ----

static double manual_release()
{
    if (g_manual_release <= 0.0) {
        DWORD ms = 0, size = sizeof(ms);
        if (RegGetValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"MixerLimiterReleaseMs", RRF_RT_REG_DWORD, nullptr, &ms, &size) != ERROR_SUCCESS || ms == 0)
            ms = 50;
        g_manual_release = std::max(kReleaseMin, std::min(kLimiterReleaseMax, (double)ms));
    }
    return g_manual_release;
}

static void toggle_auto_release()
{
    if (g_cfg.limiter_release_ms > 0.0) {
        g_manual_release = g_cfg.limiter_release_ms;
        const DWORD ms = (DWORD)std::lround(g_manual_release);
        RegSetKeyValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"MixerLimiterReleaseMs", REG_DWORD, &ms, sizeof(ms));
        g_cfg.limiter_release_ms = 0.0;
    } else {
        g_cfg.limiter_release_ms = manual_release();
    }
    eq_changed();
}

static float shown_reduction()
{
    return g_cfg.limiter_enabled ? std::max(0.0f, -g_out.reduction_db) : 0.0f;
}

static void limiter(Ui& ui, int x, int y, int w)
{
    ui.inner_card(x, y, w, kStripH);
    ui.text("Limiter", x + 12, y + 14, 90, 20, 14, true, g_theme.text);
    Control on = make_button("limiter", "Limiter", x + w - 60, y + 10, 48, 28, [] { g_cfg.limiter_enabled = !g_cfg.limiter_enabled; eq_changed(); }, Look::Lamp);
    on.label = g_cfg.limiter_enabled ? "On" : "Off";
    on.on = g_cfg.limiter_enabled;
    on.tip = "Stops peaks from going over the ceiling";
    ui.put(on);

    Control ceiling = make_value(Look::Knob, "limiter-ceiling", "Ceiling (dB)", x + 8, y + 50, 64, 66, g_cfg.limiter_ceiling_db,
                                 kLimiterCeilingMin, kLimiterCeilingMax, 0.1, [](double v) { g_cfg.limiter_ceiling_db = v; eq_changed(); });
    ceiling.label = "Ceiling";
    ceiling.label2 = format_text("%.1f dB", g_cfg.limiter_ceiling_db);
    ceiling.def = -1.0;
    ceiling.dim = !g_cfg.limiter_enabled;
    ceiling.wheel = [](int steps) {
        g_cfg.limiter_ceiling_db = std::max(kLimiterCeilingMin, std::min(kLimiterCeilingMax, g_cfg.limiter_ceiling_db + steps * 0.5));
        eq_changed();
    };
    ceiling.tip = "The loudest peak allowed";
    ui.put(ceiling);

    const bool automatic = g_cfg.limiter_release_ms <= 0.0;
    Control release = make_value(Look::Knob, "limiter-release", "Release (ms)", x + 84, y + 50, 64, 66,
                                 automatic ? manual_release() : g_cfg.limiter_release_ms, kReleaseMin, kLimiterReleaseMax, 1.0,
                                 [](double v) { g_cfg.limiter_release_ms = v; eq_changed(); });
    release.label = "Release";
    release.label2 = automatic ? "Auto" : format_text("%.0f ms", g_cfg.limiter_release_ms);
    release.log = true;
    release.def = 50.0;
    release.dim = automatic || !g_cfg.limiter_enabled;
    release.tip = "How fast the sound comes back";
    ui.put(release);
    Control auto_release = make_button("limiter-auto", "Automatic release", x + w - 60, y + 62, 48, 28, toggle_auto_release, Look::Toggle);
    auto_release.label = "Auto";
    auto_release.on = automatic;
    auto_release.tip = "Lets the limiter choose the release time";
    ui.put(auto_release);

    ui.text("Lookahead", x + 12, y + 128, 76, 28, 12, false, g_theme.text2);
    const double looks[3] = { 1.5, 3.0, 6.0 };
    for (int i = 0; i < 3; i++) {
        const double ms = looks[i];
        Control c = make_button(format_text("limiter-look-%d", i), format_text("Lookahead %g ms", ms), x + 88 + i * 36, y + 128, 28, 28,
                                [ms] { g_cfg.limiter_lookahead_ms = ms; eq_changed(); }, Look::Toggle);
        c.label = format_text("%g", ms);
        c.on = std::fabs(g_cfg.limiter_lookahead_ms - ms) < 0.05;
        c.tip = "How far ahead the limiter listens. Adds the same delay.";
        ui.put(c);
    }
    ui.text("ms", x + 194, y + 128, 24, 28, 12, false, g_theme.text2);

    ui.text("Reduction", x + 12, y + 172, 76, 28, 12, false, g_theme.text2);
    const float reduction = shown_reduction();
    if (ui.shows(x + 88, y + 172, x + w, y + 200)) {
        const float l = x + 88.0f, t = y + 181.0f, filled = std::min(1.0f, reduction / 12.0f) * 68.0f;
        fill_round(ui.dc, l, t, l + 70, t + 10, 0, g_theme.disp, &g_theme.mark);
        if (filled >= 0.5f)
            fill_round(ui.dc, l + 69 - filled, t + 1, l + 69, t + 9, 0, g_theme.yellow);
    }
    ui.text(format_text(reduction < 0.05f ? "0.0 dB" : "-%.1f dB", reduction), x + 160, y + 172, w - 172, 28, 12, true, g_theme.text, DT_RIGHT);
    Control read = make_control(Look::Plain, "limiter-reduction", format_text("Reduction %.1f dB", reduction), x + 12, y + 172, w - 24, 28);
    read.role = AccRole::Text;
    read.tip = "How much the limiter is lowering the sound now";
    ui.put(read);
}

// ---- Panel ----

static int last_first()
{
    return std::max(0, (int)sessions().tracks().size() - kStrips);
}

static void scroll(int by)
{
    g_first = std::max(0, std::min(last_first(), g_first + by));
    repaint();
}

void mixer_panel(Ui& ui, int y, bool open)
{
    ui.card(kX, y, kW, open ? kMixerOpenH : kMixerClosedH);
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    const int count = (int)tracks.size();
    Control header = make_button("mixer", "Mixer", kX + 1, y + 1, kW - 2, 34, toggle_mixer, Look::Header);
    if (!open)
        header.label2 = format_text(count == 1 ? "%d app" : "%d apps", count) + (g_cfg.limiter_enabled ? ", limiter on" : "");
    header.on = open;
    header.wheel = scroll;
    ui.put(header);
    if (!open)
        return;

    g_first = std::max(0, std::min(last_first(), g_first));
    if (count > kStrips) {
        ui.text(format_text("%d to %d of %d", g_first + 1, g_first + kStrips, count), 520, y + 4, 84, 28, 12, false, g_theme.text2, DT_RIGHT);
        Control back = make_button("mixer-back", "Previous app", 612, y + 4, 28, 28, [] { scroll(-1); });
        back.label.clear();
        back.icon = Icon::Left;
        back.enabled = g_first > 0;
        ui.put(back);
        Control next = make_button("mixer-next", "Next app", 648, y + 4, 28, 28, [] { scroll(1); });
        next.label.clear();
        next.icon = Icon::Right;
        next.enabled = g_first < last_first();
        ui.put(next);
    }
    if (!count)
        ui.text("Apps that play sound appear here", 24, y + 36, 652, kStripH, 13, false, g_theme.text2, DT_CENTER);
    for (int i = 0; i < kStrips && g_first + i < count; i++)
        strip(ui, tracks[g_first + i], 24 + i * (kStripW + 8), y + 36);
    limiter(ui, 684, y + 36, 228);
}

void mixer_update_levels(HWND hwnd, int y)
{
    sessions().update_levels();
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    std::vector<int> now;
    const auto redraw = [&](int l, int t, int w, int h) {
        const RECT rc = { px((float)l), px((float)t), px((float)(l + w)), px((float)(t + h)) };
        InvalidateRect(hwnd, &rc, FALSE);
    };
    for (int i = 0; i < kStrips; i++) {
        const bool used = g_first + i < (int)tracks.size();
        now.push_back(used ? level_height(tracks[g_first + i].level_l) : 0);
        now.push_back(used ? level_height(tracks[g_first + i].level_r) : 0);
    }
    now.push_back((int)std::lround(shown_reduction() * 10.0f));
    g_drawn.resize(now.size(), -1);
    for (int i = 0; i < kStrips; i++)
        if (now[i * 2] != g_drawn[i * 2] || now[i * 2 + 1] != g_drawn[i * 2 + 1])
            redraw(24 + i * (kStripW + 8) + 36, y + 36 + kFaderTop, 18, kFaderH);
    if (now.back() != g_drawn.back())
        redraw(684 + 88, y + 36 + 172, 130, 28);
    g_drawn = now;
}

void mixer_refresh()
{
    // Apps and volumes can also change outside this window.
    const auto state = [] {
        std::vector<std::tuple<std::wstring, float, float, bool, bool, bool>> all;
        for (const MixerTrack& t : sessions().tracks())
            all.emplace_back(t.key, t.volume, t.pan, t.muted, t.soloed, t.audible);
        return all;
    };
    const auto before = state();
    sessions().refresh();
    if (before != state())
        repaint();
}

void mixer_service()
{
    if (sessions().has_held() || sessions().any_solo())
        sessions().refresh();
}

void mixer_end_solo()
{
    if (g_sessions)
        g_sessions->clear_solo();
}

void mixer_shutdown()
{
    mixer_end_solo();
    clear_icons();
    delete g_sessions;
    g_sessions = nullptr;
}
