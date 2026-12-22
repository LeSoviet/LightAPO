#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "config_format.h"
#include "preset_utils.h"
#include "presets_logic.h"
#include "presets_window.h"

static const PresetsHost* g_host = nullptr;
static std::vector<char> g_profile_user_flags;

void presets_set_host(const PresetsHost& host)
{
    static PresetsHost stored;
    stored = host;
    g_host = &stored;
}

bool profile_path_for(const std::string& name, wchar_t* out)
{
    std::wstring wname = g_host->utf8_to_wide(name);
    std::wstring path;
    if (wname.empty() || !profile_file_path(lighteq_profiles_dir(), wname, &path))
        return false;
    return swprintf_s(out, MAX_PATH, L"%s", path.c_str()) > 0;
}

struct BundledProfileRes {
    const char* name;
    int id;
};

static const BundledProfileRes kBundledProfiles[] = {
    { "Default", 106 },
    { "Bass Clarity", 107 },
    { "Classical", 108 },
    { "Dance", 109 },
    { "Jazz", 110 },
    { "Late Night", 111 },
    { "Pop", 112 },
    { "Rock", 113 },
    { "Warm Bass", 114 },
};

static int bundled_profile_id(const std::string& name)
{
    for (const BundledProfileRes& p : kBundledProfiles) {
        if (name == p.name)
            return p.id;
    }
    return 0;
}

static bool load_bundled_profile_data(const std::string& name, std::string* out)
{
    int id = bundled_profile_id(name);
    if (!id || !out)
        return false;
    HMODULE mod = GetModuleHandleA(nullptr);
    HRSRC res = FindResourceA(mod, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!res)
        return false;
    DWORD size = SizeofResource(mod, res);
    HGLOBAL h = LoadResource(mod, res);
    if (!h)
        return false;
    const char* data = (const char*)LockResource(h);
    if (!data)
        return false;
    out->assign(data, size);
    return true;
}

static std::string normalize_profile_text(std::string s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c != '\r')
            out.push_back(c);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ' || out.back() == '\t'))
        out.pop_back();
    return out;
}

static bool profile_is_user(const std::string& name)
{
    int id = bundled_profile_id(name);
    if (!id)
        return true;
    std::string bundled;
    if (!load_bundled_profile_data(name, &bundled))
        return false;
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return true;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"rb") != 0 || !f)
        return false;
    std::string data;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.append(buf, n);
    fclose(f);
    return normalize_profile_text(data) != normalize_profile_text(bundled);
}

static bool write_bundled_profile(const std::string& name)
{
    std::string data;
    if (!load_bundled_profile_data(name, &data))
        return false;
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return false;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f)
        return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

bool profile_exists(const std::string& name)
{
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return false;
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

bool load_profile_file(const std::string& name, LightEqConfig* out)
{
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return false;
    return load_lighteq_config(path, out);
}

bool save_profile_file(const std::string& name, const LightEqConfig& cfg)
{
    wchar_t final_path[MAX_PATH];
    if (!profile_path_for(name, final_path))
        return false;
    wchar_t tmp_path[MAX_PATH];
    wcscpy_s(tmp_path, final_path);
    wcscat_s(tmp_path, L".tmp");
    if (!save_lighteq_config(tmp_path, cfg))
        return false;
    return MoveFileExW(tmp_path, final_path,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void save_active_profile_name()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, lighteq_active_profile_path(), L"wb") == 0 && f) {
        fwrite(g_host->profile->c_str(), 1, g_host->profile->size(), f);
        fwrite("\n", 1, 1, f);
        fclose(f);
    }
}

static std::string read_active_profile_name()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, lighteq_active_profile_path(), L"rb") != 0 || !f)
        return "";
    char buf[256] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string s(buf, n);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t'))
        start++;
    s = s.substr(start);
    if (s.empty())
        return s;
    // New files are UTF-8; old active_profile.txt files may still be in the ANSI code page.
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), (int)s.size(), nullptr, 0) > 0)
        return s;
    int nw = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (nw <= 0)
        return s;
    std::wstring ws((size_t)nw, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), &ws[0], nw);
    return g_host->wide_to_utf8(ws);
}

