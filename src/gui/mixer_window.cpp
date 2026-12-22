#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "config_format.h"
#include "mixer_sessions.h"
#include "mixer_window.h"
#include "ui_text.h"

// Layout in logical pixels (96 DPI).
static const int kWinW = 1000;
static const int kWinH = 512;
static const int kPanelY = 48;
static const int kPanelH = 452;
static const int kTracksX = 12;
static const int kTracksW = 690;
static const int kStripW = 92;
static const int kStripStep = 97;
static const int kStripsX = kTracksX + 8;
static const int kVisible = 7;
static const int kMasterX = 722;
static const int kLimiterX = 822;
static const int kLimiterW = 158;
static const int kHeadY = kPanelY + 8;
static const int kHeadH = 26;
static const int kPanY = 150;
static const int kFaderT = 204;
static const int kFaderB = 400;
static const int kButtonsY = 434;
static const int kButtonsH = 26;
static const int kScrollY = kPanelY + kPanelH - 14;
static const int kCeilingY = 136;
static const int kLookY = 200;
static const int kAutoY = 254;
static const int kReleaseY = 310;
static const float kMeterFloor = -60.0f;

static const UINT_PTR kTimerLevels = 1;
static const UINT_PTR kTimerRefresh = 2;
static const double kReleaseKnobMin = 10.0;
static const double kLookaheads[3] = { 1.5, 3.0, 6.0 };

enum Control {
    kNone, kFader, kPan, kMute, kSolo, kMaster, kScroll,
    kLimSwitch, kCeiling, kLook, kAuto, kRelease
};

struct Hit {
    Control control = kNone;
    int index = -1;
    bool operator==(const Hit& o) const { return control == o.control && index == o.index; }
};

struct MixerWindow {
    HWND hwnd = nullptr;
    MixerHost host;
    Theme theme;
    float scale = 1.0f;
    HFONT font = nullptr;
    HFONT small_font = nullptr;
    HFONT title_font = nullptr;
    std::map<std::wstring, HICON> icons;
    std::map<std::wstring, int> colors;
    int scroll = 0;
    Hit hover, drag;
    std::wstring drag_key; // the dragged app may change position
    int drag_y = 0;
    int drag_x = 0;
    double drag_value = 0.0;
    float out_l = 0.0f, out_r = 0.0f, reduction = 0.0f;
    bool limiter_dirty = false;
    bool stale = true;
    HBITMAP background = nullptr;
    SIZE background_size = {};
    std::vector<int> shown; // what the last frame of the level meters shows
};

static MixerWindow g_win;

// Repaints everything. Level changes alone reuse the cached background.
static void redraw()
{
    g_win.stale = true;
    if (g_win.hwnd)
        InvalidateRect(g_win.hwnd, nullptr, FALSE);
}
static MixerSessions* g_sessions = nullptr;
static MixerLimiter g_limiter;
static double g_manual_release = 0.0; // restored when Auto is turned off

static MixerSessions& sessions()
{
    if (!g_sessions) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_sessions = new MixerSessions();
    }
    return *g_sessions;
}

static void save_limiter()
{
    g_win.limiter_dirty = g_win.host.set_limiter && !g_win.host.set_limiter(g_limiter);
}

static const wchar_t kRegKey[] = L"Software\\LightAPO";
static const wchar_t kRegRelease[] = L"MixerLimiterReleaseMs";

static double manual_release()
{
    if (g_manual_release <= 0.0) {
        DWORD ms = 0, size = sizeof(ms);
        if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegRelease, RRF_RT_REG_DWORD, nullptr,
                         &ms, &size) != ERROR_SUCCESS || ms == 0)
            ms = 50;
        g_manual_release = std::max(kReleaseKnobMin, std::min(kLimiterReleaseMax, (double)ms));
    }
    return g_manual_release;
}

static void toggle_auto_release()
{
    if (g_limiter.release_ms > 0.0) {
        g_manual_release = g_limiter.release_ms;
        const DWORD ms = (DWORD)std::lround(g_manual_release);
        RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, kRegRelease, REG_DWORD, &ms, sizeof(ms));
        g_limiter.release_ms = 0.0;
    } else {
        g_limiter.release_ms = manual_release();
    }
}

// The tray menu and presets can change the same settings.
static void load_limiter()
{
    if (g_win.host.get_limiter && !g_win.limiter_dirty && g_win.drag.control == kNone)
    {
        const MixerLimiter now = g_win.host.get_limiter();
        if (now.enabled != g_limiter.enabled || now.ceiling_db != g_limiter.ceiling_db ||
            now.lookahead_ms != g_limiter.lookahead_ms || now.release_ms != g_limiter.release_ms) {
            g_limiter = now;
            redraw();
        }
    }
}

