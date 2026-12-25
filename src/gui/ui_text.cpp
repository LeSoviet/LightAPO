#include "ui_text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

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

/* Font/format/layout caches (ported from LightMusic): ui_text_draw is
   called ~120 times per paint at up to 30 fps; creating a text format and
   layout per call dominated GUI paint cost. Keys include every dimension
   that changes the artifact (wrap, alignment, height); width stays out of
   the layout key for no-wrap text with integer origin compensation.
   Format/layout pointers are copied by value at fetch time: callers must
   never hold entry pointers across nested cache calls. */
struct FontDesc {
    std::wstring face;
    float pixel_size = 0.0f;
    int weight = 400;
};
std::unordered_map<HFONT, FontDesc> g_font_descs;

FontDesc font_desc_for(HFONT font)
{
    auto it = g_font_descs.find(font);
    if (it != g_font_descs.end())
        return it->second;
    FontDesc desc;
    LOGFONTW lf{};
    if (GetObjectW(font, sizeof(lf), &lf) != 0) {
        desc.face = lf.lfFaceName;
        desc.pixel_size = std::fabs(static_cast<float>(lf.lfHeight));
        desc.weight = lf.lfWeight;
    }
    g_font_descs.emplace(font, desc);
    return desc;
}

struct FormatKey {
    std::wstring face;
    float pixel_size = 0.0f;
    int weight = 400;
    int horizontal = 0;
    int vertical = 0;
    bool wrap = false;
    bool operator==(const FormatKey& o) const
    {
        return weight == o.weight && pixel_size == o.pixel_size &&
               horizontal == o.horizontal && vertical == o.vertical && wrap == o.wrap &&
               face == o.face;
    }
};
struct FormatKeyHash {
    size_t operator()(const FormatKey& k) const
    {
        size_t h = std::hash<std::wstring>()(k.face);
        auto mix = [&h](size_t v) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); };
        mix(std::hash<float>()(k.pixel_size));
        mix(std::hash<int>()(k.weight));
        mix(std::hash<int>()(k.horizontal));
        mix(std::hash<int>()(k.vertical));
        mix(std::hash<bool>()(k.wrap));
        return h;
    }
};
struct FormatEntry {
    IDWriteTextFormat* format = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
};
std::unordered_map<FormatKey, FormatEntry, FormatKeyHash> g_formats;

FormatEntry get_format_cached(const FontDesc& desc, DWRITE_TEXT_ALIGNMENT horizontal,
                              DWRITE_PARAGRAPH_ALIGNMENT vertical, bool wrap)
{
    FormatKey key;
    key.face = desc.face;
    key.pixel_size = desc.pixel_size;
    key.weight = desc.weight;
    key.horizontal = static_cast<int>(horizontal);
    key.vertical = static_cast<int>(vertical);
    key.wrap = wrap;
    auto it = g_formats.find(key);
    if (it != g_formats.end())
        return it->second;
    IDWriteTextFormat* format = nullptr;
    if (FAILED(g_factory->CreateTextFormat(desc.face.c_str(), nullptr,
                                           static_cast<DWRITE_FONT_WEIGHT>(desc.weight),
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                           desc.pixel_size, L"en-us", &format)) ||
        !format) {
        return FormatEntry{};
    }
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetTextAlignment(horizontal);
    format->SetParagraphAlignment(vertical);
    FormatEntry entry;
    entry.format = format;
    g_factory->CreateEllipsisTrimmingSign(format, &entry.ellipsis);
    g_formats.emplace(std::move(key), entry);
    return entry;
}

