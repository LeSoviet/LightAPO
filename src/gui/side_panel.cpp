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
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "config_format.h"
#include "mixer_logic.h"
#include "mixer_sessions.h"
#include "side_panel.h"
#include "ui_text.h"
#include "ui_debug.h"

static const int kSideW = kSidePanelLogicalW;
static const int kSideH = 824;
static const int kCardX = 16;
static const int kCardW = 408;
static const int kCardR = kCardX + kCardW;
static const int kHeaderY = 6;
static const int kHeaderH = 52;
static const int kCloseL = 344;
static const int kCloseT = 18;
static const int kCloseW = 64;
static const int kCloseH = 28;

// Mixer layout. Card positions/sizes are runtime values: layout_side_height()
// grows the Applications list and shifts the lower cards when the window has
// more vertical space (maximized).
static const int kAppsY = 66;
static int kAppsH = 382;
static const int kRowsX = 24;
static const int kRowsY = 104;
static const int kRowW = 384;
static const int kRowH = 76;
static const int kRowPitch = 84;
static int kVisible = 4;
static const int kFaderL = 76;
static const int kFaderW = 240;
static const int kValueX = 320;
static const int kValueW = 76;
static int kOutputY = 458;
static const int kOutputH = 136;
static const int kMasterSliderL = 32;
static const int kMasterSliderW = 360;
static int kMasterSliderY = 520;
static int kLimiterY = 604;
static const int kLimiterH = 208;
static const int kCeilSliderL = 116;
static const int kCeilSliderW = 200;
static int kCeilSliderY = 655;
static const int kReleaseSliderL = 178;
static const int kReleaseSliderW = 140;
static int kReleaseSliderY = 717;

// DSP layout.
static const int kDspCardY = 66;
static int kDspCardH = 360;
static const int kDspBarL = 32;
static const int kDspBarW = 376;
static int kDspBarY = 206;
static const int kDspBarH = 8;
static const int kDspSliderL = 144;
static const int kDspSliderW = 184;
static const int kDspRow0[4] = { 244, 290, 336, 382 };
static int kDspRow[4] = { 244, 290, 336, 382 };

// Recompute the runtime layout for the current client height (physical px).
static void layout_side_height(int client_h);

static const double kReleaseKnobMin = 10.0;
static const double kLookaheads[3] = { 1.5, 3.0, 6.0 };
static const UINT_PTR kTimerLevels = 1;
static const UINT_PTR kTimerVolumes = 2;
static const wchar_t kRegKey[] = L"Software\\LightAPO";
static const wchar_t kRegRelease[] = L"MixerLimiterReleaseMs";

enum Control {
    kNone = 0,
    kClose,
    kFader,
    kPan,
    kMute,
    kSolo,
    kMaster,
    kLogVolume,
    kLimSwitch,
    kCeiling,
    kLook,
    kAuto,
    kRelease,
    kDspOnOff,
    kDspTarget,
    kDspBoost,
    kDspCut,
    kDspResponse
};

struct Hit {
    int control = kNone;
    int index = -1;
    bool operator==(const Hit& o) const { return control == o.control && index == o.index; }
};

struct SidePanelWindow {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    SidePanelKind kind = SIDE_PANEL_NONE;
    SidePanelHost host;
    Theme theme;
    float scale = 1.0f;
    HFONT font = nullptr;
    HFONT small_font = nullptr;
    HFONT title_font = nullptr;
    HFONT section_font = nullptr;
    HFONT value_font = nullptr;
    HFONT button_font = nullptr;
    MixerLimiter limiter;
    bool stale = true;
    HBITMAP background = nullptr;
    SIZE background_size = {};
    std::wstring track_sig;
    bool limiter_dirty = false;
    double manual_release = 0.0;
    bool log_volume = false;
    NormalizerSettings dsp;
    bool dsp_dirty = false;
    ULONGLONG last_save = 0;
    int scroll = 0;
    Hit hover;
    Hit drag;
    float out_l = 0.0f;
    float out_r = 0.0f;
    float reduction = 0.0f;
    double gain_db = 0.0;
    int shown_gain = INT_MIN;
    int refresh_ticks = 0;
    int shown_levels[3] = { INT_MIN, INT_MIN, INT_MIN };
    // Numeric dB copies, refreshed every 4th tick like the main window meter text.
    float num_l = 0.0f;
    float num_r = 0.0f;
    float num_red = 0.0f;
    int text_div = 0;
    std::map<std::wstring, HICON> icons;
    std::map<std::wstring, int> colors;
};

static SidePanelWindow g_win;
static MixerSessions* g_sessions = nullptr;

// Recompute the runtime layout for the current client height (physical px).
static void layout_side_height(int client_h)
{
    const int logical_h = (int)std::lround(client_h / g_win.scale);
    const int extra = std::max(0, logical_h - kSideH);
    kAppsH = 382 + extra;
    kVisible = std::max(4, (kAppsH + 22) / kRowPitch);
    kOutputY = 458 + extra;
    kMasterSliderY = kOutputY + 62;
    kLimiterY = kOutputY + kOutputH + 10;
    kCeilSliderY = kLimiterY + 51;
    kReleaseSliderY = kLimiterY + 113;
    kDspCardH = 360 + extra;
    kDspBarY = 206 + extra;
    for (int i = 0; i < 4; i++)
        kDspRow[i] = kDspRow0[i] + extra;
}

static MixerSessions& sessions()
{
    if (!g_sessions) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_sessions = new MixerSessions();
    }
    return *g_sessions;
}

static std::wstring track_sig()
{
    std::wstring sig;
    for (const MixerTrack& t : sessions().tracks()) {
        sig += t.key;
        sig += L'|';
        sig += t.name;
        sig += L'|';
        sig += std::to_wstring(t.volume);
        sig += L'|';
        sig += std::to_wstring(t.pan);
        sig += (t.muted ? L"|m" : L"|-");
        sig += (t.soloed ? L"s" : L"-");
        sig += (t.audible ? L"a" : L"-");
        sig += (t.can_pan ? L"p" : L"-");
        sig += L';';
    }
    return sig;
}

static int px(float v);

static void redraw()
{
    g_win.stale = true;
    if (g_win.hwnd)
        InvalidateRect(g_win.hwnd, nullptr, FALSE);
}

static void redraw_live()
{
    if (!g_win.hwnd)
        return;
    if (g_win.kind == SIDE_PANEL_MIXER) {
        RECT out = { px((float)kCardX), px((float)kOutputY),
                     px((float)kCardR), px((float)(kOutputY + kOutputH)) };
        RECT gr = { px(150.0f), px((float)(kLimiterY + 134)),
                    px(416.0f), px((float)(kLimiterY + 158)) };
        InvalidateRect(g_win.hwnd, &out, FALSE);
        InvalidateRect(g_win.hwnd, &gr, FALSE);
    } else if (g_win.kind == SIDE_PANEL_DSP) {
        RECT rc = { px(30.0f), px((float)(kDspCardY + 88)),
                    px((float)(kDspBarL + kDspBarW + 4)),
                    px((float)(kDspBarY + kDspBarH + 4)) };
        InvalidateRect(g_win.hwnd, &rc, FALSE);
    }
}