static void set_ceiling(double db)
{
    g_limiter.ceiling_db = std::max(kLimiterCeilingMin, std::min(kLimiterCeilingMax, db));
    g_win.limiter_dirty = true;
}

// ---- Drawing ----------------------------------------------------------------

static int px(float v) { return (int)std::lround(v * g_win.scale); }
static int logical(int v) { return (int)std::lround(v / g_win.scale); }

static Gdiplus::Color color(COLORREF c)
{
    return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void setup(Gdiplus::Graphics& g)
{
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_win.scale, g_win.scale);
}

static void box(HDC dc, float l, float t, float r, float b, float radius, COLORREF fill,
                const COLORREF* border = nullptr)
{
    if (r <= l || b <= t)
        return;
    Gdiplus::Graphics g(dc);
    setup(g);
    const float d = std::max(0.1f, std::min(radius * 2.0f, std::min(r - l, b - t)));
    const float in = border ? 0.5f : 0.0f;
    Gdiplus::GraphicsPath path;
    path.AddArc(l + in, t + in, d, d, 180.0f, 90.0f);
    path.AddArc(r - in - d, t + in, d, d, 270.0f, 90.0f);
    path.AddArc(r - in - d, b - in - d, d, d, 0.0f, 90.0f);
    path.AddArc(l + in, b - in - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
    Gdiplus::SolidBrush brush(color(fill));
    g.FillPath(&brush, &path);
    if (border) {
        Gdiplus::Pen pen(color(*border), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

static void text(HDC dc, const std::wstring& s, int x, int y, int w, int h, UINT align,
                 HFONT font, COLORREF c)
{
    RECT rc = { px((float)x), px((float)y), px((float)(x + w)), px((float)(y + h)) };
    const UINT final_align = align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
    if (ui_text_draw(dc, s, rc, final_align, font, c))
        return;
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, final_align);
    SelectObject(dc, old);
}

static std::wstring fmt(const wchar_t* format, double value)
{
    wchar_t buf[48];
    swprintf_s(buf, format, value);
    return buf;
}

static std::wstring db_text(double linear)
{
    return linear < 0.001 ? L"-inf" : fmt(L"%.1f", 20.0 * std::log10(linear));
}

static std::wstring pan_text(float pan)
{
    const int v = (int)std::lround(std::fabs(pan) * 50.0f);
    return v == 0 ? L"C" : std::to_wstring(v) + (pan < 0.0f ? L"L" : L"R");
}

static bool is_over(Control c, int index)
{
    const Hit& h = g_win.drag.control != kNone ? g_win.drag : g_win.hover;
    return h.control == c && h.index == index;
}

// value and origin are positions from 0 to 1; the arc is drawn between both.
static void knob(HDC dc, float cx, float cy, float r, double value, double origin,
                 COLORREF accent, bool hot, bool enabled)
{
    const Theme& t = g_win.theme;
    Gdiplus::Graphics g(dc);
    setup(g);
    Gdiplus::Pen base(color(t.track), 3.0f);
    g.DrawArc(&base, cx - r, cy - r, r * 2, r * 2, 135.0f, 270.0f);
    if (enabled && std::fabs(value - origin) > 0.002) {
        Gdiplus::Pen arc(color(accent), 3.0f);
        g.DrawArc(&arc, cx - r, cy - r, r * 2, r * 2,
                  (float)(135.0 + 270.0 * origin), (float)(270.0 * (value - origin)));
    }
    const float inner = r - 4.0f;
    Gdiplus::SolidBrush face(color(hot && enabled ? t.control_hover : t.control));
    g.FillEllipse(&face, cx - inner, cy - inner, inner * 2, inner * 2);
    const double a = (135.0 + 270.0 * value) * 3.14159265358979 / 180.0;
    Gdiplus::Pen hand(color(enabled ? t.text : t.text2), 2.0f);
    g.DrawLine(&hand, cx + (float)std::cos(a) * inner * 0.3f, cy + (float)std::sin(a) * inner * 0.3f,
               cx + (float)std::cos(a) * inner, cy + (float)std::sin(a) * inner);
}

static float level_y(float level)
{
    const float db = level > 0.0f ? 20.0f * std::log10(level) : kMeterFloor;
    const float k = std::max(0.0f, std::min(1.0f, (db - kMeterFloor) / -kMeterFloor));
    return kFaderB - k * (kFaderB - kFaderT);
}

static void level_track(HDC dc, float x)
{
    box(dc, x, (float)kFaderT, x + 6, (float)kFaderB, 2, g_win.theme.track);
}

static void fill(HDC dc, float l, float t, float r, float b, COLORREF c)
{
    const RECT rc = { px(l), px(t), px(r), px(b) };
    if (rc.bottom <= rc.top || rc.right <= rc.left)
        return;
    SetDCBrushColor(dc, c);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}

static void level_bar(HDC dc, float x, float level)
{
    const Theme& t = g_win.theme;
    const float top = level_y(level);
    const float warn = level_y(0.501f), hot = level_y(0.891f); // -6 and -1 dB
    fill(dc, x, std::max(top, warn), x + 6, (float)kFaderB, t.green);
    if (top < warn)
        fill(dc, x, std::max(top, hot), x + 6, warn, t.yellow);
    if (top < hot)
        fill(dc, x, top, x + 6, hot, t.red);
}

static void fader(HDC dc, int x, float volume, bool hot, bool audible)
{
    const Theme& t = g_win.theme;
    const float cx = x + 24.0f;
    const float y = kFaderB - volume_to_fader(volume) * (kFaderB - kFaderT);
    box(dc, cx - 2, (float)kFaderT, cx + 2, (float)kFaderB, 2, t.track);
    if (audible)
        box(dc, cx - 2, y, cx + 2, (float)kFaderB, 2, t.accent);
    box(dc, cx - 14, y - 7, cx + 14, y + 7, 3, hot ? t.control_hover : t.thumb, &t.control_border);
    box(dc, cx - 9, y - 1, cx + 9, y + 1, 0, t.text);
}

static COLORREF ink_on(COLORREF fill)
{
    const int light = GetRValue(fill) * 299 + GetGValue(fill) * 587 + GetBValue(fill) * 114;
    return light > 140000 ? RGB(20, 20, 20) : RGB(255, 255, 255);
}

static void button(HDC dc, int x, int y, int w, int h, const wchar_t* label, bool on,
                   COLORREF on_color, bool hot, bool enabled = true)
{
    const Theme& t = g_win.theme;
    const COLORREF fill = on ? on_color : hot ? t.control_hover : t.control;
    box(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 4, fill, &t.control_border);
    text(dc, label, x, y, w, h, DT_CENTER, g_win.font,
         !enabled ? t.text2 : on ? ink_on(fill) : t.text);
}

static COLORREF track_color(const std::wstring& key)
{
    static const COLORREF palette[] = {
        RGB(236, 151, 103), RGB(122, 184, 232), RGB(158, 206, 106), RGB(226, 196, 92),
        RGB(196, 154, 226), RGB(108, 204, 184), RGB(238, 138, 158), RGB(170, 178, 192)
    };
    std::map<std::wstring, int>::iterator it = g_win.colors.find(key);
    if (it == g_win.colors.end())
        it = g_win.colors.insert(std::make_pair(key, (int)g_win.colors.size())).first;
    return palette[it->second % 8];
}

static HICON track_icon(const MixerTrack& track)
{
    std::map<std::wstring, HICON>::iterator it = g_win.icons.find(track.key);
    if (it != g_win.icons.end())
        return it->second;
    SHFILEINFOW info = {};
    HICON icon = nullptr;
    if (!track.exe.empty() &&
        SHGetFileInfoW(track.exe.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON))
        icon = info.hIcon;
    g_win.icons[track.key] = icon;
    return icon;
}

static void strip_frame(HDC dc, int x, int w, const std::wstring& title, COLORREF head)
{
    const Theme& t = g_win.theme;
    box(dc, (float)x, (float)kHeadY, (float)(x + w), (float)(kPanelY + kPanelH - 20), 6,
        t.bg, &t.card_border);
    box(dc, (float)x, (float)kHeadY, (float)(x + w), (float)(kHeadY + kHeadH), 6, head);
    text(dc, title, x + 8, kHeadY, w - 16, kHeadH, DT_LEFT, g_win.font, ink_on(head));
}

static void draw_track(HDC dc, int slot, int index)
{
    const Theme& t = g_win.theme;
    const MixerTrack& track = sessions().tracks()[index];
    const int x = kStripsX + slot * kStripStep;
    strip_frame(dc, x, kStripW, track.name, track.audible ? track_color(track.key) : t.track);

    if (HICON icon = track_icon(track))
        DrawIconEx(dc, px((float)(x + 34)), px(90.0f), icon, px(24), px(24), 0, nullptr, DI_NORMAL);

    knob(dc, x + 46.0f, (float)kPanY, 17, (track.pan + 1.0) / 2.0, 0.5, t.accent,
         is_over(kPan, index), track.can_pan);
    text(dc, track.can_pan ? pan_text(track.pan) : L"-", x, kPanY + 18, kStripW, 16, DT_CENTER,
         g_win.small_font, t.text2);

    fader(dc, x, track.volume, is_over(kFader, index), track.audible);
    level_track(dc, x + 54.0f);
    level_track(dc, x + 63.0f);
    text(dc, db_text(track.volume) + L" dB", x, kFaderB + 10, kStripW, 18, DT_CENTER,
         g_win.small_font, t.text);

    button(dc, x + 8, kButtonsY, 36, kButtonsH, L"M", track.muted, t.yellow, is_over(kMute, index));
    button(dc, x + 48, kButtonsY, 36, kButtonsH, L"S", track.soloed, t.accent, is_over(kSolo, index));
}

static void draw_master(HDC dc)
{
    const Theme& t = g_win.theme;
    strip_frame(dc, kMasterX, kStripW, L"Master", RGB(170, 178, 192));
    float volume = 0.0f;
    if (sessions().master_volume(&volume)) {
        fader(dc, kMasterX, volume, is_over(kMaster, 0), true);
        text(dc, std::to_wstring((int)std::lround(volume * 100.0f)) + L"%", kMasterX, kFaderB + 10,
             kStripW, 18, DT_CENTER, g_win.small_font, t.text);
    }
    level_track(dc, kMasterX + 54.0f);
    level_track(dc, kMasterX + 63.0f);
    text(dc, L"Output (dB)", kMasterX, 96, kStripW, 16, DT_CENTER, g_win.small_font, t.text2);
    text(dc, L"Windows volume", kMasterX, kFaderT - 26, kStripW, 16, DT_CENTER, g_win.small_font, t.text2);
}

static double release_position(double ms)
{
    return std::log(std::max(ms, kReleaseKnobMin) / kReleaseKnobMin) /
           std::log(kLimiterReleaseMax / kReleaseKnobMin);
}

static void draw_limiter(HDC dc)
{
    const Theme& t = g_win.theme;
    const int x = kLimiterX;
    const bool on = g_limiter.enabled;
    const bool automatic = g_limiter.release_ms <= 0.0;
    strip_frame(dc, x, kLimiterW, L"Limiter", on ? t.accent : t.track);
    button(dc, x + kLimiterW - 50, kHeadY + 3, 44, kHeadH - 6, on ? L"On" : L"Off", on, t.green,
           is_over(kLimSwitch, 0));

    text(dc, L"Ceiling", x, 92, kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);
    knob(dc, x + kLimiterW / 2.0f, (float)kCeilingY, 23,
         (g_limiter.ceiling_db - kLimiterCeilingMin) / (kLimiterCeilingMax - kLimiterCeilingMin),
         0.0, t.accent, is_over(kCeiling, 0), on);
    text(dc, fmt(L"%.1f dB", g_limiter.ceiling_db), x, kCeilingY + 24, kLimiterW, 18, DT_CENTER,
         g_win.font, on ? t.text : t.text2);

    text(dc, L"Lookahead (ms)", x, kLookY - 18, kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);
    static const wchar_t* labels[3] = { L"1.5", L"3", L"6" };
    for (int i = 0; i < 3; i++)
        button(dc, x + 10 + i * 47, kLookY, 44, 24, labels[i],
               std::fabs(g_limiter.lookahead_ms - kLookaheads[i]) < 0.01 && on, t.accent,
               is_over(kLook, i), on);

    text(dc, L"Release", x, kAutoY - 18, kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);
    button(dc, x + 10, kAutoY, kLimiterW - 20, 24, L"Auto", automatic && on, t.accent,
           is_over(kAuto, 0), on);
    knob(dc, x + kLimiterW / 2.0f, (float)kReleaseY, 17,
         automatic ? 0.0 : release_position(g_limiter.release_ms), 0.0, t.accent,
         is_over(kRelease, 0), on && !automatic);
    text(dc, automatic ? L"automatic" : fmt(L"%.0f ms", g_limiter.release_ms), x, kReleaseY + 18,
         kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);

    text(dc, L"Gain reduction", x, 354, kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);
    box(dc, x + 10.0f, 400, x + kLimiterW - 10.0f, 408, 3, t.track);
    text(dc, on ? fmt(L"Adds %g ms of delay", g_limiter.lookahead_ms) : L"No delay while off",
         x, 416, kLimiterW, 16, DT_CENTER, g_win.small_font, t.text2);
    text(dc, on ? L"Auto clip is paused" : L"", x, 434, kLimiterW, 16, DT_CENTER,
         g_win.small_font, t.text2);
}

static int max_scroll()
{
    return std::max(0, (int)sessions().tracks().size() - kVisible);
}

static void paint_background(HDC dc, const RECT& client)
{
    const Theme& t = g_win.theme;
    HBRUSH bg = CreateSolidBrush(t.bg);
    FillRect(dc, &client, bg);
    DeleteObject(bg);

    text(dc, L"Mixer", 20, 8, 200, 32, DT_LEFT, g_win.title_font, t.text);
    text(dc, L"Ctrl+click S to solo several apps.  Double-click a control to reset it.",
         120, 8, 582, 32, DT_RIGHT, g_win.small_font, t.text2);
    box(dc, (float)kTracksX, (float)kPanelY, (float)(kTracksX + kTracksW),
        (float)(kPanelY + kPanelH), 8, t.card, &t.card_border);
    box(dc, 714, (float)kPanelY, 988, (float)(kPanelY + kPanelH), 8, t.card, &t.card_border);

    const int count = (int)sessions().tracks().size();
    g_win.scroll = std::max(0, std::min(g_win.scroll, max_scroll()));
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++)
        draw_track(dc, slot, g_win.scroll + slot);
    if (count == 0)
        text(dc, L"No app is using the default output. Play something to see it here.",
             kTracksX, kPanelY, kTracksW, kPanelH, DT_CENTER, g_win.font, t.text2);
    if (max_scroll() > 0) {
        const float w = kTracksW - 24.0f;
        const float thumb = w * kVisible / count;
        const float x = kTracksX + 12 + (w - thumb) * g_win.scroll / max_scroll();
        box(dc, kTracksX + 12.0f, (float)kScrollY, kTracksX + 12 + w, kScrollY + 6.0f, 3, t.track);
        box(dc, x, (float)kScrollY, x + thumb, kScrollY + 6.0f, 3, t.text2);
    }
    draw_master(dc);
    draw_limiter(dc);
}

static float shown_reduction() { return g_limiter.enabled ? g_win.reduction : 0.0f; }

static void paint_levels(HDC dc)
{
    const Theme& t = g_win.theme;
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < (int)tracks.size(); slot++) {
        const float x = (float)(kStripsX + slot * kStripStep);
        level_bar(dc, x + 54.0f, tracks[g_win.scroll + slot].level_l);
        level_bar(dc, x + 63.0f, tracks[g_win.scroll + slot].level_r);
    }
    level_bar(dc, kMasterX + 54.0f, g_win.out_l);
    level_bar(dc, kMasterX + 63.0f, g_win.out_r);
    text(dc, db_text(std::max(g_win.out_l, g_win.out_r)), kMasterX, 114, kStripW, 24, DT_CENTER,
         g_win.title_font, t.text);

    const float reduction = shown_reduction();
    text(dc, reduction < 0.05f ? L"0.0 dB" : fmt(L"-%.1f dB", reduction), kLimiterX, 370,
         kLimiterW, 24, DT_CENTER, g_win.title_font, g_limiter.enabled ? t.text : t.text2);
    const float k = std::min(1.0f, reduction / 20.0f), right = kLimiterX + kLimiterW - 10.0f;
    if (k > 0.005f)
        fill(dc, right - k * (kLimiterW - 20), 400, right, 408, t.yellow);
}

// True when the meters would look different from the last frame.
static bool levels_changed()
{
    std::vector<int> now;
    for (const MixerTrack& track : sessions().tracks()) {
        now.push_back(px(level_y(track.level_l)));
        now.push_back(px(level_y(track.level_r)));
    }
    now.push_back(px(level_y(g_win.out_l)));
    now.push_back(px(level_y(g_win.out_r)));
    now.push_back((int)std::lround(shown_reduction() * 10.0f));
    if (now == g_win.shown)
        return false;
    g_win.shown.swap(now);
    return true;
}

static void delete_background()
{
    if (g_win.background)
        DeleteObject(g_win.background);
    g_win.background = nullptr;
    g_win.stale = true;
}

static void paint(HDC hdc, const RECT& client)
{
    const int w = client.right, h = client.bottom;
    if (w <= 0 || h <= 0)
        return;
    if (g_win.background && (g_win.background_size.cx != w || g_win.background_size.cy != h))
        delete_background();
    if (!g_win.background) {
        g_win.background = CreateCompatibleBitmap(hdc, w, h);
        g_win.background_size = { w, h };
    }
    HDC back = CreateCompatibleDC(hdc), mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old_back = SelectObject(back, g_win.background), old_mem = SelectObject(mem, bmp);
    if (g_win.stale) {
        paint_background(back, client);
        g_win.stale = false;
    }
    BitBlt(mem, 0, 0, w, h, back, 0, 0, SRCCOPY);
    paint_levels(mem);
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(back, old_back);
    SelectObject(mem, old_mem);
    DeleteObject(bmp);
    DeleteDC(back);
    DeleteDC(mem);
}

// ---- Input ------------------------------------------------------------------

static bool inside(int x, int y, int l, int t, int w, int h)
{
    return x >= l && x < l + w && y >= t && y < t + h;
}

static Hit hit_test(int x, int y)
{
    Hit h;
    const int count = (int)sessions().tracks().size();
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++) {
        const int l = kStripsX + slot * kStripStep;
        if (!inside(x, y, l, kPanelY, kStripW, kPanelH - 20))
            continue;
        h.index = g_win.scroll + slot;
        if (inside(x, y, l + 24, kPanY - 22, 44, 44))
            h.control = kPan;
        else if (inside(x, y, l, kFaderT - 10, 50, kFaderB - kFaderT + 20))
            h.control = kFader;
        else if (inside(x, y, l + 8, kButtonsY, 36, kButtonsH))
            h.control = kMute;
        else if (inside(x, y, l + 48, kButtonsY, 36, kButtonsH))
            h.control = kSolo;
        return h;
    }
    if (max_scroll() > 0 && inside(x, y, kTracksX, kScrollY - 4, kTracksW, 14)) {
        h.control = kScroll;
        h.index = 0;
        return h;
    }
    h.index = 0;
    const int lx = kLimiterX, mid = kLimiterX + kLimiterW / 2;
    const bool on = g_limiter.enabled;
    if (inside(x, y, kMasterX, kFaderT - 10, 50, kFaderB - kFaderT + 20))
        h.control = kMaster;
    else if (inside(x, y, lx + kLimiterW - 50, kHeadY, 50, kHeadH))
        h.control = kLimSwitch;
    else if (on && inside(x, y, mid - 26, kCeilingY - 26, 52, 52))
        h.control = kCeiling;
    else if (on && inside(x, y, lx + 10, kAutoY, kLimiterW - 20, 24))
        h.control = kAuto;
    else if (on && g_limiter.release_ms > 0.0 && inside(x, y, mid - 20, kReleaseY - 20, 40, 40))
        h.control = kRelease;
    else if (on && inside(x, y, lx + 10, kLookY, 138, 24)) {
        h.control = kLook;
        h.index = std::min(2, (x - lx - 10) / 47);
    }
    return h;
}

