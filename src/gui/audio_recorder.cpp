#define _WIN32_WINNT 0x0A00
#define NOMINMAX

#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <audioclientactivationparams.h>
#include <ksmedia.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <shlobj.h>
#include <propsys.h>
#include <winver.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio_recorder.h"
#include "config_format.h"
#include "flat_fallback.h"
#include "meter_shared.h"

// PKEY_AudioEndpoint_GUID
static const PROPERTYKEY kPkeyAudioEndpointGuid = {
    { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 4
};

static std::wstring default_output_flat_path()
{
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&en))) || !en)
        return std::wstring();
    std::wstring result;
    IMMDevice* dev = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev) {
        IPropertyStore* store = nullptr;
        if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &store)) && store) {
            PROPVARIANT pv;
            memset(&pv, 0, sizeof(pv));
            if (SUCCEEDED(store->GetValue(kPkeyAudioEndpointGuid, &pv)) &&
                pv.vt == VT_LPWSTR && pv.pwszVal)
                result = lighteq_flat_path_for_endpoint(pv.pwszVal);
            PropVariantClear(&pv);
            store->Release();
        }
        dev->Release();
    }
    en->Release();
    return result;
}

static const int kOutRate = 44100;
static const int kBars = 64;
static const int kFramesPerChunk = 4410; // 100 ms at 44.1 kHz
static const int kMp4Width = 320;
static const int kMp4Height = 180;
static const int kMp4Fps = 5;

static std::atomic<bool> g_recording{false};
static std::atomic<bool> g_stop{false};
static std::atomic<bool> g_paused{false};
static std::atomic<ULONGLONG> g_pause_started{0};
static std::atomic<ULONGLONG> g_paused_total_ms{0};
static std::atomic<bool> g_init_ok{false};
static std::atomic<bool> g_auto_level{false};
static std::atomic<float> g_manual_mic_gain{1.0f};
static std::atomic<float> g_manual_stereo_gain{1.0f};
static HANDLE g_init_event = nullptr;
static std::thread g_thread;
static std::atomic<float> g_peak_l{0.0f};
static std::atomic<float> g_peak_r{0.0f};
static ULONGLONG g_start_ms = 0;

static std::mutex g_state_mutex;
static std::wstring g_last_file;
static std::string g_error;

static std::mutex g_vis_mutex;
static float g_bars[kBars] = {};
static int g_bar_pos = 0;

static void set_error(const std::string& text)
{
    std::lock_guard<std::mutex> lock(g_state_mutex);
    g_error = text;
}

static void set_error_if_empty(const char* text)
{
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if (g_error.empty())
        g_error = text;
}

static std::wstring save_folder_wide()
{
    wchar_t music[MAX_PATH] = L"";
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYMUSIC, nullptr, SHGFP_TYPE_CURRENT, music))) {
        wchar_t profile[MAX_PATH] = L"";
        if (GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH) > 0) {
            swprintf_s(music, MAX_PATH, L"%s\\Music", profile);
        } else {
            GetTempPathW(MAX_PATH, music);
        }
    }
    std::wstring folder = std::wstring(music) + L"\\LightAPO Recordings";
    SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    return folder;
}

static std::string wide_to_utf8(const std::wstring& s)
{
    if (s.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n, nullptr, nullptr);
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

static std::wstring make_recording_path(const std::wstring& folder, bool mp4)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    const wchar_t* ext = mp4 ? L"mp4" : L"mp3";
    wchar_t base[MAX_PATH];
    swprintf_s(base, MAX_PATH, L"%s\\LightAPO-%04u%02u%02u-%02u%02u%02u.%s",
               folder.c_str(), st.wYear, st.wMonth, st.wDay,
               st.wHour, st.wMinute, st.wSecond, ext);
    std::wstring path = base;
    for (int i = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && i < 1000; i++) {
        swprintf_s(base, MAX_PATH, L"%s\\LightAPO-%04u%02u%02u-%02u%02u%02u-%d.%s",
                   folder.c_str(), st.wYear, st.wMonth, st.wDay,
                   st.wHour, st.wMinute, st.wSecond, i, ext);
        path = base;
    }
    return path;
}

static void clear_visualizer()
{
    std::lock_guard<std::mutex> lock(g_vis_mutex);
    std::memset(g_bars, 0, sizeof(g_bars));
    g_bar_pos = 0;
    g_peak_l.store(0.0f);
    g_peak_r.store(0.0f);
}

static void push_visualizer_bar(float peak)
{
    std::lock_guard<std::mutex> lock(g_vis_mutex);
    g_bars[g_bar_pos] = peak;
    g_bar_pos = (g_bar_pos + 1) % kBars;
}

struct StereoResampler {
    double step = 1.0;
    double pos = 0.0;
    bool have_prev = false;
    float prev_l = 0.0f;
    float prev_r = 0.0f;

    void init(int in_rate)
    {
        step = (double)in_rate / (double)kOutRate;
        pos = 0.0;
        have_prev = false;
        prev_l = prev_r = 0.0f;
    }

    void process(const float* in_l, const float* in_r, size_t n, std::vector<float>& out)
    {
        for (size_t i = 0; i < n; i++) {
            float cl = in_l[i];
            float cr = in_r[i];
            if (!have_prev) {
                prev_l = cl;
                prev_r = cr;
                have_prev = true;
                pos = 0.0;
                continue;
            }
            while (pos < 1.0) {
                float t = (float)pos;
                out.push_back(prev_l + (cl - prev_l) * t);
                out.push_back(prev_r + (cr - prev_r) * t);
                pos += step;
            }
            pos -= 1.0;
            prev_l = cl;
            prev_r = cr;
        }
    }
};

// ---- Per-application capture ------------------------------------------------

static std::mutex g_target_mutex;
static std::wstring g_app_exe;
static std::wstring g_app_name;

static std::wstring lower_wide(std::wstring s)
{
    for (wchar_t& c : s)
        if (c >= L'A' && c <= L'Z')
            c = (wchar_t)(c - L'A' + L'a');
    return s;
}

static std::wstring process_image_path(DWORD pid)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return std::wstring();
    wchar_t buf[MAX_PATH * 2];
    DWORD size = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    std::wstring path;
    if (QueryFullProcessImageNameW(process, 0, buf, &size))
        path.assign(buf, size);
    CloseHandle(process);
    return path;
}

