#define _WIN32_WINNT 0x0A00
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <shellapi.h>
#include <objbase.h>
#include <sddl.h>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

#include "app_version.h"
#include "ui_text.h"

#define IDR_PAYLOAD_EXE 101
#define IDR_PAYLOAD_DLL 102
#define IDR_PAYLOAD_INSTALL 103
#define IDR_PAYLOAD_UNINSTALL 104
#define IDR_PAYLOAD_CONFIG 105
#define IDR_PAYLOAD_PROFILE_DEFAULT 106
#define IDR_PAYLOAD_PROFILE_BASS_CLARITY 107
#define IDR_PAYLOAD_PROFILE_CLASSICAL 108
#define IDR_PAYLOAD_PROFILE_DANCE 109
#define IDR_PAYLOAD_PROFILE_JAZZ 110
#define IDR_PAYLOAD_PROFILE_LATE_NIGHT 111
#define IDR_PAYLOAD_PROFILE_POP 112
#define IDR_PAYLOAD_PROFILE_ROCK 113
#define IDR_PAYLOAD_PROFILE_WARM_BASS 114

static const wchar_t* kUninstallKey = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\LightAPO";
static const wchar_t* kSettingsKey = L"SOFTWARE\\LightAPO";
static const wchar_t* kRenderRoot = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render";
static const wchar_t* kFriendlyNameValue = L"{a45c254e-df1c-4efd-8020-67d146a850e0},2";
static const wchar_t* kDeviceDescValue = L"{b3f8fa53-0004-438e-9003-51a46e139bfc},6";
static const UINT kMsgAutoRun = WM_APP + 1;

struct SetupOptions {
    bool quiet = false;
    bool uninstall = false;
    bool remove_data = false;
    bool elevated = false;
    bool auto_install = false;
    bool auto_uninstall = false;
    bool self_delete = false;
    bool no_desktop = false;
    bool no_startmenu = false;
    bool no_launch = false;
    bool extract_only = false;
    std::wstring extract_dir;
    DWORD wait_pid = 0;
    std::wstring target_mode = L"all";
    std::wstring target_guid;
};

static SetupOptions g_opt;
static bool g_quiet = false;

namespace {

struct AudioEndpoint {
    std::wstring guid;
    std::wstring name;
    std::wstring driver;
};

struct SetupTheme {
    bool dark = false;
    COLORREF bg = RGB(243, 243, 243);
    COLORREF card = RGB(251, 251, 251);
    COLORREF border = RGB(229, 229, 229);
    COLORREF text = RGB(26, 26, 26);
    COLORREF text2 = RGB(96, 96, 96);
    COLORREF accent = RGB(0, 95, 184);
    COLORREF on_accent = RGB(255, 255, 255);
    COLORREF control = RGB(255, 255, 255);
    COLORREF hover = RGB(246, 246, 246);
    COLORREF pressed = RGB(238, 238, 238);
    COLORREF track = RGB(180, 180, 180);
    COLORREF thumb = RGB(255, 255, 255);
    COLORREF good = RGB(5, 150, 105);
    COLORREF warn = RGB(180, 83, 9);
    COLORREF bad = RGB(185, 28, 28);
};

struct SetupFonts {
    HFONT title = nullptr;
    HFONT subtitle = nullptr;
    HFONT section = nullptr;
    HFONT body = nullptr;
    HFONT body_strong = nullptr;
    HFONT small_font = nullptr;
    HFONT small_strong = nullptr;
    HFONT button = nullptr;
    HFONT icons = nullptr;
    HFONT icons_small = nullptr;
};

enum class SetupPage {
    InstallOptions,
    Target,
    Busy,
    Done,
    UninstallConfirm,
    UninstallBusy,
    UninstallDone
};

enum HitId {
    HIT_NONE = 0,
    HIT_PRIMARY = 1,
    HIT_SECONDARY = 2,
    HIT_BACK = 3,
    HIT_OPT1 = 10,
    HIT_OPT2,
    HIT_OPT3,
    HIT_ALL = 20,
    HIT_SELECTED,
    HIT_DEVICE_BASE = 100
};

struct SetupState {
    bool uninstall = false;
    SetupPage page = SetupPage::InstallOptions;
    bool opt_desktop = true;
    bool opt_start_menu = true;
    bool opt_launch = true;
    bool opt_remove_data = false;
    bool installed_before = false;
    bool install_ok = false;
    bool launch_done = false;
    bool target_all = true;
    std::wstring target_guid;
    std::vector<AudioEndpoint> devices;
    int device_scroll = 0;
    int hover_id = HIT_NONE;
    bool status_error = false;
    std::wstring headline;
    std::wstring status;
    std::wstring install_dir;
    HWND hwnd = nullptr;
    SetupTheme theme;
    SetupFonts fonts;
    int dpi = 96;
    int cw = 0;
    int ch = 0;
    HICON icon = nullptr;
    RECT rc_audio_card{}, rc_status{};
    RECT rc_opt1{}, rc_opt2{}, rc_opt3{};
    RECT rc_all{}, rc_selected{}, rc_list{};
    RECT rc_primary{}, rc_secondary{}, rc_back{};
    int s(int v) const { return MulDiv(v, dpi, 96); }
};

static std::wstring system_base(const wchar_t* env_name, const wchar_t* fallback)
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(env_name, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::wstring(buf, n);
    wchar_t win[MAX_PATH];
    DWORD wn = GetWindowsDirectoryW(win, MAX_PATH);
    if (wn > 0 && wn < MAX_PATH) {
        std::wstring s(win, wn);
        size_t colon = s.find(L':');
        if (colon != std::wstring::npos)
            return s.substr(0, colon + 1) + fallback;
    }
    return fallback[0] == L'\\' ? std::wstring(fallback + 1) : std::wstring(fallback);
}

static std::wstring program_files_dir()
{
    return system_base(L"ProgramFiles", L"\\Program Files");
}

static std::wstring program_data_dir()
{
    return system_base(L"ProgramData", L"\\ProgramData");
}

static std::wstring install_dir()
{
    return program_files_dir() + L"\\LightAPO";
}

static std::wstring install_exe()
{
    return install_dir() + L"\\LightAPO.exe";
}

static std::wstring uninstall_exe()
{
    return install_dir() + L"\\Uninstall.exe";
}

static bool is_admin()
{
    BOOL admin = FALSE;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    PSID sid = nullptr;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &sid)) {
        CheckTokenMembership(nullptr, sid, &admin);
        FreeSid(sid);
    }
    return admin != FALSE;
}

static std::wstring module_path()
{
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::wstring(path, n);
}

static bool file_exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static bool ensure_dir(const std::wstring& dir)
{
    DWORD attr = GetFileAttributesW(dir.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES)
        return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos && pos > 2) {
        if (!ensure_dir(dir.substr(0, pos)))
            return false;
    }
    return CreateDirectoryW(dir.c_str(), nullptr) != 0 ||
           GetLastError() == ERROR_ALREADY_EXISTS;
}

static bool write_resource(UINT id, const std::wstring& path)
{
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    if (!res)
        return false;
    DWORD size = SizeofResource(nullptr, res);
    HGLOBAL handle = LoadResource(nullptr, res);
    if (!handle)
        return false;
    const void* data = LockResource(handle);
    if (!data && size)
        return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = size == 0 ||
              (WriteFile(file, data, size, &written, nullptr) && written == size);
    CloseHandle(file);
    return ok;
}

static bool extract_payload(const std::wstring& root)
{
    const wchar_t* dirs[] = {
        L"\\build", L"\\resources", L"\\resources\\profiles", L"\\scripts"
    };
    for (const wchar_t* d : dirs) {
        if (!ensure_dir(root + d))
            return false;
    }
    return write_resource(IDR_PAYLOAD_EXE, root + L"\\build\\LightAPO.exe") &&
           write_resource(IDR_PAYLOAD_DLL, root + L"\\build\\LightAPO.dll") &&
           write_resource(IDR_PAYLOAD_INSTALL, root + L"\\scripts\\install.ps1") &&
           write_resource(IDR_PAYLOAD_UNINSTALL, root + L"\\scripts\\uninstall.ps1") &&
           write_resource(IDR_PAYLOAD_CONFIG, root + L"\\resources\\default_config.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_DEFAULT,
                          root + L"\\resources\\profiles\\Default.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_BASS_CLARITY,
                          root + L"\\resources\\profiles\\Bass Clarity.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_CLASSICAL,
                          root + L"\\resources\\profiles\\Classical.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_DANCE,
                          root + L"\\resources\\profiles\\Dance.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_JAZZ,
                          root + L"\\resources\\profiles\\Jazz.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_LATE_NIGHT,
                          root + L"\\resources\\profiles\\Late Night.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_POP,
                          root + L"\\resources\\profiles\\Pop.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_ROCK,
                          root + L"\\resources\\profiles\\Rock.txt") &&
           write_resource(IDR_PAYLOAD_PROFILE_WARM_BASS,
                          root + L"\\resources\\profiles\\Warm Bass.txt");
}