static void post_changed(HWND owner)
{
    if (owner)
        PostMessageW(owner, WM_SIDE_PANEL_CHANGED, 0, 0);
}

// ---- Drawing helpers --------------------------------------------------------

static int px(float v) { return (int)std::lround(v * g_win.scale); }
static int logical(int v) { return (int)std::lround(v / g_win.scale); }

static Gdiplus::Color gp(COLORREF c)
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
    Gdiplus::SolidBrush brush(gp(fill));
    g.FillPath(&brush, &path);
    if (border) {
        Gdiplus::Pen pen(gp(*border), 1.0f);
        g.DrawPath(&pen, &path);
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

static std::wstring gain_text(double db)
{
    if (std::fabs(db) < 0.05)
        return L"0.0 dB";
    return fmt(L"%+.1f dB", db);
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

static COLORREF ink_on(COLORREF fill)
{
    const int light = GetRValue(fill) * 299 + GetGValue(fill) * 587 + GetBValue(fill) * 114;
    return light > 140000 ? RGB(20, 20, 20) : RGB(255, 255, 255);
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
    Gdiplus::SolidBrush face(gp(outer));
    Gdiplus::Pen border(gp(t.control_border), 1.0f);
    g.FillEllipse(&face, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    g.DrawEllipse(&border, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    if (enabled) {
        Gdiplus::SolidBrush inner(gp(active ? t.accent : t.thumb));
        g.FillEllipse(&inner, cx - 4.0f, cy - 4.0f, 8.0f, 8.0f);
    }
}

static void button(HDC dc, int x, int y, int w, int h, const wchar_t* label, bool on,
                   COLORREF on_color, bool hot, bool enabled = true)
{
    const Theme& t = g_win.theme;
    const COLORREF fill = on ? on_color : hot ? t.control_hover : t.control;
    const COLORREF edge = on ? shade_color(on_color, 0.78f) : t.control_border;
    box(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 4, fill, &edge);
    text(dc, label, x, y, w, h, DT_CENTER, g_win.button_font,
         !enabled ? t.text2 : on ? ink_on(fill) : t.text);
}

static bool is_over(int control, int index = -1)
{
    const Hit& h = g_win.drag.control != kNone ? g_win.drag : g_win.hover;
    return h.control == control && h.index == index;
}

static float meter_fraction(float level)
{
    const float db = level > 0.0f ? 20.0f * std::log10(level) : -60.0f;
    return std::max(0.0f, std::min(1.0f, (db + 60.0f) / 60.0f));
}

static void meter_bar(HDC dc, int x, int y, int width, float level)
{
    const Theme& t = g_win.theme;
    box(dc, (float)x, (float)y, (float)(x + width), (float)(y + 6), 3, t.track);
    const float k = meter_fraction(level);
    if (k <= 0.0f)
        return;
    const float green_end = width * 0.9f;
    const float yellow_end = width * 0.983333f;
    const float end = width * k;
    const float g_end = std::min(end, green_end);
    if (g_end > 0.5f)
        box(dc, (float)x, (float)y, (float)x + g_end, (float)(y + 6), 3, t.green);
    if (end > green_end) {
        const float y_end = std::min(end, yellow_end);
        box(dc, (float)x + green_end, (float)y, (float)x + y_end, (float)(y + 6), 0, t.yellow);
        if (end > yellow_end)
            box(dc, (float)x + yellow_end, (float)y, (float)x + end, (float)(y + 6), 0, t.red);
    }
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
                                  reinterpret_cast<void**>(&list))) || !list)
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

static void draw_hq_icon(HDC dc, HICON icon, float x, float y, float size)
{
    if (!icon)
        return;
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
    const int lines = GetDIBits(screen, ii.hbmColor, 0, (UINT)h, pixels.data(), &bi,
                                DIB_RGB_COLORS);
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
        DrawIconEx(dc, px(x), px(y), icon, px(size), px(size), 0, nullptr, DI_NORMAL);
        return;
    }

    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppARGB, pixels.data());
    if (bmp.GetLastStatus() != Gdiplus::Ok)
        return;
    Gdiplus::Graphics g(dc);
    setup(g);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    g.DrawImage(&bmp, x, y, size, size);
}

// ---- Mixer state / layout ---------------------------------------------------

static double manual_release()
{
    if (g_win.manual_release <= 0.0) {
        DWORD ms = 0, size = sizeof(ms);
        if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegRelease, RRF_RT_REG_DWORD, nullptr,
                         &ms, &size) != ERROR_SUCCESS || ms == 0)
            ms = 50;
        g_win.manual_release = std::max(kReleaseKnobMin, std::min(kLimiterReleaseMax, (double)ms));
    }
    return g_win.manual_release;
}

static void toggle_auto_release()
{
    if (g_win.limiter.release_ms > 0.0) {
        g_win.manual_release = g_win.limiter.release_ms;
        const DWORD ms = (DWORD)std::lround(g_win.manual_release);
        RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, kRegRelease, REG_DWORD, &ms, sizeof(ms));
        g_win.limiter.release_ms = 0.0;
    } else {
        g_win.limiter.release_ms = manual_release();
    }
}

static void load_limiter()
{
    if (g_win.host.mixer.get_limiter && !g_win.limiter_dirty &&
        g_win.drag.control != kCeiling && g_win.drag.control != kRelease) {
        const MixerLimiter now = g_win.host.mixer.get_limiter();
        if (now.enabled != g_win.limiter.enabled ||
            now.ceiling_db != g_win.limiter.ceiling_db ||
            now.lookahead_ms != g_win.limiter.lookahead_ms ||
            now.release_ms != g_win.limiter.release_ms) {
            g_win.limiter = now;
            redraw();
        }
    }
}

static void save_limiter()
{
    if (g_win.host.mixer.set_limiter && g_win.host.mixer.set_limiter(g_win.limiter))
        g_win.limiter_dirty = false;
}

static int max_scroll()
{
    return std::max(0, (int)sessions().tracks().size() - kVisible);
}

static double release_position(double ms)
{
    return std::log(std::max(ms, kReleaseKnobMin) / kReleaseKnobMin) /
           std::log(kLimiterReleaseMax / kReleaseKnobMin);
}

static double release_from_position(double pos)
{
    pos = std::max(0.0, std::min(1.0, pos));
    return std::max(kReleaseKnobMin, std::min(kLimiterReleaseMax,
                   kReleaseKnobMin * std::pow(kLimiterReleaseMax / kReleaseKnobMin, pos)));
}

static void read_output_levels()
{
    const LightEqMeterShared* m = g_win.host.mixer.meter ? g_win.host.mixer.meter() : nullptr;
    float l = 0.0f, r = 0.0f, reduction = 0.0f;
    if (m && m->active && (DWORD)(GetTickCount() - (DWORD)m->update_tick) < 250) {
        l = leqm_bits_to_float(m->peak_l_bits);
        r = leqm_bits_to_float(m->peak_r_bits);
        reduction = -leqm_bits_to_float(m->limiter_gr_bits);
        // Same smoothing as the main window peak meter so both match.
        g_win.out_l += (l - g_win.out_l) * 0.5f;
        g_win.out_r += (r - g_win.out_r) * 0.5f;
    } else {
        g_win.out_l *= 0.965f;
        g_win.out_r *= 0.965f;
    }
    if (g_win.out_l < 0.0005f) g_win.out_l = 0.0f;
    if (g_win.out_r < 0.0005f) g_win.out_r = 0.0f;
    g_win.reduction = std::max(reduction, g_win.reduction * 0.965f);
    if (g_win.reduction < 0.0005f) g_win.reduction = 0.0f;
}

