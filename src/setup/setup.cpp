#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <sddl.h>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

#include "app_version.h"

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
static const wchar_t* kWaitClass = L"LightAPOInstallWait";
static const wchar_t* g_waitText = L"";
static bool g_quiet = false; // --quiet: no windows, only the exit code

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
                    // Remove the link itself, never what it points to.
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

// Create a random temporary directory writable only by Administrators and SYSTEM.
// Creation fails if the path already exists; nothing from the user-writable temp dir is reused.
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

static LRESULT CALLBACK wait_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(32, 32, 32));
        HFONT font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        HFONT old = (HFONT)SelectObject(dc, font);
        DrawTextW(dc, g_waitText, -1, &rc,
                  DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        DeleteObject(font);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND show_wait(HINSTANCE inst, const wchar_t* text)
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = wait_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = kWaitClass;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    g_waitText = text;
    int w = 420, h = 110;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, kWaitClass,
                                L"LightAPO Setup", WS_POPUP | WS_CAPTION | WS_VISIBLE,
                                (sw - w) / 2, (sh - h) / 2, w, h,
                                nullptr, nullptr, inst, nullptr);
    if (hwnd) {
        SetForegroundWindow(hwnd);
        UpdateWindow(hwnd);
    }
    return hwnd;
}

static int show_message(const std::wstring& text, UINT type)
{
    return g_quiet ? IDOK : MessageBoxW(nullptr, text.c_str(), L"LightAPO Setup", type);
}

static int run_script(HINSTANCE inst, const std::wstring& script, const std::wstring& script_args,
                      const std::wstring& workdir, const wchar_t* message)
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
    HWND wait = g_quiet ? nullptr : show_wait(inst, message);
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
    if (wait)
        DestroyWindow(wait);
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

// Let LightAPO quit by itself, so it finishes a recording and restores apps muted by solo.
// Versions without this command ignore it and the script stops them.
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

static void relaunch_elevated(const std::wstring& params)
{
    std::wstring self = module_path();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = params.empty() ? nullptr : params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        if (GetLastError() != ERROR_CANCELLED) {
            show_message(L"LightAPO Setup needs administrator rights.", MB_ICONERROR | MB_OK);
        }
        return;
    }
    if (sei.hProcess)
        CloseHandle(sei.hProcess);
}