static float fader_at(int y)
{
    return fader_to_volume((float)(kFaderB - y) / (float)(kFaderB - kFaderT));
}

static void scroll_to(int x)
{
    const double k = (x - kTracksX - 12) / (double)(kTracksW - 24);
    g_win.scroll = (int)std::lround(k * max_scroll());
}

// Index of the dragged app now, or -1 if it closed.
static int dragged_index()
{
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    for (size_t i = 0; i < tracks.size(); i++)
        if (tracks[i].key == g_win.drag_key)
            return (int)i;
    return -1;
}

static void drag_move(int x, int y, bool fine)
{
    // Knobs: 150 px of vertical travel cover the whole range.
    const double delta = (g_win.drag_y - y) / (fine ? 750.0 : 150.0);
    switch (g_win.drag.control) {
    case kFader: {
        const int i = dragged_index();
        if (i >= 0) sessions().set_volume((size_t)i, fader_at(y));
        break;
    }
    case kPan: {
        const int i = dragged_index();
        if (i < 0) break;
        const double sideways = (x - g_win.drag_x) / (fine ? 750.0 : 150.0);
        double pan = g_win.drag_value + (delta + sideways) * 2.0;
        if (std::fabs(pan) < 0.03) pan = 0.0;
        sessions().set_pan((size_t)i, (float)pan);
        break;
    }
    case kMaster:
        sessions().set_master_volume(fader_at(y));
        break;
    case kScroll:
        scroll_to(x);
        break;
    case kCeiling: {
        double v = g_win.drag_value + delta * (kLimiterCeilingMax - kLimiterCeilingMin);
        set_ceiling(std::round(v * 10.0) / 10.0);
        break;
    }
    case kRelease: {
        const double k = std::max(0.0, std::min(1.0, g_win.drag_value + delta));
        g_limiter.release_ms = std::round(kReleaseKnobMin *
            std::pow(kLimiterReleaseMax / kReleaseKnobMin, k));
        g_win.limiter_dirty = true;
        break;
    }
    default:
        break;
    }
    redraw();
}

