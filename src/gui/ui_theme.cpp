#include "ui_theme.h"

#include <cmath>

const char* const kThemeNames[THEME_COUNT] = { "Dark", "Light", "Retro 98", "Blue 2001", "Studio Gray", "Paper", "Studio Black" };
const char* const kToneNames[TONE_COUNT] = { "Gray", "Plum", "Blue gray", "Black" };
const char* const kAccentNames[ACCENT_COUNT] = { "Violet", "Blue", "Teal", "Rose", "Amber", "Orange" };

static constexpr COLORREF hex(unsigned v)
{
    return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
}

struct Palette {
    unsigned bg, card, card2, control, control2, card_border, mark, text, text2;
    unsigned accent, fill, on_fill;
    unsigned disp, disp2, disp_text, disp_text2, grid, curve;
    unsigned green, on_green, peak, yellow, red, rec, on_rec, title, title_text;
    int radius, radius_in;
    bool dark, raised;
    unsigned raise_hi, raise_lo, sunk_hi, sunk_lo;
    const wchar_t* face;
};

static const Palette kPalettes[THEME_COUNT] = {
    // Dark: the tone and the accent replace the colors that depend on them.
    { 0x202020, 0x2b2b2b, 0x2b2b2b, 0x373737, 0x373737, 0x3d3d3d, 0x8a8a8a, 0xffffff, 0xc8c8c8,
      0xdb9ee5, 0xdb9ee5, 0x151515,
      0x171717, 0x171717, 0xffffff, 0xa8a8a8, 0x2c2c2c, 0xdb9ee5,
      0x6ccb5f, 0x151515, 0x376b31, 0xfce100, 0xff7d86, 0xff7d86, 0x151515, 0x1a1a1a, 0xffffff,
      6, 4, true, false, 0, 0, 0, 0, nullptr },
    // Light
    { 0xeceaf0, 0xfbfafc, 0xfbfafc, 0xffffff, 0xffffff, 0xd5d1dc, 0x857f90, 0x1b1720, 0x5a5463,
      0x8b3a9c, 0x8b3a9c, 0xffffff,
      0xffffff, 0xffffff, 0x1b1720, 0x625c6c, 0xe6e3eb, 0x8b3a9c,
      0x187a42, 0xffffff, 0x8ccfa7, 0xb87900, 0xc3283a, 0xc3283a, 0xffffff, 0xe0dde6, 0x1b1720,
      6, 4, false, false, 0, 0, 0, 0, nullptr },
    // Retro 98
    { 0x262634, 0x4a4a62, 0x35354a, 0x54546d, 0x41415a, 0x14141d, 0xa9a9c0, 0xf4f4f9, 0xd2d2e0,
      0xf0c04a, 0xe8b53a, 0x1a1400,
      0x000000, 0x000000, 0x26e626, 0x62c862, 0x143418, 0x26e626,
      0x1fd01f, 0x151515, 0x0f6e14, 0xeadb2a, 0xff5a42, 0xff9a8a, 0x151515, 0x1a1a48, 0xf6e8b4,
      0, 0, true, true, 0x8f8fac, 0x1b1b27, 0x0a0a10, 0x75759a, L"Tahoma" },
    // Blue 2001
    { 0xcfdcf5, 0xffffff, 0xeeecdf, 0xffffff, 0xdde5f6, 0x8ba6d6, 0x5675b0, 0x0f2148, 0x3c4d74,
      0x1f5fd0, 0x1f5fd0, 0xffffff,
      0x0b1c4c, 0x12367c, 0xeef5ff, 0xb3cbf5, 0x26498f, 0x8fe85a,
      0x5fd63a, 0x151515, 0x2f7a4a, 0xffc928, 0xff7a55, 0xc02c14, 0xffffff, 0x0a50d4, 0xffffff,
      5, 3, false, true, 0xffffff, 0xc4cfe6, 0x06122f, 0x2a4d92, L"Tahoma" },
    // Studio Gray
    { 0xa4a4a4, 0xc2c2c2, 0xc2c2c2, 0xd8d8d8, 0xd8d8d8, 0x848484, 0x4c4c4c, 0x121212, 0x303030,
      0x853600, 0xffad33, 0x1a1000,
      0x262626, 0x262626, 0xf4f4f4, 0xb9b9b9, 0x3d3d3d, 0x5cd0f2,
      0x74d957, 0x151515, 0x3f6e35, 0xf5d848, 0xff6a55, 0xa81c0c, 0xffffff, 0x555555, 0xffffff,
      2, 1, false, false, 0, 0, 0, 0, nullptr },
    // Paper
    { 0xd6d9d8, 0xf3f4f3, 0xf3f4f3, 0xffffff, 0xffffff, 0x1a1a1a, 0x1a1a1a, 0x111111, 0x4a4d4c,
      0xcc3900, 0x111111, 0xffffff,
      0xffffff, 0xffffff, 0x111111, 0x565a58, 0xdfe2e1, 0xcf3a00,
      0x111111, 0xffffff, 0xa9aeac, 0xcf3a00, 0xc4001d, 0xc4001d, 0xffffff, 0x111111, 0xffffff,
      3, 2, false, false, 0, 0, 0, 0, nullptr },
    // Studio Black
    { 0x0c0c0c, 0x1c1c1c, 0x1c1c1c, 0x2b2b2b, 0x2b2b2b, 0x303030, 0x858585, 0xf2f2f2, 0xbcbcbc,
      0xffad33, 0xffad33, 0x1a1000,
      0x050505, 0x050505, 0xf4f4f4, 0xa6a6a6, 0x232323, 0x5cd0f2,
      0x74d957, 0x151515, 0x3f6e35, 0xf5d848, 0xff6a55, 0xff7d6a, 0x151515, 0x000000, 0xf2f2f2,
      2, 1, true, false, 0, 0, 0, 0, nullptr },
};

