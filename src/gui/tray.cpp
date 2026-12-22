#include <windows.h>
#include <shellapi.h>

#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "tray.h"

static NOTIFYICONDATAA g_nid;
static bool g_tray_added = false;
static HICON g_tray_base_icon = nullptr;
static HICON g_tray_icons[4] = {};
static int g_tray_icon_state = -1;

static HICON tray_icon_for_state(int state)
{
    int slot = tray_icon_slot_for_state(state);
    if (slot >= 0 && g_tray_icons[slot])
        return g_tray_icons[slot];
    return g_tray_base_icon;
}

void update_tray_icon(HWND hwnd, bool eq_enabled, bool recording)
{
    (void)hwnd;
    if (!g_tray_added)
        return;
    int state = tray_icon_state(eq_enabled, recording);
    if (state == g_tray_icon_state)
        return;
    g_tray_icon_state = state;
    g_nid.hIcon = tray_icon_for_state(state);
    lstrcpynA(g_nid.szTip, tray_tip_for_state(state), sizeof(g_nid.szTip));
    NOTIFYICONDATAA nid = g_nid;
    nid.uFlags = NIF_ICON | NIF_TIP;
    Shell_NotifyIconA(NIM_MODIFY, &nid);
}

static std::wstring tray_utf8_to_wide(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
    return out;
}

static UINT tray_item_flags(const TrayMenuItemState& item)
{
    return MF_STRING | (item.checked ? MF_CHECKED : 0) | (item.enabled ? 0 : MF_GRAYED);
}

static void dispatch_tray_command(const TrayMenuHost& host, int cmd)
{
    int profile_count = host.profiles ? (int)host.profiles->size() : 0;
    TrayCommand c = tray_decode_command(cmd, profile_count);
    switch (c.action) {
    case TRAY_CMD_SHOW:
        if (host.show_window)
            host.show_window(host.hwnd);
        break;
    case TRAY_CMD_UPDATE:
        if (host.open_update)
            host.open_update(host.hwnd);
        break;
    case TRAY_CMD_ENABLED:
        if (host.toggle_eq)
            host.toggle_eq(host.hwnd);
        break;
    case TRAY_CMD_AUTOCLIP:
        if (host.toggle_clip_guard)
            host.toggle_clip_guard(host.hwnd);
        break;
    case TRAY_CMD_LIMITER_TOGGLE:
        if (host.set_limiter_enabled)
            host.set_limiter_enabled(host.hwnd, !host.flags.limiter_enabled);
        break;
    case TRAY_CMD_LIMITER_CEILING:
        if (host.set_limiter_ceiling)
            host.set_limiter_ceiling(host.hwnd, (double)c.value);
        break;
    case TRAY_CMD_LIMITER_RELEASE:
        if (host.set_limiter_release)
            host.set_limiter_release(host.hwnd, tray_limiter_release_ms(c.value));
        break;
    case TRAY_CMD_PRESETS:
        if (host.open_presets)
            host.open_presets(host.hwnd);
        break;
    case TRAY_CMD_MIXER:
        if (host.open_mixer)
            host.open_mixer(host.hwnd);
        break;
    case TRAY_CMD_SETTINGS:
        if (host.open_settings)
            host.open_settings(host.hwnd);
        break;
    case TRAY_CMD_RECORDINGS:
        if (host.open_recordings)
            host.open_recordings(host.hwnd);
        break;
    case TRAY_CMD_RECORD:
        if (host.toggle_record)
            host.toggle_record(host.hwnd);
        break;
    case TRAY_CMD_PAUSE:
        if (host.toggle_pause)
            host.toggle_pause(host.hwnd);
        break;
    case TRAY_CMD_AUTOLEVEL:
        if (host.set_auto_level)
            host.set_auto_level(host.hwnd, !host.flags.auto_level);
        break;
    case TRAY_CMD_SOURCE:
        if (host.set_rec_source)
            host.set_rec_source(host.hwnd, c.value);
        break;
    case TRAY_CMD_QUIT:
        if (host.quit)
            host.quit(host.hwnd);
        break;
    case TRAY_CMD_PROFILE:
        if (host.select_profile && host.profiles && c.value >= 0 &&
            c.value < (int)host.profiles->size())
            host.select_profile(host.hwnd, (*host.profiles)[c.value]);
        break;
    default:
        break;
    }
}

