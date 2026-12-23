#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "audio_recorder.h"
#include "config_format.h"
#include "presets_logic.h"
#include "right_panel.h"
#include "recordings_window_logic.h"
#include "ui_debug.h"
#include "ui_text.h"

static const int kSideW = kRightPanelLogicalW;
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

// Presets layout. Card sizes/positions are runtime values grown by
// layout_right_height() when the window has more vertical space (maximized).
static const int kProfilesY = 66;
static int kProfilesH = 278;
static const int kProfilesListY = 104;
static const int kRightPresetRowH = 32;
static const int kPresetPitch = 36;
static int kProfilesVisible = 6;
static int kHistoryY = 354;
static int kHistoryH = 252;
static const int kHistoryListY = 392;
static int kHistoryVisible = 5;
static int kActionsY = 616;
static const int kActionsH = 196;
static const int kBtnSaveL = 32, kBtnSaveW = 180, kBtnH = 28;
static const int kBtnSaveAsL = 228;
static int kBtnSaveT = 654;
static int kBtnRenameT = 690;

// Recordings layout.
static const int kRecCardY = 66;
static int kRecCardH = 682;
static const int kRecListY = 106;
static const int kRecRowX = 24;
static const int kRecRowW = 384;
static const int kRecRowH = 56;
static const int kRecPitch = 60;
static int kRecVisible = 10;
static int kStatusY = 758;
static const int kStatusH = 54;

static const UINT_PTR kTimerTick = 1;

enum Control {
    kNone = 0,
    kClose,
    kProfileRow,
    kHistoryRow,
    kPresetSave,
    kPresetSaveAs,
    kPresetRename,
    kPresetDelete,
    kRecCopy,
    kRecPlay
};

struct Hit {
    int control = kNone;
    int index = -1;
    bool operator==(const Hit& o) const { return control == o.control && index == o.index; }
};

struct RightPanelWindow {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    RightPanelKind kind = RIGHT_PANEL_NONE;
    RightPanelHost host;
    Theme theme;
    float scale = 1.0f;
    HFONT font = nullptr;
    HFONT small_font = nullptr;
    HFONT small_bold_font = nullptr;
    HFONT title_font = nullptr;
    HFONT section_font = nullptr;
    HFONT button_font = nullptr;
    bool stale = true;
    HBITMAP background = nullptr;
    SIZE background_size = {};
    std::vector<PresetListRow> profile_rows;
    std::vector<PresetHistoryEntry> history;
    std::vector<RecordingEntry> items;
    int profile_scroll = 0;
    int history_scroll = 0;
    int rec_scroll = 0;
    Hit hover;
    Hit pressed;
    std::string status;
    int copied = -1;
    bool playing = false;
    std::wstring playing_path;
    std::string sig;
    int timer_ticks = 0;
};

static RightPanelWindow g_win;

// Recompute the runtime layout for the current client height (physical px):
// extra space is split between the Profiles and History lists, and the
// Recordings list shows more rows.
static void layout_right_height(int client_h)
{
    const int logical_h = (int)std::lround(client_h / g_win.scale);
    const int extra = std::max(0, logical_h - kSideH);
    kProfilesH = 278 + extra / 2;
    kProfilesVisible = std::max(6, (kProfilesH - (kProfilesListY - kProfilesY) - 12) / kPresetPitch);
    kHistoryY = kProfilesY + kProfilesH + 10;
    kHistoryH = 252 + extra - extra / 2;
    kHistoryVisible = std::max(5, (kHistoryH - (kHistoryListY - kHistoryY) - 12) / kPresetPitch);
    kActionsY = kHistoryY + kHistoryH + 10;
    kBtnSaveT = kActionsY + 38;
    kBtnRenameT = kActionsY + 74;
    kRecCardH = 682 + extra;
    kRecVisible = std::max(10, (kRecCardH - (kRecListY - kRecCardY) - 16) / kRecPitch);
    kStatusY = kRecCardY + kRecCardH + 10;
    g_win.profile_scroll = preset_clamp_scroll((int)g_win.profile_rows.size(), g_win.profile_scroll);
    g_win.history_scroll = preset_clamp_scroll((int)g_win.history.size(), g_win.history_scroll);
    g_win.rec_scroll = std::max(0, std::min(g_win.rec_scroll,
                                            std::max(0, (int)g_win.items.size() - kRecVisible)));
}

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