static void remove_tree(const std::wstring& dir)
{
    WIN32_FIND_DATAW fd;
    std::wstring pattern = dir + L"\\*";
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L"..")) {
                std::wstring path = dir + L"\\" + fd.cFileName;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                        RemoveDirectoryW(path.c_str());
                    else
                        DeleteFileW(path.c_str());
                } else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    remove_tree(path);
                } else {
                    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
                    DeleteFileW(path.c_str());
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    SetFileAttributesW(dir.c_str(), FILE_ATTRIBUTE_DIRECTORY);
    RemoveDirectoryW(dir.c_str());
}

static bool create_secure_dir(const std::wstring& path, DWORD* err)
{
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)",
            SDDL_REVISION_1, &sd, nullptr)) {
        if (err)
            *err = GetLastError();
        return false;
    }
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    sa.bInheritHandle = FALSE;
    BOOL ok = CreateDirectoryW(path.c_str(), &sa);
    DWORD last = ok ? 0 : GetLastError();
    LocalFree(sd);
    if (err)
        *err = last;
    return ok != FALSE;
}

static bool create_secure_temp_dir(std::wstring& out)
{
    wchar_t temp[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    if (n == 0 || n >= MAX_PATH)
        return false;
    for (int attempt = 0; attempt < 8; attempt++) {
        GUID guid = {};
        if (CoCreateGuid(&guid) != S_OK)
            return false;
        wchar_t name[96];
        swprintf_s(name, 96,
                   L"LightAPO-%08lX%04X%04X-%02X%02X%02X%02X%02X%02X%02X%02X",
                   (unsigned long)guid.Data1, (unsigned)guid.Data2, (unsigned)guid.Data3,
                   (unsigned)guid.Data4[0], (unsigned)guid.Data4[1],
                   (unsigned)guid.Data4[2], (unsigned)guid.Data4[3],
                   (unsigned)guid.Data4[4], (unsigned)guid.Data4[5],
                   (unsigned)guid.Data4[6], (unsigned)guid.Data4[7]);
        if (name[0] == L'\0')
            return false;
        std::wstring path = std::wstring(temp) + name;
        DWORD err = 0;
        if (create_secure_dir(path, &err)) {
            out = path;
            return true;
        }
        if (err != ERROR_ALREADY_EXISTS)
            return false;
    }
    return false;
}

static std::wstring system32_path(const wchar_t* leaf)
{
    wchar_t dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return std::wstring();
    std::wstring path(dir, n);
    path += L"\\";
    path += leaf;
    return path;
}

static int run_script(const std::wstring& script, const std::wstring& script_args,
                      const std::wstring& workdir)
{
    std::wstring ps = system32_path(L"WindowsPowerShell\\v1.0\\powershell.exe");
    if (ps.empty() || GetFileAttributesW(ps.c_str()) == INVALID_FILE_ATTRIBUTES)
        return -1;
    std::wstring cmd = L"\"" + ps + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" +
                       script + L"\"" + script_args;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(ps.c_str(), &cmd[0], nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, workdir.c_str(), &si, &pi)) {
        return -1;
    }
    MSG msg;
    for (;;) {
        DWORD wr = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (wr == WAIT_OBJECT_0 || wr == WAIT_FAILED)
            break;
    }
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)code;
}

static void set_reg_sz(HKEY root, const wchar_t* subkey, const wchar_t* name,
                       const std::wstring& value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static void set_reg_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
}

static void register_uninstall()
{
    std::wstring uninstall = L"\"" + uninstall_exe() + L"\" --uninstall";
    std::wstring icon = install_exe() + L",0";
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayName", L"LightAPO");
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayVersion", LIGHTAPO_VERSION_WIDE);
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"Publisher", L"LightAPO contributors");
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"InstallLocation", install_dir());
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayIcon", icon);
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"UninstallString", uninstall);
    set_reg_sz(HKEY_LOCAL_MACHINE, kUninstallKey, L"QuietUninstallString", uninstall + L" --quiet");
    set_reg_dword(HKEY_LOCAL_MACHINE, kUninstallKey, L"NoModify", 1);
    set_reg_dword(HKEY_LOCAL_MACHINE, kUninstallKey, L"NoRepair", 1);
}

static void close_running_app()
{
    const WPARAM quit_command = 2002; // TRAY_ID_QUIT
    HWND hwnd = FindWindowW(L"LightAPOWindow", nullptr);
    DWORD pid = 0;
    if (!hwnd || !GetWindowThreadProcessId(hwnd, &pid))
        return;
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process)
        return;
    PostMessageW(hwnd, WM_COMMAND, quit_command, 0);
    WaitForSingleObject(process, 5000);
    CloseHandle(process);
}

static bool elevate_and_relaunch(const std::wstring& params)
{
    std::wstring self = module_path();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = params.empty() ? nullptr : params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei))
        return false;
    if (sei.hProcess)
        CloseHandle(sei.hProcess);
    return true;
}

static bool launch_installed_app()
{
    std::wstring exe = install_exe();
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
        return false;
    std::wstring cmd = L"\"" + exe + L"\"";
    std::wstring dir = install_dir();
    bool launched = false;

    // Setup is the foreground window when Finish is clicked; let the launched
    // app take the foreground while Setup closes.
    AllowSetForegroundWindow(ASFW_ANY);

    HWND shell = GetShellWindow();
    DWORD shell_pid = 0;
    if (shell)
        GetWindowThreadProcessId(shell, &shell_pid);
    if (shell_pid) {
        HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, shell_pid);
        HANDLE token = nullptr;
        HANDLE primary = nullptr;
        if (proc && OpenProcessToken(proc, TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY, &token) &&
            DuplicateTokenEx(token, TOKEN_ALL_ACCESS, nullptr, SecurityImpersonation,
                             TokenPrimary, &primary)) {
            STARTUPINFOW si = {};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_SHOWNORMAL;
            PROCESS_INFORMATION pi = {};
            if (CreateProcessWithTokenW(primary, 0, exe.c_str(), &cmd[0], 0, nullptr,
                                        dir.c_str(), &si, &pi)) {
                if (pi.dwProcessId)
                    AllowSetForegroundWindow(pi.dwProcessId);
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                launched = true;
            }
        }
        if (primary)
            CloseHandle(primary);
        if (token)
            CloseHandle(token);
        if (proc)
            CloseHandle(proc);
    }
    if (launched)
        return true;

    // Run through the shell executable so the app starts unelevated as the signed-in user.
    std::wstring params = L"\"" + exe + L"\"";
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = L"explorer.exe";
    sei.lpParameters = params.c_str();
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei))
        return false;
    if (sei.hProcess)
        CloseHandle(sei.hProcess);
    return true;
}

static void schedule_self_delete(const std::wstring& self)
{
    std::wstring self_dir = self;
    size_t slash = self_dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos)
        self_dir.resize(slash);
    std::wstring cmd_exe = system32_path(L"cmd.exe");
    std::wstring del = L"\"" + cmd_exe +
                       L"\" /c ping -n 2 127.0.0.1 >nul & del /f /q \"" + self +
                       L"\" & rmdir \"" + self_dir + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!cmd_exe.empty() &&
        CreateProcessW(cmd_exe.c_str(), &del[0], nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

// ------------------------------------------------------------------ audio detection ----

static std::wstring reg_query_string(HKEY key, const wchar_t* name)
{
    DWORD type = 0, bytes = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t))
        return L"";
    std::wstring value(bytes / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value[0], &bytes) != ERROR_SUCCESS)
        return L"";
    while (!value.empty() && value.back() == L'\0')
        value.pop_back();
    return value;
}

static std::vector<AudioEndpoint> detect_active_render_devices()
{
    std::vector<AudioEndpoint> out;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRenderRoot, 0,
                      KEY_READ | KEY_WOW64_64KEY, &root) != ERROR_SUCCESS)
        return out;
    for (DWORD index = 0;; index++) {
        wchar_t guid[128] = L"";
        DWORD len = 128;
        if (RegEnumKeyExW(root, index, guid, &len, nullptr, nullptr, nullptr, nullptr) !=
            ERROR_SUCCESS)
            break;
        std::wstring ep_path = std::wstring(kRenderRoot) + L"\\" + guid;
        HKEY ep = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, ep_path.c_str(), 0,
                          KEY_READ | KEY_WOW64_64KEY, &ep) != ERROR_SUCCESS)
            continue;
        DWORD state = 0, state_size = sizeof(state), state_type = 0;
        bool active = RegQueryValueExW(ep, L"DeviceState", nullptr, &state_type,
                                       (BYTE*)&state, &state_size) == ERROR_SUCCESS &&
                      state_type == REG_DWORD && state == 1;
        RegCloseKey(ep);
        if (!active)
            continue;
        HKEY props = nullptr;
        std::wstring props_path = ep_path + L"\\Properties";
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, props_path.c_str(), 0,
                          KEY_READ | KEY_WOW64_64KEY, &props) != ERROR_SUCCESS)
            continue;
        AudioEndpoint dev;
        dev.guid = guid;
        dev.name = reg_query_string(props, kFriendlyNameValue);
        dev.driver = reg_query_string(props, kDeviceDescValue);
        RegCloseKey(props);
        if (dev.name.empty())
            dev.name = L"Playback device";
        if (dev.driver.empty())
            dev.driver = L"Audio driver";
        out.push_back(dev);
    }
    RegCloseKey(root);
    return out;
}

