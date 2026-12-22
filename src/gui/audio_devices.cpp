#define NOMINMAX
#include "audio_devices.h"
#include "policy_config.h"

#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <devicetopology.h>
#include <devpkey.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// PKEY_AudioEndpoint_GUID
static const PROPERTYKEY kEndpointGuid = {
    { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 4
};

static std::wstring device_string(IMMDevice* device, const PROPERTYKEY& key)
{
    std::wstring text;
    ComPtr<IPropertyStore> store;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (device && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) &&
        SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR && value.pwszVal)
        text = value.pwszVal;
    PropVariantClear(&value);
    return text;
}

static ComPtr<IMMDevice> default_device(EDataFlow flow)
{
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDevice> device;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))))
        all->GetDefaultAudioEndpoint(flow, eConsole, &device);
    return device;
}

std::wstring default_output_guid()
{
    return device_string(default_device(eRender).Get(), kEndpointGuid);
}

static ComPtr<IAudioEndpointVolume> g_output_volume; // of the default output, kept while it does not change

static IAudioEndpointVolume* output_endpoint()
{
    if (!g_output_volume) {
        const ComPtr<IMMDevice> device = default_device(eRender);
        if (device)
            device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &g_output_volume);
    }
    return g_output_volume.Get();
}

void output_changed()
{
    g_output_volume.Reset();
}

bool output_volume(float* volume)
{
    IAudioEndpointVolume* v = output_endpoint();
    if (v && SUCCEEDED(v->GetMasterVolumeLevelScalar(volume)))
        return true;
    output_changed(); // the device is gone
    *volume = -1.0f;
    return false;
}

bool output_set_volume(float volume)
{
    IAudioEndpointVolume* v = output_endpoint();
    return v && SUCCEEDED(v->SetMasterVolumeLevelScalar(volume, nullptr));
}

// ---- Lists of devices ----

static std::string to_utf8(const std::wstring& s)
{
    std::string out(WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], (int)out.size(), nullptr, nullptr);
    return out;
}

static std::wstring device_id(IMMDevice* device)
{
    LPWSTR id = nullptr;
    std::wstring out;
    if (device && SUCCEEDED(device->GetId(&id)) && id)
        out = id;
    CoTaskMemFree(id);
    return out;
}

static std::vector<ComPtr<IMMDevice>> devices(EDataFlow flow, DWORD states)
{
    std::vector<ComPtr<IMMDevice>> out;
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDeviceCollection> list;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) ||
        FAILED(all->EnumAudioEndpoints(flow, states, &list)) || FAILED(list->GetCount(&count)))
        return out;
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> device;
        if (SUCCEEDED(list->Item(i, &device)))
            out.push_back(device);
    }
    return out;
}

OutputInfo default_output()
{
    OutputInfo out;
    const ComPtr<IMMDevice> device = default_device(eRender);
    const auto policy = policy_config();
    WAVEFORMATEX* w = nullptr;
    if (!device)
        return out;
    out.name = to_utf8(device_string(device.Get(), PKEY_Device_FriendlyName));
    if (policy && SUCCEEDED(policy->GetDeviceFormat(device_id(device.Get()).c_str(), 0, &w)) && w) {
        out.sample_rate = (int)w->nSamplesPerSec;
        out.bits = w->wBitsPerSample;
        out.channels = w->nChannels;
        if (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE && w->cbSize >= 22 && ((WAVEFORMATEXTENSIBLE*)w)->Samples.wValidBitsPerSample)
            out.bits = ((WAVEFORMATEXTENSIBLE*)w)->Samples.wValidBitsPerSample;
        CoTaskMemFree(w);
    }
    return out;
}

std::vector<MicDevice> microphones()
{
    std::vector<MicDevice> out;
    const std::wstring chosen = device_id(default_device(eCapture).Get());
    for (const auto& device : devices(eCapture, DEVICE_STATE_ACTIVE)) {
        const std::wstring id = device_id(device.Get());
        out.push_back({ id, to_utf8(device_string(device.Get(), PKEY_Device_FriendlyName)), id == chosen });
    }
    return out;
}

static unsigned form_factor(IMMDevice* device)
{
    unsigned form = UnknownFormFactor;
    ComPtr<IPropertyStore> store;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) &&
        SUCCEEDED(store->GetValue(PKEY_AudioEndpoint_FormFactor, &value)) && value.vt == VT_UI4)
        form = value.ulVal;
    PropVariantClear(&value);
    return form;
}

