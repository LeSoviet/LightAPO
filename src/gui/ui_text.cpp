#include "ui_text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <initguid.h>
#include <dwrite.h>
#include <dwrite_1.h>

namespace {

IDWriteFactory* g_factory = nullptr;
IDWriteGdiInterop* g_gdi_interop = nullptr;
IDWriteRenderingParams* g_rendering_params = nullptr;
IDWriteBitmapRenderTarget* g_target = nullptr;
int g_target_w = 0;
int g_target_h = 0;

bool ensure_objects()
{
    if (g_factory)
        return true;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&g_factory))) ||
        !g_factory) {
        g_factory = nullptr;
        return false;
    }
    if (FAILED(g_factory->GetGdiInterop(&g_gdi_interop)) || !g_gdi_interop) {
        g_factory->Release();
        g_factory = nullptr;
        g_gdi_interop = nullptr;
        return false;
    }
    g_factory->CreateRenderingParams(&g_rendering_params);
    return true;
}

void release_target()
{
    if (g_target) {
        g_target->Release();
        g_target = nullptr;
    }
    g_target_w = 0;
    g_target_h = 0;
}

bool ensure_target(HDC dc, int width, int height)
{
    if (g_target && g_target_w >= width && g_target_h >= height)
        return true;
    const int old_w = g_target_w;
    const int old_h = g_target_h;
    release_target();

    const int new_w = std::max(width, old_w ? old_w * 2 : 512);
    const int new_h = std::max(height, old_h ? old_h * 2 : 64);
    IDWriteBitmapRenderTarget* target = nullptr;
    if (FAILED(g_gdi_interop->CreateBitmapRenderTarget(dc, static_cast<UINT32>(new_w),
                                                       static_cast<UINT32>(new_h), &target)) ||
        !target) {
        return false;
    }
    target->SetPixelsPerDip(1.0f);

    IDWriteBitmapRenderTarget1* target1 = nullptr;
    if (SUCCEEDED(target->QueryInterface(__uuidof(IDWriteBitmapRenderTarget1),
                                         reinterpret_cast<void**>(&target1))) &&
        target1) {
        target1->SetTextAntialiasMode(DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target1->Release();
    }
    g_target = target;
    g_target_w = new_w;
    g_target_h = new_h;
    return true;
}

class BitmapTextRenderer : public IDWriteTextRenderer {
public:
    BitmapTextRenderer(IDWriteBitmapRenderTarget* target, IDWriteRenderingParams* params,
                       COLORREF color)
        : target_(target), params_(params), color_(color)
    {
    }

    virtual ~BitmapTextRenderer() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
    {
        if (!object)
            return E_POINTER;
        if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, __uuidof(IDWritePixelSnapping)) ||
            IsEqualGUID(riid, __uuidof(IDWriteTextRenderer))) {
            *object = static_cast<IDWriteTextRenderer*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG remaining = --references_;
        if (remaining == 0)
            delete this;
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) override
    {
        if (!disabled)
            return E_POINTER;
        *disabled = FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* transform) override
    {
        return target_->GetCurrentTransform(transform);
    }

    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* pixels_per_dip) override
    {
        if (!pixels_per_dip)
            return E_POINTER;
        *pixels_per_dip = target_->GetPixelsPerDip();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT baseline_x, FLOAT baseline_y,
                                           DWRITE_MEASURING_MODE measuring_mode,
                                           const DWRITE_GLYPH_RUN* glyph_run,
                                           const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override
    {
        return target_->DrawGlyphRun(baseline_x, baseline_y, measuring_mode, glyph_run, params_,
                                     color_, nullptr);
    }

    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*,
                                            IUnknown*) override
    {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT,
                                                const DWRITE_STRIKETHROUGH*, IUnknown*) override
    {
        return S_OK;
    }

    // The "..." of a text that does not fit.
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context, FLOAT x, FLOAT y, IDWriteInlineObject* object,
                                               BOOL sideways, BOOL right_to_left, IUnknown* effect) override
    {
        return object ? object->Draw(context, this, x, y, sideways, right_to_left, effect) : S_OK;
    }

private:
    ULONG references_ = 1;
    IDWriteBitmapRenderTarget* target_;
    IDWriteRenderingParams* params_;
    COLORREF color_;
};

} // namespace