// ---- DSP state --------------------------------------------------------------

static void load_dsp()
{
    if (g_win.host.dsp.get_settings && !g_win.dsp_dirty && g_win.drag.control < kDspOnOff) {
        const NormalizerSettings now = g_win.host.dsp.get_settings();
        if (now.enabled != g_win.dsp.enabled || now.target_db != g_win.dsp.target_db ||
            now.max_boost_db != g_win.dsp.max_boost_db ||
            now.max_cut_db != g_win.dsp.max_cut_db ||
            now.response_ms != g_win.dsp.response_ms) {
            g_win.dsp = now;
            redraw();
        }
    }
}

static void save_dsp()
{
    if (g_win.host.dsp.set_settings && g_win.host.dsp.set_settings(g_win.dsp))
        g_win.dsp_dirty = false;
}

static double target_position()
{
    return (g_win.dsp.target_db - kNormalizerTargetMin) /
           (kNormalizerTargetMax - kNormalizerTargetMin);
}

static double boost_position()
{
    return (g_win.dsp.max_boost_db - kNormalizerBoostMin) /
           (kNormalizerBoostMax - kNormalizerBoostMin);
}

static double cut_position()
{
    return (g_win.dsp.max_cut_db - kNormalizerCutMin) /
           (kNormalizerCutMax - kNormalizerCutMin);
}

static double response_position()
{
    return (g_win.dsp.response_ms - kNormalizerResponseMin) /
           (kNormalizerResponseMax - kNormalizerResponseMin);
}

static void set_target(double db)
{
    g_win.dsp.target_db = std::max(kNormalizerTargetMin, std::min(kNormalizerTargetMax, db));
    g_win.dsp_dirty = true;
}

static void set_boost(double db)
{
    g_win.dsp.max_boost_db = std::max(kNormalizerBoostMin, std::min(kNormalizerBoostMax, db));
    g_win.dsp_dirty = true;
}

static void set_cut(double db)
{
    g_win.dsp.max_cut_db = std::max(kNormalizerCutMin, std::min(kNormalizerCutMax, db));
    g_win.dsp_dirty = true;
}

static void set_response(double ms)
{
    g_win.dsp.response_ms = std::max(kNormalizerResponseMin, std::min(kNormalizerResponseMax, ms));
    g_win.dsp_dirty = true;
}

static void read_gain()
{
    const LightEqMeterShared* m = g_win.host.dsp.meter ? g_win.host.dsp.meter() : nullptr;
    float target = 0.0f;
    if (m && m->active && (DWORD)(GetTickCount() - (DWORD)m->update_tick) < 250)
        target = leqm_bits_to_float(InterlockedCompareExchange(
            const_cast<volatile LONG*>(&m->normalizer_gain_bits), 0, 0));
    if (!g_win.dsp.enabled)
        target = 0.0f;
    g_win.gain_db += ((double)target - g_win.gain_db) * 0.35;
    if (std::fabs(g_win.gain_db) < 0.05)
        g_win.gain_db = 0.0;
}

// ---- Painting ---------------------------------------------------------------

static void draw_close_button(HDC dc)
{
    const Theme& t = g_win.theme;
    const bool hot = is_over(kClose);
    box(dc, (float)kCloseL, (float)kCloseT, (float)(kCloseL + kCloseW),
        (float)(kCloseT + kCloseH), 4, hot ? t.control_hover : t.control, &t.control_border);
    text(dc, L"Collapse", kCloseL, kCloseT, kCloseW, kCloseH, DT_CENTER, g_win.button_font, t.text);
}

static void draw_mixer_row(HDC dc, int slot, int index)
{
    const Theme& t = g_win.theme;
    const MixerTrack& track = sessions().tracks()[index];
    const int x = kRowsX;
    const int y = kRowsY + slot * kRowPitch;
    box(dc, (float)x, (float)y, (float)(x + kRowW), (float)(y + kRowH), 8, t.bg, &t.card_border);
    draw_hq_icon(dc, track_icon(track), (float)(x + 10), (float)(y + 8), 20.0f);
    text(dc, track.name, x + 38, y + 4, 240, 22, DT_LEFT, g_win.section_font, t.text);
    button(dc, x + 316, y + 6, 28, 22, L"M", track.muted, t.yellow, is_over(kMute, index));
    button(dc, x + 348, y + 6, 28, 22, L"S", track.soloed, t.accent, is_over(kSolo, index));

    const COLORREF dot = track.audible ? track_color(track.key) : t.track;
    box(dc, (float)(x + 10), (float)(y + 39), (float)(x + 14), (float)(y + 43), 2, dot);

    text(dc, L"Vol", x + 10, y + 30, 32, 24, DT_LEFT, g_win.small_font, t.text2);
    hslider(dc, kFaderL, y + 42, kFaderW, volume_to_fader(track.volume, g_win.log_volume),
            is_over(kFader, index), true, track.audible);
    text(dc, db_text(track.volume) + L" dB", kValueX, y + 30, kValueW, 24, DT_RIGHT,
         g_win.small_font, t.text);

    text(dc, L"Pan", x + 10, y + 50, 32, 24, DT_LEFT, g_win.small_font,
         track.can_pan ? t.text2 : t.track);
    hslider(dc, kFaderL, y + 62, kFaderW, track.can_pan ? (track.pan + 1.0) / 2.0 : 0.5,
            is_over(kPan, index), track.can_pan, true);
    text(dc, track.can_pan ? pan_text(track.pan) : L"-", kValueX, y + 50, kValueW, 24,
         DT_RIGHT, g_win.small_font, track.can_pan ? t.text : t.text2);
}

static void paint_header(HDC dc, const wchar_t* title)
{
    const Theme& t = g_win.theme;
    box(dc, (float)kCardX, (float)kHeaderY, (float)kCardR, (float)(kHeaderY + kHeaderH), 8,
        t.card, &t.card_border);
    text(dc, title, kCardX + 16, kHeaderY, 220, kHeaderH, DT_LEFT, g_win.title_font, t.text);
    draw_close_button(dc);
}