static std::string exe_display_name(const std::wstring& exe)
{
    DWORD unused = 0;
    DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &unused);
    if (size > 0) {
        std::vector<BYTE> info(size);
        if (GetFileVersionInfoW(exe.c_str(), 0, size, info.data())) {
            struct LangCp { WORD lang, cp; };
            LangCp* translations = nullptr;
            UINT count = 0;
            if (VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation",
                               (void**)&translations, &count) && count > 0) {
                wchar_t query[96];
                swprintf_s(query, L"\\StringFileInfo\\%04x%04x\\FileDescription",
                           translations[0].lang, translations[0].cp);
                wchar_t* desc = nullptr;
                UINT desc_len = 0;
                if (VerQueryValueW(info.data(), query, (void**)&desc, &desc_len) && desc && desc_len > 1)
                    return wide_to_utf8(desc);
            }
        }
    }
    size_t slash = exe.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? exe : exe.substr(slash + 1);
    size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos)
        name = name.substr(0, dot);
    return wide_to_utf8(name);
}

struct SessionApp {
    std::wstring exe_lower;
    std::wstring exe;
    DWORD pid = 0;
    bool active = false;
};

// Audio sessions on the default output, one entry per executable (active session wins).
static bool enumerate_output_sessions(std::vector<SessionApp>* out)
{
    out->clear();
    bool co = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&en))) || !en) {
        if (co) CoUninitialize();
        return false;
    }
    bool ok = false;
    IMMDevice* dev = nullptr;
    IAudioSessionManager2* manager = nullptr;
    IAudioSessionEnumerator* sessions = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev &&
        SUCCEEDED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                (void**)&manager)) && manager &&
        SUCCEEDED(manager->GetSessionEnumerator(&sessions)) && sessions) {
        int count = 0;
        if (SUCCEEDED(sessions->GetCount(&count))) {
            ok = true;
            for (int i = 0; i < count; i++) {
                IAudioSessionControl* control = nullptr;
                if (FAILED(sessions->GetSession(i, &control)) || !control)
                    continue;
                IAudioSessionControl2* control2 = nullptr;
                DWORD pid = 0;
                AudioSessionState state = AudioSessionStateInactive;
                if (SUCCEEDED(control->QueryInterface(__uuidof(IAudioSessionControl2),
                                                      (void**)&control2)) && control2) {
                    control2->GetProcessId(&pid);
                    control2->Release();
                }
                control->GetState(&state);
                control->Release();
                if (pid == 0)
                    continue;
                std::wstring exe = process_image_path(pid);
                if (exe.empty())
                    continue;
                std::wstring key = lower_wide(exe);
                SessionApp* found = nullptr;
                for (SessionApp& a : *out)
                    if (a.exe_lower == key)
                        found = &a;
                const bool active = state == AudioSessionStateActive;
                if (!found) {
                    SessionApp a;
                    a.exe_lower = key;
                    a.exe = exe;
                    a.pid = pid;
                    a.active = active;
                    out->push_back(a);
                } else if (active && !found->active) {
                    found->pid = pid;
                    found->active = true;
                }
            }
        }
    }
    if (sessions) sessions->Release();
    if (manager) manager->Release();
    if (dev) dev->Release();
    en->Release();
    if (co) CoUninitialize();
    return ok;
}

static bool resolve_app_pid(const std::wstring& exe, DWORD* out_pid)
{
    const std::wstring key = lower_wide(exe);
    std::vector<SessionApp> apps;
    enumerate_output_sessions(&apps);
    const SessionApp* active = nullptr;
    const SessionApp* any = nullptr;
    for (const SessionApp& a : apps) {
        if (a.exe_lower != key)
            continue;
        if (!any)
            any = &a;
        if (a.active && !active)
            active = &a;
    }
    const SessionApp* pick = active ? active : any;
    if (!pick)
        return false;
    *out_pid = pick->pid;
    return true;
}

// IActivateAudioInterfaceCompletionHandler that holds the activated IAudioClient.
struct ProcessActivateHandler : IActivateAudioInterfaceCompletionHandler {
    LONG refs = 1;
    HANDLE done = nullptr;
    IAudioClient* client = nullptr;

    ProcessActivateHandler() { done = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    ~ProcessActivateHandler() { if (done) CloseHandle(done); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IActivateAudioInterfaceCompletionHandler) ||
            riid == __uuidof(IAgileObject)) {
            // The handler must be agile or ActivateAudioInterfaceAsync fails with E_ILLEGAL_METHOD_CALL.
            *ppv = static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const LONG left = InterlockedDecrement(&refs);
        if (left == 0)
            delete this;
        return (ULONG)left;
    }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override
    {
        if (op) {
            HRESULT activate_hr = E_FAIL;
            IUnknown* unknown = nullptr;
            if (SUCCEEDED(op->GetActivateResult(&activate_hr, &unknown)) &&
                SUCCEEDED(activate_hr) && unknown) {
                unknown->QueryInterface(__uuidof(IAudioClient), (void**)&client);
                unknown->Release();
            }
        }
        if (done)
            SetEvent(done);
        return S_OK;
    }
};

// Captures the audio of one process tree (Windows 11 / build 20348+).
struct ProcessCapture {
    IAudioClient* client = nullptr;
    IAudioCaptureClient* capture = nullptr;
    WAVEFORMATEX* format = nullptr;
    HANDLE event = nullptr;
    int channels = 0;
    int rate = 0;
    int bits = 0;
    bool is_float = false;
    StereoResampler resampler;

    HANDLE wait_handle() const { return event; }

    ~ProcessCapture() { close(); }

    void close()
    {
        if (client)
            client->Stop();
        if (capture) { capture->Release(); capture = nullptr; }
        if (client) { client->Release(); client = nullptr; }
        if (format) { CoTaskMemFree(format); format = nullptr; }
        if (event) { CloseHandle(event); event = nullptr; }
    }

