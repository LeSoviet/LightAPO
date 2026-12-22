#include <windows.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <devicetopology.h>
#include <audioclient.h>
#include <propsys.h>
#include <propkey.h>
#include <mmreg.h>
#include <ks.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "rtk_audio.h"

#ifndef WAVE_FORMAT_EXTENSIBLE
#define WAVE_FORMAT_EXTENSIBLE 0xFFFE
#endif

static const GUID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E }
};
static const GUID kClsidPropSet = {
    0xC6606CA5, 0x2108, 0x4CAF, { 0x8E, 0x52, 0x19, 0x53, 0xF2, 0xDB, 0xF7, 0x16 }
};
static const GUID kClsidPolicyConfig = {
    0xAF099A7C, 0x45D2, 0x4CE6, { 0x93, 0x27, 0xEE, 0xAA, 0xB0, 0x39, 0x54, 0x44 }
};
static const GUID kSubtypePcm = {
    0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 }
};

static const PROPERTYKEY kPkeyDeviceDesc = {
    { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 2
};
static const PROPERTYKEY kPkeyDeviceFriendlyName = {
    { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14
};
static const PROPERTYKEY kPkeyDeviceInterfaceFriendlyName = {
    { 0xB3F8FA53, 0x0004, 0x438E, { 0x90, 0x03, 0x51, 0xA4, 0x6E, 0x13, 0x9B, 0xFC } }, 6
};
static const PROPERTYKEY kPkeyMicNs = {
    { 0x911DFF54, 0x0B79, 0x4E96, { 0xB3, 0xDE, 0x57, 0x7F, 0x23, 0x5B, 0x61, 0x9B } }, 0
};
static const PROPERTYKEY kPkeyMicAec = {
    { 0x911DFF54, 0x0B79, 0x4E96, { 0xB3, 0xDE, 0x57, 0x7F, 0x23, 0x5B, 0x61, 0x9B } }, 2
};
static const PROPERTYKEY kPkeyLegacyMicNs = {
    { 0x07B93A42, 0xC29C, 0x4DF7, { 0x88, 0x99, 0x64, 0xE4, 0x75, 0x4F, 0x11, 0x9A } }, 0
};
static const PROPERTYKEY kPkeyLegacyMicAec = {
    { 0x07B93A42, 0xC29C, 0x4DF7, { 0x88, 0x99, 0x64, 0xE4, 0x75, 0x4F, 0x11, 0x9A } }, 2
};
static const PROPERTYKEY kPkeyDisableSysFx = {
    { 0x1DA5D803, 0xD492, 0x4EDD, { 0x8C, 0x23, 0xE0, 0xC0, 0xFF, 0xEE, 0x7F, 0x0E } }, 5
};

struct __declspec(uuid("cf743829-4c33-457d-82cb-a00de3308cd5")) IRtkPropSet : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE SetChannelNum(int num) = 0;
    virtual HRESULT STDMETHODCALLTYPE Init(int* ret) = 0;
};

struct __declspec(uuid("b19fa640-2789-4162-972e-17919767f08a")) IRtkPropSet20146 : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE SetMicDisableEffect(ULONG data) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceTypeWidget(ULONG widget, ULONG device_type) = 0;
};

struct __declspec(uuid("b19fa640-2789-4162-972e-17919767f08e")) IRtkPropSet20155 : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE GetJackPinCount(ULONG* count) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetJackPinStatus(ULONG index, ULONG* widget, ULONG* def_device) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetJackPlugStatus(ULONG method, ULONG index, ULONG* plug) = 0;
};

struct __declspec(uuid("22475866-0333-4717-9d93-c1c368002c9c")) IRtkPropSet20163 : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE GetDisableFPJD(ULONG* enable) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDisableFPJD(ULONG enable) = 0;
};

struct __declspec(uuid("88d64301-7aca-4950-a7f2-876cbaa5db87")) IRtkPropSet20179 : public IDispatch {
    virtual HRESULT STDMETHODCALLTYPE GetPBMultistream(ULONG* enable) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPBMultistream(ULONG enable) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRECMultistream(ULONG* enable) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRECMultistream(ULONG enable) = 0;
};

