#pragma once

#include <windows.h>
#include <mmreg.h>
#include <propsys.h>
#include <wrl/client.h>

// What the sound settings of Windows use to change a device. It is not documented.
struct __declspec(uuid("d39dffb3-3f1b-4341-97c3-e8415128a834")) IPolicyConfigClient : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(LPCWSTR id, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(LPCWSTR id, int kind, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(LPCWSTR id, WAVEFORMATEX* format, WAVEFORMATEX* mix) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(LPCWSTR id, int store, const PROPERTYKEY* key, PROPVARIANT* pv) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(LPCWSTR id, int store, const PROPERTYKEY* key, const PROPVARIANT* pv) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR id, int role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(LPCWSTR id, BOOL visible) = 0;
};

inline Microsoft::WRL::ComPtr<IPolicyConfigClient> policy_config()
{
    static const GUID kClass = { 0xAF099A7C, 0x45D2, 0x4CE6, { 0x93, 0x27, 0xEE, 0xAA, 0xB0, 0x39, 0x54, 0x44 } };
    Microsoft::WRL::ComPtr<IPolicyConfigClient> policy;
    CoCreateInstance(kClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy));
    return policy;
}