void show_tray_menu(const TrayMenuHost& host)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const TrayMenuFlags& flags = host.flags;
    TrayMenuItemState item;

    item = tray_menu_item_state(TRAY_CMD_SHOW, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_SHOW, item.label);
    if (flags.update_available) {
        std::string update_label = "Update available: v" +
            std::string(flags.update_version ? flags.update_version : "");
        AppendMenuA(menu, MF_STRING, TRAY_ID_UPDATE, update_label.c_str());
    }
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    item = tray_menu_item_state(TRAY_CMD_ENABLED, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_ENABLED, item.label);
    item = tray_menu_item_state(TRAY_CMD_AUTOCLIP, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_AUTOCLIP, item.label);

    HMENU lim_menu = CreatePopupMenu();
    if (lim_menu) {
        item = tray_menu_item_state(TRAY_CMD_LIMITER_TOGGLE, flags, 0);
        AppendMenuA(lim_menu, tray_item_flags(item), LIMITER_ID_TOGGLE, item.label);
        AppendMenuA(lim_menu, MF_SEPARATOR, 0, nullptr);
        HMENU ceil_menu = CreatePopupMenu();
        if (ceil_menu) {
            for (int db = 0; db >= -12; db--) {
                int offset = db + 12;
                item = tray_menu_item_state(TRAY_CMD_LIMITER_CEILING, flags, offset);
                AppendMenuA(ceil_menu, tray_item_flags(item),
                            LIMITER_ID_CEILING_BASE + offset, item.label);
            }
            AppendMenuA(lim_menu, MF_POPUP, (UINT_PTR)ceil_menu, "Ceiling");
        }
        HMENU rel_menu = CreatePopupMenu();
        if (rel_menu) {
            for (int i = 0; i < kTrayLimiterReleaseCount; i++) {
                item = tray_menu_item_state(TRAY_CMD_LIMITER_RELEASE, flags, i);
                AppendMenuA(rel_menu, tray_item_flags(item),
                            LIMITER_ID_RELEASE_BASE + i, item.label);
            }
            AppendMenuA(lim_menu, MF_POPUP, (UINT_PTR)rel_menu, "Release");
        }
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)lim_menu, "Output limiter");
    }

    HMENU preset_menu = CreatePopupMenu();
    if (preset_menu) {
        if (host.profiles) {
            for (size_t i = 0; i < host.profiles->size(); i++) {
                bool current = host.profile && (*host.profiles)[i] == *host.profile;
                UINT item_flags = MF_STRING | (current ? MF_CHECKED : 0);
                std::wstring wlabel = tray_utf8_to_wide((*host.profiles)[i]);
                AppendMenuW(preset_menu, item_flags, PROFILE_ID_BASE + (int)i, wlabel.c_str());
            }
        }
        AppendMenuA(preset_menu, MF_SEPARATOR, 0, nullptr);
        item = tray_menu_item_state(TRAY_CMD_PRESETS, flags, 0);
        AppendMenuA(preset_menu, tray_item_flags(item), TRAY_ID_PRESETS, item.label);
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)preset_menu, "Presets");
    }

    HMENU rec_menu = CreatePopupMenu();
    if (rec_menu) {
        item = tray_menu_item_state(TRAY_CMD_RECORD, flags, 0);
        AppendMenuA(rec_menu, tray_item_flags(item), TRAY_ID_RECORD, item.label);
        item = tray_menu_item_state(TRAY_CMD_PAUSE, flags, 0);
        AppendMenuA(rec_menu, tray_item_flags(item), TRAY_ID_PAUSE, item.label);
        item = tray_menu_item_state(TRAY_CMD_AUTOLEVEL, flags, 0);
        AppendMenuA(rec_menu, tray_item_flags(item), TRAY_ID_AUTOLEVEL, item.label);
        HMENU src_menu = CreatePopupMenu();
        if (src_menu) {
            for (int i = 0; i < kTraySourceCount; i++) {
                item = tray_menu_item_state(TRAY_CMD_SOURCE, flags, i);
                AppendMenuA(src_menu, tray_item_flags(item), TRAY_ID_SOURCE_BASE + i, item.label);
            }
            AppendMenuA(rec_menu, MF_POPUP, (UINT_PTR)src_menu, "Source");
        }
        AppendMenuA(rec_menu, MF_SEPARATOR, 0, nullptr);
        item = tray_menu_item_state(TRAY_CMD_RECORDINGS, flags, 0);
        AppendMenuA(rec_menu, tray_item_flags(item), TRAY_ID_RECORDINGS, item.label);
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)rec_menu, "Recorder");
    }

    item = tray_menu_item_state(TRAY_CMD_MIXER, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_MIXER, item.label);
    item = tray_menu_item_state(TRAY_CMD_SETTINGS, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_SETTINGS, item.label);
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    item = tray_menu_item_state(TRAY_CMD_QUIT, flags, 0);
    AppendMenuA(menu, tray_item_flags(item), TRAY_ID_QUIT, item.label);

    POINT pt;
    GetCursorPos(&pt);
    RECT work;
    int x = pt.x;
    int y = pt.y;
    UINT menu_flags = TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY;
    if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0)) {
        if (x < work.left + 4) x = work.left + 4;
        if (x > work.right - 4) x = work.right - 4;
        y = work.bottom - 4;
        menu_flags |= TPM_BOTTOMALIGN | TPM_RIGHTALIGN;
    }
    SetForegroundWindow(host.hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, menu_flags, x, y, host.hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(host.hwnd, WM_NULL, 0, 0);

    dispatch_tray_command(host, cmd);
}

