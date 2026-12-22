#include "accessibility.h"

#include <uiautomation.h>
#include <wrl/client.h>
#include <wrl/implements.h>

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

// UI Automation calls arrive on the window thread (ProviderOptions_UseComThreading, and that
// thread is a single-threaded apartment), so this file needs no locks.
static const ProviderOptions kOptions = (ProviderOptions)(
    ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);

static HWND g_hwnd = nullptr;
static AccHost g_host = {};
static ComPtr<IRawElementProviderFragmentRoot> g_root;
static std::vector<AccControl> g_last;
static int g_last_focus = 0;

static BSTR bstr(const std::string& text)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    BSTR out = SysAllocStringLen(nullptr, (UINT)n);
    if (out)
        MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out, n);
    return out;
}

static void set_bool(VARIANT* v, bool value)
{
    v->vt = VT_BOOL;
    v->boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
}

static HRESULT make_item(int id, IRawElementProviderFragment** out);

class AccItem : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRawElementProviderSimple,
                                    IRawElementProviderFragment, IInvokeProvider,
                                    IToggleProvider, IRangeValueProvider> {
public:
    explicit AccItem(int id) : id_(id) {}

    // IRawElementProviderSimple
    IFACEMETHODIMP get_ProviderOptions(ProviderOptions* out) override
    {
        *out = kOptions;
        return S_OK;
    }
    IFACEMETHODIMP GetPatternProvider(PATTERNID pattern, IUnknown** out) override
    {
        *out = nullptr;
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        if ((pattern == UIA_InvokePatternId && c.role == AccRole::Button) ||
            (pattern == UIA_TogglePatternId && c.role == AccRole::Toggle) ||
            (pattern == UIA_RangeValuePatternId && c.role == AccRole::Slider)) {
            *out = static_cast<IRawElementProviderSimple*>(this);
            AddRef();
        }
        return S_OK;
    }
    IFACEMETHODIMP GetPropertyValue(PROPERTYID property, VARIANT* out) override
    {
        VariantInit(out);
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        switch (property) {
        case UIA_NamePropertyId:
            out->vt = VT_BSTR;
            out->bstrVal = bstr(c.name);
            break;
        case UIA_AutomationIdPropertyId:
            out->vt = VT_BSTR;
            out->bstrVal = bstr(c.key);
            break;
        case UIA_ControlTypePropertyId:
            out->vt = VT_I4;
            out->lVal = c.role == AccRole::Button   ? UIA_ButtonControlTypeId
                        : c.role == AccRole::Toggle ? UIA_CheckBoxControlTypeId
                        : c.role == AccRole::Slider ? UIA_SliderControlTypeId
                                                    : UIA_TextControlTypeId;
            break;
        case UIA_IsEnabledPropertyId:
            set_bool(out, c.enabled);
            break;
        case UIA_IsKeyboardFocusablePropertyId:
            set_bool(out, acc_focusable(c));
            break;
        case UIA_HasKeyboardFocusPropertyId:
            set_bool(out, g_host.focused() == id_);
            break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId:
            set_bool(out, true);
            break;
        }
        return S_OK;
    }
    IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override
    {
        *out = nullptr;
        return S_OK;
    }

    // IRawElementProviderFragment
    IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** out) override
    {
        *out = nullptr;
        if (direction == NavigateDirection_Parent)
            return g_root ? g_root.CopyTo(__uuidof(IRawElementProviderFragment), (void**)out)
                          : UIA_E_ELEMENTNOTAVAILABLE;
        if (direction != NavigateDirection_NextSibling &&
            direction != NavigateDirection_PreviousSibling)
            return S_OK;
        const std::vector<AccControl> all = g_host.controls();
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].id != id_)
                continue;
            if (direction == NavigateDirection_NextSibling)
                return i + 1 < all.size() ? make_item(all[i + 1].id, out) : S_OK;
            return i > 0 ? make_item(all[i - 1].id, out) : S_OK;
        }
        return UIA_E_ELEMENTNOTAVAILABLE;
    }
    IFACEMETHODIMP GetRuntimeId(SAFEARRAY** out) override
    {
        *out = SafeArrayCreateVector(VT_I4, 0, 2);
        if (!*out)
            return E_OUTOFMEMORY;
        int parts[2] = { UiaAppendRuntimeId, id_ };
        for (LONG i = 0; i < 2; i++)
            SafeArrayPutElement(*out, &i, &parts[i]);
        return S_OK;
    }
    IFACEMETHODIMP get_BoundingRectangle(UiaRect* out) override
    {
        *out = {};
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        const float k = g_host.scale();
        POINT origin = { 0, 0 };
        ClientToScreen(g_hwnd, &origin);
        out->left = origin.x + c.l * k;
        out->top = origin.y + c.t * k;
        out->width = (c.r - c.l) * k;
        out->height = (c.b - c.t) * k;
        return S_OK;
    }
    IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** out) override
    {
        *out = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override
    {
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (!acc_focusable(c))
            return UIA_E_INVALIDOPERATION;
        g_host.focus(g_hwnd, id_);
        return S_OK;
    }
    IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** out) override
    {
        return g_root ? g_root.CopyTo(out) : UIA_E_ELEMENTNOTAVAILABLE;
    }

    // IInvokeProvider and IToggleProvider
    IFACEMETHODIMP Invoke() override { return activate(); }
    IFACEMETHODIMP Toggle() override { return activate(); }
    IFACEMETHODIMP get_ToggleState(ToggleState* out) override
    {
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        *out = c.on ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }

    // IRangeValueProvider
    IFACEMETHODIMP SetValue(double value) override
    {
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (!c.enabled)
            return UIA_E_ELEMENTNOTENABLED;
        if (!(value >= c.min && value <= c.max))
            return E_INVALIDARG;
        g_host.set_value(g_hwnd, id_, value);
        return S_OK;
    }
    IFACEMETHODIMP get_Value(double* out) override { return number(out, &AccControl::value); }
    IFACEMETHODIMP get_Maximum(double* out) override { return number(out, &AccControl::max); }
    IFACEMETHODIMP get_Minimum(double* out) override { return number(out, &AccControl::min); }
    IFACEMETHODIMP get_SmallChange(double* out) override { return number(out, &AccControl::step); }
    IFACEMETHODIMP get_LargeChange(double* out) override
    {
        HRESULT hr = number(out, &AccControl::step);
        *out *= 10.0;
        return hr;
    }
    IFACEMETHODIMP get_IsReadOnly(BOOL* out) override
    {
        AccControl c;
        *out = !(read(&c) && c.enabled);
        return S_OK;
    }