static void paint_mixer(HDC dc)
{
    const Theme& t = g_win.theme;
    paint_header(dc, L"Mixer");

    // Applications card.
    box(dc, (float)kCardX, (float)kAppsY, (float)kCardR, (float)(kAppsY + kAppsH), 8,
        t.card, &t.card_border);
    box(dc, (float)(kCardX + 12), (float)(kAppsY + 12), (float)(kCardX + 16),
        (float)(kAppsY + 26), 2, t.accent);
    text(dc, L"Applications", kCardX + 24, kAppsY + 6, 180, 24, DT_LEFT, g_win.section_font, t.text);
    text(dc, L"Volume and pan per app", kCardX + 180, kAppsY + 6, kCardW - 196, 24, DT_RIGHT,
         g_win.small_font, t.text2);

    const int count = (int)sessions().tracks().size();
    g_win.scroll = std::max(0, std::min(g_win.scroll, max_scroll()));
    for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++)
        draw_mixer_row(dc, slot, g_win.scroll + slot);
    if (count == 0)
        text(dc, L"No app is using the default output.", kCardX + 24, kAppsY + 60,
             kCardW - 48, 60, DT_CENTER, g_win.font, t.text2);
    if (max_scroll() > 0) {
        const int track_x = kCardR - 10;
        box(dc, (float)track_x, (float)(kAppsY + 44), (float)(track_x + 4),
            (float)(kAppsY + kAppsH - 16), 2, t.track);
        const float track_h = (float)(kAppsH - 60);
        const float thumb_h = track_h * (float)kVisible / (float)std::max(count, 1);
        const float thumb_y = kAppsY + 44 + (track_h - thumb_h) * (float)g_win.scroll /
                              (float)std::max(max_scroll(), 1);
        box(dc, (float)track_x, thumb_y, (float)(track_x + 4), thumb_y + thumb_h, 2, t.text2);
    }

    // Output card.
    box(dc, (float)kCardX, (float)kOutputY, (float)kCardR, (float)(kOutputY + kOutputH), 8,
        t.card, &t.card_border);
    box(dc, (float)(kCardX + 12), (float)(kOutputY + 12), (float)(kCardX + 16),
        (float)(kOutputY + 26), 2, t.accent);
    text(dc, L"Output", kCardX + 24, kOutputY + 6, 120, 24, DT_LEFT, g_win.section_font, t.text);
    text(dc, db_text(std::max(g_win.out_l, g_win.out_r)) + L" dB", kCardX + 240,
         kOutputY + 6, kCardW - 256, 24, DT_RIGHT, g_win.section_font, t.text);
    text(dc, L"Windows volume", kCardX + 16, kOutputY + 34, 140, 18, DT_LEFT,
         g_win.small_font, t.text2);
    float volume = 0.0f;
    if (sessions().master_volume(&volume)) {
        text(dc, std::to_wstring((int)std::lround(volume * 100.0f)) + L"%",
             kCardR - 88, kOutputY + 34, 72, 18, DT_RIGHT, g_win.small_font, t.text);
        hslider(dc, kMasterSliderL, kMasterSliderY, kMasterSliderW, volume,
                is_over(kMaster), true, true);
    }
    text(dc, L"L", kCardX + 16, kOutputY + 76, 16, 14, DT_LEFT, g_win.small_font, t.text2);
    meter_bar(dc, kCardX + 40, kOutputY + 80, kCardW - 56, g_win.out_l);
    text(dc, L"R", kCardX + 16, kOutputY + 90, 16, 14, DT_LEFT, g_win.small_font, t.text2);
    meter_bar(dc, kCardX + 40, kOutputY + 94, kCardW - 56, g_win.out_r);
    text(dc, L"Logarithmic app volume", kCardX + 16, kOutputY + 108, 210, 22, DT_LEFT,
         g_win.small_font, t.text);
    button(dc, kCardR - 80, kOutputY + 104, 64, 24, g_win.log_volume ? L"On" : L"Off",
           g_win.log_volume, t.green, is_over(kLogVolume));

    // Limiter card.
    box(dc, (float)kCardX, (float)kLimiterY, (float)kCardR, (float)(kLimiterY + kLimiterH), 8,
        t.card, &t.card_border);
    const bool on = g_win.limiter.enabled;
    box(dc, (float)(kCardX + 12), (float)(kLimiterY + 10), (float)(kCardX + 16),
        (float)(kLimiterY + 24), 2, on ? t.green : t.track);
    text(dc, L"Limiter", kCardX + 24, kLimiterY + 4, 140, 24, DT_LEFT, g_win.section_font, t.text);
    button(dc, kCardR - 80, kLimiterY + 4, 64, 26, on ? L"On" : L"Off", on, t.green,
           is_over(kLimSwitch));

    text(dc, L"Ceiling", kCardX + 16, kLimiterY + 40, 76, 22, DT_LEFT, g_win.small_font, t.text);
    hslider(dc, kCeilSliderL, kCeilSliderY, kCeilSliderW,
            (g_win.limiter.ceiling_db - kLimiterCeilingMin) /
                (kLimiterCeilingMax - kLimiterCeilingMin),
            is_over(kCeiling), on, true);
    text(dc, fmt(L"%.1f dB", g_win.limiter.ceiling_db), kCardR - 88, kLimiterY + 40, 72, 22,
         DT_RIGHT, g_win.small_font, on ? t.text : t.text2);

    text(dc, L"Lookahead", kCardX + 16, kLimiterY + 70, 96, 22, DT_LEFT, g_win.small_font, t.text);
    static const wchar_t* labels[3] = { L"1.5", L"3", L"6" };
    for (int i = 0; i < 3; i++)
        button(dc, 116 + i * 46, kLimiterY + 68, 42, 24, labels[i],
               std::fabs(g_win.limiter.lookahead_ms - kLookaheads[i]) < 0.01 && on, t.accent,
               is_over(kLook, i), on);
    text(dc, L"ms", 258, kLimiterY + 68, 28, 24, DT_LEFT, g_win.small_font, t.text2);

    const bool automatic = g_win.limiter.release_ms <= 0.0;
    text(dc, L"Release", kCardX + 16, kLimiterY + 104, 76, 22, DT_LEFT, g_win.small_font, t.text);
    button(dc, 116, kLimiterY + 100, 54, 24, L"Auto", automatic && on, t.accent,
           is_over(kAuto), on);
    hslider(dc, kReleaseSliderL, kReleaseSliderY, kReleaseSliderW,
            automatic ? 0.0 : release_position(g_win.limiter.release_ms),
            is_over(kRelease), on && !automatic, true);
    text(dc, automatic ? L"auto" : fmt(L"%.0f ms", g_win.limiter.release_ms),
         kCardR - 88, kLimiterY + 100, 72, 24, DT_RIGHT, g_win.small_font, on ? t.text : t.text2);

    const float reduction = on ? g_win.reduction : 0.0f;
    text(dc, L"Gain reduction", kCardX + 16, kLimiterY + 138, 120, 18, DT_LEFT,
         g_win.small_font, t.text2);
    box(dc, 152.0f, (float)(kLimiterY + 146), 320.0f, (float)(kLimiterY + 152), 3, t.track);
    const float k = std::min(1.0f, reduction / 20.0f);
    if (k > 0.005f)
        fill(dc, 152.0f + (1.0f - k) * 168.0f, (float)(kLimiterY + 146), 320.0f,
             (float)(kLimiterY + 152), t.yellow);
    text(dc, reduction < 0.05f ? L"0.0 dB" : fmt(L"-%.1f dB", reduction),
         kCardR - 88, kLimiterY + 136, 72, 20, DT_RIGHT, g_win.small_font,
         on ? t.text : t.text2);

    text(dc, on ? fmt(L"Adds %g ms of delay", g_win.limiter.lookahead_ms) : L"No delay while off",
         kCardX + 16, kLimiterY + 174, 190, 18, DT_LEFT, g_win.small_font, t.text2);
    text(dc, on ? L"Auto clip is paused" : L"", 222, kLimiterY + 174, 186, 18, DT_RIGHT,
         g_win.small_font, t.text2);
}