struct Tone {
    unsigned bg, card, control, card_border, mark, text2, disp, disp_text2, grid, title;
};

static const Tone kTones[TONE_COUNT] = {
    { 0x202020, 0x2b2b2b, 0x373737, 0x3d3d3d, 0x8a8a8a, 0xc8c8c8, 0x171717, 0xa8a8a8, 0x2c2c2c, 0x1a1a1a },
    { 0x1d1824, 0x282131, 0x362d42, 0x3d3349, 0x8f82a1, 0xcbc2d6, 0x130f19, 0xaaa0b8, 0x2a2333, 0x17131d },
    { 0x171c24, 0x212833, 0x2d3643, 0x354050, 0x8090a5, 0xc2ccd9, 0x0e1218, 0x9daabb, 0x222a35, 0x12161c },
    { 0x000000, 0x121212, 0x202020, 0x2e2e2e, 0x7d7d7d, 0xc4c4c4, 0x000000, 0xa0a0a0, 0x1f1f1f, 0x000000 },
};

static const unsigned kAccentsDark[ACCENT_COUNT] = { 0xdb9ee5, 0x7fb8ff, 0x5fd6c4, 0xff9db5, 0xf2bd5c, 0xeda27c };
static const unsigned kAccentsLight[ACCENT_COUNT] = { 0x8b3a9c, 0x1f5fb8, 0x0f6e67, 0xb4325a, 0x8a5000, 0xa3481c };

COLORREF mix_color(COLORREF a, COLORREF b, double amount)
{
    auto mix = [amount](int x, int y) { return (int)std::lround(x + (y - x) * amount); };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)),
               mix(GetBValue(a), GetBValue(b)));
}