    bool open(DWORD pid, std::string* err)
    {
        close();
        AUDIOCLIENT_ACTIVATION_PARAMS params = {};
        params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId = pid;
        params.ProcessLoopbackParams.ProcessLoopbackMode =
            PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT pv = {};
        pv.vt = VT_BLOB;
        pv.blob.cbSize = sizeof(params);
        pv.blob.pBlobData = (BYTE*)&params;

        ProcessActivateHandler* handler = new ProcessActivateHandler();
        if (!handler->done) {
            handler->Release();
            *err = "Could not initialize application capture";
            return false;
        }
        IActivateAudioInterfaceAsyncOperation* op = nullptr;
        HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
                                                 __uuidof(IAudioClient), &pv, handler, &op);
        if (FAILED(hr)) {
            if (op)
                op->Release();
            handler->Release();
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Application capture is not supported on this Windows version (HRESULT 0x%08lX)",
                     (unsigned long)hr);
            *err = buf;
            return false;
        }
        // The operation object must stay alive until ActivateCompleted runs.
        const DWORD wait = WaitForSingleObject(handler->done, 5000);
        IAudioClient* got = handler->client;
        handler->client = nullptr;
        handler->Release();
        if (op)
            op->Release();
        if (wait != WAIT_OBJECT_0 || !got) {
            if (got)
                got->Release();
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Could not start application capture (HRESULT 0x%08lX)",
                     (unsigned long)(wait == WAIT_OBJECT_0 ? E_FAIL : HRESULT_FROM_WIN32(ERROR_TIMEOUT)));
            *err = buf;
            return false;
        }
        client = got;

        // The process loopback virtual device rejects GetMixFormat; use the
        // OBS-tested format and let the audio engine convert internally.
        format = (WAVEFORMATEX*)CoTaskMemAlloc(sizeof(WAVEFORMATEXTENSIBLE));
        if (!format) {
            close();
            *err = "Out of memory starting application capture";
            return false;
        }
        WAVEFORMATEXTENSIBLE* ext = (WAVEFORMATEXTENSIBLE*)format;
        std::memset(ext, 0, sizeof(*ext));
        format->wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        format->nChannels = 2;
        format->nSamplesPerSec = 48000;
        format->wBitsPerSample = 32;
        format->nBlockAlign = 8;
        format->nAvgBytesPerSec = 48000 * 8;
        format->cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        ext->Samples.wValidBitsPerSample = 32;
        ext->dwChannelMask = KSAUDIO_SPEAKER_STEREO;
        ext->SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        channels = 2;
        rate = 48000;
        bits = 32;
        is_float = true;
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                200000, 0, format, nullptr);
        if (FAILED(hr)) {
            char buf[160];
            snprintf(buf, sizeof(buf), "Could not initialize application capture (HRESULT 0x%08lX)",
                     (unsigned long)hr);
            close();
            *err = buf;
            return false;
        }
        if (event)
            client->SetEventHandle(event);
        hr = client->GetService(__uuidof(IAudioCaptureClient), (void**)&capture);
        if (FAILED(hr) || !capture) {
            close();
            *err = "Could not open application capture stream";
            return false;
        }
        hr = client->Start();
        if (FAILED(hr)) {
            close();
            *err = "Could not start application capture";
            return false;
        }
        resampler.init(rate);
        return true;
    }

    float read_sample(const BYTE* p) const
    {
        if (is_float && bits == 32) {
            float v = 0.0f;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }
        int bytes = bits / 8;
        if (bytes == 2) {
            int16_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return (float)v / 32768.0f;
        }
        if (bytes == 4) {
            int32_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return (float)((double)v / 2147483648.0);
        }
        if (bytes == 3) {
            int32_t v = (int32_t)p[0] | ((int32_t)p[1] << 8) | ((int32_t)(int8_t)p[2] << 16);
            return (float)v / 8388608.0f;
        }
        return 0.0f;
    }

    HRESULT poll(std::vector<float>& out)
    {
        if (!capture)
            return S_OK;
        UINT32 packet = 0;
        for (;;) {
            HRESULT hr = capture->GetNextPacketSize(&packet);
            if (FAILED(hr))
                return hr;
            if (packet == 0)
                break;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            hr = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(hr))
                return hr;
            if (frames > 0) {
                std::vector<float> in_l(frames), in_r(frames);
                bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !data;
                if (silent) {
                    std::fill(in_l.begin(), in_l.end(), 0.0f);
                    std::fill(in_r.begin(), in_r.end(), 0.0f);
                } else {
                    for (UINT32 f = 0; f < frames; f++) {
                        const BYTE* frame = data + (size_t)f * format->nBlockAlign;
                        float l = read_sample(frame);
                        float r = channels > 1 ? read_sample(frame + (size_t)(bits / 8)) : l;
                        in_l[f] = l;
                        in_r[f] = r;
                    }
                }
                resampler.process(in_l.data(), in_r.data(), frames, out);
            }
            hr = capture->ReleaseBuffer(frames);
            if (FAILED(hr))
                return hr;
        }
        return S_OK;
    }
};

struct WasapiCapture {
    bool loopback = false;
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* capture = nullptr;
    WAVEFORMATEX* format = nullptr;
    int channels = 0;
    int rate = 0;
    int bits = 0;
    bool is_float = false;
    HANDLE event = nullptr;
    bool use_event = false;
    StereoResampler resampler;

    ~WasapiCapture() { close(); }

    void close()
    {
        if (client)
            client->Stop();
        if (capture) { capture->Release(); capture = nullptr; }
        if (client) { client->Release(); client = nullptr; }
        if (device) { device->Release(); device = nullptr; }
        if (enumerator) { enumerator->Release(); enumerator = nullptr; }
        if (format) { CoTaskMemFree(format); format = nullptr; }
        if (event) { CloseHandle(event); event = nullptr; }
        use_event = false;
    }

    HANDLE wait_handle() const { return use_event ? event : nullptr; }