struct LayoutKey {
    std::wstring face;
    float pixel_size = 0.0f;
    int weight = 400;
    int horizontal = 0;
    int vertical = 0;
    int width = 0; // 0 when no-wrap (compensated); exact width when wrapping
    int height = 0;
    bool ellipsis = false;
    std::wstring text;
    bool operator==(const LayoutKey& o) const
    {
        return weight == o.weight && pixel_size == o.pixel_size &&
               horizontal == o.horizontal && vertical == o.vertical &&
               width == o.width && height == o.height && ellipsis == o.ellipsis &&
               face == o.face && text == o.text;
    }
};
struct LayoutKeyHash {
    size_t operator()(const LayoutKey& k) const
    {
        size_t h = std::hash<std::wstring>()(k.text);
        auto mix = [&h](size_t v) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); };
        mix(std::hash<std::wstring>()(k.face));
        mix(std::hash<float>()(k.pixel_size));
        mix(std::hash<int>()(k.weight));
        mix(std::hash<int>()(k.horizontal));
        mix(std::hash<int>()(k.vertical));
        mix(std::hash<int>()(k.width));
        mix(std::hash<int>()(k.height));
        mix(std::hash<bool>()(k.ellipsis));
        return h;
    }
};
struct LayoutEntry {
    IDWriteTextLayout* layout = nullptr;
    int rel_left = 0;
    int rel_top = 0;
    int rel_right = 0;
    int rel_bottom = 0;
    int created_width = 0;
};
constexpr size_t kMaxLayoutCache = 2048;
std::unordered_map<LayoutKey, LayoutEntry, LayoutKeyHash> g_layouts;

void evict_some_layouts()
{
    size_t index = 0;
    for (auto it = g_layouts.begin(); it != g_layouts.end();) {
        if ((index++ & 3u) == 0) {
            if (it->second.layout)
                it->second.layout->Release();
            it = g_layouts.erase(it);
        } else {
            ++it;
        }
    }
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

    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL,
                                               BOOL, IUnknown*) override
    {
        return S_OK;
    }

private:
    ULONG references_ = 1;
    IDWriteBitmapRenderTarget* target_;
    IDWriteRenderingParams* params_;
    COLORREF color_;
};

} // namespace

thread_local RECT g_clip_rect{};
thread_local bool g_clip_set = false;

void ui_text_set_clip(const RECT* clip)
{
    g_clip_set = clip != nullptr;
    if (clip)
        g_clip_rect = *clip;
}

