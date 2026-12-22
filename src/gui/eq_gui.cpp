#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "accessibility.h"
#include "app.h"
#include "app_identity.h"
#include "audio_devices.h"
#include "config_format.h"
#include "meter_shared.h"
#include "rtk_audio.h"
#include "audio_recorder.h"
#include "app_version.h"
#include "preset_utils.h"
#include "presets_logic.h"
#include "presets_window.h"
#include "spectrum.h"
#include "update_check.h"
#include "diagnostics.h"
#include "eq_modes.h"
#include "tray.h"
#include "recordings_window.h"

#ifdef _MSC_VER
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winhttp.lib")
#endif

// The main window: state, actions, messages, tray and start of the program.
// What is on screen is in page_main.cpp and page_settings.cpp, drawn with ui_kit.cpp.

enum {
    TIMER_SAVE = 1,
    TIMER_METER = 2,
    TIMER_TRAY_CLICK = 3,
    TIMER_RECORDER = 4,
    TIMER_UPDATE_START = 5,
    TIMER_UPDATE_POLL = 6,
    TIMER_CONFIG_WATCH = 7,
    TIMER_TIP = 8,
    TIMER_DEVICES = 9,
    WM_UPDATE_RESULT = WM_APP + 11,
    WM_SHOW_EXISTING = WM_APP + 12,
    WM_ACC_ACTIVATE = WM_APP + 13,
    WM_DEVICES = WM_APP + 14
};

HWND g_main_hwnd = nullptr;
int g_page = PAGE_MAIN;
LightEqConfig g_cfg;
std::string g_profile;
bool g_unsaved = false;
OutputMeter g_out;
int g_rec_source = RECORDER_SOURCE_STEREO;
bool g_rec_auto_level = true;
float g_rec_mic_db = 0.0f;
float g_rec_pc_db = 0.0f;
float g_rec_level[2] = {};
float g_rec_mic_level = 0.0f;
MicState g_mic;
bool g_realtek_detected = false;
bool g_front_popup_disabled = false;
bool g_inputs_separate = false;
std::vector<SoundCard> g_cards;
int g_card = 0;
float g_mic_level = 0.0f;
std::wstring g_rec_mic;

static char g_status[256] = "";
static ULONGLONG g_status_until = 0;
static ULONG_PTR g_gdiplus_token = 0;

// For the windows of presets and recordings; ui_font() owns them.
static HFONT g_font, g_small_font, g_small_bold_font, g_title_font, g_header_font;

static HANDLE g_meter_file = INVALID_HANDLE_VALUE;
static HANDLE g_meter_map = nullptr;
static LightEqMeterShared* g_meter = nullptr;
static std::wstring g_meter_guid; // output whose meter is open

static bool g_update_auto = true;
static bool g_update_checking = false;
static bool g_update_checked = false;
static bool g_update_error = false;
static std::string g_update_latest;
static std::string g_update_url;
static bool g_config_stamp_valid = false;
static ULONGLONG g_config_mtime = 0;
static DWORD g_config_size = 0;
static bool g_auto_clip = false;
static LONG g_clip_last_tick = 0;
static ULONGLONG g_clip_last_reduce = 0;
static bool g_rec_ui_active = false;
static bool g_close_to_tray = true;
static bool g_always_on_top = false;
static bool g_start_minimized = false;
static bool g_remember_pos = false;
static std::string g_driver_name;
static std::string g_driver_version;
static bool g_save_pending = false;

static std::vector<std::string> g_profiles;
static std::vector<std::string> g_history_files;

static HICON g_icon_big = nullptr;
static HICON g_icon_small = nullptr;
static UINT g_msg_taskbar_created = 0;
static DWORD g_last_tray_dblclick = 0;
static bool g_really_quit = false;
bool g_mixer_open = false;
static bool g_spectrum = true;

// Mouse and keyboard
static int g_hot = 0;              // control under the mouse
static int g_down = 0;             // control being pressed or dragged
static Control g_drag;             // copy of that control when the button went down
static POINT g_drag_from = {};     // logical position of the mouse then
static double g_drag_fraction = 0.0;
static double g_drag_x = 0.0, g_drag_y = 0.0; // where a point was then
static bool g_drag_fine = false;
static int g_focus_id = 0;
static bool g_focus_visible = false; // the ring appears once the keyboard is used
static int g_tip_id = 0;
static int g_wheel_accum = 0;

static void apply_title_bar(HWND hwnd);
static bool write_engine_config();
static void maybe_auto_update_check(HWND hwnd);
static void log_line(const char* fmt, ...);
static std::vector<Control> page_items();

static double clamp_d(double v, double lo, double hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void repaint()
{
    if (g_main_hwnd)
        InvalidateRect(g_main_hwnd, nullptr, FALSE);
}

static void invalidate_logical(HWND hwnd, int l, int t, int r, int b)
{
    const RECT rc = { px((float)l), px((float)t), px((float)r), px((float)b) };
    InvalidateRect(hwnd, &rc, FALSE);
}

// A short message at the bottom of the window.
void set_status(const char* text)
{
    strncpy_s(g_status, text, _TRUNCATE);
    g_status_until = GetTickCount64() + 2500;
    repaint();
}

int popup_menu(int l, int b, const std::vector<std::string>& items, int checked)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return -1;
    for (size_t i = 0; i < items.size(); i++)
        AppendMenuW(menu, MF_STRING | ((int)i == checked ? MF_CHECKED : 0), i + 1, utf8_to_wide(items[i]).c_str());
    POINT pt = { px((float)l), px((float)b + 2) };
    ClientToScreen(g_main_hwnd, &pt);
    SetForegroundWindow(g_main_hwnd);
    const int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                          pt.x, pt.y, g_main_hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(g_main_hwnd, WM_NULL, 0, 0);
    return cmd - 1;
}

