#define NOMINMAX
#include "ui_kit.h"

#include <objidl.h>

#include <algorithm>
#include <cstdarg>
#include <map>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

#include "ui_text.h"

float g_scale = 1.0f;
Theme g_theme;

static const float kPi = 3.14159265f;

int px(float v)
{
    return (int)std::lround(v * g_scale);
}

std::wstring utf8_to_wide(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)std::max(n, 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
    return out;
}

std::string wide_to_utf8(const std::wstring& w)
{
    if (w.empty())
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)std::max(n, 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], n, nullptr, nullptr);
    return out;
}

std::string format_text(const char* fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return buf;
}

// ---- Fonts ----

static std::map<int, HFONT> g_fonts;

static HFONT create_font(int size, int weight, const wchar_t* face, const wchar_t* fallback)
{
    for (const wchar_t* name : { face, fallback }) {
        HFONT font = CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
        // Windows 10 has no Segoe UI Variable: check what was really selected.
        HDC dc = GetDC(nullptr);
        HGDIOBJ old = SelectObject(dc, font);
        wchar_t actual[LF_FACESIZE] = {};
        GetTextFaceW(dc, LF_FACESIZE, actual);
        SelectObject(dc, old);
        ReleaseDC(nullptr, dc);
        if (name == fallback || lstrcmpiW(actual, name) == 0)
            return font;
        DeleteObject(font);
    }
    return nullptr;
}

HFONT ui_font(int size, bool bold)
{
    HFONT& font = g_fonts[size * 4 + (bold ? 1 : 0)];
    if (!font)
        font = create_font(size, bold ? FW_SEMIBOLD : FW_NORMAL,
                           g_theme.face ? g_theme.face
                           : size <= 11 ? L"Segoe UI Variable Small"
                           : size <= 16 ? L"Segoe UI Variable Text" : L"Segoe UI Variable Display",
                           L"Segoe UI");
    return font;
}

HFONT ui_mono_font(int size)
{
    HFONT& font = g_fonts[size * 4 + 2];
    if (!font)
        font = create_font(size, FW_NORMAL, L"Cascadia Mono", L"Consolas");
    return font;
}

void ui_fonts_reset()
{
    for (auto& f : g_fonts)
        DeleteObject(f.second);
    g_fonts.clear();
}

// ---- Drawing ----