static bool launch_installed_app()
{
    std::wstring exe = install_exe();
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
        return false;
    std::wstring cmd = L"\"" + exe + L"\"";
    std::wstring dir = install_dir();
    bool launched = false;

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
            PROCESS_INFORMATION pi = {};
            if (CreateProcessWithTokenW(primary, 0, exe.c_str(), &cmd[0], 0, nullptr,
                                        dir.c_str(), &si, &pi)) {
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

static int do_install(HINSTANCE inst)
{
    // First install shows the shortcut confirmation; updates and reinstalls
    // finish quietly and just bring the app back.
    const bool already_installed =
        GetFileAttributesW(install_exe().c_str()) != INVALID_FILE_ATTRIBUTES;
    std::wstring tmp;
    if (!create_secure_temp_dir(tmp)) {
        show_message(L"Could not create a secure temporary folder.", MB_ICONERROR | MB_OK);
        return 1;
    }
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        show_message(L"Could not extract the installer payload.", MB_ICONERROR | MB_OK);
        return 1;
    }
    close_running_app();
    int rc = run_script(inst, tmp + L"\\scripts\\install.ps1", L"", tmp,
                        L"Installing LightAPO...\n\nPlease wait while the audio service is configured.");
    if (rc != 0) {
        remove_tree(tmp);
        std::wstring msg = L"LightAPO installation failed.\n\nCheck ";
        wchar_t windows_dir[MAX_PATH] = {};
        if (GetWindowsDirectoryW(windows_dir, MAX_PATH) > 0)
            msg += std::wstring(windows_dir) + L"\\Logs\\LightAPO-install.log for details.";
        else
            msg += L"the Windows Logs folder for details.";
        show_message(msg, MB_ICONERROR | MB_OK);
        return rc;
    }
    remove_tree(tmp);

    std::wstring self = module_path();
    std::wstring uninstall_path = uninstall_exe();
    CopyFileW(self.c_str(), uninstall_path.c_str(), FALSE);
    register_uninstall();
    if (!g_quiet)
        launch_installed_app();

    if (!already_installed) {
        show_message(L"LightAPO was installed successfully.\n\n"
                     L"LightAPO shortcuts were created on the desktop and in the Start menu.",
                     MB_ICONINFORMATION | MB_OK);
    }
    return 0;
}

static int do_uninstall(HINSTANCE inst, bool remove_data)
{
    if (!g_quiet && !remove_data) {
        int answer = show_message(
            L"Also delete your presets, history and settings?\n\n"
            L"Yes: delete everything.\n"
            L"No: keep them for a future install.\n\n"
            L"Recordings in your Music folder are always kept.",
            MB_ICONQUESTION | MB_YESNOCANCEL | MB_DEFBUTTON2);
        if (answer != IDYES && answer != IDNO)
            return 0;
        remove_data = answer == IDYES;
    }
    std::wstring tmp;
    if (!create_secure_temp_dir(tmp)) {
        show_message(L"Could not create a secure temporary folder.", MB_ICONERROR | MB_OK);
        return 1;
    }
    if (!extract_payload(tmp)) {
        remove_tree(tmp);
        show_message(L"Could not extract the uninstaller payload.", MB_ICONERROR | MB_OK);
        return 1;
    }
    close_running_app();
    int rc = run_script(inst, tmp + L"\\scripts\\uninstall.ps1",
                        remove_data ? L" -RemoveData" : L"", tmp,
                        L"Uninstalling LightAPO...\n\nPlease wait while the audio service is restored.");
    remove_tree(tmp);
    if (rc != 0) {
        show_message(L"LightAPO uninstall failed.\n\n"
                     L"Restart Windows and try again.",
                     MB_ICONERROR | MB_OK);
        return rc;
    }
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallKey);
    show_message(L"LightAPO was uninstalled.", MB_ICONINFORMATION | MB_OK);
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    // Setup usually runs from Downloads: load DLLs only from System32, not from that folder.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool uninstall = false;
    bool removeData = false;
    bool extractOnly = false;
    std::wstring extractDir;
    DWORD waitPid = 0;
    for (int i = 1; i < argc; i++) {
        if (wcscmp(argv[i], L"--uninstall") == 0) {
            uninstall = true;
        } else if (wcscmp(argv[i], L"--quiet") == 0) {
            g_quiet = true;
        } else if (wcscmp(argv[i], L"--remove-data") == 0) {
            removeData = true;
        } else if (wcscmp(argv[i], L"--extract") == 0 && i + 1 < argc) {
            extractOnly = true;
            extractDir = argv[++i];
        } else if (wcscmp(argv[i], L"--wait-pid") == 0 && i + 1 < argc) {
            waitPid = (DWORD)wcstoul(argv[++i], nullptr, 10);
        }
    }
    if (argv)
        LocalFree(argv);

    if (extractOnly) {
        return extract_payload(extractDir) ? 0 : 1;
    }

    if (waitPid) {
        HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, waitPid);
        if (parent) {
            WaitForSingleObject(parent, 10000);
            CloseHandle(parent);
        }
    }

    std::wstring flags = uninstall ? L"--uninstall" : L"";
    if (g_quiet)
        flags += L" --quiet";
    if (removeData)
        flags += L" --remove-data";

    if (!is_admin()) {
        relaunch_elevated(flags);
        return 0;
    }

    if (uninstall) {
        std::wstring self = module_path();
        std::wstring uninstall_path = uninstall_exe();
        if (_wcsicmp(self.c_str(), uninstall_path.c_str()) == 0) {
            std::wstring copy_dir;
            if (create_secure_temp_dir(copy_dir)) {
                std::wstring copy_path = copy_dir + L"\\LightAPO-Uninstall.exe";
                if (CopyFileW(self.c_str(), copy_path.c_str(), FALSE)) {
                    wchar_t args[96];
                    swprintf_s(args, 96, L"%s --wait-pid %lu", flags.c_str(), GetCurrentProcessId());
                    std::wstring cmd = L"\"" + copy_path + L"\" " + args;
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
            show_message(L"Could not start the uninstaller.", MB_ICONERROR | MB_OK);
            return 1;
        }
        int rc = do_uninstall(inst, removeData);
        if (_wcsicmp(self.c_str(), uninstall_path.c_str()) != 0) {
            // Running from a temporary copy launched by Uninstall.exe: remove it and its folder after exit.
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
        return rc;
    }
    return do_install(inst);
}
