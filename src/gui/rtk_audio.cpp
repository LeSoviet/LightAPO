#include "rtk_audio.h"
#include "policy_config.h"

#include <windows.h>
#include <objbase.h>
#include <propsys.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

static const GUID kClsidPropSet = {
    0xC6606CA5, 0x2108, 0x4CAF, { 0x8E, 0x52, 0x19, 0x53, 0xF2, 0xDB, 0xF7, 0x16 }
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

// Realtek keeps these two in the properties of the microphone.
static bool read_bool_prop(const std::wstring& mic, const PROPERTYKEY& primary, const PROPERTYKEY& legacy, bool* value)
{
    const auto policy = policy_config();
    if (mic.empty() || !policy)
        return false;
    for (const PROPERTYKEY* key : { &primary, &legacy }) {
        PROPVARIANT pv;
        PropVariantInit(&pv);
        const bool ok = SUCCEEDED(policy->GetPropertyValue(mic.c_str(), 1, key, &pv)) && (pv.vt == VT_UI4 || pv.vt == VT_I4 || pv.vt == VT_BOOL);
        if (ok)
            *value = pv.vt == VT_BOOL ? pv.boolVal != VARIANT_FALSE : pv.ulVal != 0;
        PropVariantClear(&pv);
        if (ok)
            return true;
    }
    return false;
}

static bool write_bool_prop(const std::wstring& mic, const PROPERTYKEY& primary, const PROPERTYKEY& legacy, bool value)
{
    const auto policy = policy_config();
    if (mic.empty() || !policy)
        return false;
    PROPVARIANT pv;
    PropVariantInit(&pv);
    pv.vt = VT_UI4;
    pv.ulVal = value ? 1u : 0u;
    if (FAILED(policy->SetPropertyValue(mic.c_str(), 1, &primary, &pv)) && FAILED(policy->SetPropertyValue(mic.c_str(), 1, &legacy, &pv)))
        return false;
    // Writing this one again, with the same value, makes the driver read the others.
    PROPVARIANT now;
    PropVariantInit(&now);
    if (SUCCEEDED(policy->GetPropertyValue(mic.c_str(), 1, &kPkeyDisableSysFx, &now)) && (now.vt == VT_UI4 || now.vt == VT_I4)) {
        now.vt = VT_UI4;
        policy->SetPropertyValue(mic.c_str(), 1, &kPkeyDisableSysFx, &now);
    }
    PropVariantClear(&now);
    return true;
}

void rtk_audio_init()
{
    if (!g_com_ready) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_com_ready = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    }
}

bool rtk_mic_read_ns(const std::wstring& mic, bool* on)
{
    return read_bool_prop(mic, kPkeyMicNs, kPkeyLegacyMicNs, on);
}

bool rtk_mic_set_ns(const std::wstring& mic, bool on)
{
    return write_bool_prop(mic, kPkeyMicNs, kPkeyLegacyMicNs, on);
}

bool rtk_mic_read_aec(const std::wstring& mic, bool* on)
{
    return read_bool_prop(mic, kPkeyMicAec, kPkeyLegacyMicAec, on);
}

bool rtk_mic_set_aec(const std::wstring& mic, bool on)
{
    return write_bool_prop(mic, kPkeyMicAec, kPkeyLegacyMicAec, on);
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

bool rtk_get_jack_pins(std::vector<Jack>* pins)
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
        Jack pin;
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
                role = role_from_hda_device(cj.def_device);
            if (role > 7)
                continue;
            Jack pin;
            pin.widget = cj.widget;
            pin.located = false;
            pin.role = role;
            pin.color = 0;
            pin.plugged = cj.plugged;
            pin.supported_mask = default_mask_for_widget(cj.widget) | (1u << role);
            pins->push_back(pin);
        }
    }
    std::sort(pins->begin(), pins->end(), [](const Jack& a, const Jack& b) {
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