void add_tray_icon(HWND hwnd, bool eq_enabled, bool recording)
{
    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY_CALLBACK;
    int state = tray_icon_state(eq_enabled, recording);
    g_tray_icon_state = state;
    HICON icon = tray_icon_for_state(state);
    g_nid.hIcon = icon ? icon : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    lstrcpynA(g_nid.szTip, tray_tip_for_state(state), sizeof(g_nid.szTip));
    if (Shell_NotifyIconA(NIM_ADD, &g_nid))
        g_tray_added = true;
}

void remove_tray_icon()
{
    if (g_tray_added) {
        Shell_NotifyIconA(NIM_DELETE, &g_nid);
        g_tray_added = false;
    }
}

void show_tray_notification(const char* title, const char* body)
{
    if (!g_tray_added)
        return;
    NOTIFYICONDATAA nid = g_nid;
    nid.uFlags = NIF_INFO | NIF_REALTIME;
    nid.dwInfoFlags = NIIF_INFO;
    lstrcpynA(nid.szInfoTitle, title, sizeof(nid.szInfoTitle));
    lstrcpynA(nid.szInfo, body, sizeof(nid.szInfo));
    Shell_NotifyIconA(NIM_MODIFY, &nid);
}

static HICON make_tray_icon_variant(bool bypass, bool recording)
{
    if (!g_tray_base_icon)
        return nullptr;
    Gdiplus::Bitmap* base = Gdiplus::Bitmap::FromHICON(g_tray_base_icon);
    if (!base)
        return nullptr;
    UINT w = base->GetWidth(), h = base->GetHeight();
    Gdiplus::Bitmap bmp(w, h, PixelFormat32bppARGB);
    Gdiplus::Rect rect(0, 0, (INT)w, (INT)h);
    Gdiplus::BitmapData src = {}, dst = {};
    bool src_ok = base->LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &src) == Gdiplus::Ok;
    bool dst_ok = src_ok && bmp.LockBits(&rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &dst) == Gdiplus::Ok;
    if (src_ok && dst_ok) {
        for (UINT y = 0; y < h; y++) {
            BYTE* sp = (BYTE*)src.Scan0 + (size_t)y * (size_t)src.Stride;
            BYTE* dp = (BYTE*)dst.Scan0 + (size_t)y * (size_t)dst.Stride;
            for (UINT x = 0; x < w; x++) {
                BYTE b = sp[x * 4 + 0], g = sp[x * 4 + 1], r = sp[x * 4 + 2], a = sp[x * 4 + 3];
                if (bypass && a > 0) {
                    bool white = (r > 190 && g > 190 && b > 190);
                    if (!white) {
                        float lum = 0.30f * r + 0.59f * g + 0.11f * b;
                        r = (BYTE)lum;
                        g = (BYTE)lum;
                        b = (BYTE)lum;
                    }
                }
                dp[x * 4 + 0] = b;
                dp[x * 4 + 1] = g;
                dp[x * 4 + 2] = r;
                dp[x * 4 + 3] = a;
            }
        }
    }
    if (dst_ok)
        bmp.UnlockBits(&dst);
    if (src_ok)
        base->UnlockBits(&src);
    delete base;

    if (recording) {
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float min_dim = (float)(w < h ? w : h);
        float rad = min_dim * 0.27f;
        float cx = (float)w - rad - 0.5f;
        float cy = (float)h - rad - 0.5f;
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.FillEllipse(&white, cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
        Gdiplus::SolidBrush red(Gdiplus::Color(255, 215, 35, 35));
        g.FillEllipse(&red, cx - rad + 1.2f, cy - rad + 1.2f,
                      (rad - 1.2f) * 2.0f, (rad - 1.2f) * 2.0f);
    }
    HICON icon = nullptr;
    bmp.GetHICON(&icon);
    return icon;
}

void init_tray_state_icons(HICON base_icon)
{
    g_tray_base_icon = base_icon;
    for (int i = 0; i < 4; i++) {
        if (g_tray_icons[i]) {
            DestroyIcon(g_tray_icons[i]);
            g_tray_icons[i] = nullptr;
        }
        g_tray_icons[i] = make_tray_icon_variant(tray_icon_variant_bypass(i),
                                                 tray_icon_variant_recording(i));
    }
}

void destroy_tray_state_icons()
{
    for (int i = 0; i < 4; i++) {
        if (g_tray_icons[i]) {
            DestroyIcon(g_tray_icons[i]);
            g_tray_icons[i] = nullptr;
        }
    }
    g_tray_base_icon = nullptr;
}