struct __declspec(uuid("d39dffb3-3f1b-4341-97c3-e8415128a834")) IPolicyConfigClient : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(LPCWSTR id, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(LPCWSTR id, int kind, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(LPCWSTR id, WAVEFORMATEX* format, UINT type) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(LPCWSTR id, int store, const PROPERTYKEY* key, PROPVARIANT* pv) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(LPCWSTR id, int store, const PROPERTYKEY* key, const PROPVARIANT* pv) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR id, int role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(LPCWSTR id, BOOL visible) = 0;
};

static std::wstring g_mic_id;
static std::string g_mic_id_utf8;
static bool g_realtek_available = false;
static bool g_com_ready = false;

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

static bool contains_ci(const std::wstring& haystack, const wchar_t* needle)
{
    if (haystack.empty() || !needle || !*needle)
        return false;
    size_t nlen = wcslen(needle);
    if (haystack.size() < nlen)
        return false;
    for (size_t i = 0; i + nlen <= haystack.size(); i++) {
        if (_wcsnicmp(haystack.c_str() + i, needle, nlen) == 0)
            return true;
    }
    return false;
}

static bool prop_store_string(IPropertyStore* store, const PROPERTYKEY& key, std::wstring* out)
{
    if (!store || !out)
        return false;
    PROPVARIANT pv;
    PropVariantInit(&pv);
    bool ok = false;
    if (SUCCEEDED(store->GetValue(key, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
        *out = pv.pwszVal;
        ok = true;
    }
    PropVariantClear(&pv);
    return ok;
}

static bool device_is_realtek(IMMDevice* device, bool* is_stereo_mix)
{
    if (!device)
        return false;
    IPropertyStore* store = nullptr;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &store)) || !store)
        return false;
    std::wstring desc, iface, friendly;
    prop_store_string(store, kPkeyDeviceDesc, &desc);
    prop_store_string(store, kPkeyDeviceInterfaceFriendlyName, &iface);
    prop_store_string(store, kPkeyDeviceFriendlyName, &friendly);
    store->Release();
    if (is_stereo_mix)
        *is_stereo_mix = contains_ci(desc, L"Stereo Mix") || contains_ci(friendly, L"Stereo Mix");
    return contains_ci(desc, L"Realtek") || contains_ci(iface, L"Realtek") || contains_ci(friendly, L"Realtek");
}

static bool find_realtek_mic_endpoint()
{
    g_mic_id.clear();
    g_mic_id_utf8.clear();
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMMDeviceEnumerator), (void**)&en)) || !en)
        return false;

    IMMDevice* picked = nullptr;
    IMMDevice* def = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eCapture, eConsole, &def)) && def) {
        bool mix = false;
        if (device_is_realtek(def, &mix) && !mix)
            picked = def;
        else
            def->Release();
    }
    if (!picked) {
        IMMDeviceCollection* coll = nullptr;
        if (SUCCEEDED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &coll)) && coll) {
            UINT count = 0;
            coll->GetCount(&count);
            IMMDevice* fallback = nullptr;
            for (UINT i = 0; i < count; i++) {
                IMMDevice* d = nullptr;
                if (FAILED(coll->Item(i, &d)) || !d)
                    continue;
                bool mix = false;
                if (device_is_realtek(d, &mix) && !mix) {
                    IPropertyStore* store = nullptr;
                    bool has_mic = false;
                    if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &store)) && store) {
                        std::wstring desc, friendly;
                        prop_store_string(store, kPkeyDeviceDesc, &desc);
                        prop_store_string(store, kPkeyDeviceFriendlyName, &friendly);
                        has_mic = contains_ci(desc, L"Mic") || contains_ci(friendly, L"Mic");
                        store->Release();
                    }
                    if (has_mic) {
                        picked = d;
                        break;
                    }
                    if (!fallback)
                        fallback = d;
                    else
                        d->Release();
                } else {
                    d->Release();
                }
            }
            if (!picked && fallback)
                picked = fallback;
            coll->Release();
        }
    }
    en->Release();
    if (!picked)
        return false;
    LPWSTR id = nullptr;
    if (SUCCEEDED(picked->GetId(&id)) && id) {
        g_mic_id = id;
        g_mic_id_utf8 = wide_to_utf8(g_mic_id);
        CoTaskMemFree(id);
    }
    picked->Release();
    return !g_mic_id.empty();
}

static IMMDevice* open_mic_device()
{
    if (g_mic_id.empty())
        return nullptr;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMMDeviceEnumerator), (void**)&en)) || !en)
        return nullptr;
    IMMDevice* dev = nullptr;
    en->GetDevice(g_mic_id.c_str(), &dev);
    en->Release();
    return dev;
}

struct PropSetHandle {
    IRtkPropSet* obj = nullptr;
    int init_result = 0;

    ~PropSetHandle()
    {
        if (obj)
            obj->Release();
    }
    bool open()
    {
        if (obj)
            return true;
        IRtkPropSet* p = nullptr;
        if (FAILED(CoCreateInstance(kClsidPropSet, nullptr, CLSCTX_INPROC_SERVER,
                                    __uuidof(IRtkPropSet), (void**)&p)) || !p)
            return false;
        p->Init(&init_result);
        obj = p;
        return init_result != 0;
    }
    template <typename T>
    T* query()
    {
        if (!open())
            return nullptr;
        T* out = nullptr;
        if (FAILED(obj->QueryInterface(__uuidof(T), (void**)&out)))
            return nullptr;
        return out;
    }
};

struct PolicyHandle {
    IPolicyConfigClient* obj = nullptr;