static std::string utf8_from_wide(const std::wstring& s)
{
    if (s.empty())
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring fmt(const wchar_t* format, double value)
{
    wchar_t buf[48];
    swprintf_s(buf, format, value);
    return buf;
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

static void button(HDC dc, int x, int y, int w, int h, const wchar_t* label, bool on,
                   COLORREF on_color, bool hot, bool enabled = true, bool pressed = false)
{
    const Theme& t = g_win.theme;
    COLORREF fill = t.control;
    if (!enabled)
        fill = t.control;
    else if (on)
        fill = pressed ? shade_color(on_color, 0.82f)
                        : hot ? shade_color(on_color, 1.10f) : on_color;
    else
        fill = pressed ? t.control_pressed : hot ? t.control_hover : t.control;
    const COLORREF edge = on ? shade_color(on_color, 0.78f) : t.control_border;
    box(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 4, fill, &edge);
    text(dc, label, x, y, w, h, DT_CENTER, g_win.button_font,
         !enabled ? t.text2 : on ? ink_on(fill) : t.text);
}

static bool is_over(int control, int index = -1)
{
    return g_win.hover.control == control && g_win.hover.index == index;
}

static bool is_pressed(int control, int index = -1)
{
    return g_win.pressed.control == control && g_win.pressed.index == index;
}

static void redraw()
{
    g_win.stale = true;
    if (g_win.hwnd)
        InvalidateRect(g_win.hwnd, nullptr, FALSE);
}

// ---- Data refresh -----------------------------------------------------------

static void refresh_presets()
{
    PresetsHost& h = g_win.host.presets;
    if (!h.profiles || !h.profile)
        return;
    scan_profile_dir();
    if (h.history_files)
        list_history_files(*h.profile);
    g_win.profile_rows = build_preset_rows(*h.profiles, presets_user_flags());
    g_win.history = h.history_files
        ? build_preset_history(*h.profile, *h.history_files) : std::vector<PresetHistoryEntry>();
    g_win.profile_scroll = preset_clamp_scroll((int)g_win.profile_rows.size(), g_win.profile_scroll);
    g_win.history_scroll = preset_clamp_scroll((int)g_win.history.size(), g_win.history_scroll);
}

static std::string preset_sig()
{
    std::string s;
    const PresetsHost& h = g_win.host.presets;
    if (h.profile)
        s += *h.profile;
    if (h.unsaved)
        s += (*h.unsaved ? "*" : "-");
    for (const PresetListRow& r : g_win.profile_rows) {
        s += r.header ? "H:" : "P:";
        s += r.label;
        s += ";";
    }
    for (const PresetHistoryEntry& e : g_win.history) {
        s += e.label;
        s += ";";
    }
    return s;
}

static void load_recordings_list()
{
    g_win.items.clear();
    g_win.copied = -1;
    std::wstring folder = recorder_save_folder_wide();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder + L"\\*.mp3").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!recording_list_should_add((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0))
                continue;
            RecordingEntry e;
            e.path = folder + L"\\" + fd.cFileName;
            e.name = utf8_from_wide(fd.cFileName);
            e.mtime = recording_filetime(fd.ftLastWriteTime.dwHighDateTime,
                                         fd.ftLastWriteTime.dwLowDateTime);
            FILETIME local;
            FileTimeToLocalFileTime(&fd.ftLastWriteTime, &local);
            SYSTEMTIME st;
            FileTimeToSystemTime(&local, &st);
            ULONGLONG size = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            char sizebuf[32];
            if (size >= 1024ULL * 1024ULL)
                snprintf(sizebuf, sizeof(sizebuf), "%.1f MB", (double)size / (1024.0 * 1024.0));
            else
                snprintf(sizebuf, sizeof(sizebuf), "%.0f KB", (double)size / 1024.0);
            char meta[128];
            snprintf(meta, sizeof(meta), "%04u-%02u-%02u %02u:%02u  -  %s",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, sizebuf);
            e.meta = meta;
            g_win.items.push_back(e);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    sort_recordings(g_win.items);
    int max_scroll = std::max(0, (int)g_win.items.size() - kRecVisible);
    g_win.rec_scroll = std::max(0, std::min(g_win.rec_scroll, max_scroll));
}

static std::string rec_sig()
{
    std::string s;
    for (const RecordingEntry& e : g_win.items) {
        s += e.name;
        s += "|";
        s += std::to_string(e.mtime);
        s += ";";
    }
    return s;
}

static void stop_playback()
{
    if (g_win.playing) {
        mciSendStringW(L"stop recplay", nullptr, 0, nullptr);
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
        g_win.playing = false;
        g_win.playing_path.clear();
    }
}

static bool start_playback(const std::wstring& path)
{
    stop_playback();
    std::wstring open = L"open \"" + path + L"\" type mpegvideo alias recplay";
    if (mciSendStringW(open.c_str(), nullptr, 0, nullptr) != 0) {
        std::wstring fallback = L"open \"" + path + L"\" alias recplay";
        if (mciSendStringW(fallback.c_str(), nullptr, 0, nullptr) != 0)
            return false;
    }
    if (mciSendStringW(L"play recplay", nullptr, 0, nullptr) != 0) {
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
        return false;
    }
    g_win.playing = true;
    g_win.playing_path = path;
    return true;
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

static void paint_header(HDC dc, const wchar_t* title)
{
    const Theme& t = g_win.theme;
    box(dc, (float)kCardX, (float)kHeaderY, (float)kCardR, (float)(kHeaderY + kHeaderH), 8,
        t.card, &t.card_border);
    text(dc, title, kCardX + 16, kHeaderY, 240, kHeaderH, DT_LEFT, g_win.title_font, t.text);
    draw_close_button(dc);
}

static void paint_presets(HDC dc)
{
    const Theme& t = g_win.theme;
    const PresetsHost& h = g_win.host.presets;
    paint_header(dc, L"Presets");

    box(dc, (float)kCardX, (float)kProfilesY, (float)kCardR, (float)(kProfilesY + kProfilesH), 8,
        t.card, &t.card_border);
    const int pcount = h.profiles ? (int)h.profiles->size() : 0;
    const int hcount = (int)g_win.history.size();
    const std::string active = h.profile ? *h.profile : std::string();
    box(dc, (float)(kCardX + 12), (float)(kProfilesY + 12), (float)(kCardX + 16),
        (float)(kProfilesY + 26), 2, t.accent);
    text(dc, L"Profiles (" + std::to_wstring(pcount) + L")", kCardX + 24, kProfilesY + 6, 220, 24,
         DT_LEFT, g_win.section_font, t.text);
    text(dc, L"Click to apply", kCardX + 244, kProfilesY + 6, kCardW - 260, 24, DT_RIGHT,
         g_win.small_font, t.text2);
    int row_count = (int)g_win.profile_rows.size();
    if (row_count == 0) {
        text(dc, L"No presets found.", kCardX + 16, kProfilesY + 60, kCardW - 32, 40, DT_CENTER,
             g_win.font, t.text2);
    }
    for (int slot = 0; slot < kProfilesVisible; slot++) {
        int idx = g_win.profile_scroll + slot;
        if (idx >= row_count)
            break;
        int y = kProfilesListY + slot * kPresetPitch;
        const PresetListRow& row = g_win.profile_rows[(size_t)idx];
        if (row.header) {
            text(dc, wide_from_utf8(row.label), kCardX + 16, y, kCardW - 32, kRightPresetRowH,
                 DT_LEFT, g_win.small_bold_font, t.text2);
            continue;
        }
        bool current = row.label == active;
        bool hot = is_over(kProfileRow, idx) || is_pressed(kProfileRow, idx);
        COLORREF fillc = is_pressed(kProfileRow, idx) ? t.control_pressed
                         : hot ? t.control_hover : current ? t.control_hover : t.control;
        box(dc, 24.0f, (float)y, 408.0f, (float)(y + kRightPresetRowH), 6, fillc, &t.control_border);
        if (current)
            box(dc, 24.0f, (float)y, 28.0f, (float)(y + kRightPresetRowH), 2, t.accent);
        std::string label = row.label;
        if (current && h.unsaved && *h.unsaved)
            label += " *";
        text(dc, wide_from_utf8(label), 40, y, 356, kRightPresetRowH, DT_LEFT, g_win.font, t.text);
    }
    if (row_count > kProfilesVisible) {
        int max_scroll = row_count - kProfilesVisible;
        int thumb_h = std::max(24, (kProfilesListY + kProfilesVisible * kPresetPitch - kProfilesListY) *
                                 kProfilesVisible / row_count);
        int thumb_y = kProfilesListY + (kProfilesVisible * kPresetPitch - thumb_h) *
                      g_win.profile_scroll / std::max(max_scroll, 1);
        box(dc, 412.0f, (float)kProfilesListY, 416.0f,
            (float)(kProfilesListY + kProfilesVisible * kPresetPitch), 2, t.track);
        box(dc, 412.0f, (float)thumb_y, 416.0f, (float)(thumb_y + thumb_h), 2, t.text2);
    }

    box(dc, (float)kCardX, (float)kHistoryY, (float)kCardR, (float)(kHistoryY + kHistoryH), 8,
        t.card, &t.card_border);
    std::wstring history_title = L"History";
    if (!active.empty())
        history_title = L"History - " + wide_from_utf8(active);
    history_title += L" (" + std::to_wstring(hcount) + L")";
    box(dc, (float)(kCardX + 12), (float)(kHistoryY + 12), (float)(kCardX + 16),
        (float)(kHistoryY + 26), 2, t.accent);
    text(dc, history_title, kCardX + 24, kHistoryY + 6, kCardW - 40, 24, DT_LEFT,
         g_win.section_font, t.text);
    if (hcount == 0) {
        text(dc, L"No history snapshots for this preset.", kCardX + 16, kHistoryY + 50,
             kCardW - 32, 40, DT_CENTER, g_win.small_font, t.text2);
    }
    for (int slot = 0; slot < kHistoryVisible; slot++) {
        int idx = g_win.history_scroll + slot;
        if (idx >= hcount)
            break;
        int y = kHistoryListY + slot * kPresetPitch;
        bool hot = is_over(kHistoryRow, idx) || is_pressed(kHistoryRow, idx);
        COLORREF fillc = is_pressed(kHistoryRow, idx) ? t.control_pressed
                         : hot ? t.control_hover : t.control;
        box(dc, 24.0f, (float)y, 408.0f, (float)(y + kRightPresetRowH), 6, fillc, &t.control_border);
        text(dc, wide_from_utf8(g_win.history[(size_t)idx].label), 40, y, 356, kRightPresetRowH,
             DT_LEFT, g_win.font, t.text);
    }
    if (hcount > kHistoryVisible) {
        int max_scroll = hcount - kHistoryVisible;
        int thumb_h = std::max(24, (kHistoryVisible * kPresetPitch) * kHistoryVisible / hcount);
        int thumb_y = kHistoryListY + (kHistoryVisible * kPresetPitch - thumb_h) *
                      g_win.history_scroll / std::max(max_scroll, 1);
        box(dc, 412.0f, (float)kHistoryListY, 416.0f,
            (float)(kHistoryListY + kHistoryVisible * kPresetPitch), 2, t.track);
        box(dc, 412.0f, (float)thumb_y, 416.0f, (float)(thumb_y + thumb_h), 2, t.text2);
    }

    box(dc, (float)kCardX, (float)kActionsY, (float)kCardR, (float)(kActionsY + kActionsH), 8,
        t.card, &t.card_border);
    box(dc, (float)(kCardX + 12), (float)(kActionsY + 12), (float)(kCardX + 16),
        (float)(kActionsY + 26), 2, t.accent);
    text(dc, L"Actions", kCardX + 24, kActionsY + 6, 180, 24, DT_LEFT, g_win.section_font, t.text);
    const bool is_default = active == "Default";
    button(dc, kBtnSaveL, kBtnSaveT, kBtnSaveW, kBtnH, L"Save",
           false, t.accent, is_over(kPresetSave), true, is_pressed(kPresetSave));
    button(dc, kBtnSaveAsL, kBtnSaveT, kBtnSaveW, kBtnH, L"Save as...",
           false, t.accent, is_over(kPresetSaveAs), true, is_pressed(kPresetSaveAs));
    button(dc, kBtnSaveL, kBtnRenameT, kBtnSaveW, kBtnH, L"Rename...",
           false, t.accent, is_over(kPresetRename), !is_default, is_pressed(kPresetRename));
    button(dc, kBtnSaveAsL, kBtnRenameT, kBtnSaveW, kBtnH, L"Delete",
           false, t.red, is_over(kPresetDelete), !is_default, is_pressed(kPresetDelete));
    if (!g_win.status.empty()) {
        text(dc, wide_from_utf8(g_win.status), kCardX + 16, kActionsY + 116, kCardW - 32, 20,
             DT_LEFT, g_win.small_bold_font, t.accent);
    }
    text(dc, L"Select a preset to apply it, or restore a history snapshot.", kCardX + 16,
         kActionsY + 140, kCardW - 32, 18, DT_LEFT, g_win.small_font, t.text2);
    text(dc, L"Use the mouse wheel over a list to scroll.", kCardX + 16, kActionsY + 162,
         kCardW - 32, 18, DT_LEFT, g_win.small_font, t.text2);
}

static void paint_recordings(HDC dc)
{
    const Theme& t = g_win.theme;
    paint_header(dc, L"Recordings");
    box(dc, (float)kCardX, (float)kRecCardY, (float)kCardR, (float)(kRecCardY + kRecCardH), 8,
        t.card, &t.card_border);
    const int count = (int)g_win.items.size();
    box(dc, (float)(kCardX + 12), (float)(kRecCardY + 14), (float)(kCardX + 16),
        (float)(kRecCardY + 28), 2, t.accent);
    text(dc, L"Recent recordings", kCardX + 24, kRecCardY + 8, 212, 24, DT_LEFT,
         g_win.section_font, t.text);
    text(dc, std::to_wstring(count) + (count == 1 ? L" file" : L" files"), kCardX + 244,
         kRecCardY + 8, kCardW - 260, 24, DT_RIGHT, g_win.small_font, t.text2);
    if (count == 0) {
        text(dc, L"No recordings yet.", kCardX + 16, kRecCardY + 120, kCardW - 32, 60,
             DT_CENTER, g_win.font, t.text2);
    }
    for (int slot = 0; slot < kRecVisible; slot++) {
        int idx = g_win.rec_scroll + slot;
        if (idx >= count)
            break;
        int y = kRecListY + slot * kRecPitch;
        const RecordingEntry& e = g_win.items[(size_t)idx];
        bool playing = g_win.playing && g_win.playing_path == e.path;
        bool hot = is_over(kRecPlay, idx) || is_over(kRecCopy, idx);
        COLORREF fillc = hot ? t.control_hover : t.control;
        box(dc, (float)kRecRowX, (float)y, (float)(kRecRowX + kRecRowW),
            (float)(y + kRecRowH), 6, fillc, &t.control_border);
        if (g_win.copied == idx)
            box(dc, (float)kRecRowX, (float)y, (float)(kRecRowX + 4), (float)(y + kRecRowH),
                2, t.accent);
        else if (playing)
            box(dc, (float)kRecRowX, (float)y, (float)(kRecRowX + 4), (float)(y + kRecRowH),
                2, t.green);
        text(dc, wide_from_utf8(e.name), 36, y + 4, 204, 20, DT_LEFT, g_win.font, t.text);
        text(dc, wide_from_utf8(e.meta), 36, y + 26, 204, 16, DT_LEFT, g_win.small_font, t.text2);
        button(dc, 244, y + 14, 72, 28, L"Copy", false, t.accent, is_over(kRecCopy, idx), true,
               is_pressed(kRecCopy, idx));
        button(dc, 322, y + 14, 74, 28, playing ? L"Stop" : L"Play", true,
               playing ? t.red : t.green, is_over(kRecPlay, idx), true, is_pressed(kRecPlay, idx));
    }
    if (count > kRecVisible) {
        int max_scroll = count - kRecVisible;
        int thumb_h = std::max(24, (kRecVisible * kRecPitch) * kRecVisible / count);
        int thumb_y = kRecListY + (kRecVisible * kRecPitch - thumb_h) *
                      g_win.rec_scroll / std::max(max_scroll, 1);
        box(dc, 412.0f, (float)kRecListY, 416.0f, (float)(kRecListY + kRecVisible * kRecPitch),
            2, t.track);
        box(dc, 412.0f, (float)thumb_y, 416.0f, (float)(thumb_y + thumb_h), 2, t.text2);
    }

    box(dc, (float)kCardX, (float)kStatusY, (float)kCardR, (float)(kStatusY + kStatusH), 8,
        t.card, &t.card_border);
    if (!g_win.status.empty()) {
        text(dc, wide_from_utf8(g_win.status), kCardX + 16, kStatusY + 6, kCardW - 32, 20,
             DT_LEFT, g_win.small_bold_font, t.accent);
    }
    std::wstring footer;
    if (count > kRecVisible) {
        int first = g_win.rec_scroll + 1;
        int last = std::min(g_win.rec_scroll + kRecVisible, count);
        footer = L"Showing " + std::to_wstring(first) + L"-" + std::to_wstring(last) +
                 L" of " + std::to_wstring(count);
    } else {
        footer = std::to_wstring(count) + (count == 1 ? L" recording" : L" recordings");
    }
    text(dc, footer, kCardX + 16, kStatusY + 28, kCardW - 32, 18, DT_LEFT, g_win.small_font,
         t.text2);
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
    if (g_win.kind == RIGHT_PANEL_PRESETS)
        paint_presets(dc);
    else if (g_win.kind == RIGHT_PANEL_RECORDINGS)
        paint_recordings(dc);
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
    HGDIOBJ old = SelectObject(back, g_win.background);
    if (g_win.stale) {
        paint_background(back, client);
        g_win.stale = false;
    }
    BitBlt(hdc, 0, 0, w, h, back, 0, 0, SRCCOPY);
    SelectObject(back, old);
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
    if (inside(x, y, kCloseL, kCloseT, kCloseW, kCloseH)) {
        h.control = kClose;
        return h;
    }
    if (g_win.kind == RIGHT_PANEL_PRESETS) {
        if (inside(x, y, kBtnSaveL, kBtnSaveT, kBtnSaveW, kBtnH)) {
            h.control = kPresetSave; return h;
        }
        if (inside(x, y, kBtnSaveAsL, kBtnSaveT, kBtnSaveW, kBtnH)) {
            h.control = kPresetSaveAs; return h;
        }
        if (inside(x, y, kBtnSaveL, kBtnRenameT, kBtnSaveW, kBtnH)) {
            h.control = kPresetRename; return h;
        }
        if (inside(x, y, kBtnSaveAsL, kBtnRenameT, kBtnSaveW, kBtnH)) {
            h.control = kPresetDelete; return h;
        }
        if (inside(x, y, 24, kProfilesListY, 384, kProfilesVisible * kPresetPitch)) {
            int slot = (y - kProfilesListY) / kPresetPitch;
            int idx = g_win.profile_scroll + slot;
            if (slot >= 0 && slot < kProfilesVisible && idx < (int)g_win.profile_rows.size() &&
                !g_win.profile_rows[(size_t)idx].header) {
                h.control = kProfileRow; h.index = idx; return h;
            }
        }
        if (inside(x, y, 24, kHistoryListY, 384, kHistoryVisible * kPresetPitch)) {
            int slot = (y - kHistoryListY) / kPresetPitch;
            int idx = g_win.history_scroll + slot;
            if (slot >= 0 && slot < kHistoryVisible && idx < (int)g_win.history.size()) {
                h.control = kHistoryRow; h.index = idx; return h;
            }
        }
        return h;
    }
    if (g_win.kind == RIGHT_PANEL_RECORDINGS) {
        int count = (int)g_win.items.size();
        if (inside(x, y, kRecRowX, kRecListY, kRecRowW, kRecVisible * kRecPitch)) {
            int slot = (y - kRecListY) / kRecPitch;
            int idx = g_win.rec_scroll + slot;
            int ry = kRecListY + slot * kRecPitch;
            if (slot >= 0 && slot < kRecVisible && idx < count) {
                if (inside(x, y, 244, ry + 15, 72, 26)) {
                    h.control = kRecCopy; h.index = idx; return h;
                }
                if (inside(x, y, 322, ry + 15, 74, 26)) {
                    h.control = kRecPlay; h.index = idx; return h;
                }
            }
        }
        return h;
    }
    return h;
}

static void close_panel()
{
    HWND owner = g_win.owner;
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
    if (owner)
        PostMessageW(owner, WM_RIGHT_PANEL_CHANGED, 0, 0);
}

static void click_action(Hit h)
{
    PresetsHost& ph = g_win.host.presets;
    HWND main_hwnd = (ph.main_hwnd && *ph.main_hwnd) ? *ph.main_hwnd : g_win.owner;
    if (h.control == kClose) {
        close_panel();
        return;
    }
    if (g_win.kind == RIGHT_PANEL_PRESETS) {
        if (h.control == kPresetSave || h.control == kPresetSaveAs ||
            h.control == kPresetRename || h.control == kPresetDelete) {
            const bool is_default = ph.profile && *ph.profile == "Default";
            if (is_default && (h.control == kPresetRename || h.control == kPresetDelete))
                return;
            int btn = h.control == kPresetSave ? PA_SAVE
                      : h.control == kPresetSaveAs ? PA_SAVE_AS
                      : h.control == kPresetRename ? PA_RENAME : PA_DELETE;
            PresetActionResult result = PresetActionResult::Cancelled;
            if (btn == PA_SAVE && ph.save_prompt)
                result = ph.save_prompt(main_hwnd);
            else if (btn == PA_SAVE_AS && ph.save_as)
                result = ph.save_as(main_hwnd);
            else if (btn == PA_RENAME && ph.rename_preset)
                result = ph.rename_preset(main_hwnd);
            else if (btn == PA_DELETE && ph.delete_preset)
                result = ph.delete_preset(main_hwnd);
            g_win.status = preset_action_status(btn, result, ph.last_status ? ph.last_status : "");
            refresh_presets();
        } else if (h.control == kProfileRow && h.index >= 0 &&
                   h.index < (int)g_win.profile_rows.size()) {
            const PresetListRow& row = g_win.profile_rows[(size_t)h.index];
            if (row.profile_index >= 0 && ph.profiles &&
                row.profile_index < (int)ph.profiles->size()) {
                bool ok = select_profile(main_hwnd, (*ph.profiles)[(size_t)row.profile_index]);
                g_win.status = ok && ph.profile ? "Applied preset: " + *ph.profile
                                                 : std::string(ph.last_status ? ph.last_status : "");
                refresh_presets();
            }
        } else if (h.control == kHistoryRow && h.index >= 0 &&
                   h.index < (int)g_win.history.size()) {
            bool ok = apply_history_file(main_hwnd, g_win.history[(size_t)h.index].path);
            g_win.status = ok ? "History snapshot loaded - Save to keep"
                              : std::string(ph.last_status ? ph.last_status : "");
            refresh_presets();
        }
        redraw();
        return;
    }
    if (g_win.kind == RIGHT_PANEL_RECORDINGS) {
        if (h.index < 0 || h.index >= (int)g_win.items.size())
            return;
        const RecordingEntry& e = g_win.items[(size_t)h.index];
        if (h.control == kRecCopy) {
            if (copy_file_to_clipboard(g_win.hwnd, e.path)) {
                g_win.copied = h.index;
                g_win.status = "Copied: " + e.name;
            } else {
                g_win.status = "Could not copy the recording to the clipboard";
            }
        } else if (h.control == kRecPlay) {
            if (g_win.playing && g_win.playing_path == e.path) {
                stop_playback();
                g_win.status = "Playback stopped: " + e.name;
            } else if (start_playback(e.path)) {
                g_win.status = "Playing: " + e.name;
            } else {
                g_win.status = "Could not play the recording";
            }
        }
        redraw();
    }
}

static void wheel(int x, int y, int steps)
{
    if (g_win.kind == RIGHT_PANEL_PRESETS) {
        if (y >= kProfilesListY && y < kProfilesListY + kProfilesVisible * kPresetPitch) {
            g_win.profile_scroll -= steps;
            g_win.profile_scroll = preset_clamp_scroll((int)g_win.profile_rows.size(),
                                                       g_win.profile_scroll);
            redraw();
        } else if (y >= kHistoryListY && y < kHistoryListY + kHistoryVisible * kPresetPitch) {
            g_win.history_scroll -= steps;
            g_win.history_scroll = preset_clamp_scroll((int)g_win.history.size(),
                                                       g_win.history_scroll);
            redraw();
        }
    } else if (g_win.kind == RIGHT_PANEL_RECORDINGS) {
        g_win.rec_scroll -= steps;
        g_win.rec_scroll = std::max(0, std::min(g_win.rec_scroll,
                                                std::max(0, (int)g_win.items.size() - kRecVisible)));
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
    for (HFONT* f : { &g_win.font, &g_win.small_font, &g_win.small_bold_font,
                      &g_win.title_font, &g_win.section_font, &g_win.button_font }) {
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
    g_win.small_bold_font = make_font(11, FW_SEMIBOLD, L"Segoe UI Variable Small", L"Segoe UI");
    g_win.title_font = make_font(20, FW_SEMIBOLD, L"Segoe UI Variable Display", L"Segoe UI");
    g_win.section_font = make_font(14, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_win.button_font = make_font(11, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
}

static LRESULT CALLBACK right_panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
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
        if (wp == kTimerTick) {
            if (g_win.kind == RIGHT_PANEL_RECORDINGS) {
                if (g_win.playing) {
                    wchar_t mode[32] = {};
                    if (mciSendStringW(L"status recplay mode", mode, 32, nullptr) != 0 ||
                        _wcsicmp(mode, L"playing") != 0) {
                        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
                        g_win.playing = false;
                        g_win.playing_path.clear();
                        g_win.status = "Playback finished";
                        redraw();
                    }
                }
                if (++g_win.timer_ticks >= 4) {
                    g_win.timer_ticks = 0;
                    load_recordings_list();
                    const std::string sig = rec_sig();
                    if (sig != g_win.sig) {
                        g_win.sig = sig;
                        redraw();
                    }
                }
            } else if (g_win.kind == RIGHT_PANEL_PRESETS) {
                if (++g_win.timer_ticks >= 4) {
                    g_win.timer_ticks = 0;
                    refresh_presets();
                    const std::string sig = preset_sig();
                    if (sig != g_win.sig) {
                        g_win.sig = sig;
                        redraw();
                    }
                }
            }
        }
        return 0;
    case WM_LBUTTONDOWN: {
        Hit h = hit_test(x, y);
        g_win.pressed = h;
        if (h.control != kNone) {
            SetCapture(hwnd);
            redraw();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        Hit h = hit_test(x, y);
        Hit pressed = g_win.pressed;
        g_win.pressed = Hit();
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (h == pressed && h.control != kNone)
            click_action(h);
        else
            redraw();
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        Hit h = hit_test(x, y);
        if (g_win.pressed.control != kNone && !(h == g_win.pressed))
            h = Hit();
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
    case WM_CAPTURECHANGED:
        g_win.pressed = Hit();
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
        KillTimer(hwnd, kTimerTick);
        stop_playback();
        delete_background();
        delete_fonts();
        g_win.hwnd = nullptr;
        g_win.kind = RIGHT_PANEL_NONE;
        g_win.owner = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int right_panel_width()
{
    return g_win.hwnd ? kSideW : 0;
}

RightPanelKind right_panel_kind()
{
    return g_win.hwnd ? g_win.kind : RIGHT_PANEL_NONE;
}

bool right_panel_is_open()
{
    return g_win.hwnd != nullptr;
}

void right_panel_toggle(HWND owner, RightPanelKind kind, const RightPanelHost& host,
                        const Theme& theme, float scale)
{
    if (kind == RIGHT_PANEL_NONE)
        kind = RIGHT_PANEL_PRESETS;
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
    g_win.profile_scroll = 0;
    g_win.history_scroll = 0;
    g_win.rec_scroll = 0;
    g_win.hover = Hit();
    g_win.pressed = Hit();
    g_win.status.clear();
    g_win.copied = -1;
    g_win.playing = false;
    g_win.playing_path.clear();
    g_win.sig.clear();
    g_win.timer_ticks = 0;
    g_win.profile_rows.clear();
    g_win.history.clear();
    g_win.items.clear();
    delete_background();

    if (kind == RIGHT_PANEL_PRESETS) {
        refresh_presets();
        g_win.sig = preset_sig();
    } else {
        load_recordings_list();
        g_win.sig = rec_sig();
    }

    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = right_panel_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"LightAPORightPanel";
        if (!RegisterClassW(&wc))
            return;
        registered = true;
    }
    create_fonts();
    g_win.hwnd = CreateWindowExW(0, L"LightAPORightPanel", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                 0, 0, px((float)kSideW), px((float)kSideH), owner, nullptr,
                                 inst, nullptr);
    if (!g_win.hwnd)
        return;
    SetTimer(g_win.hwnd, kTimerTick, 250, nullptr);
    redraw();
}

void right_panel_close()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
}

void right_panel_set_theme(const Theme& theme)
{
    g_win.theme = theme;
    redraw();
}

void right_panel_set_scale(float scale)
{
    if (!(scale > 0.0f))
        return;
    if (std::fabs(scale - g_win.scale) < 0.001f)
        return;
    g_win.scale = scale;
    if (g_win.hwnd) {
        RECT client;
        GetClientRect(g_win.hwnd, &client);
        layout_right_height(client.bottom);
        create_fonts();
        redraw();
    }
}

void right_panel_set_bounds(int x, int y, int w, int h)
{
    if (g_win.hwnd) {
        SetWindowPos(g_win.hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        layout_right_height(h);
        redraw();
    }
}

void right_panel_shutdown()
{
    if (g_win.hwnd)
        DestroyWindow(g_win.hwnd);
}