static void press(int x, int y, bool ctrl)
{
    const Hit h = hit_test(x, y);
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    if (h.control == kNone)
        return;
    switch (h.control) {
    case kMute:
        sessions().toggle_mute((size_t)h.index);
        break;
    case kSolo:
        sessions().click_solo((size_t)h.index, ctrl);
        break;
    case kLimSwitch:
        g_limiter.enabled = !g_limiter.enabled;
        save_limiter();
        break;
    case kLook:
        g_limiter.lookahead_ms = kLookaheads[h.index];
        save_limiter();
        break;
    case kAuto:
        toggle_auto_release();
        save_limiter();
        break;
    default:
        if (h.control == kPan && !tracks[h.index].can_pan)
            return;
        g_win.drag = h;
        g_win.drag_x = x;
        g_win.drag_y = y;
        if (h.control == kPan || h.control == kFader)
            g_win.drag_key = tracks[h.index].key;
        g_win.drag_value = h.control == kPan ? tracks[h.index].pan
                         : h.control == kCeiling ? g_limiter.ceiling_db
                         : h.control == kRelease ? release_position(g_limiter.release_ms) : 0.0;
        SetCapture(g_win.hwnd);
        if (h.control == kFader || h.control == kMaster || h.control == kScroll)
            drag_move(x, y, false);
    }
    redraw();
}

