#include "audio_devices.h"

#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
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