    bool open(bool use_loopback, std::string* err)
    {
        loopback = use_loopback;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                      __uuidof(IMMDeviceEnumerator), (void**)&enumerator);
        if (FAILED(hr) || !enumerator) {
            *err = "Could not access audio devices";
            return false;
        }
        hr = enumerator->GetDefaultAudioEndpoint(loopback ? eRender : eCapture, eConsole, &device);
        if (FAILED(hr) || !device) {
            *err = loopback ? "No playback device found" : "No microphone device found";
            return false;
        }
        hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&client);
        if (FAILED(hr) || !client) {
            *err = "Could not activate audio device";
            return false;
        }
        hr = client->GetMixFormat(&format);
        if (FAILED(hr) || !format) {
            *err = "Could not read audio format";
            return false;
        }
        channels = format->nChannels;
        rate = format->nSamplesPerSec;
        bits = format->wBitsPerSample;
        WORD tag = format->wFormatTag;
        if (tag == WAVE_FORMAT_EXTENSIBLE) {
            WAVEFORMATEXTENSIBLE* ext = (WAVEFORMATEXTENSIBLE*)format;
            is_float = (ext->SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT);
        } else {
            is_float = (tag == WAVE_FORMAT_IEEE_FLOAT);
        }
        if (channels <= 0 || rate <= 0) {
            *err = "Unsupported audio format";
            return false;
        }
        DWORD flags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
        if (loopback) {
            event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (event)
                flags |= AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        }
        // Loopback capture fills a small shared buffer; polling it with Sleep(10)
        // (closer to 15 ms on Windows) overran it and crackled. Use an event and
        // a 50 ms buffer so the recorder drains packets as soon as they arrive.
        const REFERENCE_TIME buffer_duration = loopback ? 500000 : 0;
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, buffer_duration, 0, format,
                                nullptr);
        if (FAILED(hr) && loopback && (flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK)) {
            flags &= ~AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
            hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, format, nullptr);
        }
        if (FAILED(hr)) {
            *err = "Could not initialize audio capture";
            return false;
        }
        if (loopback && (flags & AUDCLNT_STREAMFLAGS_EVENTCALLBACK)) {
            hr = client->SetEventHandle(event);
            if (FAILED(hr)) {
                *err = "Could not initialize audio capture";
                return false;
            }
            use_event = true;
        }
        hr = client->GetService(__uuidof(IAudioCaptureClient), (void**)&capture);
        if (FAILED(hr) || !capture) {
            *err = "Could not open capture stream";
            return false;
        }
        hr = client->Start();
        if (FAILED(hr)) {
            *err = "Could not start audio capture";
            return false;
        }
        resampler.init(rate);
        return true;
    }

    float read_sample(const BYTE* p) const
    {
        if (is_float && bits == 32) {
            float v = 0.0f;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }
        int bytes = bits / 8;
        if (bytes == 2) {
            int16_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return (float)v / 32768.0f;
        }
        if (bytes == 4) {
            int32_t v = 0;
            std::memcpy(&v, p, sizeof(v));
            return (float)((double)v / 2147483648.0);
        }
        if (bytes == 3) {
            int32_t v = (int32_t)p[0] | ((int32_t)p[1] << 8) | ((int32_t)(int8_t)p[2] << 16);
            return (float)v / 8388608.0f;
        }
        return 0.0f;
    }

    HRESULT poll(std::vector<float>& out)
    {
        if (!capture)
            return S_OK;
        UINT32 packet = 0;
        for (;;) {
            HRESULT hr = capture->GetNextPacketSize(&packet);
            if (FAILED(hr))
                return hr;
            if (packet == 0)
                break;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            hr = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(hr))
                return hr;
            if (frames > 0) {
                std::vector<float> in_l(frames), in_r(frames);
                bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !data;
                if (silent) {
                    std::fill(in_l.begin(), in_l.end(), 0.0f);
                    std::fill(in_r.begin(), in_r.end(), 0.0f);
                } else {
                    for (UINT32 f = 0; f < frames; f++) {
                        const BYTE* frame = data + (size_t)f * format->nBlockAlign;
                        float l = read_sample(frame);
                        float r = channels > 1 ? read_sample(frame + (size_t)(bits / 8)) : l;
                        in_l[f] = l;
                        in_r[f] = r;
                    }
                }
                resampler.process(in_l.data(), in_r.data(), frames, out);
            }
            hr = capture->ReleaseBuffer(frames);
            if (FAILED(hr))
                return hr;
        }
        return S_OK;
    }
};

static float buffer_peak(const std::vector<float>& buf)
{
    float peak = 0.0f;
    for (float v : buf)
        peak = std::max(peak, std::fabs(v));
    return peak;
}

struct FlatTap {
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE map = nullptr;
    LightEqFlatShared* shared = nullptr;
    LONG last_seq = 0;
    int current_rate = 0;
    bool armed = false;
    StereoResampler resampler;

    ~FlatTap() { close(); }

    void close()
    {
        if (shared && armed) {
            // Stop the capture and do not leave the recorded audio in the file.
            InterlockedExchange(&shared->recorder_tick, 0);
            std::memset(shared->samples, 0, sizeof(shared->samples));
        }
        armed = false;
        if (shared) { UnmapViewOfFile(shared); shared = nullptr; }
        if (map) { CloseHandle(map); map = nullptr; }
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
            file = INVALID_HANDLE_VALUE;
        }
    }

    bool open()
    {
        close();
        std::wstring path = default_output_flat_path();
        if (path.empty())
            path = lighteq_flat_path();
        file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE && path != lighteq_flat_path())
            file = CreateFileW(lighteq_flat_path(), GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER size = {};
        if (!GetFileSizeEx(file, &size) || size.QuadPart < (LONGLONG)sizeof(LightEqFlatShared)) {
            close();
            return false;
        }
        map = CreateFileMappingW(file, nullptr, PAGE_READWRITE, 0,
                                 sizeof(LightEqFlatShared), nullptr);
        if (!map) {
            close();
            return false;
        }
        shared = reinterpret_cast<LightEqFlatShared*>(
            MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(LightEqFlatShared)));
        if (!shared) {
            close();
            return false;
        }
        MemoryBarrier();
        LONG rate = shared->sample_rate;
        // An inactive tap is still valid: the APO unlocks when nothing is playing.
        if (shared->magic != LIGHTEQ_FLAT_MAGIC ||
            rate < 8000 || rate > 192000) {
            close();
            return false;
        }
        current_rate = (int)rate;
        armed = true;
        leqf_heartbeat(shared);
        last_seq = shared->sequence;
        resampler.init(current_rate);
        return true;
    }

    bool active() const { return shared && shared->active != 0; }

    bool poll(std::vector<float>& out)
    {
        if (!shared)
            return false;
        leqf_heartbeat(shared);
        LONG rate = shared->sample_rate;
        if (rate >= 8000 && rate <= 192000 && rate != current_rate) {
            current_rate = (int)rate;
            resampler.init(current_rate);
        }
        LONG seq = shared->sequence;
        MemoryBarrier();
        LONG diff = seq - last_seq;
        if (diff <= 0)
            return false;
        if (diff > LIGHTEQ_FLAT_RING_FRAMES) {
            last_seq = seq - LIGHTEQ_FLAT_RING_FRAMES;
            diff = LIGHTEQ_FLAT_RING_FRAMES;
        }
        std::vector<float> in_l((size_t)diff), in_r((size_t)diff);
        UINT32 start = (UINT32)last_seq % (UINT32)LIGHTEQ_FLAT_RING_FRAMES;
        for (LONG i = 0; i < diff; i++) {
            UINT32 idx = (start + (UINT32)i) % (UINT32)LIGHTEQ_FLAT_RING_FRAMES;
            in_l[(size_t)i] = shared->samples[(size_t)idx * 2];
            in_r[(size_t)i] = shared->samples[(size_t)idx * 2 + 1];
        }
        last_seq += diff;
        resampler.process(in_l.data(), in_r.data(), (size_t)diff, out);
        return true;
    }
};