static void double_click(int x, int y, bool ctrl)
{
    const Hit h = hit_test(x, y);
    if (h.control == kFader)
        sessions().set_volume((size_t)h.index, 1.0f);
    else if (h.control == kPan)
        sessions().set_pan((size_t)h.index, 0.0f);
    else if (h.control == kCeiling) {
        g_limiter.ceiling_db = MixerLimiter().ceiling_db;
        save_limiter();
    } else
        press(x, y, ctrl);
    redraw();
}

static void wheel(int x, int y, int steps, bool shift)
{
    const Hit h = hit_test(x, y);
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    if (h.control == kFader && !shift) {
        const float now = std::max(tracks[h.index].volume, 0.001f);
        sessions().set_volume((size_t)h.index, now * std::pow(10.0f, steps / 20.0f));
    } else if (h.control == kPan && !shift) {
        sessions().set_pan((size_t)h.index, std::round((tracks[h.index].pan + steps * 0.1f) * 50) / 50);
    } else if (h.control == kCeiling) {
        set_ceiling(g_limiter.ceiling_db + steps * 0.5);
    } else {
        g_win.scroll -= steps;
    }
    redraw();
}

// ---- Window -----------------------------------------------------------------

static HFONT make_font(int size, int weight)
{
    return CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, L"Segoe UI");
}