static double luminance(COLORREF c)
{
    auto linear = [](int v) {
        const double s = v / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(GetRValue(c)) + 0.7152 * linear(GetGValue(c)) + 0.0722 * linear(GetBValue(c));
}

double contrast_ratio(COLORREF a, COLORREF b)
{
    const double x = luminance(a), y = luminance(b);
    return x > y ? (x + 0.05) / (y + 0.05) : (y + 0.05) / (x + 0.05);
}

static COLORREF text_over(COLORREF c)
{
    const COLORREF ink = RGB(0x15, 0x15, 0x15), white = RGB(255, 255, 255);
    return contrast_ratio(c, white) >= contrast_ratio(c, ink) ? white : ink;
}

// The Windows accent can be any color: move it toward the text until it can be read.
static COLORREF readable_accent(COLORREF c, const Theme& t)
{
    for (int i = 0; i < 40; i++) {
        if (contrast_ratio(c, t.card) >= 4.5 && contrast_ratio(c, t.control) >= 4.5 &&
            contrast_ratio(c, t.disp) >= 4.5 && contrast_ratio(c, t.bg) >= 4.5)
            break;
        c = mix_color(c, t.text, 0.06);
    }
    return c;
}

static int in_range(int v, int count)
{
    return v >= 0 && v < count ? v : 0;
}

Theme make_theme(const ThemeChoice& choice)
{
    const int id = in_range(choice.theme, THEME_COUNT);
    Palette p = kPalettes[id];
    if (id == THEME_DARK) {
        const Tone& o = kTones[in_range(choice.tone, TONE_COUNT)];
        p.bg = o.bg;
        p.card = p.card2 = o.card;
        p.control = p.control2 = o.control;
        p.card_border = o.card_border;
        p.mark = o.mark;
        p.text2 = o.text2;
        p.disp = p.disp2 = o.disp;
        p.disp_text2 = o.disp_text2;
        p.grid = o.grid;
        p.title = o.title;
    }

    Theme t = {};
    t.bg = hex(p.bg);
    t.card = hex(p.card);
    t.card2 = hex(p.card2);
    t.card_border = hex(p.card_border);
    t.text = hex(p.text);
    t.text2 = hex(p.text2);
    t.control = hex(p.control);
    t.control2 = hex(p.control2);
    t.control_border = t.mark = hex(p.mark);
    t.disp = hex(p.disp);
    t.disp2 = hex(p.disp2);
    t.disp_text = hex(p.disp_text);
    t.disp_text2 = hex(p.disp_text2);
    t.grid = hex(p.grid);
    t.green = hex(p.green);
    t.on_green = hex(p.on_green);
    t.peak = hex(p.peak);
    t.yellow = hex(p.yellow);
    t.red = hex(p.red);
    t.rec = hex(p.rec);
    t.on_rec = hex(p.on_rec);
    t.title = hex(p.title);
    t.title_text = hex(p.title_text);
    t.raise_hi = hex(p.raise_hi);
    t.raise_lo = hex(p.raise_lo);
    t.sunk_hi = hex(p.sunk_hi);
    t.sunk_lo = hex(p.sunk_lo);
    t.raised = p.raised;
    t.dark = p.dark;
    t.radius = p.radius;
    t.radius_in = p.radius_in;
    t.face = p.face;

    if (id == THEME_DARK || id == THEME_LIGHT) {
        COLORREF c = hex((id == THEME_DARK ? kAccentsDark : kAccentsLight)[in_range(choice.accent, ACCENT_COUNT)]);
        if (choice.use_windows_accent)
            c = readable_accent(choice.windows_accent, t);
        t.accent = t.fill = t.curve = c;
        t.on_fill = choice.use_windows_accent ? text_over(c) : hex(p.on_fill);
    } else {
        t.accent = hex(p.accent);
        t.fill = hex(p.fill);
        t.on_fill = hex(p.on_fill);
        t.curve = hex(p.curve);
    }
    t.on_accent = text_over(t.accent);

    t.control_hover = mix_color(t.control, t.text, 0.08);
    t.control_pressed = mix_color(t.control, t.text, 0.16);
    t.thumb = t.control;
    t.track = mix_color(t.card, t.text, 0.25);
    t.column_hover = mix_color(t.card, t.text, 0.06);
    return t;
}