private:
    bool read(AccControl* out) const
    {
        const std::vector<AccControl> all = g_host.controls();
        const AccControl* c = IsWindow(g_hwnd) ? acc_find(all, id_) : nullptr;
        if (c)
            *out = *c;
        return c != nullptr;
    }
    HRESULT number(double* out, double AccControl::*field) const
    {
        *out = 0.0;
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        *out = c.*field;
        return S_OK;
    }
    HRESULT activate()
    {
        AccControl c;
        if (!read(&c))
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (!c.enabled)
            return UIA_E_ELEMENTNOTENABLED;
        g_host.activate(g_hwnd, id_);
        return S_OK;
    }

    int id_;
};

static HRESULT make_item(int id, IRawElementProviderFragment** out)
{
    ComPtr<AccItem> item = Make<AccItem>(id);
    return item ? item.CopyTo(out) : E_OUTOFMEMORY;
}

class AccRoot : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IRawElementProviderSimple,
                                    IRawElementProviderFragment, IRawElementProviderFragmentRoot> {
public:
    IFACEMETHODIMP get_ProviderOptions(ProviderOptions* out) override
    {
        *out = kOptions;
        return S_OK;
    }
    IFACEMETHODIMP GetPatternProvider(PATTERNID, IUnknown** out) override
    {
        *out = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP GetPropertyValue(PROPERTYID, VARIANT* out) override
    {
        VariantInit(out); // Windows supplies the window's own properties
        return S_OK;
    }
    IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple** out) override
    {
        return UiaHostProviderFromHwnd(g_hwnd, out);
    }
    IFACEMETHODIMP Navigate(NavigateDirection direction, IRawElementProviderFragment** out) override
    {
        *out = nullptr;
        const std::vector<AccControl> all = g_host.controls();
        if (all.empty())
            return S_OK;
        if (direction == NavigateDirection_FirstChild)
            return make_item(all.front().id, out);
        if (direction == NavigateDirection_LastChild)
            return make_item(all.back().id, out);
        return S_OK;
    }
    IFACEMETHODIMP GetRuntimeId(SAFEARRAY** out) override
    {
        *out = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP get_BoundingRectangle(UiaRect* out) override
    {
        *out = {};
        return S_OK;
    }
    IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY** out) override
    {
        *out = nullptr;
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override { return S_OK; }
    IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot** out) override
    {
        *out = this;
        AddRef();
        return S_OK;
    }
    IFACEMETHODIMP ElementProviderFromPoint(double x, double y,
                                            IRawElementProviderFragment** out) override
    {
        *out = nullptr;
        POINT p = { (LONG)x, (LONG)y };
        ScreenToClient(g_hwnd, &p);
        const float k = g_host.scale();
        const std::vector<AccControl> all = g_host.controls();
        // Later controls are drawn on top of earlier ones.
        for (size_t i = all.size(); i-- > 0;) {
            const AccControl& c = all[i];
            if (p.x >= c.l * k && p.x < c.r * k && p.y >= c.t * k && p.y < c.b * k)
                return make_item(c.id, out);
        }
        return S_OK;
    }
    IFACEMETHODIMP GetFocus(IRawElementProviderFragment** out) override
    {
        *out = nullptr;
        const int id = g_host.focused();
        return id ? make_item(id, out) : S_OK;
    }
};

