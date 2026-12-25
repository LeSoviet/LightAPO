#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "audio_recorder.h"
#include "recorder_setup_window.h"
#include "ui_text.h"

static const int kWinW = 560;
static const int kWinH = 436;
static const int kCardY = 78;
static const int kCardX = 16;
static const int kRowX = 28;
static const int kRowPitch = 50;
static const int kLabelX = 44;
static const int kRowCount = 4;

enum {
    kNone = 0,
    kClose = 1,
    kSource0 = 10,
    kSource1 = 11,
    kSource2 = 12,
    kApp = 20,
    kAuto = 21,
    kEq = 22,
    kMp3 = 30,
    kMp4 = 31,
    kAppsBase = 100,
    kAppNone = 1
};

static const char* const kRowLabels[kRowCount] = {
    "Application audio",
    "Auto-level mic + stereo mix",
    "Apply EQ",
    "Output format"
};

static const char* const kRowDescs[kRowCount] = {
    "Use one app instead of the stereo mix.",
    "Balance the microphone against the stereo mix.",
    "Record stereo mix after the equalizer (post-EQ loopback).",
    "MP3 plays everywhere; MP4 adds AAC + a black frame for X."
};

struct SetupWindowState {
    HWND hwnd = nullptr;
    bool embedded = false;
    int hover = kNone;
    int pressed = kNone;
    bool recording = false;
    int source = -1;
    bool auto_level = false;
    bool stereo_eq = false;
    bool mp4 = false;
    std::string app_exe;
    std::string status;
};

static SetupWindowState g_setup;
static RecorderSetupHost g_host;

static int setup_px(float v)
{
    return (int)std::lround(v * *g_host.scale);
}

static int win_w() { return g_setup.embedded ? 960 : kWinW; }
static int win_h() { return g_setup.embedded ? 824 : kWinH; }
static int row_right() { return win_w() - 28; }
static int switch_x() { return win_w() - 80; }
static int app_l() { return win_w() - 280; }
static int out_l() { return win_w() - 196; }
static int close_l() { return g_setup.embedded ? 848 : 464; }
static int close_r() { return g_setup.embedded ? 928 : 528; }
static int rows_start() { return g_setup.embedded ? 174 : 194; }
static int card_bottom() { return g_setup.embedded ? 790 : (rows_start() + kRowCount * kRowPitch); }
static int footer_y() { return g_setup.embedded ? 796 : (rows_start() + kRowCount * kRowPitch + 12); }
static int row_y(int index) { return rows_start() + index * kRowPitch; }

static void source_seg_rect(int* l, int* t, int* r, int* b)
{
    const int st = kCardY + 4;
    if (g_setup.embedded) {
        *l = win_w() - 524;
        *r = win_w() - 44;
        *t = st + 30;
        *b = st + 66;
    } else {
        *l = 44;
        *r = win_w() - 44;
        *t = st + 72;
        *b = st + 108;
    }
}

static bool point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x < r && y >= t && y < b;
}