static void load_saved_target(std::wstring& mode, std::wstring& guid)
{
    mode.clear();
    guid.clear();
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kSettingsKey, 0,
                      KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
        return;
    mode = reg_query_string(key, L"InjectionTarget");
    guid = reg_query_string(key, L"InjectionTargetGuid");
    RegCloseKey(key);
}

// ------------------------------------------------------------------ theme / text ----

static bool dwm_set(HWND hwnd, DWORD attribute, DWORD value)
{
    using SetAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static SetAttributeFn fn = []() -> SetAttributeFn {
        HMODULE module = LoadLibraryW(L"dwmapi.dll");
        if (!module)
            return nullptr;
        return reinterpret_cast<SetAttributeFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "DwmSetWindowAttribute")));
    }();
    return fn && fn(hwnd, attribute, &value, sizeof(value)) == 0;
}

static COLORREF blend_color(COLORREF a, COLORREF b, double t)
{
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    auto mix = [t](int x, int y) {
        return (int)(x * (1.0 - t) + y * t + 0.5);
    };
    return RGB(mix(GetRValue(a), GetRValue(b)),
               mix(GetGValue(a), GetGValue(b)),
               mix(GetBValue(a), GetBValue(b)));
}

static double color_luminance(COLORREF c)
{
    return (0.299 * GetRValue(c) + 0.587 * GetGValue(c) + 0.114 * GetBValue(c)) / 255.0;
}

static SetupTheme load_setup_theme()
{
    SetupTheme theme;
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    theme.dark = light == 0;
    if (theme.dark) {
        theme.bg = RGB(32, 32, 32);
        theme.card = RGB(43, 43, 43);
        theme.border = RGB(58, 58, 58);
        theme.text = RGB(255, 255, 255);
        theme.text2 = RGB(196, 196, 196);
        theme.accent = RGB(96, 205, 255);
        theme.on_accent = RGB(0, 0, 0);
        theme.control = RGB(55, 55, 55);
        theme.hover = RGB(64, 64, 64);
        theme.pressed = RGB(50, 50, 50);
        theme.track = RGB(110, 110, 110);
        theme.thumb = RGB(69, 69, 69);
        theme.good = RGB(52, 211, 153);
        theme.warn = RGB(251, 191, 36);
        theme.bad = RGB(248, 113, 113);
    } else {
        theme.bg = RGB(243, 243, 243);
        theme.card = RGB(251, 251, 251);
        theme.border = RGB(229, 229, 229);
        theme.text = RGB(26, 26, 26);
        theme.text2 = RGB(96, 96, 96);
        theme.accent = RGB(0, 95, 184);
        theme.on_accent = RGB(255, 255, 255);
        theme.control = RGB(255, 255, 255);
        theme.hover = RGB(246, 246, 246);
        theme.pressed = RGB(238, 238, 238);
        theme.track = RGB(180, 180, 180);
        theme.thumb = RGB(255, 255, 255);
        theme.good = RGB(5, 150, 105);
        theme.warn = RGB(180, 83, 9);
        theme.bad = RGB(185, 28, 28);
    }
    BYTE palette[32];
    DWORD bytes = sizeof(palette);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                     L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &bytes) ==
            ERROR_SUCCESS && bytes == sizeof(palette)) {
        const BYTE* c = palette + (theme.dark ? 1 : 3) * 4;
        theme.accent = RGB(c[0], c[1], c[2]);
    }
    theme.on_accent = color_luminance(theme.accent) > 0.55 ? RGB(16, 16, 16)
                                                           : RGB(255, 255, 255);
    return theme;
}

static void apply_window_theme(HWND hwnd, const SetupTheme& theme)
{
    const DWORD dark = theme.dark ? 1u : 0u;
    dwm_set(hwnd, 20, dark);
    dwm_set(hwnd, 33, 2);
    dwm_set(hwnd, 34, (DWORD)theme.border);
    dwm_set(hwnd, 35, (DWORD)theme.bg);
    dwm_set(hwnd, 36, (DWORD)theme.text);
}

static HFONT make_setup_font(int logical_px, int weight, const wchar_t* face,
                             const wchar_t* fallback, int dpi)
{
    const int px = MulDiv(logical_px, dpi, 96);
    HFONT font = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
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
        font = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, fallback);
    }
    return font;
}

static SetupFonts make_setup_fonts(int dpi)
{
    SetupFonts f;
    const wchar_t* display = L"Segoe UI Variable Display";
    const wchar_t* body = L"Segoe UI Variable Text";
    f.title = make_setup_font(15, FW_SEMIBOLD, display, L"Segoe UI", dpi);
    f.subtitle = make_setup_font(12, FW_NORMAL, body, L"Segoe UI", dpi);
    f.section = make_setup_font(11, FW_SEMIBOLD, body, L"Segoe UI", dpi);
    f.body = make_setup_font(13, FW_NORMAL, body, L"Segoe UI", dpi);
    f.body_strong = make_setup_font(13, FW_SEMIBOLD, body, L"Segoe UI", dpi);
    f.small_font = make_setup_font(11, FW_NORMAL, body, L"Segoe UI", dpi);
    f.small_strong = make_setup_font(11, FW_SEMIBOLD, body, L"Segoe UI", dpi);
    f.button = make_setup_font(12, FW_SEMIBOLD, body, L"Segoe UI", dpi);
    f.icons = make_setup_font(14, FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets", dpi);
    f.icons_small = make_setup_font(10, FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets", dpi);
    return f;
}

static void destroy_setup_fonts(SetupFonts& f)
{
    HFONT* fonts[] = {
        &f.title, &f.subtitle, &f.section, &f.body, &f.body_strong,
        &f.small_font, &f.small_strong, &f.button, &f.icons, &f.icons_small
    };
    for (HFONT* font : fonts) {
        if (*font)
            DeleteObject(*font);
        *font = nullptr;
    }
}

static void setup_text(HDC dc, const std::wstring& text, RECT r, UINT flags, HFONT font,
                       COLORREF color)
{
    if (text.empty() || !font)
        return;
    const UINT final_flags = flags | DT_NOPREFIX | DT_NOCLIP;
    if (ui_text_draw(dc, text, r, final_flags, font, color))
        return;
    HFONT old = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, final_flags);
    SelectObject(dc, old);
}

static int setup_text_width(HDC dc, const std::wstring& text, HFONT font)
{
    if (text.empty() || !font)
        return 0;
    HFONT old = (HFONT)SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &size);
    SelectObject(dc, old);
    return size.cx;
}