static void paint_dsp(HDC dc)
{
    const Theme& t = g_win.theme;
    paint_header(dc, L"DSP");
    box(dc, (float)kCardX, (float)kDspCardY, (float)kCardR, (float)(kDspCardY + kDspCardH), 8,
        t.card, &t.card_border);
    const bool on = g_win.dsp.enabled;
    box(dc, (float)(kCardX + 12), (float)(kDspCardY + 16), (float)(kCardX + 16),
        (float)(kDspCardY + 30), 2, on ? t.green : t.track);
    text(dc, L"DSP", kCardX + 24, kDspCardY + 10, 140, 24, DT_LEFT, g_win.section_font, t.text);
    text(dc, L"ReplayGain 1.0 loudness leveling", kCardX + 24, kDspCardY + 34,
         kCardW - 96, 18, DT_LEFT, g_win.small_font, t.text2);
    button(dc, kCardR - 80, kDspCardY + 8, 64, 28, on ? L"On" : L"Off", on, t.green,
           is_over(kDspOnOff));

    text(dc, L"Current gain", kCardX + 16, kDspCardY + 72, 160, 18, DT_LEFT,
         g_win.small_font, t.text2);
    text(dc, gain_text(g_win.gain_db), kCardX + 16, kDspCardY + 90, 220, 36, DT_LEFT,
         g_win.title_font, on ? t.text : t.text2);

    box(dc, (float)kDspBarL, (float)kDspBarY, (float)(kDspBarL + kDspBarW),
        (float)(kDspBarY + kDspBarH), 4, t.track);
    const double cut = g_win.dsp.max_cut_db;
    const double boost = g_win.dsp.max_boost_db;
    const double span = cut + boost;
    if (on && span > 0.001) {
        const double zero = cut / span;
        const double pos = std::max(0.0, std::min(1.0, (g_win.gain_db + cut) / span));
        const double x0 = kDspBarL + zero * kDspBarW;
        const double x1 = kDspBarL + pos * kDspBarW;
        if (std::fabs(x1 - x0) > 0.5)
            box(dc, (float)std::min(x0, x1), (float)kDspBarY,
                (float)std::max(x0, x1), (float)(kDspBarY + kDspBarH), 4, t.accent);
        const float zx = (float)(kDspBarL + zero * kDspBarW);
        fill(dc, zx - 0.5f, (float)(kDspBarY - 4), zx + 0.5f,
             (float)(kDspBarY + kDspBarH + 4), t.text2);
    }
    text(dc, fmt(L"-%.0f dB", cut), kDspBarL, kDspBarY + 12, 90, 16, DT_LEFT,
         g_win.small_font, t.text2);
    text(dc, fmt(L"+%.0f dB", boost), kDspBarL + kDspBarW - 90, kDspBarY + 12, 90, 16,
         DT_RIGHT, g_win.small_font, t.text2);

    struct Row {
        int control;
        const wchar_t* label;
        double position;
        std::wstring value;
    };
    Row rows[4] = {
        { kDspTarget, L"Target level", target_position(),
          g_win.dsp.target_db >= -0.05 && g_win.dsp.target_db <= 0.05
              ? L"0.0 dB" : fmt(L"%+.1f dB", g_win.dsp.target_db) },
        { kDspBoost, L"Max boost", boost_position(), fmt(L"+%.1f dB", g_win.dsp.max_boost_db) },
        { kDspCut, L"Max cut", cut_position(), fmt(L"-%.1f dB", g_win.dsp.max_cut_db) },
        { kDspResponse, L"Response", response_position(),
          fmt(L"%.2f s", g_win.dsp.response_ms / 1000.0) },
    };
    for (int i = 0; i < 4; i++) {
        const int y = kDspRow[i];
        text(dc, rows[i].label, kCardX + 16, y, 104, 24, DT_LEFT, g_win.font, t.text);
        hslider(dc, kDspSliderL, y + 12, kDspSliderW, rows[i].position,
                is_over(rows[i].control), on, true);
        text(dc, rows[i].value, kDspSliderL + kDspSliderW + 8, y, 72, 24, DT_RIGHT,
             g_win.font, on ? t.text : t.text2);
    }
}

static void paint_mixer_live(HDC dc)
{
    const Theme& t = g_win.theme;
    fill(dc, 252.0f, (float)(kOutputY + 4), 416.0f, (float)(kOutputY + 32), t.card);
    text(dc, db_text(std::max(g_win.num_l, g_win.num_r)) + L" dB", kCardX + 240,
         kOutputY + 6, kCardW - 256, 24, DT_RIGHT, g_win.section_font, t.text);
    fill(dc, 332.0f, (float)(kOutputY + 32), 416.0f, (float)(kOutputY + 54), t.card);
    float volume = 0.0f;
    if (sessions().master_volume(&volume)) {
        text(dc, std::to_wstring((int)std::lround(volume * 100.0f)) + L"%",
             kCardR - 88, kOutputY + 34, 72, 18, DT_RIGHT, g_win.small_font, t.text);
        fill(dc, (float)(kMasterSliderL - 10), (float)(kMasterSliderY - 10),
             (float)(kMasterSliderL + kMasterSliderW + 10), (float)(kMasterSliderY + 10), t.card);
        hslider(dc, kMasterSliderL, kMasterSliderY, kMasterSliderW, volume,
                is_over(kMaster), true, true);
    }
    fill(dc, (float)(kCardX + 39), (float)(kOutputY + 78), (float)(kCardR - 8),
         (float)(kOutputY + 88), t.card);
    meter_bar(dc, kCardX + 40, kOutputY + 80, kCardW - 56, g_win.out_l);
    fill(dc, (float)(kCardX + 39), (float)(kOutputY + 92), (float)(kCardR - 8),
         (float)(kOutputY + 102), t.card);
    meter_bar(dc, kCardX + 40, kOutputY + 94, kCardW - 56, g_win.out_r);

    const float reduction = g_win.limiter.enabled ? g_win.reduction : 0.0f;
    fill(dc, 150.0f, (float)(kLimiterY + 144), 322.0f, (float)(kLimiterY + 154), t.card);
    box(dc, 152.0f, (float)(kLimiterY + 146), 320.0f, (float)(kLimiterY + 152), 3, t.track);
    const float k = std::min(1.0f, reduction / 20.0f);
    if (k > 0.005f) {
        fill(dc, 152.0f + (1.0f - k) * 168.0f, (float)(kLimiterY + 146), 320.0f,
             (float)(kLimiterY + 152), t.yellow);
    }
    fill(dc, 332.0f, (float)(kLimiterY + 134), 416.0f, (float)(kLimiterY + 158), t.card);
    text(dc, g_win.num_red < 0.05f ? L"0.0 dB" : fmt(L"-%.1f dB", g_win.num_red),
         kCardR - 88, kLimiterY + 136, 72, 20, DT_RIGHT, g_win.small_font,
         g_win.limiter.enabled ? t.text : t.text2);
}

