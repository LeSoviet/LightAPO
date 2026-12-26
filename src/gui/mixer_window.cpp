#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commoncontrols.h>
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

// Layout in logical pixels (96 DPI): the content is authored on a 960x824
// canvas and scaled uniformly to fit the client exactly (880/960), centered
// if the work-area clamp ever shrinks the scale below the DPI scale.
static const int kWinW = 880;
static const int kWinH = 756;
static const float kLayoutScale = 0.9167f;
static const int kCanvasW = 960;
static const int kCanvasH = 824;
static const int kHeaderX = 16;
static const int kHeaderY = 6;
static const int kHeaderW = 928;
static const int kHeaderH = 72;
static const int kProfileL = 504;
static const int kProfileT = 26;
static const int kProfileR = 704;
static const int kProfileB = 58;
static const int kIgnoreL = 712;
static const int kIgnoreT = 26;
static const int kIgnoreR = 768;
static const int kIgnoreB = 58;
static const int kSaveL = 776;
static const int kSaveT = 26;
static const int kSaveR = 832;
static const int kSaveB = 58;
static const int kCloseL = 840;
static const int kCloseT = 26;
static const int kCloseR = 928;
static const int kCloseB = 58;
static const int kAppsX = 16;
static const int kAppsY = 90;
static const int kAppsW = 928;
static const int kAppsH = 446;
static const int kRowsX = 28;
static const int kRowsY = 130;
// 12 px gutter between row end (28+884=912) and the vertical scrollbar.
static const int kRowW = 884;
static const int kRowH = 66;
static const int kRowPitch = 76;
static const int kVisible = 5;
static const int kSliderLabelX = 220;
static const int kSliderL = 285;
static const int kSliderR = 800;
static const int kSliderW = 515;
static const int kValueX = 820;
static const int kValueW = 80;
static const int kScrollX = kAppsX + kAppsW - 12 - 8;
static const int kScrollW = 8;
static const int kScrollTop = kRowsY;
static const int kScrollH = kVisible * kRowPitch;
static const int kBottomY = 548;
static const int kBottomH = 260;
static const int kMasterCardX = 16;
static const int kMasterCardW = 288;
static const int kLimiterCardX = 316;
static const int kLimiterCardW = 628;
static const int kMasterSliderL = 40;
static const int kMasterSliderW = 240;
static const int kMasterSliderY = 678;
static const int kLimiterLabelX = 340;
static const int kCeilingSliderL = 440;
static const int kCeilingSliderR = 820;
static const int kCeilingSliderW = 380;
static const int kReleaseSliderL = 528;
static const int kReleaseSliderR = 800;
static const int kReleaseSliderW = 272;
static const int kMasterMeterX = 64;
static const int kMasterMeterW = 216;
static const float kMeterFloor = -60.0f;

static const UINT_PTR kTimerLevels = 1;
static const UINT_PTR kTimerRefresh = 2;
static const double kReleaseKnobMin = 10.0;
static const double kLookaheads[3] = { 1.5, 3.0, 6.0 };

enum Control {
    kNone, kFader, kPan, kMute, kSolo, kMaster, kScroll, kProfile, kSave, kIgnore, kClose,
    kLimSwitch, kCeiling, kLook, kAuto, kRelease
};

struct Hit {
    Control control = kNone;
    int index = -1;
    bool operator==(const Hit& o) const { return control == o.control && index == o.index; }
};

