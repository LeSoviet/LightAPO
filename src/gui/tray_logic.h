#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>

// Tray icon and menu rules without Windows calls, so they can be tested.
// Command IDs shared by the tray menu and the main window handlers.

enum {
    TRAY_ID_ENABLED = 2001,
    TRAY_ID_QUIT = 2002,
    TRAY_ID_RECORD = 2003,
    TRAY_ID_SHOW = 2004,
    TRAY_ID_AUTOCLIP = 2005,
    TRAY_ID_PRESETS = 2006,
    TRAY_ID_PAUSE = 2007,
    TRAY_ID_RECORDINGS = 2008,
    TRAY_ID_AUTOLEVEL = 2009,
    TRAY_ID_SOURCE_BASE = 2010,
    TRAY_ID_SETTINGS = 2014,
    TRAY_ID_UPDATE = 2015,
    TRAY_ID_MIXER = 2016,
    TRAY_ID_SHOW_MINI = 2017,
    LIMITER_ID_TOGGLE = 2100,
    LIMITER_ID_CEILING_BASE = 2110,
    LIMITER_ID_RELEASE_BASE = 2120,
    TRAY_ID_PROFILE_BASE = 3000,
    PROFILE_ID_BASE = 1000
};

const int kTraySourceCount = 3;
const int kTrayLimiterCeilingCount = 13;
const int kTrayLimiterReleaseCount = 5;

inline int tray_icon_state(bool eq_enabled, bool recording)
{
    return (eq_enabled ? 0 : 1) | (recording ? 2 : 0);
}

inline const char* tray_tip_for_state(int state)
{
    switch (state & 3) {
    case 1: return "LightAPO - EQ off";
    case 2: return "LightAPO - Recording";
    case 3: return "LightAPO - Recording (EQ off)";
    default: return "LightAPO";
    }
}

// Tray icon variants: slot 0 = EQ on, 1 = grayscale (EQ off), 2 = recording dot,
// 3 = both. Any other state falls back to the base icon.
inline int tray_icon_slot_for_state(int state)
{
    return (state >= 0 && state < 4) ? state : -1;
}

inline bool tray_icon_variant_bypass(int state)
{
    return (state & 1) != 0;
}

inline bool tray_icon_variant_recording(int state)
{
    return (state & 2) != 0;
}

inline void tray_status_summary(bool eq_enabled, const char* preset, char* out, size_t out_size)
{
    if (!out || out_size == 0)
        return;
    const char* name = (preset && preset[0]) ? preset : "Default";
    std::snprintf(out, out_size, "EQ: %s\nPreset: %s", eq_enabled ? "On" : "Off", name);
}

inline const char* tray_source_label(int source)
{
    switch (source) {
    case 0: return "Microphone";
    case 1: return "Stereo mix";
    case 2: return "Stereo mix + Microphone";
    default: return "";
    }
}

inline const char* tray_limiter_ceiling_label(int offset)
{
    static const char* const labels[kTrayLimiterCeilingCount] = {
        "-12 dB", "-11 dB", "-10 dB", "-9 dB", "-8 dB", "-7 dB", "-6 dB",
        "-5 dB", "-4 dB", "-3 dB", "-2 dB", "-1 dB", "0 dB"
    };
    return (offset >= 0 && offset < kTrayLimiterCeilingCount) ? labels[offset] : "";
}

inline int tray_limiter_ceiling_db(int offset)
{
    return offset - 12;
}

inline const char* tray_limiter_release_label(int index)
{
    static const char* const labels[kTrayLimiterReleaseCount] = {
        "Auto", "50 ms", "100 ms", "200 ms", "400 ms"
    };
    return (index >= 0 && index < kTrayLimiterReleaseCount) ? labels[index] : "";
}

inline double tray_limiter_release_ms(int index)
{
    static const double values[kTrayLimiterReleaseCount] = { 0.0, 50.0, 100.0, 200.0, 400.0 };
    return (index >= 0 && index < kTrayLimiterReleaseCount) ? values[index] : 0.0;
}

// Clamps a value to [lo, hi] and snaps it to step: the same clamp/snap rules
// tray_slider_value applies to a position mapped onto [lo, hi].
inline double tray_slider_clamp_value(double v, double lo, double hi, double step)
{
    if (hi <= lo || step <= 0.0)
        return lo;
    double snapped = std::round(v / step) * step;
    if (snapped < lo) snapped = lo;
    if (snapped > hi) snapped = hi;
    return snapped;
}

// Maps a horizontal slider position (logical px) to a snapped value.
inline double tray_slider_value(double x, double left, double width, double lo, double hi,
                                double step)
{
    if (width <= 0.0 || hi <= lo || step <= 0.0)
        return lo;
    double t = (x - left) / width;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    return tray_slider_clamp_value(lo + t * (hi - lo), lo, hi, step);
}

enum TrayCommandAction {
    TRAY_CMD_NONE = 0,
    TRAY_CMD_SHOW,
    TRAY_CMD_UPDATE,
    TRAY_CMD_ENABLED,
    TRAY_CMD_AUTOCLIP,
    TRAY_CMD_LIMITER_TOGGLE,
    TRAY_CMD_LIMITER_CEILING,
    TRAY_CMD_LIMITER_RELEASE,
    TRAY_CMD_PRESETS,
    TRAY_CMD_MIXER,
    TRAY_CMD_SETTINGS,
    TRAY_CMD_RECORDINGS,
    TRAY_CMD_RECORD,
    TRAY_CMD_PAUSE,
    TRAY_CMD_AUTOLEVEL,
    TRAY_CMD_SOURCE,
    TRAY_CMD_QUIT,
    TRAY_CMD_PROFILE,
    TRAY_CMD_SHOW_MINI
};