// Stereo mix source: the flat tap, with the loopback only while the tap is broken.
struct StereoSource {
    FlatTap flat;
    WasapiCapture loopback;
    bool has_flat = false;
    bool loopback_open = false;
    FlatFallback fallback;
    std::vector<float> loop_buf;

    bool open(bool use_eq, std::string* err)
    {
        fallback.start(GetTickCount64());
        if (use_eq) {
            // Post-EQ stereo mix: the default output loopback carries the APO equalizer.
            has_flat = false;
            loopback_open = loopback.open(true, err);
            return loopback_open;
        }
        has_flat = flat.open();
        // An idle tap may also be a stale file, so listen to the loopback from the start.
        if (!has_flat || !flat.active()) {
            loopback_open = loopback.open(true, err);
            return loopback_open;
        }
        return true;
    }

    void close_loopback()
    {
        loopback.close();
        loopback_open = false;
    }

    void close()
    {
        close_loopback();
        flat.close();
    }

    HANDLE wait_handle() const { return loopback_open ? loopback.wait_handle() : nullptr; }

    HRESULT poll(std::vector<float>& out)
    {
        if (!has_flat)
            return loopback.poll(out);
        ULONGLONG now = GetTickCount64();
        if (flat.poll(out)) {
            fallback.flat_advanced(now);
            if (loopback_open)
                close_loopback();
            return S_OK;
        }
        if (!loopback_open) {
            if (!fallback.should_open(now))
                return S_OK;
            std::string ignored;
            loopback_open = loopback.open(true, &ignored);
            if (!loopback_open) {
                close_loopback();
                fallback.open_failed(now);
                return S_OK;
            }
        }
        loop_buf.clear();
        HRESULT hr = loopback.poll(loop_buf);
        if (FAILED(hr)) {
            if (fallback.use_loopback)
                return hr;
            // It was only listening, so losing it must not end the recording.
            close_loopback();
            fallback.open_failed(now);
            return S_OK;
        }
        fallback.loopback_heard(now, buffer_peak(loop_buf));
        if (fallback.use_loopback)
            out.insert(out.end(), loop_buf.begin(), loop_buf.end());
        return S_OK;
    }
};

static HRESULT write_pcm_sample(IMFSinkWriter* writer, DWORD stream,
                                const int16_t* pcm, UINT32 frames, LONGLONG start_frame)
{
    DWORD bytes = frames * 2 * (DWORD)sizeof(int16_t);
    IMFMediaBuffer* buffer = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    if (FAILED(hr))
        return hr;
    BYTE* dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (FAILED(hr)) {
        buffer->Release();
        return hr;
    }
    std::memcpy(dst, pcm, bytes);
    buffer->Unlock();
    buffer->SetCurrentLength(bytes);

    IMFSample* sample = nullptr;
    hr = MFCreateSample(&sample);
    if (FAILED(hr)) {
        buffer->Release();
        return hr;
    }
    sample->AddBuffer(buffer);
    sample->SetSampleTime(start_frame * 10000000LL / kOutRate);
    sample->SetSampleDuration((LONGLONG)frames * 10000000LL / kOutRate);
    hr = writer->WriteSample(stream, sample);
    sample->Release();
    buffer->Release();
    return hr;
}

static std::string mf_init_error(const char* stage, HRESULT hr)
{
    char buf[320];
    snprintf(buf, sizeof(buf),
             "Could not initialize audio encoder: %s failed (HRESULT 0x%08lX). "
             "On Windows N/KN, install the Media Feature Pack.",
             stage, (unsigned long)hr);
    return buf;
}

static HRESULT write_video_frame(IMFSinkWriter* writer, DWORD stream, LONGLONG index)
{
    const UINT32 bytes = (UINT32)(kMp4Width * kMp4Height * 4);
    IMFMediaBuffer* buffer = nullptr;
    IMFSample* sample = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    BYTE* dst = nullptr;
    if (SUCCEEDED(hr))
        hr = buffer->Lock(&dst, nullptr, nullptr);
    if (SUCCEEDED(hr)) {
        std::memset(dst, 0, bytes); // black RGB32 frame
        buffer->Unlock();
        buffer->SetCurrentLength(bytes);
    }
    if (SUCCEEDED(hr))
        hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) {
        sample->AddBuffer(buffer);
        sample->SetSampleTime(index * 10000000LL / kMp4Fps);
        sample->SetSampleDuration(10000000LL / kMp4Fps);
        hr = writer->WriteSample(stream, sample);
    }
    if (sample)
        sample->Release();
    if (buffer)
        buffer->Release();
    return hr;
}

