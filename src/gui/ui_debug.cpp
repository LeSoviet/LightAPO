#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <cstring>

#include "ui_debug.h"

namespace {

// One stats line per tracked window per second while the HUD is open.
void log_stats(ULONGLONG now);

const wchar_t kHudClass[] = L"LightAPOUiDebugHud";
const UINT_PTR kHudTimer = 1;
const int kMaxTracks = 8;
const int kSampleCount = 64;
const int kHudW = 380;
const int kHudRowH = 20;

struct Sample {
    ULONGLONG tick = 0; // GetTickCount64 of the paint
    double ms = 0.0;    // paint duration
    int dirty = 0;      // dirty rect area in px
};

struct Track {
    HWND hwnd = nullptr;
    char tag[24] = {};
    Sample samples[kSampleCount];
    int count = 0;          // samples in use
    int head = 0;           // next write index
    double max_ms = 0.0;    // max over the current second
    ULONGLONG window_start = 0;
    ULONGLONG total = 0;
    RECT last_dirty = {};
    bool pending = false;
    ULONGLONG pending_start = 0;
    ULONGLONG last_slow_log = 0;
};

Track g_tracks[kMaxTracks];
bool g_hud_visible = false;
bool g_flash = false;
HWND g_hud = nullptr;
HWND g_owner = nullptr;
HFONT g_hud_font = nullptr;
uint64_t g_flash_salt = 0;

Track* find_track(HWND hwnd)
{
    for (int i = 0; i < kMaxTracks; i++)
        if (g_tracks[i].hwnd == hwnd)
            return &g_tracks[i];
    for (int i = 0; i < kMaxTracks; i++) {
        if (!g_tracks[i].hwnd) {
            g_tracks[i].hwnd = hwnd;
            g_tracks[i].window_start = GetTickCount64();
            return &g_tracks[i];
        }
    }
    return &g_tracks[0];
}

Track* track_of(HWND hwnd)
{
    for (int i = 0; i < kMaxTracks; i++)
        if (g_tracks[i].hwnd == hwnd)
            return &g_tracks[i];
    return nullptr;
}

void write_log_line(const char* line)
{
    char dir[MAX_PATH] = "";
    char path[MAX_PATH + 32];
    DWORD n = GetEnvironmentVariableA("PROGRAMDATA", dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        strcpy_s(path, "ui_debug.log");
    } else if (dir[strlen(dir) - 1] == '\\' || dir[strlen(dir) - 1] == '/') {
        snprintf(path, sizeof(path), "%sui_debug.log", dir);
    } else {
        snprintf(path, sizeof(path), "%s\\ui_debug.log", dir);
    }
    HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    WriteFile(file, line, (DWORD)strlen(line), &written, nullptr);
    CloseHandle(file);
}

void log_slow_paint(Track& t, double ms)
{
    const ULONGLONG now = GetTickCount64();
    if (now - t.last_slow_log < 1000)
        return;
    t.last_slow_log = now;
    char line[192];
    snprintf(line, sizeof(line), "%s paint %.1f ms dirty %dx%d at %llu\n",
             t.tag, ms, t.last_dirty.right - t.last_dirty.left,
             t.last_dirty.bottom - t.last_dirty.top,
             (unsigned long long)now);
    write_log_line(line);
}

struct Stats {
    double fps = 0.0;
    double avg = 0.0;
    double max_ms = 0.0;
    int count = 0;
};

Stats stats_of(const Track& t, ULONGLONG now)
{
    Stats s;
    if (t.count == 0)
        return s;
    double sum = 0.0;
    int used = 0;
    for (int i = 0; i < t.count; i++) {
        const Sample& sp = t.samples[i];
        if (now - sp.tick > 1000)
            continue;
        sum += sp.ms;
        s.max_ms = std::max(s.max_ms, sp.ms);
        s.count++;
        used++;
    }
    if (used > 0) {
        s.avg = sum / used;
        s.fps = used * 1000.0 / std::max(now - t.window_start, (ULONGLONG)1);
        s.fps = std::min(s.fps, (double)used);
    }
    return s;
}

// One stats line per tracked window per second while the HUD is open.
void log_stats(ULONGLONG now)
{
    static ULONGLONG last = 0;
    if (now - last < 1000)
        return;
    last = now;
    if (!g_hud_visible)
        return;
    for (int i = 0; i < kMaxTracks; i++) {
        if (!g_tracks[i].hwnd)
            continue;
        const Stats s = stats_of(g_tracks[i], now);
        const RECT& d = g_tracks[i].last_dirty;
        char line[192];
        snprintf(line, sizeof(line), "%s fps %.0f avg %.1f ms max %.1f ms dirty %dx%d total %llu\n",
                 g_tracks[i].tag, s.fps, s.avg, s.max_ms,
                 d.right - d.left, d.bottom - d.top,
                 (unsigned long long)g_tracks[i].total);
        write_log_line(line);
    }
}

void draw_sample_graph(HDC dc, int x, int y, int w, int h, const Track& t)
{
    RECT bg = { x, y, x + w, y + h };
    HBRUSH brush = CreateSolidBrush(RGB(26, 26, 32));
    FillRect(dc, &bg, brush);
    DeleteObject(brush);
    const double scale_ms = 50.0; // 50 ms = full height
    int bars = std::min(t.count, w / 3);
    for (int i = 0; i < bars; i++) {
        const int idx = (t.head - bars + i + kSampleCount * 2) % kSampleCount;
        const Sample& sp = t.samples[idx];
        int bh = (int)std::lround(std::min(1.0, sp.ms / scale_ms) * h);
        if (bh < 1 && sp.tick)
            bh = 1;
        const COLORREF c = sp.ms > 33.0 ? RGB(236, 110, 110)
                          : sp.ms > 16.0 ? RGB(236, 196, 92)
                                         : RGB(120, 200, 120);
        brush = CreateSolidBrush(c);
        RECT bar = { x + i * 3, y + h - bh, x + i * 3 + 2, y + h };
        FillRect(dc, &bar, brush);
        DeleteObject(brush);
    }
}

void hud_text(HDC dc, int x, int y, const char* fmt, ...)
{
    char buf[256];
    va_list args;
    va_start(args, fmt);
    _vsnprintf_s(buf, sizeof(buf), fmt, args);
    va_end(args);
    TextOutA(dc, x, y, buf, (int)strlen(buf));
}

LRESULT CALLBACK hud_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        SetTimer(hwnd, kHudTimer, 250, nullptr);
        g_hud_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
        return 0;
    }
    case WM_TIMER:
        if (wp == kHudTimer) {
            // Follow the owner window while it moves or resizes.
            if (g_owner && IsWindow(g_owner)) {
                RECT wr, ar;
                GetWindowRect(g_owner, &wr);
                SystemParametersInfoW(SPI_GETWORKAREA, 0, &ar, 0);
                int x = wr.right + 8, y = wr.top;
                if (x + kHudW > ar.right)
                    x = std::max(ar.left, wr.right - kHudW);
                SetWindowPos(hwnd, nullptr, x, y, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(16, 16, 20));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);
        HGDIOBJ old = SelectObject(dc, g_hud_font);
        const ULONGLONG now = GetTickCount64();
        log_stats(now);
        hud_text(dc, 10, 8, g_flash ? "RENDER DEBUG  [flash ON]" : "RENDER DEBUG");
        hud_text(dc, 10, 26, "Ctrl+Shift+D HUD  Ctrl+Shift+F flash");
        int y = 56;
        SetTextColor(dc, RGB(200, 200, 205));
        hud_text(dc, 10, y, "window      fps  avg ms  max ms   dirty");
        y += kHudRowH;
        for (int i = 0; i < kMaxTracks && y < rc.bottom - 90; i++) {
            if (!g_tracks[i].hwnd)
                continue;
            const Stats s = stats_of(g_tracks[i], now);
            const RECT& d = g_tracks[i].last_dirty;
            SetTextColor(dc, RGB(255, 255, 255));
            hud_text(dc, 10, y, "%-10s", g_tracks[i].tag);
            SetTextColor(dc, s.max_ms > 33.0 ? RGB(236, 110, 110)
                          : s.max_ms > 16.0 ? RGB(236, 196, 92)
                                            : RGB(120, 200, 120));
            hud_text(dc, 122, y, "%4.0f %6.1f %7.1f %5dx%-4d %7.1f",
                     s.fps, s.avg, s.max_ms,
                     d.right - d.left, d.bottom - d.top,
                     (double)g_tracks[i].total);
            draw_sample_graph(dc, 300, y + 2, 66, 14, g_tracks[i]);
            y += kHudRowH;
        }
        if (y == 56 + kHudRowH) {
            SetTextColor(dc, RGB(140, 140, 145));
            hud_text(dc, 10, y, "(no paints recorded yet)");
            y += kHudRowH;
        }
        SetTextColor(dc, RGB(200, 200, 205));
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, kHudTimer);
        if (g_hud_font) {
            DeleteObject(g_hud_font);
            g_hud_font = nullptr;
        }
        g_hud = nullptr;
        g_hud_visible = false;
        return 0;
    case WM_NCHITTEST:
        return HTCAPTION;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ensure_hud()
{
    if (g_hud && IsWindow(g_hud))
        return;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc = {};
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = hud_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = kHudClass;
        if (!RegisterClassW(&wc))
            return;
        registered = true;
    }
    g_hud = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                            kHudClass, L"LightAPO render debug",
                            WS_POPUP | WS_THICKFRAME, 0, 0, kHudW, 240,
                            nullptr, nullptr, inst, nullptr);
    if (!g_hud)
        return;
    RECT ar;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &ar, 0);
    SetWindowPos(g_hud, HWND_TOPMOST, ar.right - kHudW - 8, ar.top + 8, 0, 0,
                 SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
}

