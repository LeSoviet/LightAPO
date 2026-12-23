#include <windows.h>
#include <Unknwn.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>
#include <audiomediatype.h>
#include <audioenginebaseapo.h>
#if defined(__has_include)
#  if __has_include(<audioengineextensionapo.h>)
#    include <audioengineextensionapo.h>
#    define LIGHTAPO_HAVE_APO_INIT_SYSTEM_EFFECTS_3 1
#  endif
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>

#include "meter_shared.h"

static const GUID kClsid = {
    0x71D47AA9, 0xD7AF, 0x41F5, { 0xAE, 0x25, 0x1C, 0x07, 0x9D, 0xF0, 0xE3, 0x3A }
};

static bool samples_are_zero(const LightEqFlatShared* s)
{
    for (float v : s->samples)
        if (v != 0.0f)
            return false;
    return true;
}

static void pump(IAudioProcessingObjectRT* rt, int blocks)
{
    std::vector<float> data(480 * 2);
    for (int i = 0; i < blocks; i++) {
        std::fill(data.begin(), data.end(), 0.25f);
        APO_CONNECTION_PROPERTY prop = {};
        prop.pBuffer = (UINT_PTR)data.data();
        prop.u32ValidFrameCount = 480;
        prop.u32BufferFlags = BUFFER_VALID;
        prop.u32Signature = APO_CONNECTION_PROPERTY_SIGNATURE;
        APO_CONNECTION_PROPERTY out = prop;
        APO_CONNECTION_PROPERTY* in_list[1] = { &prop };
        APO_CONNECTION_PROPERTY* out_list[1] = { &out };
        rt->APOProcess(1, in_list, 1, out_list);
    }
}

static bool check_flat(bool ok, const char* name)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    return ok;
}

// The pre-EQ tap must hold audio only while a recorder is alive.
static bool test_flat_capture(IAudioProcessingObjectRT* rt, const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE map = file == INVALID_HANDLE_VALUE ? nullptr
        : CreateFileMappingW(file, nullptr, PAGE_READWRITE, 0, sizeof(LightEqFlatShared), nullptr);
    LightEqFlatShared* s = map ? (LightEqFlatShared*)MapViewOfFile(
        map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(LightEqFlatShared)) : nullptr;
    bool ok = check_flat(s != nullptr, "flat.bin is available");
    if (s) {
        pump(rt, 10);
        ok &= check_flat(s->sequence == 0 && samples_are_zero(s), "no capture without a recorder");
        leqf_heartbeat(s);
        pump(rt, 10);
        ok &= check_flat(s->sequence == 4800 && s->samples[0] == 0.25f, "captures while recording");
        InterlockedExchange(&s->recorder_tick, 0);
        Sleep(800);
        ok &= check_flat(samples_are_zero(s), "audio is cleared after recording");
        InterlockedExchange(&s->recorder_tick, (LONG)(GetTickCount() - 5000) | 1);
        pump(rt, 10);
        ok &= check_flat(s->sequence == 4800 && samples_are_zero(s), "stale heartbeat stops capture");
        UnmapViewOfFile(s);
    }
    if (map) CloseHandle(map);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return ok;
}