bool ui_text_draw(HDC dc, const std::wstring& text, const RECT& rect, UINT flags, HFONT font,
                  COLORREF color)
{
    if (!dc || text.empty() || !font)
        return false;

    LOGFONTW lf{};
    if (GetObjectW(font, sizeof(lf), &lf) == 0)
        return false;
    const float pixel_size = std::fabs(static_cast<float>(lf.lfHeight));
    if (pixel_size <= 0.0f)
        return false;

    const int layout_w = rect.right - rect.left;
    const int layout_h = rect.bottom - rect.top;
    if (layout_w <= 0 || layout_h <= 0)
        return false;

    if (!ensure_objects())
        return false;

    IDWriteTextFormat* format = nullptr;
    if (FAILED(g_factory->CreateTextFormat(lf.lfFaceName, nullptr,
                                           static_cast<DWRITE_FONT_WEIGHT>(lf.lfWeight),
                                           DWRITE_FONT_STYLE_NORMAL,
                                           DWRITE_FONT_STRETCH_NORMAL, pixel_size, L"en-us",
                                           &format)) ||
        !format) {
        return false;
    }
    format->SetWordWrapping((flags & DT_WORDBREAK) ? DWRITE_WORD_WRAPPING_WRAP
                                                   : DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetTextAlignment((flags & DT_CENTER)   ? DWRITE_TEXT_ALIGNMENT_CENTER
                             : (flags & DT_RIGHT) ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                  : DWRITE_TEXT_ALIGNMENT_LEADING);
    format->SetParagraphAlignment((flags & DT_VCENTER) ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                                                       : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

    IDWriteTextLayout* layout = nullptr;
    if (FAILED(g_factory->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format,
                                           static_cast<FLOAT>(layout_w),
                                           static_cast<FLOAT>(layout_h), &layout)) ||
        !layout) {
        format->Release();
        return false;
    }
    IDWriteInlineObject* ellipsis = nullptr;
    if (flags & DT_END_ELLIPSIS) {
        DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        if (SUCCEEDED(g_factory->CreateEllipsisTrimmingSign(format, &ellipsis)) && ellipsis) {
            layout->SetTrimming(&trimming, ellipsis);
        } else {
            ellipsis = nullptr;
        }
    }
    format->Release();

    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);

    int box_left = rect.left + static_cast<int>(std::floor(metrics.left)) - 3;
    int box_top = rect.top + static_cast<int>(std::floor(metrics.top)) - 3;
    int box_right = rect.left + static_cast<int>(std::ceil(metrics.left + metrics.width)) + 3;
    int box_bottom = rect.top + static_cast<int>(std::ceil(metrics.top + metrics.height)) + 4;
    if (metrics.width <= 0.0f || metrics.height <= 0.0f) {
        box_left = rect.left;
        box_top = rect.top;
        box_right = rect.right;
        box_bottom = rect.bottom;
    }

    BITMAP bmp{};
    HGDIOBJ current = GetCurrentObject(dc, OBJ_BITMAP);
    if (current && GetObjectW(current, sizeof(bmp), &bmp) > 0 && bmp.bmWidth > 0 &&
        bmp.bmHeight > 0) {
        box_left = std::max(0, std::min(box_left, static_cast<int>(bmp.bmWidth)));
        box_top = std::max(0, std::min(box_top, static_cast<int>(bmp.bmHeight)));
        box_right = std::max(0, std::min(box_right, static_cast<int>(bmp.bmWidth)));
        box_bottom = std::max(0, std::min(box_bottom, static_cast<int>(bmp.bmHeight)));
    }
    if (box_right <= box_left || box_bottom <= box_top) {
        layout->Release();
        if (ellipsis)
            ellipsis->Release();
        return true;
    }

    const int box_w = box_right - box_left;
    const int box_h = box_bottom - box_top;
    if (!ensure_target(dc, box_w, box_h)) {
        layout->Release();
        if (ellipsis)
            ellipsis->Release();
        return false;
    }

    GdiFlush();
    HDC target_dc = g_target->GetMemoryDC();
    BitBlt(target_dc, 0, 0, box_w, box_h, dc, box_left, box_top, SRCCOPY);
    BitmapTextRenderer renderer(g_target, g_rendering_params, color);
    layout->Draw(nullptr, &renderer, static_cast<FLOAT>(rect.left - box_left),
                 static_cast<FLOAT>(rect.top - box_top));
    GdiFlush();
    BitBlt(dc, box_left, box_top, box_w, box_h, target_dc, 0, 0, SRCCOPY);
    layout->Release();
    if (ellipsis)
        ellipsis->Release();
    return true;
}
