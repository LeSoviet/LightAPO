#define NOMINMAX
#include "app.h"
#include "app_version.h"
#include "diagnostics.h"

#include <initguid.h>
#include <commctrl.h>
#include <oleacc.h>
#include <shellapi.h>
#include <uiautomation.h>
#include <uxtheme.h>
#include <wrl/client.h>

#include <algorithm>

// Help: updates and the report of a problem. The two text boxes are real Windows ones, so writing,
// selecting and reading them aloud work as everywhere else. They exist only while the page is open.

static const char* const kReportEmail = ""; // without an address there is no Send report button

static const int kX = 224, kW = 884, kL = kX + 16, kR = kX + kW - 16;
static const RECT kWhat = { kL, 225, kR, 261 };

static RECT preview_area()
{
    return { kL, 336, kR, g_client_h - 76 };
}

static HWND g_what = nullptr, g_preview = nullptr;
static HBRUSH g_back = nullptr;
static std::string g_words;      // what the user wrote
static bool g_with_log = true;
static DiagnosticsSnapshot g_now; // of the moment when the page opened
static std::string g_report;     // exactly what is shown, copied and sent

static std::wstring to_wide(const std::string& s)
{
    std::wstring out(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], (int)out.size());
    return out;
}

static std::string window_text(HWND hwnd)
{
    std::wstring text(GetWindowTextLengthW(hwnd) + 1, L'\0');
    text.resize(GetWindowTextW(hwnd, &text[0], (int)text.size()));
    std::string out(WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], (int)out.size(), nullptr, nullptr);
    return out;
}

static void show_report()
{
    g_report = build_report(g_now, g_words, g_with_log);
    std::string lines;
    for (char c : g_report)
        lines += c == '\n' ? "\r\n" : std::string(1, c);
    const int first = (int)SendMessageW(g_preview, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(g_preview, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(g_preview, to_wide(lines).c_str());
    SendMessageW(g_preview, EM_LINESCROLL, 0, first);
    SendMessageW(g_preview, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_preview, nullptr, TRUE);
}

// Tab and Escape do the same as in the rest of the window.
static LRESULT CALLBACK box_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (msg == WM_KEYDOWN && (wp == VK_TAB || wp == VK_ESCAPE)) {
        SetFocus(g_main_hwnd);
        SendMessageW(g_main_hwnd, msg, wp, lp);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == 'A' && GetKeyState(VK_CONTROL) < 0) {
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        return 0;
    }
    if (msg == WM_CHAR && (wp == VK_TAB || wp == VK_ESCAPE || wp == VK_RETURN || wp == 1))
        return 0; // they would only beep
    if (msg == WM_SETFOCUS)
        text_box_focused(control_id(hwnd == g_what ? "report-what" : "report-preview"));
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, box_proc, 0);
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static HWND make_box(HWND parent, int id, const wchar_t* name, DWORD style)
{
    HWND box = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SetWindowSubclass(box, box_proc, 0, 0);
    Microsoft::WRL::ComPtr<IAccPropServices> names;
    if (SUCCEEDED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&names))))
        names->SetHwndPropStr(box, (DWORD)OBJID_CLIENT, CHILDID_SELF, Name_Property_GUID, name);
    return box;
}