static void paint_dsp_live(HDC dc)
{
    const Theme& t = g_win.theme;
    const bool on = g_win.dsp.enabled;
    fill(dc, 30.0f, (float)(kDspCardY + 88), 256.0f, (float)(kDspCardY + 128), t.card);
    text(dc, gain_text(g_win.gain_db), kCardX + 16, kDspCardY + 90, 220, 36, DT_LEFT,
         g_win.title_font, on ? t.text : t.text2);
    fill(dc, (float)(kDspBarL - 4), (float)(kDspBarY - 4), (float)(kDspBarL + kDspBarW + 4),
         (float)(kDspBarY + kDspBarH + 4), t.card);
    box(dc, (float)kDspBarL, (float)kDspBarY, (float)(kDspBarL + kDspBarW),
        (float)(kDspBarY + kDspBarH), 4, t.track);
    const double cut = g_win.dsp.max_cut_db;
    const double boost = g_win.dsp.max_boost_db;
    const double span = cut + boost;
    if (on && span > 0.001) {
        const double zero = cut / span;
        const double pos = std::max(0.0, std::min(1.0, (g_win.gain_db + cut) / span));
        const double x0 = kDspBarL + zero * kDspBarW;
        const double x1 = kDspBarL + pos * kDspBarW;
        if (std::fabs(x1 - x0) > 0.5)
            box(dc, (float)std::min(x0, x1), (float)kDspBarY,
                (float)std::max(x0, x1), (float)(kDspBarY + kDspBarH), 4, t.accent);
        const float zx = (float)(kDspBarL + zero * kDspBarW);
        fill(dc, zx - 0.5f, (float)(kDspBarY - 4), zx + 0.5f,
             (float)(kDspBarY + kDspBarH + 4), t.text2);
    }
}

static void delete_background()
{
    if (g_win.background)
        DeleteObject(g_win.background);
    g_win.background = nullptr;
    g_win.stale = true;
}
static void paint_background(HDC dc, const RECT& client)
{
    HBRUSH bg = CreateSolidBrush(g_win.theme.bg);
    FillRect(dc, &client, bg);
    DeleteObject(bg);
    if (g_win.kind == SIDE_PANEL_MIXER)
        paint_mixer(dc);
    else if (g_win.kind == SIDE_PANEL_DSP)
        paint_dsp(dc);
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
        g_win.stale = true;
    }
    HDC back = CreateCompatibleDC(hdc);
    HGDIOBJ old_back = SelectObject(back, g_win.background);
    if (g_win.stale) {
        paint_background(back, client);
        g_win.stale = false;
    }
    // Composite offscreen: cached static background + live overlay drawn into a
    // memory bitmap, then a single blit to the screen (no intermediate flash).
    HDC comp = CreateCompatibleDC(hdc);
    HBITMAP comp_bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old_comp = SelectObject(comp, comp_bmp);
    BitBlt(comp, 0, 0, w, h, back, 0, 0, SRCCOPY);
    if (g_win.kind == SIDE_PANEL_MIXER)
        paint_mixer_live(comp);
    else if (g_win.kind == SIDE_PANEL_DSP)
        paint_dsp_live(comp);
    BitBlt(hdc, 0, 0, w, h, comp, 0, 0, SRCCOPY);
    SelectObject(comp, old_comp);
    DeleteObject(comp_bmp);
    DeleteDC(comp);
    SelectObject(back, old_back);
    DeleteDC(back);
}

// ---- Input ------------------------------------------------------------------

static bool inside(int x, int y, int l, int t, int w, int h)
{
    return x >= l && x < l + w && y >= t && y < t + h;
}

static double slider_value(int x, int left, int width)
{
    return std::max(0.0, std::min(1.0, (double)(x - left) / (double)width));
}

static Hit hit_test(int x, int y)
{
    Hit h;
    if (inside(x, y, kCloseL, kCloseT, kCloseW, kCloseH)) {
        h.control = kClose;
        return h;
    }
    if (g_win.kind == SIDE_PANEL_MIXER) {
        const int count = (int)sessions().tracks().size();
        for (int slot = 0; slot < kVisible && g_win.scroll + slot < count; slot++) {
            const int row_y = kRowsY + slot * kRowPitch;
            const int index = g_win.scroll + slot;
            if (inside(x, y, kRowsX + 316, row_y + 6, 28, 22)) {
                h.control = kMute; h.index = index; return h;
            }
            if (inside(x, y, kRowsX + 348, row_y + 6, 28, 22)) {
                h.control = kSolo; h.index = index; return h;
            }
            if (inside(x, y, kFaderL, row_y + 32, kFaderW, 20)) {
                h.control = kFader; h.index = index; return h;
            }
            if (inside(x, y, kFaderL, row_y + 52, kFaderW, 20)) {
                h.control = kPan; h.index = index; return h;
            }
        }
        if (inside(x, y, kMasterSliderL, kMasterSliderY - 10, kMasterSliderW, 20)) {
            h.control = kMaster; return h;
        }
        if (inside(x, y, kCardR - 80, kOutputY + 104, 64, 24)) {
            h.control = kLogVolume; return h;
        }
        if (inside(x, y, kCardR - 80, kLimiterY + 4, 64, 26)) {
            h.control = kLimSwitch; return h;
        }
        if (inside(x, y, kCeilSliderL, kCeilSliderY - 10, kCeilSliderW, 20)) {
            h.control = kCeiling; return h;
        }
        for (int i = 0; i < 3; i++) {
            if (inside(x, y, 116 + i * 46, kLimiterY + 68, 42, 24)) {
                h.control = kLook; h.index = i; return h;
            }
        }
        if (inside(x, y, 116, kLimiterY + 100, 54, 24)) {
            h.control = kAuto; return h;
        }
        if (inside(x, y, kReleaseSliderL, kReleaseSliderY - 10, kReleaseSliderW, 20)) {
            h.control = kRelease; return h;
        }
        return h;
    }
    if (g_win.kind == SIDE_PANEL_DSP) {
        if (inside(x, y, kCardR - 80, kDspCardY + 8, 64, 28)) {
            h.control = kDspOnOff; return h;
        }
        const int controls[4] = { kDspTarget, kDspBoost, kDspCut, kDspResponse };
        for (int i = 0; i < 4; i++) {
            if (inside(x, y, kDspSliderL, kDspRow[i], kDspSliderW, 24)) {
                h.control = controls[i]; return h;
            }
        }
    }
    return h;
}