    ~PolicyHandle()
    {
        if (obj)
            obj->Release();
    }
    bool open()
    {
        if (obj)
            return true;
        IPolicyConfigClient* p = nullptr;
        if (FAILED(CoCreateInstance(kClsidPolicyConfig, nullptr, CLSCTX_INPROC_SERVER,
                                    __uuidof(IPolicyConfigClient), (void**)&p)) || !p)
            return false;
        obj = p;
        return true;
    }
};

static bool read_bool_prop(const PROPERTYKEY& primary, const PROPERTYKEY& legacy, bool* value)
{
    if (!value || g_mic_id.empty())
        return false;
    PolicyHandle policy;
    if (!policy.open())
        return false;
    const PROPERTYKEY* keys[2] = { &primary, &legacy };
    for (int k = 0; k < 2; k++) {
        PROPVARIANT pv;
        PropVariantInit(&pv);
        HRESULT hr = policy.obj->GetPropertyValue(g_mic_id.c_str(), 1, keys[k], &pv);
        if (SUCCEEDED(hr)) {
            bool ok = false;
            bool v = false;
            if (pv.vt == VT_UI4) { v = pv.ulVal != 0; ok = true; }
            else if (pv.vt == VT_I4) { v = pv.lVal != 0; ok = true; }
            else if (pv.vt == VT_BOOL) { v = pv.boolVal != VARIANT_FALSE; ok = true; }
            PropVariantClear(&pv);
            if (ok) {
                *value = v;
                return true;
            }
        } else {
            PropVariantClear(&pv);
        }
    }
    return false;
}

static void touch_sysfx_notification()
{
    if (g_mic_id.empty())
        return;
    PolicyHandle policy;
    if (!policy.open())
        return;
    PROPVARIANT pv;
    PropVariantInit(&pv);
    if (SUCCEEDED(policy.obj->GetPropertyValue(g_mic_id.c_str(), 1, &kPkeyDisableSysFx, &pv)) &&
        (pv.vt == VT_UI4 || pv.vt == VT_I4)) {
        ULONG val = (pv.vt == VT_UI4) ? pv.ulVal : (ULONG)pv.lVal;
        PropVariantClear(&pv);
        PROPVARIANT set;
        PropVariantInit(&set);
        set.vt = VT_UI4;
        set.ulVal = val;
        policy.obj->SetPropertyValue(g_mic_id.c_str(), 1, &kPkeyDisableSysFx, &set);
    } else {
        PropVariantClear(&pv);
    }
}

static bool write_bool_prop(const PROPERTYKEY& primary, const PROPERTYKEY& legacy, bool value)
{
    if (g_mic_id.empty())
        return false;
    PolicyHandle policy;
    if (!policy.open())
        return false;
    PROPVARIANT pv;
    PropVariantInit(&pv);
    pv.vt = VT_UI4;
    pv.ulVal = value ? 1u : 0u;
    HRESULT hr = policy.obj->SetPropertyValue(g_mic_id.c_str(), 1, &primary, &pv);
    if (FAILED(hr))
        hr = policy.obj->SetPropertyValue(g_mic_id.c_str(), 1, &legacy, &pv);
    if (SUCCEEDED(hr))
        touch_sysfx_notification();
    return SUCCEEDED(hr);
}

struct BoostNode {
    IPart* part = nullptr;
    float min_db = 0.0f;
    float max_db = 0.0f;
    float step_db = 1.0f;
    float left_db = 0.0f;
    float right_db = 0.0f;
    int channels = 1;

    ~BoostNode()
    {
        if (part)
            part->Release();
    }
};