uint64_t tag_hash(const char* tag)
{
    uint64_t h = 2166136261u;
    for (const char* p = tag; *p; p++) {
        h ^= (unsigned char)*p;
        h *= 1099511628211u;
    }
    return h;
}

void flash_dirty(HDC hdc, const Track& t)
{
    if (!g_flash || t.last_dirty.right <= t.last_dirty.left ||
        t.last_dirty.bottom <= t.last_dirty.top)
        return;
    const uint64_t h = tag_hash(t.tag) ^ (g_flash_salt += 0x9E3779B97F4A7C15ull);
    const int hue = (int)(h % 360);
    // Bright HSV color from the hash so different windows differ.
    float f = (float)(hue % 60) / 60.0f;
    const int sector = hue / 60;
    int r = 0, g = 0, b = 0;
    switch (sector) {
    case 0: r = 255; g = (int)(255 * f); break;
    case 1: r = (int)(255 * (1 - f)); g = 255; break;
    case 2: g = 255; b = (int)(255 * f); break;
    case 3: g = (int)(255 * (1 - f)); b = 255; break;
    case 4: r = (int)(255 * f); b = 255; break;
    default: r = 255; b = (int)(255 * (1 - f)); break;
    }
    // Stagger: draw the flash only on every other frame so the region
    // visibly alternates between content and flash color.
    if ((g_flash_salt >> 56) & 1)
        return;
    HBRUSH brush = CreateSolidBrush(RGB(r, g, b));
    RECT rc = t.last_dirty;
    FillRect(hdc, &rc, brush);
    DeleteObject(brush);
}

} // namespace