void acc_init(HWND hwnd, const AccHost& host)
{
    g_hwnd = hwnd;
    g_host = host;
}

LRESULT acc_get_object(WPARAM wp, LPARAM lp)
{
    if ((long)lp != (long)UiaRootObjectId)
        return 0;
    if (!g_root) {
        g_root = Make<AccRoot>();
        g_last = g_host.controls();
        g_last_focus = g_host.focused();
    }
    ComPtr<IRawElementProviderSimple> simple;
    if (!g_root || FAILED(g_root.As(&simple)))
        return 0;
    return UiaReturnRawElementProvider(g_hwnd, wp, lp, simple.Get());
}

static void raise_number(int id, PROPERTYID property, VARTYPE type, double before, double after)
{
    ComPtr<IRawElementProviderFragment> item;
    ComPtr<IRawElementProviderSimple> simple;
    if (FAILED(make_item(id, &item)) || FAILED(item.As(&simple)))
        return;
    VARIANT a, b;
    VariantInit(&a);
    VariantInit(&b);
    a.vt = b.vt = type;
    if (type == VT_I4) {
        a.lVal = (LONG)before;
        b.lVal = (LONG)after;
    } else {
        a.dblVal = before;
        b.dblVal = after;
    }
    UiaRaiseAutomationPropertyChangedEvent(simple.Get(), property, a, b);
}

void acc_sync()
{
    if (!g_root || !UiaClientsAreListening())
        return;
    std::vector<AccControl> now = g_host.controls();
    bool same = now.size() == g_last.size();
    for (size_t i = 0; same && i < now.size(); i++)
        same = now[i].id == g_last[i].id;
    if (!same) {
        ComPtr<IRawElementProviderSimple> simple;
        if (SUCCEEDED(g_root.As(&simple)))
            UiaRaiseStructureChangedEvent(simple.Get(), StructureChangeType_ChildrenInvalidated,
                                          nullptr, 0);
    } else {
        for (size_t i = 0; i < now.size(); i++) {
            if (now[i].role == AccRole::Slider && now[i].value != g_last[i].value)
                raise_number(now[i].id, UIA_RangeValueValuePropertyId, VT_R8, g_last[i].value,
                             now[i].value);
            if (now[i].role == AccRole::Toggle && now[i].on != g_last[i].on)
                raise_number(now[i].id, UIA_ToggleToggleStatePropertyId, VT_I4, g_last[i].on,
                             now[i].on);
        }
    }
    g_last.swap(now);

    const int focus = g_host.focused();
    if (focus != g_last_focus && focus) {
        ComPtr<IRawElementProviderFragment> item;
        ComPtr<IRawElementProviderSimple> simple;
        if (SUCCEEDED(make_item(focus, &item)) && SUCCEEDED(item.As(&simple)))
            UiaRaiseAutomationEvent(simple.Get(), UIA_AutomationFocusChangedEventId);
    }
    g_last_focus = focus;
}

void acc_shutdown()
{
    if (!g_root)
        return;
    UiaReturnRawElementProvider(g_hwnd, 0, 0, nullptr);
    ComPtr<IRawElementProviderSimple> simple;
    if (SUCCEEDED(g_root.As(&simple)))
        UiaDisconnectProvider(simple.Get());
    g_root.Reset();
}