static bool open_boost_node(IMMDevice* device, BoostNode* node)
{
    if (!device || !node)
        return false;
    IDeviceTopology* ep_topo = nullptr;
    if (FAILED(device->Activate(__uuidof(IDeviceTopology), CLSCTX_INPROC_SERVER, nullptr,
                                (void**)&ep_topo)) || !ep_topo)
        return false;
    IConnector* ep_conn = nullptr;
    if (FAILED(ep_topo->GetConnector(0, &ep_conn)) || !ep_conn) {
        ep_topo->Release();
        return false;
    }
    IConnector* hw_conn = nullptr;
    HRESULT hr = ep_conn->GetConnectedTo(&hw_conn);
    ep_conn->Release();
    ep_topo->Release();
    if (FAILED(hr) || !hw_conn)
        return false;
    IPart* hw_part = nullptr;
    hr = hw_conn->QueryInterface(__uuidof(IPart), (void**)&hw_part);
    hw_conn->Release();
    if (FAILED(hr) || !hw_part)
        return false;
    IDeviceTopology* filter_topo = nullptr;
    hr = hw_part->GetTopologyObject(&filter_topo);
    hw_part->Release();
    if (FAILED(hr) || !filter_topo)
        return false;

    UINT count = 0;
    filter_topo->GetSubunitCount(&count);
    for (UINT i = 0; i < count; i++) {
        ISubunit* subunit = nullptr;
        if (FAILED(filter_topo->GetSubunit(i, &subunit)) || !subunit)
            continue;
        IPart* sub = nullptr;
        if (FAILED(subunit->QueryInterface(__uuidof(IPart), (void**)&sub)) || !sub) {
            subunit->Release();
            continue;
        }
        subunit->Release();
        LPWSTR name = nullptr;
        sub->GetName(&name);
        std::wstring sname = name ? name : L"";
        if (name)
            CoTaskMemFree(name);
        IAudioVolumeLevel* vol = nullptr;
        if (FAILED(sub->Activate(CLSCTX_INPROC_SERVER, __uuidof(IAudioVolumeLevel), (void**)&vol)) || !vol) {
            sub->Release();
            continue;
        }
        UINT ch = 0;
        vol->GetChannelCount(&ch);
        float mn = 0.0f, mx = 0.0f, step = 0.0f;
        if (ch > 0)
            vol->GetLevelRange(0, &mn, &mx, &step);
        bool boost_name = contains_ci(sname, L"Boost");
        bool boost_range = (ch > 0 && mn >= -0.01f && mx >= 20.0f && step >= 5.0f);
        if (boost_name || boost_range) {
            node->part = sub;
            node->min_db = mn;
            node->max_db = mx;
            node->step_db = step > 0.0f ? step : 1.0f;
            node->channels = (int)ch;
            if (ch > 0)
                vol->GetLevel(0, &node->left_db);
            node->right_db = node->left_db;
            if (ch > 1)
                vol->GetLevel(1, &node->right_db);
            vol->Release();
            filter_topo->Release();
            return true;
        }
        vol->Release();
        sub->Release();
    }
    filter_topo->Release();
    return false;
}

static bool read_boost(IMMDevice* device, BoostNode* node)
{
    return open_boost_node(device, node);
}

bool rtk_audio_init()
{
    if (!g_com_ready) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (hr == S_OK || hr == S_FALSE || hr == RPC_E_CHANGED_MODE)
            g_com_ready = true;
    }
    find_realtek_mic_endpoint();
    g_realtek_available = !g_mic_id.empty();
    if (!g_realtek_available) {
        PropSetHandle ps;
        g_realtek_available = ps.open();
    }
    return g_realtek_available;
}

const std::string& rtk_mic_endpoint_id()
{
    return g_mic_id_utf8;
}

bool rtk_mic_read_volume(float* scalar, bool* muted)
{
    IMMDevice* dev = open_mic_device();
    if (!dev)
        return false;
    IAudioEndpointVolume* vol = nullptr;
    if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                             (void**)&vol)) || !vol) {
        dev->Release();
        return false;
    }
    bool ok = false;
    if (scalar)
        ok = SUCCEEDED(vol->GetMasterVolumeLevelScalar(scalar));
    if (muted) {
        BOOL m = FALSE;
        if (SUCCEEDED(vol->GetMute(&m))) {
            *muted = m != FALSE;
            ok = true;
        }
    }
    vol->Release();
    dev->Release();
    return ok;
}

bool rtk_mic_set_volume(float scalar)
{
    IMMDevice* dev = open_mic_device();
    if (!dev)
        return false;
    IAudioEndpointVolume* vol = nullptr;
    if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                             (void**)&vol)) || !vol) {
        dev->Release();
        return false;
    }
    if (scalar < 0.0f) scalar = 0.0f;
    if (scalar > 1.0f) scalar = 1.0f;
    HRESULT hr = vol->SetMasterVolumeLevelScalar(scalar, nullptr);
    vol->Release();
    dev->Release();
    return SUCCEEDED(hr);
}

bool rtk_mic_set_muted(bool muted)
{
    IMMDevice* dev = open_mic_device();
    if (!dev)
        return false;
    IAudioEndpointVolume* vol = nullptr;
    if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                             (void**)&vol)) || !vol) {
        dev->Release();
        return false;
    }
    HRESULT hr = vol->SetMute(muted ? TRUE : FALSE, nullptr);
    vol->Release();
    dev->Release();
    return SUCCEEDED(hr);
}

bool rtk_mic_read_boost(float* db, float* min_db, float* max_db, float* step_db)
{
    IMMDevice* dev = open_mic_device();
    if (!dev)
        return false;
    BoostNode node;
    bool ok = read_boost(dev, &node);
    if (ok) {
        if (db) *db = node.left_db;
        if (min_db) *min_db = node.min_db;
        if (max_db) *max_db = node.max_db;
        if (step_db) *step_db = node.step_db > 0.0f ? node.step_db : 1.0f;
    }
    dev->Release();
    return ok;
}