static std::wstring wide_from_utf8(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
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

static void text(HDC dc, const std::string& s, int x, int y, int w, int h, UINT fmt,
                 HFONT font, COLORREF color)
{
    g_host.draw_text(dc, s, x, y, w, h, fmt, font, color);
}

static void draw_switch(HDC dc, int x, int y, bool on, bool disabled)
{
    const Theme& t = *g_host.theme;
    COLORREF track = disabled ? t.track : (on ? t.accent : t.track);
    COLORREF border = disabled ? t.control_border : (on ? t.accent : t.control_border);
    g_host.fill_round(dc, (float)x, (float)y, (float)(x + 40), (float)(y + 20), 10, track,
                      &border);
    float cx = (on && !disabled) ? (float)(x + 30) : (float)(x + 10);
    float cy = (float)(y + 10);
    g_host.fill_round(dc, cx - 6, cy - 6, cx + 6, cy + 6, 6, RGB(255, 255, 255), nullptr);
}

static const int kSourceWeights[3] = { 30, 30, 40 };

static void draw_segmented(HDC dc, int l, int top, int r, int bottom, int count, int selected,
                           const char* const* labels, const int* weights, int hover, int pressed,
                           bool disabled)
{
    const Theme& theme = *g_host.theme;
    g_host.fill_round(dc, (float)l, (float)top, (float)r, (float)bottom, 4, theme.control,
                      &theme.control_border);
    const int inner_l = l + 2, inner_r = r - 2;
    const int total_w = inner_r - inner_l;
    int weight_sum = count;
    if (weights) {
        weight_sum = 0;
        for (int i = 0; i < count; i++)
            weight_sum += weights[i];
    }
    for (int i = 0; i < count; i++) {
        int before = i, after = i + 1;
        if (weights) {
            before = 0;
            for (int j = 0; j < i; j++)
                before += weights[j];
            after = before + weights[i];
        }
        const int sl = inner_l + total_w * before / weight_sum;
        const int sr = i == count - 1 ? inner_r : inner_l + total_w * after / weight_sum;
        const bool is_sel = selected == i;
        const bool hot = !disabled && (hover == i || pressed == i);
        if (is_sel) {
            COLORREF fill = (pressed == i) ? shade_color(theme.accent, 0.82f) : theme.accent;
            if (disabled)
                fill = theme.text2;
            g_host.fill_round(dc, (float)sl, (float)(top + 2), (float)sr, (float)(bottom - 2), 3,
                              fill, &fill);
        } else if (hot) {
            g_host.fill_round(dc, (float)sl, (float)(top + 2), (float)sr, (float)(bottom - 2), 3,
                              theme.control_hover, nullptr);
        }
        COLORREF color = is_sel ? theme.on_accent : (disabled ? theme.text2 : theme.text);
        if (disabled && is_sel)
            color = RGB(255, 255, 255);
        text(dc, labels[i], sl, top + 2, sr - sl, bottom - top - 4,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE, *g_host.button_font, color);
    }
}

static void paint_setup_window(HDC dc)
{
    const Theme& t = *g_host.theme;
    const int ww = win_w();
    const bool rec = g_setup.recording;
    RECT all = { 0, 0, setup_px((float)ww), setup_px((float)win_h()) };
    HBRUSH bg = CreateSolidBrush(t.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    g_host.fill_round(dc, 16, 6, (float)(ww - 16), 70, 8, t.card, &t.card_border);
    text(dc, "Recorder setup", 32, 8, 400, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
         *g_host.header_font, t.text);
    text(dc, "Recording source, EQ and output format.", 32, 42, 410, 16,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host.small_font, t.text2);
    g_host.draw_plain_button(dc, close_l(), 23, close_r(), 53, "Close", g_setup.hover == kClose,
                             g_setup.pressed == kClose, false);
    g_host.fill_round(dc, (float)kCardX, (float)kCardY, (float)(ww - kCardX),
                      (float)card_bottom(), 8, t.card, &t.card_border);

    const int source = g_host.get_source ? g_host.get_source() : 0;
    const bool auto_level = g_host.get_auto_level && g_host.get_auto_level();
    const bool stereo_eq = g_host.get_stereo_eq && g_host.get_stereo_eq();
    const bool mp4 = g_host.get_output_mp4 && g_host.get_output_mp4();
    std::string app_exe = recorder_app_exe();
    std::string app_name = recorder_app_name();
    std::string app_value = app_exe.empty() ? "None (use source above)"
                           : (app_name.empty() ? "Application audio" : app_name);

    // Source block, matching the Settings "Preset contents" card hierarchy.
    const int st = kCardY + 4;
    int seg_l = 0, seg_t = 0, seg_r = 0, seg_b = 0;
    source_seg_rect(&seg_l, &seg_t, &seg_r, &seg_b);
    const int src_w = (g_setup.embedded ? seg_l : ww - 44) - kLabelX - 12;
    text(dc, "Source", kLabelX, st + 8, src_w, 16, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
         *g_host.small_font, t.text2);
    text(dc, "Choose what the recorder captures.", kLabelX, st + 24, src_w, 22,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host.font, t.text);
    text(dc, "Stereo mix, Microphone or both.", kLabelX, st + 48, src_w, 16,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host.small_font, t.text2);
    static const char* const kSourceLabels[3] = { "Stereo mix", "Microphone",
                                                   "Stereo mix + Microphone" };
    const int source_index = source == RECORDER_SOURCE_MIC ? 1
                           : source == RECORDER_SOURCE_BOTH ? 2 : 0;
    int source_hover = -1, source_pressed = -1;
    for (int i = 0; i < 3; i++) {
        if (g_setup.hover == kSource0 + i)
            source_hover = i;
        if (g_setup.pressed == kSource0 + i)
            source_pressed = i;
    }
    draw_segmented(dc, seg_l, seg_t, seg_r, seg_b, 3, source_index, kSourceLabels,
                   kSourceWeights, source_hover, source_pressed, rec);

    for (int i = 0; i < kRowCount; i++) {
        const int ry = row_y(i);
        int id = kNone;
        if (i == 0)
            id = kApp;
        else if (i == 1)
            id = kAuto;
        else if (i == 2)
            id = kEq;
        bool row_hot = id != kNone && !rec &&
                       (g_setup.hover == id || g_setup.pressed == id);
        if (row_hot)
            g_host.fill_round(dc, (float)kRowX, (float)(ry + 2), (float)row_right(),
                              (float)(ry + kRowPitch - 2), 6, t.control_hover, nullptr);

        int text_w = switch_x() - kLabelX - 16;
        if (i == 0)
            text_w = app_l() - kLabelX - 12;
        else if (i == 3)
            text_w = out_l() - kLabelX - 12;
        text(dc, kRowLabels[i], kLabelX, ry + 7, text_w, 20,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host.font, rec ? t.text2 : t.text);
        text(dc, kRowDescs[i], kLabelX, ry + 27, text_w, 18,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, *g_host.small_font,
             t.text2);

        if (i == 0) {
            const bool hot = !rec && (g_setup.hover == kApp || g_setup.pressed == kApp);
            COLORREF fill = g_setup.pressed == kApp && hot ? t.control_pressed
                            : hot ? t.control_hover : t.control;
            g_host.fill_round(dc, (float)app_l(), (float)(ry + 10), (float)(ww - 40),
                              (float)(ry + 40), 4, fill, &t.control_border);
            text(dc, app_value, app_l() + 12, ry + 10, ww - 40 - app_l() - 40, 30,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, *g_host.font,
                 rec ? t.text2 : (app_exe.empty() ? t.text2 : t.text));
            text(dc, "\xEE\x9C\x8D", ww - 68, ry + 10, 20, 30,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE, *g_host.icon_font, t.text2);
        } else if (i == 1) {
            draw_switch(dc, switch_x(), ry + 18, auto_level, rec);
        } else if (i == 2) {
            draw_switch(dc, switch_x(), ry + 18, stereo_eq, rec);
        } else {
            static const char* const kOutLabels[2] = { "MP3", "MP4" };
            int out_hover = -1, out_pressed = -1;
            if (g_setup.hover == kMp3) out_hover = 0;
            if (g_setup.hover == kMp4) out_hover = 1;
            if (g_setup.pressed == kMp3) out_pressed = 0;
            if (g_setup.pressed == kMp4) out_pressed = 1;
            draw_segmented(dc, out_l(), ry + 10, ww - 40, ry + 40, 2, mp4 ? 1 : 0, kOutLabels,
                           nullptr, out_hover, out_pressed, rec);
        }

        if (i < kRowCount - 1)
            g_host.fill_round(dc, (float)kLabelX, (float)(ry + kRowPitch - 1),
                              (float)(ww - 40), (float)(ry + kRowPitch), 0, t.card_border,
                              nullptr);
    }

    const char* status = g_host.status ? g_host.status() : nullptr;
    bool has_status = status && status[0];
    text(dc, has_status ? status : "Changes apply to the next recording.", 28, footer_y(), ww - 56,
         18, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
         has_status ? *g_host.small_bold_font : *g_host.small_font,
         has_status ? t.accent : t.text2);
}

static int item_at(int x, int y)
{
    if (point_in(x, y, close_l(), 23, close_r(), 53))
        return kClose;
    if (g_setup.recording || recorder_is_recording())
        return kNone;
    int seg_l = 0, seg_t = 0, seg_r = 0, seg_b = 0;
    source_seg_rect(&seg_l, &seg_t, &seg_r, &seg_b);
    const int inner_l = seg_l + 2, inner_r = seg_r - 2;
    const int total_w = inner_r - inner_l;
    for (int i = 0; i < 3; i++) {
        int before = 0;
        for (int j = 0; j < i; j++)
            before += kSourceWeights[j];
        int after = before + kSourceWeights[i];
        int sl = inner_l + total_w * before / 100;
        int sr = i == 2 ? inner_r : inner_l + total_w * after / 100;
        if (point_in(x, y, sl, seg_t + 2, sr, seg_b - 2))
            return kSource0 + i;
    }
    for (int i = 0; i <= 2; i++) {
        int ry = row_y(i);
        if (!point_in(x, y, kRowX, ry, row_right(), ry + kRowPitch))
            continue;
        if (i == 0)
            return kApp;
        if (i == 1)
            return kAuto;
        return kEq;
    }
    const int ry = row_y(3);
    const int out_l_x = out_l() + 2;
    const int out_r_x = win_w() - 40 - 2;
    const int mid = (out_l_x + out_r_x) / 2;
    if (point_in(x, y, out_l_x, ry + 12, mid, ry + 38))
        return kMp3;
    if (point_in(x, y, mid, ry + 12, out_r_x, ry + 38))
        return kMp4;
    return kNone;
}

static ULONGLONG g_setup_menu_closed_tick = 0;

static int anchored_menu(HWND hwnd, HMENU menu, int l, int t, int r, int b)
{
    if (!menu)
        return 0;
    if (g_setup_menu_closed_tick != 0 &&
        GetTickCount64() - g_setup_menu_closed_tick < 250)
        return 0;
    POINT top_left = { setup_px((float)l), setup_px((float)t) };
    POINT bottom_left = { setup_px((float)l), setup_px((float)b) };
    ClientToScreen(hwnd, &top_left);
    ClientToScreen(hwnd, &bottom_left);

    int item_h = GetSystemMetrics(SM_CYMENU);
    if (item_h <= 0)
        item_h = 20;
    int count = GetMenuItemCount(menu);
    if (count < 1)
        count = 1;
    int menu_w = setup_px((float)(r - l));
    int menu_h = item_h * count + 8;
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        HFONT font = CreateFontIndirectW(&ncm.lfMenuFont);
        if (font) {
            HDC dc = GetDC(hwnd);
            HGDIOBJ old = SelectObject(dc, font);
            int text_w = 0;
            for (int i = 0; i < count; i++) {
                wchar_t buf[256] = {};
                if (GetMenuStringW(menu, i, buf, 256, MF_BYPOSITION) > 0) {
                    SIZE sz{};
                    if (GetTextExtentPoint32W(dc, buf, lstrlenW(buf), &sz) && sz.cx > text_w)
                        text_w = sz.cx;
                }
            }
            SelectObject(dc, old);
            DeleteObject(font);
            ReleaseDC(hwnd, dc);
            if (text_w > 0)
                menu_w = text_w + GetSystemMetrics(SM_CXMENUCHECK) + 32;
        }
    }

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    HMONITOR monitor = MonitorFromPoint(bottom_left, MONITOR_DEFAULTTONEAREST);
    if (monitor && GetMonitorInfoW(monitor, &mi))
        work = mi.rcWork;
    int gap = setup_px(8.0f);
    POINT pt = { bottom_left.x, bottom_left.y + gap };
    if (pt.x + menu_w > work.right)
        pt.x = work.right - menu_w;
    if (pt.x < work.left)
        pt.x = work.left;
    if (pt.y + menu_h > work.bottom) {
        pt.y = top_left.y - gap - menu_h;
        if (pt.y < work.top)
            pt.y = work.top;
    }
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD |
                                            TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, nullptr);
    g_setup_menu_closed_tick = GetTickCount64();
    PostMessageA(hwnd, WM_NULL, 0, 0);
    return cmd;
}