static void place(HWND box, const RECT& r, HFONT font, int top)
{
    SetWindowPos(box, nullptr, px(r.left + 12.0f), px(r.top + (float)top), px(r.right - 1.0f) - px(r.left + 12.0f),
                 px(r.bottom - (float)top) - px(r.top + (float)top), SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageW(box, WM_SETFONT, (WPARAM)font, TRUE);
    SetWindowTheme(box, contrast_ratio(g_theme.disp, RGB(255, 255, 255)) > 4.5 ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}

void help_boxes(HWND hwnd)
{
    DeleteObject(g_back);
    g_back = nullptr;
    if (g_page != PAGE_HELP) {
        if (g_what) {
            DestroyWindow(g_what);
            DestroyWindow(g_preview);
        }
        g_what = g_preview = nullptr;
        return;
    }
    g_back = CreateSolidBrush(g_theme.disp);
    if (!g_what) {
        g_now = diagnostics_snapshot();
        g_what = make_box(hwnd, 1, L"What happened", ES_AUTOHSCROLL);
        g_preview = make_box(hwnd, 2, L"Report preview", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL);
        SendMessageW(g_what, EM_LIMITTEXT, 1000, 0);
        SendMessageW(g_preview, EM_LIMITTEXT, 0, 0);
        SetWindowTextW(g_what, to_wide(g_words).c_str());
        show_report();
    }
    place(g_what, kWhat, ui_font(13), 8);
    place(g_preview, preview_area(), ui_mono_font(12), 8);
}

void help_command(HWND box, int code)
{
    if (box == g_what && code == EN_CHANGE) {
        g_words = window_text(g_what);
        show_report();
    }
}

LRESULT help_colors(HDC dc)
{
    SetTextColor(dc, g_theme.disp_text);
    SetBkColor(dc, g_theme.disp);
    return (LRESULT)g_back;
}

static void copy_report()
{
    set_status(copy_text_to_clipboard(g_main_hwnd, g_report) ? "Copied. Paste it in a GitHub issue" : "Could not copy");
}

static void send_report()
{
    bool copied = false;
    const std::string link = mail_link(kReportEmail, "LightAPO " LIGHTAPO_VERSION_ANSI " report", g_report, &copied);
    if (copied && !copy_text_to_clipboard(g_main_hwnd, g_report)) {
        set_status("Could not copy");
        return;
    }
    const bool ok = (INT_PTR)ShellExecuteW(g_main_hwnd, L"open", to_wide(link).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
    set_status(!ok ? "Windows has no mail app" : copied ? "Copied. Paste it in the mail" : "Check the mail and send it");
}

static void text_box(Ui& ui, const char* key, const char* name, const RECT& r, HWND box)
{
    if (ui.dc)
        fill_round(ui.dc, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom, (float)g_theme.radius_in, g_theme.disp, &g_theme.mark);
    Control c = make_control(Look::Window, key, name, r.left, r.top, r.right - r.left, r.bottom - r.top);
    c.press = [box] { SetFocus(box); };
    ui.put(c);
}

void help_page(Ui& ui)
{
    ui.card(kX, 60, kW, 96);
    ui.text("Updates", kL, 75, 300, 20, 14, true, g_theme.text);
    ui.text("LightAPO " LIGHTAPO_VERSION_ANSI, kL, 107, 500, 18, 13, false, g_theme.text);
    ui.text(update_status(), kL, 124, 500, 16, 11, false, g_theme.text2);
    ui.put(make_control(Look::Text, "update-status", update_status(), kL, 101, 500, 44));
    Control check = make_button("update", update_ready() ? "Get the update" : "Check now", kR - 124, 105, 124, 36, update_pressed, update_ready() ? Look::Main : Look::Button);
    check.enabled = !update_checking();
    ui.put(check);

    ui.card(kX, 164, kW, g_client_h - 176);
    ui.text("Report a problem", kL, 179, 300, 20, 14, true, g_theme.text);
    ui.text("What happened", kL, 204, 300, 18, 13, false, g_theme.text);
    text_box(ui, "report-what", "What happened", kWhat, g_what);
    Control log = make_button("report-log", "Include the last lines of the log", kL, 265, kW - 32, 44, [] {
        g_with_log = !g_with_log;
        show_report();
        repaint();
    }, Look::Switch);
    log.on = g_with_log;
    ui.put(log);
    ui.text("This is all that is copied. Your user folder is hidden.", kL, 313, 600, 16, 11, false, g_theme.text2);
    text_box(ui, "report-preview", "Report preview", preview_area(), g_preview);
    const bool mail = *kReportEmail != 0;
    Control copy = make_button("copy-report", "Copy", mail ? kR - 212 : kR - 80, g_client_h - 64, 80, 36, copy_report, mail ? Look::Button : Look::Main);
    copy.tip = "Ready to paste in a GitHub issue";
    ui.put(copy);
    if (mail) {
        Control send = make_button("send-report", "Send report", kR - 124, g_client_h - 64, 124, 36, send_report, Look::Main);
        send.tip = "Opens your mail app with this text";
        ui.put(send);
    }
}
