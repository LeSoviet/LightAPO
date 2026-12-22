#include "diagnostics.h"

#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <mmdeviceapi.h>

#include "audio_devices.h"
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

static std::string tail_of_file(const std::wstring& path, DWORD max_bytes, int max_lines, bool installer = false)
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
    return trim_log_tail(installer ? installer_lines(data) : data, start > 0, max_lines);
}

static bool is_lightapo(const std::wstring& clsid)
{
    return _wcsicmp(clsid.c_str(), kApoClsidW) == 0;
}

// Outputs that work now, and the ones among them that use LightAPO.
static void count_outputs(DiagnosticsSnapshot* s)
{
    const wchar_t* render = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render";
    const std::wstring chosen = default_output_guid();
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, render, 0, KEY_READ, &root) != ERROR_SUCCESS)
        return;
    wchar_t guid[128];
    for (DWORD i = 0, len = 128; RegEnumKeyExW(root, i, guid, &len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, len = 128) {
        DWORD state = 0, size = sizeof(state);
        RegGetValueW(root, guid, L"DeviceState", RRF_RT_REG_DWORD, nullptr, &state, &size);
        if ((state & 0xF) != DEVICE_STATE_ACTIVE)
            continue;
        const std::wstring fx = std::wstring(render) + L"\\" + guid + L"\\FxProperties";
        const bool ours = is_lightapo(reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kEfxValueName)) ||
                          is_lightapo(reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kSfxValueName));
        s->outputs++;
        s->outputs_with_effect += ours;
        s->effect_on_output = s->effect_on_output || (ours && _wcsicmp(guid, chosen.c_str()) == 0);
    }
    RegCloseKey(root);
}

void add_system_details(DiagnosticsSnapshot* s)
{
    const wchar_t* version = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring name = reg_read_value(HKEY_LOCAL_MACHINE, version, L"ProductName");
    const std::wstring build = reg_read_value(HKEY_LOCAL_MACHINE, version, L"CurrentBuild");
    const size_t ten = name.find(L"Windows 10"); // Windows 11 still says 10
    if (_wtoi(build.c_str()) >= 22000 && ten != std::wstring::npos)
        name.replace(ten, 10, L"Windows 11");
    DWORD update = 0, size = sizeof(update);
    RegGetValueW(HKEY_LOCAL_MACHINE, version, L"UBR", RRF_RT_REG_DWORD, nullptr, &update, &size);
    s->os = wide_to_utf8(name + L" " + reg_read_value(HKEY_LOCAL_MACHINE, version, L"DisplayVersion") + L", build " + build + L"." +
                         std::to_wstring(update));

    wchar_t language[LOCALE_NAME_MAX_LENGTH] = L"unknown";
    GetUserDefaultLocaleName(language, LOCALE_NAME_MAX_LENGTH);
    s->language = wide_to_utf8(language);

    const std::wstring dll = reg_read_value(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kApoClsidW + L"\\InprocServer32").c_str(), nullptr);
    HKEY apo = nullptr;
    s->effect_registered = !dll.empty() &&
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\") + kApoClsidW).c_str(), 0, KEY_READ, &apo) == ERROR_SUCCESS;
    if (apo)
        RegCloseKey(apo);
    s->effect_file = GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES;
    count_outputs(s);

    const std::wstring data = lighteq_data_dir();
    s->log_tail = tail_of_file(data + L"\\lightapo.log", 8192, 40);
    wchar_t windows[MAX_PATH] = {};
    const UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (length > 0 && length < MAX_PATH)
        s->install_tail = tail_of_file(std::wstring(windows) + L"\\Logs\\LightAPO-install.log", 65536, 20, true);
    if (s->install_tail.empty() || s->install_tail == "(not found)")
        s->install_tail = tail_of_file(data + L"\\install.log", 65536, 20, true);

    wchar_t profile[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        s->user_profile = wide_to_utf8(profile);
}