static void record_thread(int source, bool stereo_eq, bool mp4)
{
    std::string err;
    HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool com_init = SUCCEEDED(com_hr);
    HRESULT mf_hr = MFStartup(MF_VERSION);
    bool mf_init = SUCCEEDED(mf_hr);

    WasapiCapture mic;
    StereoSource stereo;
    ProcessCapture app_cap;
    IMFAttributes* attrs = nullptr;
    IMFMediaType* out_type = nullptr;
    IMFMediaType* in_type = nullptr;
    IMFMediaType* video_out_type = nullptr;
    IMFMediaType* video_in_type = nullptr;
    IMFSinkWriter* writer = nullptr;
    DWORD audio_stream = 0;
    DWORD video_stream = 0;
    std::wstring out_path;
    bool started = false;
    bool ok = true;

    bool use_mic = (source == RECORDER_SOURCE_MIC || source == RECORDER_SOURCE_BOTH);
    bool use_stereo = (source == RECORDER_SOURCE_STEREO || source == RECORDER_SOURCE_BOTH);
    std::wstring app_target;
    {
        std::lock_guard<std::mutex> lock(g_target_mutex);
        app_target = g_app_exe;
    }
    bool use_app = !app_target.empty();
    if (use_app)
        use_stereo = false; // the selected application replaces the global stereo mix

    if (!mf_init) {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "Media Foundation is not available (HRESULT 0x%08lX). "
                 "On Windows N/KN, install the Media Feature Pack.",
                 (unsigned long)mf_hr);
        err = buf;
        ok = false;
    }
    if (ok && use_mic && !mic.open(false, &err))
        ok = false;
    if (ok && use_stereo && !stereo.open(stereo_eq, &err))
        ok = false;
    if (ok && use_app) {
        DWORD pid = 0;
        if (!resolve_app_pid(app_target, &pid))
            err = "The selected application is not playing audio";
        else if (!app_cap.open(pid, &err))
            ok = false;
        if (!err.empty())
            ok = false;
    }

    if (ok) {
        std::wstring folder = save_folder_wide();
        out_path = make_recording_path(folder, mp4);
        HRESULT hr = MFCreateAttributes(&attrs, 1);
        if (FAILED(hr))
            err = mf_init_error("creating encoder attributes", hr);
        else if (FAILED(hr = attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE,
                                            mp4 ? MFTranscodeContainerType_MPEG4
                                                : MFTranscodeContainerType_MP3)))
            err = mf_init_error("setting container type", hr);
        if (err.empty()) {
            hr = MFCreateSinkWriterFromURL(out_path.c_str(), nullptr, attrs, &writer);
            if (FAILED(hr))
                err = mf_init_error("creating sink writer", hr);
        }
        if (err.empty()) {
            hr = MFCreateMediaType(&out_type);
            if (FAILED(hr))
                err = mf_init_error("creating output media type", hr);
        }
        if (err.empty()) {
            out_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            out_type->SetGUID(MF_MT_SUBTYPE, mp4 ? MFAudioFormat_AAC : MFAudioFormat_MP3);
            out_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            out_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kOutRate);
            out_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000);
            if (mp4)
                out_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            hr = writer->AddStream(out_type, &audio_stream);
            if (FAILED(hr))
                err = mf_init_error("adding audio stream", hr);
        }
        if (err.empty()) {
            hr = MFCreateMediaType(&in_type);
            if (FAILED(hr))
                err = mf_init_error("creating input media type", hr);
        }
        if (err.empty()) {
            in_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            in_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            in_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            in_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kOutRate);
            in_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            in_type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            in_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kOutRate * 4);
            hr = writer->SetInputMediaType(audio_stream, in_type, nullptr);
            if (FAILED(hr))
                err = mf_init_error("setting PCM input type", hr);
        }
        if (err.empty() && mp4) {
            hr = MFCreateMediaType(&video_out_type);
            if (FAILED(hr))
                err = mf_init_error("creating video output type", hr);
            else {
                video_out_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                video_out_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
                video_out_type->SetUINT32(MF_MT_AVG_BITRATE, 200000);
                video_out_type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
                MFSetAttributeSize(video_out_type, MF_MT_FRAME_SIZE, kMp4Width, kMp4Height);
                MFSetAttributeRatio(video_out_type, MF_MT_FRAME_RATE, kMp4Fps, 1);
                MFSetAttributeRatio(video_out_type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
                hr = writer->AddStream(video_out_type, &video_stream);
                if (FAILED(hr))
                    err = mf_init_error("adding video stream", hr);
            }
        }
        if (err.empty() && mp4) {
            hr = MFCreateMediaType(&video_in_type);
            if (FAILED(hr))
                err = mf_init_error("creating video input type", hr);
            else {
                video_in_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                video_in_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
                video_in_type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
                video_in_type->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)(kMp4Width * 4));
                MFSetAttributeSize(video_in_type, MF_MT_FRAME_SIZE, kMp4Width, kMp4Height);
                MFSetAttributeRatio(video_in_type, MF_MT_FRAME_RATE, kMp4Fps, 1);
                MFSetAttributeRatio(video_in_type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
                hr = writer->SetInputMediaType(video_stream, video_in_type, nullptr);
                if (FAILED(hr))
                    err = mf_init_error("setting video input type", hr);
            }
        }
        if (err.empty()) {
            hr = writer->BeginWriting();
            if (FAILED(hr))
                err = mf_init_error("starting encoder", hr);
        }
        if (err.empty() && mp4) {
            hr = write_video_frame(writer, video_stream, 0);
            if (FAILED(hr))
                err = mf_init_error("writing video frame", hr);
        }
        ok = err.empty();
    }

    if (ok) {
        clear_visualizer();
        started = true;
        g_init_ok.store(true);
        SetEvent(g_init_event);
    } else {
        set_error(err);
        g_init_ok.store(false);
        SetEvent(g_init_event);
    }

    if (started) {
        std::vector<float> mic_buf, stereo_buf;
        std::vector<int16_t> pending;
        pending.reserve((size_t)kFramesPerChunk * 2 * 2);
        LONGLONG frames_written = 0;
        LONGLONG video_frames = mp4 ? 1 : 0;
        ULONGLONG last_bar = GetTickCount64();
        float peak_l = 0.0f, peak_r = 0.0f;
        bool both_sources = use_mic && use_stereo;
        bool start_auto = g_auto_level.load() && both_sources;
        float mic_gain = start_auto ? 1.0f : g_manual_mic_gain.load();
        float stereo_gain = start_auto ? 1.0f : g_manual_stereo_gain.load();
        float mic_env = 0.0f, stereo_env = 0.0f;
        bool write_failed = false;

        while (!g_stop.load()) {
            if (g_paused.load()) {
                HRESULT poll_hr = S_OK;
                if (use_mic) {
                    poll_hr = mic.poll(mic_buf);
                    mic_buf.clear();
                }
                if (SUCCEEDED(poll_hr) && use_stereo) {
                    poll_hr = stereo.poll(stereo_buf);
                    stereo_buf.clear();
                }
                if (SUCCEEDED(poll_hr) && use_app) {
                    poll_hr = app_cap.poll(stereo_buf);
                    stereo_buf.clear();
                }
                if (FAILED(poll_hr)) {
                    set_error("Audio device disconnected");
                    break;
                }
                g_peak_l.store(0.0f);
                g_peak_r.store(0.0f);
                peak_l = 0.0f;
                peak_r = 0.0f;
                Sleep(10);
                continue;
            }
            HRESULT poll_hr = S_OK;
            if (use_mic)
                poll_hr = mic.poll(mic_buf);
            if (SUCCEEDED(poll_hr) && use_stereo)
                poll_hr = stereo.poll(stereo_buf);
            if (SUCCEEDED(poll_hr) && use_app)
                poll_hr = app_cap.poll(stereo_buf);
            if (FAILED(poll_hr)) {
                set_error("Audio device disconnected");
                break;
            }

            size_t fm = mic_buf.size() / 2;
            size_t fs = stereo_buf.size() / 2;
            size_t take = 0;
            if (use_mic && use_stereo) {
                if (fm > 0 && fs > 0)
                    take = std::min(fm, fs);
                else
                    take = std::max(fm, fs);
            } else {
                take = std::max(fm, fs);
            }
            if (take > (size_t)kFramesPerChunk)
                take = (size_t)kFramesPerChunk;

            if (take > 0) {
                bool auto_now = g_auto_level.load() && both_sources;
                float applied_mic_gain = mic_gain;
                float applied_stereo_gain = stereo_gain;
                if (auto_now) {
                    stereo_gain = 1.0f;
                    applied_stereo_gain = 1.0f;
                    double mic_sq = 0.0, stereo_sq = 0.0;
                    size_t mic_n = 0, stereo_n = 0;
                    for (size_t i = 0; i < take; i++) {
                        if (use_mic && i < fm) {
                            float ml = mic_buf[2 * i];
                            float mr = mic_buf[2 * i + 1];
                            mic_sq += (double)ml * ml + (double)mr * mr;
                            mic_n += 2;
                        }
                        if ((use_stereo || use_app) && i < fs) {
                            float sl = stereo_buf[2 * i];
                            float sr = stereo_buf[2 * i + 1];
                            stereo_sq += (double)sl * sl + (double)sr * sr;
                            stereo_n += 2;
                        }
                    }
                    float mic_rms = mic_n ? (float)std::sqrt(mic_sq / (double)mic_n) : 0.0f;
                    float stereo_rms = stereo_n ? (float)std::sqrt(stereo_sq / (double)stereo_n) : 0.0f;
                    float dt = (float)take / (float)kOutRate;
                    float env_alpha = 1.0f - std::exp(-dt / 0.30f);
                    mic_env += (mic_rms - mic_env) * env_alpha;
                    stereo_env += (stereo_rms - stereo_env) * env_alpha;

                    // Keep the stereo mix as the reference and balance only the microphone.
                    float fast_down = 1.0f - std::exp(-dt / 0.05f);
                    float slow_up = 1.0f - std::exp(-dt / 0.35f);
                    if (mic_env > 0.0003f && stereo_env > 0.0015f) {
                        float desired = stereo_env / mic_env;
                        if (desired < 0.2f) desired = 0.2f;
                        if (desired > 8.0f) desired = 8.0f;
                        float alpha = desired < mic_gain ? fast_down : slow_up;
                        mic_gain += (desired - mic_gain) * alpha;
                    } else {
                        mic_gain += (1.0f - mic_gain) * slow_up;
                    }

                    // Instant RMS limiter: never let the mic jump above the music level.
                    if (mic_rms > 0.002f && stereo_env > 0.002f) {
                        float limit = stereo_env / mic_rms;
                        if (applied_mic_gain > limit) {
                            applied_mic_gain = limit;
                            if (mic_gain > limit)
                                mic_gain += (limit - mic_gain) * fast_down;
                        }
                    }
                } else {
                    mic_gain = g_manual_mic_gain.load();
                    stereo_gain = g_manual_stereo_gain.load();
                    applied_mic_gain = mic_gain;
                    applied_stereo_gain = stereo_gain;
                }
                for (size_t i = 0; i < take; i++) {
                    float l = 0.0f, r = 0.0f;
                    if (use_mic && i < fm) {
                        l += mic_buf[2 * i] * applied_mic_gain;
                        r += mic_buf[2 * i + 1] * applied_mic_gain;
                    }
                    if ((use_stereo || use_app) && i < fs) {
                        l += stereo_buf[2 * i] * applied_stereo_gain;
                        r += stereo_buf[2 * i + 1] * applied_stereo_gain;
                    }
                    if (both_sources) {
                        l *= 0.8f;
                        r *= 0.8f;
                    }
                    l = std::max(-1.0f, std::min(1.0f, l));
                    r = std::max(-1.0f, std::min(1.0f, r));
                    float al = std::fabs(l);
                    float ar = std::fabs(r);
                    if (al > peak_l) peak_l = al;
                    if (ar > peak_r) peak_r = ar;
                    pending.push_back((int16_t)std::lround(l * 32767.0f));
                    pending.push_back((int16_t)std::lround(r * 32767.0f));
                }
                if (fm > 0) {
                    size_t used = std::min(fm, take);
                    mic_buf.erase(mic_buf.begin(), mic_buf.begin() + used * 2);
                }
                if (fs > 0) {
                    size_t used = std::min(fs, take);
                    stereo_buf.erase(stereo_buf.begin(), stereo_buf.begin() + used * 2);
                }
            }

            while (pending.size() >= (size_t)kFramesPerChunk * 2) {
                HRESULT hr = write_pcm_sample(writer, audio_stream, pending.data(),
                                              kFramesPerChunk, frames_written);
                if (FAILED(hr)) {
                    write_failed = true;
                    set_error("Could not write recording");
                    break;
                }
                frames_written += kFramesPerChunk;
                pending.erase(pending.begin(), pending.begin() + (size_t)kFramesPerChunk * 2);
                if (mp4) {
                    while (video_frames * kOutRate < frames_written * kMp4Fps) {
                        if (FAILED(write_video_frame(writer, video_stream, video_frames))) {
                            write_failed = true;
                            set_error("Could not write recording");
                            break;
                        }
                        video_frames++;
                    }
                }
                if (write_failed)
                    break;
            }
            if (write_failed)
                break;

            ULONGLONG now = GetTickCount64();
            if (now - last_bar >= 33) {
                g_peak_l.store(peak_l);
                g_peak_r.store(peak_r);
                push_visualizer_bar(std::max(peak_l, peak_r));
                peak_l *= 0.45f;
                peak_r *= 0.45f;
                last_bar = now;
            }
            HANDLE waits[2] = {};
            DWORD wait_count = 0;
            if (use_stereo) {
                if (HANDLE h = stereo.wait_handle())
                    waits[wait_count++] = h;
            }
            if (use_app) {
                if (HANDLE h = app_cap.wait_handle())
                    waits[wait_count++] = h;
            }
            if (wait_count == 1)
                WaitForSingleObject(waits[0], 10);
            else if (wait_count == 2)
                WaitForMultipleObjects(2, waits, FALSE, 10);
            else
                Sleep(10);
        }

        if (!pending.empty()) {
            UINT32 frames = (UINT32)(pending.size() / 2);
            if (FAILED(write_pcm_sample(writer, audio_stream, pending.data(), frames, frames_written)))
                set_error("Could not write recording");
            frames_written += frames;
        }
        if (mp4 && !write_failed) {
            while (video_frames * kOutRate < frames_written * kMp4Fps) {
                if (FAILED(write_video_frame(writer, video_stream, video_frames))) {
                    write_failed = true;
                    set_error("Could not write recording");
                    break;
                }
                video_frames++;
            }
        }
        if (FAILED(writer->Finalize())) {
            set_error_if_empty("Could not finalize recording");
        } else {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_last_file = out_path; // keep any earlier write error; recorder_start clears it
        }
        g_peak_l.store(0.0f);
        g_peak_r.store(0.0f);
    }

    if (video_in_type) video_in_type->Release();
    if (video_out_type) video_out_type->Release();
    if (in_type) in_type->Release();
    if (out_type) out_type->Release();
    if (writer) writer->Release();
    if (attrs) attrs->Release();
    mic.close();
    stereo.close();
    app_cap.close();
    if (mf_init)
        MFShutdown();
    if (com_init)
        CoUninitialize();
    g_recording.store(false);
}

