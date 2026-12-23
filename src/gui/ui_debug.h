#pragma once

#include <windows.h>

// Paint debugging overlay for the custom-drawn windows.
//
// Tracks per-window paint statistics (frames per second, paint duration average
// and max, dirty region size) inside a topmost HUD window, optionally flashes
// every dirty region with a tag-colored overlay so repaint frequency and
// flickering regions become visible, and logs slow paints to
// <data dir>\ui_debug.log.
//
// Shortcuts (handle WM_KEYDOWN from every custom-painted window proc):
//   Ctrl+Shift+D - toggle the HUD overlay
//   Ctrl+Shift+F - toggle the dirty-rect flash mode
//
// Usage: pair ui_debug_paint_begin/ui_debug_paint_end around the painting work
// of each WM_PAINT, passing the BeginPaint dirty rect and a stable tag name.

// Wrap one WM_PAINT: record the dirty rect and start timing.
void ui_debug_paint_begin(HWND hwnd, const RECT* dirty, const char* tag);

// Finish the WM_PAINT started by ui_debug_paint_begin; must use the same HDC.
// Draws the flash overlay over the dirty rect when flash mode is enabled.
void ui_debug_paint_end(HWND hwnd, HDC hdc);

// Position the HUD near the given owner window (or the work area corner).
void ui_debug_position(HWND owner);

// Returns true when the key was consumed (Ctrl+Shift+D / Ctrl+Shift+F).
bool ui_debug_handle_key(HWND hwnd, WPARAM vk, bool ctrl, bool shift);

// Destroys the HUD window and forgets tracked windows.
void ui_debug_shutdown();