static void delete_fonts()
{
    for (HFONT* f : { &g_win.font, &g_win.small_font, &g_win.title_font }) {
        if (*f)
            DeleteObject(*f);
        *f = nullptr;
    }
}

static void set_scale(UINT dpi, const RECT& work)
{
    g_win.scale = std::min(dpi / 96.0f,
                           std::min((work.right - work.left) / (float)(kWinW + 16),
                                    (work.bottom - work.top) / (float)(kWinH + 40)));
    delete_fonts();
    g_win.font = make_font(13, FW_NORMAL);
    g_win.small_font = make_font(11, FW_NORMAL);
    g_win.title_font = make_font(18, FW_SEMIBOLD);
}

static void read_output_levels()
{
    const LightEqMeterShared* m = g_win.host.meter ? g_win.host.meter() : nullptr;
    float l = 0.0f, r = 0.0f, reduction = 0.0f;
    if (m && m->active && (DWORD)(GetTickCount() - (DWORD)m->update_tick) < 250) {
        l = leqm_bits_to_float(m->peak_l_bits);
        r = leqm_bits_to_float(m->peak_r_bits);
        reduction = -leqm_bits_to_float(m->limiter_gr_bits);
    }
    g_win.out_l = std::max(l, g_win.out_l * 0.86f);
    g_win.out_r = std::max(r, g_win.out_r * 0.86f);
    g_win.reduction = std::max(reduction, g_win.reduction * 0.86f);
}