void ui_debug_paint_begin(HWND hwnd, const RECT* dirty, const char* tag)
{
    Track& t = *find_track(hwnd);
    if (t.tag[0] == '\0') {
        strncpy_s(t.tag, tag ? tag : "paint", _TRUNCATE);
    }
    t.pending = true;
    t.pending_start = GetTickCount64();
    if (dirty) {
        t.last_dirty = *dirty;
    } else {
        RECT rc;
        GetClientRect(hwnd, &rc);
        t.last_dirty = rc;
    }
}

void ui_debug_paint_end(HWND hwnd, HDC hdc)
{
    Track* tp = track_of(hwnd);
    if (!tp || !tp->pending)
        return;
    Track& t = *tp;
    t.pending = false;
    const ULONGLONG now = GetTickCount64();
    const double ms = (double)(now - t.pending_start);
    Sample& sp = t.samples[t.head];
    sp.tick = now;
    sp.ms = ms;
    sp.dirty = (t.last_dirty.right - t.last_dirty.left) *
               (t.last_dirty.bottom - t.last_dirty.top);
    t.head = (t.head + 1) % kSampleCount;
    t.count = std::min(t.count + 1, kSampleCount);
    t.total++;
    if (ms > 25.0)
        log_slow_paint(t, ms);
    flash_dirty(hdc, t);
}

void ui_debug_position(HWND owner)
{
    g_owner = owner;
    if (g_hud && IsWindow(g_hud)) {
        RECT wr, ar;
        GetWindowRect(owner ? owner : g_hud, &wr);
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &ar, 0);
        int x = wr.right + 8, y = wr.top;
        if (x + kHudW > ar.right)
            x = std::max(ar.left, wr.right - kHudW);
        SetWindowPos(g_hud, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

bool ui_debug_handle_key(HWND hwnd, WPARAM vk, bool ctrl, bool shift)
{
    if (!ctrl || !shift)
        return false;
    if (vk == 'D') {
        g_hud_visible = !g_hud_visible;
        if (g_hud_visible) {
            ensure_hud();
            ui_debug_position(hwnd);
        } else if (g_hud) {
            DestroyWindow(g_hud);
        }
        return true;
    }
    if (vk == 'F') {
        g_flash = !g_flash;
        if (g_flash) {
            g_hud_visible = true;
            ensure_hud();
            ui_debug_position(hwnd);
        }
        return true;
    }
    return false;
}

void ui_debug_shutdown()
{
    if (g_hud)
        DestroyWindow(g_hud);
    for (int i = 0; i < kMaxTracks; i++)
        g_tracks[i] = Track();
    g_flash = false;
    g_hud_visible = false;
    g_owner = nullptr;
}