bool rtk_mic_set_boost(float db)
{
    IMMDevice* dev = open_mic_device();
    if (!dev)
        return false;
    BoostNode node;
    if (!read_boost(dev, &node)) {
        dev->Release();
        return false;
    }
    if (db < node.min_db) db = node.min_db;
    if (db > node.max_db) db = node.max_db;
    IAudioVolumeLevel* vol = nullptr;
    HRESULT hr = node.part->Activate(CLSCTX_INPROC_SERVER, __uuidof(IAudioVolumeLevel), (void**)&vol);
    bool ok = false;
    if (SUCCEEDED(hr) && vol) {
        ok = SUCCEEDED(vol->SetLevel(0, db, nullptr));
        if (ok && node.channels > 1)
            vol->SetLevel(1, db, nullptr);
        vol->Release();
    }
    dev->Release();
    return ok;
}

bool rtk_mic_read_ns(bool* on)
{
    return read_bool_prop(kPkeyMicNs, kPkeyLegacyMicNs, on);
}

bool rtk_mic_set_ns(bool on)
{
    return write_bool_prop(kPkeyMicNs, kPkeyLegacyMicNs, on);
}

bool rtk_mic_read_aec(bool* on)
{
    return read_bool_prop(kPkeyMicAec, kPkeyLegacyMicAec, on);
}

bool rtk_mic_set_aec(bool on)
{
    return write_bool_prop(kPkeyMicAec, kPkeyLegacyMicAec, on);
}

static WAVEFORMATEXTENSIBLE make_extensible(int channels, int rate, int bits)
{
    WAVEFORMATEXTENSIBLE wfx;
    memset(&wfx, 0, sizeof(wfx));
    USHORT container_bits = bits > 16 ? 32 : 16;
    wfx.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    wfx.Format.nChannels = (WORD)channels;
    wfx.Format.nSamplesPerSec = (DWORD)rate;
    wfx.Format.wBitsPerSample = container_bits;
    wfx.Format.nBlockAlign = (WORD)(channels * (container_bits / 8));
    wfx.Format.nAvgBytesPerSec = (DWORD)(rate * wfx.Format.nBlockAlign);
    wfx.Format.cbSize = 22;
    wfx.Samples.wValidBitsPerSample = (WORD)bits;
    wfx.dwChannelMask = channels >= 2 ? 3u : 4u;
    wfx.SubFormat = kSubtypePcm;
    return wfx;
}

bool rtk_mic_get_format(RtkCaptureFormat* format)
{
    if (!format || g_mic_id.empty())
        return false;
    PolicyHandle policy;
    if (!policy.open())
        return false;
    WAVEFORMATEX* p = nullptr;
    HRESULT hr = policy.obj->GetDeviceFormat(g_mic_id.c_str(), 0, &p);
    if (FAILED(hr) || !p)
        return false;
    format->channels = p->nChannels;
    format->sample_rate = (int)p->nSamplesPerSec;
    format->bits = p->wBitsPerSample;
    if (p->cbSize >= 22 && p->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        WAVEFORMATEXTENSIBLE* wx = (WAVEFORMATEXTENSIBLE*)p;
        if (wx->Samples.wValidBitsPerSample)
            format->bits = wx->Samples.wValidBitsPerSample;
    }
    CoTaskMemFree(p);
    return true;
}

bool rtk_mic_set_format(const RtkCaptureFormat& format)
{
    if (g_mic_id.empty())
        return false;
    PolicyHandle policy;
    if (!policy.open())
        return false;
    WAVEFORMATEXTENSIBLE wfx = make_extensible(format.channels, format.sample_rate, format.bits);
    HRESULT hr = policy.obj->SetDeviceFormat(g_mic_id.c_str(), (WAVEFORMATEX*)&wfx, 0);
    return SUCCEEDED(hr);
}

bool rtk_mic_reset_format()
{
    if (g_mic_id.empty())
        return false;
    PolicyHandle policy;
    if (!policy.open())
        return false;
    WAVEFORMATEX* p = nullptr;
    HRESULT hr = policy.obj->GetDeviceFormat(g_mic_id.c_str(), 1, &p);
    if (FAILED(hr) || !p)
        return false;
    hr = policy.obj->SetDeviceFormat(g_mic_id.c_str(), p, 0);
    CoTaskMemFree(p);
    return SUCCEEDED(hr);
}