bool ui_text_draw(HDC dc, const std::wstring& text, const RECT& rect, UINT flags, HFONT font,
                  COLORREF color)
{
    if (!dc || text.empty() || !font)
        return false;
    if (g_clip_set &&
        (rect.right <= g_clip_rect.left || rect.left >= g_clip_rect.right ||
         rect.bottom <= g_clip_rect.top || rect.top >= g_clip_rect.bottom))
        return true; // fully outside the dirty rect: no layout/raster work

    const FontDesc desc = font_desc_for(font);
    if (desc.pixel_size <= 0.0f || desc.face.empty())
        return false;

    const int layout_w = rect.right - rect.left;
    const int layout_h = rect.bottom - rect.top;
    if (layout_w <= 0 || layout_h <= 0)
        return false;

    if (!ensure_objects())
        return false;

    const DWRITE_TEXT_ALIGNMENT horizontal =
        (flags & DT_CENTER) ? DWRITE_TEXT_ALIGNMENT_CENTER
        : (flags & DT_RIGHT) ? DWRITE_TEXT_ALIGNMENT_TRAILING
                             : DWRITE_TEXT_ALIGNMENT_LEADING;
    const DWRITE_PARAGRAPH_ALIGNMENT vertical =
        (flags & DT_VCENTER) ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                             : DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
    const bool wrap = (flags & DT_WORDBREAK) != 0;
    const bool use_ellipsis = (flags & DT_END_ELLIPSIS) != 0;

    const FormatEntry fmt_entry = get_format_cached(desc, horizontal, vertical, wrap);
    if (!fmt_entry.format)
        return false;
    IDWriteTextFormat* const text_format = fmt_entry.format;
    IDWriteInlineObject* const ellipsis = fmt_entry.ellipsis;

    LayoutKey key;
    key.face = desc.face;
    key.pixel_size = desc.pixel_size;
    key.weight = desc.weight;
    key.horizontal = static_cast<int>(horizontal);
    key.vertical = static_cast<int>(vertical);
    key.width = wrap ? layout_w : 0;
    key.height = layout_h;
    key.ellipsis = use_ellipsis;
    key.text = text;

    auto cached = g_layouts.find(key);
    if (cached == g_layouts.end()) {
        IDWriteTextLayout* layout = nullptr;
        if (FAILED(g_factory->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                               text_format, static_cast<FLOAT>(layout_w),
                                               static_cast<FLOAT>(layout_h), &layout)) ||
            !layout) {
            return false;
        }
        if (use_ellipsis && ellipsis) {
            DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
            layout->SetTrimming(&trimming, ellipsis);
        }
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        LayoutEntry new_entry;
        new_entry.layout = layout;
        new_entry.created_width = layout_w;
        if (metrics.width <= 0.0f || metrics.height <= 0.0f) {
            new_entry.rel_left = 0;
            new_entry.rel_top = 0;
            new_entry.rel_right = layout_w;
            new_entry.rel_bottom = layout_h;
        } else {
            new_entry.rel_left = static_cast<int>(std::floor(metrics.left)) - 3;
            new_entry.rel_top = static_cast<int>(std::floor(metrics.top)) - 3;
            new_entry.rel_right =
                static_cast<int>(std::ceil(metrics.left + metrics.width)) + 3;
            new_entry.rel_bottom =
                static_cast<int>(std::ceil(metrics.top + metrics.height)) + 4;
        }
        if (g_layouts.size() >= kMaxLayoutCache)
            evict_some_layouts();
        cached = g_layouts.emplace(std::move(key), new_entry).first;
    }

    const LayoutEntry& layout_entry = cached->second;
    int draw_left = rect.left;
    if (!wrap) {
        if (horizontal == DWRITE_TEXT_ALIGNMENT_CENTER)
            draw_left += (layout_w - layout_entry.created_width) / 2;
        else if (horizontal == DWRITE_TEXT_ALIGNMENT_TRAILING)
            draw_left += layout_w - layout_entry.created_width;
    }
    const int draw_top = rect.top;

    int box_left = draw_left + layout_entry.rel_left;
    int box_top = draw_top + layout_entry.rel_top;
    int box_right = draw_left + layout_entry.rel_right;
    int box_bottom = draw_top + layout_entry.rel_bottom;

    BITMAP bmp{};
    HGDIOBJ current = GetCurrentObject(dc, OBJ_BITMAP);
    if (current && GetObjectW(current, sizeof(bmp), &bmp) > 0 && bmp.bmWidth > 0 &&
        bmp.bmHeight > 0) {
        box_left = std::max(0, std::min(box_left, static_cast<int>(bmp.bmWidth)));
        box_top = std::max(0, std::min(box_top, static_cast<int>(bmp.bmHeight)));
        box_right = std::max(0, std::min(box_right, static_cast<int>(bmp.bmWidth)));
        box_bottom = std::max(0, std::min(box_bottom, static_cast<int>(bmp.bmHeight)));
    }
    if (box_right <= box_left || box_bottom <= box_top)
        return true;

    const int box_w = box_right - box_left;
    const int box_h = box_bottom - box_top;
    if (!ensure_target(dc, box_w, box_h))
        return false;

    /* No GdiFlush: seed BitBlt, glyph draws and copy-back BitBlt are all GDI
       operations on the same DCs, executed in submission order. */
    HDC target_dc = g_target->GetMemoryDC();
    BitBlt(target_dc, 0, 0, box_w, box_h, dc, box_left, box_top, SRCCOPY);
    BitmapTextRenderer renderer(g_target, g_rendering_params, color);
    layout_entry.layout->Draw(nullptr, &renderer, static_cast<FLOAT>(draw_left - box_left),
                              static_cast<FLOAT>(draw_top - box_top));
    BitBlt(dc, box_left, box_top, box_w, box_h, target_dc, 0, 0, SRCCOPY);
    return true;
}
