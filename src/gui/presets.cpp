#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app.h"
#include "config_format.h"
#include "preset_utils.h"
#include "presets.h"

std::vector<std::string> g_profiles;
static std::vector<char> g_profile_user_flags;

bool profile_path_for(const std::string& name, wchar_t* out)
{
    std::wstring wname = utf8_to_wide(name);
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

static void history_dir_w(const std::string& profile, wchar_t* out, int cch)
{
    std::wstring wprofile = utf8_to_wide(profile);
    swprintf_s(out, cch, L"%s\\%s", lighteq_history_dir(), wprofile.c_str());
}

// Its earlier versions go with it.
bool rename_profile(const std::string& from, const std::string& to)
{
    wchar_t old_path[MAX_PATH], new_path[MAX_PATH];
    if (!profile_path_for(from, old_path) || !profile_path_for(to, new_path) ||
        !MoveFileExW(old_path, new_path, MOVEFILE_WRITE_THROUGH))
        return false;
    history_dir_w(from, old_path, MAX_PATH);
    history_dir_w(to, new_path, MAX_PATH);
    MoveFileW(old_path, new_path);
    return true;
}

void save_active_profile_name()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, lighteq_active_profile_path(), L"wb") == 0 && f) {
        fwrite(g_profile.c_str(), 1, g_profile.size(), f);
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
    return wide_to_utf8(ws);
}

void scan_profile_dir()
{
    CreateDirectoryW(lighteq_data_dir(), nullptr);
    CreateDirectoryW(lighteq_profiles_dir(), nullptr);
    if (!profile_exists("Default") &&
        !write_bundled_profile("Default"))
        save_profile_file("Default", default_lighteq_config());

    std::vector<std::string>& profiles = g_profiles;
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
                std::string n = wide_to_utf8(wname);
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

std::vector<PresetListRow> preset_rows()
{
    return build_preset_rows(g_profiles, g_profile_user_flags);
}

void init_profiles()
{
    scan_profile_dir();
    std::string active = read_active_profile_name();
    if (!active.empty() && profile_exists(active)) {
        g_profile = active;
    } else {
        g_profile = "Default";
    }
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

std::vector<PresetHistoryEntry> preset_history(const std::string& profile)
{
    std::vector<std::string> history;
    wchar_t dir[MAX_PATH];
    history_dir_w(profile, dir, MAX_PATH);
    wchar_t pattern[MAX_PATH];
    swprintf_s(pattern, MAX_PATH, L"%s\\*.txt", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return {};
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
        history.push_back(wide_to_utf8(full));
    }
    return build_preset_history(history);
}