static Gdiplus::Color gp(COLORREF c, int alpha = 255)
{
    return Gdiplus::Color((BYTE)alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

static bool visible(HDC dc, float l, float t, float r, float b)
{
    const RECT rc = { px(l) - 1, px(t) - 1, px(r) + 1, px(b) + 1 };
    return RectVisible(dc, &rc) != FALSE;
}

struct Canvas : Gdiplus::Graphics {
    explicit Canvas(HDC dc) : Gdiplus::Graphics(dc)
    {
        SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        ScaleTransform(g_scale, g_scale);
    }
};

static void rounded_path(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r)
{
    r = std::min(r, std::min(w, h) / 2.0f);
    if (r <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

void fill_panel(HDC dc, float l, float t, float r, float b, float radius, COLORREF top,
                COLORREF bottom, const COLORREF* border, Relief relief)
{
    if (r <= l || b <= t || !visible(dc, l, t, r, b))
        return;
    if (top == bottom) {
        // Square shapes, and the inside of big ones when only that is being painted.
        RECT area = { px(l), px(t), px(r), px(b) }, clip;
        GetClipBox(dc, &clip);
        const int edge = px(radius + 3.0f);
        const bool inside = clip.left >= area.left + edge && clip.top >= area.top + edge &&
                            clip.right <= area.right - edge && clip.bottom <= area.bottom - edge;
        if (inside || (radius <= 0.0f && !border && (relief == Relief::None || !g_theme.raised))) {
            if (inside)
                area = clip;
            area.right = std::max(area.right, area.left + 1);
            area.bottom = std::max(area.bottom, area.top + 1);
            SetDCBrushColor(dc, top);
            FillRect(dc, &area, (HBRUSH)GetStockObject(DC_BRUSH));
            return;
        }
    }
    Canvas g(dc);
    Gdiplus::GraphicsPath path;
    rounded_path(path, l, t, r - l, b - t, radius);
    if (top == bottom) {
        Gdiplus::SolidBrush brush(gp(top));
        g.FillPath(&brush, &path);
    } else {
        Gdiplus::LinearGradientBrush brush(Gdiplus::PointF(l, t - 0.5f), Gdiplus::PointF(l, b + 0.5f), gp(top), gp(bottom));
        g.FillPath(&brush, &path);
    }
    // Without a border the relief would cut round corners.
    if (g_theme.raised && relief != Relief::None && (border || radius <= 0.0f)) {
        const float o = border ? 1.5f : 0.5f, in = std::max(0.0f, radius);
        Gdiplus::Pen above(gp(relief == Relief::Raised ? g_theme.raise_hi : g_theme.sunk_hi), 1.0f);
        Gdiplus::Pen below(gp(relief == Relief::Raised ? g_theme.raise_lo : g_theme.sunk_lo), 1.0f);
        g.DrawLine(&above, l + o + in, t + o, r - o - in, t + o);
        g.DrawLine(&above, l + o, t + o + in, l + o, b - o - in);
        g.DrawLine(&below, l + o + in, b - o, r - o - in, b - o);
        g.DrawLine(&below, r - o, t + o + in, r - o, b - o - in);
    }
    if (border) {
        Gdiplus::GraphicsPath edge;
        rounded_path(edge, l + 0.5f, t + 0.5f, r - l - 1.0f, b - t - 1.0f, radius);
        Gdiplus::Pen pen(gp(*border), 1.0f);
        g.DrawPath(&pen, &edge);
    }
}

void fill_round(HDC dc, float l, float t, float r, float b, float radius, COLORREF fill, const COLORREF* border)
{
    fill_panel(dc, l, t, r, b, radius, fill, fill, border, Relief::None);
}

void fill_circle(HDC dc, float cx, float cy, float radius, COLORREF fill, const COLORREF* border)
{
    fill_round(dc, cx - radius, cy - radius, cx + radius, cy + radius, radius, fill, border);
}

static void draw_ring(HDC dc, float l, float t, float r, float b, float radius, float width, COLORREF color)
{
    if (!visible(dc, l - width, t - width, r + width, b + width))
        return;
    Canvas g(dc);
    Gdiplus::GraphicsPath path;
    rounded_path(path, l, t, r - l, b - t, radius);
    Gdiplus::Pen pen(gp(color), width);
    g.DrawPath(&pen, &path);
}

void draw_line(HDC dc, float x1, float y1, float x2, float y2, float width, COLORREF color)
{
    if (!visible(dc, std::min(x1, x2) - width, std::min(y1, y2) - width, std::max(x1, x2) + width, std::max(y1, y2) + width))
        return;
    Canvas g(dc);
    Gdiplus::Pen pen(gp(color), width);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

static std::vector<Gdiplus::PointF> to_points(const std::vector<float>& xy)
{
    std::vector<Gdiplus::PointF> p;
    p.reserve(xy.size() / 2);
    for (size_t i = 0; i + 1 < xy.size(); i += 2)
        p.push_back(Gdiplus::PointF(xy[i], xy[i + 1]));
    return p;
}

void draw_curve(HDC dc, const std::vector<float>& xy, float width, COLORREF color)
{
    const std::vector<Gdiplus::PointF> p = to_points(xy);
    if (p.size() < 2)
        return;
    Canvas g(dc);
    Gdiplus::Pen pen(gp(color), width);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawLines(&pen, p.data(), (INT)p.size());
}

void fill_area(HDC dc, const std::vector<float>& xy, COLORREF color, int alpha)
{
    const std::vector<Gdiplus::PointF> p = to_points(xy);
    if (p.size() < 3)
        return;
    Canvas g(dc);
    Gdiplus::SolidBrush brush(gp(color, alpha));
    g.FillPolygon(&brush, p.data(), (INT)p.size());
}

void draw_text(HDC dc, const std::string& s, int x, int y, int w, int h, UINT fmt, HFONT font, COLORREF color)
{
    if (s.empty() || !visible(dc, (float)x - 8, (float)y - 2, (float)(x + w) + 8, (float)(y + h) + 2))
        return;
    const std::wstring ws = utf8_to_wide(s);
    RECT r = { px((float)x), px((float)y), px((float)(x + w)), px((float)(y + h)) };
    const UINT flags = fmt | DT_NOPREFIX | DT_NOCLIP;
    if (ui_text_draw(dc, ws, r, flags, font, color))
        return;
    HFONT old = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, ws.c_str(), (int)ws.size(), &r, flags);
    SelectObject(dc, old);
}

int text_width(const std::string& s, HFONT font)
{
    const std::wstring ws = utf8_to_wide(s);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size = {};
    GetTextExtentPoint32W(dc, ws.c_str(), (int)ws.size(), &size);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return (int)std::ceil(size.cx / g_scale);
}

void draw_icon(HDC dc, Icon icon, float cx, float cy, COLORREF color)
{
    if (icon == Icon::None || !visible(dc, cx - 24, cy - 14, cx + 24, cy + 14))
        return;
    Canvas g(dc);
    Gdiplus::Pen pen(gp(color), 1.6f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::SolidBrush brush(gp(color));
    auto lines = [&](std::initializer_list<Gdiplus::PointF> p) {
        std::vector<Gdiplus::PointF> v;
        for (Gdiplus::PointF q : p)
            v.push_back(Gdiplus::PointF(cx + q.X, cy + q.Y));
        g.DrawLines(&pen, v.data(), (INT)v.size());
    };
    auto monitor = [&](float x) {
        g.DrawRectangle(&pen, cx + x - 10.0f, cy - 8.0f, 20.0f, 12.0f);
        g.DrawLine(&pen, cx + x, cy + 4.0f, cx + x, cy + 8.0f);
        g.DrawLine(&pen, cx + x - 5.0f, cy + 8.0f, cx + x + 5.0f, cy + 8.0f);
    };
    auto mic = [&](float x) {
        Gdiplus::GraphicsPath body;
        rounded_path(body, cx + x - 3.0f, cy - 9.0f, 6.0f, 11.0f, 3.0f);
        g.DrawPath(&pen, &body);
        g.DrawArc(&pen, cx + x - 6.0f, cy - 6.0f, 12.0f, 11.0f, 0.0f, 180.0f);
        g.DrawLine(&pen, cx + x, cy + 5.0f, cx + x, cy + 8.0f);
        g.DrawLine(&pen, cx + x - 4.0f, cy + 8.0f, cx + x + 4.0f, cy + 8.0f);
    };
    switch (icon) {
    case Icon::Down: lines({ { -4, -2 }, { 0, 2 }, { 4, -2 } }); break;
    case Icon::Left: lines({ { 2.5f, -5 }, { -2.5f, 0 }, { 2.5f, 5 } }); break;
    case Icon::Right: lines({ { -2, -4 }, { 2, 0 }, { -2, 4 } }); break;
    case Icon::Sliders:
        for (int i = 0; i < 3; i++) {
            const float y = cy - 5.0f + i * 5.0f, k = i == 1 ? 3.0f : -3.0f;
            g.DrawLine(&pen, cx - 7.0f, y, cx + 7.0f, y);
            g.FillEllipse(&brush, cx + k - 2.2f, y - 2.2f, 4.4f, 4.4f);
        }
        break;
    case Icon::Power:
        g.DrawArc(&pen, cx - 5.0f, cy - 4.5f, 10.0f, 10.0f, -55.0f, 290.0f);
        g.DrawLine(&pen, cx, cy - 6.5f, cx, cy - 0.5f);
        break;
    case Icon::Record: g.FillEllipse(&brush, cx - 7.5f, cy - 7.5f, 15.0f, 15.0f); break;
    case Icon::Pause:
        g.FillRectangle(&brush, cx - 5.5f, cy - 6.5f, 4.0f, 13.0f);
        g.FillRectangle(&brush, cx + 1.5f, cy - 6.5f, 4.0f, 13.0f);
        break;
    case Icon::Play: {
        const Gdiplus::PointF p[3] = { { cx - 4.5f, cy - 7.0f }, { cx + 7.0f, cy }, { cx - 4.5f, cy + 7.0f } };
        g.FillPolygon(&brush, p, 3);
        break;
    }
    case Icon::Stop: g.FillRectangle(&brush, cx - 6.0f, cy - 6.0f, 12.0f, 12.0f); break;
    case Icon::Monitor: monitor(0.0f); break;
    case Icon::Mic: mic(0.0f); break;
    case Icon::Both:
        monitor(-8.0f);
        mic(16.0f);
        lines({ { 5, 0 }, { 9, 0 } });
        lines({ { 7, -2 }, { 7, 2 } });
        break;
    default: break;
    }
}

// ---- Controls ----

int control_id(const std::string& key)
{
    static std::map<std::string, int> ids;
    const auto found = ids.find(key);
    if (found != ids.end())
        return found->second;
    const int id = (int)ids.size() + 1;
    ids[key] = id;
    return id;
}

Control make_control(Look look, const std::string& key, const std::string& name, int l, int t, int w, int h)
{
    Control c;
    c.look = look;
    c.key = key;
    c.id = control_id(key);
    c.name = name;
    c.label = name;
    c.l = l;
    c.t = t;
    c.r = l + w;
    c.b = t + h;
    switch (look) {
    case Look::Lamp: case Look::Toggle: case Look::Option: case Look::Switch: case Look::Chip:
    case Look::Choice: case Look::Header: case Look::Nav:
        c.role = AccRole::Toggle;
        break;
    case Look::Knob: case Look::Fader: case Look::Slider: case Look::Band: case Look::Node:
    case Look::Scroll:
        c.role = AccRole::Slider;
        break;
    case Look::Text: c.role = AccRole::Text; break;
    default: c.role = AccRole::Button; break;
    }
    return c;
}

Control make_button(const std::string& key, const std::string& name, int l, int t, int w, int h,
                    std::function<void()> press, Look look)
{
    Control c = make_control(look, key, name, l, t, w, h);
    c.press = std::move(press);
    return c;
}

Control make_value(Look look, const std::string& key, const std::string& name, int l, int t, int w, int h,
                   double value, double min, double max, double step, std::function<void(double)> set)
{
    Control c = make_control(look, key, name, l, t, w, h);
    c.value = value;
    c.min = min;
    c.max = max;
    c.step = step;
    c.set = std::move(set);
    return c;
}

double control_fraction(const Control& c, double value)
{
    if (!(c.max > c.min))
        return 0.0;
    const double f = c.log ? std::log(value / c.min) / std::log(c.max / c.min) : (value - c.min) / (c.max - c.min);
    return std::max(0.0, std::min(1.0, f));
}

double control_round(const Control& c, double v)
{
    const double unit = c.fine > 0.0 ? c.fine : c.step;
    return std::max(c.min, std::min(c.max, unit > 0.0 ? std::round(v / unit) * unit : v));
}

double control_value_at(const Control& c, double f)
{
    f = std::max(0.0, std::min(1.0, f));
    return control_round(c, c.log ? c.min * std::pow(c.max / c.min, f) : c.min + f * (c.max - c.min));
}

double control_step(const Control& c, double value, int steps)
{
    if (c.log) {
        const double unit = c.fine > 0.0 ? c.fine : c.step;
        const double v = std::round(value * std::pow(1.03, steps) / unit) * unit;
        value = std::fabs(v - value) < unit / 2 ? value + steps * unit : v; // low values must move too
    } else {
        value += steps * c.step;
    }
    return std::max(c.min, std::min(c.max, value));
}

static COLORREF shade(COLORREF c, bool hot, bool down)
{
    if (down)
        return mix_color(c, RGB(0, 0, 0), 0.18);
    return hot ? mix_color(c, RGB(255, 255, 255), 0.14) : c;
}

static void button_face(HDC dc, const Control& c, float radius, bool hot, bool down)
{
    if (down)
        fill_panel(dc, (float)c.l, (float)c.t, (float)c.r, (float)c.b, radius, g_theme.control_pressed,
                   g_theme.control_pressed, &g_theme.mark, Relief::Sunk);
    else
        fill_panel(dc, (float)c.l, (float)c.t, (float)c.r, (float)c.b, radius,
                   hot ? g_theme.control_hover : g_theme.control,
                   hot ? g_theme.control_hover : g_theme.control2, &g_theme.mark, Relief::Raised);
}

static void draw_knob(HDC dc, const Control& c, bool hot, bool down)
{
    const float cx = (c.l + c.r) / 2.0f, cy = c.t + 20.0f, a0 = 135.0f, sweep = 270.0f;
    const float at = (float)control_fraction(c, c.value) * sweep;
    const float from = c.bipolar ? (float)control_fraction(c, 0.0) * sweep : 0.0f;
    const COLORREF line = c.dim ? g_theme.mark : g_theme.accent;
    if (visible(dc, cx - 20, cy - 20, cx + 20, cy + 20)) {
        if (hot || down)
            fill_circle(dc, cx, cy, 12.0f, down ? g_theme.control_pressed : g_theme.control_hover);
        Canvas g(dc);
        Gdiplus::Pen back(gp(g_theme.mark), 3.0f), front(gp(line), 3.0f), needle(gp(g_theme.text), 2.5f);
        needle.SetStartCap(Gdiplus::LineCapRound);
        needle.SetEndCap(Gdiplus::LineCapRound);
        g.DrawArc(&back, cx - 16, cy - 16, 32.0f, 32.0f, a0, sweep);
        if (std::fabs(at - from) > 0.5f)
            g.DrawArc(&front, cx - 16, cy - 16, 32.0f, 32.0f, a0 + std::min(at, from), std::fabs(at - from));
        const float rad = (a0 + at) * kPi / 180.0f;
        g.DrawLine(&needle, cx + 4 * std::cos(rad), cy + 4 * std::sin(rad), cx + 11 * std::cos(rad), cy + 11 * std::sin(rad));
    }
    draw_text(dc, c.label2, c.l - 8, c.t + 38, c.r - c.l + 16, 14, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              ui_font(12, true), g_theme.text);
    if (c.b - c.t > 54)
        draw_text(dc, c.label, c.l - 12, c.t + 51, c.r - c.l + 24, 14, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                  ui_font(11), g_theme.text2);
}

static void draw_control(HDC dc, const Control& c, bool hot, bool down)
{
    const float l = (float)c.l, t = (float)c.t, r = (float)c.r, b = (float)c.b;
    const float radius = (float)g_theme.radius, small_radius = (float)g_theme.radius_in;
    const int w = c.r - c.l, h = c.b - c.t;
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    const UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    const COLORREF text = c.enabled ? g_theme.text : mix_color(g_theme.card, g_theme.text, 0.5);

    switch (c.look) {
    case Look::Button:
        button_face(dc, c, radius, hot && c.enabled, down);
        if (c.icon != Icon::None && !c.label.empty()) {
            const int tw = text_width(c.label, ui_font(13));
            const float x = l + (w - tw - 24) / 2.0f;
            draw_icon(dc, c.icon, x + 8, (t + b) / 2, text);
            draw_text(dc, c.label, (int)x + 24, c.t, tw + 4, h, left & ~DT_END_ELLIPSIS, ui_font(13), text);
        } else {
            draw_icon(dc, c.icon, (l + r) / 2, (t + b) / 2, text);
            draw_text(dc, c.label, c.l, c.t, w, h, center, ui_font(13), text);
        }
        break;
    case Look::Main:
        fill_panel(dc, l, t, r, b, radius, shade(g_theme.fill, hot, down), shade(g_theme.fill, hot, down), nullptr, Relief::Raised);
        draw_text(dc, c.label, c.l, c.t, w, h, center, ui_font(13), g_theme.on_fill);
        break;
    case Look::Lamp:
    case Look::Toggle: {
        const COLORREF fill = c.look == Look::Lamp ? g_theme.green : g_theme.fill;
        const COLORREF ink = c.on ? (c.look == Look::Lamp ? g_theme.on_green : g_theme.on_fill) : text;
        if (c.on)
            fill_panel(dc, l, t, r, b, radius, shade(fill, hot, down), shade(fill, hot, down), nullptr, Relief::Raised);
        else
            button_face(dc, c, radius, hot && c.enabled, down);
        if (c.icon != Icon::None) {
            const int tw = text_width(c.label, ui_font(13));
            const float x = l + (w - tw - 20) / 2.0f;
            draw_icon(dc, c.icon, x + 6, (t + b) / 2, ink);
            draw_text(dc, c.label, (int)x + 20, c.t, tw + 4, h, left & ~DT_END_ELLIPSIS, ui_font(13), ink);
        } else {
            draw_text(dc, c.label, c.l, c.t, w, h, center, ui_font(13), ink);
        }
        break;
    }
    case Look::Option:
        if (c.on)
            fill_round(dc, l, t, r, b, small_radius, shade(g_theme.fill, hot, down));
        else if (hot || down)
            fill_round(dc, l, t, r, b, small_radius, down ? g_theme.control_pressed : g_theme.control_hover);
        draw_text(dc, c.label, c.l, c.t, w, h, center, ui_font(13, c.look == Look::Option && h >= 28), c.on ? g_theme.on_fill : text);
        break;
    case Look::Nav:
        if (c.on || hot || down)
            fill_round(dc, l, t, r, b, radius, c.on ? g_theme.fill : down ? g_theme.control_pressed : g_theme.control);
        draw_text(dc, c.label, c.l + 12, c.t, w - 24, h, left, ui_font(13, c.on), c.on ? g_theme.on_fill : text);
        break;
    case Look::Switch: {
        const float mid = (t + b) / 2.0f, x = r - 44.0f;
        if (c.label2.empty()) {
            draw_text(dc, c.label, c.l, c.t, w - 60, h, left, ui_font(13), text);
        } else {
            draw_text(dc, c.label, c.l, (int)mid - 16, w - 60, 18, left, ui_font(13), text);
            draw_text(dc, c.label2, c.l, (int)mid + 1, w - 60, 16, left, ui_font(11), g_theme.text2);
        }
        if (c.on)
            fill_round(dc, x, mid - 12, r, mid + 12, 12, shade(g_theme.fill, hot, down));
        else
            fill_round(dc, x, mid - 12, r, mid + 12, 12, down ? g_theme.control_pressed : hot ? g_theme.control_hover : g_theme.control, &g_theme.mark);
        fill_circle(dc, c.on ? r - 12 : x + 12, mid, 7.5f, c.on ? g_theme.on_fill : text);
        break;
    }
    case Look::Chip:
        button_face(dc, c, radius, hot, down);
        if (c.on)
            draw_ring(dc, l + 1, t + 1, r - 1, b - 1, radius, 2.0f, g_theme.accent);
        draw_text(dc, c.label, c.l, c.t + h / 2 - 18, w, 18, center, ui_font(12, true), text);
        draw_text(dc, c.label2, c.l, c.t + h / 2, w, 18, center, ui_font(12), text);
        break;
    case Look::Round: {
        const float cx = (l + r) / 2, cy = (t + b) / 2;
        const bool rec = c.icon == Icon::Record;
        if (c.on && rec)
            fill_circle(dc, cx, cy, w / 2.0f, shade(g_theme.rec, hot, down));
        else
            fill_panel(dc, l, t, r, b, w / 2.0f, down ? g_theme.control_pressed : hot && c.enabled ? g_theme.control_hover : g_theme.control,
                       down ? g_theme.control_pressed : hot && c.enabled ? g_theme.control_hover : g_theme.control2,
                       c.enabled ? &g_theme.mark : &g_theme.card_border, Relief::None);
        draw_icon(dc, c.icon, cx, cy, rec ? (c.on ? g_theme.on_rec : g_theme.rec) : text);
        break;
    }
    case Look::Knob: draw_knob(dc, c, hot, down); break;
    case Look::Fader: {
        const float cx = (l + r) / 2, half = c.thumb / 2.0f;
        const float y = t + half + (float)(1.0 - control_fraction(c, c.value)) * (b - t - c.thumb);
        fill_round(dc, cx - 2, t, cx + 2, b, 2, g_theme.mark);
        fill_panel(dc, l, y - half, r, y + half, std::min(small_radius, 3.0f), shade(g_theme.fill, hot, down),
                   shade(g_theme.fill, hot, down), nullptr, Relief::Raised);
        break;
    }
    case Look::Slider: {
        const float cy = (t + b) / 2, x = l + 8 + (float)control_fraction(c, c.value) * (r - l - 16);
        fill_round(dc, l, cy - 4, r, cy + 4, 4, g_theme.disp, &g_theme.mark);
        fill_round(dc, l, cy - 4, x, cy + 4, 4, g_theme.fill);
        fill_circle(dc, x, cy, 8.0f, shade(g_theme.fill, hot, down), &g_theme.card);
        break;
    }
    case Look::Scroll: {
        const float y = t + (float)control_fraction(c, c.value) * (b - t - c.thumb);
        fill_round(dc, l + 4, t, r - 4, b, 4, g_theme.disp);
        fill_round(dc, l + 4, y, r - 4, y + c.thumb, 4, hot || down ? g_theme.text : g_theme.text2);
        break;
    }
    case Look::Band: {
        // Value above, frequency below, the travel in between.
        const float cx = (l + r) / 2, top = t + 24, bottom = b - 22, tw = std::min(20.0f, w - 4.0f);
        const float y = top + (float)(1.0 - control_fraction(c, c.value)) * (bottom - top);
        const float zero = top + (float)(1.0 - control_fraction(c, 0.0)) * (bottom - top);
        if (hot || down)
            fill_round(dc, l, t, r, b, small_radius, mix_color(g_theme.disp, g_theme.disp_text, 0.08));
        fill_round(dc, cx - 2, top, cx + 2, bottom, 2, mix_color(g_theme.disp, g_theme.disp_text, 0.42));
        fill_round(dc, cx - 2, std::min(y, zero), cx + 2, std::max(y, zero), 0, g_theme.curve);
        fill_round(dc, cx - tw / 2, y - 6, cx + tw / 2, y + 6, std::min(small_radius, 3.0f), shade(g_theme.curve, hot, down));
        const bool narrow = w < 34;
        draw_text(dc, c.label2, c.l - 6, c.t + 4, w + 12, 16, center, ui_font(narrow ? 11 : 12, true), g_theme.disp_text);
        draw_text(dc, c.label, c.l - 6, c.b - 18, w + 12, 16, center, ui_font(narrow ? 10 : 11), g_theme.disp_text2);
        break;
    }
    case Look::Node: {
        const float node_radius = g_theme.radius <= 2 ? 0.0f : 12.0f;
        const COLORREF line = c.dim ? g_theme.disp_text2 : g_theme.curve;
        if (hot || down)
            draw_ring(dc, l - 2, t - 2, r + 2, b + 2, node_radius > 0 ? 14.0f : 0.0f, 1.5f, line);
        fill_round(dc, l, t, r, b, node_radius, c.on ? line : g_theme.disp);
        draw_ring(dc, l + 1, t + 1, r - 1, b - 1, node_radius > 0 ? 11.0f : 0.0f, 2.0f, line);
        draw_text(dc, c.label, c.l, c.t, w, h, center, ui_font(11, true),
                  c.on ? (contrast_ratio(line, RGB(21, 21, 21)) >= 4.5 ? RGB(21, 21, 21) : RGB(255, 255, 255)) : g_theme.disp_text);
        break;
    }
    case Look::Field:
        button_face(dc, c, radius, hot && c.enabled, down);
        draw_text(dc, c.label, c.l + 12, c.t, w - 40, h, left, ui_font(13, c.on), text);
        draw_icon(dc, Icon::Down, r - 16, (t + b) / 2, text);
        break;
    case Look::Choice:
        button_face(dc, c, radius, hot && c.enabled, down);
        if (c.on)
            draw_ring(dc, l + 1, t + 1, r - 1, b - 1, radius, 2.0f, g_theme.accent);
        break;
    case Look::Plain:
        if (hot || down)
            draw_ring(dc, l + 0.5f, t + 0.5f, r - 0.5f, b - 0.5f, small_radius, 1.0f, g_theme.accent);
        break;
    case Look::Header:
        if (hot || down)
            fill_round(dc, l + 2, t + 2, r - 2, b - 2, radius, down ? g_theme.control_pressed : g_theme.control);
        draw_icon(dc, c.on ? Icon::Down : Icon::Right, l + 22, (t + b) / 2, text);
        draw_text(dc, c.label, c.l + 36, c.t, 80, h, left, ui_font(13, true), text);
        draw_text(dc, c.label2, c.l + 36 + text_width(c.label, ui_font(13, true)) + 8, c.t, 400, h, left, ui_font(12), g_theme.text2);
        break;
    default: break;
    }
}

bool Ui::shows(int l, int t, int r, int b) const
{
    return dc && visible(dc, (float)l, (float)t, (float)r, (float)b);
}

void Ui::put(Control c)
{
    if (c.look != Look::Text && shows(c.l - 16, c.t - 8, c.r + 16, c.b + 16))
        draw_control(dc, c, hot == c.id, down == c.id);
    controls.push_back(std::move(c));
}

void Ui::card(int l, int t, int w, int h)
{
    if (dc)
        fill_panel(dc, (float)l, (float)t, (float)(l + w), (float)(t + h), (float)g_theme.radius, g_theme.card, g_theme.card2, &g_theme.card_border, Relief::Raised);
}

void Ui::inner_card(int l, int t, int w, int h)
{
    if (dc)
        fill_panel(dc, (float)l, (float)t, (float)(l + w), (float)(t + h), (float)g_theme.radius_in,
                   g_theme.control, g_theme.control2, g_theme.dark && !g_theme.raised ? nullptr : &g_theme.card_border, Relief::Raised);
}

void Ui::display(int l, int t, int w, int h, bool border)
{
    if (dc)
        fill_panel(dc, (float)l, (float)t, (float)(l + w), (float)(t + h), border ? (float)g_theme.radius_in : 0.0f, g_theme.disp, g_theme.disp2,
                   border ? &g_theme.mark : nullptr, border ? Relief::Sunk : Relief::None);
}

void Ui::separator(int l, int y, int w)
{
    if (dc)
        fill_round(dc, (float)l, (float)y, (float)(l + w), (float)y + 1, 0, g_theme.card_border);
}

void Ui::option_frame(int l, int t, int w, int h)
{
    if (dc)
        fill_panel(dc, (float)l, (float)t, (float)(l + w), (float)(t + h), (float)g_theme.radius, g_theme.control, g_theme.control2, &g_theme.mark, Relief::Raised);
}

void Ui::text(const std::string& s, int l, int t, int w, int h, int size, bool bold, COLORREF color, UINT align)
{
    if (dc)
        draw_text(dc, s, l, t, w, h, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, ui_font(size, bold), color);
}

void Ui::title(const std::string& s, int l, int t, int w, int h)
{
    text(s, l, t, w, h, 22, true, g_theme.text);
    put(make_control(Look::Text, "title", s, l, t, w, h));
}

void Ui::bar(int l, int t, int w, int h, double level, COLORREF color)
{
    if (!shows(l, t, l + w, t + h))
        return;
    fill_round(dc, (float)l, (float)t, (float)(l + w), (float)(t + h), 0, g_theme.disp, &g_theme.mark);
    const float filled = (float)(std::max(0.0, std::min(1.0, level)) * (h - 2));
    if (filled >= 0.5f)
        fill_round(dc, l + 1.0f, t + h - 1 - filled, l + w - 1.0f, t + h - 1.0f, 0, color);
}

const Control* find_control(const std::vector<Control>& all, int id)
{
    for (const Control& c : all)
        if (c.id == id)
            return &c;
    return nullptr;
}

const Control* control_at(const std::vector<Control>& all, int x, int y)
{
    for (size_t i = all.size(); i-- > 0;) {
        const Control& c = all[i];
        if (c.look != Look::Text && x >= c.l && x < c.r && y >= c.t && y < c.b)
            return &c;
    }
    return nullptr;
}

void draw_focus(HDC dc, const Control& c)
{
    const float o = c.look == Look::Node ? 5.0f : 2.0f;
    draw_ring(dc, c.l - o, c.t - o, c.r + o, c.b + o, g_theme.radius + 1.0f, 2.0f, c.look == Look::Node || c.look == Look::Band ? g_theme.disp_text : g_theme.text);
}

void draw_tip(HDC dc, const std::string& tip, const Control& c, int client_w, int client_h)
{
    const int w = text_width(tip, ui_font(12)) + 20, h = 28;
    int x = (c.l + c.r) / 2 - w / 2, y = c.b + 6;
    if (y + h > client_h - 4)
        y = c.t - h - 6;
    x = std::max(4, std::min(client_w - w - 4, x));
    fill_panel(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), (float)g_theme.radius_in, g_theme.control, g_theme.control2, &g_theme.mark, Relief::None);
    draw_text(dc, tip, x, y, w, h, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui_font(12), g_theme.text);
}