void rtk_mic_list_formats(std::vector<RtkCaptureFormat>* formats)
{
    if (!formats)
        return;
    formats->clear();
    IMMDevice* dev = open_mic_device();
    if (dev) {
        IAudioClient* client = nullptr;
        if (SUCCEEDED(dev->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                                    (void**)&client)) && client) {
            const int rates[] = { 44100, 48000, 96000, 192000 };
            const int bits[] = { 16, 24 };
            for (int rate : rates) {
                for (int b : bits) {
                    WAVEFORMATEXTENSIBLE wfx = make_extensible(2, rate, b);
                    HRESULT hr = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,
                                                           (WAVEFORMATEX*)&wfx, nullptr);
                    if (hr != S_OK && b == 24) {
                        WAVEFORMATEXTENSIBLE packed = wfx;
                        packed.Format.wBitsPerSample = 24;
                        packed.Format.nBlockAlign = (WORD)(2 * 3);
                        packed.Format.nAvgBytesPerSec = (DWORD)(rate * 6);
                        hr = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,
                                                       (WAVEFORMATEX*)&packed, nullptr);
                    }
                    if (hr == S_OK) {
                        RtkCaptureFormat f;
                        f.sample_rate = rate;
                        f.bits = b;
                        f.channels = 2;
                        formats->push_back(f);
                    }
                }
            }
            client->Release();
        }
        dev->Release();
    }
    if (formats->empty()) {
        RtkCaptureFormat current;
        if (rtk_mic_get_format(&current))
            formats->push_back(current);
        else {
            RtkCaptureFormat f;
            formats->push_back(f);
        }
    }
    std::sort(formats->begin(), formats->end(), [](const RtkCaptureFormat& a, const RtkCaptureFormat& b) {
        if (a.sample_rate != b.sample_rate)
            return a.sample_rate < b.sample_rate;
        return a.bits < b.bits;
    });
    formats->erase(std::unique(formats->begin(), formats->end(), [](const RtkCaptureFormat& a, const RtkCaptureFormat& b) {
        return a.sample_rate == b.sample_rate && a.bits == b.bits && a.channels == b.channels;
    }), formats->end());
}

static const wchar_t* kRealtekRegKey = L"Software\\Realtek\\Audio\\RtkAudUService\\General";

static DWORD read_jd_popup()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRealtekRegKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return 1;
    DWORD value = 1, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, L"JDPopup", nullptr, &type, (BYTE*)&value, &size) != ERROR_SUCCESS ||
        type != REG_DWORD)
        value = 1;
    RegCloseKey(key);
    return value;
}

static bool write_jd_popup(DWORD value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRealtekRegKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LONG rc = RegSetValueExW(key, L"JDPopup", 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

bool rtk_popup_disabled()
{
    bool disabled = read_jd_popup() == 0;
    if (disabled)
        return true;
    PropSetHandle ps;
    IRtkPropSet20163* p = ps.query<IRtkPropSet20163>();
    if (p) {
        ULONG v = 0;
        if (SUCCEEDED(p->GetDisableFPJD(&v)) && v != 0)
            disabled = true;
        p->Release();
    }
    return disabled;
}

bool rtk_set_popup_disabled(bool disabled)
{
    bool ok = write_jd_popup(disabled ? 0u : 1u);
    PropSetHandle ps;
    IRtkPropSet20163* p = ps.query<IRtkPropSet20163>();
    if (p) {
        if (SUCCEEDED(p->SetDisableFPJD(disabled ? 1u : 0u)))
            ok = true;
        p->Release();
    }
    return ok;
}

bool rtk_get_recording_separate(bool* separate)
{
    if (!separate)
        return false;
    PropSetHandle ps;
    IRtkPropSet20179* p = ps.query<IRtkPropSet20179>();
    if (!p)
        return false;
    ULONG rec = 0;
    HRESULT hr = p->GetRECMultistream(&rec);
    p->Release();
    if (FAILED(hr))
        return false;
    *separate = rec != 0;
    return true;
}

bool rtk_set_recording_separate(bool separate)
{
    PropSetHandle ps;
    IRtkPropSet20179* p = ps.query<IRtkPropSet20179>();
    if (!p)
        return false;
    HRESULT hr = p->SetRECMultistream(separate ? 1u : 0u);
    p->Release();
    return SUCCEEDED(hr);
}

struct RegPinConfig {
    unsigned widget = 0;
    DWORD cfg = 0;
};

static const wchar_t* kAudioDriverClassPath =
    L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e96c-e325-11ce-bfc1-08002be10318}";

static bool find_realtek_class_sub(std::wstring* out, RtkDriver* driver = nullptr)
{
    HKEY cls = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kAudioDriverClassPath, 0, KEY_READ, &cls) != ERROR_SUCCESS)
        return false;
    bool found = false;
    for (DWORD i = 0;; i++) {
        wchar_t sub[64];
        DWORD len = 64;
        if (RegEnumKeyExW(cls, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY dev = nullptr;
        if (RegOpenKeyExW(cls, sub, 0, KEY_READ, &dev) != ERROR_SUCCESS)
            continue;
        wchar_t desc[256] = {};
        DWORD size = sizeof(desc), type = 0;
        bool match = RegQueryValueExW(dev, L"DriverDesc", nullptr, &type, (BYTE*)desc, &size) == ERROR_SUCCESS &&
                     type == REG_SZ && contains_ci(desc, L"Realtek");
        if (match && driver) {
            wchar_t version[128] = {};
            size = sizeof(version);
            RegGetValueW(dev, nullptr, L"DriverVersion", RRF_RT_REG_SZ, nullptr, version, &size);
            driver->name = wide_to_utf8(desc);
            driver->version = wide_to_utf8(version);
        }
        RegCloseKey(dev);
        if (match) {
            if (out)
                *out = sub;
            found = true;
            break;
        }
    }
    RegCloseKey(cls);
    return found;
}

RtkDriver rtk_driver()
{
    RtkDriver driver;
    find_realtek_class_sub(nullptr, &driver);
    return driver;
}

bool rtk_pin_config_present()
{
    std::wstring realtek_sub;
    if (!find_realtek_class_sub(&realtek_sub))
        return false;
    std::wstring path = std::wstring(kAudioDriverClassPath) + L"\\" + realtek_sub +
                        L"\\PinConfigOverrideVerbs";
    HKEY verbs = nullptr;
    bool present = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ, &verbs) == ERROR_SUCCESS;
    if (verbs)
        RegCloseKey(verbs);
    return present;
}