struct TrayCommand {
    TrayCommandAction action;
    int value;
};

inline TrayCommand tray_decode_command(int cmd, int profile_count)
{
    switch (cmd) {
    case TRAY_ID_SHOW: return { TRAY_CMD_SHOW, 0 };
    case TRAY_ID_UPDATE: return { TRAY_CMD_UPDATE, 0 };
    case TRAY_ID_ENABLED: return { TRAY_CMD_ENABLED, 0 };
    case TRAY_ID_AUTOCLIP: return { TRAY_CMD_AUTOCLIP, 0 };
    case LIMITER_ID_TOGGLE: return { TRAY_CMD_LIMITER_TOGGLE, 0 };
    case TRAY_ID_PRESETS: return { TRAY_CMD_PRESETS, 0 };
    case TRAY_ID_MIXER: return { TRAY_CMD_MIXER, 0 };
    case TRAY_ID_SETTINGS: return { TRAY_CMD_SETTINGS, 0 };
    case TRAY_ID_RECORDINGS: return { TRAY_CMD_RECORDINGS, 0 };
    case TRAY_ID_RECORD: return { TRAY_CMD_RECORD, 0 };
    case TRAY_ID_PAUSE: return { TRAY_CMD_PAUSE, 0 };
    case TRAY_ID_AUTOLEVEL: return { TRAY_CMD_AUTOLEVEL, 0 };
    case TRAY_ID_QUIT: return { TRAY_CMD_QUIT, 0 };
    case TRAY_ID_SHOW_MINI: return { TRAY_CMD_SHOW_MINI, 0 };
    default: break;
    }
    if (cmd >= LIMITER_ID_CEILING_BASE && cmd < LIMITER_ID_CEILING_BASE + kTrayLimiterCeilingCount)
        return { TRAY_CMD_LIMITER_CEILING, tray_limiter_ceiling_db(cmd - LIMITER_ID_CEILING_BASE) };
    if (cmd >= LIMITER_ID_RELEASE_BASE && cmd < LIMITER_ID_RELEASE_BASE + kTrayLimiterReleaseCount)
        return { TRAY_CMD_LIMITER_RELEASE, cmd - LIMITER_ID_RELEASE_BASE };
    if (cmd >= TRAY_ID_SOURCE_BASE && cmd < TRAY_ID_SOURCE_BASE + kTraySourceCount)
        return { TRAY_CMD_SOURCE, cmd - TRAY_ID_SOURCE_BASE };
    if (cmd >= PROFILE_ID_BASE && cmd < PROFILE_ID_BASE + profile_count)
        return { TRAY_CMD_PROFILE, cmd - PROFILE_ID_BASE };
    return { TRAY_CMD_NONE, -1 };
}

struct TrayMenuFlags {
    bool update_available;
    const char* update_version;
    bool eq_enabled;
    bool auto_clip;
    bool limiter_enabled;
    double limiter_ceiling_db;
    double limiter_release_ms;
    bool recording;
    bool paused;
    bool auto_level;
    int rec_source;
    bool show_quick_panel;
};

struct TrayMenuItemState {
    const char* label;
    bool enabled;
    bool checked;
};

inline TrayMenuItemState tray_menu_item_state(TrayCommandAction action, const TrayMenuFlags& flags,
                                               int index)
{
    TrayMenuItemState item = { "", true, false };
    switch (action) {
    case TRAY_CMD_SHOW:
        item.label = "Open LightAPO";
        break;
    case TRAY_CMD_ENABLED:
        item.label = "EQ Enabled";
        item.checked = flags.eq_enabled;
        break;
    case TRAY_CMD_AUTOCLIP:
        item.label = "Auto clip";
        item.checked = flags.auto_clip;
        break;
    case TRAY_CMD_LIMITER_TOGGLE:
        item.label = "Enabled";
        item.checked = flags.limiter_enabled;
        break;
    case TRAY_CMD_LIMITER_CEILING:
        item.label = tray_limiter_ceiling_label(index);
        item.checked = (int)std::lround(flags.limiter_ceiling_db) == tray_limiter_ceiling_db(index);
        break;
    case TRAY_CMD_LIMITER_RELEASE:
        item.label = tray_limiter_release_label(index);
        item.checked = std::fabs(flags.limiter_release_ms - tray_limiter_release_ms(index)) < 0.5;
        break;
    case TRAY_CMD_PRESETS:
        item.label = "Manage presets...";
        break;
    case TRAY_CMD_MIXER:
        item.label = "Mixer...";
        break;
    case TRAY_CMD_SETTINGS:
        item.label = "Settings...";
        break;
    case TRAY_CMD_RECORDINGS:
        item.label = "Recent recordings...";
        break;
    case TRAY_CMD_RECORD:
        item.label = flags.recording ? "Stop" : "Record";
        break;
    case TRAY_CMD_PAUSE:
        item.label = flags.paused ? "Resume" : "Pause";
        item.enabled = flags.recording;
        break;
    case TRAY_CMD_AUTOLEVEL:
        item.label = "Auto-level mic + stereo mix";
        item.checked = flags.auto_level;
        break;
    case TRAY_CMD_SOURCE:
        item.label = tray_source_label(index);
        item.checked = flags.rec_source == index;
        item.enabled = !flags.recording;
        break;
    case TRAY_CMD_QUIT:
        item.label = "Quit";
        break;
    case TRAY_CMD_SHOW_MINI:
        item.label = "Show quick panel";
        item.checked = flags.show_quick_panel;
        break;
    default:
        break;
    }
    return item;
}