struct MixerWindow {
    HWND hwnd = nullptr;
    bool embedded = false;
    MixerHost host;
    Theme theme;
    float scale = 1.0f;
    HFONT font = nullptr;
    HFONT small_font = nullptr;
    HFONT title_font = nullptr;
    HFONT section_font = nullptr;
    HFONT value_font = nullptr;
    HFONT button_font = nullptr;
    HFONT icon_font = nullptr;
    std::map<std::wstring, HICON> icons;
    std::map<std::wstring, int> colors;
    int scroll = 0;
    Hit hover, drag;
    std::wstring drag_key; // the dragged app may change position
    int drag_y = 0;
    int drag_x = 0;
    double drag_value = 0.0;
    float out_l = 0.0f, out_r = 0.0f, reduction = 0.0f;
    float num_out_l = 0.0f, num_out_r = 0.0f;
    std::wstring out_db_text = L"-inf";
    int level_text_div = 0;
    bool limiter_dirty = false;
    bool stale = true;
    HBITMAP background = nullptr;
    SIZE background_size = {};
    HDC mem_dc = nullptr; // cached paint surface (was created per paint)
    HBITMAP mem_bmp = nullptr;
    SIZE mem_size = {};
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

static int client_px(float v) { return (int)std::lround(v * g_win.scale); }
// The authored canvas is scaled down uniformly, so center it in the client
// instead of anchoring it top-left (which left a wide empty strip at right).
// Embedded in the main window the canvas matches its 960x824 client at 1:1.
static float layout_scale()
{
    return g_win.scale * (g_win.embedded ? 1.0f : kLayoutScale);
}
// Embedded children fill the 960x824 main client, so center against that
// size instead of the standalone 880x756 client.
static float layout_off_x()
{
    const float client_w = g_win.embedded ? 960.0f : (float)kWinW;
    const float ls = g_win.embedded ? 1.0f : kLayoutScale;
    return (client_w - kCanvasW * ls) * 0.5f * g_win.scale;
}
static float layout_off_y()
{
    const float client_h = g_win.embedded ? 824.0f : (float)kWinH;
    const float ls = g_win.embedded ? 1.0f : kLayoutScale;
    return (client_h - kCanvasH * ls) * 0.5f * g_win.scale;
}
static int px(float v) { return (int)std::lround(v * layout_scale() + layout_off_x()); }
static int py(float v) { return (int)std::lround(v * layout_scale() + layout_off_y()); }
static int spx(float v) { return (int)std::lround(v * layout_scale()); }
static int logical_x(int v) { return (int)std::lround((v - layout_off_x()) / layout_scale()); }
static int logical_y(int v) { return (int)std::lround((v - layout_off_y()) / layout_scale()); }

static Gdiplus::Color color(COLORREF c)
{
    return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void setup(Gdiplus::Graphics& g)
{
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const float s = layout_scale();
    Gdiplus::Matrix m(s, 0.0f, 0.0f, s, layout_off_x(), layout_off_y());
    g.SetTransform(&m);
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
    RECT rc = { px((float)x), py((float)y), px((float)(x + w)), py((float)(y + h)) };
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
    // Same -inf threshold as the main window dBFS readout.
    return linear < 0.00001 ? L"-inf" : fmt(L"%.1f", 20.0 * std::log10(linear));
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
                   COLORREF on_color, bool hot, bool enabled = true)
{
    const Theme& t = g_win.theme;
    const COLORREF fill = on ? on_color : hot ? t.control_hover : t.control;
    const COLORREF edge = on ? shade_border(on_color) : t.control_border;
    box(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 4, fill, &edge);
    text(dc, label, x, y, w, h, DT_CENTER, g_win.button_font,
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

static HICON icon_from_sys_image_list(int index, bool large)
{
#ifndef SHIL_JUMBO
#define SHIL_JUMBO 4
#endif
    const int sizes[2] = { large ? SHIL_JUMBO : SHIL_LARGE,
                           large ? SHIL_EXTRALARGE : SHIL_LARGE };
    for (int attempt = 0; attempt < 2; ++attempt) {
        IImageList* list = nullptr;
        if (FAILED(SHGetImageList(sizes[attempt], IID_IImageList,
                                  reinterpret_cast<void**>(&list))) ||
            !list)
            continue;
        HICON icon = nullptr;
        if (SUCCEEDED(list->GetIcon(index, ILD_TRANSPARENT, &icon)) && icon) {
            list->Release();
            return icon;
        }
        list->Release();
    }
    return nullptr;
}

static HICON track_icon(const MixerTrack& track)
{
    std::map<std::wstring, HICON>::iterator it = g_win.icons.find(track.key);
    if (it != g_win.icons.end())
        return it->second;
    HICON icon = nullptr;
    SHFILEINFOW info = {};
    if (!track.exe.empty() &&
        SHGetFileInfoW(track.exe.c_str(), 0, &info, sizeof(info), SHGFI_SYSICONINDEX))
        icon = icon_from_sys_image_list(info.iIcon, true);
    if (!icon && !track.exe.empty() &&
        SHGetFileInfoW(track.exe.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON))
        icon = info.hIcon;
    if (!icon) {
        SHSTOCKICONINFO si = {};
        si.cbSize = sizeof(si);
        if (SUCCEEDED(SHGetStockIconInfo(SIID_DESKTOPPC, SHGSI_SYSICONINDEX, &si)))
            icon = icon_from_sys_image_list(si.iSysImageIndex, true);
        if (!icon &&
            SUCCEEDED(SHGetStockIconInfo(SIID_DESKTOPPC, SHGSI_ICON | SHGSI_LARGEICON, &si)))
            icon = si.hIcon;
    }
    if (!icon)
        icon = CopyIcon(LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION));
    g_win.icons[track.key] = icon;
    return icon;
}

struct IconCacheEntry {
    Gdiplus::Bitmap* bitmap = nullptr; // owns pixels below
    std::vector<BYTE> pixels;
    bool no_alpha = false;
    bool tried = false;
};
static std::map<HICON, IconCacheEntry> g_icon_cache;

static void erase_icon_cache_entry(HICON icon)
{
    std::map<HICON, IconCacheEntry>::iterator it = g_icon_cache.find(icon);
    if (it == g_icon_cache.end())
        return;
    delete it->second.bitmap;
    g_icon_cache.erase(it);
}

static void clear_icon_cache()
{
    for (std::pair<const HICON, IconCacheEntry>& kv : g_icon_cache)
        delete kv.second.bitmap;
    g_icon_cache.clear();
}

// Drop cached HICONs (and their decoded bitmaps) for apps that are gone, so
// the 1 s refresh does not accumulate one entry per app ever seen. Colors
// are intentionally not pruned here: their index is the palette slot, and
// reusing a freed slot would recolor a surviving app.
static void prune_stale_icons()
{
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    for (std::map<std::wstring, HICON>::iterator it = g_win.icons.begin(); it != g_win.icons.end();) {
        bool present = false;
        for (const MixerTrack& track : tracks) {
            if (track.key == it->first) {
                present = true;
                break;
            }
        }
        if (present) {
            ++it;
            continue;
        }
        erase_icon_cache_entry(it->second);
        if (it->second)
            DestroyIcon(it->second);
        it = g_win.icons.erase(it);
    }
}

static void draw_hq_icon(HDC dc, HICON icon, float x, float y, float size)
{
    if (!icon)
        return;
    // Cache decoded pixels per HICON: background repaints (hover/drag/1 s
    // refresh) previously re-ran GetIconInfo+GetDIBits+alpha scan+Bitmap
    // construction for every visible row on every repaint.
    auto cached_it = g_icon_cache.find(icon);
    if (cached_it != g_icon_cache.end() && cached_it->second.tried) {
        if (cached_it->second.no_alpha) {
            DrawIconEx(dc, px(x), py(y), icon, spx(size), spx(size), 0, nullptr, DI_NORMAL);
            return;
        }
        if (cached_it->second.bitmap) {
            Gdiplus::Graphics g(dc);
            setup(g);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            g.DrawImage(cached_it->second.bitmap, x, y, size, size);
            return;
        }
    }
    ICONINFO ii = {};
    if (!GetIconInfo(icon, &ii) || !ii.hbmColor) {
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return;
    }
    BITMAP bm = {};
    GetObjectW(ii.hbmColor, sizeof(bm), &bm);
    const int w = bm.bmWidth, h = bm.bmHeight;
    if (w <= 0 || h <= 0) {
        DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return;
    }
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    std::vector<BYTE> pixels((size_t)w * (size_t)h * 4);
    HDC screen = GetDC(nullptr);
    const int lines = GetDIBits(screen, ii.hbmColor, 0, (UINT)h, pixels.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);
    DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    if (lines == 0)
        return;

    bool has_alpha = false;
    for (size_t i = 3; i < pixels.size(); i += 4) {
        if (pixels[i] != 0) { has_alpha = true; break; }
    }
    if (!has_alpha) {
        IconCacheEntry entry;
        entry.tried = true;
        entry.no_alpha = true;
        g_icon_cache.emplace(icon, std::move(entry));
        DrawIconEx(dc, px(x), py(y), icon, spx(size), spx(size), 0, nullptr, DI_NORMAL);
        return;
    }

    IconCacheEntry entry;
    entry.tried = true;
    entry.pixels = std::move(pixels);
    entry.bitmap = new Gdiplus::Bitmap(w, h, w * 4, PixelFormat32bppARGB, entry.pixels.data());
    if (entry.bitmap->GetLastStatus() != Gdiplus::Ok) {
        delete entry.bitmap;
        g_icon_cache.emplace(icon, std::move(entry));
        return;
    }
    Gdiplus::Bitmap* bmp = entry.bitmap;
    g_icon_cache.emplace(icon, std::move(entry));
    Gdiplus::Graphics g(dc);
    setup(g);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    g.DrawImage(bmp, x, y, size, size);
}

// Horizontal slider matching the main window's top sliders.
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
    const RECT rc = { px(l), py(t), px(r), py(b) };
    if (rc.bottom <= rc.top || rc.right <= rc.left)
        return;
    SetDCBrushColor(dc, c);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}

static float db_fraction(float level)
{
    const float db = level > 0.0f ? 20.0f * std::log10(level) : kMeterFloor;
    return std::max(0.0f, std::min(1.0f, (db - kMeterFloor) / -kMeterFloor));
}

static void meter_bar_h(HDC dc, int x, int y, int width, float level)
{
    const Theme& t = g_win.theme;
    const int h = 8;
    box(dc, (float)x, (float)y, (float)(x + width), (float)(y + h), 3, t.track);
    const float k = db_fraction(level);
    if (k <= 0.0f)
        return;
    const float green_end = width * 0.9f;   // -6 dB
    const float yellow_end = width * 0.983333f; // -1 dB
    const float end = width * k;
    const float g_end = std::min(end, green_end);
    if (g_end > 0.5f)
        box(dc, (float)x, (float)y, (float)x + g_end, (float)(y + h), 3, t.green);
    if (end > green_end) {
        const float y_end = std::min(end, yellow_end);
        box(dc, (float)x + green_end, (float)y, (float)x + y_end, (float)(y + h), 0, t.yellow);
        if (end > yellow_end)
            box(dc, (float)x + yellow_end, (float)y, (float)x + end, (float)(y + h), 0, t.red);
    }
}

static void draw_app_row(HDC dc, int slot, int index)
{
    const Theme& t = g_win.theme;
    const MixerTrack& track = sessions().tracks()[index];
    const int y = kRowsY + slot * kRowPitch;
    box(dc, (float)kRowsX, (float)y, (float)(kRowsX + kRowW), (float)(y + kRowH), 8,
        t.bg, &t.card_border);
    draw_hq_icon(dc, track_icon(track), (float)(kRowsX + 14), (float)(y + 21), 24.0f);
    text(dc, track.name, kRowsX + 46, y + 8, 126, 20, DT_LEFT, g_win.section_font, t.text);
    button(dc, kRowsX + 46, y + 34, 40, 24, L"M", track.muted, t.accent, is_over(kMute, index));
    button(dc, kRowsX + 90, y + 34, 40, 24, L"S", track.soloed, t.accent, is_over(kSolo, index));
    box(dc, (float)(kRowsX + 184), (float)(y + 12), (float)(kRowsX + 185), (float)(y + 54),
        0, t.card_border);

    const COLORREF activity = track.audible ? track_color(track.key) : t.track;
    text(dc, L"Volume", kSliderLabelX, y + 9, 60, 24, DT_LEFT, g_win.font, t.text);
    hslider(dc, kSliderL, y + 21, kSliderW, volume_to_fader(track.volume),
            is_over(kFader, index), true, track.audible);
    text(dc, std::to_wstring((int)std::lround(track.volume * 100.0f)) + L"%",
         kValueX, y + 9, kValueW, 24, DT_RIGHT, g_win.font, t.text);
    text(dc, L"Pan", kSliderLabelX, y + 36, 60, 24, DT_LEFT, g_win.font,
         track.can_pan ? t.text : t.text2);
    hslider(dc, kSliderL, y + 48, kSliderW, track.can_pan ? (track.pan + 1.0) / 2.0 : 0.5,
            is_over(kPan, index), track.can_pan, true);
    (void)activity;
    text(dc, track.can_pan ? pan_text(track.pan) : L"-", kValueX, y + 36, kValueW, 24,
         DT_RIGHT, g_win.font, t.text);
}

static double release_position(double ms)
{
    return std::log(std::max(ms, kReleaseKnobMin) / kReleaseKnobMin) /
           std::log(kLimiterReleaseMax / kReleaseKnobMin);
}

static int max_scroll()
{
    return std::max(0, (int)sessions().tracks().size() - kVisible);
}

static const std::string* mixer_profile()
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

static bool mixer_unsaved()
{
    return g_win.host.unsaved && g_win.host.unsaved();
}

static void mark_mixer_unsaved()
{
    if (g_win.host.mark_unsaved)
        g_win.host.mark_unsaved();
}

// With no unsaved edits the Save/Ignore icons are hidden, so stretch the
// preset selector to sit next to Close instead of floating mid-header.
static int mixer_profile_r()
{
    return mixer_unsaved() ? kProfileR : (kCloseL - 8);
}

static void draw_mixer_profile_button(HDC dc)
{
    const Theme& t = g_win.theme;
    const bool hover = is_over(kProfile, 0);
    const int pr = mixer_profile_r();
    box(dc, (float)kProfileL, (float)kProfileT, (float)pr, (float)kProfileB, 4,
        hover ? t.control_hover : t.control, &t.control_border);
    std::string label;
    if (const std::string* p = mixer_profile())
        label = *p;
    if (mixer_unsaved())
        label += " *";
    text(dc, wide_from_utf8(label), kProfileL + 10, kProfileT,
         pr - kProfileL - 34, kProfileB - kProfileT, DT_LEFT, g_win.font, t.text);
    text(dc, L"\uE70D", pr - 28, kProfileT, 20, kProfileB - kProfileT, DT_CENTER,
         g_win.icon_font, t.text2);
}

static void draw_mixer_save_button(HDC dc)
{
    if (!mixer_unsaved())
        return;
    const Theme& t = g_win.theme;
    const bool hover = is_over(kSave, 0);
    const COLORREF base = t.accent;
    const COLORREF fill = hover ? shade_color(base, 1.10f) : base;
    const COLORREF icon = ink_on(fill);
    box(dc, (float)kSaveL, (float)kSaveT, (float)kSaveR, (float)kSaveB, 4, fill, &base);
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

static void draw_mixer_ignore_button(HDC dc)
{
    if (!mixer_unsaved())
        return;
    const Theme& t = g_win.theme;
    const bool hover = is_over(kIgnore, 0);
    const COLORREF fill = hover ? t.control_hover : t.control;
    box(dc, (float)kIgnoreL, (float)kIgnoreT, (float)kIgnoreR, (float)kIgnoreB, 4, fill,
        &t.control_border);
    const COLORREF icon = t.text;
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
    text(dc, L"Mixer", kHeaderX + 16, kHeaderY + 4, 200, 34, DT_LEFT, g_win.title_font, t.text);
    text(dc, L"Per-app volume and pan on the default output.",
         kHeaderX + 16, kHeaderY + 44, kProfileL - (kHeaderX + 16) - 12, 16, DT_LEFT,
         g_win.small_font, t.text2);
    draw_mixer_profile_button(dc);
    draw_mixer_save_button(dc);
    draw_mixer_ignore_button(dc);
    button(dc, kCloseL, kCloseT, kCloseR - kCloseL, kCloseB - kCloseT, L"Close", false, t.accent,
           is_over(kClose, 0));

    // Applications list card.
    box(dc, (float)kAppsX, (float)kAppsY, (float)(kAppsX + kAppsW),
        (float)(kAppsY + kAppsH), 8, t.card, &t.card_border);
    box(dc, (float)(kAppsX + 12), (float)(kAppsY + 14), (float)(kAppsX + 16),
        (float)(kAppsY + 28), 2, t.accent);
    text(dc, L"Applications", kAppsX + 24, kAppsY + 8, 200, 24, DT_LEFT, g_win.section_font,
         t.text);
    text(dc, L"Ctrl+click S to solo several apps.  Double-click a control to reset it.",
         kAppsX + 280, kAppsY + 8, kAppsW - 296, 24, DT_RIGHT, g_win.small_font, t.text2);

    const int count = (int)sessions().tracks().size();
    g_win.scroll = std::max(0, std::min(g_win.scroll, max_scroll()));
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++)
        draw_app_row(dc, slot, g_win.scroll + slot);
    if (count == 0)
        text(dc, L"No app is using the default output. Play something to see it here.",
             kAppsX, kAppsY + 40, kAppsW, kAppsH - 52, DT_CENTER, g_win.font, t.text2);
    if (max_scroll() > 0) {
        const float x = (float)kScrollX, w = (float)kScrollW;
        const float top = (float)kScrollTop, h = (float)kScrollH;
        const float thumb = std::max(28.0f, h * kVisible / (float)count);
        const float y = top + (h - thumb) * g_win.scroll / max_scroll();
        box(dc, x, top, x + w, top + h, w * 0.5f, t.track);
        box(dc, x, y, x + w, y + thumb, w * 0.5f, t.text2);
    }

    // Master output card.
    box(dc, (float)kMasterCardX, (float)kBottomY,
        (float)(kMasterCardX + kMasterCardW), (float)(kBottomY + kBottomH), 8,
        t.card, &t.card_border);
    box(dc, (float)(kMasterCardX + 12), (float)(kBottomY + 16),
        (float)(kMasterCardX + 16), (float)(kBottomY + 30), 2, t.accent);
    text(dc, L"Output", kMasterCardX + 24, kBottomY + 10, 180, 24, DT_LEFT,
         g_win.section_font, t.text);
    text(dc, L"Windows volume", kMasterCardX + 24, kBottomY + 86, 160, 22, DT_LEFT,
         g_win.font, t.text);
    text(dc, L"Output meters", kMasterCardX + 24, kBottomY + 150, 160, 20, DT_LEFT,
         g_win.small_font, t.text2);
    text(dc, L"L", kMasterCardX + 24, kBottomY + 176, 20, 18, DT_LEFT, g_win.small_font,
         t.text2);
    text(dc, L"R", kMasterCardX + 24, kBottomY + 198, 20, 18, DT_LEFT, g_win.small_font,
         t.text2);

    // Limiter card.
    box(dc, (float)kLimiterCardX, (float)kBottomY,
        (float)(kLimiterCardX + kLimiterCardW), (float)(kBottomY + kBottomH), 8,
        t.card, &t.card_border);
    const bool on = g_limiter.enabled;
    box(dc, (float)(kLimiterCardX + 12), (float)(kBottomY + 16),
        (float)(kLimiterCardX + 16), (float)(kBottomY + 30), 2, on ? t.accent : t.track);
    text(dc, L"Limiter", kLimiterCardX + 24, kBottomY + 10, 200, 24, DT_LEFT,
         g_win.section_font, t.text);
    button(dc, 864, kBottomY + 8, 56, 28, on ? L"On" : L"Off", on, t.accent,
           is_over(kLimSwitch, 0));

    // Each limiter row shares one vertical center so labels, controls and values line up.
    const int kCeilingCy = kBottomY + 64;
    text(dc, L"Ceiling", kLimiterLabelX, kCeilingCy - 12, 90, 24, DT_LEFT, g_win.font, t.text);
    hslider(dc, kCeilingSliderL, kCeilingCy, kCeilingSliderW,
            (g_limiter.ceiling_db - kLimiterCeilingMin) / (kLimiterCeilingMax - kLimiterCeilingMin),
            is_over(kCeiling, 0), on, true);
    text(dc, fmt(L"%.1f dB", g_limiter.ceiling_db), 840, kCeilingCy - 12, 80, 24, DT_RIGHT,
         g_win.font, on ? t.text : t.text2);

    const int kLookCy = kBottomY + 104;
    text(dc, L"Lookahead", kLimiterLabelX, kLookCy - 12, 90, 24, DT_LEFT, g_win.font, t.text);
    static const wchar_t* labels[3] = { L"1.5", L"3", L"6" };
    for (int i = 0; i < 3; i++)
        button(dc, 440 + i * 49, kLookCy - 13, 44, 26, labels[i],
               std::fabs(g_limiter.lookahead_ms - kLookaheads[i]) < 0.01 && on, t.accent,
               is_over(kLook, i), on);
    text(dc, L"ms", 590, kLookCy - 12, 32, 24, DT_LEFT, g_win.small_font, t.text2);

    const int kReleaseCy = kBottomY + 146;
    const bool automatic = g_limiter.release_ms <= 0.0;
    text(dc, L"Release", kLimiterLabelX, kReleaseCy - 12, 90, 24, DT_LEFT, g_win.font, t.text);
    button(dc, 440, kReleaseCy - 13, 72, 26, L"Auto", automatic && on, t.accent,
           is_over(kAuto, 0), on);
    hslider(dc, kReleaseSliderL, kReleaseCy, kReleaseSliderW,
            automatic ? 0.0 : release_position(g_limiter.release_ms),
            is_over(kRelease, 0), on && !automatic, true);
    text(dc, automatic ? L"automatic" : fmt(L"%.0f ms", g_limiter.release_ms), 824,
         kReleaseCy - 13, 96, 26, DT_RIGHT, g_win.font, on ? t.text : t.text2);

    const int kGainCy = kBottomY + 188;
    text(dc, L"Gain reduction", kLimiterLabelX, kGainCy - 12, 120, 22, DT_LEFT,
         g_win.small_font, t.text2);
    box(dc, 570.0f, (float)(kGainCy - 4), 820.0f, (float)(kGainCy + 4), 3, t.track);
    text(dc, on ? fmt(L"Adds %g ms of delay", g_limiter.lookahead_ms) : L"No delay while off",
         kLimiterLabelX, kBottomY + 214, 280, 20, DT_LEFT, g_win.small_font, t.text2);
    text(dc, on ? L"Auto clip is paused" : L"", 600, kBottomY + 214, 220, 20, DT_RIGHT,
         g_win.small_font, t.text2);
}

static float shown_reduction() { return g_limiter.enabled ? g_win.reduction : 0.0f; }

static void paint_levels(HDC dc)
{
    const Theme& t = g_win.theme;
    text(dc, g_win.out_db_text, kMasterCardX + 24, kBottomY + 36,
         220, 40, DT_LEFT, g_win.title_font, t.text);
    float volume = 0.0f;
    {
        // Cache the COM master-volume read (250 ms TTL): paint_levels runs
        // on every level tick and this was a COM call per paint.
        static float cached_volume = 0.0f;
        static ULONGLONG cached_tick = 0;
        static bool cached_ok = false;
        const ULONGLONG now = GetTickCount64();
        if (!cached_ok || now - cached_tick >= 250) {
            float fresh = 0.0f;
            if (sessions().master_volume(&fresh)) {
                cached_volume = fresh;
                cached_ok = true;
                cached_tick = now;
            }
        }
        if (cached_ok)
            volume = cached_volume;
    }
    if (volume > 0.0f || sessions().master_volume(&volume)) {
        text(dc, std::to_wstring((int)std::lround(volume * 100.0f)) + L"%",
             kMasterCardX + 160, kBottomY + 86, 80, 22, DT_RIGHT, g_win.font, t.text);
        hslider(dc, kMasterSliderL, kMasterSliderY, kMasterSliderW, volume_to_fader(volume),
                is_over(kMaster, 0), true, true);
    }
    meter_bar_h(dc, kMasterMeterX, kBottomY + 178, kMasterMeterW, g_win.out_l);
    meter_bar_h(dc, kMasterMeterX, kBottomY + 200, kMasterMeterW, g_win.out_r);

    const float reduction = shown_reduction();
    const int gain_cy = kBottomY + 188;
    text(dc, reduction < 0.05f ? L"0.0 dB" : fmt(L"-%.1f dB", reduction), 470,
         gain_cy - 14, 90, 28, DT_LEFT, g_win.value_font,
         g_limiter.enabled ? t.text : t.text2);
    const float k = std::min(1.0f, reduction / 20.0f);
    if (k > 0.005f)
        fill(dc, 570.0f + (1.0f - k) * 250.0f, (float)(gain_cy - 4), 820.0f,
             (float)(gain_cy + 4), t.yellow);
}

// True when the meters would look different from the last frame.
static bool levels_changed()
{
    std::vector<int> now;
    now.push_back((int)std::lround(db_fraction(g_win.out_l) * 1000.0f));
    now.push_back((int)std::lround(db_fraction(g_win.out_r) * 1000.0f));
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

static void paint(HDC hdc, const RECT& client, const RECT* clip = nullptr)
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
    if (!g_win.mem_dc || g_win.mem_size.cx != w || g_win.mem_size.cy != h) {
        if (g_win.mem_dc) {
            DeleteDC(g_win.mem_dc);
            g_win.mem_dc = nullptr;
        }
        if (g_win.mem_bmp) {
            DeleteObject(g_win.mem_bmp);
            g_win.mem_bmp = nullptr;
        }
        g_win.mem_dc = CreateCompatibleDC(hdc);
        g_win.mem_bmp = CreateCompatibleBitmap(hdc, w, h);
        SelectObject(g_win.mem_dc, g_win.mem_bmp);
        g_win.mem_size = { w, h };
    }
    HDC back = CreateCompatibleDC(hdc);
    HDC mem = g_win.mem_dc;
    HGDIOBJ old_back = SelectObject(back, g_win.background);
    if (g_win.stale) {
        paint_background(back, client);
        g_win.stale = false;
    }
    BitBlt(mem, 0, 0, w, h, back, 0, 0, SRCCOPY);
    const int saved_dc = clip ? SaveDC(mem) : 0;
    if (clip)
        IntersectClipRect(mem, clip->left, clip->top, clip->right, clip->bottom);
    paint_levels(mem);
    if (saved_dc)
        RestoreDC(mem, saved_dc);
    if (clip)
        BitBlt(hdc, clip->left, clip->top, clip->right - clip->left, clip->bottom - clip->top,
               mem, clip->left, clip->top, SRCCOPY);
    else
        BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(back, old_back);
    DeleteDC(back);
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
    if (inside(x, y, kProfileL, kProfileT, mixer_profile_r() - kProfileL, kProfileB - kProfileT)) {
        h.control = kProfile;
        h.index = 0;
        return h;
    }
    if (mixer_unsaved() &&
        inside(x, y, kIgnoreL, kIgnoreT, kIgnoreR - kIgnoreL, kIgnoreB - kIgnoreT)) {
        h.control = kIgnore;
        h.index = 0;
        return h;
    }
    if (mixer_unsaved() &&
        inside(x, y, kSaveL, kSaveT, kSaveR - kSaveL, kSaveB - kSaveT)) {
        h.control = kSave;
        h.index = 0;
        return h;
    }
    const int count = (int)sessions().tracks().size();
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++) {
        const int y0 = kRowsY + slot * kRowPitch;
        if (!inside(x, y, kRowsX, y0, kRowW, kRowH))
            continue;
        h.index = g_win.scroll + slot;
        if (inside(x, y, kRowsX + 46, y0 + 34, 40, 24))
            h.control = kMute;
        else if (inside(x, y, kRowsX + 90, y0 + 34, 40, 24))
            h.control = kSolo;
        else if (inside(x, y, kSliderL - 12, y0 + 4, kSliderW + 24, 30))
            h.control = kFader;
        else if (inside(x, y, kSliderL - 12, y0 + 33, kSliderW + 24, 30))
            h.control = kPan;
        return h;
    }
    if (max_scroll() > 0 &&
        inside(x, y, kScrollX - 4, kScrollTop, kScrollW + 8, kScrollH)) {
        h.control = kScroll;
        h.index = 0;
        return h;
    }
    if (inside(x, y, kMasterSliderL - 12, kMasterSliderY - 14, kMasterSliderW + 24, 28)) {
        h.control = kMaster;
        h.index = 0;
        return h;
    }
    const bool on = g_limiter.enabled;
    if (inside(x, y, 864, kBottomY + 8, 56, 28)) {
        h.control = kLimSwitch;
        h.index = 0;
        return h;
    }
    if (on && inside(x, y, kCeilingSliderL - 12, kBottomY + 48, kCeilingSliderW + 24, 30)) {
        h.control = kCeiling;
        h.index = 0;
        return h;
    }
    if (on && inside(x, y, 440, kBottomY + 86, 44 * 3 + 10, 34)) {
        h.control = kLook;
        h.index = std::min(2, std::max(0, (x - 440) / 49));
        return h;
    }
    if (on && inside(x, y, 440, kBottomY + 128, 72, 34)) {
        h.control = kAuto;
        h.index = 0;
        return h;
    }
    if (on && g_limiter.release_ms > 0.0 &&
        inside(x, y, kReleaseSliderL - 12, kBottomY + 130, kReleaseSliderW + 24, 30)) {
        h.control = kRelease;
        h.index = 0;
        return h;
    }
    return h;
}

static float slider_pos(int x, int left, int width)
{
    return std::max(0.0f, std::min(1.0f, (float)(x - left) / (float)width));
}

static void scroll_to(int y)
{
    const int range = max_scroll();
    if (range <= 0)
        return;
    const int count = (int)sessions().tracks().size();
    const int thumb = (int)std::lround(
        std::min((float)kScrollH, std::max(28.0f, kScrollH * kVisible / (float)count)));
    const int travel = kScrollH - thumb;
    if (travel <= 0) {
        g_win.scroll = 0;
        return;
    }
    int pos = y - kScrollTop - thumb / 2;
    pos = std::max(0, std::min(pos, travel));
    g_win.scroll = (int)std::lround((double)pos * range / travel);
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
    (void)fine;
    switch (g_win.drag.control) {
    case kFader: {
        const int i = dragged_index();
        if (i >= 0) {
            sessions().set_volume((size_t)i, fader_to_volume(slider_pos(x, kSliderL, kSliderW)));
            mark_mixer_unsaved();
        }
        break;
    }
    case kPan: {
        const int i = dragged_index();
        if (i < 0)
            break;
        double pan = slider_pos(x, kSliderL, kSliderW) * 2.0 - 1.0;
        if (std::fabs(pan) < 0.03)
            pan = 0.0;
        sessions().set_pan((size_t)i, (float)pan);
        mark_mixer_unsaved();
        break;
    }
    case kMaster:
        sessions().set_master_volume(fader_to_volume(slider_pos(x, kMasterSliderL,
                                                                 kMasterSliderW)));
        mark_mixer_unsaved();
        break;
    case kScroll:
        scroll_to(y);
        break;
    case kCeiling: {
        const double t = slider_pos(x, kCeilingSliderL, kCeilingSliderW);
        double v = kLimiterCeilingMin + t * (kLimiterCeilingMax - kLimiterCeilingMin);
        set_ceiling(std::round(v * 10.0) / 10.0);
        break;
    }
    case kRelease: {
        const double t = slider_pos(x, kReleaseSliderL, kReleaseSliderW);
        g_limiter.release_ms = std::round(kReleaseKnobMin *
            std::pow(kLimiterReleaseMax / kReleaseKnobMin, t));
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
    case kClose:
        DestroyWindow(g_win.hwnd);
        return;
    case kProfile:
        if (g_win.host.open_presets)
            g_win.host.open_presets(g_win.hwnd);
        if (!g_win.embedded)
            redraw(); // Embedded: Presets covers us; repainting underneath only flashes.
        return;
    case kSave:
        if (g_win.host.save_prompt)
            g_win.host.save_prompt(g_win.hwnd);
        redraw();
        return;
    case kIgnore:
        g_win.limiter_dirty = false;
        if (g_win.host.reload_profile)
            g_win.host.reload_profile(g_win.hwnd);
        load_limiter();
        redraw();
        return;
    case kMute:
        sessions().toggle_mute((size_t)h.index);
        mark_mixer_unsaved();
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
        SetCapture(g_win.hwnd);
        if (h.control == kFader || h.control == kPan || h.control == kMaster ||
            h.control == kScroll || h.control == kCeiling || h.control == kRelease)
            drag_move(x, y, false);
        break;
    }
    redraw();
}

static void double_click(int x, int y, bool ctrl)
{
    const Hit h = hit_test(x, y);
    if (h.control == kFader) {
        sessions().set_volume((size_t)h.index, 1.0f);
        mark_mixer_unsaved();
    } else if (h.control == kPan) {
        sessions().set_pan((size_t)h.index, 0.0f);
        mark_mixer_unsaved();
    } else if (h.control == kCeiling) {
        g_limiter.ceiling_db = MixerLimiter().ceiling_db;
        save_limiter();
    } else if (h.control == kMaster) {
        sessions().set_master_volume(1.0f);
        mark_mixer_unsaved();
    } else {
        press(x, y, ctrl);
        return;
    }
    redraw();
}

static void wheel(int x, int y, int steps, bool shift)
{
    const Hit h = hit_test(x, y);
    const std::vector<MixerTrack>& tracks = sessions().tracks();
    if (h.control == kFader && !shift) {
        const float now = std::round(tracks[h.index].volume * 100.0f) / 100.0f;
        sessions().set_volume((size_t)h.index, now + steps * 0.05f);
        mark_mixer_unsaved();
    } else if (h.control == kPan && !shift) {
        sessions().set_pan((size_t)h.index,
                           std::round((tracks[h.index].pan + steps * 0.1f) * 50) / 50);
        mark_mixer_unsaved();
    } else if (h.control == kCeiling) {
        set_ceiling(g_limiter.ceiling_db + steps * 0.5);
    } else if (h.control == kMaster) {
        float volume = 0.0f;
        if (sessions().master_volume(&volume)) {
            sessions().set_master_volume(std::round(volume * 100.0f) / 100.0f + steps * 0.05f);
            mark_mixer_unsaved();
        }
    } else {
        g_win.scroll -= steps;
    }
    redraw();
}

// ---- Window -----------------------------------------------------------------

static HFONT make_font(int size, int weight, const wchar_t* face, const wchar_t* fallback)
{
    // Fonts keep the same physical size as the rest of the app; only the layout canvas is scaled.
    HFONT font = CreateFontW(-client_px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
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
        font = CreateFontW(-client_px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, fallback);
    }
    return font;
}

static void delete_fonts()
{
    for (HFONT* f : { &g_win.font, &g_win.small_font, &g_win.title_font,
                      &g_win.section_font, &g_win.value_font, &g_win.button_font,
                      &g_win.icon_font }) {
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
    g_win.font = make_font(14, FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.small_font = make_font(11, FW_NORMAL, L"Segoe UI Variable Small", L"Segoe UI");
    g_win.title_font = make_font(26, FW_SEMIBOLD, L"Segoe UI Variable Display", L"Segoe UI");
    g_win.section_font = make_font(14, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.value_font = make_font(19, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.button_font = make_font(13, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.icon_font = make_font(12, FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
}

static void read_output_levels()
{
    const LightEqMeterShared* m = g_win.host.meter ? g_win.host.meter() : nullptr;
    float l = 0.0f, r = 0.0f, reduction = 0.0f;
    bool active = false;
    if (m && m->active && (DWORD)(GetTickCount() - (DWORD)m->update_tick) < 250) {
        l = leqm_bits_to_float(m->peak_l_bits);
        r = leqm_bits_to_float(m->peak_r_bits);
        reduction = -leqm_bits_to_float(m->limiter_gr_bits);
        active = true;
    }
    // Same smoothing and 4-tick text cadence as the main window dBFS readout.
    if (active) {
        g_win.out_l += (l - g_win.out_l) * 0.5f;
        g_win.out_r += (r - g_win.out_r) * 0.5f;
    } else {
        g_win.out_l *= 0.965f;
        g_win.out_r *= 0.965f;
    }
    if (g_win.out_l < 0.0005f) g_win.out_l = 0.0f;
    if (g_win.out_r < 0.0005f) g_win.out_r = 0.0f;
    g_win.reduction = std::max(reduction, g_win.reduction * 0.86f);
    if (++g_win.level_text_div >= 4) {
        g_win.level_text_div = 0;
        g_win.num_out_l = g_win.out_l;
        g_win.num_out_r = g_win.out_r;
        g_win.out_db_text = db_text(std::max(g_win.num_out_l, g_win.num_out_r));
    }
}

static LRESULT CALLBACK mixer_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const int x = logical_x(GET_X_LPARAM(lp)), y = logical_y(GET_Y_LPARAM(lp));
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        ui_text_set_clip(&ps.rcPaint);
        paint(hdc, client, &ps.rcPaint);
        ui_text_set_clip(nullptr);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerLevels && !IsIconic(hwnd)) {
            // NOTE: no per-session level polling here: level_l/level_r were
            // write-only (computed at 33 ms, never read), so the whole
            // tracks x sessions COM metering loop was dead work.
            read_output_levels();
            if (g_win.limiter_dirty && g_win.drag.control == kNone)
                save_limiter();
            load_limiter();
            if (levels_changed()) {
                // Only the master meter/GR area changes with levels.
                RECT lr{ px((float)kMasterCardX), px((float)(kBottomY + 28)), px(832.0f),
                         px((float)(kBottomY + 224)) };
                InvalidateRect(hwnd, &lr, FALSE);
            }
        } else if (wp == kTimerRefresh) {
            if (g_win.limiter_dirty)
                save_limiter(); // also apply changes during a long drag
            sessions().refresh();
            prune_stale_icons();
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
        wheel(logical_x(pt.x), logical_y(pt.y), delta > 0 ? 1 : -1, (wp & MK_SHIFT) != 0);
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
        RECT frame = { 0, 0, client_px((float)kWinW), client_px((float)kWinH) };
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
        clear_icon_cache();
        for (std::pair<const std::wstring, HICON>& i : g_win.icons)
            if (i.second)
                DestroyIcon(i.second);
        g_win.icons.clear();
        g_win.colors.clear();
        delete_fonts();
        if (g_win.mem_dc) {
            DeleteDC(g_win.mem_dc);
            g_win.mem_dc = nullptr;
        }
        if (g_win.mem_bmp) {
            DeleteObject(g_win.mem_bmp);
            g_win.mem_bmp = nullptr;
        }
        delete_background();
        g_win.shown.clear();
        g_win.hwnd = nullptr;
        g_win.embedded = false;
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
    if (g_win.hwnd)
        return;
    MixerSessions& s = sessions();
    if (s.has_held() || s.has_pending_preset())
        s.refresh();
}

void mixer_capture_preset(PresetMixerState* out)
{
    if (!out)
        return;
    MixerSessions& s = sessions();
    s.refresh();
    s.capture_preset(out);
}

void mixer_apply_preset(const PresetMixerState& state)
{
    sessions().apply_preset_mixer(state);
    if (g_win.hwnd)
        redraw();
}

bool mixer_matches_preset(const PresetMixerState& state)
{
    return sessions().matches_preset(state);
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
        if (g_win.embedded) {
            SetWindowPos(g_win.hwnd, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetFocus(g_win.hwnd);
        } else {
            ShowWindow(g_win.hwnd, IsIconic(g_win.hwnd) ? SW_RESTORE : SW_SHOW);
            SetForegroundWindow(g_win.hwnd);
        }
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
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT frame = { 0, 0, client_px((float)kWinW), client_px((float)kWinH) };
    AdjustWindowRectExForDpi(&frame, style, FALSE, 0, dpi);
    const int w = frame.right - frame.left, h = frame.bottom - frame.top;
    // Center on the main window like Presets/Recordings; fall back to the
    // work area when it is hidden in the tray. Clamp inside the work area.
    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
    int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2;
    RECT wr;
    if (host.owner && IsWindowVisible(host.owner) && GetWindowRect(host.owner, &wr)) {
        x = wr.left + (wr.right - wr.left - w) / 2;
        y = wr.top + (wr.bottom - wr.top - h) / 2;
    }
    x = std::max((int)mi.rcWork.left, std::min(x, (int)mi.rcWork.right - w));
    y = std::max((int)mi.rcWork.top, std::min(y, (int)mi.rcWork.bottom - h));
    const bool embedded = host.embedded_windows && host.owner && IsWindowVisible(host.owner);
    if (embedded) {
        RECT client;
        GetClientRect(host.owner, &client);
        g_win.hwnd = CreateWindowExW(0, L"LightAPOMixer", L"LightAPO - Mixer",
                                     WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, client.right,
                                     client.bottom, host.owner, nullptr, inst, nullptr);
    } else {
        // Not owned by the main window, so it stays available when that one is in the tray.
        g_win.hwnd = CreateWindowExW(0, L"LightAPOMixer", L"LightAPO - Mixer", style,
                                     x, y, w, h, nullptr, nullptr, inst, nullptr);
    }
    if (!g_win.hwnd)
        return;
    g_win.embedded = embedded;
    if (!embedded) {
        SendMessageW(g_win.hwnd, WM_SETICON, ICON_BIG, (LPARAM)host.icon_big);
        SendMessageW(g_win.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)host.icon_small);
        if (host.style_title_bar)
            host.style_title_bar(g_win.hwnd);
    }
    sessions().refresh();
    SetTimer(g_win.hwnd, kTimerLevels, 33, nullptr);
    SetTimer(g_win.hwnd, kTimerRefresh, 1000, nullptr);
    if (embedded)
        SetWindowPos(g_win.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(g_win.hwnd, SW_SHOW);
    if (embedded)
        SetFocus(g_win.hwnd);
    else
        SetForegroundWindow(g_win.hwnd);
}

HWND mixer_window_hwnd()
{
    return g_win.embedded ? g_win.hwnd : nullptr;
}