static bool parse_pin_configs(std::vector<RegPinConfig>* pins)
{
    pins->clear();
    std::wstring realtek_sub;
    if (!find_realtek_class_sub(&realtek_sub))
        return false;

    std::wstring base = std::wstring(kAudioDriverClassPath) + L"\\" + realtek_sub;
    HKEY verbs = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, (base + L"\\PinConfigOverrideVerbs").c_str(), 0,
                      KEY_READ, &verbs) != ERROR_SUCCESS)
        return false;
    DWORD num_verbs = 56;
    DWORD nv = 0, nv_size = sizeof(nv), nv_type = 0;
    if (RegQueryValueExW(verbs, L"NumVerbs", nullptr, &nv_type, (BYTE*)&nv, &nv_size) == ERROR_SUCCESS &&
        nv_type == REG_BINARY)
        num_verbs = nv;
    if (num_verbs > 256)
        num_verbs = 256;

    for (DWORD i = 0; i + 3 < num_verbs; i += 4) {
        DWORD cfg = 0;
        unsigned widget = 0;
        bool ok = true;
        for (DWORD j = 0; j < 4; j++) {
            wchar_t name[16];
            swprintf_s(name, L"%04u", i + j);
            BYTE buf[16] = {};
            DWORD size = sizeof(buf), type = 0;
            if (RegQueryValueExW(verbs, name, nullptr, &type, buf, &size) != ERROR_SUCCESS ||
                type != REG_BINARY || size < 4) {
                ok = false;
                break;
            }
            DWORD verb = buf[0] | ((DWORD)buf[1] << 8) | ((DWORD)buf[2] << 16) | ((DWORD)buf[3] << 24);
            unsigned node = (verb >> 20) & 0xFF;
            unsigned vid = (verb >> 8) & 0xFFF;
            DWORD payload = verb & 0xFF;
            if (j == 0)
                widget = node;
            if (vid < 0x71C || vid > 0x71F) {
                ok = false;
                break;
            }
            cfg |= payload << (8 * (vid - 0x71C));
        }
        if (ok && widget >= 0x10 && widget <= 0x2F) {
            RegPinConfig pc;
            pc.widget = widget;
            pc.cfg = cfg;
            pins->push_back(pc);
        }
    }
    RegCloseKey(verbs);

    return true;
}

static unsigned override_role(unsigned widget)
{
    HKEY cls = nullptr;
    const wchar_t* cls_path =
        L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e96c-e325-11ce-bfc1-08002be10318}";
    unsigned result = 0xFF;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, cls_path, 0, KEY_READ, &cls) != ERROR_SUCCESS)
        return result;
    for (DWORD i = 0;; i++) {
        wchar_t sub[64];
        DWORD len = 64;
        if (RegEnumKeyExW(cls, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY dev = nullptr;
        if (RegOpenKeyExW(cls, sub, 0, KEY_READ, &dev) != ERROR_SUCCESS)
            continue;
        wchar_t desc[256] = {};
        DWORD size = sizeof(desc), type = 0;
        bool match = RegQueryValueExW(dev, L"DriverDesc", nullptr, &type, (BYTE*)desc, &size) == ERROR_SUCCESS &&
                     type == REG_SZ && wcsstr(desc, L"Realtek");
        RegCloseKey(dev);
        if (!match)
            continue;
        std::wstring base = std::wstring(cls_path) + L"\\" + sub + L"\\Settings";
        HKEY settings = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base.c_str(), 0, KEY_READ, &settings) != ERROR_SUCCESS)
            break;
        wchar_t first[128] = {};
        DWORD first_len = 128;
        if (RegEnumKeyExW(settings, 0, first, &first_len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            HKEY drv = nullptr;
            if (RegOpenKeyExW(settings, first, 0, KEY_READ, &drv) == ERROR_SUCCESS) {
                wchar_t vn[16];
                swprintf_s(vn, L"Pin%02x", widget);
                BYTE data[4] = {};
                DWORD dsize = sizeof(data), dtype = 0;
                if (RegQueryValueExW(drv, vn, nullptr, &dtype, data, &dsize) == ERROR_SUCCESS &&
                    (dtype == REG_BINARY || dtype == REG_DWORD) && dsize >= 1 && data[0] <= 7)
                    result = data[0];
                RegCloseKey(drv);
            }
        }
        RegCloseKey(settings);
        break;
    }
    RegCloseKey(cls);
    return result;
}