static LRESULT CALLBACK mixer_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const int x = logical(GET_X_LPARAM(lp)), y = logical(GET_Y_LPARAM(lp));
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        paint(hdc, client);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerLevels && !IsIconic(hwnd)) {
            sessions().update_levels();
            read_output_levels();
            if (g_win.limiter_dirty && g_win.drag.control == kNone)
                save_limiter();
            load_limiter();
            if (levels_changed())
                InvalidateRect(hwnd, nullptr, FALSE);
        } else if (wp == kTimerRefresh) {
            if (g_win.limiter_dirty)
                save_limiter(); // also apply changes during a long drag
            sessions().refresh();
            redraw(); // apps and volumes can also change outside this window
        }
        return 0;
    case WM_LBUTTONDOWN:
        press(x, y, (wp & MK_CONTROL) != 0);
        return 0;
    case WM_LBUTTONDBLCLK:
        double_click(x, y, (wp & MK_CONTROL) != 0);
        return 0;
    case WM_MOUSEMOVE: {
        if (g_win.drag.control != kNone) {
            drag_move(x, y, (wp & MK_SHIFT) != 0);
            return 0;
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        const Hit h = hit_test(x, y);
        if (!(h == g_win.hover)) {
            g_win.hover = h;
            redraw();
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_win.hover = Hit();
        redraw();
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd)
            ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        g_win.drag = Hit();
        redraw();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &pt);
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        wheel(logical(pt.x), logical(pt.y), delta > 0 ? 1 : -1, (wp & MK_SHIFT) != 0);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(hwnd);
        return 0;
    case WM_DPICHANGED: {
        const RECT* rc = reinterpret_cast<const RECT*>(lp);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(MonitorFromRect(rc, MONITOR_DEFAULTTONEAREST), &mi);
        set_scale(HIWORD(wp), mi.rcWork);
        RECT frame = { 0, 0, px((float)kWinW), px((float)kWinH) };
        AdjustWindowRectExForDpi(&frame, (DWORD)GetWindowLongW(hwnd, GWL_STYLE), FALSE,
                                 (DWORD)GetWindowLongW(hwnd, GWL_EXSTYLE), HIWORD(wp));
        SetWindowPos(hwnd, nullptr, rc->left, rc->top, frame.right - frame.left,
                     frame.bottom - frame.top, SWP_NOZORDER | SWP_NOACTIVATE);
        redraw();
        return 0;
    }
    case WM_ENDSESSION:
        if (wp)
            sessions().clear_solo();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, kTimerLevels);
        KillTimer(hwnd, kTimerRefresh);
        sessions().clear_solo();
        if (g_win.limiter_dirty)
            save_limiter();
        for (std::pair<const std::wstring, HICON>& i : g_win.icons)
            if (i.second)
                DestroyIcon(i.second);
        g_win.icons.clear();
        delete_fonts();
        delete_background();
        g_win.shown.clear();
        g_win.hwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void mixer_init()
{
    mixer_service();
}

