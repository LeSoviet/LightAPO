#pragma once

#include <windows.h>

// Colors and shape of the interface. Exact values: docs/redesign/palettes.md.
struct Theme {
    COLORREF bg, card, card_border;
    COLORREF text, text2;
    COLORREF accent, on_accent;
    COLORREF control, control_hover, control_pressed, control_border;
    COLORREF thumb, track, grid, column_hover;
    COLORREF green, yellow, red;
    COLORREF mark; // edge of switches, checkboxes and radio buttons: 3:1 contrast or more

    COLORREF card2, control2;          // bottom of the vertical gradient; same as the top when flat
    COLORREF fill, on_fill;            // chosen option, main button
    COLORREF on_green;
    COLORREF peak;                     // peak part of the output meter
    COLORREF disp, disp2;              // background of the curve and the meters
    COLORREF disp_text, disp_text2;
    COLORREF curve;
    COLORREF rec, on_rec;
    COLORREF title, title_text;        // title bar
    COLORREF raise_hi, raise_lo;       // 1 px relief, only when raised
    COLORREF sunk_hi, sunk_lo;
    bool raised;
    bool dark;
    int radius, radius_in;             // logical pixels
    const wchar_t* face;               // nullptr: Segoe UI Variable
};

enum ThemeId { THEME_DARK, THEME_LIGHT, THEME_RETRO, THEME_BLUE, THEME_STUDIO, THEME_PAPER, THEME_STUDIO_BLACK, THEME_COUNT };
enum ThemeTone { TONE_NEUTRAL, TONE_PLUM, TONE_SLATE, TONE_BLACK, TONE_COUNT };
enum ThemeAccent { ACCENT_VIOLET, ACCENT_BLUE, ACCENT_TEAL, ACCENT_ROSE, ACCENT_AMBER, ACCENT_ORANGE, ACCENT_COUNT, ACCENT_WINDOWS = ACCENT_COUNT };

struct ThemeChoice {
    int theme = THEME_DARK;
    int tone = TONE_NEUTRAL;       // Dark only
    int accent = ACCENT_VIOLET;    // Dark and Light only
    bool use_windows_accent = false;
    bool has_windows_accent = false;
    COLORREF windows_accent = 0;
};

extern const char* const kThemeNames[THEME_COUNT];
extern const char* const kToneNames[TONE_COUNT];
extern const char* const kAccentNames[ACCENT_COUNT];

Theme make_theme(const ThemeChoice& choice);
COLORREF mix_color(COLORREF a, COLORREF b, double amount); // 0 = a, 1 = b
double contrast_ratio(COLORREF a, COLORREF b);             // WCAG 2, 1 to 21