static void open_app_menu(HWND hwnd)
{
    if (recorder_is_recording())
        return;
    std::vector<RecorderAppInfo> apps;
    recorder_list_apps(&apps);
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const std::string current = recorder_app_exe();
    AppendMenuW(menu, MF_STRING | (current.empty() ? MF_CHECKED : 0), kAppNone,
                L"None (use source above)");
    if (!apps.empty())
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < apps.size(); i++) {
        std::wstring label = wide_from_utf8(apps[i].name);
        if (label.empty())
            label = wide_from_utf8(apps[i].exe);
        UINT flags = MF_STRING;
        if (!current.empty() && apps[i].exe == current)
            flags |= MF_CHECKED;
        AppendMenuW(menu, flags, kAppsBase + (int)i, label.c_str());
    }
    if (apps.empty())
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"No applications playing audio");
    const int ry = row_y(0);
    int cmd = anchored_menu(hwnd, menu, app_l(), ry + 10, win_w() - 40, ry + 40);
    DestroyMenu(menu);
    if (cmd == kAppNone && g_host.set_app) {
        g_host.set_app(std::string(), std::string());
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd >= kAppsBase && cmd < kAppsBase + (int)apps.size() && g_host.set_app) {
        const RecorderAppInfo& app = apps[(size_t)(cmd - kAppsBase)];
        g_host.set_app(app.exe, app.name);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static void activate(int id)
{
    if (id == kClose)
        return;
    if (recorder_is_recording())
        return;
    if (id >= kSource0 && id <= kSource2) {
        static const int kSources[3] = { RECORDER_SOURCE_STEREO, RECORDER_SOURCE_MIC,
                                         RECORDER_SOURCE_BOTH };
        if (g_host.set_source)
            g_host.set_source(kSources[id - kSource0]);
    } else if (id == kAuto) {
        if (g_host.toggle_auto_level)
            g_host.toggle_auto_level();
    } else if (id == kEq) {
        if (g_host.toggle_stereo_eq)
            g_host.toggle_stereo_eq();
    } else if (id == kMp3 || id == kMp4) {
        bool want_mp4 = id == kMp4;
        bool cur = g_host.get_output_mp4 && g_host.get_output_mp4();
        if (cur != want_mp4 && g_host.toggle_output_mp4)
            g_host.toggle_output_mp4();
    }
}

static void sync_cached_state(HWND hwnd)
{
    bool changed = false;
    bool rec = recorder_is_recording();
    if (rec != g_setup.recording) {
        g_setup.recording = rec;
        changed = true;
    }
    if (g_host.get_source) {
        int source = g_host.get_source();
        if (source != g_setup.source) {
            g_setup.source = source;
            changed = true;
        }
    }
    if (g_host.get_auto_level) {
        bool v = g_host.get_auto_level();
        if (v != g_setup.auto_level) {
            g_setup.auto_level = v;
            changed = true;
        }
    }
    if (g_host.get_stereo_eq) {
        bool v = g_host.get_stereo_eq();
        if (v != g_setup.stereo_eq) {
            g_setup.stereo_eq = v;
            changed = true;
        }
    }
    if (g_host.get_output_mp4) {
        bool v = g_host.get_output_mp4();
        if (v != g_setup.mp4) {
            g_setup.mp4 = v;
            changed = true;
        }
    }
    std::string app = recorder_app_exe();
    if (app != g_setup.app_exe) {
        g_setup.app_exe = app;
        changed = true;
    }
    const char* status = g_host.status ? g_host.status() : "";
    std::string st = status ? status : "";
    if (st != g_setup.status) {
        g_setup.status = st;
        changed = true;
    }
    if (changed)
        InvalidateRect(hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK setup_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        IntersectClipRect(mem, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right,
                          ps.rcPaint.bottom);
        ui_text_set_clip(&ps.rcPaint);
        paint_setup_window(mem);
        ui_text_set_clip(nullptr);
        BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
               ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top,
               SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1)
            sync_cached_state(hwnd);
        return 0;
    case WM_MOUSEMOVE: {
        int x = (int)std::lround((short)LOWORD(lp) / *g_host.scale);
        int y = (int)std::lround((short)HIWORD(lp) / *g_host.scale);
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        int h = item_at(x, y);
        if (g_setup.pressed != kNone && h != g_setup.pressed)
            h = kNone;
        if (h != g_setup.hover) {
            g_setup.hover = h;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_setup.hover = kNone;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = (int)std::lround((short)LOWORD(lp) / *g_host.scale);
        int y = (int)std::lround((short)HIWORD(lp) / *g_host.scale);
        int id = item_at(x, y);
        if (id != kNone) {
            g_setup.pressed = id;
            g_setup.hover = id;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = (int)std::lround((short)LOWORD(lp) / *g_host.scale);
        int y = (int)std::lround((short)HIWORD(lp) / *g_host.scale);
        int id = g_setup.pressed;
        g_setup.pressed = kNone;
        bool click = id != kNone && item_at(x, y) == id;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (click && id == kClose) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (click && id == kApp)
            open_app_menu(hwnd);
        else if (click)
            activate(id);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_setup.pressed = kNone;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(hwnd);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_setup.hwnd = nullptr;
        g_setup.embedded = false;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void open_recorder_setup_window(HWND owner, const RecorderSetupHost& host)
{
    g_host = host;
    const bool embedded = host.embedded_windows && owner && IsWindowVisible(owner);
    if (g_setup.hwnd && IsWindow(g_setup.hwnd)) {
        if (g_setup.embedded) {
            SetWindowPos(g_setup.hwnd, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetFocus(g_setup.hwnd);
        } else {
            ShowWindow(g_setup.hwnd, SW_SHOW);
            SetForegroundWindow(g_setup.hwnd);
        }
        sync_cached_state(g_setup.hwnd);
        InvalidateRect(g_setup.hwnd, nullptr, FALSE);
        return;
    }
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSA wc;
        std::memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = setup_proc;
        wc.hInstance = inst;
        wc.hIcon = g_host.icon_big ? g_host.icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPORecorderSetup";
        if (!RegisterClassA(&wc))
            return;
        registered = true;
    }
    HWND dlg = nullptr;
    if (embedded) {
        RECT client;
        GetClientRect(owner, &client);
        dlg = CreateWindowExA(0, "LightAPORecorderSetup", "LightAPO - Recorder setup",
                              WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, client.right,
                              client.bottom, owner, nullptr, inst, nullptr);
    } else {
        DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
        RECT rc = { 0, 0, setup_px((float)kWinW), setup_px((float)kWinH) };
        AdjustWindowRect(&rc, style, FALSE);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int x, y;
        RECT wr;
        if (owner && IsWindowVisible(owner) && GetWindowRect(owner, &wr)) {
            x = wr.left + (wr.right - wr.left - w) / 2;
            y = wr.top + (wr.bottom - wr.top - h) / 2;
        } else {
            RECT work;
            SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
            x = work.left + (work.right - work.left - w) / 2;
            y = work.top + (work.bottom - work.top - h) / 2;
        }
        dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "LightAPORecorderSetup",
                              "LightAPO - Recorder setup", style, x, y, w, h, owner, nullptr,
                              inst, nullptr);
    }
    if (!dlg)
        return;
    g_setup.hwnd = dlg;
    g_setup.embedded = embedded;
    g_setup.hover = kNone;
    g_setup.pressed = kNone;
    g_setup.source = -1;
    g_setup.status.clear();
    if (!embedded) {
        if (g_host.icon_big)
            SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)g_host.icon_big);
        if (g_host.icon_small)
            SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)g_host.icon_small);
        if (g_host.style_title_bar)
            g_host.style_title_bar(dlg);
    }
    if (embedded)
        SetWindowPos(dlg, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(dlg, SW_SHOW);
    if (embedded)
        SetFocus(dlg);
    else
        SetForegroundWindow(dlg);
    SetTimer(dlg, 1, 200, nullptr);
    sync_cached_state(dlg);
    UpdateWindow(dlg);
}

void recorder_setup_refresh()
{
    if (g_setup.hwnd && IsWindow(g_setup.hwnd))
        InvalidateRect(g_setup.hwnd, nullptr, FALSE);
}

bool recorder_setup_is_open()
{
    return g_setup.hwnd && IsWindow(g_setup.hwnd);
}

HWND recorder_setup_window_hwnd()
{
    return g_setup.embedded ? g_setup.hwnd : nullptr;
}
