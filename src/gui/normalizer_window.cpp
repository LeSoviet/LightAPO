#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

#include <cmath>
#include <string>
#include <vector>

#include "config_format.h"
#include "normalizer_window.h"
#include "ui_text.h"

// Layout in logical pixels (96 DPI), matching the main window style.
static const int kWinW = 960;
static const int kWinH = 480;
static const int kHeaderX = 16;
static const int kHeaderY = 6;
static const int kHeaderW = 928;
static const int kHeaderH = 58;
static const int kProfileL = 504;
static const int kProfileT = 19;
static const int kProfileR = 704;
static const int kProfileB = 51;
static const int kIgnoreL = 712;
static const int kIgnoreT = 19;
static const int kIgnoreR = 768;
static const int kIgnoreB = 51;
static const int kSaveL = 776;
static const int kSaveT = 19;
static const int kSaveR = 832;
static const int kSaveB = 51;
static const int kCloseL = 840;
static const int kCloseT = 19;
static const int kCloseR = 928;
static const int kCloseB = 51;
static const int kCardX = 16;
static const int kCardY = 76;
static const int kCardW = 928;
static const int kCardH = 388;
static const int kSwitchX = 864;
static const int kSwitchY = 84;
static const int kSwitchW = 56;
static const int kSwitchH = 28;
static const int kGainBarL = 260;
static const int kGainBarW = 640;
static const int kGainBarY = 174;
static const int kGainBarH = 8;
static const int kRowLabelX = 44;
static const int kSliderL = 220;
static const int kSliderW = 580;
static const int kValueX = 816;
static const int kValueW = 104;
static const int kRow[4] = { 232, 288, 344, 400 }; // label top; slider center +14

static const UINT_PTR kTimerLevels = 1;

enum Control {
    kNone, kOnOff, kTarget, kBoost, kCut, kResponse, kProfile, kSave, kIgnore, kClose
};

struct Hit {
    Control control = kNone;
    int index = -1;
    bool operator==(const Hit& o) const { return control == o.control && index == o.index; }
};

struct NormalizerWindow {
    HWND hwnd = nullptr;
    NormalizerHost host;
    Theme theme;
    float scale = 1.0f;
    HFONT font = nullptr;
    HFONT small_font = nullptr;
    HFONT title_font = nullptr;
    HFONT section_font = nullptr;
    HFONT value_font = nullptr;
    HFONT button_font = nullptr;
    Hit hover, drag;
    double gain_db = 0.0;
    bool dirty = false;
    ULONGLONG last_save = 0;
    bool stale = true;
    HBITMAP background = nullptr;
    SIZE background_size = {};
    int shown_gain = 0;
};

static NormalizerWindow g_win;
static NormalizerSettings g_settings;

static void redraw()
{
    g_win.stale = true;
    if (g_win.hwnd)
        InvalidateRect(g_win.hwnd, nullptr, FALSE);
}

static bool same_settings(const NormalizerSettings& a, const NormalizerSettings& b)
{
    return a.enabled == b.enabled && a.target_db == b.target_db &&
           a.max_boost_db == b.max_boost_db && a.max_cut_db == b.max_cut_db &&
           a.response_ms == b.response_ms;
}

static void save_settings()
{
    g_win.dirty = g_win.host.set_settings && !g_win.host.set_settings(g_settings);
}

