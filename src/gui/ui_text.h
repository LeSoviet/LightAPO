#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

// Draws UTF-16 text with DirectWrite grayscale antialiasing into an existing
// GDI memory DC. Falls back to GDI only when DirectWrite is unavailable.
bool ui_text_draw(HDC dc, const std::wstring& text, const RECT& rect, UINT flags,
                  HFONT font, COLORREF color);

// Optional paint clip (DC coordinates): texts fully outside it are skipped
// entirely (no layout, no rasterization). Set per WM_PAINT, cleared after.
void ui_text_set_clip(const RECT* clip);
