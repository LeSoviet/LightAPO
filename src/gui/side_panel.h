#pragma once

#include <windows.h>

#include "mixer_window.h"
#include "normalizer_window.h"
#include "ui_theme.h"

// Left-side in-window panel: compact Mixer and DSP views instead of separate windows.

enum SidePanelKind {
    SIDE_PANEL_NONE = 0,
    SIDE_PANEL_MIXER,
    SIDE_PANEL_DSP
};

struct SidePanelHost {
    MixerHost mixer;
    NormalizerHost dsp;
};

static const int kSidePanelLogicalW = 440;
static const UINT WM_SIDE_PANEL_CHANGED = WM_APP + 21;

// Logical width of the open side panel (0 when closed).
int side_panel_width();
SidePanelKind side_panel_kind();
bool side_panel_is_open();
// Shows the panel window after it was positioned (created hidden to avoid a blink).
void side_panel_show();

// Opens the requested panel, switches to it, or closes it when the same kind is active.
void side_panel_toggle(HWND owner, SidePanelKind kind, const SidePanelHost& host,
                       const Theme& theme, float scale);
void side_panel_close();
void side_panel_set_theme(const Theme& theme);
void side_panel_set_scale(float scale);
// Physical pixel rect inside the main window.
void side_panel_set_bounds(int x, int y, int w, int h);
void side_panel_shutdown();
