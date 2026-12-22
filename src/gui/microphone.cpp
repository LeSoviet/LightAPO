#define NOMINMAX
#include "microphone.h"
#include "policy_config.h"

#include <windows.h>
#include <audioclient.h>
#include <devicetopology.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>
#include <shlwapi.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <set>
#include <thread>

using Microsoft::WRL::ComPtr;

static std::wstring g_id;

void mic_select(const std::wstring& id)
{
    if (id != g_id)
        mic_level_stop();
    g_id = id;
}

const std::wstring& mic_selected()
{
    return g_id;
}

static ComPtr<IMMDevice> open_device(const std::wstring& id)
{
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDevice> device;
    if (!id.empty() && SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))))
        all->GetDevice(id.c_str(), &device);
    return device;
}

template <typename T>
static ComPtr<T> activate(const ComPtr<IMMDevice>& device)
{
    ComPtr<T> out;
    if (device)
        device->Activate(__uuidof(T), CLSCTX_ALL, nullptr, (void**)out.GetAddressOf());
    return out;
}

// ---- Volume ----

bool mic_read_volume(float* scalar, bool* muted)
{
    const auto volume = activate<IAudioEndpointVolume>(open_device(g_id));
    BOOL mute = FALSE;
    if (!volume || FAILED(volume->GetMasterVolumeLevelScalar(scalar)) || FAILED(volume->GetMute(&mute)))
        return false;
    *muted = mute != FALSE;
    return true;
}

bool mic_set_volume(float scalar)
{
    const auto volume = activate<IAudioEndpointVolume>(open_device(g_id));
    return volume && SUCCEEDED(volume->SetMasterVolumeLevelScalar(std::max(0.0f, std::min(1.0f, scalar)), nullptr));
}

bool mic_set_muted(bool muted)
{
    const auto volume = activate<IAudioEndpointVolume>(open_device(g_id));
    return volume && SUCCEEDED(volume->SetMute(muted, nullptr));
}

// ---- What the device may offer ----

// Follows the sound from the microphone into the card until a part answers yes.
static bool find_part(const std::function<bool(IPart*)>& found)
{
    const auto topology = activate<IDeviceTopology>(open_device(g_id));
    ComPtr<IConnector> own, card;
    ComPtr<IPart> first;
    if (!topology || FAILED(topology->GetConnector(0, &own)) || FAILED(own->GetConnectedTo(&card)) || FAILED(card.As(&first)))
        return false;
    std::set<UINT> seen;
    const std::function<bool(IPart*)> walk = [&](IPart* part) {
        UINT id = 0;
        if (FAILED(part->GetLocalId(&id)) || !seen.insert(id).second)
            return false;
        if (found(part))
            return true;
        ComPtr<IPartsList> next;
        UINT count = 0;
        if (FAILED(part->EnumPartsOutgoing(&next)) || !next)
            return false;
        next->GetCount(&count);
        for (UINT i = 0; i < count; i++) {
            ComPtr<IPart> child;
            if (SUCCEEDED(next->GetPart(i, &child)) && walk(child.Get()))
                return true;
        }
        return false;
    };
    return walk(first.Get());
}

static ComPtr<IAudioVolumeLevel> boost_part(float* min_db, float* max_db, float* step_db)
{
    ComPtr<IAudioVolumeLevel> level;
    find_part([&](IPart* part) {
        ComPtr<IAudioVolumeLevel> v;
        UINT channels = 0;
        if (FAILED(part->Activate(CLSCTX_ALL, IID_PPV_ARGS(&v))) || FAILED(v->GetChannelCount(&channels)) || !channels ||
            FAILED(v->GetLevelRange(0, min_db, max_db, step_db)))
            return false;
        LPWSTR name = nullptr;
        part->GetName(&name);
        const bool named = name && StrStrIW(name, L"Boost");
        CoTaskMemFree(name);
        // The normal volume moves in small steps and goes far below 0.
        if (!named && (*min_db < -0.01f || *max_db < 20.0f || *step_db < 5.0f))
            return false;
        level = v;
        return true;
    });
    return level;
}

bool mic_read_boost(float* db, float* min_db, float* max_db, float* step_db)
{
    const auto level = boost_part(min_db, max_db, step_db);
    return level && SUCCEEDED(level->GetLevel(0, db));
}

bool mic_set_boost(float db)
{
    float min_db = 0.0f, max_db = 0.0f, step = 0.0f;
    const auto level = boost_part(&min_db, &max_db, &step);
    return level && SUCCEEDED(level->SetLevelUniform(std::max(min_db, std::min(max_db, db)), nullptr));
}

static ComPtr<IAudioAutoGainControl> agc_part()
{
    ComPtr<IAudioAutoGainControl> agc;
    find_part([&](IPart* part) { return SUCCEEDED(part->Activate(CLSCTX_ALL, IID_PPV_ARGS(&agc))) && agc; });
    return agc;
}

bool mic_read_agc(bool* on)
{
    const auto agc = agc_part();
    BOOL enabled = FALSE;
    if (!agc || FAILED(agc->GetEnabled(&enabled)))
        return false;
    *on = enabled != FALSE;
    return true;
}