// Peak, RMS and loudness of a known tone, and the resets asked for by the window.
static bool test_meter(IAudioProcessingObjectRT* rt, const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE map = file == INVALID_HANDLE_VALUE ? nullptr
        : CreateFileMappingW(file, nullptr, PAGE_READWRITE, 0, sizeof(LightEqMeterShared), nullptr);
    LightEqMeterShared* m = map ? (LightEqMeterShared*)MapViewOfFile(
        map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(LightEqMeterShared)) : nullptr;
    bool ok = check_flat(m && m->magic == LIGHTEQ_METER_MAGIC, "meter.bin is available");
    if (m) {
        auto db = [](LONG bits) { return 20.0 * std::log10((double)leqm_bits_to_float(bits) + 1e-12); };
        std::vector<float> data(480 * 2);
        const double amp = std::pow(10.0, -20.0 / 20.0);
        for (int block = 0; block < 500; block++) { // 5 seconds
            for (int i = 0; i < 480; i++)
                data[i * 2] = data[i * 2 + 1] =
                    (float)(amp * std::sin(2.0 * 3.14159265358979323846 * 1000.0 * (block * 480 + i) / 48000.0));
            APO_CONNECTION_PROPERTY prop = {};
            prop.pBuffer = (UINT_PTR)data.data();
            prop.u32ValidFrameCount = 480;
            prop.u32BufferFlags = BUFFER_VALID;
            prop.u32Signature = APO_CONNECTION_PROPERTY_SIGNATURE;
            APO_CONNECTION_PROPERTY out = prop;
            APO_CONNECTION_PROPERTY* in_list[1] = { &prop };
            APO_CONNECTION_PROPERTY* out_list[1] = { &out };
            if (block == 100) {
                InterlockedIncrement(&m->max_reset);
                InterlockedIncrement(&m->lufs_reset);
            }
            rt->APOProcess(1, in_list, 1, out_list);
        }
        const double rms = db(m->rms_l_bits), peak = db(m->max_l_bits);
        const double lufs = leqm_bits_to_float(m->lufs_short_bits), average = leqm_bits_to_float(m->lufs_average_bits);
        printf("     peak %.2f, RMS %.2f, last 3 s %.2f, average %.2f\n", peak, rms, lufs, average);
        ok &= check_flat(std::fabs(peak + 20.0) < 0.1, "peak of a -20 dBFS tone, after a reset");
        ok &= check_flat(std::fabs(rms + 23.01) < 0.1, "RMS of a -20 dBFS tone");
        ok &= check_flat(std::fabs(lufs + 20.0) < 0.1 && std::fabs(average + 20.0) < 0.1, "loudness of a -20 dBFS tone");
        UnmapViewOfFile(m);
    }
    if (map) CloseHandle(map);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return ok;
}

static void write_config(const std::wstring& path, double preamp, double bass, double band_60)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f)
        return;
    fprintf(f, "enabled=1\npreamp_db=%g\nlowshelf_fc=70\nlowshelf_gain_db=%g\ngraphic_eq=20:0,40:0,63:%g,100:0,1000:0,20000:0\n",
            preamp, bass, band_60);
    fclose(f);
}

// Plays a pure tone and returns the largest thing in the output that is not that tone:
// a click shows up here, a smooth change of volume does not.
struct TonePlayer {
    IAudioProcessingObjectRT* rt;
    double freq, amp;
    long long pos = 0;
    double y1 = 0.0, y2 = 0.0;
    double click = 0.0, peak = 0.0;

    void play(int blocks)
    {
        const double w = 2.0 * 3.14159265358979323846 * freq / 48000.0;
        std::vector<float> data(480 * 2);
        click = peak = 0.0;
        for (int b = 0; b < blocks; b++) {
            for (int i = 0; i < 480; i++)
                data[i * 2] = data[i * 2 + 1] = (float)(amp * std::sin(w * (double)(pos + i)));
            APO_CONNECTION_PROPERTY prop = {};
            prop.pBuffer = (UINT_PTR)data.data();
            prop.u32ValidFrameCount = 480;
            prop.u32BufferFlags = BUFFER_VALID;
            prop.u32Signature = APO_CONNECTION_PROPERTY_SIGNATURE;
            APO_CONNECTION_PROPERTY out = prop;
            APO_CONNECTION_PROPERTY* in_list[1] = { &prop };
            APO_CONNECTION_PROPERTY* out_list[1] = { &out };
            rt->APOProcess(1, in_list, 1, out_list);
            for (int i = 0; i < 480; i++, pos++) {
                const double y = data[i * 2];
                click = (std::max)(click, std::fabs(y - 2.0 * std::cos(w) * y1 + y2));
                peak = (std::max)(peak, std::fabs(y));
                y2 = y1;
                y1 = y;
            }
        }
    }
};

static bool test_no_clicks(IAudioProcessingObjectRT* rt, const std::wstring& config)
{
    TonePlayer tone = { rt, 40.0, 0.2 };
    auto change = [&](const char* what, double preamp, double bass, double band) {
        write_config(config, preamp, bass, band);
        Sleep(600); // the watcher looks at the file every 250 ms
        tone.play(100);
        printf("     %s: click %.6f, peak %.3f\n", what, tone.click, tone.peak);
        return tone.click;
    };
    change("start", -6, 0, 0);
    const double preamp = change("preamp from -6 to 0 dB", 0, 0, 0);
    double eq = change("bass and a band up", 0, 6, 6);
    eq = (std::max)(eq, change("bass and a band down", -6, 0, -12));

    // The preamp knob moves without stopping, with audio at its real speed.
    change("quiet again", -20, 0, 0);
    double drag = 0.0;
    for (int i = 0; i < 16; i++) {
        write_config(config, -20.0 + i, 0, 0);
        for (int b = 0; b < 10; b++) {
            Sleep(10);
            tone.play(1);
            drag = (std::max)(drag, tone.click);
        }
    }
    printf("     knob moving: click %.6f\n", drag);

    const double over = change("from quiet to over the maximum", 16, 0, 6);
    double top = tone.peak;
    tone.play(300);
    printf("     over the maximum: click %.6f, peak %.3f\n", tone.click, tone.peak);
    top = (std::max)(top, tone.peak);

    // One volume for each block gave 0.14 and 0.003 here.
    bool ok = check_flat(preamp < 0.002 && drag < 0.002, "no click when the preamp moves");
    ok &= check_flat(eq < 0.002, "no click when the equalizer changes");
    ok &= check_flat(over < 0.01 && tone.click < 0.002, "no clicks when the sound goes over the maximum");
    ok &= check_flat(top <= 1.0, "the output never goes over the maximum");
    return ok;
}