bool recorder_start(int source, bool auto_level, bool stereo_eq, bool mp4)
{
    if (g_recording.load())
        return false;
    if (g_thread.joinable())
        g_thread.join();
    if (source < RECORDER_SOURCE_MIC || source > RECORDER_SOURCE_BOTH)
        source = RECORDER_SOURCE_STEREO;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_error.clear();
    }
    g_stop.store(false);
    g_paused.store(false);
    g_pause_started.store(0);
    g_paused_total_ms.store(0);
    g_auto_level.store(auto_level);
    g_init_ok.store(false);
    g_init_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_init_event) {
        set_error("Could not initialize recorder");
        return false;
    }
    g_thread = std::thread(record_thread, source, stereo_eq, mp4);
    DWORD wr = WaitForSingleObject(g_init_event, 5000);
    CloseHandle(g_init_event);
    g_init_event = nullptr;
    if (wr != WAIT_OBJECT_0 || !g_init_ok.load()) {
        g_stop.store(true);
        if (g_thread.joinable())
            g_thread.join();
        set_error_if_empty("Recorder did not start");
        return false;
    }
    g_start_ms = GetTickCount64();
    g_recording.store(true);
    return true;
}

void recorder_set_auto_level(bool enabled)
{
    g_auto_level.store(enabled);
}