static void update_drag(int x)
{
    if (g_win.drag.control == kFader && g_win.kind == SIDE_PANEL_MIXER) {
        const double t = slider_value(x, kFaderL, kFaderW);
        sessions().set_volume((size_t)g_win.drag.index, fader_to_volume((float)t, g_win.log_volume));
    } else if (g_win.drag.control == kPan && g_win.kind == SIDE_PANEL_MIXER) {
        const double t = slider_value(x, kFaderL, kFaderW);
        sessions().set_pan((size_t)g_win.drag.index, (float)(t * 2.0 - 1.0));
    } else if (g_win.drag.control == kMaster && g_win.kind == SIDE_PANEL_MIXER) {
        sessions().set_master_volume((float)slider_value(x, kMasterSliderL, kMasterSliderW));
    } else if (g_win.drag.control == kCeiling && g_win.kind == SIDE_PANEL_MIXER) {
        const double t = slider_value(x, kCeilSliderL, kCeilSliderW);
        g_win.limiter.ceiling_db = kLimiterCeilingMin + t * (kLimiterCeilingMax - kLimiterCeilingMin);
        g_win.limiter_dirty = true;
    } else if (g_win.drag.control == kRelease && g_win.kind == SIDE_PANEL_MIXER) {
        const double t = slider_value(x, kReleaseSliderL, kReleaseSliderW);
        g_win.limiter.release_ms = release_from_position(t);
        g_win.limiter_dirty = true;
    } else if (g_win.kind == SIDE_PANEL_DSP) {
        const double t = slider_value(x, kDspSliderL, kDspSliderW);
        if (g_win.drag.control == kDspTarget)
            set_target(kNormalizerTargetMin + t * (kNormalizerTargetMax - kNormalizerTargetMin));
        else if (g_win.drag.control == kDspBoost)
            set_boost(kNormalizerBoostMin + t * (kNormalizerBoostMax - kNormalizerBoostMin));
        else if (g_win.drag.control == kDspCut)
            set_cut(kNormalizerCutMin + t * (kNormalizerCutMax - kNormalizerCutMin));
        else if (g_win.drag.control == kDspResponse)
            set_response(kNormalizerResponseMin + t * (kNormalizerResponseMax - kNormalizerResponseMin));
    }
    redraw();
}

static void close_panel()
{
    HWND owner = g_win.owner;
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
    post_changed(owner);
}

static void press(int x, int y, bool ctrl)
{
    const Hit h = hit_test(x, y);
    if (h.control == kNone)
        return;
    if (h.control == kClose) {
        close_panel();
        return;
    }
    if (g_win.kind == SIDE_PANEL_MIXER) {
        if (h.control == kMute) {
            sessions().toggle_mute((size_t)h.index);
        } else if (h.control == kSolo) {
            sessions().click_solo((size_t)h.index, ctrl);
        } else if (h.control == kLogVolume) {
            if (g_win.host.mixer.set_log_volume) {
                g_win.log_volume = !g_win.log_volume;
                g_win.host.mixer.set_log_volume(g_win.log_volume);
            }
        } else if (h.control == kLimSwitch) {
            g_win.limiter.enabled = !g_win.limiter.enabled;
            g_win.limiter_dirty = true;
        } else if (h.control == kLook) {
            g_win.limiter.lookahead_ms = kLookaheads[h.index];
            g_win.limiter_dirty = true;
        } else if (h.control == kAuto) {
            toggle_auto_release();
            g_win.limiter_dirty = true;
        } else if (h.control == kFader || h.control == kPan || h.control == kMaster ||
                   h.control == kCeiling || h.control == kRelease) {
            g_win.drag = h;
            SetCapture(g_win.hwnd);
            update_drag(x);
            return;
        }
        redraw();
        return;
    }
    if (g_win.kind == SIDE_PANEL_DSP) {
        if (h.control == kDspOnOff) {
            g_win.dsp.enabled = !g_win.dsp.enabled;
            g_win.dsp_dirty = true;
        } else if (h.control == kDspTarget || h.control == kDspBoost ||
                   h.control == kDspCut || h.control == kDspResponse) {
            g_win.drag = h;
            SetCapture(g_win.hwnd);
            update_drag(x);
            return;
        }
        redraw();
    }
}

static void double_click(int x, int y, bool ctrl)
{
    const Hit h = hit_test(x, y);
    if (h.control == kNone || h.control == kClose)
        return;
    if (h.control == kFader || h.control == kPan || h.control == kMaster ||
        h.control == kMute || h.control == kSolo) {
        press(x, y, ctrl);
        return;
    }
    if (h.control == kDspTarget) set_target(0.0);
    else if (h.control == kDspBoost) set_boost(10.0);
    else if (h.control == kDspCut) set_cut(25.0);
    else if (h.control == kDspResponse) set_response(1000.0);
    else {
        press(x, y, ctrl);
        return;
    }
    redraw();
}