static bool test_init_sizes(IClassFactory* factory, const CLSID& clsid)
{
    bool ok = true;
    auto check_init = [&](const char* name, UINT32 size, BYTE* data) {
        IAudioProcessingObject* apo = nullptr;
        HRESULT hr = factory->CreateInstance(
            nullptr, __uuidof(IAudioProcessingObject), (void**)&apo);
        if (FAILED(hr) || !apo) {
            printf("CreateInstance failed for %s: 0x%08lX\n", name, hr);
            return check_flat(false, name);
        }
        hr = apo->Initialize(size, data);
        apo->Release();
        if (FAILED(hr))
            printf("Initialize failed for %s: 0x%08lX\n", name, hr);
        bool pass = SUCCEEDED(hr);
        ok &= check_flat(pass, name);
        return pass;
    };

    APOInitSystemEffects2 init2 = {};
    init2.APOInit.cbSize = sizeof(init2);
    init2.APOInit.clsid = clsid;
    check_init("Initialize accepts APOInitSystemEffects2", sizeof(init2), (BYTE*)&init2);

#if defined(LIGHTAPO_HAVE_APO_INIT_SYSTEM_EFFECTS_3)
    APOInitSystemEffects3 init3 = {};
    init3.APOInit.cbSize = sizeof(init3);
    init3.APOInit.clsid = clsid;
    check_init("Initialize accepts APOInitSystemEffects3", sizeof(init3), (BYTE*)&init3);
#endif
    return ok;
}

