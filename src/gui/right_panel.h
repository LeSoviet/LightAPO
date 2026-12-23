#pragma once

#include <windows.h>

#include "presets_window.h"
#include "recordings_window.h"
#include "ui_theme.h"

// Right-side in-window panel: compact Presets and Recordings views.

enum RightPanelKind {
    RIGHT_PANEL_NONE = 0,
    RIGHT_PANEL_PRESETS,
    RIGHT_PANEL_RECORDINGS
};

struct RightPanelHost {
    PresetsHost presets;
    RecordingsHost recordings;
};

static const int kRightPanelLogicalW = 440;
static const UINT WM_RIGHT_PANEL_CHANGED = WM_APP + 22;

int right_panel_width();
RightPanelKind right_panel_kind();
bool right_panel_is_open();

void right_panel_toggle(HWND owner, RightPanelKind kind, const RightPanelHost& host,
                        const Theme& theme, float scale);
void right_panel_close();
void right_panel_set_theme(const Theme& theme);
void right_panel_set_scale(float scale);
void right_panel_set_bounds(int x, int y, int w, int h);
void right_panel_shutdown();