void mixer_service()
{
    if (!g_win.hwnd && sessions().has_held())
        sessions().refresh();
}

void mixer_set_theme(const Theme& theme)
{
    g_win.theme = theme;
    if (!g_win.hwnd)
        return;
    if (g_win.host.style_title_bar)
        g_win.host.style_title_bar(g_win.hwnd);
    redraw();
}

void mixer_shutdown()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
    delete g_sessions;
    g_sessions = nullptr;
}

void mixer_open(const MixerHost& host, const Theme& theme)
{
    g_win.theme = theme;
    if (g_win.hwnd) {
        ShowWindow(g_win.hwnd, IsIconic(g_win.hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(g_win.hwnd);
        return;
    }
    g_win.host = host;
    load_limiter();

    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = mixer_proc;
        wc.hInstance = inst;
        wc.hIcon = host.icon_big;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"LightAPOMixer";
        if (!RegisterClassW(&wc))
            return;
        registered = true;
    }
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(host.owner, MONITOR_DEFAULTTOPRIMARY), &mi);
    const UINT dpi = GetDpiForWindow(host.owner);
    set_scale(dpi, mi.rcWork);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT frame = { 0, 0, px((float)kWinW), px((float)kWinH) };
    AdjustWindowRectExForDpi(&frame, style, FALSE, 0, dpi);
    const int w = frame.right - frame.left, h = frame.bottom - frame.top;
    // Not owned by the main window, so it stays available when that one is in the tray.
    g_win.hwnd = CreateWindowExW(0, L"LightAPOMixer", L"LightAPO - Mixer", style,
                                 mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2,
                                 mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2,
                                 w, h, nullptr, nullptr, inst, nullptr);
    if (!g_win.hwnd)
        return;
    SendMessageW(g_win.hwnd, WM_SETICON, ICON_BIG, (LPARAM)host.icon_big);
    SendMessageW(g_win.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)host.icon_small);
    if (host.style_title_bar)
        host.style_title_bar(g_win.hwnd);
    sessions().refresh();
    SetTimer(g_win.hwnd, kTimerLevels, 33, nullptr);
    SetTimer(g_win.hwnd, kTimerRefresh, 1000, nullptr);
    ShowWindow(g_win.hwnd, SW_SHOW);
    SetForegroundWindow(g_win.hwnd);
}