int main(int argc, char** argv)
{
    // Keep the test away from the installed app's data and live audio.
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring base = std::wstring(temp) + L"LightAPO-test-" + std::to_wstring(GetCurrentProcessId());
    const std::wstring data = base + L"\\LightAPO";
    CreateDirectoryW(base.c_str(), nullptr);
    CreateDirectoryW(data.c_str(), nullptr);
    SetEnvironmentVariableW(L"ProgramData", base.c_str());
    (void)argc; (void)argv;
    HMODULE dll = LoadLibraryA("LightAPO.dll");
    if (!dll) { printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    typedef HRESULT (STDAPICALLTYPE *PFN_GetClassObject)(const CLSID&, const IID&, void**);
    PFN_GetClassObject get_class = (PFN_GetClassObject)(void*)GetProcAddress(dll, "DllGetClassObject");
    if (!get_class) { printf("no DllGetClassObject\n"); return 1; }

    IClassFactory* factory = nullptr;
    HRESULT hr = get_class(kClsid, IID_IClassFactory, (void**)&factory);
    printf("GetClassObject: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;

    IAudioProcessingObject* apo = nullptr;
    hr = factory->CreateInstance(nullptr, __uuidof(IAudioProcessingObject), (void**)&apo);
    printf("CreateInstance: 0x%08lX apo=%p\n", hr, apo);
    if (FAILED(hr)) return 1;

    IAudioProcessingObjectConfiguration* cfg = nullptr;
    hr = apo->QueryInterface(__uuidof(IAudioProcessingObjectConfiguration), (void**)&cfg);
    printf("QI config: 0x%08lX\n", hr);
    IAudioProcessingObjectRT* rt = nullptr;
    hr = apo->QueryInterface(__uuidof(IAudioProcessingObjectRT), (void**)&rt);
    printf("QI rt: 0x%08lX\n", hr);
    if (FAILED(hr) || !cfg || !rt) return 1;

    APOInitSystemEffects init = {};
    init.APOInit.cbSize = sizeof(init);
    init.APOInit.clsid = kClsid;
    hr = apo->Initialize(sizeof(init), (BYTE*)&init);
    printf("Initialize: 0x%08lX\n", hr);

    UNCOMPRESSEDAUDIOFORMAT fmt = {};
    fmt.guidFormatType = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    fmt.dwSamplesPerFrame = 2;
    fmt.dwBytesPerSampleContainer = 4;
    fmt.dwValidBitsPerSample = 32;
    fmt.fFramesPerSecond = 48000.0f;
    fmt.dwChannelMask = 3;

    IAudioMediaType* mt = nullptr;
    hr = CreateAudioMediaTypeFromUncompressedAudioFormat(&fmt, &mt);
    printf("CreateAudioMediaType: 0x%08lX mt=%p\n", hr, mt);
    if (FAILED(hr)) return 1;

    const unsigned frames = 96000;
    const unsigned chunk = 480;
    std::vector<float> buf(frames * 2);
    unsigned state = 123456789u;
    for (unsigned i = 0; i < frames * 2; i++) {
        state = state * 1664525u + 1013904223u;
        double noise = ((state >> 8) & 0xFFFF) / 65536.0 * 2.0 - 1.0;
        double t = (double)(i / 2) / 48000.0;
        double tone = 0.15 * std::sin(2.0 * 3.14159265358979323846 * (40.0 + 4000.0 * t) * t);
        buf[i] = (float)(0.05 * noise + tone * 0.25);
    }

    APO_CONNECTION_DESCRIPTOR descIn = {};
    descIn.Type = APO_CONNECTION_BUFFER_TYPE_EXTERNAL;
    descIn.pBuffer = (UINT_PTR)buf.data();
    descIn.u32MaxFrameCount = chunk;
    descIn.pFormat = mt;
    descIn.u32Signature = APO_CONNECTION_DESCRIPTOR_SIGNATURE;
    APO_CONNECTION_DESCRIPTOR descOut = descIn;

    APO_CONNECTION_DESCRIPTOR* descsIn[1] = { &descIn };
    APO_CONNECTION_DESCRIPTOR* descsOut[1] = { &descOut };
    hr = cfg->LockForProcess(1, descsIn, 1, descsOut);
    printf("LockForProcess: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;
    if (argc > 1 && strcmp(argv[1], "reload") == 0) {
        printf("waiting for watcher pending...\n");
        Sleep(1000);
    }

    APO_CONNECTION_PROPERTY propIn = {};
    propIn.pBuffer = (UINT_PTR)buf.data();
    propIn.u32ValidFrameCount = chunk;
    propIn.u32BufferFlags = BUFFER_VALID;
    propIn.u32Signature = APO_CONNECTION_PROPERTY_SIGNATURE;
    APO_CONNECTION_PROPERTY propOut = propIn;
    APO_CONNECTION_PROPERTY* propsIn[1] = { &propIn };
    APO_CONNECTION_PROPERTY* propsOut[1] = { &propOut };

    for (unsigned pos = 0; pos + chunk <= frames; pos += chunk) {
        propIn.pBuffer = (UINT_PTR)(buf.data() + pos * 2);
        propOut.pBuffer = (UINT_PTR)(buf.data() + pos * 2);
        rt->APOProcess(1, propsIn, 1, propsOut);
    }

    FILE* f = fopen("test_com_out.raw", "wb");
    if (f) { fwrite(buf.data(), sizeof(float), buf.size(), f); fclose(f); }

    const bool flat_ok = test_flat_capture(rt, data + L"\\flat.bin");
    const bool meter_ok = test_meter(rt, data + L"\\meter.bin");

    const bool clicks_ok = test_no_clicks(rt, data + L"\\config.txt");

    hr = cfg->UnlockForProcess();
    printf("UnlockForProcess: 0x%08lX\n", hr);
    if (FAILED(hr)) return 1;

    double energy = 0.0;
    for (float v : buf) {
        if (!std::isfinite(v)) { printf("output has NaN/Inf\n"); return 1; }
        energy += (double)v * v;
    }
    printf("output energy: %.6g\n", energy);
    if (energy <= 0.0) { printf("output is silent\n"); return 1; }

    const bool init_sizes_ok = test_init_sizes(factory, kClsid);

    rt->Release();
    cfg->Release();
    apo->Release();
    factory->Release();
    mt->Release();
    FreeLibrary(dll);
    DeleteFileW((data + L"\\flat.bin").c_str());
    DeleteFileW((data + L"\\meter.bin").c_str());
    DeleteFileW((data + L"\\config.txt").c_str());
    RemoveDirectoryW(data.c_str());
    RemoveDirectoryW(base.c_str());
    return (flat_ok && meter_ok && clicks_ok && init_sizes_ok) ? 0 : 1;
}