static unsigned default_mask_for_widget(unsigned widget)
{
    switch (widget) {
    case 0x14: return 0x0015;
    case 0x15: return 0x0021;
    case 0x16: return 0x0041;
    case 0x17: return 0x0081;
    case 0x1A: return 0x00F5;
    default: return 0x00F7;
    }
}

static unsigned role_from_hda_device(unsigned dev)
{
    switch (dev) {
    case 0: return 4;   // Line Out (front speakers)
    case 1: return 4;   // Speaker
    case 2: return 2;   // Headphone
    case 8: return 0;   // Line In
    case 10: return 1;  // Mic In
    default: return 0xFF;
    }
}

bool rtk_get_jack_pins(std::vector<RtkJackPin>* pins)
{
    if (!pins)
        return false;
    pins->clear();
    std::vector<RegPinConfig> configs;
    bool have_configs = parse_pin_configs(&configs);

    struct ComJack {
        unsigned widget;
        unsigned def_device;
        bool plugged;
    };
    std::vector<ComJack> com_jacks;
    {
        PropSetHandle ps;
        IRtkPropSet20155* jp = ps.query<IRtkPropSet20155>();
        if (jp) {
            ULONG count = 0;
            if (SUCCEEDED(jp->GetJackPinCount(&count))) {
                for (ULONG i = 0; i < count; i++) {
                    ULONG widget = 0, def = 0, plug = 0;
                    if (SUCCEEDED(jp->GetJackPinStatus(i, &widget, &def)) &&
                        SUCCEEDED(jp->GetJackPlugStatus(0, i, &plug)))
                        com_jacks.push_back({ (unsigned)widget, (unsigned)def, plug != 0 });
                }
            }
            jp->Release();
        }
    }

    (void)have_configs;
    for (auto& rc : configs) {
        DWORD cfg = rc.cfg;
        unsigned conn = (cfg >> 30) & 3u;
        unsigned location = (cfg >> 24) & 0x3Fu;
        unsigned dev = (cfg >> 20) & 0xFu;
        unsigned color = (cfg >> 12) & 0xFu;
        unsigned assoc = (cfg >> 4) & 0xFu;
        if (conn != 0 || assoc == 0xF)
            continue;
        unsigned panel = location & 0xFu;
        bool front = panel == 2;
        bool back = panel == 1;
        if (!front && !back)
            continue;
        unsigned role = override_role(rc.widget);
        if (role > 7) {
            role = role_from_hda_device(dev);
            if (role > 7)
                continue;
        }
        RtkJackPin pin;
        pin.widget = rc.widget;
        pin.front = front;
        pin.role = role;
        pin.color = color;
        pin.plugged = false;
        for (auto& cj : com_jacks) {
            if (cj.widget == rc.widget) {
                pin.plugged = cj.plugged;
                break;
            }
        }
        pin.supported_mask = default_mask_for_widget(rc.widget);
        pin.supported_mask |= (1u << role);
        pins->push_back(pin);
    }
    if (pins->empty()) {
        // Fallback for drivers without PinConfigOverrideVerbs: use the RtCOM jack list.
        for (const auto& cj : com_jacks) {
            if (cj.widget < 0x10 || cj.widget > 0x2F)
                continue;
            unsigned role = override_role(cj.widget);
            if (role > 7)
                role = cj.def_device <= 7 ? cj.def_device : role_from_hda_device(cj.def_device);
            if (role > 7)
                continue;
            RtkJackPin pin;
            pin.widget = cj.widget;
            pin.located = false;
            pin.role = role;
            pin.color = 0;
            pin.plugged = cj.plugged;
            pin.supported_mask = default_mask_for_widget(cj.widget) | (1u << role);
            pins->push_back(pin);
        }
    }
    std::sort(pins->begin(), pins->end(), [](const RtkJackPin& a, const RtkJackPin& b) {
        if (a.front != b.front)
            return !a.front;
        if (a.color != b.color)
            return a.color < b.color;
        return a.widget < b.widget;
    });
    return !pins->empty();
}

bool rtk_retask_jack(unsigned widget, unsigned role)
{
    PropSetHandle ps;
    IRtkPropSet20146* p = ps.query<IRtkPropSet20146>();
    if (!p)
        return false;
    HRESULT hr = p->SetDeviceTypeWidget(widget, role);
    p->Release();
    return SUCCEEDED(hr);
}