static unsigned role_of(unsigned form, bool input, DWORD channels)
{
    if (input)
        return form == LineLevel ? ROLE_LINE_IN : ROLE_MICROPHONE;
    if (form == Headphones || form == Headset)
        return ROLE_HEADPHONES;
    switch (channels) { // each connector of a 5.1 or 7.1 output has its own
    case SPEAKER_FRONT_CENTER | SPEAKER_LOW_FREQUENCY: return ROLE_CENTER;
    case SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT: return ROLE_REAR;
    case SPEAKER_SIDE_LEFT | SPEAKER_SIDE_RIGHT: return ROLE_SIDE;
    default: return ROLE_SPEAKERS;
    }
}

static void add_connectors(IMMDevice* device, bool input, std::vector<Jack>* out)
{
    ComPtr<IDeviceTopology> topology;
    ComPtr<IConnector> own, card;
    ComPtr<IPart> part;
    ComPtr<IKsJackDescription> jacks;
    ComPtr<IKsJackDescription2> more;
    UINT count = 0;
    if (FAILED(device->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, &topology)) || FAILED(topology->GetConnector(0, &own)) ||
        FAILED(own->GetConnectedTo(&card)) || FAILED(card.As(&part)) || FAILED(part->Activate(CLSCTX_ALL, IID_PPV_ARGS(&jacks))) ||
        FAILED(jacks->GetJackCount(&count)))
        return;
    part->Activate(CLSCTX_ALL, IID_PPV_ARGS(&more));
    const unsigned form = form_factor(device);
    for (UINT i = 0; i < count; i++) {
        KSJACK_DESCRIPTION jack = {};
        KSJACK_DESCRIPTION2 extra = {};
        if (FAILED(jacks->GetJackDescription(i, &jack)) || (jack.PortConnection != ePortConnJack && jack.PortConnection != ePortConnBothIntegratedAndJack))
            continue; // built into the device
        switch (jack.ConnectionType) {
        case eConnType3Point5mm: case eConnTypeQuarter: case eConnTypeRCA: case eConnTypeOtherAnalog: case eConnTypeXlrProfessional: case eConnTypeCombination:
            break;
        default:
            continue;
        }
        Jack c;
        c.front = jack.GeoLocation == eGeoLocFront || jack.GeoLocation == eGeoLocTop;
        c.located = c.front || jack.GeoLocation == eGeoLocRear || jack.GeoLocation == eGeoLocRearPanel;
        c.role = role_of(form, input, jack.ChannelMapping);
        c.color = hda_color(jack.Color & 0xFFFFFF);
        c.detects = more && SUCCEEDED(more->GetJackDescription2(i, &extra)) && (extra.JackCapabilities & JACKDESC2_PRESENCE_DETECT_CAPABILITY);
        c.plugged = jack.IsConnected != FALSE;
        out->push_back(c);
    }
}

std::vector<SoundCard> sound_cards()
{
    static const PROPERTYKEY kLink = { DEVPKEY_Device_EnumeratorName.fmtid, DEVPKEY_Device_EnumeratorName.pid };
    std::vector<SoundCard> cards;
    const std::wstring chosen = device_id(default_device(eRender).Get());
    for (EDataFlow flow : { eRender, eCapture }) {
        for (const auto& device : devices(flow, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED)) {
            const std::string name = to_utf8(device_string(device.Get(), PKEY_DeviceInterface_FriendlyName));
            const std::wstring link = device_string(device.Get(), kLink);
            SoundCard* card = nullptr;
            for (SoundCard& c : cards)
                if (c.name == name)
                    card = &c;
            if (!card) {
                cards.push_back(SoundCard());
                card = &cards.back();
                card->name = name;
            }
            if (link == L"USB")
                card->link = CardLink::Usb;
            else if (link.compare(0, 3, L"BTH") == 0)
                card->link = CardLink::Bluetooth;
            else if (link == L"ROOT" || link == L"SWD")
                card->link = CardLink::Virtual;
            else if (form_factor(device.Get()) == DigitalAudioDisplayDevice)
                card->link = CardLink::Screen;
            card->is_default = card->is_default || device_id(device.Get()) == chosen;
            add_connectors(device.Get(), flow == eCapture, &card->connectors);
        }
    }
    return cards;
}

// ---- Changes ----

class DeviceWatch : public IMMNotificationClient {
public:
    HWND hwnd = nullptr;
    UINT message = 0;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override
    {
        const bool known = id == __uuidof(IUnknown) || id == __uuidof(IMMNotificationClient);
        *out = known ? this : nullptr;
        return known ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; } // it lives as long as the app
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return tell(); }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return tell(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return tell(); }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return tell(); }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
    HRESULT tell()
    {
        PostMessageW(hwnd, message, 0, 0);
        return S_OK;
    }
};

void watch_devices(HWND hwnd, UINT message)
{
    static DeviceWatch watch;
    static IMMDeviceEnumerator* all = nullptr; // never released: it must outlive the watch
    watch.hwnd = hwnd;
    watch.message = message;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))))
        all->RegisterEndpointNotificationCallback(&watch);
}