static void wheel(int x, int y, int steps)
{
    if (g_win.kind == SIDE_PANEL_MIXER) {
        if (y >= kAppsY && y < kAppsY + kAppsH) {
            g_win.scroll = std::max(0, std::min(g_win.scroll - steps, max_scroll()));
            redraw();
            return;
        }
        const Hit h = hit_test(x, y);
        if (h.control == kFader) {
            const MixerTrack& tr = sessions().tracks()[(size_t)h.index];
            sessions().set_volume((size_t)h.index,
                fader_to_volume(std::max(0.0f, std::min(1.0f,
                    volume_to_fader(tr.volume, g_win.log_volume) + steps * 0.04f)),
                    g_win.log_volume));
        } else if (h.control == kPan) {
            const MixerTrack& tr = sessions().tracks()[(size_t)h.index];
            sessions().set_pan((size_t)h.index,
                std::max(-1.0f, std::min(1.0f, tr.pan + steps * 0.05f)));
        } else if (h.control == kMaster) {
            float v = 0.0f;
            if (sessions().master_volume(&v))
                sessions().set_master_volume(std::max(0.0f, std::min(1.0f, v + steps * 0.05f)));
        } else if (h.control == kCeiling) {
            g_win.limiter.ceiling_db = std::max(kLimiterCeilingMin,
                std::min(kLimiterCeilingMax, g_win.limiter.ceiling_db + steps * 0.5));
            g_win.limiter_dirty = true;
        } else if (h.control == kRelease) {
            g_win.limiter.release_ms = release_from_position(
                release_position(std::max(g_win.limiter.release_ms, kReleaseKnobMin)) +
                steps * 0.08);
            g_win.limiter_dirty = true;
        }
        redraw();
        return;
    }
    if (g_win.kind == SIDE_PANEL_DSP) {
        const Hit h = hit_test(x, y);
        if (h.control == kDspTarget) set_target(g_win.dsp.target_db + steps * 0.5);
        else if (h.control == kDspBoost) set_boost(g_win.dsp.max_boost_db + steps * 0.5);
        else if (h.control == kDspCut) set_cut(g_win.dsp.max_cut_db + steps * 0.5);
        else if (h.control == kDspResponse) set_response(g_win.dsp.response_ms + steps * 100.0);
        else return;
        save_dsp();
        redraw();
    }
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

static void create_fonts()
{
    delete_fonts();
    g_win.font = make_font(14, FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.small_font = make_font(11, FW_NORMAL, L"Segoe UI Variable Small", L"Segoe UI");
    g_win.title_font = make_font(20, FW_SEMIBOLD, L"Segoe UI Variable Display", L"Segoe UI");
    g_win.section_font = make_font(14, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.value_font = make_font(18, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.button_font = make_font(11, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
}

static bool levels_changed()
{
    int now[3];
    if (g_win.kind == SIDE_PANEL_MIXER) {
        now[0] = (int)std::lround(meter_fraction(g_win.out_l) * 1000.0f);
        now[1] = (int)std::lround(meter_fraction(g_win.out_r) * 1000.0f);
        now[2] = (int)std::lround((g_win.limiter.enabled ? g_win.reduction : 0.0f) * 10.0f);
    } else {
        now[0] = (int)std::lround(g_win.gain_db * 10.0);
        now[1] = now[0];
        now[2] = 0;
    }
    if (now[0] == g_win.shown_levels[0] && now[1] == g_win.shown_levels[1] &&
        now[2] == g_win.shown_levels[2])
        return false;
    g_win.shown_levels[0] = now[0];
    g_win.shown_levels[1] = now[1];
    g_win.shown_levels[2] = now[2];
    return true;
}

static LRESULT CALLBACK side_panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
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
        ui_debug_paint_begin(hwnd, &ps.rcPaint, "side");
        paint(hdc, client);
        ui_debug_paint_end(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerVolumes) {
            if (g_win.kind == SIDE_PANEL_MIXER)
                sessions().step_volumes();
        } else if (wp == kTimerLevels && !IsIconic(GetParent(hwnd))) {
            if (g_win.kind == SIDE_PANEL_MIXER) {
                sessions().update_levels();
                read_output_levels();
                if (g_win.limiter_dirty && g_win.drag.control != kCeiling &&
                    g_win.drag.control != kRelease)
                    save_limiter();
                load_limiter();
                if (++g_win.text_div >= 4) {
                    g_win.text_div = 0;
                    g_win.num_l = g_win.out_l;
                    g_win.num_r = g_win.out_r;
                    g_win.num_red = g_win.limiter.enabled ? g_win.reduction : 0.0f;
                }
                if (++g_win.refresh_ticks >= 30) {
                    g_win.refresh_ticks = 0;
                    sessions().refresh();
                    const std::wstring sig = track_sig();
                    if (sig != g_win.track_sig) {
                        g_win.track_sig = sig;
                        redraw();
                    }
                }
            } else if (g_win.kind == SIDE_PANEL_DSP) {
                read_gain();
                if (g_win.dsp_dirty) {
                    const ULONGLONG now = GetTickCount64();
                    if (g_win.drag.control < kDspOnOff || now - g_win.last_save >= 150) {
                        save_dsp();
                        g_win.last_save = now;
                    }
                }
                load_dsp();
            }
            if (levels_changed())
                redraw_live();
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
            update_drag(x);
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
        if (g_win.kind == SIDE_PANEL_MIXER) {
            sessions().finish_volumes();
            if (g_win.limiter_dirty)
                save_limiter();
        }
        if (g_win.kind == SIDE_PANEL_DSP && g_win.dsp_dirty)
            save_dsp();
        g_win.drag = Hit();
        redraw();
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
        if (ui_debug_handle_key(hwnd, wp, (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                                (GetKeyState(VK_SHIFT) & 0x8000) != 0))
            return 0;
        if (wp == VK_ESCAPE)
            close_panel();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, kTimerLevels);
        KillTimer(hwnd, kTimerVolumes);
        if (g_win.kind == SIDE_PANEL_MIXER) {
            sessions().finish_volumes();
            sessions().clear_solo();
            if (g_win.limiter_dirty)
                save_limiter();
        }
        if (g_win.kind == SIDE_PANEL_DSP && g_win.dsp_dirty)
            save_dsp();
        for (std::pair<const std::wstring, HICON>& i : g_win.icons)
            if (i.second)
                DestroyIcon(i.second);
        g_win.icons.clear();
        g_win.colors.clear();
        delete_background();
        delete_fonts();
        g_win.hwnd = nullptr;
        g_win.kind = SIDE_PANEL_NONE;
        g_win.owner = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- Public API -------------------------------------------------------------

int side_panel_width()
{
    return g_win.hwnd ? kSideW : 0;
}

SidePanelKind side_panel_kind()
{
    return g_win.hwnd ? g_win.kind : SIDE_PANEL_NONE;
}

bool side_panel_is_open()
{
    return g_win.hwnd != nullptr;
}

void side_panel_toggle(HWND owner, SidePanelKind kind, const SidePanelHost& host,
                       const Theme& theme, float scale)
{
    if (kind == SIDE_PANEL_NONE)
        kind = SIDE_PANEL_MIXER;
    if (g_win.hwnd && g_win.kind == kind) {
        DestroyWindow(g_win.hwnd);
        return;
    }
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
    if (!owner || !IsWindow(owner))
        return;

    g_win.owner = owner;
    g_win.kind = kind;
    g_win.host = host;
    g_win.theme = theme;
    g_win.scale = scale > 0.0f ? scale : 1.0f;
    g_win.scroll = 0;
    g_win.refresh_ticks = 0;
    g_win.hover = Hit();
    g_win.drag = Hit();
    g_win.out_l = g_win.out_r = g_win.reduction = 0.0f;
    g_win.num_l = g_win.num_r = g_win.num_red = 0.0f;
    g_win.text_div = 0;
    g_win.gain_db = 0.0;
    g_win.shown_gain = INT_MIN;
    g_win.shown_levels[0] = g_win.shown_levels[1] = g_win.shown_levels[2] = INT_MIN;
    g_win.limiter_dirty = false;
    g_win.dsp_dirty = false;
    g_win.manual_release = 0.0;
    g_win.icons.clear();
    g_win.colors.clear();
    g_win.track_sig.clear();
    delete_background();

    if (kind == SIDE_PANEL_MIXER) {
        if (g_win.host.mixer.get_limiter)
            g_win.limiter = g_win.host.mixer.get_limiter();
        if (g_win.host.mixer.get_log_volume)
            g_win.log_volume = g_win.host.mixer.get_log_volume();
    } else {
        if (g_win.host.dsp.get_settings)
            g_win.dsp = g_win.host.dsp.get_settings();
    }

    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = side_panel_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"LightAPOSidePanel";
        if (!RegisterClassW(&wc))
            return;
        registered = true;
    }
    create_fonts();
    g_win.hwnd = CreateWindowExW(0, L"LightAPOSidePanel", L"", WS_CHILD | WS_CLIPSIBLINGS,
                                 0, 0, px((float)kSideW), px((float)kSideH), owner, nullptr,
                                 inst, nullptr);
    if (!g_win.hwnd)
        return;
    if (kind == SIDE_PANEL_MIXER) {
        sessions().refresh();
        g_win.track_sig = track_sig();
    }
    SetTimer(g_win.hwnd, kTimerLevels, 33, nullptr);
    SetTimer(g_win.hwnd, kTimerVolumes, 20, nullptr);
    redraw();
}

void side_panel_close()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
}

void side_panel_show()
{
    if (g_win.hwnd && !IsWindowVisible(g_win.hwnd))
        ShowWindow(g_win.hwnd, SW_SHOWNA);
}

void side_panel_set_theme(const Theme& theme)
{
    g_win.theme = theme;
    redraw();
}

void side_panel_set_scale(float scale)
{
    if (!(scale > 0.0f))
        return;
    if (std::fabs(scale - g_win.scale) < 0.001f)
        return;
    g_win.scale = scale;
    if (g_win.hwnd) {
        RECT client;
        GetClientRect(g_win.hwnd, &client);
        layout_side_height(client.bottom);
        create_fonts();
        redraw();
    }
}

void side_panel_set_bounds(int x, int y, int w, int h)
{
    if (g_win.hwnd) {
        SetWindowPos(g_win.hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        layout_side_height(h);
        redraw();
    }
}

void side_panel_shutdown()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
    delete g_sessions;
    g_sessions = nullptr;
}