void scan_profile_dir()
{
    CreateDirectoryW(lighteq_data_dir(), nullptr);
    CreateDirectoryW(lighteq_profiles_dir(), nullptr);
    if (!profile_exists("Default") &&
        !write_bundled_profile("Default"))
        save_profile_file("Default", default_lighteq_config());

    std::vector<std::string>& profiles = *g_host->profiles;
    profiles.clear();
    std::wstring pattern = std::wstring(lighteq_profiles_dir()) + L"\\*.txt";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            std::wstring wname = fd.cFileName;
            if (wname.size() > 4 && _wcsicmp(wname.c_str() + wname.size() - 4, L".txt") == 0) {
                std::string n = g_host->wide_to_utf8(wname);
                if (n.size() > 4)
                    profiles.push_back(n.substr(0, n.size() - 4));
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    g_profile_user_flags.assign(profiles.size(), 0);
    for (size_t i = 0; i < profiles.size(); i++)
        g_profile_user_flags[i] = profile_is_user(profiles[i]) ? 1 : 0;
    sort_profile_names_sectioned(profiles, g_profile_user_flags);
}

void init_profiles()
{
    scan_profile_dir();
    std::string active = read_active_profile_name();
    if (!active.empty() && profile_exists(active)) {
        *g_host->profile = active;
    } else {
        *g_host->profile = "Default";
    }
}

bool select_profile(HWND hwnd, const std::string& name)
{
    LightEqConfig cfg;
    if (!load_profile_file(name, &cfg)) {
        g_host->log("profile load failed: %s", name.c_str());
        g_host->set_status("Could not load profile");
        g_host->invalidate(hwnd);
        return false;
    }
    KillTimer(hwnd, g_host->save_timer);
    *g_host->save_pending = false;
    bool was_enabled = g_host->cfg->enabled;
    *g_host->cfg = cfg;
    g_host->cfg->enabled = was_enabled;
    *g_host->profile = name;
    *g_host->unsaved = false;
    save_active_profile_name();
    bool ok = g_host->write_engine_config();
    if (ok) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Profile: %s", name.c_str());
        g_host->set_status(buf);
    } else {
        g_host->set_status("Could not write config.txt");
    }
    g_host->invalidate(hwnd);
    return ok;
}

static void history_dir_w(const std::string& profile, wchar_t* out, int cch)
{
    std::wstring wprofile = g_host->utf8_to_wide(profile);
    swprintf_s(out, cch, L"%s\\%s", lighteq_history_dir(), wprofile.c_str());
}

void snapshot_profile(const std::string& profile)
{
    wchar_t src[MAX_PATH];
    if (!profile_path_for(profile, src) || GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES)
        return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, src, L"rb") != 0 || !f)
        return;
    std::string data;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.append(buf, n);
    fclose(f);

    CreateDirectoryW(lighteq_history_dir(), nullptr);
    wchar_t dir[MAX_PATH];
    history_dir_w(profile, dir, MAX_PATH);
    CreateDirectoryW(dir, nullptr);

    SYSTEMTIME st;
    GetLocalTime(&st);
    std::wstring dst = history_snapshot_file_name(dir, st.wYear, st.wMonth, st.wDay,
                                                  st.wHour, st.wMinute, st.wSecond, 0);
    for (int i = 1; GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES && i < 100; i++)
        dst = history_snapshot_file_name(dir, st.wYear, st.wMonth, st.wDay,
                                         st.wHour, st.wMinute, st.wSecond, i);

    FILE* o = nullptr;
    if (_wfopen_s(&o, dst.c_str(), L"wb") == 0 && o) {
        fwrite(data.data(), 1, data.size(), o);
        fclose(o);
    }
}