static Gdiplus::Color gp_color(COLORREF c)
{
    return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void gp_rounded_path(Gdiplus::GraphicsPath& path, float x, float y, float w,
                            float h, float radius)
{
    float d = radius * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

static void gp_round_fill(HDC dc, int l, int t, int r, int b, int radius, COLORREF fill,
                          const COLORREF* border)
{
    if (r <= l || b <= t)
        return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::GraphicsPath path;
    gp_rounded_path(path, (float)l, (float)t, (float)(r - l), (float)(b - t), (float)radius);
    Gdiplus::SolidBrush brush(gp_color(fill));
    g.FillPath(&brush, &path);
    if (border) {
        Gdiplus::GraphicsPath edge;
        gp_rounded_path(edge, l + 0.5f, t + 0.5f, (float)(r - l) - 1.0f,
                        (float)(b - t) - 1.0f, (float)radius);
        Gdiplus::Pen pen(gp_color(*border), 1.0f);
        g.DrawPath(&pen, &edge);
    }
}

static void gp_circle_fill(HDC dc, int cx, int cy, int radius, COLORREF fill,
                           const COLORREF* border)
{
    if (radius <= 0)
        return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::SolidBrush brush(gp_color(fill));
    g.FillEllipse(&brush, (float)(cx - radius), (float)(cy - radius),
                  (float)(radius * 2), (float)(radius * 2));
    if (border) {
        Gdiplus::Pen pen(gp_color(*border), 1.0f);
        g.DrawEllipse(&pen, (float)(cx - radius) + 0.5f, (float)(cy - radius) + 0.5f,
                      (float)(radius * 2) - 1.0f, (float)(radius * 2) - 1.0f);
    }
}

static void gp_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF color)
{
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::Pen pen(gp_color(color), 1.0f);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

// ------------------------------------------------------------------ layout ----

static void layout_setup(SetupState& st)
{
    const int pad = st.s(24);
    const int left = pad;
    const int right = st.cw - pad;
    const int by = st.s(340);
    const int bh = st.s(32);
    const int bw = st.s(116);
    st.rc_primary = RECT{ right - bw, by, right, by + bh };
    st.rc_secondary = RECT{ st.rc_primary.left - st.s(8) - st.s(96), by,
                            st.rc_primary.left - st.s(8), by + bh };
    st.rc_back = RECT{ left, by, left + st.s(96), by + bh };
    st.rc_audio_card = RECT{ left, st.s(116), right, st.s(178) };
    st.rc_status = RECT{ left, st.s(320), right, st.s(338) };
    st.rc_opt1 = RECT{ left, st.s(242), right, st.s(264) };
    st.rc_opt2 = RECT{ left, st.s(268), right, st.s(290) };
    st.rc_opt3 = RECT{ left, st.s(294), right, st.s(316) };
    st.rc_all = RECT{ left, st.s(138), right, st.s(184) };
    st.rc_selected = RECT{ left, st.s(184), right, st.s(230) };
    st.rc_list = RECT{ left, st.s(258), right, st.s(332) };
    if (st.page == SetupPage::UninstallConfirm) {
        st.rc_opt1 = RECT{ left, st.s(170), right, st.s(192) };
    }
}

static bool rect_in(RECT r, POINT pt)
{
    return pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom;
}

static int device_row_height(SetupState& st)
{
    return st.s(24);
}

static int device_visible_rows(SetupState& st)
{
    const int inner = st.rc_list.bottom - st.rc_list.top - st.s(4);
    const int row_h = device_row_height(st);
    if (row_h <= 0)
        return 1;
    int rows = inner / row_h;
    return rows < 1 ? 1 : rows;
}

static int hit_test(SetupState& st, POINT pt)
{
    layout_setup(st);
    if (st.page == SetupPage::Done || st.page == SetupPage::UninstallDone) {
        if (rect_in(st.rc_primary, pt))
            return HIT_PRIMARY;
        return HIT_NONE;
    }
    if (st.page == SetupPage::Busy || st.page == SetupPage::UninstallBusy)
        return HIT_NONE;
    if (rect_in(st.rc_primary, pt))
        return HIT_PRIMARY;
    if (rect_in(st.rc_secondary, pt))
        return HIT_SECONDARY;
    if (st.page == SetupPage::Target && rect_in(st.rc_back, pt))
        return HIT_BACK;
    if (st.page == SetupPage::InstallOptions) {
        if (rect_in(st.rc_opt1, pt)) return HIT_OPT1;
        if (rect_in(st.rc_opt2, pt)) return HIT_OPT2;
        if (rect_in(st.rc_opt3, pt)) return HIT_OPT3;
    } else if (st.page == SetupPage::UninstallConfirm) {
        if (rect_in(st.rc_opt1, pt)) return HIT_OPT1;
    } else if (st.page == SetupPage::Target) {
        if (rect_in(st.rc_all, pt)) return HIT_ALL;
        if (rect_in(st.rc_selected, pt) && !st.devices.empty()) return HIT_SELECTED;
        if (rect_in(st.rc_list, pt)) {
            const int x0 = st.rc_list.left + st.s(6);
            const int x1 = st.rc_list.right - st.s(10);
            const int top = st.rc_list.top + st.s(2);
            const int row_h = device_row_height(st);
            if (pt.x >= x0 && pt.x < x1) {
                for (size_t i = 0; i < st.devices.size(); i++) {
                    RECT r{ x0, top + (int)i * row_h - st.device_scroll * row_h,
                            x1, top + ((int)i + 1) * row_h - st.device_scroll * row_h };
                    if (rect_in(r, pt))
                        return HIT_DEVICE_BASE + (int)i;
                }
            }
        }
    }
    return HIT_NONE;
}

// ------------------------------------------------------------------ painting ----

static void paint_button(HDC dc, SetupState& st, RECT r, const std::wstring& label,
                          bool primary, bool danger, bool hover, bool enabled)
{
    COLORREF fill, edge, fg;
    if (!enabled) {
        fill = st.theme.control;
        edge = st.theme.border;
        fg = blend_color(st.theme.bg, st.theme.text2, 0.45);
    } else if (primary) {
        fill = hover ? blend_color(st.theme.accent, st.theme.on_accent, 0.14) : st.theme.accent;
        edge = fill;
        fg = st.theme.on_accent;
    } else if (danger) {
        fill = hover ? blend_color(st.theme.bad, st.theme.text, 0.12) : st.theme.bad;
        edge = fill;
        fg = st.theme.dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    } else {
        fill = hover ? st.theme.hover : st.theme.control;
        edge = st.theme.border;
        fg = st.theme.text;
    }
    gp_round_fill(dc, r.left, r.top, r.right, r.bottom, st.s(6), fill, &edge);
    setup_text(dc, label, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
               st.fonts.button, fg);
}

static void paint_checkbox(HDC dc, SetupState& st, RECT r, const std::wstring& label, bool checked)
{
    const int size = st.s(18);
    RECT box{ r.left, r.top + (r.bottom - r.top - size) / 2, r.left + size,
              r.top + (r.bottom - r.top - size) / 2 + size };
    const COLORREF edge = checked ? st.theme.accent
                                  : blend_color(st.theme.bg, st.theme.text2, 0.65);
    gp_round_fill(dc, box.left, box.top, box.right, box.bottom, st.s(4),
                  checked ? st.theme.accent : st.theme.bg, &edge);
    if (checked) {
        setup_text(dc, L"\uE73E", box, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                   st.fonts.icons_small, st.theme.on_accent);
    }
    setup_text(dc, label, RECT{ box.right + st.s(10), r.top, r.right, r.bottom },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body,
               st.theme.text);
}

static void paint_radio(HDC dc, SetupState& st, int cx, int cy, bool selected, bool disabled)
{
    const int radius = st.s(8);
    const COLORREF border = disabled ? st.theme.border
                           : selected ? st.theme.accent : blend_color(st.theme.bg, st.theme.text2, 0.65);
    gp_circle_fill(dc, cx, cy, radius, st.theme.bg, &border);
    if (selected)
        gp_circle_fill(dc, cx, cy, st.s(4), disabled ? st.theme.text2 : st.theme.accent, nullptr);
}

static void paint_header(HDC dc, SetupState& st)
{
    const int pad = st.s(24);
    if (st.icon) {
        DrawIconEx(dc, pad, pad, st.icon, st.s(44), st.s(44), 0, nullptr, DI_NORMAL);
        GdiFlush();
    }
    const int tx = pad + st.s(58);
    setup_text(dc, st.uninstall ? L"Uninstall LightAPO" : L"LightAPO Setup",
               RECT{ tx, pad - st.s(2), st.cw - pad, pad + st.s(24) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.title, st.theme.text);
    const std::wstring subtitle = st.uninstall
        ? (L"LightAPO " LIGHTAPO_VERSION_WIDE)
        : (L"Version " LIGHTAPO_VERSION_WIDE L" \u00B7 Created by Daniel Khadour");
    setup_text(dc, subtitle, RECT{ tx, pad + st.s(22), st.cw - pad, pad + st.s(42) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.subtitle,
               st.theme.text2);
}

static void paint_audio_card(HDC dc, SetupState& st)
{
    const RECT card = st.rc_audio_card;
    gp_round_fill(dc, card.left, card.top, card.right, card.bottom, st.s(8),
                  st.theme.card, &st.theme.border);
    const int px = card.left + st.s(12);
    const int right = card.right - st.s(12);
    const int top = card.top + st.s(8);
    setup_text(dc, L"AUDIO OUTPUT", RECT{ px, top, right, top + st.s(16) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.section, st.theme.text2);

    const bool ok = !st.devices.empty();
    const COLORREF sc = ok ? st.theme.good : st.theme.warn;
    const wchar_t* glyph = ok ? L"\uE73E" : L"\uE7BA";
    const std::wstring label = ok ? L"OK" : L"No output";

    // Status sits at the right end of the metadata row (driver line, or the hint
    // line when no output is active), keeping the title row clean.
    const int meta_top = top + st.s(36);
    const int meta_bottom = top + st.s(50);
    const int glyph_w = st.s(16);
    const int status_gap = st.s(4);
    const int label_w = setup_text_width(dc, label, st.fonts.small_strong);
    const int status_left = right - label_w - status_gap - glyph_w;
    setup_text(dc, glyph, RECT{ status_left, meta_top, status_left + glyph_w, meta_bottom },
               DT_CENTER | DT_VCENTER | DT_SINGLELINE, st.fonts.icons_small, sc);
    setup_text(dc, label, RECT{ status_left + glyph_w + status_gap, meta_top,
                                right + st.s(4), meta_bottom },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.small_strong, sc);
    const int meta_right = status_left - st.s(8);

    if (ok) {
        std::wstring name = st.devices[0].name;
        if (st.devices.size() > 1) {
            wchar_t extra[32];
            swprintf_s(extra, 32, L"  +%u", (unsigned)(st.devices.size() - 1));
            name += extra;
        }
        std::wstring detail = st.devices[0].driver + L"  \u00B7  " +
                              std::to_wstring(st.devices.size()) +
                              (st.devices.size() == 1 ? L" active playback device"
                                                      : L" active playback devices");
        setup_text(dc, name, RECT{ px, top + st.s(20), right, top + st.s(36) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body,
                   st.theme.text);
        setup_text(dc, detail, RECT{ px, meta_top, meta_right, meta_bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
                   st.theme.text2);
    } else {
        setup_text(dc, L"No active playback device found",
                   RECT{ px, top + st.s(20), right, top + st.s(36) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body,
                   st.theme.text);
        setup_text(dc, L"Enable an output in Windows Sound settings to confirm audio.",
                   RECT{ px, meta_top, meta_right, meta_bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
                   st.theme.text2);
    }
}

static void paint_status(HDC dc, SetupState& st, RECT r)
{
    if (st.status.empty())
        return;
    setup_text(dc, st.status, r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
               st.fonts.small_strong, st.status_error ? st.theme.bad : st.theme.accent);
}

static void paint_install_options(HDC dc, SetupState& st)
{
    const int pad = st.s(24);
    const int left = pad;
    const int right = st.cw - pad;
    setup_text(dc, L"Installs LightAPO for all users. Windows will ask for administrator rights.",
               RECT{ left, st.s(92), right, st.s(110) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
               st.theme.text2);
    paint_audio_card(dc, st);

    setup_text(dc, L"INSTALL LOCATION", RECT{ left, st.s(188), right, st.s(202) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.section, st.theme.text2);
    gp_round_fill(dc, left, st.s(204), right, st.s(234), st.s(6), st.theme.card,
                  &st.theme.border);
    setup_text(dc, st.install_dir, RECT{ left + st.s(10), st.s(204), right - st.s(10), st.s(234) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS, st.fonts.small_font,
               st.theme.text);

    paint_checkbox(dc, st, st.rc_opt1, L"Create a Desktop shortcut", st.opt_desktop);
    paint_checkbox(dc, st, st.rc_opt2, L"Create a Start Menu shortcut", st.opt_start_menu);
    paint_checkbox(dc, st, st.rc_opt3, L"Launch LightAPO after installing", st.opt_launch);
    paint_status(dc, st, st.rc_status);

    paint_button(dc, st, st.rc_secondary, L"Cancel", false, false,
                 st.hover_id == HIT_SECONDARY, true);
    paint_button(dc, st, st.rc_primary, L"Install", true, false,
                 st.hover_id == HIT_PRIMARY, true);
}

static void paint_target(HDC dc, SetupState& st)
{
    const int pad = st.s(24);
    const int left = pad;
    const int right = st.cw - pad;
    setup_text(dc,
               L"Choose where LightAPO applies the equalizer. You can change this later by running Setup again.",
               RECT{ left, st.s(90), right, st.s(108) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
               st.theme.text2);
    setup_text(dc, L"INJECTION TARGET", RECT{ left, st.s(112), right, st.s(126) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.section, st.theme.text2);

    gp_round_fill(dc, left, st.s(130), right, st.s(226), st.s(8), st.theme.card,
                  &st.theme.border);
    const bool have_devices = !st.devices.empty();
    auto option_row = [&](RECT r, int hit, bool selected, bool disabled, const wchar_t* title,
                          const wchar_t* hint) {
        if (!disabled && (selected || st.hover_id == hit)) {
            const COLORREF fill = selected
                ? blend_color(st.theme.card, st.theme.accent, st.theme.dark ? 0.26 : 0.14)
                : blend_color(st.theme.card, st.theme.text, st.theme.dark ? 0.07 : 0.05);
            gp_round_fill(dc, r.left + st.s(2), r.top + st.s(2), r.right - st.s(2),
                          r.bottom - st.s(2), st.s(6), fill, nullptr);
        }
        const int cx = r.left + st.s(20);
        const int cy = (r.top + r.bottom) / 2;
        paint_radio(dc, st, cx, cy, selected, disabled);
        const int tx = cx + st.s(16);
        setup_text(dc, title, RECT{ tx, r.top + st.s(7), r.right - st.s(12), r.top + st.s(25) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body_strong,
                   disabled ? blend_color(st.theme.bg, st.theme.text2, 0.45) : st.theme.text);
        setup_text(dc, hint, RECT{ tx, r.top + st.s(24), r.right - st.s(12), r.top + st.s(39) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
                   disabled ? blend_color(st.theme.bg, st.theme.text2, 0.45) : st.theme.text2);
    };
    option_row(st.rc_all, HIT_ALL, st.target_all, false,
               L"All playback devices",
               L"Apply to every active playback device");
    option_row(st.rc_selected, HIT_SELECTED, !st.target_all, !have_devices,
               L"Selected output device",
               L"Only the chosen playback device below");

    setup_text(dc, L"ACTIVE PLAYBACK DEVICES", RECT{ left, st.s(234), right, st.s(248) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE, st.fonts.section, st.theme.text2);

    const RECT list = st.rc_list;
    gp_round_fill(dc, list.left, list.top, list.right, list.bottom, st.s(8), st.theme.card,
                  &st.theme.border);
    if (!have_devices) {
        setup_text(dc, L"No active playback device found",
                   RECT{ list.left + st.s(12), list.top + st.s(12), list.right - st.s(12),
                         list.top + st.s(32) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body_strong,
                   st.theme.text);
        setup_text(dc, L"All playback devices will be configured when one is available.",
                   RECT{ list.left + st.s(12), list.top + st.s(34), list.right - st.s(12),
                         list.top + st.s(52) },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
                   st.theme.text2);
    } else {
        const int x0 = list.left + st.s(6);
        const int x1 = list.right - st.s(10);
        const int top = list.top + st.s(2);
        const int row_h = device_row_height(st);
        const int visible = device_visible_rows(st);
        const int max_scroll = (int)st.devices.size() > visible
                                   ? (int)st.devices.size() - visible : 0;
        if (st.device_scroll > max_scroll)
            st.device_scroll = max_scroll;
        if (st.device_scroll < 0)
            st.device_scroll = 0;
        for (int row = 0; row < visible; row++) {
            const int idx = st.device_scroll + row;
            if (idx >= (int)st.devices.size())
                break;
            RECT r{ x0, top + row * row_h, x1, top + (row + 1) * row_h };
            const bool selected = !st.target_all &&
                _wcsicmp(st.devices[idx].guid.c_str(), st.target_guid.c_str()) == 0;
            const bool hover = st.hover_id == HIT_DEVICE_BASE + idx;
            if (selected || hover) {
                const COLORREF fill = selected
                    ? blend_color(st.theme.card, st.theme.accent, st.theme.dark ? 0.26 : 0.14)
                    : blend_color(st.theme.card, st.theme.text, st.theme.dark ? 0.07 : 0.05);
                gp_round_fill(dc, r.left, r.top + st.s(1), r.right, r.bottom - st.s(1),
                              st.s(5), fill, nullptr);
            }
            const int cx = r.left + st.s(12);
            const int cy = (r.top + r.bottom) / 2;
            paint_radio(dc, st, cx, cy, selected, false);
            std::wstring label = st.devices[idx].name;
            if (!st.devices[idx].driver.empty())
                label += L"  \u00B7  " + st.devices[idx].driver;
            setup_text(dc, label, RECT{ cx + st.s(14), r.top, r.right - st.s(6), r.bottom },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body,
                       st.theme.text);
        }
        if (max_scroll > 0) {
            const int track_x = list.right - st.s(7);
            gp_round_fill(dc, track_x, list.top + st.s(4), track_x + st.s(4),
                          list.bottom - st.s(4), st.s(2),
                          blend_color(st.theme.card, st.theme.border, 0.6), nullptr);
            const int track_h = list.bottom - list.top - st.s(8);
            int thumb_h = track_h * visible / (int)st.devices.size();
            if (thumb_h < st.s(18))
                thumb_h = st.s(18);
            const int travel = track_h - thumb_h;
            const int ty = list.top + st.s(4) +
                (max_scroll > 0 ? travel * st.device_scroll / max_scroll : 0);
            gp_round_fill(dc, track_x, ty, track_x + st.s(4), ty + thumb_h, st.s(2),
                          blend_color(st.theme.text2, st.theme.card, 0.25), nullptr);
        }
    }

    paint_button(dc, st, st.rc_back, L"Back", false, false,
                 st.hover_id == HIT_BACK, true);
    paint_button(dc, st, st.rc_secondary, L"Cancel", false, false,
                 st.hover_id == HIT_SECONDARY, true);
    paint_button(dc, st, st.rc_primary, L"Install", true, false,
                 st.hover_id == HIT_PRIMARY, true);
    RECT status_r{ st.rc_back.right + st.s(12), st.rc_back.top, st.rc_secondary.left - st.s(8),
                   st.rc_back.bottom };
    paint_status(dc, st, status_r);
}

static void paint_info_page(HDC dc, SetupState& st)
{
    const int pad = st.s(24);
    const int left = pad;
    const int right = st.cw - pad;
    setup_text(dc, st.headline, RECT{ left, st.s(92), right, st.s(118) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.body_strong,
               st.theme.text);
    if (!st.status.empty()) {
        setup_text(dc, st.status, RECT{ left, st.s(124), right, st.s(210) },
                   DT_LEFT | DT_WORDBREAK, st.fonts.body,
                   st.status_error ? st.theme.bad : st.theme.text2);
    }
    if (st.page == SetupPage::Done || st.page == SetupPage::UninstallDone) {
        const std::wstring label = (st.page == SetupPage::Done) ? L"Finish" : L"Close";
        paint_button(dc, st, st.rc_primary, label, true, false,
                     st.hover_id == HIT_PRIMARY, true);
    }
}

static void paint_uninstall_confirm(HDC dc, SetupState& st)
{
    const int pad = st.s(24);
    const int left = pad;
    const int right = st.cw - pad;
    setup_text(dc,
               L"Remove LightAPO from this computer? The installed files, shortcuts and the uninstall entry in Windows Settings will be removed.",
               RECT{ left, st.s(92), right, st.s(148) },
               DT_LEFT | DT_WORDBREAK, st.fonts.body, st.theme.text2);
    paint_checkbox(dc, st, st.rc_opt1, L"Also remove presets, history and settings",
                   st.opt_remove_data);
    setup_text(dc, L"Recordings in your Music folder are always kept.",
               RECT{ left, st.s(198), right, st.s(216) },
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, st.fonts.small_font,
               st.theme.text2);
    paint_status(dc, st, st.rc_status);
    paint_button(dc, st, st.rc_secondary, L"Cancel", false, false,
                 st.hover_id == HIT_SECONDARY, true);
    paint_button(dc, st, st.rc_primary, L"Uninstall", false, true,
                 st.hover_id == HIT_PRIMARY, true);
}

static void paint_setup(SetupState& st)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(st.hwnd, &ps);
    RECT rc;
    GetClientRect(st.hwnd, &rc);
    const int w = rc.right, h = rc.bottom;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, w > 0 ? w : 1, h > 0 ? h : 1);
    HGDIOBJ old = SelectObject(mem, bmp);
    HBRUSH bg = CreateSolidBrush(st.theme.bg);
    FillRect(mem, &rc, bg);
    DeleteObject(bg);
    layout_setup(st);

    paint_header(mem, st);
    switch (st.page) {
    case SetupPage::InstallOptions:
        paint_install_options(mem, st);
        break;
    case SetupPage::Target:
        paint_target(mem, st);
        break;
    case SetupPage::Busy:
    case SetupPage::Done:
        paint_info_page(mem, st);
        break;
    case SetupPage::UninstallConfirm:
        paint_uninstall_confirm(mem, st);
        break;
    case SetupPage::UninstallBusy:
    case SetupPage::UninstallDone:
        paint_info_page(mem, st);
        break;
    }

    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(st.hwnd, &ps);
}

// ------------------------------------------------------------------ actions ----

static void refresh_audio(SetupState& st)
{
    layout_setup(st);
    st.devices = detect_active_render_devices();
    const int visible = device_visible_rows(st);
    const int max_scroll = (int)st.devices.size() > visible ? (int)st.devices.size() - visible : 0;
    if (st.device_scroll > max_scroll)
        st.device_scroll = max_scroll;
    if (st.device_scroll < 0)
        st.device_scroll = 0;
    bool have_guid = false;
    for (const auto& d : st.devices) {
        if (!st.target_guid.empty() && _wcsicmp(d.guid.c_str(), st.target_guid.c_str()) == 0)
            have_guid = true;
    }
    if (!st.target_all && !have_guid) {
        if (!st.devices.empty())
            st.target_guid = st.devices[0].guid;
        else
            st.target_all = true;
    }
    if (st.target_guid.empty() && !st.devices.empty())
        st.target_guid = st.devices[0].guid;
}

static std::wstring target_device_name(const SetupState& st)
{
    for (const auto& d : st.devices) {
        if (_wcsicmp(d.guid.c_str(), st.target_guid.c_str()) == 0)
            return d.name;
    }
    return L"";
}

static std::wstring build_install_args(const SetupState& st)
{
    std::wstring args;
    if (st.target_all)
        args += L" -Target all";
    else
        args += L" -Target selected -TargetEndpoint \"" + st.target_guid + L"\"";
    if (!st.opt_desktop)
        args += L" -NoDesktop";
    if (!st.opt_start_menu)
        args += L" -NoStartMenu";
    return args;
}

static bool perform_install(SetupState& st)
{
    st.page = SetupPage::Busy;
    st.headline = st.installed_before ? L"Updating LightAPO..." : L"Installing LightAPO...";
    st.status = L"Please wait while the audio service is configured.";
    st.status_error = false;
    InvalidateRect(st.hwnd, nullptr, FALSE);
    UpdateWindow(st.hwnd);

    std::wstring tmp;
    if (!create_secure_temp_dir(tmp)) {
        st.status = L"Could not create a secure temporary folder.";
        st.status_error = true;
        return false;
    }
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        st.status = L"Could not extract the installer payload.";
        st.status_error = true;
        return false;
    }
    close_running_app();
    int rc = run_script(tmp + L"\\scripts\\install.ps1", build_install_args(st), tmp);
    remove_tree(tmp);
    if (rc != 0) {
        wchar_t windows_dir[MAX_PATH] = {};
        std::wstring log;
        if (GetWindowsDirectoryW(windows_dir, MAX_PATH) > 0)
            log = std::wstring(windows_dir) + L"\\Logs\\LightAPO-install.log";
        else
            log = L"the Windows Logs folder";
        st.status = L"Check " + log + L" for details.";
        st.status_error = true;
        return false;
    }
    std::wstring self = module_path();
    std::wstring uninstall_path = uninstall_exe();
    CopyFileW(self.c_str(), uninstall_path.c_str(), FALSE);
    register_uninstall();

    std::wstring summary = L"Version " LIGHTAPO_VERSION_WIDE L" installed to " + install_dir() + L"\n";
    if (st.target_all) {
        summary += L"EQ target: All playback devices";
    } else {
        const std::wstring name = target_device_name(st);
        summary += L"EQ target: Selected output device";
        if (!name.empty())
            summary += L" - " + name;
    }
    st.status = summary;
    st.headline = st.installed_before ? L"LightAPO was updated." : L"LightAPO is installed.";
    st.status_error = false;
    return true;
}

static void finish_install(SetupState& st)
{
    const bool ok = perform_install(st);
    st.install_ok = ok;
    st.launch_done = false;
    if (!ok)
        st.headline = L"LightAPO installation failed.";
    st.page = SetupPage::Done;
    InvalidateRect(st.hwnd, nullptr, FALSE);
}

static bool perform_uninstall(SetupState& st)
{
    st.page = SetupPage::UninstallBusy;
    st.headline = L"Uninstalling LightAPO...";
    st.status = L"Please wait while the audio service is restored.";
    st.status_error = false;
    InvalidateRect(st.hwnd, nullptr, FALSE);
    UpdateWindow(st.hwnd);

    std::wstring tmp;
    if (!create_secure_temp_dir(tmp)) {
        st.status = L"Could not create a secure temporary folder.";
        st.status_error = true;
        return false;
    }
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        st.status = L"Could not extract the uninstaller payload.";
        st.status_error = true;
        return false;
    }
    close_running_app();
    int rc = run_script(tmp + L"\\scripts\\uninstall.ps1",
                        st.opt_remove_data ? L" -RemoveData" : L"", tmp);
    remove_tree(tmp);
    if (rc != 0) {
        st.status = L"Restart Windows and try again.";
        st.status_error = true;
        return false;
    }
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);
    st.headline = L"LightAPO was uninstalled.";
    st.status = st.opt_remove_data
        ? L"Audio endpoints restored. Presets, history and settings were removed."
        : L"Audio endpoints restored. Presets, history and settings were kept.";
    st.status_error = false;
    return true;
}

static void finish_uninstall(SetupState& st)
{
    const bool ok = perform_uninstall(st);
    if (!ok)
        st.headline = L"LightAPO uninstall failed.";
    st.page = SetupPage::UninstallDone;
    InvalidateRect(st.hwnd, nullptr, FALSE);
}

static void start_auto(SetupState& st)
{
    if (st.uninstall)
        finish_uninstall(st);
    else
        finish_install(st);
}

static std::wstring build_child_flags(bool uninstall, bool remove_data, bool no_desktop,
                                      bool no_startmenu, bool no_launch, bool self_delete,
                                      const std::wstring& target, const std::wstring& guid)
{
    std::wstring flags;
    if (uninstall)
        flags += L" --uninstall --auto-uninstall";
    if (remove_data)
        flags += L" --remove-data";
    if (!uninstall) {
        if (!target.empty())
            flags += L" --target " + target;
        if (!guid.empty())
            flags += L" --target-guid \"" + guid + L"\"";
        if (no_desktop)
            flags += L" --no-desktop";
        if (no_startmenu)
            flags += L" --no-startmenu";
        if (no_launch)
            flags += L" --no-launch";
    }
    if (self_delete)
        flags += L" --self-delete";
    return flags;
}

static void start_uninstall_action(SetupState& st)
{
    std::wstring self = module_path();
    const std::wstring installed_uninstaller = uninstall_exe();
    if (_wcsicmp(self.c_str(), installed_uninstaller.c_str()) == 0) {
        std::wstring tmp;
        if (!create_secure_temp_dir(tmp)) {
            st.status = L"Could not prepare the uninstaller.";
            st.status_error = true;
            InvalidateRect(st.hwnd, nullptr, FALSE);
            return;
        }
        std::wstring copy_path = tmp + L"\\LightAPO-Uninstall.exe";
        if (!CopyFileW(self.c_str(), copy_path.c_str(), FALSE)) {
            remove_tree(tmp);
            st.status = L"Could not prepare the uninstaller.";
            st.status_error = true;
            InvalidateRect(st.hwnd, nullptr, FALSE);
            return;
        }
        std::wstring args = build_child_flags(true, st.opt_remove_data, false, false, false,
                                              true, L"", L"");
        wchar_t wait[64];
        swprintf_s(wait, 64, L" --wait-pid %lu", GetCurrentProcessId());
        args += wait;
        std::wstring cmd = L"\"" + copy_path + L"\" " + args;
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (CreateProcessW(copy_path.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0,
                           nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            PostMessageW(st.hwnd, WM_CLOSE, 0, 0);
            return;
        }
        remove_tree(tmp);
        st.status = L"Could not start the uninstaller.";
        st.status_error = true;
        InvalidateRect(st.hwnd, nullptr, FALSE);
        return;
    }
    finish_uninstall(st);
}

static void start_install_action(SetupState& st)
{
    if (!is_admin()) {
        std::wstring args = L"--auto-install";
        args += build_child_flags(false, false, !st.opt_desktop, !st.opt_start_menu,
                                  !st.opt_launch, false,
                                  st.target_all ? L"all" : L"selected",
                                  st.target_all ? L"" : st.target_guid);
        if (!elevate_and_relaunch(args)) {
            st.status = L"Administrator rights are required to install for all users.";
            st.status_error = true;
            InvalidateRect(st.hwnd, nullptr, FALSE);
        } else {
            PostMessageW(st.hwnd, WM_CLOSE, 0, 0);
        }
        return;
    }
    finish_install(st);
}

static void start_uninstall_elevated_or_run(SetupState& st)
{
    if (!is_admin()) {
        std::wstring args = L"--uninstall --auto-uninstall";
        if (st.opt_remove_data)
            args += L" --remove-data";
        if (!elevate_and_relaunch(args)) {
            st.status = L"Administrator rights are required to uninstall.";
            st.status_error = true;
            InvalidateRect(st.hwnd, nullptr, FALSE);
        } else {
            PostMessageW(st.hwnd, WM_CLOSE, 0, 0);
        }
        return;
    }
    start_uninstall_action(st);
}

// ------------------------------------------------------------------ window ----

static LRESULT CALLBACK setup_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    SetupState* st = (SetupState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        st = (SetupState*)cs->lpCreateParams;
        st->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
        return TRUE;
    }
    if (!st)
        return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == kMsgAutoRun) {
        start_auto(*st);
        return 0;
    }
    switch (msg) {
    case WM_PAINT:
        paint_setup(*st);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        const int hit = hit_test(*st, pt);
        if (hit != st->hover_id) {
            st->hover_id = hit;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st->hover_id != HIT_NONE) {
            st->hover_id = HIT_NONE;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (st->page == SetupPage::Target) {
            const int delta = GET_WHEEL_DELTA_WPARAM(wp);
            const int visible = device_visible_rows(*st);
            const int max_scroll = (int)st->devices.size() > visible
                                        ? (int)st->devices.size() - visible : 0;
            st->device_scroll -= delta > 0 ? 1 : -1;
            if (st->device_scroll < 0) st->device_scroll = 0;
            if (st->device_scroll > max_scroll) st->device_scroll = max_scroll;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        const int hit = hit_test(*st, pt);
        if (st->page == SetupPage::Done || st->page == SetupPage::UninstallDone) {
            if (hit == HIT_PRIMARY) {
                // Launch only when the user confirms Finish on a successful install.
                // Closing Done with the window X never launches the app.
                if (st->page == SetupPage::Done && st->install_ok &&
                    st->opt_launch && !st->launch_done) {
                    st->launch_done = true;
                    launch_installed_app();
                }
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            return 0;
        }
        if (st->page == SetupPage::Busy || st->page == SetupPage::UninstallBusy)
            return 0;
        if (st->page == SetupPage::Target) {
            if (hit == HIT_ALL) {
                st->target_all = true;
                st->status.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == HIT_SELECTED && !st->devices.empty()) {
                st->target_all = false;
                if (st->target_guid.empty())
                    st->target_guid = st->devices[0].guid;
                st->status.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit >= HIT_DEVICE_BASE) {
                const int idx = hit - HIT_DEVICE_BASE;
                if (idx >= 0 && idx < (int)st->devices.size()) {
                    st->target_all = false;
                    st->target_guid = st->devices[idx].guid;
                    st->status.clear();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (hit == HIT_BACK) {
                st->page = SetupPage::InstallOptions;
                st->status.clear();
                st->status_error = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        if (st->page == SetupPage::InstallOptions) {
            if (hit == HIT_OPT1) {
                st->opt_desktop = !st->opt_desktop;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == HIT_OPT2) {
                st->opt_start_menu = !st->opt_start_menu;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == HIT_OPT3) {
                st->opt_launch = !st->opt_launch;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == HIT_PRIMARY) {
                refresh_audio(*st);
                st->page = SetupPage::Target;
                st->status.clear();
                st->status_error = false;
                layout_setup(*st);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        } else if (st->page == SetupPage::UninstallConfirm) {
            if (hit == HIT_OPT1) {
                st->opt_remove_data = !st->opt_remove_data;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (hit == HIT_PRIMARY) {
                start_uninstall_elevated_or_run(*st);
                return 0;
            }
        } else if (st->page == SetupPage::Target) {
            if (hit == HIT_PRIMARY) {
                if (!st->target_all && st->target_guid.empty() && !st->devices.empty())
                    st->target_guid = st->devices[0].guid;
                start_install_action(*st);
                return 0;
            }
        }
        if (hit == HIT_SECONDARY)
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE &&
            (st->page == SetupPage::InstallOptions || st->page == SetupPage::Target)) {
            refresh_audio(*st);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_CLOSE:
        if (st->page == SetupPage::Busy || st->page == SetupPage::UninstallBusy)
            return 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ------------------------------------------------------------------ options / quiet path ----

static SetupOptions parse_options()
{
    SetupOptions o;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return o;
    for (int i = 1; i < argc; i++) {
        const wchar_t* a = argv[i];
        if (wcscmp(a, L"--uninstall") == 0)
            o.uninstall = true;
        else if (wcscmp(a, L"--quiet") == 0)
            o.quiet = true;
        else if (wcscmp(a, L"--remove-data") == 0)
            o.remove_data = true;
        else if (wcscmp(a, L"--elevated") == 0)
            o.elevated = true;
        else if (wcscmp(a, L"--auto-install") == 0 || wcscmp(a, L"--auto") == 0)
            o.auto_install = true;
        else if (wcscmp(a, L"--auto-uninstall") == 0)
            o.auto_uninstall = true;
        else if (wcscmp(a, L"--self-delete") == 0)
            o.self_delete = true;
        else if (wcscmp(a, L"--no-desktop") == 0)
            o.no_desktop = true;
        else if (wcscmp(a, L"--no-startmenu") == 0)
            o.no_startmenu = true;
        else if (wcscmp(a, L"--no-launch") == 0)
            o.no_launch = true;
        else if (wcscmp(a, L"--extract") == 0 && i + 1 < argc) {
            o.extract_only = true;
            o.extract_dir = argv[++i];
        } else if (wcscmp(a, L"--wait-pid") == 0 && i + 1 < argc) {
            o.wait_pid = (DWORD)wcstoul(argv[++i], nullptr, 10);
        } else if (wcscmp(a, L"--target") == 0 && i + 1 < argc) {
            o.target_mode = argv[++i];
        } else if (wcscmp(a, L"--target-guid") == 0 && i + 1 < argc) {
            o.target_guid = argv[++i];
        }
    }
    LocalFree(argv);
    return o;
}

static std::wstring build_quiet_flags()
{
    std::wstring flags;
    if (g_opt.uninstall)
        flags += L" --uninstall";
    if (g_quiet)
        flags += L" --quiet";
    if (g_opt.remove_data)
        flags += L" --remove-data";
    return flags;
}

// Unattended/quiet install has no Done page and never launches the app, matching
// the previous automation contract. Only the interactive Finish click launches it.
static int do_quiet_install()
{
    const bool already_installed = file_exists(install_exe());
    std::wstring tmp;
    if (!create_secure_temp_dir(tmp))
        return 1;
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        return 1;
    }
    close_running_app();
    int rc = run_script(tmp + L"\\scripts\\install.ps1",
                        L" -Target all", tmp);
    if (rc != 0) {
        remove_tree(tmp);
        return rc;
    }
    remove_tree(tmp);
    std::wstring self = module_path();
    CopyFileW(self.c_str(), uninstall_exe().c_str(), FALSE);
    register_uninstall();
    (void)already_installed;
    return 0;
}

static int do_quiet_uninstall()
{
    std::wstring tmp;
    if (!create_secure_temp_dir(tmp))
        return 1;
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        return 1;
    }
    close_running_app();
    int rc = run_script(tmp + L"\\scripts\\uninstall.ps1",
                        g_opt.remove_data ? L" -RemoveData" : L"", tmp);
    remove_tree(tmp);
    if (rc != 0)
        return rc;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);
    return 0;
}

static int show_quiet_error(const wchar_t* text)
{
    if (!g_quiet)
        MessageBoxW(nullptr, text, L"LightAPO Setup", MB_ICONERROR | MB_OK);
    return 1;
}

} // namespace

static void enable_dpi_awareness()
{
    using Fn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        auto fn = reinterpret_cast<Fn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
            return;
    }
    using Fn2 = BOOL(WINAPI*)();
    auto aware = reinterpret_cast<Fn2>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")));
    if (aware)
        aware();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    enable_dpi_awareness();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    g_opt = parse_options();
    g_quiet = g_opt.quiet;

    if (g_opt.extract_only)
        return extract_payload(g_opt.extract_dir) ? 0 : 1;

    if (g_opt.wait_pid) {
        HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, g_opt.wait_pid);
        if (parent) {
            WaitForSingleObject(parent, 10000);
            CloseHandle(parent);
        }
    }

    // Headless/quiet path keeps the original unattended automation contract.
    if (g_opt.quiet) {
        std::wstring flags = build_quiet_flags();
        if (!is_admin()) {
            elevate_and_relaunch(flags);
            return 0;
        }
        if (g_opt.uninstall) {
            std::wstring self = module_path();
            const std::wstring installed_uninstaller = uninstall_exe();
            if (_wcsicmp(self.c_str(), installed_uninstaller.c_str()) == 0) {
                std::wstring copy_dir;
                if (create_secure_temp_dir(copy_dir)) {
                    std::wstring copy_path = copy_dir + L"\\LightAPO-Uninstall.exe";
                    if (CopyFileW(self.c_str(), copy_path.c_str(), FALSE)) {
                        wchar_t wait[64];
                        swprintf_s(wait, 64, L" --wait-pid %lu", GetCurrentProcessId());
                        std::wstring cmd = L"\"" + copy_path + L"\" " + flags + wait;
                        STARTUPINFOW si = {};
                        si.cb = sizeof(si);
                        PROCESS_INFORMATION pi = {};
                        if (CreateProcessW(copy_path.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0,
                                           nullptr, nullptr, &si, &pi)) {
                            CloseHandle(pi.hThread);
                            CloseHandle(pi.hProcess);
                            return 0;
                        }
                    }
                    remove_tree(copy_dir);
                }
                return show_quiet_error(L"Could not start the uninstaller.");
            }
            return do_quiet_uninstall();
        }
        return do_quiet_install();
    }

    // Interactive path: setup runs asInvoker, elevates only on the final action.
    Gdiplus::GdiplusStartupInput gdiplus_input;
    ULONG_PTR gdiplus_token = 0;
    if (Gdiplus::GdiplusStartup(&gdiplus_token, &gdiplus_input, nullptr) != Gdiplus::Ok)
        return 1;

    // Installed Uninstall.exe with --auto-uninstall (elevated): copy to a temp
    // executable so the install folder can be removed, then run headlessly there.
    if (g_opt.uninstall && g_opt.auto_uninstall && is_admin()) {
        std::wstring self = module_path();
        const std::wstring installed_uninstaller = uninstall_exe();
        if (_wcsicmp(self.c_str(), installed_uninstaller.c_str()) == 0) {
            std::wstring copy_dir;
            if (!create_secure_temp_dir(copy_dir)) {
                Gdiplus::GdiplusShutdown(gdiplus_token);
                return 1;
            }
            std::wstring copy_path = copy_dir + L"\\LightAPO-Uninstall.exe";
            if (!CopyFileW(self.c_str(), copy_path.c_str(), FALSE)) {
                remove_tree(copy_dir);
                Gdiplus::GdiplusShutdown(gdiplus_token);
                return 1;
            }
            std::wstring args = build_child_flags(true, g_opt.remove_data, false, false, false,
                                                  true, L"", L"");
            wchar_t wait[64];
            swprintf_s(wait, 64, L" --wait-pid %lu", GetCurrentProcessId());
            args += wait;
            std::wstring cmd = L"\"" + copy_path + L"\" " + args;
            STARTUPINFOW si = {};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi = {};
            bool launched = CreateProcessW(copy_path.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0,
                                           nullptr, nullptr, &si, &pi) != 0;
            if (launched) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            } else {
                remove_tree(copy_dir);
            }
            Gdiplus::GdiplusShutdown(gdiplus_token);
            return launched ? 0 : 1;
        }
    }

    auto* st = new SetupState();
    st->uninstall = g_opt.uninstall;
    st->theme = load_setup_theme();
    HDC screen = GetDC(nullptr);
    st->dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    if (st->dpi < 96)
        st->dpi = 96;
    st->cw = st->s(560);
    st->ch = st->s(396);
    st->fonts = make_setup_fonts(st->dpi);
    st->icon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, st->s(44), st->s(44),
                                 LR_DEFAULTCOLOR);
    st->install_dir = install_dir();
    st->installed_before = file_exists(install_exe());
    st->opt_desktop = !g_opt.no_desktop;
    st->opt_start_menu = !g_opt.no_startmenu;
    st->opt_launch = !g_opt.no_launch;
    st->opt_remove_data = g_opt.remove_data;
    if (!g_opt.target_mode.empty() && _wcsicmp(g_opt.target_mode.c_str(), L"selected") == 0 &&
        !g_opt.target_guid.empty()) {
        st->target_all = false;
        st->target_guid = g_opt.target_guid;
    } else if (!g_opt.auto_install && g_opt.target_mode == L"all" && !g_opt.uninstall) {
        std::wstring saved_mode, saved_guid;
        load_saved_target(saved_mode, saved_guid);
        if (_wcsicmp(saved_mode.c_str(), L"selected") == 0 && !saved_guid.empty()) {
            st->target_all = false;
            st->target_guid = saved_guid;
        }
    }
    refresh_audio(*st);
    bool auto_run = false;
    if (st->uninstall) {
        if (g_opt.auto_uninstall) {
            st->page = SetupPage::UninstallBusy;
            st->headline = L"Uninstalling LightAPO...";
            st->status = L"Please wait while the audio service is restored.";
            auto_run = true;
        } else {
            st->page = SetupPage::UninstallConfirm;
        }
    } else {
        if (g_opt.auto_install) {
            st->page = SetupPage::Busy;
            st->headline = st->installed_before ? L"Updating LightAPO..." : L"Installing LightAPO...";
            st->status = L"Starting the installer...";
            auto_run = true;
        } else {
            st->page = SetupPage::InstallOptions;
        }
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = setup_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"LightAPO.Setup";
    RegisterClassExW(&wc);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    RECT wr{ 0, 0, st->cw, st->ch };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    const int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int x = work.left + ((work.right - work.left) - ww) / 2;
    const int y = work.top + ((work.bottom - work.top) - wh) / 2;
    const wchar_t* title = st->uninstall ? L"Uninstall LightAPO" : L"LightAPO Setup";
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, title, style, x, y, ww, wh,
                                nullptr, nullptr, inst, st);
    if (!hwnd) {
        destroy_setup_fonts(st->fonts);
        if (st->icon)
            DestroyIcon(st->icon);
        delete st;
        Gdiplus::GdiplusShutdown(gdiplus_token);
        return 1;
    }
    apply_window_theme(hwnd, st->theme);
    if (auto_run)
        PostMessageW(hwnd, kMsgAutoRun, 0, 0);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const bool was_temp_uninstall = st->uninstall && g_opt.auto_uninstall && g_opt.self_delete;
    destroy_setup_fonts(st->fonts);
    if (st->icon)
        DestroyIcon(st->icon);
    delete st;
    Gdiplus::GdiplusShutdown(gdiplus_token);
    if (was_temp_uninstall && _wcsicmp(module_path().c_str(), uninstall_exe().c_str()) != 0)
        schedule_self_delete(module_path());
    return 0;
}