static bool open_meter_shared()
{
    if (g_meter)
        return true;
    g_meter_guid = default_output_guid();
    g_meter_file = CreateFileW(lighteq_meter_path_for_endpoint(g_meter_guid.c_str()).c_str(),
                               GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_meter_file == INVALID_HANDLE_VALUE)
        return false;
    g_meter_map = CreateFileMappingW(g_meter_file, nullptr, PAGE_READWRITE, 0,
                                     sizeof(LightEqMeterShared), nullptr);
    if (!g_meter_map) {
        CloseHandle(g_meter_file);
        g_meter_file = INVALID_HANDLE_VALUE;
        return false;
    }
    g_meter = reinterpret_cast<LightEqMeterShared*>(
        MapViewOfFile(g_meter_map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0,
                      sizeof(LightEqMeterShared)));
    if (!g_meter) {
        CloseHandle(g_meter_map);
        CloseHandle(g_meter_file);
        g_meter_map = nullptr;
        g_meter_file = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
}

static void close_meter_shared()
{
    if (g_meter) {
        UnmapViewOfFile(g_meter);
        g_meter = nullptr;
    }
    if (g_meter_map) {
        CloseHandle(g_meter_map);
        g_meter_map = nullptr;
    }
    if (g_meter_file != INVALID_HANDLE_VALUE) {
        CloseHandle(g_meter_file);
        g_meter_file = INVALID_HANDLE_VALUE;
    }
}

// The person may choose another output in Windows at any time.
static void follow_default_output()
{
    if (g_meter && default_output_guid() == g_meter_guid)
        return;
    output_changed();
    spectrum_stop();
    close_meter_shared();
    open_meter_shared();
}

static bool save_atomic(const LightEqConfig& cfg)
{
    CreateDirectoryW(lighteq_data_dir(), nullptr);
    const wchar_t* final_path = lighteq_config_path();
    wchar_t tmp_path[MAX_PATH];
    wcscpy_s(tmp_path, final_path);
    wchar_t* dot = wcsrchr(tmp_path, L'.');
    if (dot && wcslen(dot) <= 8)
        wcscpy_s(dot, 8, L".tmp");
    else
        wcscat_s(tmp_path, L".tmp");
    if (!save_lighteq_config(tmp_path, cfg))
        return false;
    // The audio engine or an antivirus may be reading the file right now, so try for a moment.
    for (int i = 0; i < 20; i++) {
        if (MoveFileExW(tmp_path, final_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        const DWORD error = GetLastError();
        if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION)
            return false;
        Sleep(10);
    }
    return false;
}

struct PromptState {
    const char* label;
    const char* initial;
    const char* ok_text;
    const char* cancel_text;
    bool input;
    bool alert;
    HWND hwnd;
    HWND edit;
    HBRUSH edit_brush;
    bool ok;
    bool hover_ok;
    bool hover_cancel;
    bool pressed_ok;
    bool pressed_cancel;
    std::string result;
};

static void paint_prompt(HDC dc, PromptState* st);

static bool prompt_point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

static void finish_prompt(HWND dlg, PromptState* st, bool ok)
{
    if (!st) {
        DestroyWindow(dlg);
        return;
    }
    if (ok && st->input && st->edit) {
        wchar_t buf[256] = {};
        GetWindowTextW(st->edit, buf, 256);
        st->result = wide_to_utf8(buf);
    }
    st->ok = ok;
    DestroyWindow(dlg);
}

static LRESULT CALLBACK prompt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PromptState* st = reinterpret_cast<PromptState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        st = reinterpret_cast<PromptState*>(cs->lpCreateParams);
        st->hwnd = hwnd;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)st);
        if (st->input) {
            HINSTANCE inst = cs->hInstance;
            std::wstring winit = utf8_to_wide(st->initial);
            HWND edit = CreateWindowExW(0, L"EDIT", winit.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                        px(32), px(52), px(346), px(22), hwnd,
                                        (HMENU)(INT_PTR)1001, inst, nullptr);
            SendMessageW(edit, WM_SETFONT, (WPARAM)g_font, TRUE);
            st->edit = edit;
        }
        return 0;
    }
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
        paint_prompt(mem, st);
        BitBlt(hdc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        if (st) {
            HDC dc = (HDC)wp;
            SetBkColor(dc, g_theme.control);
            SetTextColor(dc, g_theme.text);
            return (LRESULT)(st->edit_brush ? st->edit_brush : GetStockObject(WHITE_BRUSH));
        }
        break;
    }
    case WM_MOUSEMOVE: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        bool ho = prompt_point_in(x, y, ok_l, 98, ok_r, 128);
        bool hc = !st->alert && prompt_point_in(x, y, 300, 98, 384, 128);
        if (ho != st->hover_ok || hc != st->hover_cancel) {
            st->hover_ok = ho;
            st->hover_cancel = hc;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st) {
            st->hover_ok = st->hover_cancel = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        if (prompt_point_in(x, y, ok_l, 98, ok_r, 128)) {
            st->pressed_ok = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        } else if (!st->alert && prompt_point_in(x, y, 300, 98, 384, 128)) {
            st->pressed_cancel = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        bool ok_click = st->pressed_ok && prompt_point_in(x, y, ok_l, 98, ok_r, 128);
        bool cancel_click = !st->alert && st->pressed_cancel &&
                            prompt_point_in(x, y, 300, 98, 384, 128);
        st->pressed_ok = st->pressed_cancel = false;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (ok_click) {
            finish_prompt(hwnd, st, true);
            return 0;
        }
        if (cancel_click) {
            finish_prompt(hwnd, st, false);
            return 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (st) {
            st->pressed_ok = st->pressed_cancel = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_COMMAND:
        if (!st)
            break;
        if (LOWORD(wp) == IDOK) {
            finish_prompt(hwnd, st, true);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) {
            finish_prompt(hwnd, st, false);
            return 0;
        }
        break;
    case WM_CLOSE:
        finish_prompt(hwnd, st, false);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool run_prompt(HWND owner, const char* title, const char* label, const char* initial,
                       bool input, const char* ok_text, bool alert, std::string* out, const char* cancel_text = "Cancel")
{
    static bool registered = false;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = prompt_proc;
        wc.hInstance = inst;
        wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPOPrompt";
        if (!RegisterClassA(&wc))
            return false;
        registered = true;
    }

    PromptState st = {};
    st.label = label;
    st.initial = initial ? initial : "";
    st.ok_text = ok_text ? ok_text : "OK";
    st.cancel_text = alert ? "" : cancel_text;
    st.input = input;
    st.alert = alert;
    st.ok = false;
    if (input)
        st.edit_brush = CreateSolidBrush(g_theme.control);

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rc = { 0, 0, px(420), px(150) };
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

    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, "LightAPOPrompt", title,
                               style, x, y, w, h, owner, nullptr, inst, &st);
    if (!dlg) {
        if (st.edit_brush)
            DeleteObject(st.edit_brush);
        return false;
    }
    if (g_icon_big)
        SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
    apply_title_bar(dlg);

    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    if (st.edit) {
        SetFocus(st.edit);
        SendMessageA(st.edit, EM_SETSEL, 0, -1);
    }

    bool owner_enabled = owner && IsWindowEnabled(owner);
    if (owner && owner_enabled)
        EnableWindow(owner, FALSE);

    MSG msg;
    while (IsWindow(dlg) && GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && (msg.hwnd == dlg || IsChild(dlg, msg.hwnd))) {
            if (msg.wParam == VK_RETURN) {
                SendMessageA(dlg, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                SendMessageA(dlg, WM_COMMAND, MAKEWPARAM(st.alert ? IDOK : IDCANCEL, BN_CLICKED), 0);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (owner && owner_enabled && IsWindow(owner))
        EnableWindow(owner, TRUE);
    if (owner && IsWindow(owner) && IsWindowVisible(owner)) {
        ShowWindow(owner, SW_SHOW);
        SetForegroundWindow(owner);
    }
    if (st.edit_brush)
        DeleteObject(st.edit_brush);
    if (!st.ok)
        return false;
    if (out)
        *out = st.result;
    return true;
}

static bool prompt_text(HWND owner, const char* title, const char* label, const char* initial,
                        std::string* out)
{
    return run_prompt(owner, title, label, initial, true, "OK", false, out);
}

static bool prompt_confirm(HWND owner, const char* title, const char* message, const char* ok_text)
{
    return run_prompt(owner, title, message, "", false, ok_text, false, nullptr);
}

bool ask(const std::string& title, const std::string& message, const char* yes, const char* no)
{
    return run_prompt(g_main_hwnd, title.c_str(), message.c_str(), "", false, yes, false, nullptr, no);
}

static bool prompt_alert(HWND owner, const char* title, const char* message)
{
    return run_prompt(owner, title, message, "", false, "OK", true, nullptr);
}

static PresetActionResult action_save_preset(HWND hwnd)
{
    if (g_profile.empty())
        return PresetActionResult::Cancelled;
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (g_unsaved)
        snapshot_profile(g_profile);
    bool ok = write_engine_config();
    if (ok && !save_profile_file(g_profile, g_cfg))
        ok = false;
    if (ok)
        g_unsaved = false;
    set_status(ok ? "Preset saved" : "Could not save preset");
    InvalidateRect(hwnd, nullptr, FALSE);
    return ok ? PresetActionResult::Done : PresetActionResult::Failed;
}

static PresetActionResult action_save_prompt(HWND hwnd)
{
    if (g_profile.empty())
        return PresetActionResult::Cancelled;
    std::string raw;
    if (!prompt_text(hwnd, "Save preset", "Preset name:", g_profile.c_str(), &raw))
        return PresetActionResult::Cancelled;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    if (_stricmp(name.c_str(), g_profile.c_str()) == 0) {
        return action_save_preset(hwnd);
    }
    if (profile_exists(name)) {
        if (name == "Default") {
            set_status("Preset already exists");
            InvalidateRect(hwnd, nullptr, FALSE);
            return PresetActionResult::Failed;
        }
        char q[320];
        snprintf(q, sizeof(q), "Preset \"%s\" already exists. Overwrite?", name.c_str());
        if (!prompt_confirm(hwnd, "Overwrite preset", q, "Overwrite"))
            return PresetActionResult::Cancelled;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (profile_exists(name))
        snapshot_profile(name);
    if (!save_profile_file(name, g_cfg)) {
        set_status("Could not save preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    g_profile = name;
    g_unsaved = false;
    scan_profile_dir();
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset saved: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
    return PresetActionResult::Done;
}

static PresetActionResult action_save_as(HWND hwnd)
{
    std::string initial = (g_profile.empty() || g_profile == "Default") ? "New preset" : g_profile;
    std::string raw;
    if (!prompt_text(hwnd, "Save preset", "Preset name:", initial.c_str(), &raw))
        return PresetActionResult::Cancelled;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    if (profile_exists(name)) {
        if (name == "Default") {
            set_status("Preset already exists");
            InvalidateRect(hwnd, nullptr, FALSE);
            return PresetActionResult::Failed;
        }
        char q[320];
        snprintf(q, sizeof(q), "Preset \"%s\" already exists. Overwrite?", name.c_str());
        if (!prompt_confirm(hwnd, "Overwrite preset", q, "Overwrite"))
            return PresetActionResult::Cancelled;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (profile_exists(name))
        snapshot_profile(name);
    if (!save_profile_file(name, g_cfg)) {
        set_status("Could not save preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    g_profile = name;
    g_unsaved = false;
    scan_profile_dir();
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset saved: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
    return PresetActionResult::Done;
}

static PresetActionResult action_rename_preset(HWND hwnd)
{
    if (g_profile == "Default") {
        set_status("Default preset cannot be renamed");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    std::string raw;
    if (!prompt_text(hwnd, "Rename preset", "New preset name:", g_profile.c_str(), &raw))
        return PresetActionResult::Cancelled;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    if (name == g_profile)
        return PresetActionResult::Cancelled;
    if (_stricmp(name.c_str(), "Default") == 0 || profile_exists(name)) {
        set_status("Preset already exists");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    wchar_t old_path[MAX_PATH], new_path[MAX_PATH];
    if (!profile_path_for(g_profile, old_path) || !profile_path_for(name, new_path) ||
        !MoveFileExW(old_path, new_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        set_status("Could not rename preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    g_profile = name;
    scan_profile_dir();
    save_active_profile_name();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset renamed: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
    return PresetActionResult::Done;
}

static PresetActionResult action_delete_preset(HWND hwnd)
{
    if (g_profile == "Default") {
        set_status("Default preset cannot be deleted");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    std::string del = g_profile;
    char q[320];
    snprintf(q, sizeof(q), "Delete preset \"%s\"?", del.c_str());
    if (!prompt_confirm(hwnd, "Delete preset", q, "Delete"))
        return PresetActionResult::Cancelled;
    snapshot_profile(del);
    wchar_t path[MAX_PATH];
    if (!profile_path_for(del, path) || !DeleteFileW(path)) {
        set_status("Could not delete preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return PresetActionResult::Failed;
    }
    scan_profile_dir();
    g_profile = profile_exists("Default") ? "Default"
               : (g_profiles.empty() ? "Default" : g_profiles[0]);
    g_unsaved = false;
    LightEqConfig cfg;
    bool was_enabled = g_cfg.enabled;
    if (load_profile_file(g_profile, &cfg)) {
        g_cfg = cfg;
        g_cfg.enabled = was_enabled;
    } else {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = was_enabled;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset deleted: %s", del.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
    return PresetActionResult::Done;
}

static DWORD reg_get_dword(const wchar_t* name, DWORD def)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return def;
    DWORD value = def, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value, &size) != ERROR_SUCCESS ||
        type != REG_DWORD)
        value = def;
    RegCloseKey(key);
    return value;
}

static void reg_set_dword(const wchar_t* name, DWORD value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
}

static std::wstring reg_get_string(const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return std::wstring();
    DWORD type = 0, size = 0;
    std::wstring value;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        type == REG_SZ && size >= sizeof(wchar_t)) {
        value.resize(size / sizeof(wchar_t));
        if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value[0], &size) == ERROR_SUCCESS &&
            type == REG_SZ) {
            while (!value.empty() && value.back() == L'\0')
                value.pop_back();
        } else {
            value.clear();
        }
    }
    RegCloseKey(key);
    return value;
}

static void reg_set_string(const wchar_t* name, const std::wstring& value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static void log_line(const char* fmt, ...)
{
    wchar_t path[MAX_PATH];
    if (swprintf_s(path, MAX_PATH, L"%s\\lightapo.log", lighteq_data_dir()) <= 0)
        return;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &fad) &&
        (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 512 * 1024)) {
        wchar_t old_path[MAX_PATH];
        if (swprintf_s(old_path, MAX_PATH, L"%s\\lightapo.log.old", lighteq_data_dir()) > 0)
            MoveFileExW(path, old_path, MOVEFILE_REPLACE_EXISTING);
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"ab") != 0 || !f)
        return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u ",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

static bool is_startup_enabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    wchar_t buf[1024];
    DWORD size = sizeof(buf), type = 0;
    bool enabled = false;
    if (RegQueryValueExW(key, LIGHTAPO_WIDEN(LIGHTAPO_NAME), nullptr, &type, (BYTE*)buf, &size) == ERROR_SUCCESS &&
        type == REG_SZ) {
        size_t chars = size / sizeof(wchar_t);
        if (chars >= 1024)
            buf[1023] = L'\0';
        else
            buf[chars] = L'\0';
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH) != 0) {
            std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --minimized";
            enabled = _wcsicmp(buf, cmd.c_str()) == 0;
        }
    }
    RegCloseKey(key);
    return enabled;
}

static void set_startup_enabled(HWND hwnd, bool enable)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                        0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        set_status("Could not update startup setting");
        return;
    }
    if (enable) {
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) {
            RegCloseKey(key);
            set_status("Could not update startup setting");
            return;
        }
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --minimized";
        LONG rc = RegSetValueExW(key, LIGHTAPO_WIDEN(LIGHTAPO_NAME), 0, REG_SZ,
                                 (const BYTE*)cmd.c_str(),
                                 (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
        set_status(rc == ERROR_SUCCESS ? "Start with Windows enabled" : "Could not update startup setting");
    } else {
        LONG rc = RegDeleteValueW(key, LIGHTAPO_WIDEN(LIGHTAPO_NAME));
        RegCloseKey(key);
        set_status(rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND
                       ? "Start with Windows disabled" : "Could not update startup setting");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void save_window_position(HWND hwnd)
{
    RECT rc;
    if (!GetWindowRect(hwnd, &rc))
        return;
    reg_set_dword(L"WindowX", (DWORD)(LONG)rc.left);
    reg_set_dword(L"WindowY", (DWORD)(LONG)rc.top);
}

static int saved_tenths(const wchar_t* name)
{
    const int v = (int)reg_get_dword(name, 0);
    return v < -240 ? -240 : v > 240 ? 240 : v;
}

static void load_settings()
{
    g_close_to_tray = reg_get_dword(L"MinimizeOnClose", 1) != 0;
    g_always_on_top = reg_get_dword(L"AlwaysOnTop", 0) != 0;
    g_start_minimized = reg_get_dword(L"StartMinimized", 0) != 0;
    g_remember_pos = reg_get_dword(L"RememberWindowPosition", 0) != 0;
    const DWORD source = reg_get_dword(L"RecorderSource", RECORDER_SOURCE_STEREO);
    g_rec_source = source > RECORDER_SOURCE_BOTH ? RECORDER_SOURCE_STEREO : (int)source;
    g_rec_auto_level = reg_get_dword(L"RecorderAutoLevel", 1) != 0;
    g_auto_clip = reg_get_dword(L"AutoClip", 0) != 0;
    g_mixer_open = reg_get_dword(L"MixerOpen", 0) != 0;
    g_spectrum = reg_get_dword(L"Spectrum", 1) != 0;
    g_rec_mic_db = saved_tenths(L"RecorderMicDb") / 10.0f;
    g_rec_pc_db = saved_tenths(L"RecorderStereoDb") / 10.0f;
    g_rec_mic = reg_get_string(L"RecorderMicrophone");
    g_update_auto = reg_get_dword(L"UpdateCheckEnabled", 1) != 0;
    g_update_latest = wide_to_utf8(reg_get_string(L"UpdateLatestVersion"));
    g_update_url = wide_to_utf8(reg_get_string(L"UpdateLatestUrl"));
    g_update_checked = reg_get_dword(L"UpdateLastCheck", 0) != 0;
}

static void refresh_settings_cache()
{
    g_close_to_tray = reg_get_dword(L"MinimizeOnClose", 1) != 0;
    g_always_on_top = reg_get_dword(L"AlwaysOnTop", 0) != 0;
    g_start_minimized = reg_get_dword(L"StartMinimized", 0) != 0;
    g_remember_pos = reg_get_dword(L"RememberWindowPosition", 0) != 0;
    g_update_auto = reg_get_dword(L"UpdateCheckEnabled", 1) != 0;
}

static void load_audio_driver_info()
{
    const RtkDriver driver = rtk_driver();
    g_driver_name = driver.name;
    g_driver_version = driver.version;
    g_realtek_detected = !driver.name.empty();
    if (g_realtek_detected)
        log_line("audio driver detected: %s %s", g_driver_name.c_str(), g_driver_version.c_str());
    else
        log_line("audio driver: no Realtek driver detected");
}

static bool mpo_disabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\Dwm", 0,
                      KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD value = 0, size = sizeof(value), type = 0;
    bool disabled = RegQueryValueExW(key, L"OverlayTestMode", nullptr, &type,
                                     (BYTE*)&value, &size) == ERROR_SUCCESS &&
                    type == REG_DWORD && value == 5;
    RegCloseKey(key);
    return disabled;
}

static bool run_elevated_reg(const wchar_t* args)
{
    wchar_t reg_exe[MAX_PATH];
    if (GetSystemDirectoryW(reg_exe, MAX_PATH) == 0)
        return false;
    wcscat_s(reg_exe, MAX_PATH, L"\\reg.exe");

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"runas";
    sei.lpFile = reg_exe;
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei))
        return false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 5000);
        CloseHandle(sei.hProcess);
    }
    return true;
}

static bool set_mpo_disabled(bool disable)
{
    wchar_t args[512];
    if (disable) {
        swprintf_s(args, L"add \"HKLM\\SOFTWARE\\Microsoft\\Windows\\Dwm\" /v OverlayTestMode "
                         L"/t REG_DWORD /d 5 /f");
    } else {
        swprintf_s(args, L"delete \"HKLM\\SOFTWARE\\Microsoft\\Windows\\Dwm\" /v OverlayTestMode /f");
    }
    if (!run_elevated_reg(args))
        return false;
    return disable ? mpo_disabled() : !mpo_disabled();
}

bool read_setting(int setting)
{
    switch (setting) {
    case SETTING_STARTUP: return is_startup_enabled();
    case SETTING_START_IN_TRAY: return g_start_minimized;
    case SETTING_CLOSE_TO_TRAY: return g_close_to_tray;
    case SETTING_TOPMOST: return g_always_on_top;
    case SETTING_REMEMBER_POSITION: return g_remember_pos;
    case SETTING_UPDATES: return g_update_auto;
    case SETTING_MPO: return mpo_disabled();
    case SETTING_SPECTRUM: return g_spectrum;
    case SETTING_WINDOWS_ACCENT: return reg_get_dword(L"ThemeWindowsAccent", 0) != 0;
    }
    return false;
}

static bool flip(bool* value, const wchar_t* name)
{
    *value = !*value;
    reg_set_dword(name, *value ? 1 : 0);
    return *value;
}

static void theme_changed();

void toggle_setting(int setting)
{
    HWND hwnd = g_main_hwnd;
    switch (setting) {
    case SETTING_STARTUP:
        set_startup_enabled(hwnd, !is_startup_enabled());
        break;
    case SETTING_START_IN_TRAY:
        flip(&g_start_minimized, L"StartMinimized");
        break;
    case SETTING_CLOSE_TO_TRAY:
        flip(&g_close_to_tray, L"MinimizeOnClose");
        break;
    case SETTING_TOPMOST:
        SetWindowPos(hwnd, flip(&g_always_on_top, L"AlwaysOnTop") ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    case SETTING_REMEMBER_POSITION:
        if (flip(&g_remember_pos, L"RememberWindowPosition"))
            save_window_position(hwnd);
        break;
    case SETTING_UPDATES:
        if (flip(&g_update_auto, L"UpdateCheckEnabled"))
            maybe_auto_update_check(hwnd);
        break;
    case SETTING_SPECTRUM:
        flip(&g_spectrum, L"Spectrum");
        break;
    case SETTING_WINDOWS_ACCENT:
        reg_set_dword(L"ThemeWindowsAccent", read_setting(setting) ? 0 : 1);
        theme_changed();
        break;
    case SETTING_MPO: {
        const bool target = !mpo_disabled();
        if (set_mpo_disabled(target)) {
            // Tells the uninstaller whether this system-wide change came from LightAPO.
            reg_set_dword(L"MpoDisabledByApp", target ? 1 : 0);
            prompt_alert(hwnd, "Restart required",
                         target ? "Multi-Plane Overlay is off.\n\nRestart Windows to apply the change."
                                : "Multi-Plane Overlay is back on.\n\nRestart Windows to apply the change.");
        } else {
            set_status("Not changed: Windows needs administrator permission");
        }
        break;
    }
    }
    repaint();
}

// ---- Microphone ----

std::string mic_format_label(const MicFormat& f)
{
    return format_text("%.4g kHz, %d-bit", f.sample_rate / 1000.0, f.bits);
}

static void refresh_microphone()
{
    MicState m;
    m.devices = microphones();
    for (size_t i = 0; i < m.devices.size(); i++)
        if (m.devices[i].id == mic_selected())
            m.chosen = (int)i;
    for (size_t i = 0; i < m.devices.size() && m.chosen < 0; i++)
        if (m.devices[i].is_default)
            m.chosen = (int)i;
    if (m.chosen < 0 && !m.devices.empty())
        m.chosen = 0;
    mic_select(m.chosen < 0 ? L"" : m.devices[m.chosen].id);
    if (m.chosen >= 0) {
        mic_read_volume(&m.volume, &m.muted);
        m.boost_ok = mic_read_boost(&m.boost, &m.boost_min, &m.boost_max, &m.boost_step);
        m.agc_ok = mic_read_agc(&m.agc);
        m.ns_ok = rtk_mic_read_ns(mic_selected(), &m.ns);
        m.aec_ok = rtk_mic_read_aec(mic_selected(), &m.aec);
        m.format_ok = mic_get_format(&m.format);
        m.formats = mic_formats();
    }
    g_mic = m;
}

void choose_microphone(int index)
{
    mic_select(g_mic.devices[index].id);
    refresh_microphone();
    repaint();
}

// Listens only while the page with the level is on screen.
static void update_mic_level(HWND hwnd)
{
    if (g_page != PAGE_MICROPHONE || g_mic.chosen < 0 || !IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        mic_level_stop();
        g_mic_level = 0.0f;
        return;
    }
    mic_level_start();
    const float now = std::max(mic_level(), g_mic_level * 0.85f), shown = now < 0.0005f ? 0.0f : now;
    if (shown != g_mic_level) {
        g_mic_level = shown;
        invalidate_logical(hwnd, 240, 145, 1092, 189);
    }
}

static void microphone_changed(bool ok, const char* error)
{
    if (ok)
        refresh_microphone();
    else
        set_status(error);
    repaint();
}

void set_mic_volume(double percent)
{
    const float v = (float)clamp_d(percent / 100.0, 0.0, 1.0);
    if (mic_set_volume(v))
        g_mic.volume = v;
    repaint();
}

void toggle_mic_mute()
{
    microphone_changed(mic_set_muted(!g_mic.muted), "The microphone could not be muted");
}

void set_mic_boost(double db)
{
    microphone_changed(mic_set_boost((float)db), "The boost could not be changed");
}

void toggle_mic_agc()
{
    microphone_changed(mic_set_agc(!g_mic.agc), "Automatic gain could not be changed");
}

void toggle_mic_noise()
{
    microphone_changed(rtk_mic_set_ns(mic_selected(), !g_mic.ns), "Noise suppression could not be changed");
}

void toggle_mic_echo()
{
    microphone_changed(rtk_mic_set_aec(mic_selected(), !g_mic.aec), "Echo cancellation could not be changed");
}

void set_mic_format(int index)
{
    if (index >= 0 && index < (int)g_mic.formats.size())
        microphone_changed(mic_set_format(g_mic.formats[index]), "The format could not be changed");
}

void reset_mic_format()
{
    microphone_changed(mic_reset_format(), "The format could not be changed");
}

// ---- Connectors ----

static bool is_realtek(const SoundCard& card)
{
    return g_realtek_detected && card.name.find("Realtek") != std::string::npos;
}

bool card_is_realtek()
{
    return g_card < (int)g_cards.size() && is_realtek(g_cards[g_card]);
}

static void refresh_connectors()
{
    const std::string shown = g_card < (int)g_cards.size() ? g_cards[g_card].name : "";
    g_inputs_separate = g_front_popup_disabled = false;
    g_cards = sound_cards();
    g_card = -1;
    int best = -1;
    for (int i = 0; i < (int)g_cards.size(); i++) {
        SoundCard& card = g_cards[i];
        if (is_realtek(card)) {
            std::vector<Jack> pins;
            if (rtk_get_jack_pins(&pins)) {
                place_connectors(pins, card.connectors);
                card.connectors = pins;
            }
            g_front_popup_disabled = rtk_popup_disabled();
            rtk_get_recording_separate(&g_inputs_separate);
        }
        // First the card with something to change, then one with connectors, then the one in use.
        const int value = (is_realtek(card) && !card.connectors.empty() ? 4 : 0) + (!card.connectors.empty() ? 2 : 0) + (card.is_default ? 1 : 0);
        if (value > best) {
            best = value;
            g_card = i;
        }
    }
    for (int i = 0; i < (int)g_cards.size(); i++)
        if (g_cards[i].name == shown)
            g_card = i;
    g_card = std::max(0, g_card);
}

void choose_card(int index)
{
    g_card = index;
    repaint();
}

static void connectors_changed(bool ok)
{
    if (!ok)
        set_status("The Realtek driver did not accept the change");
    refresh_connectors();
    repaint();
}

void toggle_front_popup()
{
    connectors_changed(rtk_set_popup_disabled(!rtk_popup_disabled()));
}

void toggle_inputs_separate()
{
    connectors_changed(rtk_set_recording_separate(!g_inputs_separate));
}

void set_jack_role(int index, unsigned role)
{
    connectors_changed(rtk_retask_jack(g_cards[g_card].connectors[index].widget, role));
}

// ---- Updates ----

static void show_tray_status_summary()
{
    char body[256];
    tray_status_summary(g_cfg.enabled, g_profile.c_str(), body, sizeof(body));
    show_tray_notification("LightAPO", body);
}

struct UpdateResult {
    bool manual;
    bool ok;
    std::string latest;
    std::string url;
};

struct UpdateJob {
    HWND hwnd;
    bool manual;
};

static bool update_available()
{
    if (g_update_latest.empty())
        return false;
    AppVersion current{ LIGHTAPO_VERSION_MAJOR, LIGHTAPO_VERSION_MINOR, LIGHTAPO_VERSION_PATCH };
    return version_is_newer(g_update_latest.c_str(), current);
}

static bool http_get_latest_release(std::string& body)
{
    HINTERNET session = WinHttpOpen(L"LightAPO/" LIGHTAPO_VERSION_WIDE,
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        session = WinHttpOpen(L"LightAPO/" LIGHTAPO_VERSION_WIDE,
                              WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return false;
    WinHttpSetTimeouts(session, 3000, 3000, 3000, 5000);
    HINTERNET connect = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        return false;
    }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET",
                                           L"/repos/LightSuite/LightAPO/releases/latest",
                                           nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    bool ok = false;
    if (request) {
        const wchar_t* headers =
            L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        if (WinHttpSendRequest(request, headers, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0, status_size = sizeof(status);
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                    WINHTTP_NO_HEADER_INDEX) &&
                status == 200) {
                DWORD available = 0;
                while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
                    if (body.size() + available > 262144)
                        break;
                    std::string chunk((size_t)available, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(request, &chunk[0], available, &read) || read == 0)
                        break;
                    body.append(chunk.data(), (size_t)read);
                }
                ok = !body.empty();
            }
        }
        WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

static DWORD WINAPI update_check_thread(LPVOID param)
{
    UpdateJob* job = (UpdateJob*)param;
    HWND hwnd = job->hwnd;
    UpdateResult* res = new UpdateResult();
    res->manual = job->manual;
    res->ok = false;
    delete job;

    std::string body;
    if (http_get_latest_release(body)) {
        std::string version, url;
        if (parse_latest_release(body, &version, &url)) {
            res->ok = true;
            res->latest = version;
            res->url = url;
        }
    }
    if (!PostMessageA(hwnd, WM_UPDATE_RESULT, 0, (LPARAM)res))
        delete res;
    return 0;
}

static void start_update_check(HWND hwnd, bool manual)
{
    if (g_update_checking)
        return;
    g_update_checking = true;
    g_update_error = false;
    UpdateJob* job = new UpdateJob();
    job->hwnd = hwnd;
    job->manual = manual;
    HANDLE thread = CreateThread(nullptr, 0, update_check_thread, job, 0, nullptr);
    if (!thread) {
        delete job;
        g_update_checking = false;
        g_update_error = true;
        log_line("update check: could not start worker thread");
    } else {
        CloseHandle(thread);
    }
    repaint();
}

static void notify_update_once()
{
    if (!update_available())
        return;
    const std::wstring latest = utf8_to_wide(g_update_latest);
    if (reg_get_string(L"UpdateNotifiedVersion") == latest)
        return;
    const std::string body = "Version " + g_update_latest + " is available. Open Settings, Help to get it.";
    show_tray_notification("LightAPO update available", body.c_str());
    reg_set_string(L"UpdateNotifiedVersion", latest);
}

static void maybe_auto_update_check(HWND hwnd)
{
    if (!g_update_auto || g_update_checking)
        return;
    const DWORD now = (DWORD)time(nullptr);
    const DWORD last = reg_get_dword(L"UpdateLastCheck", 0);
    if (last != 0 && now >= last && (now - last) < 86400)
        notify_update_once();
    else
        start_update_check(hwnd, false);
}

static void handle_update_result(const UpdateResult& res)
{
    g_update_checking = false;
    g_update_checked = true;
    g_update_error = !res.ok;
    if (res.ok) {
        reg_set_dword(L"UpdateLastCheck", (DWORD)time(nullptr));
        g_update_latest = res.latest;
        g_update_url = res.url;
        reg_set_string(L"UpdateLatestVersion", utf8_to_wide(g_update_latest));
        reg_set_string(L"UpdateLatestUrl", utf8_to_wide(g_update_url));
        log_line("update check ok (%s): latest=%s current=" LIGHTAPO_VERSION_ANSI,
                 res.manual ? "manual" : "auto", g_update_latest.c_str());
        notify_update_once();
    } else {
        log_line("update check failed (%s)", res.manual ? "manual" : "auto");
    }
    repaint();
}

static void open_update_url()
{
    if (g_update_url.rfind("https://github.com/LightSuite/LightAPO/releases/", 0) != 0)
        return;
    ShellExecuteW(nullptr, L"open", utf8_to_wide(g_update_url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::string update_status()
{
    return g_update_checking    ? "Checking"
           : update_available() ? "Version " + g_update_latest + " is available"
           : g_update_error     ? "Could not check. Is this PC connected to the internet?"
           : g_update_checked   ? "Up to date"
                                : "Not checked yet";
}

bool update_ready()
{
    return update_available();
}

bool update_checking()
{
    return g_update_checking;
}

void update_pressed()
{
    if (update_available())
        open_update_url();
    else
        start_update_check(g_main_hwnd, true);
}

// ---- Diagnostics ----

DiagnosticsSnapshot diagnostics_snapshot()
{
    DiagnosticsSnapshot s;
    s.ui_scale = g_scale;
    s.theme = kThemeNames[theme_choice().theme];
    const OutputInfo output = default_output();
    s.output = output.name;
    s.output_rate = output.sample_rate;
    s.output_bits = output.bits;
    s.output_channels = output.channels;
    s.effect_working = g_out.active;
    for (const SoundCard& card : sound_cards())
        s.cards.push_back(card.name + (card.link == CardLink::Usb ? " (USB)" : card.link == CardLink::Bluetooth ? " (Bluetooth)" : ""));
    s.realtek_driver = g_driver_version;
    s.eq_enabled = g_cfg.enabled;
    s.eq_mode = g_cfg.mode == EQ_SIMPLE ? "Simple" : g_cfg.mode == EQ_ADVANCED ? "Advanced" : "Original";
    s.band_count = g_cfg.mode == EQ_ORIGINAL ? (int)g_cfg.bands.size() : (int)eq_points(g_cfg).size();
    s.preamp_db = g_cfg.preamp_db;
    s.bass_db = g_cfg.lowshelf_gain_db;
    s.bass_hz = g_cfg.lowshelf_fc;
    s.auto_clip = g_auto_clip;
    s.limiter_enabled = g_cfg.limiter_enabled;
    s.limiter_ceiling_db = g_cfg.limiter_ceiling_db;
    s.limiter_release_ms = g_cfg.limiter_release_ms;
    s.recorder_source = g_rec_source == RECORDER_SOURCE_MIC ? "microphone" : g_rec_source == RECORDER_SOURCE_BOTH
        ? std::string("microphone and PC audio, auto level ") + (g_rec_auto_level ? "on" : "off") : "PC audio";
    s.latest_version = g_update_latest;
    add_system_details(&s);
    return s;
}

// ---- Recorder ----

static void finish_recording(HWND hwnd, bool copy_to_clipboard, bool notify)
{
    set_status("Saving the recording");
    UpdateWindow(hwnd);
    SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_WAIT));
    recorder_stop();
    g_rec_ui_active = false;
    SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
    const std::string err = recorder_last_error();
    if (!err.empty()) {
        log_line("recording save failed: %s", err.c_str());
        prompt_alert(hwnd, "Recorder", err.c_str());
        set_status("The recording could not be saved");
        return;
    }
    const std::string file = recorder_last_file();
    log_line("recording saved: %s", file.c_str());
    const size_t slash = file.find_last_of("\\/");
    const std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
    const bool copied = copy_to_clipboard && !file.empty() && copy_file_to_clipboard(hwnd, utf8_to_wide(file));
    set_status(copied ? "Saved and copied" : "Saved in Recordings");
    if (notify) {
        if (copied)
            show_tray_notification("Recording saved and copied", (name + "\nCopied to clipboard. Press Ctrl+V to paste.").c_str());
        else
            show_tray_notification("Recording saved", name.c_str());
    }
}

static void recording_changed()
{
    update_tray_icon(g_main_hwnd, g_cfg.enabled, recorder_is_recording());
    repaint();
}

void toggle_recording()
{
    if (recorder_is_recording()) {
        finish_recording(g_main_hwnd, false, false);
    } else {
        g_rec_level[0] = g_rec_level[1] = g_rec_mic_level = 0.0f;
        recorder_set_manual_gains(g_rec_mic_db, g_rec_pc_db);
        if (recorder_start(g_rec_source, g_rec_auto_level, g_rec_mic)) {
            g_rec_ui_active = true;
        } else {
            std::string err = recorder_last_error();
            log_line("recorder start failed: %s", err.empty() ? "unknown error" : err.c_str());
            prompt_alert(g_main_hwnd, "Recorder", err.empty() ? "The recording could not start." : err.c_str());
        }
    }
    recording_changed();
}

void toggle_recording_pause()
{
    if (!recorder_is_recording())
        return;
    if (recorder_is_paused())
        recorder_resume();
    else
        recorder_pause();
    repaint();
}

void set_rec_auto_level(bool on)
{
    g_rec_auto_level = on;
    reg_set_dword(L"RecorderAutoLevel", on ? 1 : 0);
    recorder_set_auto_level(on);
    repaint();
}

void set_rec_source(int source)
{
    if (recorder_is_recording())
        return;
    g_rec_source = source;
    reg_set_dword(L"RecorderSource", (DWORD)source);
    repaint();
}

void set_rec_microphone(const std::wstring& id)
{
    g_rec_mic = id;
    reg_set_string(L"RecorderMicrophone", id);
    repaint();
}

void set_rec_gain(bool mic, double db)
{
    db = clamp_d(db, -24.0, 24.0);
    (mic ? g_rec_mic_db : g_rec_pc_db) = (float)db;
    if (g_rec_auto_level)
        set_rec_auto_level(false);
    reg_set_dword(mic ? L"RecorderMicDb" : L"RecorderStereoDb", (DWORD)(int)std::lround(db * 10.0));
    recorder_set_manual_gains(g_rec_mic_db, g_rec_pc_db);
    repaint();
}

static void draw_plain_button(HDC dc, int l, int t, int r, int b, const char* text, bool hover, bool pressed, bool disabled)
{
    const COLORREF fill = disabled ? g_theme.control : pressed && hover ? g_theme.control_pressed
                          : hover ? g_theme.control_hover : g_theme.control;
    fill_round(dc, (float)l, (float)t, (float)r, (float)b, (float)g_theme.radius_in, fill, &g_theme.mark);
    draw_text(dc, text, l, t, r - l, b - t, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font, disabled ? g_theme.text2 : g_theme.text);
}

static void draw_action_button(HDC dc, int l, int t, int r, int b, const char* text, COLORREF base, bool hover, bool pressed)
{
    const COLORREF fill = pressed && hover ? mix_color(base, RGB(0, 0, 0), 0.18) : hover ? mix_color(base, RGB(255, 255, 255), 0.14) : base;
    fill_round(dc, (float)l, (float)t, (float)r, (float)b, (float)g_theme.radius_in, fill);
    draw_text(dc, text, l, t, r - l, b - t, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.on_green);
}

void open_recordings()
{
    RecordingsHost host;
    host.icon_big = g_icon_big;
    host.icon_small = g_icon_small;
    host.theme = &g_theme;
    host.scale = &g_scale;
    host.font = &g_font;
    host.small_font = &g_small_font;
    host.header_font = &g_header_font;
    host.fill_round = fill_round;
    host.draw_text = draw_text;
    host.draw_plain_button = draw_plain_button;
    host.draw_action_button = draw_action_button;
    host.style_title_bar = apply_title_bar;
    host.wide_to_utf8 = wide_to_utf8;
    open_recordings_window(g_main_hwnd, host);
}

void open_recordings_folder()
{
    ShellExecuteW(nullptr, L"open", recorder_save_folder_wide().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---- Equalizer and output ----

void open_presets()
{
    open_presets_window(g_main_hwnd);
}

void save_preset()
{
    action_save_prompt(g_main_hwnd);
}

void revert_preset()
{
    select_profile(g_main_hwnd, g_profile);
}

static bool save_now()
{
    KillTimer(g_main_hwnd, TIMER_SAVE);
    g_save_pending = false;
    const bool ok = write_engine_config();
    if (!ok)
        set_status("The change could not be saved");
    return ok;
}

void eq_changed()
{
    g_unsaved = true;
    g_save_pending = true;
    SetTimer(g_main_hwnd, TIMER_SAVE, 180, nullptr);
    repaint();
}

void toggle_eq()
{
    g_cfg.enabled = !g_cfg.enabled;
    save_now();
    update_tray_icon(g_main_hwnd, g_cfg.enabled, recorder_is_recording());
    repaint();
}

bool auto_clip()
{
    return g_auto_clip;
}

void toggle_auto_clip()
{
    flip(&g_auto_clip, L"AutoClip");
    g_clip_last_tick = 0;
    g_clip_last_reduce = 0;
    repaint();
}

void reset_max()
{
    if (g_meter)
        InterlockedIncrement(&g_meter->max_reset);
}

void reset_loudness()
{
    if (g_meter)
        InterlockedIncrement(&g_meter->lufs_reset);
}

void set_volume(double volume)
{
    if (output_set_volume((float)clamp_d(volume, 0.0, 1.0)))
        g_out.volume = (float)volume;
    repaint();
}

void toggle_mixer()
{
    if (!flip(&g_mixer_open, L"MixerOpen"))
        mixer_end_solo(); // nothing on screen would tell why the other apps are silent
    mixer_refresh();
    repaint();
}

// ---- Tray ----

static void show_window(HWND hwnd)
{
    ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(hwnd);
}

static void present_tray_menu(HWND hwnd)
{
    TrayMenuHost host = {};
    host.hwnd = hwnd;
    host.flags.update_available = update_available();
    host.flags.update_version = g_update_latest.c_str();
    host.flags.eq_enabled = g_cfg.enabled;
    host.flags.auto_clip = g_auto_clip;
    host.flags.limiter_enabled = g_cfg.limiter_enabled;
    host.flags.limiter_ceiling_db = g_cfg.limiter_ceiling_db;
    host.flags.limiter_release_ms = g_cfg.limiter_release_ms;
    host.flags.recording = recorder_is_recording();
    host.flags.paused = recorder_is_paused();
    host.flags.auto_level = g_rec_auto_level;
    host.flags.rec_source = g_rec_source;
    host.profiles = &g_profiles;
    host.profile = &g_profile;
    host.show_window = show_window;
    host.open_update = [](HWND) { open_update_url(); };
    host.toggle_eq = [](HWND) { toggle_eq(); };
    host.toggle_clip_guard = [](HWND) { toggle_auto_clip(); };
    host.set_limiter_enabled = [](HWND, bool on) { g_cfg.limiter_enabled = on; g_unsaved = true; save_now(); repaint(); };
    host.set_limiter_ceiling = [](HWND, double db) { g_cfg.limiter_ceiling_db = db; g_unsaved = true; save_now(); repaint(); };
    host.set_limiter_release = [](HWND, double ms) { g_cfg.limiter_release_ms = ms; g_unsaved = true; save_now(); repaint(); };
    host.open_presets = open_presets_window;
    host.open_mixer = [](HWND h) {
        show_page(PAGE_MAIN);
        if (!g_mixer_open)
            toggle_mixer();
        show_window(h);
    };
    host.open_settings = [](HWND h) { show_page(PAGE_GENERAL); show_window(h); };
    host.open_recordings = [](HWND) { open_recordings(); };
    host.toggle_record = [](HWND h) {
        if (recorder_is_recording()) {
            finish_recording(h, true, true);
            recording_changed();
        } else {
            toggle_recording();
        }
    };
    host.toggle_pause = [](HWND) { toggle_recording_pause(); };
    host.set_auto_level = [](HWND, bool on) { set_rec_auto_level(on); };
    host.set_rec_source = [](HWND, int source) { set_rec_source(source); };
    host.select_profile = select_profile;
    host.quit = [](HWND h) { g_really_quit = true; DestroyWindow(h); };
    show_tray_menu(host);
}

// ---- config.txt ----

static bool read_config_stamp(ULONGLONG& mtime, DWORD& size)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(lighteq_config_path(), GetFileExInfoStandard, &fad))
        return false;
    ULARGE_INTEGER t;
    t.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    t.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    mtime = t.QuadPart;
    size = fad.nFileSizeLow;
    return true;
}

static bool write_engine_config()
{
    LightEqConfig out = g_cfg;
    if (!out.enabled) {
        out = default_lighteq_config();
        out.enabled = false;
        out.limiter_enabled = g_cfg.limiter_enabled;
        out.limiter_ceiling_db = g_cfg.limiter_ceiling_db;
        out.limiter_release_ms = g_cfg.limiter_release_ms;
        out.limiter_lookahead_ms = g_cfg.limiter_lookahead_ms;
    }
    const bool ok = save_atomic(out);
    if (ok)
        g_config_stamp_valid = read_config_stamp(g_config_mtime, g_config_size);
    return ok;
}

static void check_external_config_change(HWND hwnd)
{
    if (g_down || g_save_pending)
        return;
    ULONGLONG mtime = 0;
    DWORD size = 0;
    if (!read_config_stamp(mtime, size) ||
        (g_config_stamp_valid && mtime == g_config_mtime && size == g_config_size))
        return;
    LightEqConfig cfg;
    if (!load_lighteq_config(lighteq_config_path(), &cfg) || cfg.bands.empty())
        return; // External write may still be in progress.
    g_cfg = cfg;
    g_unsaved = false;
    g_config_stamp_valid = read_config_stamp(g_config_mtime, g_config_size);
    log_line("config reloaded from disk");
    update_tray_icon(hwnd, g_cfg.enabled, recorder_is_recording());
    repaint();
}

static void paint_prompt_button(HDC dc, int l, int t, int r, int b, const char* text, bool hover, bool pressed)
{
    draw_plain_button(dc, l, t, r, b, text, hover || pressed, pressed, false);
}

static void paint_prompt(HDC dc, PromptState* st)
{
    fill_round(dc, 0, 0, 420, 150, 0, g_theme.bg);
    fill_panel(dc, 10, 10, 410, 140, (float)g_theme.radius, g_theme.card, g_theme.card2, &g_theme.card_border, Relief::Raised);
    if (!st)
        return;
    if (st->input) {
        draw_text(dc, st->label, 26, 22, 358, 18, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
        fill_round(dc, 26, 46, 394, 80, (float)g_theme.radius_in, g_theme.control, &g_theme.mark);
    } else {
        RECT calc = { 0, 0, px(358), 0 };
        HFONT old = (HFONT)SelectObject(dc, g_font);
        DrawTextA(dc, st->label, -1, &calc, DT_CENTER | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        SelectObject(dc, old);
        const int th = std::max(18, (int)std::lround((calc.bottom - calc.top) / g_scale));
        draw_text(dc, st->label, 26, 16 + (76 - th) / 2, 368, th + 4, DT_CENTER | DT_WORDBREAK, g_font, g_theme.text);
    }
    if (st->alert) {
        paint_prompt_button(dc, 168, 98, 252, 128, st->ok_text, st->hover_ok, st->pressed_ok);
    } else {
        paint_prompt_button(dc, 206, 98, 290, 128, st->ok_text, st->hover_ok, st->pressed_ok);
        paint_prompt_button(dc, 300, 98, 384, 128, st->cancel_text, st->hover_cancel, st->pressed_cancel);
    }
}

// ---- Theme, title bar and DPI ----

ThemeChoice theme_choice()
{
    ThemeChoice c;
    c.theme = (int)reg_get_dword(L"Theme", THEME_DARK);
    c.tone = (int)reg_get_dword(L"ThemeTone", TONE_NEUTRAL);
    c.accent = (int)reg_get_dword(L"ThemeAccent", ACCENT_VIOLET);
    if (c.theme < 0 || c.theme >= THEME_COUNT)
        c.theme = THEME_DARK;
    if (reg_get_dword(L"ThemeWindowsAccent", 0)) {
        // Windows uses "Light 2" on dark and "Dark 1" on light.
        BYTE palette[32];
        DWORD bytes = sizeof(palette);
        if (RegGetValueW(HKEY_CURRENT_USER,
                         L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                         L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &bytes) == ERROR_SUCCESS &&
            bytes == sizeof(palette)) {
            const BYTE* p = palette + (c.theme == THEME_LIGHT ? 4 : 1) * 4;
            c.use_windows_accent = true;
            c.windows_accent = RGB(p[0], p[1], p[2]);
        }
    }
    return c;
}

static void load_fonts()
{
    ui_fonts_reset();
    g_font = ui_font(14);
    g_small_font = ui_font(11);
    g_small_bold_font = ui_font(11, true);
    g_title_font = ui_font(14, true);
    g_header_font = ui_font(24, true);
}

// Title bar matching the window. Loaded at run time; ignored on older Windows.
static void apply_title_bar(HWND hwnd)
{
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm)
        return;
    typedef HRESULT (WINAPI *SetAttr)(HWND, DWORD, LPCVOID, DWORD);
    SetAttr set_attr = reinterpret_cast<SetAttr>(
        reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    if (set_attr) {
        const BOOL dark = g_theme.dark ? TRUE : FALSE;
        set_attr(hwnd, 20, &dark, sizeof(dark));                   // immersive dark mode
        set_attr(hwnd, 35, &g_theme.title, sizeof(g_theme.title)); // caption color
        set_attr(hwnd, 36, &g_theme.title_text, sizeof(g_theme.title_text)); // caption text
    }
    FreeLibrary(dwm);
}

static void theme_changed()
{
    g_theme = make_theme(theme_choice());
    load_fonts();
    apply_title_bar(g_main_hwnd);
    help_boxes(g_main_hwnd);
    repaint();
}

void set_theme(int theme)
{
    reg_set_dword(L"Theme", (DWORD)theme);
    theme_changed();
}

void set_theme_colors(int tone, int accent)
{
    if (tone >= 0)
        reg_set_dword(L"ThemeTone", (DWORD)tone);
    if (accent >= 0) {
        reg_set_dword(L"ThemeAccent", (DWORD)accent);
        reg_set_dword(L"ThemeWindowsAccent", 0);
    }
    theme_changed();
}

static void* user32_proc(const char* name)
{
    return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), name));
}

static void enable_dpi_awareness()
{
    typedef BOOL (WINAPI *Fn)(HANDLE);
    Fn fn = reinterpret_cast<Fn>(user32_proc("SetProcessDpiAwarenessContext"));
    if (!fn || !fn(reinterpret_cast<HANDLE>(-4)))   // per monitor v2
        SetProcessDPIAware();
}

static UINT window_dpi(HWND hwnd)
{
    typedef UINT (WINAPI *Fn)(HWND);
    Fn fn = reinterpret_cast<Fn>(user32_proc("GetDpiForWindow"));
    if (fn)
        return fn(hwnd);
    HDC dc = GetDC(hwnd);
    const UINT dpi = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(hwnd, dc);
    return dpi;
}

static SIZE window_size(DWORD style, UINT dpi)
{
    RECT rc = { 0, 0, px((float)kClientW), px((float)kClientH) };
    typedef BOOL (WINAPI *Fn)(LPRECT, DWORD, BOOL, DWORD, UINT);
    Fn fn = reinterpret_cast<Fn>(user32_proc("AdjustWindowRectExForDpi"));
    if (fn)
        fn(&rc, style, FALSE, 0, dpi);
    else
        AdjustWindowRect(&rc, style, FALSE);
    return { rc.right - rc.left, rc.bottom - rc.top };
}

// Use the monitor's DPI, but never make the window larger than the work area.
static float fit_scale(UINT dpi, const RECT& work)
{
#ifdef LIGHTAPO_TEST_INSTANCE // the tests look at every scale on any screen
    if (const DWORD percent = reg_get_dword(L"TestScale", 0))
        return percent / 100.0f;
#endif
    const float max_w = (float)(work.right - work.left) / (float)(kClientW + 16);
    const float max_h = (float)(work.bottom - work.top) / (float)(kClientH + 40);
    return std::min(dpi / 96.0f, std::min(max_w, max_h));
}

// ---- The page on screen ----

static void build_page(Ui& ui)
{
    if (g_page == PAGE_MAIN)
        main_page(ui);
    else
        settings_page(ui);
}

static std::vector<Control> page_items()
{
    Ui ui;
    build_page(ui);
    return ui.controls;
}

// In Tab order, for the keyboard, screen readers and UI tests.
// Windows adds the text boxes by itself, so only the keyboard needs them here.
static std::vector<AccControl> page_list(bool boxes)
{
    std::vector<AccControl> out;
    for (const Control& c : page_items())
        if ((c.look != Look::Node || c.on) && (c.look != Look::Window || boxes)) // the keyboard moves only the chosen point
            out.push_back(c);
    if (g_status[0]) {
        const int l = kClientW / 2 - 150, t = kClientH - 50;
        out.push_back(make_control(Look::Text, "status", g_status, l, t, 300, 32));
    }
    return out;
}

static std::vector<AccControl> page_controls()
{
    return page_list(false);
}

static void paint_page(HDC dc)
{
    RECT clip;
    GetClipBox(dc, &clip);
    HBRUSH bg = CreateSolidBrush(g_theme.bg);
    FillRect(dc, &clip, bg);
    DeleteObject(bg);

    Ui ui;
    ui.dc = dc;
    ui.hot = g_hot;
    ui.down = g_down;
    build_page(ui);
    const HWND focus = GetFocus();
    const Control* focused = g_focus_visible && (focus == g_main_hwnd || IsChild(g_main_hwnd, focus)) ? find_control(ui.controls, g_focus_id) : nullptr;
    if (focused)
        draw_focus(dc, *focused);
    const Control* tip = g_tip_id && !g_down ? find_control(ui.controls, g_tip_id) : nullptr;
    if (tip && !tip->tip.empty())
        draw_tip(dc, tip->tip, *tip, kClientW, kClientH);
    if (g_status[0]) {
        const int w = text_width(g_status, ui_font(13, true)) + 40, l = (kClientW - w) / 2, t = kClientH - 50;
        fill_round(dc, (float)l, (float)t, (float)(l + w), t + 32.0f, g_theme.radius ? 16.0f : 0.0f, g_theme.text);
        draw_text(dc, g_status, l, t, w, 32, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui_font(13, true), g_theme.bg);
    }
}

static int focused_control()
{
    return GetFocus() == g_main_hwnd && acc_find(page_controls(), g_focus_id) ? g_focus_id : 0;
}

static void set_tip(int id, UINT wait_ms)
{
    if (g_tip_id)
        repaint();
    g_tip_id = 0;
    KillTimer(g_main_hwnd, TIMER_TIP);
    if (id && wait_ms)
        SetTimer(g_main_hwnd, TIMER_TIP, wait_ms, nullptr);
}

static void focus_control(HWND hwnd, int id)
{
    g_focus_id = id;
    g_focus_visible = true;
    g_hot = 0;
    set_tip(id, 700);
    InvalidateRect(hwnd, nullptr, FALSE);
    const std::vector<Control> all = page_items();
    const Control* c = find_control(all, id);
    if (c && c->look == Look::Window)
        c->press();
}

void text_box_focused(int id)
{
    if (id == g_focus_id && g_focus_visible)
        return;
    g_focus_id = id;
    g_focus_visible = false;
    repaint();
}

// What the page on screen shows of the sound devices.
static void refresh_devices()
{
    if (g_page == PAGE_MICROPHONE || g_page == PAGE_RECORDING)
        refresh_microphone();
    if (g_page == PAGE_CONNECTORS)
        refresh_connectors();
}

void show_page(int page)
{
    const int from = g_page;
    g_page = page;
    refresh_devices();
    if (page != PAGE_MAIN && from == PAGE_MAIN) {
        refresh_settings_cache();
        maybe_auto_update_check(g_main_hwnd);
    }
    // The keyboard continues from the page just opened, or from the button that led to it.
    if (page == PAGE_MAIN) {
        g_focus_id = control_id("settings");
    } else {
        for (const Control& c : page_items())
            if (c.look == Look::Nav && c.on)
                g_focus_id = c.id;
    }
    g_hot = 0;
    set_tip(0, 0);
    if (IsChild(g_main_hwnd, GetFocus()))
        SetFocus(g_main_hwnd);
    help_boxes(g_main_hwnd);
    repaint();
}

static void activate_control(HWND hwnd, int id)
{
    if (GetCapture() == hwnd)
        return;
    const std::vector<Control> all = page_items();
    const Control* c = find_control(all, id);
    if (c && c->enabled && c->press) {
        const std::function<void()> press = c->press;
        press();
    }
}

static void set_control_value(HWND, int id, double value)
{
    const std::vector<Control> all = page_items();
    const Control* c = find_control(all, id);
    if (!c || !c->enabled || !c->set)
        return;
    value = clamp_d(value, c->min, c->max);
    c->set(control_round(*c, value));
}

static bool handle_control_key(HWND hwnd, WPARAM key, bool repeated)
{
    if (GetCapture() == hwnd)
        return false;
    const std::vector<AccControl> stops = page_list(true);
    if (key == VK_TAB) {
        focus_control(hwnd, acc_next_stop(stops, g_focus_id, GetKeyState(VK_SHIFT) < 0 ? -1 : 1));
        return true;
    }
    const std::vector<Control> all = page_items();
    const Control* c = find_control(all, g_focus_id);
    if (!c || !acc_focusable(*c))
        return false;
    if (key == VK_DELETE && c->remove) {
        c->remove();
        return true;
    }
    if (c->role != AccRole::Slider) {
        if (key != VK_RETURN && key != VK_SPACE)
            return false;
        g_focus_visible = true;
        if (!repeated)
            activate_control(hwnd, c->id);
        return true;
    }
    const int side = key == VK_RIGHT ? 1 : key == VK_LEFT ? -1 : 0;
    if (side && c->side) {
        c->side(side);
        return true;
    }
    if (side && c->group) {
        focus_control(hwnd, acc_next_in_group(stops, c->id, side));
        return true;
    }
    const int steps = key == VK_UP ? 1 : key == VK_DOWN ? -1 : key == VK_PRIOR ? 10 : key == VK_NEXT ? -10 : side;
    if (!steps && key != VK_HOME && key != VK_END)
        return false;
    g_focus_visible = true;
    if (c->set)
        c->set(key == VK_HOME ? c->min : key == VK_END ? c->max : control_step(*c, c->value, steps));
    return true;
}

// ---- Mouse ----

static int logical(int v)
{
    return (int)std::floor(v / g_scale);
}

static POINT mouse_position(LPARAM lp)
{
    return { logical(GET_X_LPARAM(lp)), logical(GET_Y_LPARAM(lp)) };
}

// Length of the travel and position along it, for controls that follow the mouse.
static double fraction_at(const Control& c, int x, int y, double* travel)
{
    double from = 0.0, length = 1.0, at = 0.0;
    if (c.look == Look::Slider) {
        from = c.l + 8.0;
        length = c.r - c.l - 16.0;
        at = (x - from) / length;
    } else {
        const double top = c.look == Look::Band ? c.t + 24.0 : c.t + c.thumb / 2.0;
        const double bottom = c.look == Look::Band ? c.b - 22.0 : c.b - c.thumb / 2.0;
        length = bottom - top;
        at = (bottom - y) / length;
    }
    *travel = length;
    return at;
}

static bool follows_mouse(const Control& c)
{
    return c.look == Look::Fader || c.look == Look::Slider || c.look == Look::Band;
}

static void drag_to(int x, int y)
{
    if (g_drag.drag) {
        const bool fine = GetKeyState(VK_SHIFT) < 0;
        const double speed = g_drag_fine ? 0.2 : 1.0;
        const double to_x = g_drag_x + (x - g_drag_from.x) * speed, to_y = g_drag_y + (y - g_drag_from.y) * speed;
        if (fine != g_drag_fine) {
            g_drag_fine = fine;
            g_drag_from = { x, y };
            g_drag_x = to_x;
            g_drag_y = to_y;
        }
        g_drag.drag(to_x, to_y);
    } else if (g_drag.look == Look::Knob) {
        const bool fine = GetKeyState(VK_SHIFT) < 0;
        const double moved = (g_drag_from.y - y) + (x - g_drag_from.x);
        const double now = clamp_d(g_drag_fraction + moved / (g_drag_fine ? 900.0 : 160.0), 0.0, 1.0);
        if (fine != g_drag_fine) { // continue from here with the other speed
            g_drag_fine = fine;
            g_drag_fraction = now;
            g_drag_from = { x, y };
        }
        g_drag.set(control_value_at(g_drag, now));
    } else {
        double travel;
        g_drag.set(control_value_at(g_drag, fraction_at(g_drag, x, y, &travel) + g_drag_fraction));
    }
}

static void mouse_down(HWND hwnd, POINT p, bool twice)
{
    g_focus_visible = false;
    set_tip(0, 0);
    const std::vector<Control> all = page_items();
    const Control* c = control_at(all, p.x, p.y);
    if (!c || !c->enabled)
        return;
    g_focus_id = c->id;
    if (twice && c->set && !std::isnan(c->def)) {
        const Control copy = *c;
        copy.set(copy.def);
        return;
    }
    if (twice && c->twice) { // what appears there can be dragged without letting go
        const Control copy = *c;
        copy.twice(p.x, p.y);
        mouse_down(hwnd, p, false);
        return;
    }
    g_down = g_hot = c->id;
    g_drag = *c;
    g_drag_from = p;
    SetCapture(hwnd);
    if (c->look == Look::Knob) {
        g_drag_fine = GetKeyState(VK_SHIFT) < 0;
        g_drag_fraction = control_fraction(*c, c->value);
    } else if (follows_mouse(*c)) {
        // Taking the thumb must not move it; pressing elsewhere brings it to the mouse.
        double travel;
        const double offset = control_fraction(*c, c->value) - fraction_at(*c, p.x, p.y, &travel);
        g_drag_fraction = std::fabs(offset * travel) <= 9.0 ? offset : 0.0;
        if (g_drag_fraction == 0.0)
            drag_to(p.x, p.y);
    } else if (c->press && c->drag) {
        g_drag_fine = GetKeyState(VK_SHIFT) < 0;
        g_drag_x = (c->l + c->r) / 2.0;
        g_drag_y = (c->t + c->b) / 2.0;
        const std::function<void()> press = c->press; // a point is chosen as soon as it is taken
        press();
    }
    repaint();
}

static void mouse_move(HWND hwnd, POINT p)
{
#ifndef LIGHTAPO_TEST_INSTANCE // UI tests send their own mouse messages; the real pointer is elsewhere
    TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
    TrackMouseEvent(&tme);
#endif
    if (g_down) {
        if (g_drag.role == AccRole::Slider) {
            drag_to(p.x, p.y);
            return;
        }
        const bool over = p.x >= g_drag.l && p.x < g_drag.r && p.y >= g_drag.t && p.y < g_drag.b;
        if ((over ? g_down : 0) != g_hot) {
            g_hot = over ? g_down : 0;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return;
    }
    const std::vector<Control> all = page_items();
    const Control* c = control_at(all, p.x, p.y);
    const int hot = c ? c->id : 0;
    if (hot != g_hot) {
        g_hot = hot;
        set_tip(c && !c->tip.empty() ? hot : 0, 500);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static void mouse_up(HWND hwnd, POINT p)
{
    if (!g_down)
        return;
    const Control c = g_drag;
    const bool over = p.x >= c.l && p.x < c.r && p.y >= c.t && p.y < c.b;
    g_down = 0;
    if (GetCapture() == hwnd)
        ReleaseCapture();
    if (over && c.press && c.role != AccRole::Slider && c.look != Look::Area)
        c.press();
    repaint();
}

static void right_click(POINT p)
{
    const std::vector<Control> all = page_items();
    const Control* c = control_at(all, p.x, p.y);
    if (!c || !c->enabled || !c->menu || g_down)
        return;
    set_tip(0, 0);
    const std::function<void()> menu = c->menu;
    menu();
}

static void mouse_wheel(HWND hwnd, WPARAM wp, LPARAM lp)
{
    POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    ScreenToClient(hwnd, &p);
    // Precision touchpads send small deltas; add them up.
    g_wheel_accum += GET_WHEEL_DELTA_WPARAM(wp);
    const int steps = g_wheel_accum / WHEEL_DELTA;
    g_wheel_accum -= steps * WHEEL_DELTA;
    if (!steps || g_down)
        return;
    const std::vector<Control> all = page_items();
    const Control* c = control_at(all, logical(p.x), logical(p.y));
    if (!c || !c->enabled)
        return;
    const Control copy = *c;
    if (copy.wheel)
        copy.wheel(steps);
    else if (copy.set)
        copy.set(control_step(copy, copy.value, steps));
}

// ---- Meters ----

static float read_float(volatile LONG* bits)
{
    return leqm_bits_to_float(InterlockedCompareExchange(bits, 0, 0));
}

static void auto_clip_step()
{
    // The limiter already controls peaks, so Auto clip does not lower the preamp.
    if (!g_auto_clip || g_cfg.limiter_enabled)
        return;
    const LONG tick = InterlockedCompareExchange(&g_meter->clip_tick, 0, 0);
    const LONG age = (LONG)((DWORD)GetTickCount() - (DWORD)tick);
    const ULONGLONG now = GetTickCount64();
    if (tick == 0 || age < 0 || age >= 250 || tick == g_clip_last_tick || now - g_clip_last_reduce < 300)
        return;
    g_clip_last_tick = tick;
    g_clip_last_reduce = now;
    const double next = clamp_d(g_cfg.preamp_db - 1.0, kPreampMin, kPreampMax);
    if (next < g_cfg.preamp_db - 0.001) {
        g_cfg.preamp_db = next;
        g_unsaved = true;
        save_now();
        repaint();
    }
}

static void update_meters(HWND hwnd)
{
    OutputMeter m = g_out;
    m.active = false;
    float peak[2] = {}, rms[2] = {};
    if (g_meter && g_meter->magic == LIGHTEQ_METER_MAGIC) {
        const LONG tick = InterlockedCompareExchange(&g_meter->update_tick, 0, 0);
        const LONG age = (LONG)((DWORD)GetTickCount() - (DWORD)tick);
        m.active = g_meter->active && age >= 0 && age < 250;
        if (m.active) {
            peak[0] = read_float(&g_meter->peak_l_bits);
            peak[1] = read_float(&g_meter->peak_r_bits);
            rms[0] = read_float(&g_meter->rms_l_bits);
            rms[1] = read_float(&g_meter->rms_r_bits);
            m.lufs_short = read_float(&g_meter->lufs_short_bits);
        } else {
            m.lufs_short = -200.0f;
        }
        m.reduction_db = m.active ? read_float(&g_meter->limiter_gr_bits) : 0.0f;
        m.max[0] = read_float(&g_meter->max_l_bits);
        m.max[1] = read_float(&g_meter->max_r_bits);
        m.lufs_average = read_float(&g_meter->lufs_average_bits);
        auto_clip_step();
    }
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) {
        g_out = m;
        return;
    }
    for (int ch = 0; ch < 2; ch++) {
        m.peak[ch] = m.active ? m.peak[ch] + (peak[ch] - m.peak[ch]) * 0.5f : m.peak[ch] * 0.93f;
        m.rms[ch] = m.active ? rms[ch] : m.rms[ch] * 0.93f;
        if (m.peak[ch] < 0.0005f)
            m.peak[ch] = 0.0f;
        if (m.rms[ch] < 0.0005f)
            m.rms[ch] = 0.0f;
    }
    static int slow = 0;
    if (++slow % 8 == 0)
        output_volume(&m.volume);
    const bool volume_moved = std::fabs(m.volume - g_out.volume) >= 0.005f;
    const bool changed = m.peak[0] != g_out.peak[0] || m.peak[1] != g_out.peak[1] || m.rms[0] != g_out.rms[0] ||
                         m.rms[1] != g_out.rms[1] || m.max[0] != g_out.max[0] || m.max[1] != g_out.max[1] ||
                         std::fabs(m.lufs_short - g_out.lufs_short) >= 0.05f || std::fabs(m.lufs_average - g_out.lufs_average) >= 0.05f;
    g_out = m;
    if (g_page != PAGE_MAIN)
        return;
    if (changed || volume_moved)
        invalidate_logical(hwnd, 932, 92, kClientW, 566);
}

// The audio engine shares the sound only while the spectrum is on screen.
static void update_spectrum(HWND hwnd)
{
    if (!g_spectrum || g_cfg.mode != EQ_ADVANCED || g_page != PAGE_MAIN || !IsWindowVisible(hwnd) || IsIconic(hwnd))
        spectrum_stop();
    else if (spectrum_update())
        invalidate_logical(hwnd, 13, 61, 923, recorder_top() - 8 - 75);
}

static void update_recorder(HWND hwnd)
{
    const bool recording = recorder_is_recording();
    if (g_rec_ui_active && !recording) {
        g_rec_ui_active = false;
        const std::string err = recorder_last_error();
        if (!err.empty()) {
            log_line("recording stopped: %s", err.c_str());
            prompt_alert(hwnd, "Recorder", recorder_last_file().empty() ? err.c_str() : (err + "\n\nThe recorded audio was saved.").c_str());
        }
        recorder_stop();
        recording_changed();
    }
    const bool active = recording && !recorder_is_paused();
    const RecorderLevels level = recorder_levels();
    const float now[3] = { level.left, level.right, level.mic };
    float* shown[3] = { &g_rec_level[0], &g_rec_level[1], &g_rec_mic_level };
    bool moving = recording;
    for (int i = 0; i < 3; i++) {
        *shown[i] = active ? *shown[i] + (now[i] - *shown[i]) * 0.45f : *shown[i] * 0.85f;
        if (*shown[i] < 0.0005f)
            *shown[i] = 0.0f;
        moving = moving || *shown[i] > 0.0f;
    }
    if (g_page == PAGE_MAIN && moving)
        invalidate_logical(hwnd, 12, recorder_top(), 924, recorder_top() + kRecorderH);
}

// Hidden or minimized, nothing is drawn: Auto clip and the tray icon only need a slow check.
// Auto clip ignores clips older than 250 ms, so the slow interval must stay below that.
static void set_ui_timers(HWND hwnd, bool visible)
{
    const UINT ms = visible ? 33 : 200;
    SetTimer(hwnd, TIMER_METER, ms, nullptr);
    SetTimer(hwnd, TIMER_RECORDER, ms, nullptr);
}

static void handle_timer(HWND hwnd, WPARAM id)
{
    switch (id) {
    case TIMER_TRAY_CLICK:
        KillTimer(hwnd, id);
        show_tray_status_summary();
        break;
    case TIMER_SAVE:
        save_now();
        break;
    case TIMER_TIP:
        KillTimer(hwnd, id);
        g_tip_id = g_focus_visible ? g_focus_id : g_hot;
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case TIMER_METER:
        acc_sync();
        update_meters(hwnd);
        update_spectrum(hwnd);
        update_mic_level(hwnd);
        if (g_mixer_open && g_page == PAGE_MAIN && IsWindowVisible(hwnd) && !IsIconic(hwnd))
            mixer_update_levels(hwnd, recorder_top() + kRecorderH + 8);
        if (g_status[0] && GetTickCount64() >= g_status_until) {
            g_status[0] = '\0';
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case TIMER_RECORDER:
        update_recorder(hwnd);
        break;
    case TIMER_DEVICES:
        KillTimer(hwnd, id);
        refresh_devices();
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case TIMER_UPDATE_START:
        KillTimer(hwnd, id);
        maybe_auto_update_check(hwnd);
        break;
    case TIMER_UPDATE_POLL:
        maybe_auto_update_check(hwnd);
        break;
    case TIMER_CONFIG_WATCH: {
        check_external_config_change(hwnd);
        static int ticks = 0;
        ++ticks;
        const bool visible = IsWindowVisible(hwnd) && !IsIconic(hwnd);
        if (visible && ticks % (g_mixer_open ? 2 : 8) == 0)
            mixer_refresh();
        if (ticks % 4 == 0) {
            if (visible)
                follow_default_output();
            else
                mixer_service();
        }
        break;
    }
    }
}

static void paint_window(HWND hwnd)
{
    HRGN changed = CreateRectRgn(0, 0, 0, 0);
    GetUpdateRgn(hwnd, changed, FALSE);
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    const RECT& part = ps.rcPaint;
    const int w = part.right - part.left, h = part.bottom - part.top;
    HDC mem = CreateCompatibleDC(hdc);
    BITMAPINFO info = {}; // GDI+ is several times faster on this kind of bitmap
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = std::max(1, w);
    info.bmiHeader.biHeight = -std::max(1, h);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    SetViewportOrgEx(mem, -part.left, -part.top, nullptr);
    RECT box;
    if (GetRgnBox(changed, &box) != NULLREGION) { // two separate parts do not paint what is between them
        OffsetRgn(changed, -part.left, -part.top);
        SelectClipRgn(mem, changed);
    }
    DeleteObject(changed);
    if (w > 0 && h > 0)
        paint_page(mem);
    BitBlt(hdc, part.left, part.top, w, h, mem, part.left, part.top, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// Do not lose a change made just before closing.
static void save_pending_change(HWND hwnd)
{
    if (g_save_pending) {
        KillTimer(hwnd, TIMER_SAVE);
        write_engine_config();
        g_save_pending = false;
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_msg_taskbar_created && msg == g_msg_taskbar_created) {
        add_tray_icon(hwnd, g_cfg.enabled, recorder_is_recording());
        return 0;
    }

    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            refresh_settings_cache();
            refresh_devices();
            if (g_page != PAGE_MAIN)
                InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_CREATE:
        g_main_hwnd = hwnd;
        acc_init(hwnd, { page_controls,
                         [](HWND h, int id) { PostMessageA(h, WM_ACC_ACTIVATE, (WPARAM)id, 0); }, // a menu must not block the caller
                         set_control_value,
                         [](HWND h, int id) { SetFocus(h); focus_control(h, id); },
                         focused_control, [] { return g_scale; } });
        open_meter_shared();
        output_volume(&g_out.volume);
        watch_devices(hwnd, WM_DEVICES);
        add_tray_icon(hwnd, g_cfg.enabled, recorder_is_recording());
        set_ui_timers(hwnd, false);
        SetTimer(hwnd, TIMER_UPDATE_START, 4500, nullptr);
        SetTimer(hwnd, TIMER_UPDATE_POLL, 1800000, nullptr);
        SetTimer(hwnd, TIMER_CONFIG_WATCH, 500, nullptr);
        return 0;

    case WM_GETOBJECT: {
        const LRESULT provider = acc_get_object(wp, lp);
        if (provider)
            return provider;
        break;
    }

    case WM_ACC_ACTIVATE:
        activate_control(hwnd, (int)wp);
        return 0;

    case WM_DEVICES: // several arrive together
        SetTimer(hwnd, TIMER_DEVICES, 300, nullptr);
        return 0;

    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (g_focus_visible)
            InvalidateRect(hwnd, nullptr, FALSE);
        break;

    case WM_UPDATE_RESULT:
        if (UpdateResult* res = (UpdateResult*)lp) {
            handle_update_result(*res);
            delete res;
        }
        return 0;

    case WM_SHOW_EXISTING:
        show_window(hwnd);
        return 0;

    case WM_SHOWWINDOW:
        set_ui_timers(hwnd, wp && !IsIconic(hwnd));
        break;

    case WM_SIZE:
        set_ui_timers(hwnd, wp != SIZE_MINIMIZED && IsWindowVisible(hwnd));
        break;

    case WM_TRAY_CALLBACK:
        switch (LOWORD(lp)) {
        case WM_LBUTTONUP:
            if (GetTickCount() - g_last_tray_dblclick > GetDoubleClickTime())
                SetTimer(hwnd, TIMER_TRAY_CLICK, GetDoubleClickTime(), nullptr);
            break;
        case WM_LBUTTONDBLCLK:
            KillTimer(hwnd, TIMER_TRAY_CLICK);
            g_last_tray_dblclick = GetTickCount();
            show_window(hwnd);
            break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            KillTimer(hwnd, TIMER_TRAY_CLICK);
            present_tray_menu(hwnd);
            break;
        }
        return 0;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        return help_colors((HDC)wp);

    case WM_COMMAND:
        if (lp) {
            help_command((HWND)lp, HIWORD(wp));
            return 0;
        }
        // Setup asks for a clean exit: it ends a recording and restores apps muted by solo.
        if (LOWORD(wp) == TRAY_ID_QUIT) {
            g_really_quit = true;
            DestroyWindow(hwnd);
        }
        return 0;

    case WM_CLOSE:
        if (!g_really_quit && g_close_to_tray) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        g_really_quit = true;
        DestroyWindow(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        paint_window(hwnd);
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        mouse_down(hwnd, mouse_position(lp), msg == WM_LBUTTONDBLCLK);
        return 0;

    case WM_MOUSEMOVE:
        mouse_move(hwnd, mouse_position(lp));
        return 0;

    case WM_LBUTTONUP:
        mouse_up(hwnd, mouse_position(lp));
        return 0;

    case WM_RBUTTONUP:
        right_click(mouse_position(lp));
        return 0;

    case WM_MOUSEWHEEL:
        mouse_wheel(hwnd, wp, lp);
        return 0;

    case WM_MOUSELEAVE:
        g_hot = 0;
        set_tip(0, 0);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_CAPTURECHANGED:
        g_down = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_SETTINGCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        if (read_setting(SETTING_WINDOWS_ACCENT))
            theme_changed();
        return 0;

    case WM_DPICHANGED: {
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoA(MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST), &mi);
        const UINT dpi = HIWORD(wp);
        g_scale = fit_scale(dpi, mi.rcWork);
        load_fonts();
        help_boxes(hwnd);
        const SIZE s = window_size((DWORD)GetWindowLongA(hwnd, GWL_STYLE), dpi);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

#ifdef LIGHTAPO_TEST_INSTANCE
    case WM_GETMINMAXINFO: // Windows does not let a window be larger than the screens
        reinterpret_cast<MINMAXINFO*>(lp)->ptMaxTrackSize = { 10000, 10000 };
        return 0;
#endif

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && g_page != PAGE_MAIN) {
            show_page(PAGE_MAIN);
            return 0;
        }
        handle_control_key(hwnd, wp, (lp & 0x40000000) != 0);
        return 0;

    case WM_TIMER:
        handle_timer(hwnd, wp);
        return 0;

    case WM_ENDSESSION:
        // Windows ends the process after this message, without WM_DESTROY.
        if (wp) {
            save_pending_change(hwnd);
            recorder_stop();
            mixer_end_solo();
            spectrum_stop();
        }
        return 0;

    case WM_DESTROY:
        acc_shutdown();
        if (g_remember_pos)
            save_window_position(hwnd);
        remove_tray_icon();
        save_pending_change(hwnd);
        recorder_stop();
        mixer_shutdown();
        spectrum_stop();
        mic_level_stop();
        for (UINT_PTR id : { TIMER_METER, TIMER_RECORDER, TIMER_UPDATE_START, TIMER_UPDATE_POLL, TIMER_CONFIG_WATCH })
            KillTimer(hwnd, id);
        close_meter_shared();
        ui_fonts_reset();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// Returns false when another instance is already running in this session.
// The mutex is held until the process exits.
static bool claim_single_instance(bool show_existing)
{
    HANDLE mutex = CreateMutexW(nullptr, TRUE, LIGHTAPO_MUTEX);
    if (!mutex || GetLastError() != ERROR_ALREADY_EXISTS)
        return true;
    // The other instance may still be starting or closing, so retry for a moment.
    for (int i = 0; i < 30; i++) {
        HWND existing = FindWindowA(LIGHTAPO_WINDOW_CLASS, nullptr);
        if (existing) {
            if (show_existing) {
                DWORD pid = 0;
                GetWindowThreadProcessId(existing, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageA(existing, WM_SHOW_EXISTING, 0, 0);
            }
            break;
        }
        DWORD wait = WaitForSingleObject(mutex, 100);
        if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            return true;
    }
    CloseHandle(mutex);
    return false;
}

static void bind_presets_host()
{
    PresetsHost host;
    host.theme = &g_theme;
    host.font = &g_font;
    host.small_font = &g_small_font;
    host.small_bold_font = &g_small_bold_font;
    host.title_font = &g_title_font;
    host.header_font = &g_header_font;
    host.icon_big = &g_icon_big;
    host.icon_small = &g_icon_small;
    host.profiles = &g_profiles;
    host.profile = &g_profile;
    host.cfg = &g_cfg;
    host.unsaved = &g_unsaved;
    host.save_pending = &g_save_pending;
    host.history_files = &g_history_files;
    host.main_hwnd = &g_main_hwnd;
    host.save_timer = TIMER_SAVE;
    host.px = px;
    host.logical_x = [](int v) { return (int)std::floor(v / g_scale); };
    host.text = draw_text;
    host.fill_round = fill_round;
    host.plain_button = draw_plain_button;
    host.title_bar = apply_title_bar;
    host.invalidate = [](HWND hwnd) { InvalidateRect(hwnd, nullptr, FALSE); };
    host.set_status = set_status;
    host.last_status = g_status;
    host.log = log_line;
    host.write_engine_config = write_engine_config;
    host.save_prompt = action_save_prompt;
    host.save_as = action_save_as;
    host.rename_preset = action_rename_preset;
    host.delete_preset = action_delete_preset;
    host.wide_to_utf8 = wide_to_utf8;
    host.utf8_to_wide = utf8_to_wide;
    presets_set_host(host);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show)
{
    (void)prev;
    bool start_hidden = (cmdline && strstr(cmdline, "--minimized") != nullptr);
    if (!claim_single_instance(!start_hidden))
        return 0;
    load_settings();
    rtk_audio_init();
    load_audio_driver_info();
    refresh_settings_cache();
    if (g_start_minimized)
        start_hidden = true;

    bind_presets_host();
    init_profiles();
    LightEqConfig saved_cfg = {};
    bool have_cfg = load_lighteq_config(lighteq_config_path(), &saved_cfg);
    bool enabled = have_cfg ? saved_cfg.enabled : true;
    LightEqConfig prof_cfg;
    if (load_profile_file(g_profile, &prof_cfg)) {
        g_cfg = prof_cfg;
        g_cfg.enabled = enabled;
    } else if (have_cfg) {
        g_cfg = saved_cfg;
    } else {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = enabled;
    }
    if (g_cfg.bands.empty()) {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = enabled;
    }
    g_unsaved = false;
    write_engine_config();
    log_line("started LightAPO v" LIGHTAPO_VERSION_ANSI " profile=%s enabled=%d",
             g_profile.c_str(), g_cfg.enabled ? 1 : 0);
    mixer_service(); // apps left silent by a solo when the program closed unexpectedly

    enable_dpi_awareness();
    Gdiplus::GdiplusStartupInput gdiplus_input;
    if (Gdiplus::GdiplusStartup(&g_gdiplus_token, &gdiplus_input, nullptr) != Gdiplus::Ok)
        return 1;
    g_theme = make_theme(theme_choice());

    g_msg_taskbar_created = RegisterWindowMessageA("TaskbarCreated");
    g_icon_big = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                   LR_DEFAULTCOLOR);
    g_icon_small = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                     LR_DEFAULTCOLOR);
    init_tray_state_icons(g_icon_small);

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = LIGHTAPO_WINDOW_CLASS;
    if (!RegisterClassA(&wc))
        return 1;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;

    RECT work;
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0)) {
        work.left = 0; work.top = 0;
        work.right = GetSystemMetrics(SM_CXSCREEN);
        work.bottom = GetSystemMetrics(SM_CYSCREEN);
    }

    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "LightAPO v" LIGHTAPO_VERSION_ANSI, style,
                                work.left, work.top, 100, 100, nullptr, nullptr, inst, nullptr);
    if (!hwnd)
        return 1;

    if (g_icon_big)
        SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);

    UINT dpi = window_dpi(hwnd);
    g_scale = fit_scale(dpi, work);
    load_fonts();
    SIZE size = window_size(style, dpi);
    int x = work.left + (work.right - work.left - size.cx) / 2;
    int y = work.top + (work.bottom - work.top - size.cy) / 2;
    SetWindowPos(hwnd, nullptr, x, y, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_remember_pos) {
        DWORD wx = reg_get_dword(L"WindowX", 0xFFFFFFFF);
        DWORD wy = reg_get_dword(L"WindowY", 0xFFFFFFFF);
        if (wx != 0xFFFFFFFF && wy != 0xFFFFFFFF)
            SetWindowPos(hwnd, nullptr, (int)(LONG)wx, (int)(LONG)wy, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (g_always_on_top)
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    apply_title_bar(hwnd);

    ShowWindow(hwnd, start_hidden ? SW_HIDE : show);
    if (!start_hidden)
        UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { // W, or the text boxes lose letters of other languages
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    destroy_tray_state_icons();
    if (g_icon_big)
        DestroyIcon(g_icon_big);
    if (g_icon_small)
        DestroyIcon(g_icon_small);
    Gdiplus::GdiplusShutdown(g_gdiplus_token);
    return 0;
}
