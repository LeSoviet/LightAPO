#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cwchar>
#include <string>
#include <vector>

#include "audio_recorder.h"
#include "recordings.h"
#include "ui_kit.h"

std::vector<RecordingEntry> list_recordings()
{
    std::vector<RecordingEntry> items;
    const std::wstring folder = recorder_save_folder_wide();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder + L"\\*.mp3").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return items;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        RecordingEntry e;
        e.path = folder + L"\\" + fd.cFileName;
        e.name = wide_to_utf8(fd.cFileName);
        e.mtime = ((ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        FILETIME local;
        SYSTEMTIME st;
        FileTimeToLocalFileTime(&fd.ftLastWriteTime, &local);
        FileTimeToSystemTime(&local, &st);
        const double kb = (((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow) / 1024.0;
        e.meta = format_text("%04u-%02u-%02u %02u:%02u, ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute) +
                 (kb >= 1024.0 ? format_text("%.1f MB", kb / 1024.0) : format_text("%.0f KB", kb));
        items.push_back(e);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    sort_recordings(items);
    return items;
}

bool copy_file_to_clipboard(HWND owner, const std::wstring& path)
{
    size_t bytes = sizeof(DROPFILES) + (path.size() + 2) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    if (!hMem)
        return false;
    DROPFILES* df = (DROPFILES*)GlobalLock(hMem);
    if (!df) {
        GlobalFree(hMem);
        return false;
    }
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    wchar_t* dst = (wchar_t*)((BYTE*)df + sizeof(DROPFILES));
    memcpy(dst, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(hMem);

    if (!OpenClipboard(owner)) {
        GlobalFree(hMem);
        return false;
    }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_HDROP, hMem) != nullptr;
    if (!ok) {
        GlobalFree(hMem);
    } else {
        UINT cf_effect = RegisterClipboardFormatW(L"Preferred DropEffect");
        if (cf_effect) {
            HGLOBAL hEff = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD));
            if (hEff) {
                DWORD* p = (DWORD*)GlobalLock(hEff);
                if (p) {
                    *p = 1; // DROPEFFECT_COPY
                    GlobalUnlock(hEff);
                }
                if (!SetClipboardData(cf_effect, hEff))
                    GlobalFree(hEff);
            }
        }
    }
    CloseClipboard();
    return ok;
}

static std::wstring g_playing;

void stop_playback()
{
    if (!g_playing.empty())
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
    g_playing.clear();
}

bool play_recording(const std::wstring& path)
{
    stop_playback();
    const std::wstring open = L"open \"" + path + L"\"";
    if (mciSendStringW((open + L" type mpegvideo alias recplay").c_str(), nullptr, 0, nullptr) != 0 &&
        mciSendStringW((open + L" alias recplay").c_str(), nullptr, 0, nullptr) != 0)
        return false;
    if (mciSendStringW(L"play recplay", nullptr, 0, nullptr) != 0) {
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
        return false;
    }
    g_playing = path;
    return true;
}

const std::wstring& playing_recording()
{
    wchar_t mode[32] = L"";
    if (!g_playing.empty() &&
        (mciSendStringW(L"status recplay mode", mode, 32, nullptr) != 0 || _wcsicmp(mode, L"playing") != 0))
        stop_playback();
    return g_playing;
}