static void load_settings()
{
    if (g_win.host.get_settings && !g_win.dirty && g_win.drag.control == kNone) {
        const NormalizerSettings now = g_win.host.get_settings();
        if (!same_settings(now, g_settings)) {
            g_settings = now;
            redraw();
        }
    }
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

static std::wstring gain_text(double db)
{
    if (std::fabs(db) < 0.05)
        return L"0.0 dB";
    return fmt(L"%+.1f dB", db);
}

static std::wstring target_text(double db)
{
    if (std::fabs(db) < 0.05)
        return L"0.0 dB";
    return fmt(L"%+.1f dB", db);
}

static bool is_over(Control c, int index)
{
    const Hit& h = g_win.drag.control != kNone ? g_win.drag : g_win.hover;
    return h.control == c && h.index == index;
}

static COLORREF ink_on(COLORREF fill)
{
    const int light = GetRValue(fill) * 299 + GetGValue(fill) * 587 + GetBValue(fill) * 114;
    return light > 140000 ? RGB(20, 20, 20) : RGB(255, 255, 255);
}

static COLORREF shade_border(COLORREF c)
{
    return RGB((int)(GetRValue(c) * 0.78f), (int)(GetGValue(c) * 0.78f),
               (int)(GetBValue(c) * 0.78f));
}

static COLORREF shade_color(COLORREF c, float f)
{
    int r = (int)(GetRValue(c) * f);
    int g = (int)(GetGValue(c) * f);
    int b = (int)(GetBValue(c) * f);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

static void button(HDC dc, int x, int y, int w, int h, const wchar_t* label, bool on,
                   COLORREF on_color, bool hot)
{
    const Theme& t = g_win.theme;
    const COLORREF fill = on ? on_color : hot ? t.control_hover : t.control;
    const COLORREF edge = on ? shade_border(on_color) : t.control_border;
    box(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 4, fill, &edge);
    text(dc, label, x, y, w, h, DT_CENTER, g_win.button_font, on ? ink_on(fill) : t.text);
}

// Horizontal slider matching the main window's sliders.
static void hslider(HDC dc, int x, int center_y, int width, double value, bool hot,
                    bool enabled, bool active = true)
{
    const Theme& t = g_win.theme;
    value = std::max(0.0, std::min(1.0, value));
    box(dc, (float)x, (float)(center_y - 2), (float)(x + width), (float)(center_y + 2), 2,
        t.track);
    if (enabled && active && value > 0.0)
        box(dc, (float)x, (float)(center_y - 2), (float)(x + value * width),
            (float)(center_y + 2), 2, t.accent);
    const float cx = (float)(x + value * width);
    const float cy = (float)center_y;
    Gdiplus::Graphics g(dc);
    setup(g);
    const COLORREF outer = enabled ? (hot ? t.control_hover : t.thumb) : t.control;
    Gdiplus::SolidBrush face(color(outer));
    Gdiplus::Pen border(color(t.control_border), 1.0f);
    g.FillEllipse(&face, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    g.DrawEllipse(&border, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    if (enabled) {
        Gdiplus::SolidBrush inner(color(active ? t.accent : t.thumb));
        g.FillEllipse(&inner, cx - 4.0f, cy - 4.0f, 8.0f, 8.0f);
    }
}

static void fill(HDC dc, float l, float t, float r, float b, COLORREF c)
{
    const RECT rc = { px(l), px(t), px(r), px(b) };
    if (rc.bottom <= rc.top || rc.right <= rc.left)
        return;
    SetDCBrushColor(dc, c);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}

static double target_position()
{
    return (g_settings.target_db - kNormalizerTargetMin) /
           (kNormalizerTargetMax - kNormalizerTargetMin);
}

static double boost_position()
{
    return (g_settings.max_boost_db - kNormalizerBoostMin) /
           (kNormalizerBoostMax - kNormalizerBoostMin);
}

static double cut_position()
{
    return (g_settings.max_cut_db - kNormalizerCutMin) /
           (kNormalizerCutMax - kNormalizerCutMin);
}

static double response_position()
{
    return (g_settings.response_ms - kNormalizerResponseMin) /
           (kNormalizerResponseMax - kNormalizerResponseMin);
}

static const std::string* window_profile()
{
    return g_win.host.profile ? g_win.host.profile() : nullptr;
}

static std::wstring wide_from_utf8(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}

static bool window_unsaved()
{
    return g_win.host.unsaved && g_win.host.unsaved();
}

static void draw_profile_button(HDC dc)
{
    const Theme& t = g_win.theme;
    const bool hover = is_over(kProfile, 0);
    box(dc, (float)kProfileL, (float)kProfileT, (float)kProfileR, (float)kProfileB, 4,
        hover ? t.control_hover : t.control, &t.control_border);
    std::string label;
    if (const std::string* p = window_profile())
        label = *p;
    if (window_unsaved())
        label += " *";
    text(dc, wide_from_utf8(label), kProfileL + 10, kProfileT,
         kProfileR - kProfileL - 34, kProfileB - kProfileT, DT_LEFT, g_win.font, t.text);
    const int cx = px((float)(kProfileR - 16));
    const int cy = px((float)((kProfileT + kProfileB) / 2));
    HPEN pen = CreatePen(PS_SOLID, 1, t.text2);
    HPEN old = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, cx - px(4), cy - px(2), nullptr);
    LineTo(dc, cx, cy + px(2));
    LineTo(dc, cx + px(4), cy - px(2));
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void draw_save_button(HDC dc)
{
    if (!window_unsaved())
        return;
    const Theme& t = g_win.theme;
    const bool hover = is_over(kSave, 0);
    const COLORREF base = t.green;
    const COLORREF fill = hover ? shade_color(base, 1.10f) : base;
    box(dc, (float)kSaveL, (float)kSaveT, (float)kSaveR, (float)kSaveB, 4, fill, &base);
    const COLORREF icon = ink_on(fill);
    const float cx = (float)(kSaveL + kSaveR) * 0.5f;
    const float cy = (float)(kSaveT + kSaveB) * 0.5f;
    const float x = cx - 7.0f, y = cy - 7.0f;
    Gdiplus::Graphics g(dc);
    setup(g);
    Gdiplus::Pen pen(color(icon), 1.6f);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::PointF floppy[5] = {
        Gdiplus::PointF(x, y), Gdiplus::PointF(x + 10.0f, y),
        Gdiplus::PointF(x + 14.0f, y + 4.0f), Gdiplus::PointF(x + 14.0f, y + 14.0f),
        Gdiplus::PointF(x, y + 14.0f)
    };
    g.DrawPolygon(&pen, floppy, 5);
    g.DrawLine(&pen, x + 4.0f, y, x + 4.0f, y + 5.0f);
    g.DrawLine(&pen, x + 9.0f, y, x + 9.0f, y + 5.0f);
    g.DrawLine(&pen, x + 4.0f, y + 5.0f, x + 9.0f, y + 5.0f);
    g.DrawLine(&pen, x + 3.5f, y + 9.0f, x + 10.5f, y + 9.0f);
}

static void draw_ignore_button(HDC dc)
{
    if (!window_unsaved())
        return;
    const Theme& t = g_win.theme;
    const bool hover = is_over(kIgnore, 0);
    const COLORREF base = t.red;
    const COLORREF fill = hover ? shade_color(base, 1.10f) : base;
    box(dc, (float)kIgnoreL, (float)kIgnoreT, (float)kIgnoreR, (float)kIgnoreB, 4, fill, &base);
    const COLORREF icon = ink_on(fill);
    const float cx = (float)(kIgnoreL + kIgnoreR) * 0.5f;
    const float cy = (float)(kIgnoreT + kIgnoreB) * 0.5f;
    Gdiplus::Graphics g(dc);
    setup(g);
    Gdiplus::Pen pen(color(icon), 2.0f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f);
    g.DrawLine(&pen, cx + 5.5f, cy - 5.5f, cx - 5.5f, cy + 5.5f);
}

static void paint_background(HDC dc, const RECT& client)
{
    const Theme& t = g_win.theme;
    HBRUSH bg = CreateSolidBrush(t.bg);
    FillRect(dc, &client, bg);
    DeleteObject(bg);

    // Header card, same pattern as the main window.
    box(dc, (float)kHeaderX, (float)kHeaderY, (float)(kHeaderX + kHeaderW),
        (float)(kHeaderY + kHeaderH), 8, t.card, &t.card_border);
    text(dc, L"Normalizer", kHeaderX + 16, kHeaderY, 130, kHeaderH, DT_LEFT,
         g_win.title_font, t.text);
    text(dc, L"Keeps output loudness steady.", kHeaderX + 148, kHeaderY,
         kProfileL - (kHeaderX + 148) - 12, kHeaderH, DT_RIGHT, g_win.small_font, t.text2);
    draw_profile_button(dc);
    draw_save_button(dc);
    draw_ignore_button(dc);
    button(dc, kCloseL, kCloseT, kCloseR - kCloseL, kCloseB - kCloseT, L"Close", false, t.accent,
           is_over(kClose, 0));

    // Settings card.
    box(dc, (float)kCardX, (float)kCardY, (float)(kCardX + kCardW),
        (float)(kCardY + kCardH), 8, t.card, &t.card_border);
    const bool on = g_settings.enabled;
    box(dc, (float)(kCardX + 12), (float)(kCardY + 14), (float)(kCardX + 16),
        (float)(kCardY + 28), 2, on ? t.green : t.track);
    text(dc, L"Normalizer", kCardX + 24, kCardY + 8, 200, 24, DT_LEFT, g_win.section_font,
         t.text);
    text(dc, L"Loudness leveling; 0 dB = -18 LUFS (ReplayGain).",
         kCardX + 24, kCardY + 34, 700, 18, DT_LEFT, g_win.small_font, t.text2);
    button(dc, kSwitchX, kSwitchY, kSwitchW, kSwitchH, on ? L"On" : L"Off", on, t.green,
           is_over(kOnOff, 0));

    text(dc, L"Current gain", 44, 140, 160, 18, DT_LEFT, g_win.small_font, t.text2);
    text(dc, gain_text(g_win.gain_db), 44, 158, 200, 40, DT_LEFT, g_win.title_font,
         on ? t.text : t.text2);
    box(dc, (float)kGainBarL, (float)kGainBarY, (float)(kGainBarL + kGainBarW),
        (float)(kGainBarY + kGainBarH), 4, t.track);
    const double cut = g_settings.max_cut_db;
    const double boost = g_settings.max_boost_db;
    const double span = cut + boost;
    if (on && span > 0.001) {
        const double zero = cut / span;
        const double pos = std::max(0.0, std::min(1.0, (g_win.gain_db + cut) / span));
        const double x0 = kGainBarL + zero * kGainBarW;
        const double x1 = kGainBarL + pos * kGainBarW;
        if (std::fabs(x1 - x0) > 0.5)
            box(dc, (float)std::min(x0, x1), (float)kGainBarY,
                (float)std::max(x0, x1), (float)(kGainBarY + kGainBarH), 4, t.accent);
        const float zx = (float)(kGainBarL + zero * kGainBarW);
        fill(dc, zx - 0.5f, (float)(kGainBarY - 4), zx + 0.5f,
             (float)(kGainBarY + kGainBarH + 4), t.text2);
    }
    text(dc, fmt(L"-%.0f dB", cut), kGainBarL, 186, 90, 16, DT_LEFT, g_win.small_font, t.text2);
    text(dc, fmt(L"+%.0f dB", boost), kGainBarL + kGainBarW - 90, 186, 90, 16, DT_RIGHT,
         g_win.small_font, t.text2);

    struct Row {
        Control control;
        const wchar_t* label;
        double value;
        std::wstring value_text;
    };
    Row rows[4] = {
        { kTarget, L"Target level", target_position(), target_text(g_settings.target_db) },
        { kBoost, L"Max boost", boost_position(), fmt(L"+%.1f dB", g_settings.max_boost_db) },
        { kCut, L"Max cut", cut_position(), fmt(L"-%.1f dB", g_settings.max_cut_db) },
        { kResponse, L"Response", response_position(),
          fmt(L"%.2f s", g_settings.response_ms / 1000.0) },
    };
    for (int i = 0; i < 4; i++) {
        const Row& r = rows[i];
        const int y = kRow[i];
        text(dc, r.label, kRowLabelX, y, 160, 24, DT_LEFT, g_win.font, t.text);
        hslider(dc, kSliderL, y + 14, kSliderW, r.value, is_over(r.control, 0), on, true);
        text(dc, r.value_text, kValueX, y, kValueW, 24, DT_RIGHT, g_win.font,
             on ? t.text : t.text2);
    }
}

static void paint_live(HDC dc)
{
    // Only the gain readout changes between frames.
    const bool on = g_settings.enabled;
    const Theme& t = g_win.theme;
    const int x0 = px(44.0f), y0 = px(158.0f), w = px(200.0f), h = px(40.0f);
    const RECT r = { x0, y0, x0 + w, y0 + h };
    HBRUSH bg = CreateSolidBrush(t.card);
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    text(dc, gain_text(g_win.gain_db), 44, 158, 200, 40, DT_LEFT, g_win.title_font,
         on ? t.text : t.text2);

    const int bl = px((float)kGainBarL), bt = px((float)(kGainBarY - 4));
    const int br = px((float)(kGainBarL + kGainBarW)), bb = px((float)(kGainBarY + kGainBarH + 4));
    const RECT bar = { bl, bt, br, bb };
    HBRUSH card = CreateSolidBrush(t.card);
    FillRect(dc, &bar, card);
    DeleteObject(card);
    box(dc, (float)kGainBarL, (float)kGainBarY, (float)(kGainBarL + kGainBarW),
        (float)(kGainBarY + kGainBarH), 4, t.track);
    const double cut = g_settings.max_cut_db;
    const double boost = g_settings.max_boost_db;
    const double span = cut + boost;
    if (on && span > 0.001) {
        const double zero = cut / span;
        const double pos = std::max(0.0, std::min(1.0, (g_win.gain_db + cut) / span));
        const double x0f = kGainBarL + zero * kGainBarW;
        const double x1f = kGainBarL + pos * kGainBarW;
        if (std::fabs(x1f - x0f) > 0.5)
            box(dc, (float)std::min(x0f, x1f), (float)kGainBarY,
                (float)std::max(x0f, x1f), (float)(kGainBarY + kGainBarH), 4, t.accent);
        const float zx = (float)(kGainBarL + zero * kGainBarW);
        fill(dc, zx - 0.5f, (float)(kGainBarY - 4), zx + 0.5f,
             (float)(kGainBarY + kGainBarH + 4), t.text2);
    }
    // Tick labels stay in the cached background; redraw just the bar area.
    text(dc, fmt(L"-%.0f dB", cut), kGainBarL, 186, 90, 16, DT_LEFT, g_win.small_font, t.text2);
    text(dc, fmt(L"+%.0f dB", boost), kGainBarL + kGainBarW - 90, 186, 90, 16, DT_RIGHT,
         g_win.small_font, t.text2);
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
    paint_live(mem);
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
    if (inside(x, y, kCloseL, kCloseT, kCloseR - kCloseL, kCloseB - kCloseT)) {
        h.control = kClose;
        h.index = 0;
        return h;
    }
    if (inside(x, y, kProfileL, kProfileT, kProfileR - kProfileL, kProfileB - kProfileT)) {
        h.control = kProfile;
        h.index = 0;
        return h;
    }
    if (window_unsaved() &&
        inside(x, y, kIgnoreL, kIgnoreT, kIgnoreR - kIgnoreL, kIgnoreB - kIgnoreT)) {
        h.control = kIgnore;
        h.index = 0;
        return h;
    }
    if (window_unsaved() &&
        inside(x, y, kSaveL, kSaveT, kSaveR - kSaveL, kSaveB - kSaveT)) {
        h.control = kSave;
        h.index = 0;
        return h;
    }
    if (inside(x, y, kSwitchX, kSwitchY, kSwitchW, kSwitchH)) {
        h.control = kOnOff;
        h.index = 0;
        return h;
    }
    const Control controls[4] = { kTarget, kBoost, kCut, kResponse };
    for (int i = 0; i < 4; i++) {
        if (g_settings.enabled &&
            inside(x, y, kSliderL - 12, kRow[i], kSliderW + 24, 30)) {
            h.control = controls[i];
            h.index = 0;
            return h;
        }
        // Labels/values also allow wheel and double-click resets.
        if (g_settings.enabled &&
            inside(x, y, kRowLabelX, kRow[i], kValueX + kValueW - kRowLabelX, 28)) {
            h.control = controls[i];
            h.index = 0;
            return h;
        }
    }
    return h;
}

static float slider_pos(int x, int left, int width)
{
    return std::max(0.0f, std::min(1.0f, (float)(x - left) / (float)width));
}

static void set_target(double db)
{
    db = std::round(db * 2.0) / 2.0;
    g_settings.target_db = std::max(kNormalizerTargetMin, std::min(kNormalizerTargetMax, db));
    g_win.dirty = true;
}

static void set_boost(double db)
{
    db = std::round(db * 2.0) / 2.0;
    g_settings.max_boost_db = std::max(kNormalizerBoostMin, std::min(kNormalizerBoostMax, db));
    g_win.dirty = true;
}

static void set_cut(double db)
{
    db = std::round(db * 2.0) / 2.0;
    g_settings.max_cut_db = std::max(kNormalizerCutMin, std::min(kNormalizerCutMax, db));
    g_win.dirty = true;
}

static void set_response(double ms)
{
    ms = std::round(ms / 50.0) * 50.0;
    g_settings.response_ms = std::max(kNormalizerResponseMin,
                                      std::min(kNormalizerResponseMax, ms));
    g_win.dirty = true;
}

static void drag_move(int x)
{
    switch (g_win.drag.control) {
    case kTarget:
        set_target(kNormalizerTargetMin +
                   (double)slider_pos(x, kSliderL, kSliderW) *
                       (kNormalizerTargetMax - kNormalizerTargetMin));
        break;
    case kBoost:
        set_boost(kNormalizerBoostMin +
                  (double)slider_pos(x, kSliderL, kSliderW) *
                      (kNormalizerBoostMax - kNormalizerBoostMin));
        break;
    case kCut:
        set_cut(kNormalizerCutMin +
                (double)slider_pos(x, kSliderL, kSliderW) *
                    (kNormalizerCutMax - kNormalizerCutMin));
        break;
    case kResponse:
        set_response(kNormalizerResponseMin +
                     (double)slider_pos(x, kSliderL, kSliderW) *
                         (kNormalizerResponseMax - kNormalizerResponseMin));
        break;
    default:
        break;
    }
    redraw();
}

static void press(int x, int y)
{
    const Hit h = hit_test(x, y);
    if (h.control == kNone)
        return;
    switch (h.control) {
    case kClose:
        DestroyWindow(g_win.hwnd);
        return;
    case kProfile:
        if (g_win.host.open_presets)
            g_win.host.open_presets(g_win.hwnd);
        redraw();
        return;
    case kSave:
        if (g_win.host.save_prompt)
            g_win.host.save_prompt(g_win.hwnd);
        redraw();
        return;
    case kIgnore:
        g_win.dirty = false;
        if (g_win.host.reload_profile)
            g_win.host.reload_profile(g_win.hwnd);
        load_settings();
        redraw();
        return;
    case kOnOff:
        g_settings.enabled = !g_settings.enabled;
        save_settings();
        redraw();
        return;
    default:
        g_win.drag = h;
        SetCapture(g_win.hwnd);
        drag_move(x);
        break;
    }
    redraw();
}

static void reset_control(Control c)
{
    const NormalizerSettings defaults;
    switch (c) {
    case kTarget:
        g_settings.target_db = defaults.target_db;
        break;
    case kBoost:
        g_settings.max_boost_db = defaults.max_boost_db;
        break;
    case kCut:
        g_settings.max_cut_db = defaults.max_cut_db;
        break;
    case kResponse:
        g_settings.response_ms = defaults.response_ms;
        break;
    default:
        return;
    }
    g_win.dirty = true;
    save_settings();
    redraw();
}

static void wheel(int x, int y, int steps)
{
    const Hit h = hit_test(x, y);
    switch (h.control) {
    case kTarget:
        set_target(g_settings.target_db + steps * 0.5);
        break;
    case kBoost:
        set_boost(g_settings.max_boost_db + steps * 0.5);
        break;
    case kCut:
        set_cut(g_settings.max_cut_db + steps * 0.5);
        break;
    case kResponse:
        set_response(g_settings.response_ms + steps * 100.0);
        break;
    default:
        return;
    }
    save_settings();
    redraw();
}

// ---- Window -----------------------------------------------------------------

static HFONT make_font(int size, int weight, const wchar_t* face, const wchar_t* fallback)
{
    HFONT font = CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, face);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE] = {};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    if (lstrcmpiW(actual, face) != 0) {
        DeleteObject(font);
        font = CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, fallback);
    }
    return font;
}

static void delete_fonts()
{
    for (HFONT* f : { &g_win.font, &g_win.small_font, &g_win.title_font,
                      &g_win.section_font, &g_win.value_font, &g_win.button_font }) {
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
    g_win.font = make_font(13, FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.small_font = make_font(11, FW_NORMAL, L"Segoe UI Variable Small", L"Segoe UI");
    g_win.title_font = make_font(26, FW_SEMIBOLD, L"Segoe UI Variable Display", L"Segoe UI");
    g_win.section_font = make_font(14, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.value_font = make_font(19, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.button_font = make_font(12, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
}

static void read_gain()
{
    const LightEqMeterShared* m = g_win.host.meter ? g_win.host.meter() : nullptr;
    float target = 0.0f;
    if (m && m->active && (DWORD)(GetTickCount() - (DWORD)m->update_tick) < 250)
        target = leqm_bits_to_float(InterlockedCompareExchange(
            const_cast<volatile LONG*>(&m->normalizer_gain_bits), 0, 0));
    if (!g_settings.enabled)
        target = 0.0f;
    g_win.gain_db += ((double)target - g_win.gain_db) * 0.35;
    if (std::fabs(g_win.gain_db) < 0.05)
        g_win.gain_db = 0.0;
}

static bool gain_changed()
{
    const int now = std::lround(g_win.gain_db * 10.0);
    if (now == g_win.shown_gain)
        return false;
    g_win.shown_gain = now;
    return true;
}

static LRESULT CALLBACK normalizer_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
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
            read_gain();
            if (g_win.dirty) {
                const ULONGLONG now = GetTickCount64();
                if (g_win.drag.control == kNone || now - g_win.last_save >= 150) {
                    save_settings();
                    g_win.last_save = now;
                }
            }
            load_settings();
            if (gain_changed())
                InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        press(x, y);
        return 0;
    case WM_LBUTTONDBLCLK: {
        const Hit h = hit_test(x, y);
        if (h.control == kTarget || h.control == kBoost || h.control == kCut ||
            h.control == kResponse)
            reset_control(h.control);
        else
            press(x, y);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (g_win.drag.control != kNone) {
            drag_move(x);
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
        if (g_win.drag.control != kNone) {
            g_win.drag = Hit();
            if (g_win.dirty) {
                save_settings();
                g_win.last_save = GetTickCount64();
            }
            redraw();
        }
        return 0;
    case WM_CAPTURECHANGED:
        g_win.drag = Hit();
        redraw();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &pt);
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        wheel(logical(pt.x), logical(pt.y), delta > 0 ? 1 : -1);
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
    case WM_DESTROY:
        KillTimer(hwnd, kTimerLevels);
        if (g_win.dirty)
            save_settings();
        delete_fonts();
        delete_background();
        g_win.shown_gain = INT_MIN;
        g_win.hwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void normalizer_set_theme(const Theme& theme)
{
    g_win.theme = theme;
    if (!g_win.hwnd)
        return;
    if (g_win.host.style_title_bar)
        g_win.host.style_title_bar(g_win.hwnd);
    redraw();
}

void normalizer_shutdown()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
}

void normalizer_open(const NormalizerHost& host, const Theme& theme)
{
    g_win.theme = theme;
    if (g_win.hwnd) {
        ShowWindow(g_win.hwnd, IsIconic(g_win.hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(g_win.hwnd);
        return;
    }
    g_win.host = host;
    if (g_win.host.get_settings)
        g_settings = g_win.host.get_settings();
    g_win.dirty = false;
    g_win.gain_db = 0.0;
    g_win.shown_gain = INT_MIN;
    g_win.drag = Hit();
    g_win.hover = Hit();

    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = normalizer_proc;
        wc.hInstance = inst;
        wc.hIcon = host.icon_big;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"LightAPONormalizer";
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
    g_win.hwnd = CreateWindowExW(0, L"LightAPONormalizer", L"LightAPO - Normalizer", style,
                                 mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2,
                                 mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2,
                                 w, h, nullptr, nullptr, inst, nullptr);
    if (!g_win.hwnd)
        return;
    SendMessageW(g_win.hwnd, WM_SETICON, ICON_BIG, (LPARAM)host.icon_big);
    SendMessageW(g_win.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)host.icon_small);
    if (host.style_title_bar)
        host.style_title_bar(g_win.hwnd);
    SetTimer(g_win.hwnd, kTimerLevels, 33, nullptr);
    ShowWindow(g_win.hwnd, SW_SHOW);
    SetForegroundWindow(g_win.hwnd);
}
