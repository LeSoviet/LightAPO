#pragma once

#include <windows.h>

struct Theme {
    COLORREF bg, card, card_border;
    COLORREF text, text2;
    COLORREF accent, on_accent;
    COLORREF control, control_hover, control_pressed, control_border;
    COLORREF thumb, track, grid, column_hover;
    COLORREF green, yellow, red;
    COLORREF mark; // edge of switches, checkboxes and radio buttons: 3:1 contrast or more
};
