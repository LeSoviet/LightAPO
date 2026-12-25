#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "config_format.h"
#include "mixer_window.h"
#include "preset_utils.h"
#include "presets_logic.h"
#include "presets_window.h"
#include "ui_text.h"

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

static bool profile_is_user(const std::string& name)
{
    return bundled_profile_id(name) == 0;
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
    if (!load_lighteq_config(path, out))
        return false;
    // Default presets keep auto clip on, including old copies without the key.
    if (!profile_is_user(name) && !out->clip_present) {
        out->auto_clip = true;
        out->clip_present = true;
    }
    return true;
}

bool save_profile_file(const std::string& name, const LightEqConfig& cfg, int scope,
                       const PresetMixerState* mixer)
{
    wchar_t final_path[MAX_PATH];
    if (!profile_path_for(name, final_path))
        return false;
    wchar_t tmp_path[MAX_PATH];
    wcscpy_s(tmp_path, final_path);
    wcscat_s(tmp_path, L".tmp");
    PresetMixerState empty;
    if (!save_preset_config(tmp_path, cfg, scope, mixer ? *mixer : empty))
        return false;
    return MoveFileExW(tmp_path, final_path,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void apply_loaded_preset(LightEqConfig* live, const LightEqConfig& loaded)
{
    if (!live)
        return;
    LightEqConfig next = loaded;
    if (!loaded.limiter_present) {
        next.limiter_enabled = live->limiter_enabled;
        next.limiter_ceiling_db = live->limiter_ceiling_db;
        next.limiter_release_ms = live->limiter_release_ms;
        next.limiter_lookahead_ms = live->limiter_lookahead_ms;
    }
    next.enabled = live->enabled;
    *live = next;
    if (g_host && g_host->config_loaded)
        g_host->config_loaded();
    if (loaded.clip_present && g_host && g_host->apply_auto_clip)
        g_host->apply_auto_clip(loaded.auto_clip);
    mixer_apply_preset(loaded.mixer);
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
    apply_loaded_preset(g_host->cfg, cfg);
    *g_host->profile = name;
    if (g_host->reset_dirty_baseline)
        g_host->reset_dirty_baseline(&cfg.mixer);
    else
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
        g_host->set_status("Could not load snapshot");
        g_host->invalidate(hwnd);
        return false;
    }
    bool enabled = g_host->cfg->enabled;
    apply_loaded_preset(g_host->cfg, cfg);
    g_host->cfg->enabled = enabled;
    if (g_host->refresh_dirty)
        g_host->refresh_dirty();
    else
        *g_host->unsaved = true;
    KillTimer(hwnd, g_host->save_timer);
    *g_host->save_pending = false;
    bool ok = g_host->write_engine_config();
    if (ok)
        g_host->set_status("Snapshot loaded - Save to keep");
    else
        g_host->set_status("Could not write config.txt");
    g_host->invalidate(hwnd);
    return ok;
}

static const int kPresetInlineHistoryX = 28;
static const int kPresetInlineHistoryW = 652;
static const int kPresetInlineHistoryScrollX = 692;
// Embedded in the main window the layout stretches to its full 960x824
// client (no centering offset); top-level keeps the 728x568 layout.
static const int kPresetEmbedOffX = 0;
static const int kPresetEmbedOffY = 0;
static const int kPresetHeaderNavL = 592;
static const int kPresetHeaderNavT = 23;
static const int kPresetHeaderNavR = 696;
static const int kPresetHeaderNavB = 53;
static const int kPresetRowActionW = 60;
static const int kPresetRowActionAreaW = kPresetRowActionW + 4;

struct HistoryRow {
    bool header = false;
    std::string label;
    std::string path;
};

struct PresetsWindowState {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    bool embedded = false;
    bool show_history = false;
    int hover_user = -1;
    int pressed_user = -1;
    int hover_default = -1;
    int pressed_default = -1;
    int hover_history = -1;
    int pressed_history = -1;
    int hover_btn = 0;
    int pressed_btn = 0;
    int hover_action_row = -1;
    int hover_action_col = -1;
    int hover_action_btn = 0;
    int pressed_action_row = -1;
    int pressed_action_col = -1;
    int pressed_action_btn = 0;
    int user_scroll = 0;
    int default_scroll = 0;
    int history_scroll = 0;
    bool user_scroll_dragging = false;
    bool default_scroll_dragging = false;
    bool history_scroll_dragging = false;
    std::vector<PresetListRow> user_rows;
    std::vector<PresetListRow> default_rows;
    std::vector<HistoryRow> history_rows;
    std::string status;
};

static PresetsWindowState g_presets;

static int presets_logical_x(int physical)
{
    int v = g_host->logical_x(physical);
    return g_presets.embedded ? v - kPresetEmbedOffX : v;
}

static int presets_logical_y(int physical)
{
    int v = g_host->logical_x(physical);
    return g_presets.embedded ? v - kPresetEmbedOffY : v;
}

static int presets_visible_rows()
{
    return g_presets.embedded ? 8 : kPresetVisibleRows;
}

static int presets_win_w()
{
    return g_presets.embedded ? 960 : kPresetWinW;
}

static int presets_win_h()
{
    return g_presets.embedded ? 824 : kPresetWinH;
}

static int presets_card_w()
{
    return g_presets.embedded ? 458 : kPresetColCardW;
}

static int presets_card_bottom()
{
    return g_presets.embedded ? 506 : (kPresetColCardY + kPresetColCardH);
}

static int presets_list_w()
{
    return presets_card_w() - 44;
}

static int presets_right_list_x()
{
    return (g_presets.embedded ? 486 : 372) + 12;
}

static int presets_scroll_x(int col)
{
    const int lx = col ? presets_right_list_x() : kPresetLeftX;
    return lx + presets_list_w() + 12;
}

static int presets_hist_w()
{
    return g_presets.embedded ? 884 : kPresetInlineHistoryW;
}

static int presets_hist_list_x()
{
    return kPresetInlineHistoryX;
}

// Embedded combined mode: snapshots live in a bottom panel (518..788,
// list at y=560, 5 rows); elsewhere they fill the history view as before.
static bool presets_snap_combined()
{
    return g_presets.embedded && !g_presets.show_history;
}

static int presets_snap_visible_rows()
{
    return presets_snap_combined() ? 5 : kPresetVisibleRows;
}

static int presets_snap_list_y()
{
    return presets_snap_combined() ? 560 : kPresetListY;
}

static int presets_hist_scroll_x()
{
    return g_presets.embedded ? 924 : kPresetInlineHistoryScrollX;
}

static void presetwin_clamp_scroll()
{
    const int vis = presets_visible_rows();
    g_presets.user_scroll = preset_clamp_scroll((int)g_presets.user_rows.size(),
                                                g_presets.user_scroll, vis);
    g_presets.default_scroll = preset_clamp_scroll((int)g_presets.default_rows.size(),
                                                   g_presets.default_scroll, vis);
    g_presets.history_scroll = preset_clamp_scroll((int)g_presets.history_rows.size(),
                                                   g_presets.history_scroll,
                                                   presets_snap_visible_rows());
}

static void presetwin_reload()
{
    g_presets.user_rows = build_preset_column(*g_host->profiles, g_profile_user_flags, true);
    g_presets.default_rows = build_preset_column(*g_host->profiles, g_profile_user_flags, false);
    presetwin_clamp_scroll();
}

static void presetwin_reload_history()
{
    g_presets.history_rows.clear();
    std::wstring root = lighteq_history_dir();
    CreateDirectoryW(root.c_str(), nullptr);
    std::wstring pattern = root + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    std::vector<std::wstring> dirs;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0)
                dirs.push_back(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(dirs.begin(), dirs.end(), [](const std::wstring& a, const std::wstring& b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    for (const std::wstring& dn : dirs) {
        wchar_t dpath[MAX_PATH];
        swprintf_s(dpath, MAX_PATH, L"%s\\%s", root.c_str(), dn.c_str());
        std::wstring fpattern = std::wstring(dpath) + L"\\*.txt";
        WIN32_FIND_DATAW ffd;
        HANDLE fh = FindFirstFileW(fpattern.c_str(), &ffd);
        std::vector<std::wstring> names;
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if (!(ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                    names.push_back(ffd.cFileName);
            } while (FindNextFileW(fh, &ffd));
            FindClose(fh);
        }
        if (names.empty())
            continue;
        sort_history_file_names(names);
        std::string profile = g_host->wide_to_utf8(dn);
        std::vector<std::string> paths;
        paths.reserve(names.size());
        for (const std::wstring& n : names) {
            wchar_t full[MAX_PATH];
            swprintf_s(full, MAX_PATH, L"%s\\%s", dpath, n.c_str());
            paths.push_back(g_host->wide_to_utf8(full));
        }
        std::vector<PresetHistoryEntry> entries = build_preset_history(profile, paths, 10000);
        if (entries.empty())
            continue;
        std::string header = profile + " (" + std::to_string(entries.size()) + ")";
        for (char& c : header) {
            if (c >= 'a' && c <= 'z')
                c = (char)(c - 'a' + 'A');
        }
        g_presets.history_rows.push_back({ true, header, std::string() });
        for (const PresetHistoryEntry& e : entries)
            g_presets.history_rows.push_back({ false, e.label, e.path });
    }
    presetwin_clamp_scroll();
}

static const char* kIconStar = "\xEE\x9C\xB4"; // U+E734 fallback if the stock icon fails

// Native Windows audio-files stock icon: crisp at row size, unlike a small
// outline glyph. Loaded once, drawn for every preset/snapshot row.
static HICON g_preset_stock_icon = nullptr;

static HICON preset_stock_icon()
{
    if (!g_preset_stock_icon) {
        SHSTOCKICONINFO sii{};
        sii.cbSize = sizeof(sii);
        if (SUCCEEDED(SHGetStockIconInfo(SIID_AUDIOFILES, SHGFI_ICON | SHGFI_LARGEICON, &sii)))
            g_preset_stock_icon = sii.hIcon;
    }
    return g_preset_stock_icon;
}

static void draw_preset_row_icon(HDC dc, int x, int y, const Theme& theme, bool current)
{
    if (HICON icon = preset_stock_icon()) {
        DrawIconEx(dc, g_host->px((float)x), g_host->px((float)y), icon,
                   g_host->px(24.0f), g_host->px(24.0f), 0, nullptr, DI_NORMAL);
    } else {
        g_host->text(dc, kIconStar, x + 4, y - 8, 16, kPresetRowH,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE, *g_host->icon_font,
                     current ? theme.accent : theme.text2);
    }
}

static bool presets_embedded_mode()
{
    return g_host->embedded_windows && *g_host->embedded_windows;
}

static int preset_header_nav_l()
{
    return g_presets.embedded ? 736 : kPresetHeaderNavL;
}

static int preset_header_nav_r()
{
    return g_presets.embedded ? 840 : kPresetHeaderNavR;
}

static bool preset_header_action_hit(int x, int y)
{
    if (g_presets.embedded)
        return false; // No Snapshots/Back button while embedded.
    return x >= preset_header_nav_l() && x <= preset_header_nav_r() &&
           y >= kPresetHeaderNavT && y <= kPresetHeaderNavB;
}

// Embedded only: top-level Presets has no Close button (title bar closes it).
static bool preset_header_close_hit(int x, int y)
{
    return g_presets.embedded && x >= 848 && x <= 928 &&
           y >= kPresetHeaderNavT && y <= kPresetHeaderNavB;
}


static int preset_row_action_at(int x, int y, int row_y, int list_x, int list_w)
{
    if (y < row_y + 8 || y > row_y + 32)
        return 0;
    int start = list_x + list_w - kPresetRowActionAreaW;
    return x >= start && x < start + kPresetRowActionW ? PA_DELETE : 0;
}

static bool preset_row_action_disabled(const std::string& preset, int action)
{
    return action != PA_DELETE || preset == "Default";
}

static COLORREF preset_shade(COLORREF c, float f)
{
    int r = (int)(GetRValue(c) * f);
    int g = (int)(GetGValue(c) * f);
    int b = (int)(GetBValue(c) * f);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

static void paint_preset_column(HDC dc, const Theme& theme, int col,
                                const std::vector<PresetListRow>& rows,
                                int scroll, int hover, int pressed, int list_x, int list_w,
                                int scroll_x, const char* empty_text)
{
    const std::string& profile = *g_host->profile;
    const int vis = presets_visible_rows();
    int count = (int)rows.size();
    if (count == 0) {
        g_host->text(dc, empty_text, list_x + 4, kPresetListY + 10, list_w, 20,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->small_font, theme.text2);
        return;
    }
    for (int slot = 0; slot < vis; slot++) {
        int idx = scroll + slot;
        if (idx >= count)
            break;
        int y = kPresetListY + slot * kPresetRowPitch;
        const PresetListRow& row = rows[(size_t)idx];
        bool current = row.label == profile;
        bool active = hover == idx || pressed == idx;
        if (pressed == idx || active || current) {
            COLORREF fill = pressed == idx ? theme.control_pressed
                            : theme.control_hover;
            g_host->fill_round(dc, (float)list_x, (float)y,
                               (float)(list_x + list_w), (float)(y + kPresetRowH), 6,
                               fill, nullptr);
        }
        if (current)
            g_host->fill_round(dc, (float)list_x, (float)y, (float)(list_x + 3),
                               (float)(y + kPresetRowH), 1.5f, theme.accent, nullptr);
        draw_preset_row_icon(dc, list_x + 8, y + 8, theme, current);
        std::string label = row.label;
        if (current && *g_host->unsaved)
            label += " *";
        g_host->text(dc, label, list_x + 40, y, list_w - 48 - kPresetRowActionAreaW,
                     kPresetRowH, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                     *g_host->font, theme.text);
        int al = list_x + list_w - kPresetRowActionAreaW;
        bool disabled = preset_row_action_disabled(row.label, PA_DELETE);
        bool ahover = g_presets.hover_action_col == col &&
                      g_presets.hover_action_row == idx &&
                      g_presets.hover_action_btn == PA_DELETE;
        bool apressed = g_presets.pressed_action_col == col &&
                        g_presets.pressed_action_row == idx &&
                        g_presets.pressed_action_btn == PA_DELETE;
        bool hovered = (ahover || apressed) && !disabled;
        COLORREF fill = disabled ? theme.control
                        : hovered ? (apressed ? preset_shade(theme.accent, 0.82f) : theme.accent)
                        : theme.control;
        COLORREF border = hovered ? preset_shade(theme.accent, 0.78f) : theme.control_border;
        COLORREF fg = disabled ? theme.text2 : hovered ? theme.on_accent : theme.text;
        g_host->fill_round(dc, (float)al, (float)(y + 8), (float)(al + kPresetRowActionW),
                           (float)(y + 32), 4, fill, &border);
        g_host->text(dc, "Delete", al, y + 8, kPresetRowActionW, 24,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE, *g_host->button_font, fg);
        if (slot < vis - 1 && idx + 1 < count)
            g_host->fill_round(dc, (float)(list_x + 12), (float)(y + kPresetRowPitch - 1),
                               (float)(list_x + list_w - 12), (float)(y + kPresetRowPitch),
                               0, theme.card_border, nullptr);
    }
    if (count > vis) {
        float sx = (float)scroll_x, sw = (float)kPresetScrollW;
        g_host->fill_round(dc, sx, (float)kPresetScrollTop, sx + sw,
                           (float)(kPresetScrollTop + vis * kPresetRowPitch), sw * 0.5f,
                           theme.track, nullptr);
        int thumb_h = preset_scroll_thumb_h(count, vis);
        int thumb_y = preset_scroll_thumb_y(count, scroll, vis);
        g_host->fill_round(dc, sx, (float)thumb_y, sx + sw, (float)(thumb_y + thumb_h),
                           sw * 0.5f, theme.text2, nullptr);
    }
}

static void paint_inline_history(HDC dc, const Theme& theme)
{
    const int vis = presets_snap_visible_rows();
    const int list_y = presets_snap_list_y();
    const int card_y = presets_snap_combined() ? 518 : kPresetColCardY;
    const int card_bottom = presets_snap_combined() ? 788 : presets_card_bottom();
    const int card_x = presets_hist_list_x() - 12;
    const int card_right = presets_hist_scroll_x() + 20;
    g_host->fill_round(dc, (float)card_x, (float)card_y, (float)card_right,
                       (float)card_bottom, 8, theme.card, &theme.card_border);
    int snapshot_count = 0;
    for (const HistoryRow& r : g_presets.history_rows)
        if (!r.header)
            snapshot_count++;
    char title[64];
    snprintf(title, sizeof(title), "PRESET SNAPSHOTS (%d)", snapshot_count);
    g_host->text(dc, title, presets_hist_list_x(), card_y + 12,
                 presets_hist_w(), 18, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                 *g_host->small_bold_font, theme.text2);
    int count = (int)g_presets.history_rows.size();
    if (count == 0) {
        g_host->text(dc, "No snapshots yet.", presets_hist_list_x() + 4,
                     list_y + 10, presets_hist_w(), 20,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->small_font, theme.text2);
    }
    for (int slot = 0; slot < vis; slot++) {
        int idx = g_presets.history_scroll + slot;
        if (idx >= count)
            break;
        int y = list_y + slot * kPresetRowPitch;
        const HistoryRow& row = g_presets.history_rows[(size_t)idx];
        if (row.header) {
            g_host->fill_round(dc, (float)presets_hist_list_x(), (float)(y + 4),
                               (float)(presets_hist_list_x() + presets_hist_w()),
                               (float)(y + kPresetRowH - 4), 6, theme.control_hover, nullptr);
            g_host->fill_round(dc, (float)presets_hist_list_x(), (float)(y + 4),
                               (float)(presets_hist_list_x() + 3),
                               (float)(y + kPresetRowH - 4), 1.5f, theme.accent, nullptr);
            g_host->text(dc, row.label.c_str(), presets_hist_list_x() + 12, y,
                         presets_hist_w() - 24, kPresetRowH,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                         *g_host->small_bold_font, theme.text);
            continue;
        }
        bool active = g_presets.hover_history == idx || g_presets.pressed_history == idx;
        if (active) {
            COLORREF fill = g_presets.pressed_history == idx ? theme.control_pressed
                            : theme.control_hover;
            g_host->fill_round(dc, (float)presets_hist_list_x(), (float)y,
                               (float)(presets_hist_list_x() + presets_hist_w()),
                               (float)(y + kPresetRowH), 6, fill, nullptr);
        }
        draw_preset_row_icon(dc, presets_hist_list_x() + 8, y + 8, theme, active);
        g_host->text(dc, row.label, presets_hist_list_x() + 40, y, presets_hist_w() - 48,
                     kPresetRowH, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                     *g_host->font, theme.text);
        if (slot < vis - 1 && idx + 1 < count &&
            !g_presets.history_rows[(size_t)(idx + 1)].header)
            g_host->fill_round(dc, (float)(presets_hist_list_x() + 12),
                               (float)(y + kPresetRowPitch - 1),
                               (float)(presets_hist_list_x() + presets_hist_w() - 12),
                               (float)(y + kPresetRowPitch), 0, theme.card_border, nullptr);
    }
    if (count > vis) {
        float sx = (float)presets_hist_scroll_x(), sw = (float)kPresetScrollW;
        g_host->fill_round(dc, sx, (float)list_y, sx + sw,
                           (float)(list_y + vis * kPresetRowPitch), sw * 0.5f,
                           theme.track, nullptr);
        int thumb_h = preset_scroll_thumb_h(count, vis);
        int thumb_y = preset_scroll_thumb_y(count, g_presets.history_scroll, vis, list_y);
        g_host->fill_round(dc, sx, (float)thumb_y, sx + sw, (float)(thumb_y + thumb_h),
                           sw * 0.5f, theme.text2, nullptr);
    }
}

static const int kPresetBackBtn = 100;
static const int kPresetCloseBtn = 101;

static void paint_presets_window(HDC dc)
{
    const Theme& theme = *g_host->theme;
    const int win_w = presets_win_w();
    const int card_w = presets_card_w();
    const int right_card_x = g_presets.embedded ? 486 : 372;
    const int list_w = card_w - 44;
    const int right_list_x = right_card_x + 12;
    RECT all = { 0, 0, g_host->px((float)win_w), g_host->px((float)presets_win_h()) };
    HBRUSH bg = CreateSolidBrush(theme.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    g_host->fill_round(dc, 16, 6, (float)(win_w - 16), 70, 8, theme.card, &theme.card_border);
    g_host->text(dc, g_presets.show_history ? "Preset snapshots" : "Presets", 32, 8, 400, 34,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->header_font, theme.text);
    g_host->text(dc, g_presets.show_history
                        ? "Select a snapshot to load it, then Save to keep it."
                        : "Select a preset to apply it.",
                 32, 42, 480, 16, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                 *g_host->small_font, theme.text2);
    int header_btn = g_presets.show_history ? kPresetBackBtn : PA_HISTORY;
    if (!g_presets.embedded)
        g_host->plain_button(dc, preset_header_nav_l(), kPresetHeaderNavT,
                             preset_header_nav_r(), kPresetHeaderNavB,
                             g_presets.show_history ? "Back" : "Snapshots",
                             g_presets.hover_btn == header_btn,
                             g_presets.pressed_btn == header_btn, false);
    if (g_presets.embedded)
        g_host->plain_button(dc, 848, kPresetHeaderNavT, 928, kPresetHeaderNavB, "Close",
                             g_presets.hover_btn == kPresetCloseBtn,
                             g_presets.pressed_btn == kPresetCloseBtn, false);

    if (g_presets.show_history) {
        paint_inline_history(dc, theme);
    } else {
        g_host->fill_round(dc, 16, (float)kPresetColCardY, (float)(16 + card_w),
                           (float)presets_card_bottom(), 8, theme.card, &theme.card_border);
        g_host->fill_round(dc, (float)right_card_x, (float)kPresetColCardY,
                           (float)(right_card_x + card_w), (float)presets_card_bottom(), 8,
                           theme.card, &theme.card_border);

        char left_title[64], right_title[64];
        snprintf(left_title, sizeof(left_title), "YOUR PRESETS (%d)",
                 (int)g_presets.user_rows.size());
        snprintf(right_title, sizeof(right_title), "DEFAULT PRESETS (%d)",
                 (int)g_presets.default_rows.size());
        g_host->text(dc, left_title, kPresetLeftX, kPresetColCardY + 12, list_w, 18,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->small_bold_font, theme.text2);
        g_host->text(dc, right_title, right_list_x, kPresetColCardY + 12, list_w, 18,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE, *g_host->small_bold_font, theme.text2);

        paint_preset_column(dc, theme, 0, g_presets.user_rows, g_presets.user_scroll,
                            g_presets.hover_user, g_presets.pressed_user,
                            kPresetLeftX, list_w, kPresetLeftX + list_w + 12,
                            "No custom presets yet");
        paint_preset_column(dc, theme, 1, g_presets.default_rows, g_presets.default_scroll,
                            g_presets.hover_default, g_presets.pressed_default,
                            right_list_x, list_w, right_list_x + list_w + 12,
                            "No default presets");
        if (g_presets.embedded)
            paint_inline_history(dc, theme);
    }

    bool has_status = !g_presets.status.empty();
    std::string status = has_status
        ? g_presets.status
        : (g_presets.show_history ? "Use the mouse wheel to scroll the snapshots list."
                                  : "Use the mouse wheel over a list to scroll. Unsaved changes are marked with *.");
    g_host->text(dc, status, 28, g_presets.embedded ? 796 : 538, win_w - 56, 18,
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
        if (g_presets.embedded) {
            HBRUSH bg = CreateSolidBrush(g_host->theme->bg);
            FillRect(mem, &client, bg);
            DeleteObject(bg);
            SetViewportOrgEx(mem, g_host->px((float)kPresetEmbedOffX),
                             g_host->px((float)kPresetEmbedOffY), nullptr);
        }
        IntersectClipRect(mem, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right,
                          ps.rcPaint.bottom);
        ui_text_set_clip(&ps.rcPaint);
        paint_presets_window(mem);
        ui_text_set_clip(nullptr);
        if (g_presets.embedded)
            SetViewportOrgEx(mem, 0, 0, nullptr);
        BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
               ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top,
               SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            // Embedded: activation toggles often (parent focus, prompts);
            // rescanning profiles every time caused visible flicker. The
            // open path already loaded everything.
            if (!g_presets.embedded) {
                scan_profile_dir();
                presetwin_reload();
                if (g_presets.show_history)
                    presetwin_reload_history();
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        int x = presets_logical_x((short)LOWORD(lp));
        int y = presets_logical_y((short)HIWORD(lp));
        if (g_presets.user_scroll_dragging || g_presets.default_scroll_dragging ||
            g_presets.history_scroll_dragging) {
            if (g_presets.user_scroll_dragging)
                g_presets.user_scroll = preset_scroll_from_y(y, (int)g_presets.user_rows.size(), presets_visible_rows());
            if (g_presets.default_scroll_dragging)
                g_presets.default_scroll =
                    preset_scroll_from_y(y, (int)g_presets.default_rows.size(), presets_visible_rows());
            if (g_presets.history_scroll_dragging)
                g_presets.history_scroll =
                    preset_scroll_from_y(y, (int)g_presets.history_rows.size(), presets_snap_visible_rows(), presets_snap_list_y());
            presetwin_clamp_scroll();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        int hu = -1, hd = -1, hh = -1;
        int btn = 0;
        int action_col = -1, action_row = -1, action_btn = 0;
        if (g_presets.show_history) {
            int slot = preset_slot_at(x, y, presets_hist_list_x(), presets_hist_w(), presets_snap_visible_rows(), presets_snap_list_y());
            if (slot >= 0 && g_presets.history_scroll + slot < (int)g_presets.history_rows.size() &&
                !g_presets.history_rows[(size_t)(g_presets.history_scroll + slot)].header)
                hh = g_presets.history_scroll + slot;
            if (g_presets.pressed_history >= 0 && hh != g_presets.pressed_history)
                hh = -1;
        } else {
            int uslot = preset_slot_at(x, y, kPresetLeftX, presets_list_w(), presets_visible_rows());
            hu = (uslot >= 0 && g_presets.user_scroll + uslot < (int)g_presets.user_rows.size())
                     ? g_presets.user_scroll + uslot : -1;
            if (g_presets.pressed_user >= 0 && hu != g_presets.pressed_user)
                hu = -1;
            if (hu >= 0) {
                int row_y = kPresetListY + (hu - g_presets.user_scroll) * kPresetRowPitch;
                int a = preset_row_action_at(x, y, row_y, kPresetLeftX, presets_list_w());
                if (a != 0 && !preset_row_action_disabled(g_presets.user_rows[(size_t)hu].label, a)) {
                    action_col = 0;
                    action_row = hu;
                    action_btn = a;
                }
            }
            int dslot = preset_slot_at(x, y, presets_right_list_x(), presets_list_w(), presets_visible_rows());
            hd = (dslot >= 0 &&
                  g_presets.default_scroll + dslot < (int)g_presets.default_rows.size())
                     ? g_presets.default_scroll + dslot : -1;
            if (g_presets.pressed_default >= 0 && hd != g_presets.pressed_default)
                hd = -1;
            if (hd >= 0) {
                int row_y = kPresetListY + (hd - g_presets.default_scroll) * kPresetRowPitch;
                int a = preset_row_action_at(x, y, row_y, presets_right_list_x(), presets_list_w());
                if (a != 0 &&
                    !preset_row_action_disabled(g_presets.default_rows[(size_t)hd].label, a)) {
                    action_col = 1;
                    action_row = hd;
                    action_btn = a;
                }
            }
            if (g_presets.embedded) {
                int sslot = preset_slot_at(x, y, presets_hist_list_x(), presets_hist_w(),
                                           presets_snap_visible_rows(), presets_snap_list_y());
                if (sslot >= 0 &&
                    g_presets.history_scroll + sslot < (int)g_presets.history_rows.size() &&
                    !g_presets.history_rows[(size_t)(g_presets.history_scroll + sslot)].header)
                    hh = g_presets.history_scroll + sslot;
                if (g_presets.pressed_history >= 0 && hh != g_presets.pressed_history)
                    hh = -1;
            }
        }
        if (preset_header_close_hit(x, y))
            btn = kPresetCloseBtn;
        else if (preset_header_action_hit(x, y))
            btn = g_presets.show_history ? kPresetBackBtn : PA_HISTORY;
        if (g_presets.pressed_btn != 0 && btn != g_presets.pressed_btn)
            btn = 0;
        if (g_presets.pressed_action_btn != 0 &&
            (action_col != g_presets.pressed_action_col || action_row != g_presets.pressed_action_row ||
             action_btn != g_presets.pressed_action_btn)) {
            action_col = -1;
            action_row = -1;
            action_btn = 0;
        }
        if (hu != g_presets.hover_user || hd != g_presets.hover_default ||
            hh != g_presets.hover_history || btn != g_presets.hover_btn ||
            action_col != g_presets.hover_action_col || action_row != g_presets.hover_action_row ||
            action_btn != g_presets.hover_action_btn) {
            g_presets.hover_user = hu;
            g_presets.hover_default = hd;
            g_presets.hover_history = hh;
            g_presets.hover_btn = btn;
            g_presets.hover_action_col = action_col;
            g_presets.hover_action_row = action_row;
            g_presets.hover_action_btn = action_btn;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_presets.hover_user = -1;
        g_presets.hover_default = -1;
        g_presets.hover_history = -1;
        g_presets.hover_btn = 0;
        g_presets.hover_action_col = -1;
        g_presets.hover_action_row = -1;
        g_presets.hover_action_btn = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = presets_logical_x((short)LOWORD(lp));
        int y = presets_logical_y((short)HIWORD(lp));
        if (preset_header_close_hit(x, y)) {
            g_presets.pressed_btn = kPresetCloseBtn;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (preset_header_action_hit(x, y)) {
            g_presets.pressed_btn = g_presets.show_history ? kPresetBackBtn : PA_HISTORY;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_presets.show_history) {
            int hcount = (int)g_presets.history_rows.size();
            if (preset_scrollbar_hit(x, y, hcount, presets_hist_scroll_x(), presets_snap_visible_rows(), presets_snap_list_y())) {
                g_presets.history_scroll_dragging = true;
                g_presets.history_scroll = preset_scroll_from_y(y, hcount, presets_snap_visible_rows(), presets_snap_list_y());
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int slot = preset_slot_at(x, y, presets_hist_list_x(), presets_hist_w(), presets_snap_visible_rows(), presets_snap_list_y());
            if (slot >= 0) {
                int idx = g_presets.history_scroll + slot;
                if (idx < hcount && !g_presets.history_rows[(size_t)idx].header) {
                    g_presets.pressed_history = idx;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        int ucount = (int)g_presets.user_rows.size();
        int dcount = (int)g_presets.default_rows.size();
        if (preset_scrollbar_hit(x, y, ucount, presets_scroll_x(0), presets_visible_rows())) {
            g_presets.user_scroll_dragging = true;
            g_presets.user_scroll = preset_scroll_from_y(y, ucount, presets_visible_rows());
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (preset_scrollbar_hit(x, y, dcount, presets_scroll_x(1), presets_visible_rows())) {
            g_presets.default_scroll_dragging = true;
            g_presets.default_scroll = preset_scroll_from_y(y, dcount, presets_visible_rows());
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_presets.embedded) {
            int hcount2 = (int)g_presets.history_rows.size();
            if (preset_scrollbar_hit(x, y, hcount2, presets_hist_scroll_x(),
                                     presets_snap_visible_rows(), presets_snap_list_y())) {
                g_presets.history_scroll_dragging = true;
                g_presets.history_scroll =
                    preset_scroll_from_y(y, hcount2, presets_snap_visible_rows(), presets_snap_list_y());
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int sslot = preset_slot_at(x, y, presets_hist_list_x(), presets_hist_w(),
                                       presets_snap_visible_rows(), presets_snap_list_y());
            if (sslot >= 0) {
                int idx = g_presets.history_scroll + sslot;
                if (idx < hcount2 && !g_presets.history_rows[(size_t)idx].header) {
                    g_presets.pressed_history = idx;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
        }
        int uslot = preset_slot_at(x, y, kPresetLeftX, presets_list_w(), presets_visible_rows());
        if (uslot >= 0 && g_presets.user_scroll + uslot < (int)g_presets.user_rows.size()) {
            int idx = g_presets.user_scroll + uslot;
            int row_y = kPresetListY + uslot * kPresetRowPitch;
            int a = preset_row_action_at(x, y, row_y, kPresetLeftX, presets_list_w());
            if (a != 0) {
                if (preset_row_action_disabled(g_presets.user_rows[(size_t)idx].label, a))
                    return 0;
                g_presets.pressed_action_col = 0;
                g_presets.pressed_action_row = idx;
                g_presets.pressed_action_btn = a;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            g_presets.pressed_user = idx;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int dslot = preset_slot_at(x, y, presets_right_list_x(), presets_list_w(), presets_visible_rows());
        if (dslot >= 0 && g_presets.default_scroll + dslot < (int)g_presets.default_rows.size()) {
            int idx = g_presets.default_scroll + dslot;
            int row_y = kPresetListY + dslot * kPresetRowPitch;
            int a = preset_row_action_at(x, y, row_y, presets_right_list_x(), presets_list_w());
            if (a != 0) {
                if (preset_row_action_disabled(g_presets.default_rows[(size_t)idx].label, a))
                    return 0;
                g_presets.pressed_action_col = 1;
                g_presets.pressed_action_row = idx;
                g_presets.pressed_action_btn = a;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            g_presets.pressed_default = idx;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = presets_logical_x((short)LOWORD(lp));
        int y = presets_logical_y((short)HIWORD(lp));
        if (g_presets.user_scroll_dragging || g_presets.default_scroll_dragging ||
            g_presets.history_scroll_dragging) {
            if (g_presets.user_scroll_dragging)
                g_presets.user_scroll = preset_scroll_from_y(y, (int)g_presets.user_rows.size(), presets_visible_rows());
            if (g_presets.default_scroll_dragging)
                g_presets.default_scroll =
                    preset_scroll_from_y(y, (int)g_presets.default_rows.size(), presets_visible_rows());
            if (g_presets.history_scroll_dragging)
                g_presets.history_scroll =
                    preset_scroll_from_y(y, (int)g_presets.history_rows.size(), presets_snap_visible_rows(), presets_snap_list_y());
            g_presets.user_scroll_dragging = false;
            g_presets.default_scroll_dragging = false;
            g_presets.history_scroll_dragging = false;
            presetwin_clamp_scroll();
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int btn = g_presets.pressed_btn;
        bool btn_click = btn != 0 && preset_header_action_hit(x, y) &&
                         btn == (g_presets.show_history ? kPresetBackBtn : PA_HISTORY);
        bool close_click = btn == kPresetCloseBtn && preset_header_close_hit(x, y);
        int hist = g_presets.pressed_history;
        int hslot = preset_slot_at(x, y, presets_hist_list_x(), presets_hist_w(), presets_snap_visible_rows(), presets_snap_list_y());
        bool hist_click = (g_presets.show_history || g_presets.embedded) && hist >= 0 && hslot >= 0 &&
                          g_presets.history_scroll + hslot == hist &&
                          hist < (int)g_presets.history_rows.size() &&
                          !g_presets.history_rows[(size_t)hist].header;
        int user = g_presets.pressed_user;
        int uslot = preset_slot_at(x, y, kPresetLeftX, presets_list_w(), presets_visible_rows());
        bool user_click = !g_presets.show_history && user >= 0 && uslot >= 0 &&
                          g_presets.user_scroll + uslot == user &&
                          user < (int)g_presets.user_rows.size();
        int def = g_presets.pressed_default;
        int dslot = preset_slot_at(x, y, presets_right_list_x(), presets_list_w(), presets_visible_rows());
        bool def_click = !g_presets.show_history && def >= 0 && dslot >= 0 &&
                         g_presets.default_scroll + dslot == def &&
                         def < (int)g_presets.default_rows.size();
        int arow = g_presets.pressed_action_row;
        int acol = g_presets.pressed_action_col;
        int abtn = g_presets.pressed_action_btn;
        bool action_click = abtn != 0 && arow >= 0 && acol >= 0 && !g_presets.show_history;
        if (action_click) {
            const std::vector<PresetListRow>& rows =
                acol == 0 ? g_presets.user_rows : g_presets.default_rows;
            int scroll = acol == 0 ? g_presets.user_scroll : g_presets.default_scroll;
            int list_x = acol == 0 ? kPresetLeftX : presets_right_list_x();
            int list_w = presets_list_w();
            int slot = preset_slot_at(x, y, list_x, list_w, presets_visible_rows());
            int row_y = slot >= 0 ? kPresetListY + slot * kPresetRowPitch : -1;
            action_click = arow < (int)rows.size() && slot >= 0 &&
                           scroll + slot == arow &&
                           preset_row_action_at(x, y, row_y, list_x, list_w) == abtn &&
                           !preset_row_action_disabled(rows[(size_t)arow].label, abtn);
        }
        g_presets.pressed_btn = 0;
        g_presets.pressed_user = -1;
        g_presets.pressed_default = -1;
        g_presets.pressed_history = -1;
        g_presets.pressed_action_col = -1;
        g_presets.pressed_action_row = -1;
        g_presets.pressed_action_btn = 0;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (close_click) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (g_presets.show_history) {
            if (btn_click && btn == kPresetBackBtn) {
                g_presets.show_history = false;
                g_presets.history_scroll = 0;
            } else if (hist_click) {
                const HistoryRow& row = g_presets.history_rows[(size_t)hist];
                apply_history_file(*g_host->main_hwnd, row.path);
                DestroyWindow(hwnd);
                return 0;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (btn_click && btn == PA_HISTORY) {
            g_presets.show_history = true;
            g_presets.history_scroll = 0;
            presetwin_reload_history();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (action_click) {
            const std::vector<PresetListRow>& rows =
                acol == 0 ? g_presets.user_rows : g_presets.default_rows;
            const std::string preset = rows[(size_t)arow].label;
            g_presets.status.clear();
            PresetActionResult result = PresetActionResult::Cancelled;
            if (abtn == PA_DELETE && g_host->delete_named)
                result = g_host->delete_named(hwnd, preset);
            g_presets.status = preset_action_status(abtn, result, g_host->last_status);
            scan_profile_dir();
            presetwin_reload();
            if (*g_host->main_hwnd)
                InvalidateRect(*g_host->main_hwnd, nullptr, FALSE);
        } else if (hist_click) {
            const HistoryRow& row = g_presets.history_rows[(size_t)hist];
            apply_history_file(*g_host->main_hwnd, row.path);
            DestroyWindow(hwnd);
            return 0;
        } else if (user_click || def_click) {
            const PresetListRow& row = user_click ? g_presets.user_rows[(size_t)user]
                                                  : g_presets.default_rows[(size_t)def];
            int profile_index = row.profile_index;
            if (profile_index >= 0 && profile_index < (int)g_host->profiles->size()) {
                select_profile(*g_host->main_hwnd,
                               (*g_host->profiles)[(size_t)profile_index]);
                DestroyWindow(hwnd);
                return 0;
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_presets.pressed_user = -1;
        g_presets.pressed_default = -1;
        g_presets.pressed_history = -1;
        g_presets.pressed_btn = 0;
        g_presets.pressed_action_col = -1;
        g_presets.pressed_action_row = -1;
        g_presets.pressed_action_btn = 0;
        g_presets.user_scroll_dragging = false;
        g_presets.default_scroll_dragging = false;
        g_presets.history_scroll_dragging = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hwnd, &pt);
        int x = presets_logical_x(pt.x);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (g_presets.show_history ||
            (g_presets.embedded && presets_logical_y(pt.y) >= 518)) {
            if (delta > 0) g_presets.history_scroll--;
            else if (delta < 0) g_presets.history_scroll++;
        } else if (x < (kPresetLeftX + presets_list_w() + presets_right_list_x()) / 2) {
            if (delta > 0) g_presets.user_scroll--; else if (delta < 0) g_presets.user_scroll++;
        } else {
            if (delta > 0) g_presets.default_scroll--; else if (delta < 0) g_presets.default_scroll++;
        }
        presetwin_clamp_scroll();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            if (g_presets.show_history) {
                g_presets.show_history = false;
                g_presets.history_scroll = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_preset_stock_icon) {
            DestroyIcon(g_preset_stock_icon);
            g_preset_stock_icon = nullptr;
        }
        g_presets.hwnd = nullptr;
        g_presets.embedded = false;
        g_presets.show_history = false;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void open_presets_window(HWND owner)
{
    if (g_presets.hwnd && IsWindow(g_presets.hwnd)) {
        scan_profile_dir();
        presetwin_reload();
        if (g_presets.embedded)
            presetwin_reload_history();
        if (g_presets.embedded) {
            SetWindowPos(g_presets.hwnd, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            SetFocus(g_presets.hwnd);
        } else {
            ShowWindow(g_presets.hwnd, SW_SHOW);
            SetForegroundWindow(g_presets.hwnd);
        }
        InvalidateRect(g_presets.hwnd, nullptr, FALSE);
        return;
    }
    scan_profile_dir();
    g_presets.status.clear();
    g_presets.show_history = false;
    g_presets.history_scroll = 0;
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
    const bool embedded = presets_embedded_mode() && owner && IsWindowVisible(owner);
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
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
    HWND dlg = nullptr;
    if (embedded) {
        // Parent to the top-level main window even when opened from the
        // embedded Mixer: sibling children avoid the Mixer's 33 ms repaints
        // stomping on this window's pixels (visible flicker).
        HWND embed_parent = owner;
        if (GetWindowLongPtrA(owner, GWL_STYLE) & WS_CHILD) {
            if (HWND p = GetParent(owner))
                embed_parent = p;
        }
        RECT client;
        GetClientRect(embed_parent, &client);
        dlg = CreateWindowExA(0, "LightAPOPresets", "LightAPO - Presets",
                              WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, client.right,
                              client.bottom, embed_parent, nullptr, inst, nullptr);
    } else {
        dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "LightAPOPresets", "LightAPO - Presets",
                              style, x, y, w, h, owner, nullptr, inst, nullptr);
    }
    if (!dlg)
        return;
    g_presets.hwnd = dlg;
    g_presets.owner = owner;
    g_presets.embedded = embedded;
    if (embedded)
        presetwin_reload_history();
    if (!embedded) {
        if (*g_host->icon_big)
            SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)*g_host->icon_big);
        if (*g_host->icon_small)
            SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)*g_host->icon_small);
        g_host->title_bar(dlg);
    }
    if (embedded)
        SetWindowPos(dlg, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(dlg, SW_SHOW);
    if (embedded)
        SetFocus(dlg);
    else
        SetForegroundWindow(dlg);
    UpdateWindow(dlg);
}

HWND presets_window_hwnd()
{
    return g_presets.embedded ? g_presets.hwnd : nullptr;
}