void list_history_files(const std::string& profile)
{
    std::vector<std::string>& history = *g_host->history_files;
    history.clear();
    wchar_t dir[MAX_PATH];
    history_dir_w(profile, dir, MAX_PATH);
    wchar_t pattern[MAX_PATH];
    swprintf_s(pattern, MAX_PATH, L"%s\\*.txt", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::vector<std::wstring> names;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    sort_history_file_names(names);
    for (const auto& wn : names) {
        wchar_t full[MAX_PATH];
        swprintf_s(full, MAX_PATH, L"%s\\%s", dir, wn.c_str());
        history.push_back(g_host->wide_to_utf8(full));
    }
}

bool apply_history_file(HWND hwnd, const std::string& path)
{
    std::wstring wpath = g_host->utf8_to_wide(path);
    LightEqConfig cfg;
    if (wpath.empty() || !load_lighteq_config(wpath.c_str(), &cfg)) {
        g_host->set_status("Could not load history");
        g_host->invalidate(hwnd);
        return false;
    }
    bool enabled = g_host->cfg->enabled;
    *g_host->cfg = cfg;
    g_host->cfg->enabled = enabled;
    *g_host->unsaved = true;
    KillTimer(hwnd, g_host->save_timer);
    *g_host->save_pending = false;
    bool ok = g_host->write_engine_config();
    if (ok)
        g_host->set_status("History loaded - Save to keep");
    else
        g_host->set_status("Could not write config.txt");
    g_host->invalidate(hwnd);
    return ok;
}

struct PresetsWindowState {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    int hover_profile = -1;
    int pressed_profile = -1;
    int hover_history = -1;
    int pressed_history = -1;
    int hover_btn = 0;
    int pressed_btn = 0;
    bool close_hover = false;
    bool close_pressed = false;
    int profile_scroll = 0;
    int history_scroll = 0;
    bool profile_scroll_dragging = false;
    bool history_scroll_dragging = false;
    std::vector<PresetHistoryEntry> history;
    std::vector<PresetListRow> profile_rows;
    std::string status;
};

static PresetsWindowState g_presets;

static void presetwin_clamp_scroll()
{
    g_presets.profile_scroll = preset_clamp_scroll((int)g_presets.profile_rows.size(),
                                                  g_presets.profile_scroll);
    g_presets.history_scroll = preset_clamp_scroll((int)g_presets.history.size(),
                                                  g_presets.history_scroll);
}

static void presetwin_reload()
{
    g_presets.profile_rows = build_preset_rows(*g_host->profiles, g_profile_user_flags);
    g_presets.history.clear();
    list_history_files(*g_host->profile);
    g_presets.history = build_preset_history(*g_host->profile, *g_host->history_files);
    presetwin_clamp_scroll();
}

static void paint_presets_window(HDC dc)
{
    const Theme& theme = *g_host->theme;
    RECT all = { 0, 0, g_host->px((float)kPresetWinW), g_host->px((float)kPresetWinH) };
    HBRUSH bg = CreateSolidBrush(theme.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    g_host->text(dc, "Presets", 20, 8, 400, 34,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->header_font, theme.text);
    g_host->text(dc, "Select a preset to apply it, or restore a history snapshot.", 20, 44, 480, 16,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->small_font, theme.text2);
    g_host->plain_button(dc, 596, 14, 660, 44, "Close",
                         g_presets.close_hover, g_presets.close_pressed, false);

    const std::vector<std::string>& profiles = *g_host->profiles;
    const std::string& profile = *g_host->profile;
    const std::vector<PresetListRow>& rows = g_presets.profile_rows;
    int pcount = (int)profiles.size();
    int row_count = (int)rows.size();
    int hcount = (int)g_presets.history.size();
    char left_title[64], right_title[96];
    snprintf(left_title, sizeof(left_title), "Profiles (%d)", pcount);
    snprintf(right_title, sizeof(right_title), "History - %s (%d)", profile.c_str(), hcount);
    g_host->text(dc, left_title, kPresetLeftX, 62, kPresetLeftW, 18,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->title_font, theme.text);
    g_host->text(dc, right_title, kPresetRightX, 62, kPresetRightW, 18,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                 *g_host->title_font, theme.text);

    for (int slot = 0; slot < kPresetVisibleRows; slot++) {
        int idx = g_presets.profile_scroll + slot;
        if (idx >= row_count)
            break;
        int y = kPresetListY + slot * kPresetRowPitch;
        const PresetListRow& row = rows[(size_t)idx];
        if (row.header) {
            g_host->text(dc, row.label.c_str(), kPresetLeftX + 4, y, kPresetLeftW, kPresetRowH,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                         *g_host->small_bold_font, theme.text2);
            continue;
        }
        bool current = row.label == profile;
        bool active = g_presets.hover_profile == idx || g_presets.pressed_profile == idx;
        COLORREF fill = g_presets.pressed_profile == idx ? theme.control_pressed
                        : active ? theme.control_hover
                        : current ? theme.control_hover : theme.control;
        g_host->fill_round(dc, (float)kPresetLeftX, (float)y,
                           (float)(kPresetLeftX + kPresetLeftW), (float)(y + kPresetRowH),
                           6, fill, &theme.control_border);
        if (current)
            g_host->fill_round(dc, (float)kPresetLeftX, (float)y, (float)(kPresetLeftX + 4),
                               (float)(y + kPresetRowH), 2, theme.accent, nullptr);
        std::string label = row.label;
        if (current && *g_host->unsaved)
            label += " *";
        g_host->text(dc, label, kPresetLeftX + 16, y + 4, kPresetLeftW - 28, 34,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                     *g_host->font, theme.text);
    }

    if (row_count > kPresetVisibleRows) {
        float sx = (float)kPresetScrollX, sw = (float)kPresetScrollW;
        g_host->fill_round(dc, sx, (float)kPresetScrollTop, sx + sw,
                           (float)(kPresetScrollTop + kPresetScrollH), sw * 0.5f, theme.track,
                           nullptr);
        int thumb_h = preset_scroll_thumb_h(row_count);
        int thumb_y = preset_scroll_thumb_y(row_count, g_presets.profile_scroll);
        g_host->fill_round(dc, sx, (float)thumb_y, sx + sw, (float)(thumb_y + thumb_h),
                           sw * 0.5f, theme.text2, nullptr);
    }

    if (hcount == 0) {
        g_host->text(dc, "No history snapshots for this preset.", kPresetRightX, kPresetListY + 10,
                     kPresetRightW, 20, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                     *g_host->small_font, theme.text2);
    }
    for (int slot = 0; slot < kPresetVisibleRows; slot++) {
        int idx = g_presets.history_scroll + slot;
        if (idx >= hcount)
            break;
        int y = kPresetListY + slot * kPresetRowPitch;
        bool active = g_presets.hover_history == idx || g_presets.pressed_history == idx;
        COLORREF fill = g_presets.pressed_history == idx ? theme.control_pressed
                        : active ? theme.control_hover : theme.control;
        g_host->fill_round(dc, (float)kPresetRightX, (float)y,
                           (float)(kPresetRightX + kPresetRightW), (float)(y + kPresetRowH),
                           6, fill, &theme.control_border);
        g_host->text(dc, g_presets.history[(size_t)idx].label,
                     kPresetRightX + 14, y + 4, kPresetRightW - 24, 34,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                     *g_host->font, theme.text);
    }

    if (hcount > kPresetVisibleRows) {
        float sx = (float)kPresetHistoryScrollX, sw = (float)kPresetScrollW;
        g_host->fill_round(dc, sx, (float)kPresetScrollTop, sx + sw,
                           (float)(kPresetScrollTop + kPresetScrollH), sw * 0.5f, theme.track,
                           nullptr);
        int thumb_h = preset_scroll_thumb_h(hcount);
        int thumb_y = preset_scroll_thumb_y(hcount, g_presets.history_scroll);
        g_host->fill_round(dc, sx, (float)thumb_y, sx + sw, (float)(thumb_y + thumb_h),
                           sw * 0.5f, theme.text2, nullptr);
    }

    bool is_default = (profile == "Default");
    g_host->plain_button(dc, 20, 482, 104, 514, "Save",
                         g_presets.hover_btn == PA_SAVE, g_presets.pressed_btn == PA_SAVE, false);
    g_host->plain_button(dc, 112, 482, 222, 514, "Save as...",
                         g_presets.hover_btn == PA_SAVE_AS, g_presets.pressed_btn == PA_SAVE_AS, false);
    g_host->plain_button(dc, 230, 482, 330, 514, "Rename...",
                         g_presets.hover_btn == PA_RENAME, g_presets.pressed_btn == PA_RENAME, is_default);
    g_host->plain_button(dc, 338, 482, 422, 514, "Delete",
                         g_presets.hover_btn == PA_DELETE, g_presets.pressed_btn == PA_DELETE, is_default);

    bool has_status = !g_presets.status.empty();
    std::string status = has_status
        ? g_presets.status
        : "Use the mouse wheel over a list to scroll. Unsaved changes are marked with *.";
    g_host->text(dc, status, 20, 526, 640, 20,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                 has_status ? *g_host->small_bold_font : *g_host->small_font,
                 has_status ? theme.accent : theme.text2);
}

static LRESULT CALLBACK presets_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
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
        paint_presets_window(mem);
        BitBlt(hdc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            scan_profile_dir();
            presetwin_reload();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        int x = g_host->logical_x((short)LOWORD(lp));
        int y = g_host->logical_x((short)HIWORD(lp));
        if (g_presets.profile_scroll_dragging || g_presets.history_scroll_dragging) {
            if (g_presets.profile_scroll_dragging)
                g_presets.profile_scroll =
                    preset_scroll_from_y(y, (int)g_presets.profile_rows.size());
            if (g_presets.history_scroll_dragging)
                g_presets.history_scroll =
                    preset_scroll_from_y(y, (int)g_presets.history.size());
            presetwin_clamp_scroll();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        int slot = preset_slot_at(x, y, kPresetLeftX, kPresetLeftW);
        int hp = -1;
        if (slot >= 0) {
            int idx = g_presets.profile_scroll + slot;
            if (idx < (int)g_presets.profile_rows.size() &&
                !g_presets.profile_rows[(size_t)idx].header)
                hp = idx;
        }
        if (g_presets.pressed_profile >= 0 && hp != g_presets.pressed_profile)
            hp = -1;
        int hslot = preset_slot_at(x, y, kPresetRightX, kPresetRightW);
        int hh = (hslot >= 0 && g_presets.history_scroll + hslot < (int)g_presets.history.size())
                     ? g_presets.history_scroll + hslot : -1;
        if (g_presets.pressed_history >= 0 && hh != g_presets.pressed_history)
            hh = -1;
        int btn = preset_btn_at(x, y);
        if (g_presets.pressed_btn != 0 && btn != g_presets.pressed_btn)
            btn = 0;
        bool close = preset_close_hit(x, y);
        if (hp != g_presets.hover_profile || hh != g_presets.hover_history ||
            btn != g_presets.hover_btn || close != g_presets.close_hover) {
            g_presets.hover_profile = hp;
            g_presets.hover_history = hh;
            g_presets.hover_btn = btn;
            g_presets.close_hover = close;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_presets.hover_profile = -1;
        g_presets.hover_history = -1;
        g_presets.hover_btn = 0;
        g_presets.close_hover = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = g_host->logical_x((short)LOWORD(lp));
        int y = g_host->logical_x((short)HIWORD(lp));
        if (preset_close_hit(x, y)) {
            g_presets.close_pressed = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int pcount = (int)g_presets.profile_rows.size();
        int hcount = (int)g_presets.history.size();
        if (preset_scrollbar_hit(x, y, pcount, kPresetScrollX)) {
            g_presets.profile_scroll_dragging = true;
            g_presets.profile_scroll = preset_scroll_from_y(y, pcount);
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (preset_scrollbar_hit(x, y, hcount, kPresetHistoryScrollX)) {
            g_presets.history_scroll_dragging = true;
            g_presets.history_scroll = preset_scroll_from_y(y, hcount);
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int btn = preset_btn_at(x, y);
        if (btn != 0) {
            bool disabled = preset_btn_disabled(*g_host->profile, btn);
            if (!disabled) {
                g_presets.pressed_btn = btn;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        int slot = preset_slot_at(x, y, kPresetLeftX, kPresetLeftW);
        if (slot >= 0) {
            int idx = g_presets.profile_scroll + slot;
            if (idx < (int)g_presets.profile_rows.size() &&
                !g_presets.profile_rows[(size_t)idx].header) {
                g_presets.pressed_profile = idx;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        int hslot = preset_slot_at(x, y, kPresetRightX, kPresetRightW);
        if (hslot >= 0 && g_presets.history_scroll + hslot < (int)g_presets.history.size()) {
            g_presets.pressed_history = g_presets.history_scroll + hslot;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = g_host->logical_x((short)LOWORD(lp));
        int y = g_host->logical_x((short)HIWORD(lp));
        if (g_presets.profile_scroll_dragging || g_presets.history_scroll_dragging) {
            if (g_presets.profile_scroll_dragging)
                g_presets.profile_scroll =
                    preset_scroll_from_y(y, (int)g_presets.profile_rows.size());
            if (g_presets.history_scroll_dragging)
                g_presets.history_scroll =
                    preset_scroll_from_y(y, (int)g_presets.history.size());
            g_presets.profile_scroll_dragging = false;
            g_presets.history_scroll_dragging = false;
            presetwin_clamp_scroll();
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        bool close_click = g_presets.close_pressed && preset_close_hit(x, y);
        int btn = g_presets.pressed_btn;
        bool btn_click = btn != 0 && preset_btn_at(x, y) == btn;
        int prof = g_presets.pressed_profile;
        int pslot = preset_slot_at(x, y, kPresetLeftX, kPresetLeftW);
        bool prof_click = prof >= 0 && pslot >= 0 &&
                          g_presets.profile_scroll + pslot == prof &&
                          prof < (int)g_presets.profile_rows.size() &&
                          !g_presets.profile_rows[(size_t)prof].header &&
                          g_presets.profile_rows[(size_t)prof].profile_index >= 0;
        int hist = g_presets.pressed_history;
        bool hist_click = hist >= 0 && preset_slot_at(x, y, kPresetRightX, kPresetRightW) >= 0 &&
                          g_presets.history_scroll + preset_slot_at(x, y, kPresetRightX, kPresetRightW) == hist;
        g_presets.close_pressed = false;
        g_presets.pressed_btn = 0;
        g_presets.pressed_profile = -1;
        g_presets.pressed_history = -1;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (close_click) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (btn_click) {
            g_presets.status.clear();
            PresetActionResult result = PresetActionResult::Cancelled;
            if (btn == PA_SAVE)
                result = g_host->save_prompt(hwnd);
            else if (btn == PA_SAVE_AS)
                result = g_host->save_as(hwnd);
            else if (btn == PA_RENAME)
                result = g_host->rename_preset(hwnd);
            else if (btn == PA_DELETE)
                result = g_host->delete_preset(hwnd);
            g_presets.status = preset_action_status(btn, result, g_host->last_status);
            scan_profile_dir();
            presetwin_reload();
            if (*g_host->main_hwnd)
                InvalidateRect(*g_host->main_hwnd, nullptr, FALSE);
        } else if (prof_click) {
            int profile_index = g_presets.profile_rows[(size_t)prof].profile_index;
            if (profile_index >= 0 && profile_index < (int)g_host->profiles->size()) {
                bool ok = select_profile(*g_host->main_hwnd,
                                         (*g_host->profiles)[(size_t)profile_index]);
                g_presets.status = ok ? "Applied preset: " + *g_host->profile
                                      : std::string(g_host->last_status);
                presetwin_reload();
            }
        } else if (hist_click && hist < (int)g_presets.history.size()) {
            bool ok = apply_history_file(*g_host->main_hwnd,
                                         g_presets.history[(size_t)hist].path);
            g_presets.status = ok ? "History snapshot loaded - Save to keep"
                                  : g_host->last_status;
            presetwin_reload();
            if (*g_host->main_hwnd)
                InvalidateRect(*g_host->main_hwnd, nullptr, FALSE);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_presets.pressed_profile = -1;
        g_presets.pressed_history = -1;
        g_presets.pressed_btn = 0;
        g_presets.close_pressed = false;
        g_presets.profile_scroll_dragging = false;
        g_presets.history_scroll_dragging = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hwnd, &pt);
        int x = g_host->logical_x(pt.x);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (x < (kPresetLeftX + kPresetLeftW + kPresetRightX) / 2) {
            if (delta > 0) g_presets.profile_scroll--; else if (delta < 0) g_presets.profile_scroll++;
        } else {
            if (delta > 0) g_presets.history_scroll--; else if (delta < 0) g_presets.history_scroll++;
        }
        presetwin_clamp_scroll();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g_presets.hwnd = nullptr;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void open_presets_window(HWND owner)
{
    if (g_presets.hwnd && IsWindow(g_presets.hwnd)) {
        scan_profile_dir();
        presetwin_reload();
        ShowWindow(g_presets.hwnd, SW_SHOW);
        SetForegroundWindow(g_presets.hwnd);
        InvalidateRect(g_presets.hwnd, nullptr, FALSE);
        return;
    }
    scan_profile_dir();
    g_presets.status.clear();
    presetwin_reload();
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = presets_proc;
        wc.hInstance = inst;
        wc.hIcon = *g_host->icon_big ? *g_host->icon_big
                                     : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPOPresets";
        if (!RegisterClassA(&wc))
            return;
        registered = true;
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rc = { 0, 0, g_host->px((float)kPresetWinW), g_host->px((float)kPresetWinH) };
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
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "LightAPOPresets", "LightAPO - Presets",
                               style, x, y, w, h, owner, nullptr, inst, nullptr);
    if (!dlg)
        return;
    g_presets.hwnd = dlg;
    g_presets.owner = owner;
    if (*g_host->icon_big)
        SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)*g_host->icon_big);
    if (*g_host->icon_small)
        SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)*g_host->icon_small);
    g_host->title_bar(dlg);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    UpdateWindow(dlg);
}