bool mic_set_agc(bool on)
{
    const auto agc = agc_part();
    return agc && SUCCEEDED(agc->SetEnabled(on, nullptr));
}

// ---- Format ----

static WAVEFORMATEXTENSIBLE wave_format(const MicFormat& f)
{
    WAVEFORMATEXTENSIBLE w = {};
    w.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    w.Format.nChannels = (WORD)f.channels;
    w.Format.nSamplesPerSec = f.sample_rate;
    w.Format.wBitsPerSample = (WORD)f.container;
    w.Format.nBlockAlign = (WORD)(f.channels * f.container / 8);
    w.Format.nAvgBytesPerSec = f.sample_rate * w.Format.nBlockAlign;
    w.Format.cbSize = sizeof(w) - sizeof(w.Format);
    w.Samples.wValidBitsPerSample = (WORD)f.bits;
    w.dwChannelMask = f.channels == 1 ? SPEAKER_FRONT_CENTER : f.channels == 2 ? KSAUDIO_SPEAKER_STEREO : 0;
    w.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    return w;
}

bool mic_get_format(MicFormat* format)
{
    const auto policy = policy_config();
    WAVEFORMATEX* w = nullptr;
    if (g_id.empty() || !policy || FAILED(policy->GetDeviceFormat(g_id.c_str(), 0, &w)) || !w)
        return false;
    format->channels = w->nChannels;
    format->sample_rate = (int)w->nSamplesPerSec;
    format->container = format->bits = w->wBitsPerSample;
    if (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE && w->cbSize >= 22 && ((WAVEFORMATEXTENSIBLE*)w)->Samples.wValidBitsPerSample)
        format->bits = ((WAVEFORMATEXTENSIBLE*)w)->Samples.wValidBitsPerSample;
    CoTaskMemFree(w);
    return true;
}

bool mic_set_format(const MicFormat& format)
{
    const auto policy = policy_config();
    WAVEFORMATEXTENSIBLE w = wave_format(format);
    return !g_id.empty() && policy && SUCCEEDED(policy->SetDeviceFormat(g_id.c_str(), &w.Format, nullptr));
}

bool mic_reset_format()
{
    const auto policy = policy_config();
    WAVEFORMATEX* w = nullptr;
    if (g_id.empty() || !policy || FAILED(policy->GetDeviceFormat(g_id.c_str(), 1, &w)) || !w)
        return false;
    const bool ok = SUCCEEDED(policy->SetDeviceFormat(g_id.c_str(), w, nullptr));
    CoTaskMemFree(w);
    return ok;
}

std::vector<MicFormat> mic_formats()
{
    std::vector<MicFormat> formats;
    MicFormat now;
    const bool known = mic_get_format(&now);
    const auto client = activate<IAudioClient>(open_device(g_id));
    for (int rate : { 44100, 48000, 96000, 192000 }) {
        for (int bits : { 16, 24 }) {
            for (int container : { bits == 16 ? 16 : 32, 24 }) { // 24 bits travel in 32 or in 24
                MicFormat f = { rate, bits, now.channels, container };
                const WAVEFORMATEXTENSIBLE w = wave_format(f);
                if (container < bits || (bits == 16 && container != 16) || !client ||
                    client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &w.Format, nullptr) != S_OK)
                    continue;
                formats.push_back(f);
                break;
            }
        }
    }
    const auto same = [&](const MicFormat& f) { return f.sample_rate == now.sample_rate && f.bits == now.bits; };
    if (known && std::none_of(formats.begin(), formats.end(), same))
        formats.push_back(now);
    std::sort(formats.begin(), formats.end(), [](const MicFormat& a, const MicFormat& b) {
        return a.sample_rate != b.sample_rate ? a.sample_rate < b.sample_rate : a.bits < b.bits;
    });
    return formats;
}

// ---- Level ----

struct LevelMeter {
    std::atomic<bool> stop{ false };
    std::atomic<float> peak{ 0.0f };
};
static std::shared_ptr<LevelMeter> g_level;

// In its own thread, because some devices take a while to open.
static void measure(const std::shared_ptr<LevelMeter>& level, const std::wstring& id)
{
    const ComPtr<IMMDevice> device = open_device(id);
    const auto client = activate<IAudioClient>(device);
    const auto meter = activate<IAudioMeterInformation>(device);
    WAVEFORMATEX* format = nullptr;
    if (!client || !meter || FAILED(client->GetMixFormat(&format)))
        return;
    const bool ready = SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 0, 0, format, nullptr));
    CoTaskMemFree(format);
    if (!ready || level->stop || FAILED(client->Start()))
        return;
    float peak = 0.0f;
    while (!level->stop && SUCCEEDED(meter->GetPeakValue(&peak))) {
        level->peak = peak;
        Sleep(33);
    }
    client->Stop();
}

void mic_level_start()
{
    if (g_level || g_id.empty())
        return;
    g_level = std::make_shared<LevelMeter>();
    std::thread([level = g_level, id = g_id] {
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            measure(level, id);
            CoUninitialize();
        }
        level->peak = 0.0f;
    }).detach();
}

void mic_level_stop()
{
    if (g_level)
        g_level->stop = true;
    g_level.reset();
}

float mic_level()
{
    return g_level ? g_level->peak.load() : 0.0f;
}
