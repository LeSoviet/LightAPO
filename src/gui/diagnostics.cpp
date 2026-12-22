#include "diagnostics.h"

#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "config_format.h"

static const wchar_t* kApoClsidW = L"{71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}";
static const wchar_t* kEfxValueName = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},7";
static const wchar_t* kSfxValueName = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},5";

static std::string wide_to_utf8(const std::wstring& w)
{
    if (w.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring utf8_to_wide(const std::string& s)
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

static std::wstring reg_read_value(HKEY root, const wchar_t* subkey, const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return std::wstring();
    DWORD type = 0, size = 0;
    std::wstring value;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size >= sizeof(wchar_t)) {
        value.resize(size / sizeof(wchar_t));
        if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value[0], &size) != ERROR_SUCCESS)
            value.clear();
        else
            while (!value.empty() && value.back() == L'\0')
                value.pop_back();
    }
    RegCloseKey(key);
    return value;
}

bool copy_text_to_clipboard(HWND owner, const std::string& utf8)
{
    std::wstring text = utf8_to_wide(utf8);
    if (text.empty())
        return false;
    if (!OpenClipboard(owner))
        return false;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(mem);
            if (SetClipboardData(CF_UNICODETEXT, mem))
                ok = true;
        }
        if (!ok)
            GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

static std::string tail_of_file(const std::wstring& path, DWORD max_bytes, int max_lines)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return "(not found)";
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        return "(unreadable)";
    }
    long long start = size.QuadPart > (long long)max_bytes
                          ? size.QuadPart - (long long)max_bytes : 0;
    LARGE_INTEGER pos = {};
    pos.QuadPart = start;
    SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
    std::string data((size_t)(size.QuadPart - start), '\0');
    DWORD read = 0;
    if (!data.empty() && !ReadFile(h, &data[0], (DWORD)data.size(), &read, nullptr))
        read = 0;
    CloseHandle(h);
    data.resize(read);
    return trim_log_tail(std::move(data), start > 0, max_lines);
}

static std::string describe_audio_endpoints()
{
    const wchar_t* render =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, render, 0, KEY_READ, &root) != ERROR_SUCCESS)
        return "Endpoints: cannot open MMDevices Render key\n";
    std::vector<AudioEndpointSnapshot> endpoints;
    DWORD index = 0;
    for (;;) {
        wchar_t guid[128] = {};
        DWORD len = 128;
        if (RegEnumKeyExW(root, index++, guid, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        std::wstring base = std::wstring(render) + L"\\" + guid;
        std::wstring fx = base + L"\\FxProperties";
        std::wstring props = base + L"\\Properties";
        std::wstring name = reg_read_value(HKEY_LOCAL_MACHINE, props.c_str(),
                                           L"{b3f8fa53-0004-438e-9003-51a46e139bfc},6");
        if (name.empty())
            name = reg_read_value(HKEY_LOCAL_MACHINE, props.c_str(),
                                  L"{a45c254e-df1c-4efd-8020-67d146a850e0},2");
        std::wstring efx = reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kEfxValueName);
        std::wstring sfx = reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kSfxValueName);
        HKEY ep = nullptr;
        DWORD state = 0xFFFFFFFF, state_size = sizeof(state), state_type = 0;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base.c_str(), 0, KEY_READ, &ep) == ERROR_SUCCESS) {
            RegQueryValueExW(ep, L"DeviceState", nullptr, &state_type, (BYTE*)&state, &state_size);
            RegCloseKey(ep);
        }
        AudioEndpointSnapshot item;
        item.guid = wide_to_utf8(guid);
        item.state = (unsigned long)state;
        item.lightapo = _wcsicmp(efx.c_str(), kApoClsidW) == 0;
        item.name = wide_to_utf8(name);
        item.efx = wide_to_utf8(efx);
        item.sfx = wide_to_utf8(sfx);
        endpoints.push_back(std::move(item));
    }
    RegCloseKey(root);
    return format_audio_endpoints(endpoints);
}

std::string build_diagnostics_report(DiagnosticsSnapshot snapshot)
{
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    snapshot.exe_path = wide_to_utf8(exe);
    snapshot.data_dir = wide_to_utf8(lighteq_data_dir());

    std::wstring product = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName");
    std::wstring display = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion");
    std::wstring build = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuild");
    DWORD ubr = 0, ubr_size = sizeof(ubr), ubr_type = 0;
    HKEY cv = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_READ, &cv) == ERROR_SUCCESS) {
        RegQueryValueExW(cv, L"UBR", nullptr, &ubr_type, (BYTE*)&ubr, &ubr_size);
        RegCloseKey(cv);
    }
    std::wstring os_name = product;
    if (_wtoi(build.c_str()) >= 22000 && product.find(L"Windows 10") != std::wstring::npos)
        os_name = L"Windows 11";
    snapshot.os_name = wide_to_utf8(os_name);
    snapshot.os_display = wide_to_utf8(display);
    snapshot.os_build = wide_to_utf8(build);
    snapshot.os_ubr = (unsigned long)ubr;

    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"unknown";
    GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH);
    snapshot.locale = wide_to_utf8(locale);

    std::wstring reg_clsid = L"SOFTWARE\\Classes\\CLSID\\";
    reg_clsid += kApoClsidW;
    std::wstring inproc = reg_clsid + L"\\InprocServer32";
    std::wstring dll_path = reg_read_value(HKEY_LOCAL_MACHINE, inproc.c_str(), nullptr);
    snapshot.dll_path_present = !dll_path.empty();
    snapshot.dll_path = wide_to_utf8(dll_path);
    snapshot.dll_exists = !dll_path.empty() &&
                          GetFileAttributesW(dll_path.c_str()) != INVALID_FILE_ATTRIBUTES;
    HKEY apo_key = nullptr;
    std::wstring apo_path = L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\";
    apo_path += kApoClsidW;
    snapshot.apo_registered =
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, apo_path.c_str(), 0, KEY_READ, &apo_key) == ERROR_SUCCESS;
    if (apo_key)
        RegCloseKey(apo_key);
    snapshot.endpoints_text = describe_audio_endpoints();

    std::wstring data_dir = lighteq_data_dir();
    std::wstring log_path = data_dir + L"\\lightapo.log";
    snapshot.log_tail = tail_of_file(log_path, 8192, 40);
    wchar_t windows_dir[MAX_PATH] = {};
    const UINT windows_len = GetWindowsDirectoryW(windows_dir, MAX_PATH);
    if (windows_len > 0 && windows_len < MAX_PATH)
        snapshot.install_tail = tail_of_file(std::wstring(windows_dir) + L"\\Logs\\LightAPO-install.log",
                                             4096, 20);
    if (snapshot.install_tail.empty())
        snapshot.install_tail = tail_of_file(data_dir + L"\\install.log", 4096, 20);

    wchar_t profile_w[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile_w, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        snapshot.user_profile = wide_to_utf8(profile_w);

    return build_diagnostics_report_text(snapshot);
}