void recorder_set_manual_gains(float mic_db, float stereo_db)
{
    g_manual_mic_gain.store(std::pow(10.0f, mic_db / 20.0f));
    g_manual_stereo_gain.store(std::pow(10.0f, stereo_db / 20.0f));
}

void recorder_stop()
{
    g_paused.store(false);
    if (!g_thread.joinable()) {
        g_recording.store(false);
        return;
    }
    g_stop.store(true);
    g_thread.join();
    g_recording.store(false);
}

void recorder_pause()
{
    if (!g_recording.load() || g_paused.load())
        return;
    g_pause_started.store(GetTickCount64());
    g_paused.store(true);
}

void recorder_resume()
{
    if (!g_paused.load())
        return;
    ULONGLONG now = GetTickCount64();
    ULONGLONG started = g_pause_started.load();
    if (now > started)
        g_paused_total_ms.fetch_add(now - started);
    g_paused.store(false);
}

bool recorder_is_recording()
{
    return g_recording.load();
}

bool recorder_is_paused()
{
    return g_paused.load() && g_recording.load();
}

double recorder_elapsed_seconds()
{
    if (!g_recording.load())
        return 0.0;
    ULONGLONG now = GetTickCount64();
    ULONGLONG paused_total = g_paused_total_ms.load();
    if (g_paused.load()) {
        ULONGLONG started = g_pause_started.load();
        if (started > g_start_ms)
            now = started;
    }
    ULONGLONG active = now > g_start_ms + paused_total ? now - g_start_ms - paused_total : 0;
    return (double)active / 1000.0;
}

void recorder_get_visualizer(RecorderVisualizer* out)
{
    if (!out)
        return;
    out->peak_l = g_peak_l.load();
    out->peak_r = g_peak_r.load();
    out->bar_count = kBars;
    std::lock_guard<std::mutex> lock(g_vis_mutex);
    for (int i = 0; i < kBars; i++)
        out->bars[i] = g_bars[(g_bar_pos + i) % kBars];
}

std::string recorder_last_file()
{
    std::lock_guard<std::mutex> lock(g_state_mutex);
    return wide_to_utf8(g_last_file);
}

std::string recorder_save_folder()
{
    return wide_to_utf8(save_folder_wide());
}

std::wstring recorder_save_folder_wide()
{
    return save_folder_wide();
}

std::string recorder_last_error()
{
    std::lock_guard<std::mutex> lock(g_state_mutex);
    return g_error;
}

bool recorder_list_apps(std::vector<RecorderAppInfo>* out)
{
    if (!out)
        return false;
    out->clear();
    std::vector<SessionApp> apps;
    if (!enumerate_output_sessions(&apps))
        return false;
    for (const SessionApp& a : apps) {
        RecorderAppInfo info;
        info.exe = wide_to_utf8(a.exe);
        info.name = exe_display_name(a.exe);
        if (!info.name.empty())
            out->push_back(info);
    }
    return true;
}

void recorder_set_app_target(const std::string& exe, const std::string& name)
{
    std::lock_guard<std::mutex> lock(g_target_mutex);
    g_app_exe = utf8_to_wide(exe);
    g_app_name = utf8_to_wide(name);
}

std::string recorder_app_exe()
{
    std::lock_guard<std::mutex> lock(g_target_mutex);
    return wide_to_utf8(g_app_exe);
}

std::string recorder_app_name()
{
    std::lock_guard<std::mutex> lock(g_target_mutex);
    return wide_to_utf8(g_app_name);
}
