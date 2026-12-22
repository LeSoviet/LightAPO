#include <windows.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "config_format.h"
#include "meter_shared.h"
#include "rtk_audio.h"
#include "audio_recorder.h"
#include "mixer_window.h"
#include "app_version.h"
#include "update_check.h"

#ifdef _MSC_VER
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winhttp.lib")
#endif

enum {
    TIMER_SAVE = 1,
    TIMER_METER = 2,
    TIMER_TRAY_CLICK = 3,
    TIMER_RECORDER = 4,
    TIMER_UPDATE_START = 5,
    TIMER_UPDATE_POLL = 6,
    TIMER_CONFIG_WATCH = 7,
    WM_TRAY_CALLBACK = WM_APP + 10,
    WM_UPDATE_RESULT = WM_APP + 11,
    WM_SHOW_EXISTING = WM_APP + 12,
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
    LIMITER_ID_TOGGLE = 2100,
    LIMITER_ID_CEILING_BASE = 2110,
    LIMITER_ID_RELEASE_BASE = 2120,
    TRAY_ID_MIXER = 2016,
    TRAY_ID_PROFILE_BASE = 3000,
    PROFILE_ID_BASE = 1000,
    PROFILE_ID_SAVE = 9001,
    PROFILE_ID_SAVE_AS = 9002,
    PROFILE_ID_RENAME = 9003,
    PROFILE_ID_DELETE = 9004,
    HISTORY_ID_BASE = 7000,
    SETTINGS_ID_STARTUP = 6001,
    SETTINGS_ID_CLOSE_TRAY = 6002,
    SETTINGS_ID_TOPMOST = 6003,
    SETTINGS_ID_START_MIN = 6004,
    SETTINGS_ID_REMEMBER_POS = 6005,
    SETTINGS_ID_REALTEK_POPUP = 6006,
    SETTINGS_ID_MPO = 6007,
    SETTINGS_ID_UPDATE_AUTO = 6008,
    FORMAT_ID_BASE = 8000,
    JACK_ROLE_ID_BASE = 8100,
    REC_SOURCE_ID_BASE = 8200,
    REC_AUTO_ID = 8300
};

// Layout in logical pixels (96 DPI). Everything is scaled by g_scale when drawn.
static const int kClientW = 960;
static const int kClientH = 770;

static const int kCardX = 16;
static const int kCardW = 928;
static const int kHeaderCardY = 6;
static const int kHeaderCardH = 58;
static const int kTitleCardW = 360;
static const int kPresetCardX = kCardX + kTitleCardW + 12;
static const int kPresetCardW = kCardW - kTitleCardW - 12;
static const int kTopCardY = 68;
static const int kTopCardH = 116;
static const int kBandCardY = 192;
static const int kBandCardH = 276;
static const int kMeterCardY = 476;
static const int kMeterCardH = 84;

static const int kTopLabelX = 36;
static const int kTrackX = 144;
static const int kTrackW = 692;
static const int kPreampY = 92;
static const int kBassGainY = 126;
static const int kBassFreqY = 160;
static const int kValueX = 852;
static const int kProfileL = 404;
static const int kProfileT = 19;
static const int kProfileR = 556;
static const int kProfileB = 51;
static const int kMixerL = 564;
static const int kMixerT = 19;
static const int kMixerR = 648;
static const int kMixerB = 51;
static const int kSaveL = 656;
static const int kSaveT = 19;
static const int kSaveR = 716;
static const int kSaveB = 51;
static const int kIgnoreL = 724;
static const int kIgnoreT = 19;
static const int kIgnoreR = 784;
static const int kIgnoreB = 51;
static const int kSettingsL = 792;
static const int kSettingsT = 19;
static const int kSettingsR = 880;
static const int kSettingsB = 51;
static const int kBypassL = 888;
static const int kBypassT = 19;
static const int kBypassR = 928;
static const int kBypassB = 51;

static const int kBackL = 832;
static const int kBackT = 19;
static const int kBackR = 928;
static const int kBackB = 51;
static const int kDriverCardY = 72;
static const int kDriverCardH = 76;
static const int kMicNavL = 616;
static const int kMicNavT = 94;
static const int kMicNavR = 760;
static const int kMicNavB = 130;
static const int kConnNavL = 772;
static const int kConnNavT = 94;
static const int kConnNavR = 916;
static const int kConnNavB = 130;
static const int kSetCardY = 156;
static const int kSetCardH = 454;
static const int kSetRowX = 28;
static const int kSetRowY = 160;
static const int kSetRowW = 904;
static const int kSetRowH = 56;
static const int kSetRowCount = 8;
static const int kUpdateCardY = 622;
static const int kUpdateCardH = 88;
static const int kUpdateBtnL = 760;
static const int kUpdateBtnT = 646;
static const int kUpdateBtnR = 916;
static const int kUpdateBtnB = 686;
static const int kDiagCardY = 720;
static const int kDiagCardH = 40;
static const int kDiagBtnL = 776;
static const int kDiagBtnT = 724;
static const int kDiagBtnR = 916;
static const int kDiagBtnB = 756;

// Microphone page layout.
static const int kMicVolCardY = 72;
static const int kMicVolCardH = 128;
static const int kMicVolTrackL = 44;
static const int kMicVolTrackR = 820;
static const int kMicVolY = 126;
static const int kMicMuteL = 842;
static const int kMicMuteT = 114;
static const int kMicMuteR = 916;
static const int kMicMuteB = 140;
static const int kMicBoostL = 220;
static const int kMicBoostT = 150;
static const int kMicBoostR = 360;
static const int kMicBoostB = 186;
static const int kMicFxCardY = 212;
static const int kMicFxCardH = 172;
static const int kMicNsRowT = 246;
static const int kMicAecRowT = 298;
static const int kMicRowH = 52;
static const int kMicToggleX = 880;
static const int kMicFmtCardY = 396;
static const int kMicFmtCardH = 122;
static const int kMicFmtFieldL = 44;
static const int kMicFmtFieldT = 456;
static const int kMicFmtFieldR = 360;
static const int kMicFmtFieldB = 490;
static const int kMicFmtResetL = 372;
static const int kMicFmtResetR = 452;

// Connectors page layout.
static const int kConnPopupCardY = 72;
static const int kConnPopupCardH = 82;
static const int kConnRetaskCardY = 162;
static const int kConnRetaskCardH = 184;
static const int kConnJackY = 226;
static const int kConnJackH = 32;
static const int kConnJackStep = 34;
static const int kConnJackBackL = 36;
static const int kConnJackBackR = 460;
static const int kConnJackFrontL = 472;
static const int kConnJackFrontR = 920;
static const int kConnRecCardY = 354;
static const int kConnRecCardH = 142;
static const int kConnRecTieT = 392;
static const int kConnRecSepT = 438;
static const int kConnRecH = 44;

// Recorder module layout (main page, below peak meter).
static const int kRecCardY = 568;
static const int kRecCardH = 186;
static const int kRecButtonL = 300;
static const int kRecButtonT = 584;
static const int kRecButtonR = 430;
static const int kRecButtonB = 628;
static const int kRecPauseL = 438;
static const int kRecPauseT = 584;
static const int kRecPauseR = 568;
static const int kRecPauseB = 628;
static const int kRecTimerX = 582;
static const int kRecTimerY = 584;
static const int kRecTimerW = 140;
static const int kRecTimerH = 44;
static const int kRecSettingsL = 800;
static const int kRecSettingsT = 574;
static const int kRecSettingsR = 916;
static const int kRecSettingsB = 604;
static const int kRecListBtnL = 800;
static const int kRecListBtnT = 612;
static const int kRecListBtnR = 916;
static const int kRecListBtnB = 642;
static const int kRecMicL = 44;
static const int kRecMicR = 452;
static const int kRecStereoL = 508;
static const int kRecStereoR = 916;
static const int kRecSliderLabelY = 646;
static const int kRecSliderTrackY = 678;
static const int kRecSliderHitT = 660;
static const int kRecSliderHitB = 694;
static const int kRecMeterBarL = 64;
static const int kRecMeterBarY1 = 706;
static const int kRecMeterBarY2 = 724;
static const int kRecMeterBarW = 760;
static const int kRecMeterBarH = 6;

static const int kBandLeft = 72;
static const int kBandRight = 932;
static const int kValuesY = 204;
static const int kFaderTop = 236;
static const int kFaderBottom = 428;
static const int kFreqLabelY = 442;

static const int kMeterBarL = 180;
static const int kMeterBarY1 = 500;
static const int kMeterBarY2 = 520;
static const int kMeterBarW = 500;
static const int kMeterBarH = 6;

static LightEqConfig g_cfg;
static char g_status[256] = "";
static ULONGLONG g_status_until = 0;

static HFONT g_font;
static HFONT g_small_font;
static HFONT g_title_font;
static HFONT g_header_font;

static float g_scale = 1.0f;
static ULONG_PTR g_gdiplus_token = 0;

static Theme g_theme;
static bool g_dark = false;

static HANDLE g_meter_file = INVALID_HANDLE_VALUE;
static HANDLE g_meter_map = nullptr;
static LightEqMeterShared* g_meter = nullptr;
static float g_disp_l = 0.0f;
static float g_disp_r = 0.0f;
static float g_num_l = 0.0f;
static float g_num_r = 0.0f;
static float g_limiter_gr_db = 0.0f;
static int g_meter_text_div = 0;

enum DragKind {
    DRAG_NONE = 0,
    DRAG_PREAMP,
    DRAG_BASS_GAIN,
    DRAG_BASS_FREQ,
    DRAG_BAND
};

static int g_drag_kind = DRAG_NONE;
static int g_drag_band = -1;
static bool g_profile_hover = false;
static bool g_profile_pressed = false;
static bool g_save_hover = false;
static bool g_save_pressed = false;
static bool g_ignore_hover = false;
static bool g_ignore_pressed = false;
static bool g_settings_hover = false;
static bool g_settings_pressed = false;
static bool g_mixer_hover = false;
static bool g_mixer_pressed = false;
static bool g_update_auto = true;
static bool g_update_checking = false;
static bool g_update_checked = false;
static bool g_update_error = false;
static std::string g_update_latest;
static std::string g_update_url;
static bool g_update_btn_hover = false;
static bool g_update_btn_pressed = false;
static bool g_diag_btn_hover = false;
static bool g_diag_btn_pressed = false;
static bool g_config_stamp_valid = false;
static ULONGLONG g_config_mtime = 0;
static DWORD g_config_size = 0;
static bool g_bypass_hover = false;
static bool g_bypass_pressed = false;
static bool g_clip_guard = false;
static bool g_clip_hover = false;
static bool g_clip_pressed = false;
static LONG g_clip_last_tick = 0;
static ULONGLONG g_clip_last_reduce = 0;
static int g_rec_source = RECORDER_SOURCE_STEREO;
static bool g_rec_auto_level = true;
static float g_rec_mic_db = 0.0f;
static float g_rec_stereo_db = 0.0f;
static bool g_rec_ui_active = false;
static float g_rec_meter_l = 0.0f;
static float g_rec_meter_r = 0.0f;
static float g_rec_num_l = 0.0f;
static float g_rec_num_r = 0.0f;
static int g_rec_text_div = 0;
static bool g_minimize_on_close = true;
static bool g_always_on_top = false;
static bool g_start_minimized = false;
static bool g_remember_pos = false;
static bool g_realtek_detected = false;
static bool g_realtek_popup_disabled = false;
static std::string g_driver_name;
static std::string g_driver_version;
static int g_view = 0; // 0 = main, 1 = settings, 2 = microphone, 3 = connectors
static bool g_mic_nav_hover = false;
static bool g_mic_nav_pressed = false;
static bool g_conn_nav_hover = false;
static bool g_conn_nav_pressed = false;
static bool g_mic_available = false;
static float g_mic_volume = 1.0f;
static bool g_mic_muted = false;
static bool g_mic_boost_ok = false;
static float g_mic_boost_db = 0.0f;
static float g_mic_boost_min = 0.0f;
static float g_mic_boost_max = 30.0f;
static float g_mic_boost_step = 10.0f;
static bool g_mic_ns = false;
static bool g_mic_ns_ok = false;
static bool g_mic_aec = false;
static bool g_mic_aec_ok = false;
static RtkCaptureFormat g_mic_format;
static bool g_mic_format_ok = false;
static std::vector<RtkCaptureFormat> g_mic_formats;
static bool g_conn_popup_disabled = false;
static bool g_conn_rec_separate = false;
static std::vector<RtkJackPin> g_conn_pins;
static bool g_back_hover = false;
static bool g_back_pressed = false;
enum MicControl {
    MIC_CTL_NONE = 0,
    MIC_CTL_VOLUME = 1,
    MIC_CTL_MUTE = 2,
    MIC_CTL_BOOST_UP = 3,
    MIC_CTL_BOOST_DOWN = 4,
    MIC_CTL_NS = 5,
    MIC_CTL_AEC = 6,
    MIC_CTL_FORMAT = 7,
    MIC_CTL_RESET = 8
};

enum ConnectorControl {
    CONN_CTL_NONE = 0,
    CONN_CTL_POPUP = 1,
    CONN_CTL_REC_TIE = 2,
    CONN_CTL_REC_SEP = 3,
    CONN_CTL_JACK_BASE = 100
};

enum RecorderControl {
    REC_CTL_NONE = 0,
    REC_CTL_RECORD = 1,
    REC_CTL_SETTINGS = 2,
    REC_CTL_PAUSE = 3,
    REC_CTL_LIST = 4,
    REC_CTL_MIC_SLIDER = 5,
    REC_CTL_STEREO_SLIDER = 6
};

static int g_mic_hover = MIC_CTL_NONE;
static int g_mic_pressed = MIC_CTL_NONE;
static int g_conn_hover = CONN_CTL_NONE;
static int g_conn_pressed = CONN_CTL_NONE;
static int g_rec_hover = REC_CTL_NONE;
static int g_rec_pressed = REC_CTL_NONE;
static bool g_mic_dragging_volume = false;
static int g_hover_setting = -1;
static int g_pressed_setting = -1;
static bool g_unsaved = false;
static int g_hover_kind = DRAG_NONE;
static int g_hover_band = -1;
static int g_wheel_accum = 0;
static bool g_save_pending = false;

static std::vector<std::string> g_profiles;
static std::string g_profile;

static HICON g_icon_big = nullptr;
static HICON g_icon_small = nullptr;
static NOTIFYICONDATAA g_nid;
static bool g_tray_added = false;
static UINT g_msg_taskbar_created = 0;
static DWORD g_last_tray_dblclick = 0;
static bool g_really_quit = false;
static HICON g_tray_icons[4] = {};
static int g_tray_icon_state = -1;

// Min/max limits live in config_format.h, shared with the audio engine.
static const double kPreampStep = 0.25;
static const double kBassGainStep = 0.25;
static const double kBassFreqStep = 1.0;
static const double kBandStep = 0.5;

static double clamp_d(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double snap_d(double v, double step)
{
    return std::round(v / step) * step;
}

static void set_status(const char* text)
{
    strncpy_s(g_status, text, _TRUNCATE);
    g_status_until = GetTickCount64() + 2000;
}

static std::string freq_label(double f)
{
    char buf[32];
    if (f >= 1000.0)
        snprintf(buf, sizeof(buf), "%.3gk", f / 1000.0);
    else
        snprintf(buf, sizeof(buf), "%.3g", f);
    return buf;
}

static std::string gain_label(double g)
{
    char buf[32];
    if (std::fabs(g - std::round(g)) < 0.05)
        snprintf(buf, sizeof(buf), "%.0f", g);
    else
        snprintf(buf, sizeof(buf), "%.1f", g);
    return buf;
}

static float band_center_x(int i)
{
    int count = (int)g_cfg.bands.size();
    if (count <= 0) return (float)kBandLeft;
    float col_w = (float)(kBandRight - kBandLeft) / (float)count;
    return (float)kBandLeft + (i + 0.5f) * col_w;
}

static float band_col_width()
{
    int count = (int)g_cfg.bands.size();
    if (count <= 0) return 0.0f;
    return (float)(kBandRight - kBandLeft) / (float)count;
}

static float band_y_for_gain(double gain)
{
    double t = (kBandMax - gain) / (kBandMax - kBandMin);
    return (float)(kFaderTop + t * (kFaderBottom - kFaderTop));
}

static double band_gain_for_y(int y)
{
    double t = (double)(y - kFaderTop) / (double)(kFaderBottom - kFaderTop);
    double gain = kBandMax - t * (kBandMax - kBandMin);
    return snap_d(clamp_d(gain, kBandMin, kBandMax), kBandStep);
}

static int nearest_band(int x)
{
    int count = (int)g_cfg.bands.size();
    if (count <= 0) return -1;
    float col_w = band_col_width();
    int idx = (int)std::floor((x - kBandLeft) / col_w);
    if (idx < 0) idx = 0;
    if (idx >= count) idx = count - 1;
    return idx;
}

static bool point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

static bool point_in_profile(int x, int y)
{
    return point_in(x, y, kProfileL, kProfileT, kProfileR, kProfileB);
}

static bool point_in_save(int x, int y)
{
    return g_unsaved && point_in(x, y, kSaveL, kSaveT, kSaveR, kSaveB);
}

static bool point_in_ignore(int x, int y)
{
    return g_unsaved && point_in(x, y, kIgnoreL, kIgnoreT, kIgnoreR, kIgnoreB);
}

static bool point_in_settings(int x, int y)
{
    return point_in(x, y, kSettingsL, kSettingsT, kSettingsR, kSettingsB);
}

static bool point_in_mixer(int x, int y)
{
    return point_in(x, y, kMixerL, kMixerT, kMixerR, kMixerB);
}

static bool point_in_bypass(int x, int y)
{
    return point_in(x, y, kBypassL, kBypassT, kBypassR, kBypassB);
}

static bool point_in_clip(int x, int y)
{
    return point_in(x, y, 880, 504, 928, 532);
}

static bool point_in_preamp_slider(int x, int y)
{
    return point_in(x, y, kTrackX - 12, kPreampY - 16, kTrackX + kTrackW + 12, kPreampY + 16);
}

static bool point_in_bass_gain_slider(int x, int y)
{
    return point_in(x, y, kTrackX - 12, kBassGainY - 16, kTrackX + kTrackW + 12, kBassGainY + 16);
}

static bool point_in_bass_freq_slider(int x, int y)
{
    return point_in(x, y, kTrackX - 12, kBassFreqY - 16, kTrackX + kTrackW + 12, kBassFreqY + 16);
}

static bool point_in_back(int x, int y)
{
    return point_in(x, y, kBackL, kBackT, kBackR, kBackB);
}

static bool point_in_update_button(int x, int y)
{
    return point_in(x, y, kUpdateBtnL, kUpdateBtnT, kUpdateBtnR, kUpdateBtnB);
}

static bool point_in_diag_button(int x, int y)
{
    return point_in(x, y, kDiagBtnL, kDiagBtnT, kDiagBtnR, kDiagBtnB);
}

static int setting_row_at(int x, int y)
{
    if (x < kSetRowX || x > kSetRowX + kSetRowW)
        return -1;
    int row = (y - kSetRowY) / kSetRowH;
    if (row < 0 || row >= kSetRowCount)
        return -1;
    return row;
}

static bool mic_boost_up_hit(int x, int y)
{
    return point_in(x, y, kMicBoostR - 28, kMicBoostT, kMicBoostR, (kMicBoostT + kMicBoostB) / 2);
}

static bool mic_boost_down_hit(int x, int y)
{
    return point_in(x, y, kMicBoostR - 28, (kMicBoostT + kMicBoostB) / 2, kMicBoostR, kMicBoostB);
}

static int mic_control_at(int x, int y)
{
    if (point_in(x, y, kMicVolTrackL - 12, kMicVolY - 18, kMicVolTrackR + 12, kMicVolY + 18))
        return MIC_CTL_VOLUME;
    if (point_in(x, y, kMicMuteL, kMicMuteT, kMicMuteR, kMicMuteB))
        return MIC_CTL_MUTE;
    if (mic_boost_up_hit(x, y))
        return MIC_CTL_BOOST_UP;
    if (mic_boost_down_hit(x, y))
        return MIC_CTL_BOOST_DOWN;
    if (point_in(x, y, 28, kMicNsRowT, 932, kMicNsRowT + kMicRowH))
        return MIC_CTL_NS;
    if (point_in(x, y, 28, kMicAecRowT, 932, kMicAecRowT + kMicRowH))
        return MIC_CTL_AEC;
    if (point_in(x, y, kMicFmtFieldL, kMicFmtFieldT, kMicFmtFieldR, kMicFmtFieldB))
        return MIC_CTL_FORMAT;
    if (point_in(x, y, kMicFmtResetL, kMicFmtFieldT, kMicFmtResetR, kMicFmtFieldB))
        return MIC_CTL_RESET;
    return MIC_CTL_NONE;
}

static bool connector_jack_rect(int index, int* l, int* t, int* r, int* b)
{
    if (index < 0 || index >= (int)g_conn_pins.size())
        return false;
    int back_row = 0, front_row = 0;
    for (int i = 0; i <= index; i++) {
        int row = 0;
        if (g_conn_pins[i].front)
            row = front_row++;
        else
            row = back_row++;
        if (i == index) {
            bool front = g_conn_pins[i].front;
            *l = front ? kConnJackFrontL : kConnJackBackL;
            *r = front ? kConnJackFrontR : kConnJackBackR;
            *t = kConnJackY + row * kConnJackStep;
            *b = *t + kConnJackH;
            return true;
        }
    }
    return false;
}

static int connector_control_at(int x, int y)
{
    if (point_in(x, y, 28, kConnPopupCardY + 2, 932, kConnPopupCardY + kConnPopupCardH - 2))
        return CONN_CTL_POPUP;
    if (point_in(x, y, 28, kConnRecTieT, 932, kConnRecTieT + kConnRecH))
        return CONN_CTL_REC_TIE;
    if (point_in(x, y, 28, kConnRecSepT, 932, kConnRecSepT + kConnRecH))
        return CONN_CTL_REC_SEP;
    for (int i = 0; i < (int)g_conn_pins.size(); i++) {
        int l, t, r, b;
        if (connector_jack_rect(i, &l, &t, &r, &b) && point_in(x, y, l, t, r, b))
            return CONN_CTL_JACK_BASE + i;
    }
    return CONN_CTL_NONE;
}

static int recorder_control_at(int x, int y)
{
    if (point_in(x, y, kRecButtonL, kRecButtonT, kRecButtonR, kRecButtonB))
        return REC_CTL_RECORD;
    if (recorder_is_recording() &&
        point_in(x, y, kRecPauseL, kRecPauseT, kRecPauseR, kRecPauseB))
        return REC_CTL_PAUSE;
    if (!recorder_is_recording() &&
        point_in(x, y, kRecSettingsL, kRecSettingsT, kRecSettingsR, kRecSettingsB))
        return REC_CTL_SETTINGS;
    if (point_in(x, y, kRecListBtnL, kRecListBtnT, kRecListBtnR, kRecListBtnB))
        return REC_CTL_LIST;
    if (point_in(x, y, kRecMicL - 8, kRecSliderHitT, kRecMicR + 8, kRecSliderHitB))
        return REC_CTL_MIC_SLIDER;
    if (point_in(x, y, kRecStereoL - 8, kRecSliderHitT, kRecStereoR + 8, kRecSliderHitB))
        return REC_CTL_STEREO_SLIDER;
    return REC_CTL_NONE;
}

static void reset_page_interaction()
{
    g_mic_hover = MIC_CTL_NONE;
    g_mic_pressed = MIC_CTL_NONE;
    g_conn_hover = CONN_CTL_NONE;
    g_conn_pressed = CONN_CTL_NONE;
    g_rec_hover = REC_CTL_NONE;
    g_rec_pressed = REC_CTL_NONE;
    g_mic_dragging_volume = false;
    g_back_hover = false;
    g_back_pressed = false;
    g_update_btn_hover = false;
    g_update_btn_pressed = false;
    g_diag_btn_hover = false;
    g_diag_btn_pressed = false;
}

static int px(float v);
static int logical_x(int physical);
static void draw_plain_button(HDC dc, int l, int t, int r, int b, const char* text,
                              bool hover, bool pressed, bool disabled);
static COLORREF shade_color(COLORREF c, float f);
static bool write_engine_config();
static bool copy_file_to_clipboard(HWND owner, const std::wstring& path);
static void update_tray_icon(HWND hwnd);
static void open_mixer(HWND hwnd);
static void open_recordings_window(HWND owner);
static void open_presets_window(HWND owner);
static void maybe_auto_update_check(HWND hwnd);
static void log_line(const char* fmt, ...);
static std::string wide_to_utf8(const std::wstring& w);
static std::wstring utf8_to_wide(const std::string& s);
static HWND g_main_hwnd = nullptr;

static bool open_meter_shared()
{
    if (g_meter)
        return true;
    g_meter_file = CreateFileW(lighteq_meter_path(),
                               GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_meter_file == INVALID_HANDLE_VALUE)
        return false;
    g_meter_map = CreateFileMappingW(g_meter_file, nullptr, PAGE_READWRITE, 0,
                                     sizeof(LightEqMeterShared), nullptr);
    if (!g_meter_map) {
        CloseHandle(g_meter_file);
        g_meter_file = INVALID_HANDLE_VALUE;
        return false;
    }
    g_meter = reinterpret_cast<LightEqMeterShared*>(
        MapViewOfFile(g_meter_map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0,
                      sizeof(LightEqMeterShared)));
    if (!g_meter) {
        CloseHandle(g_meter_map);
        CloseHandle(g_meter_file);
        g_meter_map = nullptr;
        g_meter_file = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
}

static void close_meter_shared()
{
    if (g_meter) {
        UnmapViewOfFile(g_meter);
        g_meter = nullptr;
    }
    if (g_meter_map) {
        CloseHandle(g_meter_map);
        g_meter_map = nullptr;
    }
    if (g_meter_file != INVALID_HANDLE_VALUE) {
        CloseHandle(g_meter_file);
        g_meter_file = INVALID_HANDLE_VALUE;
    }
}

static bool save_atomic(const LightEqConfig& cfg)
{
    CreateDirectoryW(lighteq_data_dir(), nullptr);
    const wchar_t* final_path = lighteq_config_path();
    wchar_t tmp_path[MAX_PATH];
    wcscpy_s(tmp_path, final_path);
    wchar_t* dot = wcsrchr(tmp_path, L'.');
    if (dot && wcslen(dot) <= 8)
        wcscpy_s(dot, 8, L".tmp");
    else
        wcscat_s(tmp_path, L".tmp");
    if (!save_lighteq_config(tmp_path, cfg))
        return false;
    return MoveFileExW(tmp_path, final_path,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

static bool profile_path_for(const std::string& name, wchar_t* out)
{
    std::wstring wname = utf8_to_wide(name);
    if (wname.empty())
        return false;
    return swprintf_s(out, MAX_PATH, L"%s\\%s.txt", lighteq_profiles_dir(), wname.c_str()) > 0;
}

static bool profile_exists(const std::string& name)
{
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return false;
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static bool load_profile_file(const std::string& name, LightEqConfig* out)
{
    wchar_t path[MAX_PATH];
    if (!profile_path_for(name, path))
        return false;
    return load_lighteq_config(path, out);
}

static bool save_profile_file(const std::string& name, const LightEqConfig& cfg)
{
    wchar_t final_path[MAX_PATH];
    if (!profile_path_for(name, final_path))
        return false;
    wchar_t tmp_path[MAX_PATH];
    wcscpy_s(tmp_path, final_path);
    wcscat_s(tmp_path, L".tmp");
    if (!save_lighteq_config(tmp_path, cfg))
        return false;
    return MoveFileExW(tmp_path, final_path,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

static void save_active_profile_name()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, lighteq_active_profile_path(), L"wb") == 0 && f) {
        fwrite(g_profile.c_str(), 1, g_profile.size(), f);
        fwrite("\n", 1, 1, f);
        fclose(f);
    }
}

static std::string read_active_profile_name()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, lighteq_active_profile_path(), L"rb") != 0 || !f)
        return "";
    char buf[256] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string s(buf, n);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t'))
        start++;
    s = s.substr(start);
    if (s.empty())
        return s;
    // New files are UTF-8; old active_profile.txt files may still be in the ANSI code page.
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), (int)s.size(), nullptr, 0) > 0)
        return s;
    int nw = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (nw <= 0)
        return s;
    std::wstring ws((size_t)nw, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), &ws[0], nw);
    return wide_to_utf8(ws);
}

static void scan_profile_dir()
{
    CreateDirectoryW(lighteq_data_dir(), nullptr);
    CreateDirectoryW(lighteq_profiles_dir(), nullptr);
    if (!profile_exists("Default"))
        save_profile_file("Default", default_lighteq_config());

    g_profiles.clear();
    std::wstring pattern = std::wstring(lighteq_profiles_dir()) + L"\\*.txt";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            std::wstring wname = fd.cFileName;
            if (wname.size() > 4 && _wcsicmp(wname.c_str() + wname.size() - 4, L".txt") == 0) {
                std::string n = wide_to_utf8(wname);
                if (n.size() > 4)
                    g_profiles.push_back(n.substr(0, n.size() - 4));
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(g_profiles.begin(), g_profiles.end(),
              [](const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    auto def_it = std::find(g_profiles.begin(), g_profiles.end(), "Default");
    if (def_it != g_profiles.end()) {
        std::rotate(g_profiles.begin(), def_it, def_it + 1);
    } else {
        g_profiles.insert(g_profiles.begin(), "Default");
    }
}

static void init_profiles()
{
    scan_profile_dir();
    std::string active = read_active_profile_name();
    if (!active.empty() && profile_exists(active)) {
        g_profile = active;
    } else {
        g_profile = "Default";
    }
}

static void select_profile(HWND hwnd, const std::string& name)
{
    LightEqConfig cfg;
    if (!load_profile_file(name, &cfg)) {
        log_line("profile load failed: %s", name.c_str());
        set_status("Could not load profile");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    bool was_enabled = g_cfg.enabled;
    g_cfg = cfg;
    g_cfg.enabled = was_enabled;
    g_profile = name;
    g_unsaved = false;
    save_active_profile_name();
    if (write_engine_config()) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Profile: %s", name.c_str());
        set_status(buf);
    } else {
        set_status("Could not write config.txt");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static std::vector<std::string> g_history_files;

static void history_dir_w(const std::string& profile, wchar_t* out, int cch)
{
    std::wstring wprofile = utf8_to_wide(profile);
    swprintf_s(out, cch, L"%s\\%s", lighteq_history_dir(), wprofile.c_str());
}

static void snapshot_profile(const std::string& profile)
{
    wchar_t src[MAX_PATH];
    if (!profile_path_for(profile, src) || GetFileAttributesW(src) == INVALID_FILE_ATTRIBUTES)
        return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, src, L"rb") != 0 || !f)
        return;
    std::string data;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.append(buf, n);
    fclose(f);

    CreateDirectoryW(lighteq_history_dir(), nullptr);
    wchar_t dir[MAX_PATH];
    history_dir_w(profile, dir, MAX_PATH);
    CreateDirectoryW(dir, nullptr);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t base[MAX_PATH];
    swprintf_s(base, MAX_PATH, L"%s\\%04d%02d%02d-%02d%02d%02d",
               dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    wchar_t dst[MAX_PATH];
    swprintf_s(dst, MAX_PATH, L"%s.txt", base);
    for (int i = 1; GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES && i < 100; i++)
        swprintf_s(dst, MAX_PATH, L"%s-%d.txt", base, i);

    FILE* o = nullptr;
    if (_wfopen_s(&o, dst, L"wb") == 0 && o) {
        fwrite(data.data(), 1, data.size(), o);
        fclose(o);
    }
}

static void list_history_files(const std::string& profile)
{
    g_history_files.clear();
    wchar_t dir[MAX_PATH];
    history_dir_w(profile, dir, MAX_PATH);
    wchar_t pattern[MAX_PATH];
    swprintf_s(pattern, MAX_PATH, L"%s\\*.txt", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::vector<std::wstring> names;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(names.begin(), names.end(),
              [](const std::wstring& a, const std::wstring& b) {
                  return _wcsicmp(a.c_str(), b.c_str()) > 0;
              });
    for (const auto& wn : names) {
        wchar_t full[MAX_PATH];
        swprintf_s(full, MAX_PATH, L"%s\\%s", dir, wn.c_str());
        g_history_files.push_back(wide_to_utf8(full));
    }
}

static std::string history_date_key(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    std::string fn = (slash == std::string::npos) ? path : path.substr(slash + 1);
    if (fn.size() >= 8) {
        bool digits = true;
        for (int i = 0; i < 8; i++) {
            if (fn[i] < '0' || fn[i] > '9') {
                digits = false;
                break;
            }
        }
        if (digits)
            return fn.substr(0, 8);
    }
    if (fn.size() > 4 && _stricmp(fn.c_str() + fn.size() - 4, ".txt") == 0)
        fn = fn.substr(0, fn.size() - 4);
    return fn;
}

static std::string history_label(const std::string& profile, const std::string& date_key,
                                 int ordinal, int same_day_count)
{
    std::string date = date_key;
    if (date_key.size() == 8) {
        for (int i = 0; i < 8; i++) {
            if (date_key[i] < '0' || date_key[i] > '9') {
                date = date_key;
                break;
            }
        }
        if (date.size() == 8 && date_key[0] >= '0' && date_key[0] <= '9')
            date = date_key.substr(0, 4) + "-" + date_key.substr(4, 2) + "-" + date_key.substr(6, 2);
    }
    std::string label = profile + " - " + date;
    if (same_day_count > 1) {
        char suffix[16];
        snprintf(suffix, sizeof(suffix), " *%d", ordinal);
        label += suffix;
    }
    return label;
}

static void apply_history_file(HWND hwnd, const std::string& path)
{
    std::wstring wpath = utf8_to_wide(path);
    LightEqConfig cfg;
    if (wpath.empty() || !load_lighteq_config(wpath.c_str(), &cfg)) {
        set_status("Could not load history");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    bool enabled = g_cfg.enabled;
    g_cfg = cfg;
    g_cfg.enabled = enabled;
    g_unsaved = true;
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (write_engine_config())
        set_status("History loaded - Save to keep");
    else
        set_status("Could not write config.txt");
    InvalidateRect(hwnd, nullptr, FALSE);
}

struct PromptState {
    const char* label;
    const char* initial;
    const char* ok_text;
    const char* cancel_text;
    bool input;
    bool alert;
    HWND hwnd;
    HWND edit;
    HBRUSH edit_brush;
    bool ok;
    bool hover_ok;
    bool hover_cancel;
    bool pressed_ok;
    bool pressed_cancel;
    std::string result;
};

static void paint_prompt(HDC dc, PromptState* st);
static void apply_title_bar(HWND hwnd);

static bool prompt_point_in(int x, int y, int l, int t, int r, int b)
{
    return x >= l && x <= r && y >= t && y <= b;
}

static void finish_prompt(HWND dlg, PromptState* st, bool ok)
{
    if (!st) {
        DestroyWindow(dlg);
        return;
    }
    if (ok && st->input && st->edit) {
        wchar_t buf[256] = {};
        GetWindowTextW(st->edit, buf, 256);
        st->result = wide_to_utf8(buf);
    }
    st->ok = ok;
    DestroyWindow(dlg);
}

static LRESULT CALLBACK prompt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PromptState* st = reinterpret_cast<PromptState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        st = reinterpret_cast<PromptState*>(cs->lpCreateParams);
        st->hwnd = hwnd;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)st);
        if (st->input) {
            HINSTANCE inst = cs->hInstance;
            std::wstring winit = utf8_to_wide(st->initial);
            HWND edit = CreateWindowExW(0, L"EDIT", winit.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                        px(32), px(52), px(346), px(22), hwnd,
                                        (HMENU)(INT_PTR)1001, inst, nullptr);
            SendMessageW(edit, WM_SETFONT, (WPARAM)g_font, TRUE);
            st->edit = edit;
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint_prompt(mem, st);
        BitBlt(hdc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        if (st) {
            HDC dc = (HDC)wp;
            SetBkColor(dc, g_theme.control);
            SetTextColor(dc, g_theme.text);
            return (LRESULT)(st->edit_brush ? st->edit_brush : GetStockObject(WHITE_BRUSH));
        }
        break;
    }
    case WM_MOUSEMOVE: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        bool ho = prompt_point_in(x, y, ok_l, 98, ok_r, 128);
        bool hc = !st->alert && prompt_point_in(x, y, 300, 98, 384, 128);
        if (ho != st->hover_ok || hc != st->hover_cancel) {
            st->hover_ok = ho;
            st->hover_cancel = hc;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st) {
            st->hover_ok = st->hover_cancel = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        if (prompt_point_in(x, y, ok_l, 98, ok_r, 128)) {
            st->pressed_ok = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        } else if (!st->alert && prompt_point_in(x, y, 300, 98, 384, 128)) {
            st->pressed_cancel = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!st)
            break;
        int x = (int)std::lround((short)LOWORD(lp) / g_scale);
        int y = (int)std::lround((short)HIWORD(lp) / g_scale);
        int ok_l = st->alert ? 168 : 206;
        int ok_r = st->alert ? 252 : 290;
        bool ok_click = st->pressed_ok && prompt_point_in(x, y, ok_l, 98, ok_r, 128);
        bool cancel_click = !st->alert && st->pressed_cancel &&
                            prompt_point_in(x, y, 300, 98, 384, 128);
        st->pressed_ok = st->pressed_cancel = false;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (ok_click) {
            finish_prompt(hwnd, st, true);
            return 0;
        }
        if (cancel_click) {
            finish_prompt(hwnd, st, false);
            return 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (st) {
            st->pressed_ok = st->pressed_cancel = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_COMMAND:
        if (!st)
            break;
        if (LOWORD(wp) == IDOK) {
            finish_prompt(hwnd, st, true);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) {
            finish_prompt(hwnd, st, false);
            return 0;
        }
        break;
    case WM_CLOSE:
        finish_prompt(hwnd, st, false);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool run_prompt(HWND owner, const char* title, const char* label, const char* initial,
                       bool input, const char* ok_text, bool alert, std::string* out)
{
    static bool registered = false;
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = prompt_proc;
        wc.hInstance = inst;
        wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPOPrompt";
        if (!RegisterClassA(&wc))
            return false;
        registered = true;
    }

    PromptState st = {};
    st.label = label;
    st.initial = initial ? initial : "";
    st.ok_text = ok_text ? ok_text : "OK";
    st.cancel_text = alert ? "" : "Cancel";
    st.input = input;
    st.alert = alert;
    st.ok = false;
    if (input)
        st.edit_brush = CreateSolidBrush(g_theme.control);

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rc = { 0, 0, px(420), px(150) };
    AdjustWindowRect(&rc, style, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int x, y;
    RECT wr;
    if (owner && IsWindowVisible(owner) && GetWindowRect(owner, &wr)) {
        x = wr.left + (wr.right - wr.left - w) / 2;
        y = wr.top + (wr.bottom - wr.top - h) / 2;
    } else {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        x = work.left + (work.right - work.left - w) / 2;
        y = work.top + (work.bottom - work.top - h) / 2;
    }

    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, "LightAPOPrompt", title,
                               style, x, y, w, h, owner, nullptr, inst, &st);
    if (!dlg) {
        if (st.edit_brush)
            DeleteObject(st.edit_brush);
        return false;
    }
    if (g_icon_big)
        SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
    apply_title_bar(dlg);

    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    if (st.edit) {
        SetFocus(st.edit);
        SendMessageA(st.edit, EM_SETSEL, 0, -1);
    }

    bool owner_enabled = owner && IsWindowEnabled(owner);
    if (owner && owner_enabled)
        EnableWindow(owner, FALSE);

    MSG msg;
    while (IsWindow(dlg) && GetMessageA(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && (msg.hwnd == dlg || IsChild(dlg, msg.hwnd))) {
            if (msg.wParam == VK_RETURN) {
                SendMessageA(dlg, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                SendMessageA(dlg, WM_COMMAND, MAKEWPARAM(st.alert ? IDOK : IDCANCEL, BN_CLICKED), 0);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (owner && owner_enabled && IsWindow(owner))
        EnableWindow(owner, TRUE);
    if (owner && IsWindow(owner) && IsWindowVisible(owner)) {
        ShowWindow(owner, SW_SHOW);
        SetForegroundWindow(owner);
    }
    if (st.edit_brush)
        DeleteObject(st.edit_brush);
    if (!st.ok)
        return false;
    if (out)
        *out = st.result;
    return true;
}

static bool prompt_text(HWND owner, const char* title, const char* label, const char* initial,
                        std::string* out)
{
    return run_prompt(owner, title, label, initial, true, "OK", false, out);
}

static bool prompt_confirm(HWND owner, const char* title, const char* message, const char* ok_text)
{
    return run_prompt(owner, title, message, "", false, ok_text, false, nullptr);
}

static bool prompt_alert(HWND owner, const char* title, const char* message)
{
    return run_prompt(owner, title, message, "", false, "OK", true, nullptr);
}

static std::string trim_copy(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    return s.substr(a, b - a);
}

static bool valid_preset_name(const std::string& raw, std::string* cleaned, const char** err)
{
    std::string n = trim_copy(raw);
    if (n.empty()) {
        *err = "Preset name cannot be empty";
        return false;
    }
    if (n.size() > 64) {
        *err = "Preset name is too long";
        return false;
    }
    if (n == "." || n == ".." || n.back() == '.') {
        *err = "Invalid preset name";
        return false;
    }
    static const char* bad = "<>:\"/\\|?*";
    for (unsigned char c : n) {
        if (c < 32 || strchr(bad, (int)c)) {
            *err = "Preset name contains invalid characters";
            return false;
        }
    }
    *cleaned = n;
    return true;
}

static void action_save_preset(HWND hwnd)
{
    if (g_profile.empty())
        return;
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (g_unsaved)
        snapshot_profile(g_profile);
    bool ok = write_engine_config();
    if (ok && !save_profile_file(g_profile, g_cfg))
        ok = false;
    if (ok)
        g_unsaved = false;
    set_status(ok ? "Preset saved" : "Could not save preset");
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void action_save_prompt(HWND hwnd)
{
    if (g_profile.empty())
        return;
    std::string raw;
    if (!prompt_text(hwnd, "Save preset", "Preset name:", g_profile.c_str(), &raw))
        return;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (_stricmp(name.c_str(), g_profile.c_str()) == 0) {
        action_save_preset(hwnd);
        return;
    }
    if (profile_exists(name)) {
        if (name == "Default") {
            set_status("Preset already exists");
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        char q[320];
        snprintf(q, sizeof(q), "Preset \"%s\" already exists. Overwrite?", name.c_str());
        if (!prompt_confirm(hwnd, "Overwrite preset", q, "Overwrite"))
            return;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (profile_exists(name))
        snapshot_profile(name);
    if (!save_profile_file(name, g_cfg)) {
        set_status("Could not save preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    g_profile = name;
    g_unsaved = false;
    scan_profile_dir();
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset saved: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void action_save_as(HWND hwnd)
{
    std::string initial = (g_profile.empty() || g_profile == "Default") ? "New preset" : g_profile;
    std::string raw;
    if (!prompt_text(hwnd, "Save preset", "Preset name:", initial.c_str(), &raw))
        return;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (profile_exists(name)) {
        if (name == "Default") {
            set_status("Preset already exists");
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        char q[320];
        snprintf(q, sizeof(q), "Preset \"%s\" already exists. Overwrite?", name.c_str());
        if (!prompt_confirm(hwnd, "Overwrite preset", q, "Overwrite"))
            return;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (profile_exists(name))
        snapshot_profile(name);
    if (!save_profile_file(name, g_cfg)) {
        set_status("Could not save preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    g_profile = name;
    g_unsaved = false;
    scan_profile_dir();
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset saved: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void action_rename_preset(HWND hwnd)
{
    if (g_profile == "Default") {
        set_status("Default preset cannot be renamed");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    std::string raw;
    if (!prompt_text(hwnd, "Rename preset", "New preset name:", g_profile.c_str(), &raw))
        return;
    std::string name;
    const char* err = "Invalid preset name";
    if (!valid_preset_name(raw, &name, &err)) {
        set_status(err);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (name == g_profile)
        return;
    if (_stricmp(name.c_str(), "Default") == 0 || profile_exists(name)) {
        set_status("Preset already exists");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    wchar_t old_path[MAX_PATH], new_path[MAX_PATH];
    if (!profile_path_for(g_profile, old_path) || !profile_path_for(name, new_path) ||
        !MoveFileExW(old_path, new_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        set_status("Could not rename preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    g_profile = name;
    scan_profile_dir();
    save_active_profile_name();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset renamed: %s", name.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void action_delete_preset(HWND hwnd)
{
    if (g_profile == "Default") {
        set_status("Default preset cannot be deleted");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    std::string del = g_profile;
    char q[320];
    snprintf(q, sizeof(q), "Delete preset \"%s\"?", del.c_str());
    if (!prompt_confirm(hwnd, "Delete preset", q, "Delete"))
        return;
    snapshot_profile(del);
    wchar_t path[MAX_PATH];
    if (!profile_path_for(del, path) || !DeleteFileW(path)) {
        set_status("Could not delete preset");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    scan_profile_dir();
    g_profile = profile_exists("Default") ? "Default"
               : (g_profiles.empty() ? "Default" : g_profiles[0]);
    g_unsaved = false;
    LightEqConfig cfg;
    bool was_enabled = g_cfg.enabled;
    if (load_profile_file(g_profile, &cfg)) {
        g_cfg = cfg;
        g_cfg.enabled = was_enabled;
    } else {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = was_enabled;
    }
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    save_active_profile_name();
    write_engine_config();
    char buf[200];
    snprintf(buf, sizeof(buf), "Preset deleted: %s", del.c_str());
    set_status(buf);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void handle_profile_cmd(HWND hwnd, int cmd)
{
    if (cmd >= PROFILE_ID_BASE && cmd < PROFILE_ID_BASE + (int)g_profiles.size()) {
        std::string name = g_profiles[cmd - PROFILE_ID_BASE];
        select_profile(hwnd, name);
    } else if (cmd == PROFILE_ID_SAVE) {
        action_save_prompt(hwnd);
    } else if (cmd == PROFILE_ID_SAVE_AS) {
        action_save_as(hwnd);
    } else if (cmd == PROFILE_ID_RENAME) {
        action_rename_preset(hwnd);
    } else if (cmd == PROFILE_ID_DELETE) {
        action_delete_preset(hwnd);
    } else if (cmd >= HISTORY_ID_BASE && cmd < HISTORY_ID_BASE + (int)g_history_files.size()) {
        apply_history_file(hwnd, g_history_files[cmd - HISTORY_ID_BASE]);
    }
}

static void show_profile_menu(HWND hwnd)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    for (size_t i = 0; i < g_profiles.size(); i++) {
        UINT flags = MF_STRING | (g_profiles[i] == g_profile ? MF_CHECKED : 0);
        std::wstring wlabel = utf8_to_wide(g_profiles[i]);
        AppendMenuW(menu, flags, PROFILE_ID_BASE + (int)i, wlabel.c_str());
    }
    list_history_files(g_profile);
    HMENU hist_menu = CreatePopupMenu();
    if (hist_menu) {
        if (g_history_files.empty()) {
            AppendMenuA(hist_menu, MF_STRING | MF_GRAYED, 0, "(no history)");
        } else {
            int max_entries = (int)g_history_files.size();
            if (max_entries > 20)
                max_entries = 20;
            std::string entry_date_key[20];
            for (int i = 0; i < max_entries; i++)
                entry_date_key[i] = history_date_key(g_history_files[i]);
            for (int i = 0; i < max_entries; i++) {
                int ordinal = 1, same_day = 0;
                for (int j = 0; j < max_entries; j++) {
                    if (entry_date_key[j] == entry_date_key[i]) {
                        same_day++;
                        if (j < i)
                            ordinal++;
                    }
                }
                std::string label = history_label(g_profile, entry_date_key[i], ordinal, same_day);
                std::wstring wlabel = utf8_to_wide(label);
                AppendMenuW(hist_menu, MF_STRING, HISTORY_ID_BASE + i, wlabel.c_str());
            }
        }
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)hist_menu, "History");
    }
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING, PROFILE_ID_SAVE, "Save preset");
    AppendMenuA(menu, MF_STRING, PROFILE_ID_SAVE_AS, "Save as new preset...");
    UINT ro = (g_profile == "Default") ? MF_GRAYED : 0;
    AppendMenuA(menu, MF_STRING | ro, PROFILE_ID_RENAME, "Rename preset...");
    AppendMenuA(menu, MF_STRING | ro, PROFILE_ID_DELETE, "Delete preset");

    POINT pt;
    pt.x = px((float)kProfileL);
    pt.y = px((float)(kProfileB + 2));
    ClientToScreen(hwnd, &pt);
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    handle_profile_cmd(hwnd, cmd);
}

static DWORD reg_get_dword(const wchar_t* name, DWORD def)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\LightAPO", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return def;
    DWORD value = def, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value, &size) != ERROR_SUCCESS ||
        type != REG_DWORD)
        value = def;
    RegCloseKey(key);
    return value;
}

static void reg_set_dword(const wchar_t* name, DWORD value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\LightAPO", 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
}

static std::wstring reg_get_string(const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\LightAPO", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return std::wstring();
    DWORD type = 0, size = 0;
    std::wstring value;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        type == REG_SZ && size >= sizeof(wchar_t)) {
        value.resize(size / sizeof(wchar_t));
        if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value[0], &size) == ERROR_SUCCESS &&
            type == REG_SZ) {
            while (!value.empty() && value.back() == L'\0')
                value.pop_back();
        } else {
            value.clear();
        }
    }
    RegCloseKey(key);
    return value;
}

static void reg_set_string(const wchar_t* name, const std::wstring& value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\LightAPO", 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

static std::string wide_to_utf8(const std::wstring& w)
{
    if (w.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring utf8_to_wide(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
    return out;
}

static void log_line(const char* fmt, ...)
{
    wchar_t path[MAX_PATH];
    if (swprintf_s(path, MAX_PATH, L"%s\\lightapo.log", lighteq_data_dir()) <= 0)
        return;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &fad) &&
        (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 512 * 1024)) {
        wchar_t old_path[MAX_PATH];
        if (swprintf_s(old_path, MAX_PATH, L"%s\\lightapo.log.old", lighteq_data_dir()) > 0)
            MoveFileExW(path, old_path, MOVEFILE_REPLACE_EXISTING);
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"ab") != 0 || !f)
        return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u ",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

static bool is_startup_enabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    wchar_t buf[1024];
    DWORD size = sizeof(buf), type = 0;
    bool enabled = false;
    if (RegQueryValueExW(key, L"LightAPO", nullptr, &type, (BYTE*)buf, &size) == ERROR_SUCCESS &&
        type == REG_SZ) {
        size_t chars = size / sizeof(wchar_t);
        if (chars >= 1024)
            buf[1023] = L'\0';
        else
            buf[chars] = L'\0';
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH) != 0) {
            std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --minimized";
            enabled = _wcsicmp(buf, cmd.c_str()) == 0;
        }
    }
    RegCloseKey(key);
    return enabled;
}

static void set_startup_enabled(HWND hwnd, bool enable)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                        0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        set_status("Could not update startup setting");
        return;
    }
    if (enable) {
        wchar_t exe[MAX_PATH];
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) {
            RegCloseKey(key);
            set_status("Could not update startup setting");
            return;
        }
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --minimized";
        LONG rc = RegSetValueExW(key, L"LightAPO", 0, REG_SZ,
                                 (const BYTE*)cmd.c_str(),
                                 (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
        set_status(rc == ERROR_SUCCESS ? "Start with Windows enabled" : "Could not update startup setting");
    } else {
        LONG rc = RegDeleteValueW(key, L"LightAPO");
        RegCloseKey(key);
        set_status(rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND
                       ? "Start with Windows disabled" : "Could not update startup setting");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void save_window_position(HWND hwnd)
{
    RECT rc;
    if (!GetWindowRect(hwnd, &rc))
        return;
    reg_set_dword(L"WindowX", (DWORD)(LONG)rc.left);
    reg_set_dword(L"WindowY", (DWORD)(LONG)rc.top);
}

static void load_settings()
{
    g_minimize_on_close = reg_get_dword(L"MinimizeOnClose", 1) != 0;
    g_always_on_top = reg_get_dword(L"AlwaysOnTop", 0) != 0;
    g_start_minimized = reg_get_dword(L"StartMinimized", 0) != 0;
    g_remember_pos = reg_get_dword(L"RememberWindowPosition", 0) != 0;
    DWORD rec_src = reg_get_dword(L"RecorderSource", RECORDER_SOURCE_STEREO);
    if (rec_src > RECORDER_SOURCE_BOTH)
        rec_src = RECORDER_SOURCE_STEREO;
    g_rec_source = (int)rec_src;
    g_rec_auto_level = reg_get_dword(L"RecorderAutoLevel", 1) != 0;
    g_clip_guard = reg_get_dword(L"AutoClip", 0) != 0;
    int mic_tenths = (int)reg_get_dword(L"RecorderMicDb", 0);
    int stereo_tenths = (int)reg_get_dword(L"RecorderStereoDb", 0);
    if (mic_tenths < -240) mic_tenths = -240;
    if (mic_tenths > 240) mic_tenths = 240;
    if (stereo_tenths < -240) stereo_tenths = -240;
    if (stereo_tenths > 240) stereo_tenths = 240;
    g_rec_mic_db = (float)mic_tenths / 10.0f;
    g_rec_stereo_db = (float)stereo_tenths / 10.0f;
    g_update_auto = reg_get_dword(L"UpdateCheckEnabled", 1) != 0;
    g_update_latest = wide_to_utf8(reg_get_string(L"UpdateLatestVersion"));
    g_update_url = wide_to_utf8(reg_get_string(L"UpdateLatestUrl"));
    g_update_checked = reg_get_dword(L"UpdateLastCheck", 0) != 0;
}

static void refresh_settings_cache()
{
    g_minimize_on_close = reg_get_dword(L"MinimizeOnClose", 1) != 0;
    g_always_on_top = reg_get_dword(L"AlwaysOnTop", 0) != 0;
    g_start_minimized = reg_get_dword(L"StartMinimized", 0) != 0;
    g_remember_pos = reg_get_dword(L"RememberWindowPosition", 0) != 0;
    g_update_auto = reg_get_dword(L"UpdateCheckEnabled", 1) != 0;
    g_realtek_popup_disabled = g_realtek_detected && rtk_popup_disabled();
}

static void load_audio_driver_info()
{
    g_realtek_detected = false;
    g_driver_name.clear();
    g_driver_version.clear();
    HKEY cls = nullptr;
    const wchar_t* cls_path =
        L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e96c-e325-11ce-bfc1-08002be10318}";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, cls_path, 0, KEY_READ, &cls) != ERROR_SUCCESS)
        return;
    for (DWORD i = 0;; i++) {
        wchar_t sub[64];
        DWORD len = 64;
        if (RegEnumKeyExW(cls, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY dev = nullptr;
        if (RegOpenKeyExW(cls, sub, 0, KEY_READ, &dev) != ERROR_SUCCESS)
            continue;
        wchar_t desc[256] = {};
        DWORD size = sizeof(desc), type = 0;
        bool match = false;
        if (RegQueryValueExW(dev, L"DriverDesc", nullptr, &type, (BYTE*)desc, &size) == ERROR_SUCCESS &&
            type == REG_SZ) {
            if (wcsstr(desc, L"Realtek") || wcsstr(desc, L"REALTEK") || wcsstr(desc, L"realtek"))
                match = true;
        }
        if (match) {
            g_realtek_detected = true;
            g_driver_name = wide_to_utf8(desc);
            wchar_t ver[128] = {};
            size = sizeof(ver);
            type = 0;
            if (RegQueryValueExW(dev, L"DriverVersion", nullptr, &type, (BYTE*)ver, &size) == ERROR_SUCCESS &&
                type == REG_SZ) {
                g_driver_version = wide_to_utf8(ver);
            }
            RegCloseKey(dev);
            break;
        }
        RegCloseKey(dev);
    }
    RegCloseKey(cls);
    if (g_realtek_detected)
        log_line("audio driver detected: %s %s", g_driver_name.c_str(), g_driver_version.c_str());
    else
        log_line("audio driver: no Realtek driver detected");
}

static bool realtek_popup_disabled()
{
    return rtk_popup_disabled();
}

static void set_realtek_popup_disabled(bool disable)
{
    if (rtk_set_popup_disabled(disable)) {
        g_realtek_popup_disabled = disable;
        set_status(disable ? "Front panel popup disabled" : "Front panel popup enabled");
    } else {
        set_status("Could not update Realtek setting");
    }
}

static bool mpo_disabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\Dwm", 0,
                      KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD value = 0, size = sizeof(value), type = 0;
    bool disabled = RegQueryValueExW(key, L"OverlayTestMode", nullptr, &type,
                                     (BYTE*)&value, &size) == ERROR_SUCCESS &&
                    type == REG_DWORD && value == 5;
    RegCloseKey(key);
    return disabled;
}

static bool run_elevated_reg(const wchar_t* args)
{
    wchar_t reg_exe[MAX_PATH];
    if (GetSystemDirectoryW(reg_exe, MAX_PATH) == 0)
        return false;
    wcscat_s(reg_exe, MAX_PATH, L"\\reg.exe");

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"runas";
    sei.lpFile = reg_exe;
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei))
        return false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 5000);
        CloseHandle(sei.hProcess);
    }
    return true;
}

static bool set_mpo_disabled(bool disable)
{
    wchar_t args[512];
    if (disable) {
        swprintf_s(args, L"add \"HKLM\\SOFTWARE\\Microsoft\\Windows\\Dwm\" /v OverlayTestMode "
                         L"/t REG_DWORD /d 5 /f");
    } else {
        swprintf_s(args, L"delete \"HKLM\\SOFTWARE\\Microsoft\\Windows\\Dwm\" /v OverlayTestMode /f");
    }
    if (!run_elevated_reg(args))
        return false;
    return disable ? mpo_disabled() : !mpo_disabled();
}

static bool setting_is_on(int id)
{
    switch (id) {
    case SETTINGS_ID_REALTEK_POPUP: return g_realtek_detected && rtk_popup_disabled();
    case SETTINGS_ID_MPO: return mpo_disabled();
    case SETTINGS_ID_STARTUP: return is_startup_enabled();
    case SETTINGS_ID_CLOSE_TRAY: return reg_get_dword(L"MinimizeOnClose", 1) != 0;
    case SETTINGS_ID_TOPMOST: return reg_get_dword(L"AlwaysOnTop", 0) != 0;
    case SETTINGS_ID_START_MIN: return reg_get_dword(L"StartMinimized", 0) != 0;
    case SETTINGS_ID_REMEMBER_POS: return reg_get_dword(L"RememberWindowPosition", 0) != 0;
    case SETTINGS_ID_UPDATE_AUTO: return g_update_auto;
    }
    return false;
}

static void toggle_setting(HWND hwnd, int id)
{
    if (id == SETTINGS_ID_REALTEK_POPUP) {
        if (!g_realtek_detected) {
            set_status("Realtek audio driver not detected");
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        set_realtek_popup_disabled(!rtk_popup_disabled());
    } else if (id == SETTINGS_ID_MPO) {
        bool target = !mpo_disabled();
        if (set_mpo_disabled(target)) {
            prompt_alert(hwnd, "Restart required",
                         target ? "MPO disabled.\n\nRestart Windows to apply the change."
                                : "MPO restored.\n\nRestart Windows to apply the change.");
            set_status(target ? "MPO disabled - restart required"
                              : "MPO restored - restart required");
        } else {
            set_status("Could not update MPO setting (administrator permission required)");
        }
    } else if (id == SETTINGS_ID_STARTUP) {
        set_startup_enabled(hwnd, !is_startup_enabled());
    } else if (id == SETTINGS_ID_CLOSE_TRAY) {
        g_minimize_on_close = reg_get_dword(L"MinimizeOnClose", 1) == 0;
        reg_set_dword(L"MinimizeOnClose", g_minimize_on_close ? 1 : 0);
        set_status(g_minimize_on_close ? "Close to tray enabled" : "Close will quit");
    } else if (id == SETTINGS_ID_TOPMOST) {
        g_always_on_top = reg_get_dword(L"AlwaysOnTop", 0) == 0;
        reg_set_dword(L"AlwaysOnTop", g_always_on_top ? 1 : 0);
        SetWindowPos(hwnd, g_always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        set_status(g_always_on_top ? "Always on top enabled" : "Always on top disabled");
    } else if (id == SETTINGS_ID_START_MIN) {
        g_start_minimized = reg_get_dword(L"StartMinimized", 0) == 0;
        reg_set_dword(L"StartMinimized", g_start_minimized ? 1 : 0);
        set_status(g_start_minimized ? "Start minimized enabled" : "Start minimized disabled");
    } else if (id == SETTINGS_ID_REMEMBER_POS) {
        g_remember_pos = reg_get_dword(L"RememberWindowPosition", 0) == 0;
        reg_set_dword(L"RememberWindowPosition", g_remember_pos ? 1 : 0);
        if (g_remember_pos)
            save_window_position(hwnd);
        set_status(g_remember_pos ? "Remember window position enabled"
                                  : "Remember window position disabled");
    } else if (id == SETTINGS_ID_UPDATE_AUTO) {
        g_update_auto = !g_update_auto;
        reg_set_dword(L"UpdateCheckEnabled", g_update_auto ? 1 : 0);
        set_status(g_update_auto ? "Automatic update check enabled"
                                 : "Automatic update check disabled");
        if (g_update_auto)
            maybe_auto_update_check(hwnd);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static std::string mic_format_label(const RtkCaptureFormat& f)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "%dHz %dBits", f.sample_rate, f.bits);
    return buf;
}

static bool mic_format_same(const RtkCaptureFormat& a, const RtkCaptureFormat& b)
{
    return a.sample_rate == b.sample_rate && a.bits == b.bits && a.channels == b.channels;
}

static void refresh_microphone_state()
{
    g_mic_available = rtk_audio_init() && !rtk_mic_endpoint_id().empty();
    if (!g_mic_available)
        return;
    float scalar = 1.0f;
    bool muted = false;
    if (rtk_mic_read_volume(&scalar, &muted)) {
        g_mic_volume = scalar;
        g_mic_muted = muted;
    }
    float db = 0.0f, mn = 0.0f, mx = 0.0f, st = 0.0f;
    g_mic_boost_ok = rtk_mic_read_boost(&db, &mn, &mx, &st);
    if (g_mic_boost_ok) {
        g_mic_boost_db = db;
        g_mic_boost_min = mn;
        g_mic_boost_max = mx;
        g_mic_boost_step = st > 0.0f ? st : 1.0f;
    }
    g_mic_ns_ok = rtk_mic_read_ns(&g_mic_ns);
    g_mic_aec_ok = rtk_mic_read_aec(&g_mic_aec);
    g_mic_format_ok = rtk_mic_get_format(&g_mic_format);
    rtk_mic_list_formats(&g_mic_formats);
    if (g_mic_format_ok) {
        bool found = false;
        for (auto& f : g_mic_formats) {
            if (mic_format_same(f, g_mic_format)) {
                found = true;
                break;
            }
        }
        if (!found) {
            g_mic_formats.push_back(g_mic_format);
            std::sort(g_mic_formats.begin(), g_mic_formats.end(),
                      [](const RtkCaptureFormat& a, const RtkCaptureFormat& b) {
                          if (a.sample_rate != b.sample_rate)
                              return a.sample_rate < b.sample_rate;
                          return a.bits < b.bits;
                      });
        }
    }
}

static void refresh_connectors_state()
{
    g_conn_popup_disabled = rtk_popup_disabled();
    g_realtek_popup_disabled = g_conn_popup_disabled;
    g_conn_rec_separate = false;
    rtk_get_recording_separate(&g_conn_rec_separate);
    g_conn_pins.clear();
    rtk_get_jack_pins(&g_conn_pins);
}

static void set_mic_format_by_index(HWND hwnd, int index)
{
    if (index < 0 || index >= (int)g_mic_formats.size())
        return;
    RtkCaptureFormat target = g_mic_formats[index];
    if (rtk_mic_set_format(target)) {
        refresh_microphone_state();
        std::string msg = "Default format: " + mic_format_label(target);
        set_status(msg.c_str());
    } else {
        set_status("Could not change default format");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void show_mic_format_menu(HWND hwnd)
{
    if (!g_mic_format_ok || g_mic_formats.empty()) {
        set_status("Microphone format unavailable");
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    for (size_t i = 0; i < g_mic_formats.size(); i++) {
        std::string label = mic_format_label(g_mic_formats[i]);
        UINT flags = MF_STRING;
        if (g_mic_format_ok && mic_format_same(g_mic_formats[i], g_mic_format))
            flags |= MF_CHECKED;
        AppendMenuA(menu, flags, FORMAT_ID_BASE + (int)i, label.c_str());
    }
    POINT pt;
    pt.x = px((float)kMicFmtFieldL);
    pt.y = px((float)(kMicFmtFieldB + 2));
    ClientToScreen(hwnd, &pt);
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    if (cmd >= FORMAT_ID_BASE && cmd < FORMAT_ID_BASE + (int)g_mic_formats.size())
        set_mic_format_by_index(hwnd, cmd - FORMAT_ID_BASE);
}

static const char* recorder_source_name(int src)
{
    switch (src) {
    case RECORDER_SOURCE_MIC: return "Microphone";
    case RECORDER_SOURCE_BOTH: return "Microphone + Stereo mix";
    default: return "Stereo mix (system audio)";
    }
}

static void show_recorder_source_menu(HWND hwnd)
{
    if (recorder_is_recording())
        return;
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const struct { int source; const char* label; } items[] = {
        { RECORDER_SOURCE_MIC, "Microphone" },
        { RECORDER_SOURCE_STEREO, "Stereo mix (system audio)" },
        { RECORDER_SOURCE_BOTH, "Microphone + Stereo mix" }
    };
    for (int i = 0; i < 3; i++) {
        UINT flags = MF_STRING | (g_rec_source == items[i].source ? MF_CHECKED : 0);
        AppendMenuA(menu, flags, REC_SOURCE_ID_BASE + items[i].source, items[i].label);
    }
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING | (g_rec_auto_level ? MF_CHECKED : 0), REC_AUTO_ID,
                "Auto-level mic + stereo mix");
    POINT pt;
    pt.x = px((float)(kRecSettingsR - 160));
    pt.y = px((float)(kRecSettingsB + 4));
    ClientToScreen(hwnd, &pt);
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    if (cmd >= REC_SOURCE_ID_BASE && cmd <= REC_SOURCE_ID_BASE + RECORDER_SOURCE_BOTH) {
        g_rec_source = cmd - REC_SOURCE_ID_BASE;
        reg_set_dword(L"RecorderSource", (DWORD)g_rec_source);
        std::string msg = std::string("Recording source: ") + recorder_source_name(g_rec_source);
        set_status(msg.c_str());
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd == REC_AUTO_ID) {
        g_rec_auto_level = !g_rec_auto_level;
        reg_set_dword(L"RecorderAutoLevel", g_rec_auto_level ? 1 : 0);
        recorder_set_auto_level(g_rec_auto_level);
        set_status(g_rec_auto_level ? "Auto-level enabled for mic + stereo mix"
                                    : "Auto-level disabled - manual levels");
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static void show_native_notification(HWND hwnd, const char* title, const char* body)
{
    (void)hwnd;
    if (!g_tray_added)
        return;
    NOTIFYICONDATAA nid = g_nid;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    lstrcpynA(nid.szInfoTitle, title, sizeof(nid.szInfoTitle));
    lstrcpynA(nid.szInfo, body, sizeof(nid.szInfo));
    Shell_NotifyIconA(NIM_MODIFY, &nid);
}

struct UpdateResult {
    bool manual;
    bool ok;
    std::string latest;
    std::string url;
};

struct UpdateJob {
    HWND hwnd;
    bool manual;
};

static bool update_available()
{
    if (g_update_latest.empty())
        return false;
    AppVersion current{ LIGHTAPO_VERSION_MAJOR, LIGHTAPO_VERSION_MINOR, LIGHTAPO_VERSION_PATCH };
    return version_is_newer(g_update_latest.c_str(), current);
}

static bool http_get_latest_release(std::string& body)
{
    HINTERNET session = WinHttpOpen(L"LightAPO/" LIGHTAPO_VERSION_WIDE,
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        session = WinHttpOpen(L"LightAPO/" LIGHTAPO_VERSION_WIDE,
                              WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return false;
    WinHttpSetTimeouts(session, 3000, 3000, 3000, 5000);
    HINTERNET connect = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connect) {
        WinHttpCloseHandle(session);
        return false;
    }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET",
                                           L"/repos/LeSoviet/LightAPO/releases/latest",
                                           nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    bool ok = false;
    if (request) {
        const wchar_t* headers =
            L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        if (WinHttpSendRequest(request, headers, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0, status_size = sizeof(status);
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                    WINHTTP_NO_HEADER_INDEX) &&
                status == 200) {
                DWORD available = 0;
                while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
                    if (body.size() + available > 262144)
                        break;
                    std::string chunk((size_t)available, '\0');
                    DWORD read = 0;
                    if (!WinHttpReadData(request, &chunk[0], available, &read) || read == 0)
                        break;
                    body.append(chunk.data(), (size_t)read);
                }
                ok = !body.empty();
            }
        }
        WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

static DWORD WINAPI update_check_thread(LPVOID param)
{
    UpdateJob* job = (UpdateJob*)param;
    HWND hwnd = job->hwnd;
    UpdateResult* res = new UpdateResult();
    res->manual = job->manual;
    res->ok = false;
    delete job;

    std::string body;
    if (http_get_latest_release(body)) {
        std::string version, url;
        if (parse_latest_release(body, &version, &url)) {
            res->ok = true;
            res->latest = version;
            res->url = url;
        }
    }
    if (!PostMessageA(hwnd, WM_UPDATE_RESULT, 0, (LPARAM)res))
        delete res;
    return 0;
}

static void start_update_check(HWND hwnd, bool manual)
{
    if (g_update_checking)
        return;
    g_update_checking = true;
    g_update_error = false;
    if (manual)
        set_status("Checking for updates...");
    UpdateJob* job = new UpdateJob();
    job->hwnd = hwnd;
    job->manual = manual;
    HANDLE thread = CreateThread(nullptr, 0, update_check_thread, job, 0, nullptr);
    if (!thread) {
        delete job;
        g_update_checking = false;
        g_update_error = true;
        log_line("update check: could not start worker thread");
        if (manual)
            set_status("Could not check for updates");
        return;
    }
    CloseHandle(thread);
    if (g_view == 1)
        InvalidateRect(hwnd, nullptr, FALSE);
}

static void notify_update_once(HWND hwnd)
{
    if (!update_available())
        return;
    std::wstring latest_w = utf8_to_wide(g_update_latest);
    if (reg_get_string(L"UpdateNotifiedVersion") == latest_w)
        return;
    std::string body = "Version " + g_update_latest + " is available. Open More to get it.";
    show_native_notification(hwnd, "LightAPO update available", body.c_str());
    reg_set_string(L"UpdateNotifiedVersion", latest_w);
}

static void maybe_auto_update_check(HWND hwnd)
{
    if (!g_update_auto || g_update_checking)
        return;
    DWORD now = (DWORD)time(nullptr);
    DWORD last = reg_get_dword(L"UpdateLastCheck", 0);
    bool recent = last != 0 && now >= last && (now - last) < 86400;
    if (recent) {
        notify_update_once(hwnd);
        return;
    }
    start_update_check(hwnd, false);
}

static void handle_update_result(HWND hwnd, UpdateResult* res)
{
    g_update_checking = false;
    g_update_checked = true;
    if (res->ok) {
        g_update_error = false;
        reg_set_dword(L"UpdateLastCheck", (DWORD)time(nullptr));
        g_update_latest = res->latest;
        g_update_url = res->url;
        reg_set_string(L"UpdateLatestVersion", utf8_to_wide(g_update_latest));
        reg_set_string(L"UpdateLatestUrl", utf8_to_wide(g_update_url));
        log_line("update check ok (%s): latest=%s current=" LIGHTAPO_VERSION_ANSI,
                 res->manual ? "manual" : "auto", g_update_latest.c_str());
        if (update_available()) {
            notify_update_once(hwnd);
            if (res->manual)
                set_status("Update available");
        } else if (res->manual) {
            set_status("LightAPO is up to date");
        }
    } else {
        g_update_error = true;
        log_line("update check failed (%s)", res->manual ? "manual" : "auto");
        if (res->manual)
            set_status("Could not check for updates");
    }
    if (g_view == 1)
        InvalidateRect(hwnd, nullptr, FALSE);
}

static void open_update_url()
{
    if (g_update_url.rfind("https://github.com/LeSoviet/LightAPO/releases/", 0) != 0)
        return;
    std::wstring url = utf8_to_wide(g_update_url);
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static const wchar_t* kApoClsidW = L"{71D47AA9-D7AF-41F5-AE25-1C079DF0E33A}";
static const wchar_t* kEfxValueName = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},7";
static const wchar_t* kSfxValueName = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},5";

static std::wstring reg_read_value(HKEY root, const wchar_t* subkey, const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return std::wstring();
    DWORD type = 0, size = 0;
    std::wstring value;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size >= sizeof(wchar_t)) {
        value.resize(size / sizeof(wchar_t));
        if (RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value[0], &size) != ERROR_SUCCESS)
            value.clear();
        else
            while (!value.empty() && value.back() == L'\0')
                value.pop_back();
    }
    RegCloseKey(key);
    return value;
}

static void append_line(std::string& out, const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, args);
    va_end(args);
    out += buf;
    out += "\n";
}

static bool copy_text_to_clipboard(HWND owner, const std::string& utf8)
{
    std::wstring text = utf8_to_wide(utf8);
    if (text.empty())
        return false;
    if (!OpenClipboard(owner))
        return false;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
            memcpy(dst, text.c_str(), bytes);
            GlobalUnlock(mem);
            if (SetClipboardData(CF_UNICODETEXT, mem))
                ok = true;
        }
        if (!ok)
            GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

static std::string tail_of_file(const std::wstring& path, DWORD max_bytes, int max_lines)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return "(not found)";
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        return "(unreadable)";
    }
    long long start = size.QuadPart > (long long)max_bytes
                          ? size.QuadPart - (long long)max_bytes : 0;
    LARGE_INTEGER pos = {};
    pos.QuadPart = start;
    SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
    std::string data((size_t)(size.QuadPart - start), '\0');
    DWORD read = 0;
    if (!data.empty() && !ReadFile(h, &data[0], (DWORD)data.size(), &read, nullptr))
        read = 0;
    CloseHandle(h);
    data.resize(read);
    if (start > 0) {
        size_t nl = data.find('\n');
        if (nl != std::string::npos)
            data.erase(0, nl + 1);
    }
    if (max_lines > 0) {
        int lines = 0;
        for (size_t i = data.size(); i > 0; i--) {
            if (data[i - 1] == '\n' && ++lines > max_lines) {
                data.erase(0, i);
                break;
            }
        }
    }
    while (!data.empty() && (data.back() == '\n' || data.back() == '\r'))
        data.pop_back();
    return data.empty() ? "(empty)" : data;
}

static std::string describe_audio_endpoints()
{
    std::string out;
    const wchar_t* render =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, render, 0, KEY_READ, &root) != ERROR_SUCCESS)
        return "Endpoints: cannot open MMDevices Render key\n";
    DWORD index = 0;
    int count = 0;
    for (;;) {
        wchar_t guid[128] = {};
        DWORD len = 128;
        if (RegEnumKeyExW(root, index++, guid, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        std::wstring base = std::wstring(render) + L"\\" + guid;
        std::wstring fx = base + L"\\FxProperties";
        std::wstring props = base + L"\\Properties";
        std::wstring name = reg_read_value(HKEY_LOCAL_MACHINE, props.c_str(),
                                           L"{b3f8fa53-0004-438e-9003-51a46e139bfc},6");
        if (name.empty())
            name = reg_read_value(HKEY_LOCAL_MACHINE, props.c_str(),
                                  L"{a45c254e-df1c-4efd-8020-67d146a850e0},2");
        std::wstring efx = reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kEfxValueName);
        std::wstring sfx = reg_read_value(HKEY_LOCAL_MACHINE, fx.c_str(), kSfxValueName);
        HKEY ep = nullptr;
        DWORD state = 0xFFFFFFFF, state_size = sizeof(state), state_type = 0;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base.c_str(), 0, KEY_READ, &ep) == ERROR_SUCCESS) {
            RegQueryValueExW(ep, L"DeviceState", nullptr, &state_type, (BYTE*)&state, &state_size);
            RegCloseKey(ep);
        }
        bool ours = _wcsicmp(efx.c_str(), kApoClsidW) == 0;
        std::string label = wide_to_utf8(name);
        for (char& c : label) {
            if (c == '\r' || c == '\n' || c == '\t')
                c = ' ';
        }
        append_line(out, "Endpoint %s | state=%lu | LightAPO=%s | name=%s | EFX=%s | SFX=%s",
                    wide_to_utf8(guid).c_str(),
                    (unsigned long)state,
                    ours ? "yes" : "no",
                    label.empty() ? "(unknown)" : label.c_str(),
                    efx.empty() ? "(none)" : wide_to_utf8(efx).c_str(),
                    sfx.empty() ? "(none)" : wide_to_utf8(sfx).c_str());
        count++;
    }
    RegCloseKey(root);
    if (count == 0)
        out += "Endpoints: none found\n";
    return out;
}

static std::string format_unix_time(DWORD t)
{
    if (t == 0)
        return "never";
    time_t tt = (time_t)t;
    tm local = {};
    if (localtime_s(&local, &tt) != 0)
        return "unknown";
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
    return buf;
}

static std::string sanitize_report_paths(const std::string& text)
{
    wchar_t profile_w[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile_w, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return text;
    std::string needle = wide_to_utf8(profile_w);
    if (needle.empty())
        return text;
    const std::string replacement = "%USERPROFILE%";
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        bool match = i + needle.size() <= text.size();
        for (size_t j = 0; match && j < needle.size(); j++) {
            char a = text[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b)
                match = false;
        }
        if (match) {
            out += replacement;
            i += needle.size();
        } else {
            out += text[i++];
        }
    }
    return out;
}

static std::string build_diagnostics_report()
{
    std::string out;
    out += "LightAPO diagnostics\n";
    out += "====================\n";
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    append_line(out, "Version: %s", LIGHTAPO_VERSION_ANSI);
    append_line(out, "Executable: %s", wide_to_utf8(exe).c_str());
    append_line(out, "Data directory: %s", wide_to_utf8(lighteq_data_dir()).c_str());

    std::wstring product = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName");
    std::wstring display = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion");
    std::wstring build = reg_read_value(
        HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuild");
    DWORD ubr = 0, ubr_size = sizeof(ubr), ubr_type = 0;
    HKEY cv = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_READ, &cv) == ERROR_SUCCESS) {
        RegQueryValueExW(cv, L"UBR", nullptr, &ubr_type, (BYTE*)&ubr, &ubr_size);
        RegCloseKey(cv);
    }
    std::wstring os_name = product;
    if (_wtoi(build.c_str()) >= 22000 && product.find(L"Windows 10") != std::wstring::npos)
        os_name = L"Windows 11";
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"unknown";
    GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH);
    append_line(out, "OS: %s %s build %s.%lu",
                wide_to_utf8(os_name).c_str(), wide_to_utf8(display).c_str(),
                wide_to_utf8(build).c_str(), (unsigned long)ubr);
    append_line(out, "Locale: %s | UI scale: %.2f | Theme: %s | DPI-aware x64",
                wide_to_utf8(locale).c_str(), g_scale, g_dark ? "dark" : "light");

    out += "\n[Settings]\n";
    append_line(out, "EQ: %s | preamp=%.2f dB | low shelf=%.2f dB @ %.0f Hz | bands=%d",
                g_cfg.enabled ? "enabled" : "bypassed", g_cfg.preamp_db,
                g_cfg.lowshelf_gain_db, g_cfg.lowshelf_fc, (int)g_cfg.bands.size());
    char rel_buf[32];
    if (g_cfg.limiter_release_ms <= 0.0)
        snprintf(rel_buf, sizeof(rel_buf), "auto");
    else
        snprintf(rel_buf, sizeof(rel_buf), "%.0f ms", g_cfg.limiter_release_ms);
    append_line(out, "Limiter: %s | ceiling=%.0f dB | release=%s",
                g_cfg.limiter_enabled ? "on" : "off", g_cfg.limiter_ceiling_db, rel_buf);
    append_line(out, "Profile: %s | profiles available: %d", g_profile.c_str(), (int)g_profiles.size());
    append_line(out, "Auto clip: %s | Startup: %s | Close to tray: %s | Always on top: %s",
                g_clip_guard ? "on" : "off", is_startup_enabled() ? "on" : "off",
                g_minimize_on_close ? "on" : "off", g_always_on_top ? "on" : "off");
    append_line(out, "Start minimized: %s | Remember position: %s | MPO disabled: %s",
                g_start_minimized ? "on" : "off", g_remember_pos ? "on" : "off",
                mpo_disabled() ? "yes" : "no");

    out += "\n[Realtek / audio]\n";
    append_line(out, "Realtek driver detected: %s | name=%s | version=%s",
                g_realtek_detected ? "yes" : "no",
                g_driver_name.empty() ? "(none)" : g_driver_name.c_str(),
                g_driver_version.empty() ? "(none)" : g_driver_version.c_str());
    append_line(out, "Mic page available: %s | popup disabled: %s | connectors: %d",
                g_mic_available ? "yes" : "no",
                g_realtek_detected ? (rtk_popup_disabled() ? "yes" : "no") : "n/a",
                (int)g_conn_pins.size());
    append_line(out, "PinConfigOverrideVerbs key: %s",
                rtk_pin_config_present() ? "present" : "missing");
    if (g_mic_format_ok)
        append_line(out, "Mic format: %d Hz %d-bit %d ch | mic boost: %.1f dB",
                    g_mic_format.sample_rate, g_mic_format.bits, g_mic_format.channels,
                    g_mic_boost_db);
    append_line(out, "Recorder: source=%s | auto-level=%s | mic=%.1f dB | stereo=%.1f dB",
                recorder_source_name(g_rec_source), g_rec_auto_level ? "on" : "off",
                g_rec_mic_db, g_rec_stereo_db);

    out += "\n[APO registration]\n";
    std::wstring reg_clsid = L"SOFTWARE\\Classes\\CLSID\\";
    reg_clsid += kApoClsidW;
    std::wstring inproc = reg_clsid + L"\\InprocServer32";
    std::wstring dll_path = reg_read_value(HKEY_LOCAL_MACHINE, inproc.c_str(), nullptr);
    bool dll_ok = !dll_path.empty() &&
                  GetFileAttributesW(dll_path.c_str()) != INVALID_FILE_ATTRIBUTES;
    HKEY apo_key = nullptr;
    std::wstring apo_path = L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\";
    apo_path += kApoClsidW;
    bool apo_registered =
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, apo_path.c_str(), 0, KEY_READ, &apo_key) == ERROR_SUCCESS;
    if (apo_key)
        RegCloseKey(apo_key);
    append_line(out, "CLSID DLL: %s | exists: %s",
                dll_path.empty() ? "(none)" : wide_to_utf8(dll_path).c_str(),
                dll_ok ? "yes" : "no");
    append_line(out, "AudioProcessingObjects key: %s", apo_registered ? "present" : "missing");
    out += describe_audio_endpoints();

    out += "\n[Updates]\n";
    append_line(out, "Auto check: %s | checking: %s | last result: %s",
                g_update_auto ? "on" : "off", g_update_checking ? "yes" : "no",
                g_update_error ? "error" : (update_available() ? "update available"
                                          : (g_update_checked ? "up to date" : "not checked")));
    append_line(out, "Last check: %s | latest known: %s | current: %s",
                format_unix_time(reg_get_dword(L"UpdateLastCheck", 0)).c_str(),
                g_update_latest.empty() ? "(none)" : g_update_latest.c_str(),
                LIGHTAPO_VERSION_ANSI);
    if (!g_update_url.empty())
        append_line(out, "Release URL: %s", g_update_url.c_str());

    out += "\n[lightapo.log tail]\n";
    std::wstring log_path = std::wstring(lighteq_data_dir()) + L"\\lightapo.log";
    out += tail_of_file(log_path, 8192, 40);
    out += "\n\n[install.log tail]\n";
    std::wstring install_log = std::wstring(lighteq_data_dir()) + L"\\install.log";
    out += tail_of_file(install_log, 4096, 20);
    out += "\n";
    return sanitize_report_paths(out);
}

static void finish_recording_ui(HWND hwnd, bool copy_to_clipboard, bool notify)
{
    set_status("Saving MP3 recording...");
    InvalidateRect(hwnd, nullptr, FALSE);
    UpdateWindow(hwnd);
    SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_WAIT));
    recorder_stop();
    g_rec_ui_active = false;
    SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW));
    const std::string err = recorder_last_error();
    if (!err.empty()) {
        log_line("recording save failed: %s", err.c_str());
        prompt_alert(hwnd, "Recorder", err.c_str());
        set_status("Could not save the recording");
        return;
    }
    log_line("recording saved: %s", recorder_last_file().c_str());
    std::string file = recorder_last_file();
    std::string name = file;
    size_t slash = name.find_last_of("\\/");
    if (slash != std::string::npos)
        name = name.substr(slash + 1);
    bool copied = false;
    if (copy_to_clipboard && !file.empty())
        copied = copy_file_to_clipboard(hwnd, utf8_to_wide(file));
    if (copied)
        set_status("Recording saved and copied to clipboard");
    else
        set_status("Recording saved to Music\\LightAPO Recordings");
    if (notify) {
        if (copied) {
            char body[320];
            snprintf(body, sizeof(body), "%s\nCopied to clipboard. Press Ctrl+V to paste.",
                     name.c_str());
            show_native_notification(hwnd, "Recording saved and copied", body);
        } else {
            show_native_notification(hwnd, "Recording saved", name.c_str());
        }
    }
    update_tray_icon(hwnd);
}

static void toggle_recording(HWND hwnd)
{
    if (recorder_is_recording()) {
        finish_recording_ui(hwnd, false, false);
    } else {
        g_rec_meter_l = 0.0f;
        g_rec_meter_r = 0.0f;
        recorder_set_manual_gains(g_rec_mic_db, g_rec_stereo_db);
        if (!recorder_start(g_rec_source, g_rec_auto_level)) {
            const std::string err = recorder_last_error();
            log_line("recorder start failed: %s",
                     err.empty() ? "unknown error" : err.c_str());
            prompt_alert(hwnd, "Recorder",
                         err.empty() ? "Could not start recording." : err.c_str());
            set_status("Could not start recording");
        } else {
            g_rec_ui_active = true;
            set_status("Recording...");
        }
    }
    update_tray_icon(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void toggle_recording_pause(HWND hwnd)
{
    if (!recorder_is_recording())
        return;
    if (recorder_is_paused()) {
        recorder_resume();
        set_status("Recording resumed");
    } else {
        recorder_pause();
        set_status("Recording paused");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void update_rec_slider_from_x(HWND hwnd, int x, int which)
{
    int l = which == 0 ? kRecMicL : kRecStereoL;
    int r = which == 0 ? kRecMicR : kRecStereoR;
    double frac = clamp_d((double)(x - l) / (double)(r - l), 0.0, 1.0);
    double db = snap_d(-24.0 + frac * 48.0, 0.5);
    if (db < -24.0) db = -24.0;
    if (db > 24.0) db = 24.0;
    if (which == 0)
        g_rec_mic_db = (float)db;
    else
        g_rec_stereo_db = (float)db;

    bool was_auto = g_rec_auto_level;
    g_rec_auto_level = false;
    reg_set_dword(L"RecorderAutoLevel", 0);
    if (which == 0)
        reg_set_dword(L"RecorderMicDb", (DWORD)(int)std::lround(g_rec_mic_db * 10.0f));
    else
        reg_set_dword(L"RecorderStereoDb", (DWORD)(int)std::lround(g_rec_stereo_db * 10.0f));
    recorder_set_auto_level(false);
    recorder_set_manual_gains(g_rec_mic_db, g_rec_stereo_db);
    if (was_auto)
        set_status("Manual volume mode");
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void adjust_mic_boost(HWND hwnd, float delta)
{
    if (!g_mic_boost_ok)
        return;
    float target = (float)clamp_d(g_mic_boost_db + delta, g_mic_boost_min, g_mic_boost_max);
    if (std::fabs(target - g_mic_boost_db) < 0.01f)
        return;
    if (rtk_mic_set_boost(target)) {
        refresh_microphone_state();
        char buf[64];
        if (g_mic_boost_db >= 0.0f)
            snprintf(buf, sizeof(buf), "Microphone boost: +%.0f dB", g_mic_boost_db);
        else
            snprintf(buf, sizeof(buf), "Microphone boost: %.0f dB", g_mic_boost_db);
        set_status(buf);
    } else {
        set_status("Could not update microphone boost");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void toggle_mic_ns(HWND hwnd)
{
    if (!g_mic_ns_ok)
        return;
    bool target = !g_mic_ns;
    if (rtk_mic_set_ns(target)) {
        refresh_microphone_state();
        set_status(target ? "Noise suppression enabled" : "Noise suppression disabled");
    } else {
        set_status("Could not update noise suppression");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void toggle_mic_aec(HWND hwnd)
{
    if (!g_mic_aec_ok)
        return;
    bool target = !g_mic_aec;
    if (rtk_mic_set_aec(target)) {
        refresh_microphone_state();
        set_status(target ? "Acoustic echo cancellation enabled"
                          : "Acoustic echo cancellation disabled");
    } else {
        set_status("Could not update acoustic echo cancellation");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void reset_mic_format(HWND hwnd)
{
    if (rtk_mic_reset_format()) {
        refresh_microphone_state();
        set_status("Default format reset");
    } else {
        set_status("Could not reset default format");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void toggle_connector_popup(HWND hwnd)
{
    bool target = !rtk_popup_disabled();
    if (rtk_set_popup_disabled(target)) {
        g_conn_popup_disabled = target;
        g_realtek_popup_disabled = target;
        set_status(target ? "Front panel popup disabled" : "Front panel popup enabled");
    } else {
        set_status("Could not update Realtek setting");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void set_recording_separate(HWND hwnd, bool separate)
{
    if (rtk_set_recording_separate(separate)) {
        g_conn_rec_separate = separate;
        set_status(separate ? "Input jacks separated" : "Input jacks tied up");
    } else {
        set_status("Could not update recording device mode");
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void show_jack_role_menu(HWND hwnd, int pin_index)
{
    if (pin_index < 0 || pin_index >= (int)g_conn_pins.size())
        return;
    unsigned widget = g_conn_pins[pin_index].widget;
    unsigned current = g_conn_pins[pin_index].role;
    unsigned mask = g_conn_pins[pin_index].supported_mask;
    static const unsigned kRoles[] = { 0, 1, 2, 4, 5, 6, 7 };
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    int added = 0;
    for (unsigned role : kRoles) {
        if ((mask & (1u << role)) == 0 && role != current)
            continue;
        UINT flags = MF_STRING | (role == current ? MF_CHECKED : 0);
        AppendMenuA(menu, flags, JACK_ROLE_ID_BASE + (int)role, rtk_role_name(role));
        added++;
    }
    if (added == 0) {
        DestroyMenu(menu);
        return;
    }
    int l = 0, t = 0, r = 0, b = 0;
    connector_jack_rect(pin_index, &l, &t, &r, &b);
    POINT pt;
    pt.x = px((float)l);
    pt.y = px((float)(b + 2));
    ClientToScreen(hwnd, &pt);
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    if (cmd >= JACK_ROLE_ID_BASE && cmd < JACK_ROLE_ID_BASE + 8) {
        unsigned role = (unsigned)(cmd - JACK_ROLE_ID_BASE);
        if (rtk_retask_jack(widget, role)) {
            refresh_connectors_state();
            char buf[128];
            snprintf(buf, sizeof(buf), "Connector set to %s", rtk_role_name(role));
            set_status(buf);
        } else {
            set_status("Could not retask connector");
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static void update_mic_volume_from_x(HWND hwnd, int x)
{
    if (!g_mic_available)
        return;
    float t = (float)(x - kMicVolTrackL) / (float)(kMicVolTrackR - kMicVolTrackL);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (std::fabs(t - g_mic_volume) < 0.002f)
        return;
    if (rtk_mic_set_volume(t)) {
        g_mic_volume = t;
        char buf[64];
        snprintf(buf, sizeof(buf), "Microphone volume: %.0f%%", t * 100.0f);
        set_status(buf);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static int tray_icon_state()
{
    return (g_cfg.enabled ? 0 : 1) | (recorder_is_recording() ? 2 : 0);
}

static HICON tray_icon_for_state(int state)
{
    if (state >= 0 && state < 4 && g_tray_icons[state])
        return g_tray_icons[state];
    return g_icon_small;
}

static const char* tray_tip_for_state(int state)
{
    switch (state & 3) {
    case 1: return "LightAPO - EQ off";
    case 2: return "LightAPO - Recording";
    case 3: return "LightAPO - Recording (EQ off)";
    default: return "LightAPO";
    }
}

static void update_tray_icon(HWND hwnd)
{
    (void)hwnd;
    if (!g_tray_added)
        return;
    int state = tray_icon_state();
    if (state == g_tray_icon_state)
        return;
    g_tray_icon_state = state;
    g_nid.hIcon = tray_icon_for_state(state);
    lstrcpynA(g_nid.szTip, tray_tip_for_state(state), sizeof(g_nid.szTip));
    NOTIFYICONDATAA nid = g_nid;
    nid.uFlags = NIF_ICON | NIF_TIP;
    Shell_NotifyIconA(NIM_MODIFY, &nid);
}

static void toggle_eq(HWND hwnd)
{
    g_cfg.enabled = !g_cfg.enabled;
    KillTimer(hwnd, TIMER_SAVE);
    g_save_pending = false;
    if (write_engine_config()) {
        set_status(g_cfg.enabled ? "EQ enabled" : "EQ bypassed");
    } else {
        set_status("Could not write config.txt");
    }
    update_tray_icon(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void toggle_clip_guard(HWND hwnd)
{
    g_clip_guard = !g_clip_guard;
    reg_set_dword(L"AutoClip", g_clip_guard ? 1 : 0);
    if (!g_clip_guard) {
        g_clip_last_tick = 0;
        g_clip_last_reduce = 0;
    }
    set_status(g_clip_guard ? "Auto clip enabled" : "Auto clip disabled");
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void show_tray_menu(HWND hwnd)
{
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    bool recording = recorder_is_recording();
    bool paused = recorder_is_paused();

    AppendMenuA(menu, MF_STRING, TRAY_ID_SHOW, "Open LightAPO");
    if (update_available()) {
        std::string update_label = "Update available: v" + g_update_latest;
        AppendMenuA(menu, MF_STRING, TRAY_ID_UPDATE, update_label.c_str());
    }
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING | (g_cfg.enabled ? MF_CHECKED : 0), TRAY_ID_ENABLED, "EQ Enabled");
    AppendMenuA(menu, MF_STRING | (g_clip_guard ? MF_CHECKED : 0), TRAY_ID_AUTOCLIP, "Auto clip");

    HMENU lim_menu = CreatePopupMenu();
    if (lim_menu) {
        AppendMenuA(lim_menu, MF_STRING | (g_cfg.limiter_enabled ? MF_CHECKED : 0),
                    LIMITER_ID_TOGGLE, "Enabled");
        AppendMenuA(lim_menu, MF_SEPARATOR, 0, nullptr);
        HMENU ceil_menu = CreatePopupMenu();
        if (ceil_menu) {
            int cur = (int)std::lround(g_cfg.limiter_ceiling_db);
            for (int db = 0; db >= -12; db--) {
                char label[24];
                snprintf(label, sizeof(label), "%d dB", db);
                UINT flags = MF_STRING | (cur == db ? MF_CHECKED : 0);
                AppendMenuA(ceil_menu, flags, LIMITER_ID_CEILING_BASE + (db + 12), label);
            }
            AppendMenuA(lim_menu, MF_POPUP, (UINT_PTR)ceil_menu, "Ceiling");
        }
        HMENU rel_menu = CreatePopupMenu();
        if (rel_menu) {
            const double rels[] = { 0.0, 50.0, 100.0, 200.0, 400.0 };
            const char* rel_labels[] = { "Auto", "50 ms", "100 ms", "200 ms", "400 ms" };
            for (int i = 0; i < 5; i++) {
                UINT flags = MF_STRING |
                    (std::fabs(g_cfg.limiter_release_ms - rels[i]) < 0.5 ? MF_CHECKED : 0);
                AppendMenuA(rel_menu, flags, LIMITER_ID_RELEASE_BASE + i, rel_labels[i]);
            }
            AppendMenuA(lim_menu, MF_POPUP, (UINT_PTR)rel_menu, "Release");
        }
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)lim_menu, "Output limiter");
    }

    HMENU preset_menu = CreatePopupMenu();
    if (preset_menu) {
        for (size_t i = 0; i < g_profiles.size(); i++) {
            UINT flags = MF_STRING | (g_profiles[i] == g_profile ? MF_CHECKED : 0);
            std::wstring wlabel = utf8_to_wide(g_profiles[i]);
            AppendMenuW(preset_menu, flags, PROFILE_ID_BASE + (int)i, wlabel.c_str());
        }
        AppendMenuA(preset_menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuA(preset_menu, MF_STRING, TRAY_ID_PRESETS, "Manage presets...");
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)preset_menu, "Presets");
    }

    HMENU rec_menu = CreatePopupMenu();
    if (rec_menu) {
        AppendMenuA(rec_menu, MF_STRING, TRAY_ID_RECORD,
                    recording ? "Stop recording" : "Record");
        AppendMenuA(rec_menu, MF_STRING | (recording ? 0 : MF_GRAYED), TRAY_ID_PAUSE,
                    paused ? "Resume" : "Pause");
        AppendMenuA(rec_menu, MF_STRING | (g_rec_auto_level ? MF_CHECKED : 0), TRAY_ID_AUTOLEVEL,
                    "Auto-level mic + stereo mix");
        HMENU src_menu = CreatePopupMenu();
        if (src_menu) {
            const char* src_labels[3] = {
                "Microphone", "Stereo mix (system audio)", "Microphone + Stereo mix"
            };
            for (int i = 0; i < 3; i++) {
                UINT flags = MF_STRING | (g_rec_source == i ? MF_CHECKED : 0) |
                             (recording ? MF_GRAYED : 0);
                AppendMenuA(src_menu, flags, TRAY_ID_SOURCE_BASE + i, src_labels[i]);
            }
            AppendMenuA(rec_menu, MF_POPUP, (UINT_PTR)src_menu, "Source");
        }
        AppendMenuA(rec_menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuA(rec_menu, MF_STRING, TRAY_ID_RECORDINGS, "Recent recordings...");
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)rec_menu, "Recorder");
    }

    AppendMenuA(menu, MF_STRING, TRAY_ID_MIXER, "Mixer...");
    AppendMenuA(menu, MF_STRING, TRAY_ID_SETTINGS, "More...");
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING, TRAY_ID_QUIT, "Quit");

    POINT pt;
    GetCursorPos(&pt);
    RECT work;
    int x = pt.x;
    int y = pt.y;
    UINT flags = TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY;
    if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0)) {
        if (x < work.left + 4) x = work.left + 4;
        if (x > work.right - 4) x = work.right - 4;
        y = work.bottom - 4;
        flags |= TPM_BOTTOMALIGN | TPM_RIGHTALIGN;
    }
    SetForegroundWindow(hwnd);
    int cmd = (int)TrackPopupMenuEx(menu, flags, x, y, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageA(hwnd, WM_NULL, 0, 0);

    if (cmd == TRAY_ID_SHOW) {
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(hwnd);
    } else if (cmd == TRAY_ID_UPDATE) {
        open_update_url();
    } else if (cmd == TRAY_ID_ENABLED) {
        toggle_eq(hwnd);
    } else if (cmd == TRAY_ID_AUTOCLIP) {
        toggle_clip_guard(hwnd);
    } else if (cmd == LIMITER_ID_TOGGLE) {
        g_cfg.limiter_enabled = !g_cfg.limiter_enabled;
        g_unsaved = true;
        bool ok = write_engine_config();
        set_status(ok ? (g_cfg.limiter_enabled ? "Output limiter enabled" : "Output limiter disabled")
                      : "Could not write config.txt");
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd >= LIMITER_ID_CEILING_BASE && cmd < LIMITER_ID_CEILING_BASE + 13) {
        g_cfg.limiter_ceiling_db = (double)((cmd - LIMITER_ID_CEILING_BASE) - 12);
        g_unsaved = true;
        bool ok = write_engine_config();
        char msg[64];
        snprintf(msg, sizeof(msg), "Limiter ceiling %.0f dB", g_cfg.limiter_ceiling_db);
        set_status(ok ? msg : "Could not write config.txt");
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd >= LIMITER_ID_RELEASE_BASE && cmd < LIMITER_ID_RELEASE_BASE + 5) {
        static const double rels[] = { 0.0, 50.0, 100.0, 200.0, 400.0 };
        g_cfg.limiter_release_ms = rels[cmd - LIMITER_ID_RELEASE_BASE];
        g_unsaved = true;
        bool ok = write_engine_config();
        char msg[64];
        if (g_cfg.limiter_release_ms <= 0.0)
            snprintf(msg, sizeof(msg), "Limiter release auto");
        else
            snprintf(msg, sizeof(msg), "Limiter release %.0f ms", g_cfg.limiter_release_ms);
        set_status(ok ? msg : "Could not write config.txt");
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd == TRAY_ID_PRESETS) {
        open_presets_window(hwnd);
    } else if (cmd == TRAY_ID_MIXER) {
        open_mixer(hwnd);
    } else if (cmd == TRAY_ID_SETTINGS) {
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        g_view = 1;
        reset_page_interaction();
        refresh_settings_cache();
        maybe_auto_update_check(hwnd);
        set_status("");
        InvalidateRect(hwnd, nullptr, FALSE);
        SetForegroundWindow(hwnd);
    } else if (cmd == TRAY_ID_RECORDINGS) {
        open_recordings_window(hwnd);
    } else if (cmd == TRAY_ID_RECORD) {
        if (recorder_is_recording())
            finish_recording_ui(hwnd, true, true);
        else
            toggle_recording(hwnd);
    } else if (cmd == TRAY_ID_PAUSE) {
        toggle_recording_pause(hwnd);
    } else if (cmd == TRAY_ID_AUTOLEVEL) {
        g_rec_auto_level = !g_rec_auto_level;
        reg_set_dword(L"RecorderAutoLevel", g_rec_auto_level ? 1 : 0);
        recorder_set_auto_level(g_rec_auto_level);
        set_status(g_rec_auto_level ? "Auto-level enabled for mic + stereo mix"
                                    : "Auto-level disabled - manual levels");
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (cmd >= TRAY_ID_SOURCE_BASE && cmd <= TRAY_ID_SOURCE_BASE + 2) {
        if (!recorder_is_recording()) {
            g_rec_source = cmd - TRAY_ID_SOURCE_BASE;
            reg_set_dword(L"RecorderSource", (DWORD)g_rec_source);
            std::string msg = std::string("Recording source: ") + recorder_source_name(g_rec_source);
            set_status(msg.c_str());
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    } else if (cmd == TRAY_ID_QUIT) {
        g_really_quit = true;
        DestroyWindow(hwnd);
    } else if (cmd >= PROFILE_ID_BASE && cmd < PROFILE_ID_BASE + (int)g_profiles.size()) {
        std::string name = g_profiles[cmd - PROFILE_ID_BASE];
        select_profile(hwnd, name);
    }
}

static void add_tray_icon(HWND hwnd)
{
    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY_CALLBACK;
    int state = tray_icon_state();
    g_tray_icon_state = state;
    HICON icon = tray_icon_for_state(state);
    g_nid.hIcon = icon ? icon : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    lstrcpynA(g_nid.szTip, tray_tip_for_state(state), sizeof(g_nid.szTip));
    if (Shell_NotifyIconA(NIM_ADD, &g_nid))
        g_tray_added = true;
}

static void remove_tray_icon()
{
    if (g_tray_added) {
        Shell_NotifyIconA(NIM_DELETE, &g_nid);
        g_tray_added = false;
    }
}

static bool read_config_stamp(ULONGLONG& mtime, DWORD& size)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(lighteq_config_path(), GetFileExInfoStandard, &fad))
        return false;
    ULARGE_INTEGER t;
    t.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    t.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    mtime = t.QuadPart;
    size = fad.nFileSizeLow;
    return true;
}

static void remember_config_stamp()
{
    ULONGLONG mtime = 0;
    DWORD size = 0;
    if (read_config_stamp(mtime, size)) {
        g_config_mtime = mtime;
        g_config_size = size;
        g_config_stamp_valid = true;
    } else {
        g_config_stamp_valid = false;
    }
}

static bool write_engine_config()
{
    LightEqConfig out = g_cfg;
    if (!out.enabled) {
        bool limiter = out.limiter_enabled;
        double ceiling = out.limiter_ceiling_db;
        double release = out.limiter_release_ms;
        double lookahead = out.limiter_lookahead_ms;
        out = default_lighteq_config();
        out.enabled = false;
        out.limiter_enabled = limiter;
        out.limiter_ceiling_db = ceiling;
        out.limiter_release_ms = release;
        out.limiter_lookahead_ms = lookahead;
    }
    bool ok = save_atomic(out);
    if (ok)
        remember_config_stamp();
    return ok;
}

static void check_external_config_change(HWND hwnd)
{
    if (g_drag_kind != DRAG_NONE || g_save_pending)
        return;
    ULONGLONG mtime = 0;
    DWORD size = 0;
    if (!read_config_stamp(mtime, size))
        return;
    if (g_config_stamp_valid && mtime == g_config_mtime && size == g_config_size)
        return;
    LightEqConfig cfg;
    if (!load_lighteq_config(lighteq_config_path(), &cfg) || cfg.bands.empty())
        return; // External write may still be in progress.
    g_cfg = cfg;
    g_unsaved = false;
    remember_config_stamp();
    log_line("config reloaded from disk");
    update_tray_icon(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static void schedule_save(HWND hwnd)
{
    g_save_pending = true;
    SetTimer(hwnd, TIMER_SAVE, 180, nullptr);
}

static int px(float v)
{
    return (int)std::lround(v * g_scale);
}

static void invalidate_logical(HWND hwnd, int l, int t, int r, int b)
{
    RECT rc = { px((float)l), px((float)t), px((float)r), px((float)b) };
    InvalidateRect(hwnd, &rc, FALSE);
}

static void invalidate_meter(HWND hwnd)
{
    RECT r = { 0, px((float)kMeterCardY - 4), px((float)kClientW),
               px((float)(kMeterCardY + kMeterCardH + 4)) };
    InvalidateRect(hwnd, &r, FALSE);
}

static void update_from_mouse(HWND hwnd, int x, int y)
{
    g_unsaved = true;
    if (g_drag_kind == DRAG_PREAMP) {
        double t = clamp_d((double)(x - kTrackX) / (double)kTrackW, 0.0, 1.0);
        g_cfg.preamp_db = snap_d(kPreampMin + t * (kPreampMax - kPreampMin), kPreampStep);
        char buf[96];
        snprintf(buf, sizeof(buf), "Preamp: %.2f dB", g_cfg.preamp_db);
        set_status(buf);
        InvalidateRect(hwnd, nullptr, FALSE);
        schedule_save(hwnd);
    } else if (g_drag_kind == DRAG_BASS_GAIN) {
        double t = clamp_d((double)(x - kTrackX) / (double)kTrackW, 0.0, 1.0);
        g_cfg.lowshelf_gain_db = snap_d(kBassGainMin + t * (kBassGainMax - kBassGainMin), kBassGainStep);
        char buf[96];
        snprintf(buf, sizeof(buf), "Bass gain: %.2f dB", g_cfg.lowshelf_gain_db);
        set_status(buf);
        InvalidateRect(hwnd, nullptr, FALSE);
        schedule_save(hwnd);
    } else if (g_drag_kind == DRAG_BASS_FREQ) {
        double t = clamp_d((double)(x - kTrackX) / (double)kTrackW, 0.0, 1.0);
        g_cfg.lowshelf_fc = snap_d(kBassFreqMin + t * (kBassFreqMax - kBassFreqMin), kBassFreqStep);
        char buf[96];
        snprintf(buf, sizeof(buf), "Bass freq: %.0f Hz", g_cfg.lowshelf_fc);
        set_status(buf);
        InvalidateRect(hwnd, nullptr, FALSE);
        schedule_save(hwnd);
    } else if (g_drag_kind == DRAG_BAND && g_drag_band >= 0 &&
               g_drag_band < (int)g_cfg.bands.size()) {
        double gain = band_gain_for_y(y);
        g_cfg.bands[g_drag_band].gain = gain;
        char buf[128];
        snprintf(buf, sizeof(buf), "%.0f Hz: %.1f dB", g_cfg.bands[g_drag_band].freq, gain);
        set_status(buf);
        InvalidateRect(hwnd, nullptr, FALSE);
        schedule_save(hwnd);
    }
}

static Gdiplus::Color gp(COLORREF c, BYTE a = 255)
{
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void rounded_path(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius)
{
    float d = radius * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

// Anti-aliased rounded rectangle in logical coordinates.
static void fill_round(HDC dc, float l, float t, float r, float b, float radius,
                       COLORREF fill, const COLORREF* border = nullptr)
{
    if (r <= l || b <= t)
        return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_scale, g_scale);

    Gdiplus::GraphicsPath path;
    rounded_path(path, l, t, r - l, b - t, radius);
    Gdiplus::SolidBrush brush(gp(fill));
    g.FillPath(&brush, &path);

    if (border) {
        Gdiplus::GraphicsPath edge;
        rounded_path(edge, l + 0.5f, t + 0.5f, r - l - 1.0f, b - t - 1.0f, radius);
        Gdiplus::Pen pen(gp(*border), 1.0f);
        g.DrawPath(&pen, &edge);
    }
}

static void fill_circle(HDC dc, float cx, float cy, float radius, COLORREF fill,
                        const COLORREF* border = nullptr)
{
    fill_round(dc, cx - radius, cy - radius, cx + radius, cy + radius, radius, fill, border);
}

static void draw_text(HDC dc, const std::string& s, int x, int y, int w, int h, UINT fmt,
                      HFONT font, COLORREF color)
{
    std::wstring ws = utf8_to_wide(s);
    HFONT old = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT r = { px((float)x), px((float)y), px((float)(x + w)), px((float)(y + h)) };
    DrawTextW(dc, ws.c_str(), (int)ws.size(), &r, fmt | DT_NOPREFIX | DT_NOCLIP);
    SelectObject(dc, old);
}

// WinUI-style slider thumb. The inner dot grows on hover and shrinks while pressed.
static void draw_thumb(HDC dc, float cx, float cy, float radius, bool hover, bool pressed)
{
    fill_circle(dc, cx, cy, radius, g_theme.thumb, &g_theme.control_border);
    float k = pressed ? 0.45f : (hover ? 0.72f : 0.58f);
    fill_circle(dc, cx, cy, radius * k, g_theme.accent);
}

static void draw_top_slider(HDC dc, const char* label, double value, double lo, double hi,
                            int center_y, const char* value_text, int kind,
                            int label_x, int label_w, int track_x, int track_w,
                            int value_x, int value_w)
{
    draw_text(dc, label, label_x, center_y - 10, label_w, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);

    float cy = (float)center_y;
    fill_round(dc, (float)track_x, cy - 2, (float)(track_x + track_w), cy + 2, 2, g_theme.track);

    float hx = (float)(track_x + clamp_d((value - lo) / (hi - lo), 0.0, 1.0) * track_w);
    fill_round(dc, (float)track_x, cy - 2, hx, cy + 2, 2, g_theme.accent);

    draw_thumb(dc, hx, cy, 10.0f, g_hover_kind == kind, g_drag_kind == kind);

    draw_text(dc, value_text, value_x, center_y - 10, value_w, 20,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
}

static void draw_settings_button(HDC dc)
{
    COLORREF fill = g_settings_pressed && g_settings_hover ? g_theme.control_pressed
                    : g_settings_hover ? g_theme.control_hover : g_theme.control;
    fill_round(dc, (float)kSettingsL, (float)kSettingsT, (float)kSettingsR, (float)kSettingsB, 4,
               fill, &g_theme.control_border);
    draw_text(dc, "More", kSettingsL, kSettingsT, kSettingsR - kSettingsL,
              kSettingsB - kSettingsT, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              g_font, g_theme.text);
}

static void draw_mixer_button(HDC dc)
{
    draw_plain_button(dc, kMixerL, kMixerT, kMixerR, kMixerB, "Mixer",
                      g_mixer_hover, g_mixer_pressed, false);
}

static const LightEqMeterShared* mixer_meter()
{
    return g_meter && g_meter->magic == LIGHTEQ_METER_MAGIC ? g_meter : nullptr;
}

static MixerLimiter mixer_get_limiter()
{
    MixerLimiter l;
    l.enabled = g_cfg.limiter_enabled;
    l.ceiling_db = g_cfg.limiter_ceiling_db;
    l.lookahead_ms = g_cfg.limiter_lookahead_ms;
    l.release_ms = g_cfg.limiter_release_ms;
    return l;
}

static bool mixer_set_limiter(const MixerLimiter& l)
{
    g_cfg.limiter_enabled = l.enabled;
    g_cfg.limiter_ceiling_db = l.ceiling_db;
    g_cfg.limiter_lookahead_ms = l.lookahead_ms;
    g_cfg.limiter_release_ms = l.release_ms;
    g_unsaved = true;
    InvalidateRect(g_main_hwnd, nullptr, FALSE);
    return write_engine_config();
}

static void open_mixer(HWND hwnd)
{
    MixerHost host;
    host.owner = hwnd;
    host.icon_big = g_icon_big;
    host.icon_small = g_icon_small;
    host.meter = mixer_meter;
    host.get_limiter = mixer_get_limiter;
    host.set_limiter = mixer_set_limiter;
    host.style_title_bar = apply_title_bar;
    mixer_open(host, g_theme);
}

static void draw_bypass_button(HDC dc)
{
    bool enabled = g_cfg.enabled;
    COLORREF fill, border, text;
    if (enabled) {
        fill = g_bypass_pressed && g_bypass_hover ? shade_color(g_theme.green, 0.82f)
               : g_bypass_hover ? shade_color(g_theme.green, 1.10f) : g_theme.green;
        border = shade_color(g_theme.green, 0.78f);
        text = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    } else {
        fill = g_bypass_pressed && g_bypass_hover ? g_theme.control_pressed
               : g_bypass_hover ? g_theme.control_hover : g_theme.control;
        border = g_theme.control_border;
        text = g_theme.text;
    }
    fill_round(dc, (float)kBypassL, (float)kBypassT, (float)kBypassR, (float)kBypassB, 4,
               fill, &border);

    // Power symbol (on/off).
    float cx = (float)(kBypassL + kBypassR) * 0.5f;
    float cy = (float)(kBypassT + kBypassB) * 0.5f;
    float r = 6.5f;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_scale, g_scale);
    Gdiplus::Pen pen(gp(text), 2.0f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawArc(&pen, cx - r, cy - r, r * 2.0f, r * 2.0f, -55.0f, 290.0f);
    g.DrawLine(&pen, cx, cy - r - 1.5f, cx, cy - 0.5f);
}

static void draw_profile_button(HDC dc)
{
    COLORREF fill = g_profile_pressed && g_profile_hover ? g_theme.control_pressed
                    : g_profile_hover ? g_theme.control_hover : g_theme.control;
    fill_round(dc, (float)kProfileL, (float)kProfileT, (float)kProfileR, (float)kProfileB, 4,
               fill, &g_theme.control_border);
    std::string label = g_profile + (g_unsaved ? " *" : "");
    draw_text(dc, label, kProfileL + 10, kProfileT, kProfileR - kProfileL - 34,
              kProfileB - kProfileT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
              g_font, g_theme.text);

    int cx = px((float)(kProfileR - 16));
    int cy = px((float)((kProfileT + kProfileB) / 2));
    HPEN pen = CreatePen(PS_SOLID, 1, g_theme.text2);
    HPEN old = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, cx - px(4), cy - px(2), nullptr);
    LineTo(dc, cx, cy + px(2));
    LineTo(dc, cx + px(4), cy - px(2));
    SelectObject(dc, old);
    DeleteObject(pen);
}

static COLORREF shade_color(COLORREF c, float f)
{
    int r = (int)(GetRValue(c) * f);
    int g = (int)(GetGValue(c) * f);
    int b = (int)(GetBValue(c) * f);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

static void draw_action_button(HDC dc, int l, int t, int r, int b, const char* text,
                               COLORREF base, bool hover, bool pressed)
{
    COLORREF fill = pressed && hover ? shade_color(base, 0.82f)
                    : hover ? shade_color(base, 1.10f) : base;
    COLORREF border = shade_color(base, 0.78f);
    fill_round(dc, (float)l, (float)t, (float)r, (float)b, 4, fill, &border);
    COLORREF text_color = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    draw_text(dc, text, l, t, r - l, b - t, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              g_font, text_color);
}

static void draw_save_button(HDC dc)
{
    if (!g_unsaved)
        return;
    COLORREF base = g_theme.green;
    COLORREF fill = g_save_pressed && g_save_hover ? shade_color(base, 0.82f)
                    : g_save_hover ? shade_color(base, 1.10f) : base;
    fill_round(dc, (float)kSaveL, (float)kSaveT, (float)kSaveR, (float)kSaveB, 4,
               fill, &g_theme.green);
    COLORREF icon = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    float cx = (float)(kSaveL + kSaveR) * 0.5f;
    float cy = (float)(kSaveT + kSaveB) * 0.5f;
    float x = cx - 7.0f, y = cy - 7.0f;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_scale, g_scale);
    Gdiplus::Pen pen(gp(icon), 1.6f);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::PointF floppy[5] = {
        Gdiplus::PointF(x, y), Gdiplus::PointF(x + 10, y),
        Gdiplus::PointF(x + 14, y + 4), Gdiplus::PointF(x + 14, y + 14),
        Gdiplus::PointF(x, y + 14)
    };
    g.DrawPolygon(&pen, floppy, 5);
    g.DrawLine(&pen, x + 4.0f, y, x + 4.0f, y + 5.0f);
    g.DrawLine(&pen, x + 9.0f, y, x + 9.0f, y + 5.0f);
    g.DrawLine(&pen, x + 4.0f, y + 5.0f, x + 9.0f, y + 5.0f);
    g.DrawLine(&pen, x + 3.5f, y + 9.0f, x + 10.5f, y + 9.0f);
}

static void draw_ignore_button(HDC dc)
{
    if (!g_unsaved)
        return;
    COLORREF base = g_theme.red;
    COLORREF fill = g_ignore_pressed && g_ignore_hover ? shade_color(base, 0.82f)
                    : g_ignore_hover ? shade_color(base, 1.10f) : base;
    fill_round(dc, (float)kIgnoreL, (float)kIgnoreT, (float)kIgnoreR, (float)kIgnoreB, 4,
               fill, &g_theme.red);
    COLORREF icon = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    float cx = (float)(kIgnoreL + kIgnoreR) * 0.5f;
    float cy = (float)(kIgnoreT + kIgnoreB) * 0.5f;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_scale, g_scale);
    Gdiplus::Pen pen(gp(icon), 2.0f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f);
    g.DrawLine(&pen, cx + 5.5f, cy - 5.5f, cx - 5.5f, cy + 5.5f);
}



static void paint_prompt_button(HDC dc, int l, int t, int r, int b, const char* text,
                                bool hover, bool pressed)
{
    COLORREF fill = pressed ? g_theme.control_pressed
                    : hover ? g_theme.control_hover : g_theme.control;
    fill_round(dc, (float)l, (float)t, (float)r, (float)b, 4, fill, &g_theme.control_border);
    draw_text(dc, text, l, t, r - l, b - t, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              g_font, g_theme.text);
}

static void paint_prompt(HDC dc, PromptState* st)
{
    fill_round(dc, 0, 0, 420, 150, 0, g_theme.bg);
    fill_round(dc, 10, 10, 410, 140, 8, g_theme.card, &g_theme.card_border);
    if (!st)
        return;
    if (st->input) {
        draw_text(dc, st->label, 26, 22, 358, 18, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                  g_small_font, g_theme.text2);
        fill_round(dc, 26, 46, 384, 80, 4, g_theme.control, &g_theme.control_border);
    } else {
        RECT calc = { 0, 0, px(358), 0 };
        HFONT old = (HFONT)SelectObject(dc, g_font);
        DrawTextA(dc, st->label, -1, &calc, DT_CENTER | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
        SelectObject(dc, old);
        int th = (int)std::lround((calc.bottom - calc.top) / g_scale);
        if (th < 18)
            th = 18;
        int y = 16 + (76 - th) / 2;
        draw_text(dc, st->label, 26, y, 358, th + 4, DT_CENTER | DT_WORDBREAK,
                  g_font, g_theme.text);
    }
    if (st->alert) {
        paint_prompt_button(dc, 168, 98, 252, 128, st->ok_text, st->hover_ok, st->pressed_ok);
    } else {
        paint_prompt_button(dc, 206, 98, 290, 128, st->ok_text, st->hover_ok, st->pressed_ok);
        paint_prompt_button(dc, 300, 98, 384, 128, st->cancel_text, st->hover_cancel,
                            st->pressed_cancel);
    }
}

static void draw_band_card(HDC dc)
{
    static const int marks[] = { 30, 15, 0, -15, -30 };
    for (int i = 0; i < 5; i++) {
        int y = (int)std::lround(band_y_for_gain((double)marks[i]));
        char buf[16];
        snprintf(buf, sizeof(buf), marks[i] > 0 ? "+%d" : "%d", marks[i]);
        draw_text(dc, buf, kCardX + 10, y - 8, 30, 16, DT_RIGHT | DT_VCENTER | DT_SINGLELINE,
                  g_small_font, g_theme.text2);
        fill_round(dc, (float)kBandLeft, (float)y, (float)kBandRight, (float)y + 1, 0,
                   marks[i] == 0 ? g_theme.control_border : g_theme.grid);
    }
    draw_text(dc, "dB", kCardX + 10, kValuesY, 30, 16, DT_RIGHT | DT_VCENTER | DT_SINGLELINE,
              g_small_font, g_theme.text2);
    draw_text(dc, "Hz", kCardX + 10, kFreqLabelY, 30, 16, DT_RIGHT | DT_VCENTER | DT_SINGLELINE,
              g_small_font, g_theme.text2);

    int count = (int)g_cfg.bands.size();
    if (count <= 0)
        return;
    float col_w = band_col_width();
    float radius = col_w / 2.0f - 4.0f;
    if (radius > 9.0f) radius = 9.0f;
    if (radius < 4.0f) radius = 4.0f;
    float y0 = band_y_for_gain(0.0);
    int active = g_drag_kind == DRAG_BAND ? g_drag_band
                 : (g_hover_kind == DRAG_BAND ? g_hover_band : -1);
    int label_w = (int)col_w + 6;

    for (int i = 0; i < count; i++) {
        float cx = band_center_x(i);
        int icx = (int)std::lround(cx);
        float cy = band_y_for_gain(clamp_d(g_cfg.bands[i].gain, kBandMin, kBandMax));
        bool is_active = i == active;

        if (is_active)
            fill_round(dc, cx - col_w / 2, (float)kValuesY - 4, cx + col_w / 2,
                       (float)kFreqLabelY + 20, 6, g_theme.column_hover);

        fill_round(dc, cx - 2, (float)kFaderTop, cx + 2, (float)kFaderBottom, 2, g_theme.track);
        fill_round(dc, cx - 2, cy < y0 ? cy : y0, cx + 2, cy < y0 ? y0 : cy, 2, g_theme.accent);
        draw_thumb(dc, cx, cy, radius, is_active, is_active && g_drag_kind == DRAG_BAND);

        std::string g = gain_label(g_cfg.bands[i].gain);
        if (g_cfg.bands[i].gain >= 0.05)
            g = "+" + g;
        draw_text(dc, g, icx - label_w / 2, kValuesY, label_w, 16,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  is_active ? g_theme.accent : g_theme.text);
        draw_text(dc, freq_label(g_cfg.bands[i].freq), icx - label_w / 2, kFreqLabelY, label_w, 16,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  is_active ? g_theme.accent : g_theme.text2);
    }
}

static const char* const kMeterTicks[5] = { "-60", "-45", "-30", "-15", "0 dBFS" };

// Map peak amplitude to a -60..0 dBFS bar so the bar reflects perceived level.
static float meter_bar_fraction(float peak)
{
    if (peak <= 1e-5f)
        return 0.0f;
    float db = 20.0f * std::log10(peak);
    if (db <= -60.0f)
        return 0.0f;
    if (db >= 0.0f)
        return 1.0f;
    return (db + 60.0f) / 60.0f;
}

static void draw_meter(HDC dc)
{
    draw_text(dc, "Peak meter", kTopLabelX, kMeterCardY + 20, 100, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_title_font, g_theme.text);
    if (g_cfg.limiter_enabled) {
        char gr_buf[40];
        snprintf(gr_buf, sizeof(gr_buf), "GR %.1f dB", g_limiter_gr_db);
        draw_text(dc, gr_buf, kTopLabelX, kMeterCardY + 42, 112, 16,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    }

    float peaks[2] = { g_disp_l, g_disp_r };
    float num_peaks[2] = { g_num_l, g_num_r };
    float max_peaks[2] = { 0.0f, 0.0f };
    bool clip = false;
    if (g_meter) {
        LONG ct = InterlockedCompareExchange(&g_meter->clip_tick, 0, 0);
        if (ct != 0) {
            LONG diff = (LONG)(GetTickCount() - (DWORD)ct);
            if (diff >= 0 && diff < 1500)
                clip = true;
        }
        max_peaks[0] = leqm_bits_to_float(InterlockedCompareExchange(&g_meter->max_l_bits, 0, 0));
        max_peaks[1] = leqm_bits_to_float(InterlockedCompareExchange(&g_meter->max_r_bits, 0, 0));
    }

    const int live_x = kMeterBarL + kMeterBarW + 16;
    const int max_x = live_x + 80;
    draw_text(dc, "Live", live_x, kMeterCardY + 3, 76, 14,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_text(dc, "Max", max_x, kMeterCardY + 3, 76, 14,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

    for (int r = 0; r < 2; r++) {
        int by = r == 0 ? kMeterBarY1 : kMeterBarY2;
        draw_text(dc, r == 0 ? "L" : "R", kMeterBarL - 28, by - 6, 18, 18,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

        fill_round(dc, (float)kMeterBarL, (float)by, (float)(kMeterBarL + kMeterBarW),
                   (float)(by + kMeterBarH), 3, g_theme.track);

        float peak = peaks[r];
        float frac = meter_bar_fraction(peak);
        float w = frac * kMeterBarW;
        if (w > 4) {
            float db = peak > 1e-6f ? 20.0f * std::log10(peak) : -200.0f;
            COLORREF color = peak >= 1.0f ? g_theme.red
                             : (db > -3.0f ? g_theme.yellow : g_theme.green);
            fill_round(dc, (float)kMeterBarL, (float)by, kMeterBarL + w,
                       (float)(by + kMeterBarH), 3, color);
        }

        char live_buf[64];
        float live_peak = num_peaks[r];
        if (live_peak <= 1e-5f)
            snprintf(live_buf, sizeof(live_buf), "-inf dBFS");
        else {
            float db = 20.0f * std::log10(live_peak);
            snprintf(live_buf, sizeof(live_buf), db >= 0.0f ? "+%.1f dBFS" : "%.1f dBFS", db);
        }
        draw_text(dc, live_buf, live_x, by - 6, 76, 18,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  live_peak >= 1.0f ? g_theme.red : g_theme.text);

        char max_buf[64];
        float max_peak = max_peaks[r];
        if (max_peak <= 1e-5f)
            snprintf(max_buf, sizeof(max_buf), "-inf dBFS");
        else {
            float db = 20.0f * std::log10(max_peak);
            snprintf(max_buf, sizeof(max_buf), db >= 0.0f ? "+%.1f dBFS" : "%.1f dBFS", db);
        }
        draw_text(dc, max_buf, max_x, by - 6, 76, 18,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  max_peak >= 1.0f ? g_theme.red : g_theme.accent);
    }

    // Bar scale is -60..0 dBFS with evenly spaced 15 dB ticks.
    for (int i = 0; i < 5; i++) {
        int cx = kMeterBarL + (kMeterBarW * i) / 4;
        draw_text(dc, kMeterTicks[i], cx - 30, 536, 60, 16,
                  DT_CENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    }

    COLORREF clip_fill, clip_border, clip_text;
    if (clip) {
        clip_fill = g_theme.red;
        clip_border = shade_color(g_theme.red, 0.78f);
        clip_text = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    } else if (g_clip_guard) {
        clip_fill = g_clip_pressed ? shade_color(g_theme.green, 0.82f)
                    : g_clip_hover ? shade_color(g_theme.green, 1.10f) : g_theme.green;
        clip_border = shade_color(g_theme.green, 0.78f);
        clip_text = g_dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    } else {
        clip_fill = g_clip_pressed ? g_theme.control_pressed
                    : g_clip_hover ? g_theme.control_hover : g_theme.control;
        clip_border = g_theme.control_border;
        clip_text = g_theme.text2;
    }
    fill_round(dc, 880, 504, 928, 532, 4, clip_fill, &clip_border);
    draw_text(dc, "CLIP", 880, 504, 48, 28, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_small_font,
              clip_text);
}

struct RecordingEntry {
    std::wstring path;
    std::string name;
    std::string meta;
    FILETIME mtime;
};

struct RecordingsWindowState {
    HWND hwnd = nullptr;
    std::vector<RecordingEntry> items;
    int hover = -1;
    int pressed = -1;
    int hover_play = -1;
    int pressed_play = -1;
    int hover_copy = -1;
    int pressed_copy = -1;
    int copied = -1;
    int scroll = 0;
    bool scroll_dragging = false;
    bool close_hover = false;
    bool close_pressed = false;
    std::string status;
};

static RecordingsWindowState g_recwin;
static bool g_rec_playing = false;
static std::wstring g_rec_playing_path;
static const int kRecWinW = 560;
static const int kRecWinH = 572;
static const int kRecWinListY = 78;
static const int kRecWinRowX = 16;
static const int kRecWinRowW = 528;
static const int kRecWinRowH = 46;
static const int kRecWinRowPitch = 52;
static const int kRecWinVisibleRows = 8;
static const int kRecWinScrollX = 546;
static const int kRecWinScrollW = 8;
static const int kRecWinScrollTop = kRecWinListY;
static const int kRecWinScrollH = kRecWinVisibleRows * kRecWinRowPitch;

static void load_recordings_list()
{
    g_recwin.items.clear();
    g_recwin.hover = -1;
    g_recwin.pressed = -1;
    g_recwin.copied = -1;
    g_recwin.scroll = 0;
    g_recwin.status.clear();

    std::wstring folder = recorder_save_folder_wide();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder + L"\\*.mp3").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            RecordingEntry e;
            e.path = folder + L"\\" + fd.cFileName;
            e.name = wide_to_utf8(fd.cFileName);
            e.mtime = fd.ftLastWriteTime;
            FILETIME local;
            FileTimeToLocalFileTime(&fd.ftLastWriteTime, &local);
            SYSTEMTIME st;
            FileTimeToSystemTime(&local, &st);
            ULONGLONG size = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            char sizebuf[32];
            if (size >= 1024ULL * 1024ULL)
                snprintf(sizebuf, sizeof(sizebuf), "%.1f MB", (double)size / (1024.0 * 1024.0));
            else
                snprintf(sizebuf, sizeof(sizebuf), "%.0f KB", (double)size / 1024.0);
            char meta[128];
            snprintf(meta, sizeof(meta), "%04u-%02u-%02u %02u:%02u  -  %s",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, sizebuf);
            e.meta = meta;
            g_recwin.items.push_back(e);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(g_recwin.items.begin(), g_recwin.items.end(),
              [](const RecordingEntry& a, const RecordingEntry& b) {
                  return CompareFileTime(&a.mtime, &b.mtime) > 0;
              });
}

static bool copy_file_to_clipboard(HWND owner, const std::wstring& path)
{
    size_t bytes = sizeof(DROPFILES) + (path.size() + 2) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    if (!hMem)
        return false;
    DROPFILES* df = (DROPFILES*)GlobalLock(hMem);
    if (!df) {
        GlobalFree(hMem);
        return false;
    }
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    wchar_t* dst = (wchar_t*)((BYTE*)df + sizeof(DROPFILES));
    memcpy(dst, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(hMem);

    if (!OpenClipboard(owner)) {
        GlobalFree(hMem);
        return false;
    }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_HDROP, hMem) != nullptr;
    if (!ok) {
        GlobalFree(hMem);
    } else {
        UINT cf_effect = RegisterClipboardFormatW(L"Preferred DropEffect");
        if (cf_effect) {
            HGLOBAL hEff = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD));
            if (hEff) {
                DWORD* p = (DWORD*)GlobalLock(hEff);
                if (p) {
                    *p = 1; // DROPEFFECT_COPY
                    GlobalUnlock(hEff);
                }
                if (!SetClipboardData(cf_effect, hEff))
                    GlobalFree(hEff);
            }
        }
    }
    CloseClipboard();
    return ok;
}

static void clamp_recwin_scroll();

static bool recwin_close_hit(int x, int y)
{
    return point_in(x, y, 464, 14, 540, 44);
}

static int recwin_slot_row_y(int row)
{
    int slot = row - g_recwin.scroll;
    if (slot < 0 || slot >= kRecWinVisibleRows)
        return -1;
    return kRecWinListY + slot * kRecWinRowPitch;
}

static bool recwin_play_hit(int x, int y, int row)
{
    int ry = recwin_slot_row_y(row);
    return ry >= 0 && point_in(x, y, 454, ry + 8, 530, ry + 38);
}

static bool recwin_copy_hit(int x, int y, int row)
{
    int ry = recwin_slot_row_y(row);
    return ry >= 0 && point_in(x, y, 390, ry + 8, 446, ry + 38);
}

static bool recwin_has_scrollbar()
{
    return (int)g_recwin.items.size() > kRecWinVisibleRows;
}

static int recwin_scroll_thumb_h()
{
    int count = (int)g_recwin.items.size();
    if (count <= kRecWinVisibleRows)
        return kRecWinScrollH;
    int h = kRecWinScrollH * kRecWinVisibleRows / count;
    if (h < 28)
        h = 28;
    if (h > kRecWinScrollH)
        h = kRecWinScrollH;
    return h;
}

static int recwin_scroll_thumb_y()
{
    int count = (int)g_recwin.items.size();
    int range = count - kRecWinVisibleRows;
    if (range <= 0)
        return kRecWinScrollTop;
    int travel = kRecWinScrollH - recwin_scroll_thumb_h();
    return kRecWinScrollTop + (travel * g_recwin.scroll + range / 2) / range;
}

static bool recwin_scrollbar_hit(int x, int y)
{
    return recwin_has_scrollbar() &&
           point_in(x, y, kRecWinScrollX - 4, kRecWinScrollTop,
                    kRecWinScrollX + kRecWinScrollW + 4, kRecWinScrollTop + kRecWinScrollH);
}

static void recwin_scroll_from_y(int y)
{
    int count = (int)g_recwin.items.size();
    int range = count - kRecWinVisibleRows;
    if (range <= 0) {
        g_recwin.scroll = 0;
        return;
    }
    int thumb_h = recwin_scroll_thumb_h();
    int travel = kRecWinScrollH - thumb_h;
    if (travel <= 0) {
        g_recwin.scroll = 0;
        return;
    }
    int pos = y - kRecWinScrollTop - thumb_h / 2;
    if (pos < 0) pos = 0;
    if (pos > travel) pos = travel;
    g_recwin.scroll = (pos * range + travel / 2) / travel;
    clamp_recwin_scroll();
}

static void stop_recording_playback()
{
    if (g_rec_playing) {
        mciSendStringW(L"stop recplay", nullptr, 0, nullptr);
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
        g_rec_playing = false;
        g_rec_playing_path.clear();
    }
}

static bool start_recording_playback(const std::wstring& path)
{
    stop_recording_playback();
    std::wstring open = L"open \"" + path + L"\" type mpegvideo alias recplay";
    if (mciSendStringW(open.c_str(), nullptr, 0, nullptr) != 0) {
        std::wstring fallback = L"open \"" + path + L"\" alias recplay";
        if (mciSendStringW(fallback.c_str(), nullptr, 0, nullptr) != 0)
            return false;
    }
    if (mciSendStringW(L"play recplay", nullptr, 0, nullptr) != 0) {
        mciSendStringW(L"close recplay", nullptr, 0, nullptr);
        return false;
    }
    g_rec_playing = true;
    g_rec_playing_path = path;
    return true;
}

static int recwin_row_at(int x, int y)
{
    if (x < kRecWinRowX || x > kRecWinRowX + kRecWinRowW)
        return -1;
    if (y < kRecWinListY)
        return -1;
    int rel = y - kRecWinListY;
    int slot = rel / kRecWinRowPitch;
    int offset = rel % kRecWinRowPitch;
    if (slot < 0 || slot >= kRecWinVisibleRows || offset > kRecWinRowH)
        return -1;
    int idx = g_recwin.scroll + slot;
    if (idx < 0 || idx >= (int)g_recwin.items.size())
        return -1;
    return idx;
}

static void clamp_recwin_scroll()
{
    int max_scroll = (int)g_recwin.items.size() - kRecWinVisibleRows;
    if (max_scroll < 0)
        max_scroll = 0;
    if (g_recwin.scroll > max_scroll)
        g_recwin.scroll = max_scroll;
    if (g_recwin.scroll < 0)
        g_recwin.scroll = 0;
}

static void paint_recordings_window(HDC dc)
{
    RECT all = { 0, 0, px((float)kRecWinW), px((float)kRecWinH) };
    HBRUSH bg = CreateSolidBrush(g_theme.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    draw_text(dc, "Recent recordings", 20, 10, 400, 36,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_header_font, g_theme.text);
    draw_text(dc, "Play to listen, or copy to the clipboard.", 20, 44, 430, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_plain_button(dc, 464, 14, 540, 44, "Close",
                      g_recwin.close_hover, g_recwin.close_pressed, false);

    int count = (int)g_recwin.items.size();
    if (count == 0) {
        draw_text(dc, "No recordings yet.", 20, 130, 520, 24,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text2);
    } else {
        int visible = count - g_recwin.scroll;
        if (visible > kRecWinVisibleRows)
            visible = kRecWinVisibleRows;
        for (int slot = 0; slot < visible; slot++) {
            int idx = g_recwin.scroll + slot;
            int y = kRecWinListY + slot * kRecWinRowPitch;
            bool active = (g_recwin.hover == idx || g_recwin.pressed == idx);
            COLORREF fill = g_recwin.pressed == idx ? g_theme.control_pressed
                            : active ? g_theme.control_hover : g_theme.control;
            fill_round(dc, (float)kRecWinRowX, (float)y,
                       (float)(kRecWinRowX + kRecWinRowW), (float)(y + kRecWinRowH),
                       6, fill, &g_theme.control_border);
            const RecordingEntry& e = g_recwin.items[idx];
            bool playing = g_rec_playing && g_rec_playing_path == e.path;
            if (g_recwin.copied == idx)
                fill_round(dc, (float)kRecWinRowX, (float)y, (float)(kRecWinRowX + 4),
                           (float)(y + kRecWinRowH), 2, g_theme.accent);
            else if (playing)
                fill_round(dc, (float)kRecWinRowX, (float)y, (float)(kRecWinRowX + 4),
                           (float)(y + kRecWinRowH), 2, g_theme.green);
            draw_text(dc, e.name, 32, y + 4, 350, 22,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                      g_font, g_theme.text);
            draw_text(dc, e.meta, 32, y + 24, 350, 16,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
            draw_plain_button(dc, 390, y + 8, 446, y + 38, "Copy",
                              g_recwin.hover_copy == idx, g_recwin.pressed_copy == idx, false);
            draw_action_button(dc, 454, y + 8, 530, y + 38, playing ? "Stop" : "Play",
                               playing ? g_theme.red : g_theme.green,
                               g_recwin.hover_play == idx, g_recwin.pressed_play == idx);
        }
        if (recwin_has_scrollbar()) {
            float sx = (float)kRecWinScrollX;
            float sw = (float)kRecWinScrollW;
            fill_round(dc, sx, (float)kRecWinScrollTop, sx + sw,
                       (float)(kRecWinScrollTop + kRecWinScrollH), sw * 0.5f, g_theme.track);
            int thumb_h = recwin_scroll_thumb_h();
            int thumb_y = recwin_scroll_thumb_y();
            fill_round(dc, sx, (float)thumb_y, sx + sw, (float)(thumb_y + thumb_h),
                       sw * 0.5f, g_theme.text2);
        }
    }

    if (!g_recwin.status.empty()) {
        draw_text(dc, g_recwin.status.c_str(), 20, 510, 520, 22,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                  g_small_font, g_theme.text);
    }

    char footer[160];
    if (count > kRecWinVisibleRows) {
        int first = g_recwin.scroll + 1;
        int last = g_recwin.scroll + kRecWinVisibleRows;
        if (last > count)
            last = count;
        snprintf(footer, sizeof(footer), "Showing %d-%d of %d recordings - scroll for more",
                 first, last, count);
    } else {
        snprintf(footer, sizeof(footer), "%d recording%s", count, count == 1 ? "" : "s");
    }
    draw_text(dc, footer, 20, 534, 520, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
}

static LRESULT CALLBACK recordings_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint_recordings_window(mem);
        BitBlt(hdc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        if (g_recwin.scroll_dragging) {
            recwin_scroll_from_y(y);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int row = recwin_row_at(x, y);
        if (g_recwin.pressed >= 0 && row != g_recwin.pressed)
            row = -1;
        bool close = recwin_close_hit(x, y);
        int hp = (row >= 0 && recwin_play_hit(x, y, row)) ? row : -1;
        if (g_recwin.pressed_play >= 0 && hp != g_recwin.pressed_play)
            hp = -1;
        int hc = (row >= 0 && recwin_copy_hit(x, y, row)) ? row : -1;
        if (g_recwin.pressed_copy >= 0 && hc != g_recwin.pressed_copy)
            hc = -1;
        if (row != g_recwin.hover || close != g_recwin.close_hover ||
            hp != g_recwin.hover_play || hc != g_recwin.hover_copy) {
            g_recwin.hover = row;
            g_recwin.close_hover = close;
            g_recwin.hover_play = hp;
            g_recwin.hover_copy = hc;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_recwin.hover = -1;
        g_recwin.hover_play = -1;
        g_recwin.hover_copy = -1;
        g_recwin.close_hover = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        if (recwin_close_hit(x, y)) {
            g_recwin.close_pressed = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (recwin_scrollbar_hit(x, y)) {
            g_recwin.scroll_dragging = true;
            recwin_scroll_from_y(y);
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int row = recwin_row_at(x, y);
        if (row >= 0) {
            if (recwin_play_hit(x, y, row))
                g_recwin.pressed_play = row;
            else if (recwin_copy_hit(x, y, row))
                g_recwin.pressed_copy = row;
            else
                g_recwin.pressed = row;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        if (g_recwin.scroll_dragging) {
            g_recwin.scroll_dragging = false;
            recwin_scroll_from_y(y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        bool close_click = g_recwin.close_pressed && recwin_close_hit(x, y);
        int play_row = g_recwin.pressed_play;
        bool play_click = play_row >= 0 && recwin_play_hit(x, y, play_row);
        int copy_row = g_recwin.pressed_copy;
        bool copy_click = copy_row >= 0 && recwin_copy_hit(x, y, copy_row);
        int pressed = g_recwin.pressed;
        bool row_click = pressed >= 0 && recwin_row_at(x, y) == pressed;
        g_recwin.close_pressed = false;
        g_recwin.pressed = -1;
        g_recwin.pressed_play = -1;
        g_recwin.pressed_copy = -1;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (close_click) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (play_click && play_row < (int)g_recwin.items.size()) {
            const RecordingEntry& e = g_recwin.items[(size_t)play_row];
            if (g_rec_playing && g_rec_playing_path == e.path) {
                stop_recording_playback();
                g_recwin.status = "Playback stopped: " + e.name;
            } else if (start_recording_playback(e.path)) {
                g_recwin.status = "Playing: " + e.name;
            } else {
                g_recwin.status = "Could not play the recording";
            }
        } else if ((copy_click || row_click) && pressed < (int)g_recwin.items.size()) {
            int copy_idx = copy_click ? copy_row : pressed;
            if (copy_idx >= 0 && copy_idx < (int)g_recwin.items.size()) {
                const RecordingEntry& e = g_recwin.items[(size_t)copy_idx];
                if (copy_file_to_clipboard(hwnd, e.path)) {
                    g_recwin.copied = copy_idx;
                    g_recwin.status = "Copied: " + e.name +
                                      "  -  press Ctrl+V in Discord or WhatsApp";
                } else {
                    g_recwin.status = "Could not copy the recording to the clipboard";
                }
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_recwin.pressed = -1;
        g_recwin.pressed_play = -1;
        g_recwin.pressed_copy = -1;
        g_recwin.scroll_dragging = false;
        g_recwin.close_pressed = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        if (wp == 1 && g_rec_playing) {
            wchar_t mode[32] = {};
            if (mciSendStringW(L"status recplay mode", mode, 32, nullptr) != 0 ||
                _wcsicmp(mode, L"playing") != 0) {
                mciSendStringW(L"close recplay", nullptr, 0, nullptr);
                g_rec_playing = false;
                g_rec_playing_path.clear();
                g_recwin.status = "Playback finished";
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (delta > 0)
            g_recwin.scroll--;
        else if (delta < 0)
            g_recwin.scroll++;
        clamp_recwin_scroll();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        stop_recording_playback();
        g_recwin.hwnd = nullptr;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void open_recordings_window(HWND owner)
{
    if (g_recwin.hwnd && IsWindow(g_recwin.hwnd)) {
        load_recordings_list();
        ShowWindow(g_recwin.hwnd, SW_SHOW);
        SetForegroundWindow(g_recwin.hwnd);
        InvalidateRect(g_recwin.hwnd, nullptr, FALSE);
        return;
    }
    load_recordings_list();
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = recordings_proc;
        wc.hInstance = inst;
        wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPORecordings";
        if (!RegisterClassA(&wc))
            return;
        registered = true;
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rc = { 0, 0, px((float)kRecWinW), px((float)kRecWinH) };
    AdjustWindowRect(&rc, style, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int x, y;
    RECT wr;
    if (owner && IsWindowVisible(owner) && GetWindowRect(owner, &wr)) {
        x = wr.left + (wr.right - wr.left - w) / 2;
        y = wr.top + (wr.bottom - wr.top - h) / 2;
    } else {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        x = work.left + (work.right - work.left - w) / 2;
        y = work.top + (work.bottom - work.top - h) / 2;
    }
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "LightAPORecordings",
                               "LightAPO - Recent recordings", style, x, y, w, h,
                               owner, nullptr, inst, nullptr);
    if (!dlg)
        return;
    g_recwin.hwnd = dlg;
    if (g_icon_big)
        SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
    apply_title_bar(dlg);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    UpdateWindow(dlg);
    SetTimer(dlg, 1, 250, nullptr);
}

struct PresetHistoryEntry {
    std::string path;
    std::string label;
};

struct PresetsWindowState {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    int hover_profile = -1;
    int pressed_profile = -1;
    int hover_history = -1;
    int pressed_history = -1;
    int hover_btn = 0;
    int pressed_btn = 0;
    bool close_hover = false;
    bool close_pressed = false;
    int profile_scroll = 0;
    int history_scroll = 0;
    std::vector<PresetHistoryEntry> history;
    std::string status;
};

static PresetsWindowState g_presets;
static const int kPresetWinW = 680;
static const int kPresetWinH = 568;
static const int kPresetListY = 86;
static const int kPresetLeftX = 20;
static const int kPresetLeftW = 306;
static const int kPresetRightX = 354;
static const int kPresetRightW = 306;
static const int kPresetRowH = 42;
static const int kPresetRowPitch = 48;
static const int kPresetVisibleRows = 8;
static const int PA_SAVE = 1;
static const int PA_SAVE_AS = 2;
static const int PA_RENAME = 3;
static const int PA_DELETE = 4;

static bool preset_close_hit(int x, int y)
{
    return point_in(x, y, 596, 14, 660, 44);
}

static int preset_btn_at(int x, int y)
{
    if (point_in(x, y, 20, 482, 104, 514)) return PA_SAVE;
    if (point_in(x, y, 112, 482, 222, 514)) return PA_SAVE_AS;
    if (point_in(x, y, 230, 482, 330, 514)) return PA_RENAME;
    if (point_in(x, y, 338, 482, 422, 514)) return PA_DELETE;
    return 0;
}

static int preset_slot_at(int x, int y, int list_x, int list_w)
{
    if (x < list_x || x > list_x + list_w)
        return -1;
    if (y < kPresetListY)
        return -1;
    int rel = y - kPresetListY;
    int slot = rel / kPresetRowPitch;
    int off = rel % kPresetRowPitch;
    if (slot < 0 || slot >= kPresetVisibleRows || off > kPresetRowH)
        return -1;
    return slot;
}

static void presetwin_clamp_scroll()
{
    int max_p = (int)g_profiles.size() - kPresetVisibleRows;
    if (max_p < 0) max_p = 0;
    if (g_presets.profile_scroll > max_p) g_presets.profile_scroll = max_p;
    if (g_presets.profile_scroll < 0) g_presets.profile_scroll = 0;
    int max_h = (int)g_presets.history.size() - kPresetVisibleRows;
    if (max_h < 0) max_h = 0;
    if (g_presets.history_scroll > max_h) g_presets.history_scroll = max_h;
    if (g_presets.history_scroll < 0) g_presets.history_scroll = 0;
}

static void presetwin_reload()
{
    g_presets.history.clear();
    list_history_files(g_profile);
    int max_entries = (int)g_history_files.size();
    if (max_entries > 20)
        max_entries = 20;
    std::vector<std::string> keys((size_t)max_entries);
    for (int i = 0; i < max_entries; i++)
        keys[(size_t)i] = history_date_key(g_history_files[(size_t)i]);
    for (int i = 0; i < max_entries; i++) {
        int ordinal = 1, same_day = 0;
        for (int j = 0; j < max_entries; j++) {
            if (keys[(size_t)j] == keys[(size_t)i]) {
                same_day++;
                if (j < i)
                    ordinal++;
            }
        }
        PresetHistoryEntry e;
        e.path = g_history_files[(size_t)i];
        e.label = history_label(g_profile, keys[(size_t)i], ordinal, same_day);
        g_presets.history.push_back(e);
    }
    presetwin_clamp_scroll();
}

static void paint_presets_window(HDC dc)
{
    RECT all = { 0, 0, px((float)kPresetWinW), px((float)kPresetWinH) };
    HBRUSH bg = CreateSolidBrush(g_theme.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    draw_text(dc, "Presets", 20, 10, 400, 36,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_header_font, g_theme.text);
    draw_text(dc, "Select a preset to apply it, or restore a history snapshot.", 20, 44, 480, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_plain_button(dc, 596, 14, 660, 44, "Close",
                      g_presets.close_hover, g_presets.close_pressed, false);

    int pcount = (int)g_profiles.size();
    int hcount = (int)g_presets.history.size();
    char left_title[64], right_title[96];
    snprintf(left_title, sizeof(left_title), "Profiles (%d)", pcount);
    snprintf(right_title, sizeof(right_title), "History - %s (%d)", g_profile.c_str(), hcount);
    draw_text(dc, left_title, kPresetLeftX, 64, kPresetLeftW, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_text(dc, right_title, kPresetRightX, 64, kPresetRightW, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
              g_small_font, g_theme.text2);

    for (int slot = 0; slot < kPresetVisibleRows; slot++) {
        int idx = g_presets.profile_scroll + slot;
        if (idx >= pcount)
            break;
        int y = kPresetListY + slot * kPresetRowPitch;
        bool current = g_profiles[(size_t)idx] == g_profile;
        bool active = g_presets.hover_profile == idx || g_presets.pressed_profile == idx;
        COLORREF fill = g_presets.pressed_profile == idx ? g_theme.control_pressed
                        : active ? g_theme.control_hover
                        : current ? g_theme.control_hover : g_theme.control;
        fill_round(dc, (float)kPresetLeftX, (float)y,
                   (float)(kPresetLeftX + kPresetLeftW), (float)(y + kPresetRowH),
                   6, fill, &g_theme.control_border);
        if (current)
            fill_round(dc, (float)kPresetLeftX, (float)y, (float)(kPresetLeftX + 4),
                       (float)(y + kPresetRowH), 2, g_theme.accent);
        std::string label = g_profiles[(size_t)idx];
        if (current && g_unsaved)
            label += " *";
        draw_text(dc, label, kPresetLeftX + 16, y + 4, kPresetLeftW - 28, 34,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                  g_font, g_theme.text);
    }

    if (hcount == 0) {
        draw_text(dc, "No history snapshots for this preset.", kPresetRightX, kPresetListY + 10,
                  kPresetRightW, 20, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                  g_small_font, g_theme.text2);
    }
    for (int slot = 0; slot < kPresetVisibleRows; slot++) {
        int idx = g_presets.history_scroll + slot;
        if (idx >= hcount)
            break;
        int y = kPresetListY + slot * kPresetRowPitch;
        bool active = g_presets.hover_history == idx || g_presets.pressed_history == idx;
        COLORREF fill = g_presets.pressed_history == idx ? g_theme.control_pressed
                        : active ? g_theme.control_hover : g_theme.control;
        fill_round(dc, (float)kPresetRightX, (float)y,
                   (float)(kPresetRightX + kPresetRightW), (float)(y + kPresetRowH),
                   6, fill, &g_theme.control_border);
        draw_text(dc, g_presets.history[(size_t)idx].label,
                  kPresetRightX + 14, y + 4, kPresetRightW - 24, 34,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                  g_font, g_theme.text);
    }

    bool is_default = (g_profile == "Default");
    draw_plain_button(dc, 20, 482, 104, 514, "Save",
                      g_presets.hover_btn == PA_SAVE, g_presets.pressed_btn == PA_SAVE, false);
    draw_plain_button(dc, 112, 482, 222, 514, "Save as...",
                      g_presets.hover_btn == PA_SAVE_AS, g_presets.pressed_btn == PA_SAVE_AS, false);
    draw_plain_button(dc, 230, 482, 330, 514, "Rename...",
                      g_presets.hover_btn == PA_RENAME, g_presets.pressed_btn == PA_RENAME, is_default);
    draw_plain_button(dc, 338, 482, 422, 514, "Delete",
                      g_presets.hover_btn == PA_DELETE, g_presets.pressed_btn == PA_DELETE, is_default);

    std::string status = g_presets.status.empty()
        ? "Use the mouse wheel over a list to scroll. Unsaved changes are marked with *."
        : g_presets.status;
    draw_text(dc, status, 20, 526, 640, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
              g_small_font, g_presets.status.empty() ? g_theme.text2 : g_theme.text);
}

static LRESULT CALLBACK presets_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint_presets_window(mem);
        BitBlt(hdc, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            scan_profile_dir();
            presetwin_reload();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        int slot = preset_slot_at(x, y, kPresetLeftX, kPresetLeftW);
        int hp = (slot >= 0 && g_presets.profile_scroll + slot < (int)g_profiles.size())
                     ? g_presets.profile_scroll + slot : -1;
        if (g_presets.pressed_profile >= 0 && hp != g_presets.pressed_profile)
            hp = -1;
        int hslot = preset_slot_at(x, y, kPresetRightX, kPresetRightW);
        int hh = (hslot >= 0 && g_presets.history_scroll + hslot < (int)g_presets.history.size())
                     ? g_presets.history_scroll + hslot : -1;
        if (g_presets.pressed_history >= 0 && hh != g_presets.pressed_history)
            hh = -1;
        int btn = preset_btn_at(x, y);
        if (g_presets.pressed_btn != 0 && btn != g_presets.pressed_btn)
            btn = 0;
        bool close = preset_close_hit(x, y);
        if (hp != g_presets.hover_profile || hh != g_presets.hover_history ||
            btn != g_presets.hover_btn || close != g_presets.close_hover) {
            g_presets.hover_profile = hp;
            g_presets.hover_history = hh;
            g_presets.hover_btn = btn;
            g_presets.close_hover = close;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_presets.hover_profile = -1;
        g_presets.hover_history = -1;
        g_presets.hover_btn = 0;
        g_presets.close_hover = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        if (preset_close_hit(x, y)) {
            g_presets.close_pressed = true;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int btn = preset_btn_at(x, y);
        if (btn != 0) {
            bool disabled = (g_profile == "Default") && (btn == PA_RENAME || btn == PA_DELETE);
            if (!disabled) {
                g_presets.pressed_btn = btn;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        int slot = preset_slot_at(x, y, kPresetLeftX, kPresetLeftW);
        if (slot >= 0 && g_presets.profile_scroll + slot < (int)g_profiles.size()) {
            g_presets.pressed_profile = g_presets.profile_scroll + slot;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        int hslot = preset_slot_at(x, y, kPresetRightX, kPresetRightW);
        if (hslot >= 0 && g_presets.history_scroll + hslot < (int)g_presets.history.size()) {
            g_presets.pressed_history = g_presets.history_scroll + hslot;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        bool close_click = g_presets.close_pressed && preset_close_hit(x, y);
        int btn = g_presets.pressed_btn;
        bool btn_click = btn != 0 && preset_btn_at(x, y) == btn;
        int prof = g_presets.pressed_profile;
        bool prof_click = prof >= 0 && preset_slot_at(x, y, kPresetLeftX, kPresetLeftW) >= 0 &&
                          g_presets.profile_scroll + preset_slot_at(x, y, kPresetLeftX, kPresetLeftW) == prof;
        int hist = g_presets.pressed_history;
        bool hist_click = hist >= 0 && preset_slot_at(x, y, kPresetRightX, kPresetRightW) >= 0 &&
                          g_presets.history_scroll + preset_slot_at(x, y, kPresetRightX, kPresetRightW) == hist;
        g_presets.close_pressed = false;
        g_presets.pressed_btn = 0;
        g_presets.pressed_profile = -1;
        g_presets.pressed_history = -1;
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if (close_click) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (btn_click) {
            g_presets.status.clear();
            if (btn == PA_SAVE) {
                action_save_prompt(hwnd);
                g_presets.status = "Preset saved";
            } else if (btn == PA_SAVE_AS) {
                action_save_as(hwnd);
                g_presets.status = "Preset saved";
            } else if (btn == PA_RENAME) {
                action_rename_preset(hwnd);
                g_presets.status = "Preset renamed";
            } else if (btn == PA_DELETE) {
                action_delete_preset(hwnd);
                g_presets.status = "Preset deleted";
            }
            scan_profile_dir();
            presetwin_reload();
            if (g_main_hwnd)
                InvalidateRect(g_main_hwnd, nullptr, FALSE);
        } else if (prof_click && prof < (int)g_profiles.size()) {
            select_profile(g_main_hwnd, g_profiles[(size_t)prof]);
            g_presets.status = "Applied preset: " + g_profile;
            presetwin_reload();
        } else if (hist_click && hist < (int)g_presets.history.size()) {
            apply_history_file(g_main_hwnd, g_presets.history[(size_t)hist].path);
            g_presets.status = "History snapshot loaded - Save to keep";
            presetwin_reload();
            if (g_main_hwnd)
                InvalidateRect(g_main_hwnd, nullptr, FALSE);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_presets.pressed_profile = -1;
        g_presets.pressed_history = -1;
        g_presets.pressed_btn = 0;
        g_presets.close_pressed = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hwnd, &pt);
        int x = logical_x(pt.x);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (x < (kPresetLeftX + kPresetLeftW + kPresetRightX) / 2) {
            if (delta > 0) g_presets.profile_scroll--; else if (delta < 0) g_presets.profile_scroll++;
        } else {
            if (delta > 0) g_presets.history_scroll--; else if (delta < 0) g_presets.history_scroll++;
        }
        presetwin_clamp_scroll();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        g_presets.hwnd = nullptr;
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void open_presets_window(HWND owner)
{
    if (g_presets.hwnd && IsWindow(g_presets.hwnd)) {
        scan_profile_dir();
        presetwin_reload();
        ShowWindow(g_presets.hwnd, SW_SHOW);
        SetForegroundWindow(g_presets.hwnd);
        InvalidateRect(g_presets.hwnd, nullptr, FALSE);
        return;
    }
    scan_profile_dir();
    g_presets.status.clear();
    presetwin_reload();
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrA(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = presets_proc;
        wc.hInstance = inst;
        wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = "LightAPOPresets";
        if (!RegisterClassA(&wc))
            return;
        registered = true;
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rc = { 0, 0, px((float)kPresetWinW), px((float)kPresetWinH) };
    AdjustWindowRect(&rc, style, FALSE);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int x, y;
    RECT wr;
    if (owner && IsWindowVisible(owner) && GetWindowRect(owner, &wr)) {
        x = wr.left + (wr.right - wr.left - w) / 2;
        y = wr.top + (wr.bottom - wr.top - h) / 2;
    } else {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        x = work.left + (work.right - work.left - w) / 2;
        y = work.top + (work.bottom - work.top - h) / 2;
    }
    HWND dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "LightAPOPresets", "LightAPO - Presets",
                               style, x, y, w, h, owner, nullptr, inst, nullptr);
    if (!dlg)
        return;
    g_presets.hwnd = dlg;
    g_presets.owner = owner;
    if (g_icon_big)
        SendMessageA(dlg, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(dlg, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
    apply_title_bar(dlg);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    UpdateWindow(dlg);
}

static void draw_card(HDC dc, int y, int h)
{
    fill_round(dc, (float)kCardX, (float)y, (float)(kCardX + kCardW), (float)(y + h), 8,
               g_theme.card, &g_theme.card_border);
}

static void draw_card_rect(HDC dc, int x, int y, int w, int h)
{
    fill_round(dc, (float)x, (float)y, (float)(x + w), (float)(y + h), 8,
               g_theme.card, &g_theme.card_border);
}

static const int kSettingIds[kSetRowCount] = {
    SETTINGS_ID_REALTEK_POPUP,
    SETTINGS_ID_MPO,
    SETTINGS_ID_STARTUP,
    SETTINGS_ID_CLOSE_TRAY,
    SETTINGS_ID_TOPMOST,
    SETTINGS_ID_START_MIN,
    SETTINGS_ID_REMEMBER_POS,
    SETTINGS_ID_UPDATE_AUTO
};

static const char* kSettingLabels[kSetRowCount] = {
    "Disable front panel popup dialog",
    "Disable MPO (Multi-Plane Overlay)",
    "Start with Windows (minimized)",
    "Minimize to tray on close",
    "Always on top",
    "Start minimized to tray",
    "Remember window position",
    "Check for updates automatically"
};

static const char* kSettingDescs[kSetRowCount] = {
    "Realtek audio: keep front and rear outputs active without the jack popup.",
    "Sets Dwm OverlayTestMode = 5. Restart Windows to apply.",
    "Launch LightAPO to the system tray when you sign in.",
    "Closing the window keeps LightAPO running in the tray.",
    "Keep the LightAPO window above other windows.",
    "Open LightAPO hidden in the tray on every launch.",
    "Restore the last window position when LightAPO opens.",
    "Check GitHub Releases once a day and notify when a newer version is available."
};

static void draw_switch(HDC dc, int x, int y, bool on, bool disabled)
{
    COLORREF track = disabled ? g_theme.track : (on ? g_theme.accent : g_theme.track);
    COLORREF border = disabled ? g_theme.control_border
                               : (on ? g_theme.accent : g_theme.control_border);
    fill_round(dc, (float)x, (float)y, (float)(x + 40), (float)(y + 20), 10, track, &border);
    float cx = (on && !disabled) ? (float)(x + 30) : (float)(x + 10);
    float cy = (float)(y + 10);
    fill_round(dc, cx - 6, cy - 6, cx + 6, cy + 6, 6, RGB(255, 255, 255), nullptr);
}

static void draw_plain_button(HDC dc, int l, int t, int r, int b, const char* text,
                              bool hover, bool pressed, bool disabled)
{
    COLORREF fill = disabled ? g_theme.control
                    : (pressed && hover ? g_theme.control_pressed
                       : hover ? g_theme.control_hover : g_theme.control);
    fill_round(dc, (float)l, (float)t, (float)r, (float)b, 4, fill, &g_theme.control_border);
    draw_text(dc, text, l, t, r - l, b - t, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              g_font, disabled ? g_theme.text2 : g_theme.text);
}

static void draw_chevron(HDC dc, int cx, int cy, bool up)
{
    int d = up ? 2 : -2;
    int dy1 = px((float)(cy + d * 2));
    int dy2 = px((float)(cy - d * 2));
    HPEN pen = CreatePen(PS_SOLID, 1, g_theme.text2);
    HPEN old = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, px((float)(cx - 4)), dy1, nullptr);
    LineTo(dc, px((float)cx), dy2);
    LineTo(dc, px((float)(cx + 4)), dy1);
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void paint_page_header(HDC dc, const char* title)
{
    draw_card_rect(dc, kCardX, kHeaderCardY, kCardW, kHeaderCardH);
    draw_text(dc, title, kCardX + 16, 10, kBackL - (kCardX + 16) - 8, 32,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_header_font, g_theme.text);
    draw_text(dc, g_status, kCardX + 16, 42, kBackL - (kCardX + 16) - 8, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

    COLORREF back_fill = g_back_pressed && g_back_hover ? g_theme.control_pressed
                         : g_back_hover ? g_theme.control_hover : g_theme.control;
    fill_round(dc, (float)kBackL, (float)kBackT, (float)kBackR, (float)kBackB, 4,
               back_fill, &g_theme.control_border);
    draw_text(dc, "Back", kBackL, kBackT, kBackR - kBackL, kBackB - kBackT,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
}

static void paint_settings(HDC dc)
{
    paint_page_header(dc, "More");

    // Audio driver info card with shortcuts to the Realtek pages.
    draw_card_rect(dc, kCardX, kDriverCardY, kCardW, kDriverCardH);
    draw_text(dc, "Audio driver", 44, kDriverCardY + 8, 300, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    if (g_realtek_detected) {
        draw_text(dc, g_driver_name, 44, kDriverCardY + 24, 548, 22,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_font, g_theme.text);
        draw_text(dc, "Version " + g_driver_version, 44, kDriverCardY + 48, 548, 16,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    } else {
        draw_text(dc, "No Realtek audio driver detected", 44, kDriverCardY + 30, 548, 22,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text2);
    }
    draw_plain_button(dc, kMicNavL, kMicNavT, kMicNavR, kMicNavB, "Microphone",
                      g_mic_nav_hover, g_mic_nav_pressed, false);
    draw_plain_button(dc, kConnNavL, kConnNavT, kConnNavR, kConnNavB, "Connectors",
                      g_conn_nav_hover, g_conn_nav_pressed, false);

    draw_card_rect(dc, kCardX, kSetCardY, kCardW, kSetCardH);
    for (int i = 0; i < kSetRowCount; i++) {
        int ry = kSetRowY + i * kSetRowH;
        int id = kSettingIds[i];
        bool on = setting_is_on(id);
        bool disabled = (id == SETTINGS_ID_REALTEK_POPUP && !g_realtek_detected);
        if (g_hover_setting == i || g_pressed_setting == i) {
            fill_round(dc, (float)kSetRowX, (float)(ry + 2),
                       (float)(kSetRowX + kSetRowW), (float)(ry + kSetRowH - 2),
                       6, g_theme.control_hover);
        }
        COLORREF label_color = disabled ? g_theme.text2 : g_theme.text;
        const char* desc = kSettingDescs[i];
        if (disabled)
            desc = "Realtek audio driver not detected.";
        draw_text(dc, kSettingLabels[i], 44, ry + 7, 800, 20,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, label_color);
        draw_text(dc, desc, 44, ry + 27, 800, 18,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

        draw_switch(dc, 880, ry + 18, on, disabled);

        if (i < kSetRowCount - 1) {
            fill_round(dc, 44, (float)(ry + kSetRowH - 1), 920, (float)(ry + kSetRowH),
                       0, g_theme.card_border);
        }
    }

    // Updates card: current version, last result and manual check / release link.
    draw_card_rect(dc, kCardX, kUpdateCardY, kCardW, kUpdateCardH);
    draw_text(dc, "Updates", 44, kUpdateCardY + 8, 300, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

    bool available = update_available();
    bool checking = g_update_checking;
    std::string status_line;
    std::string hint_line;
    COLORREF status_color = g_theme.text;
    if (available) {
        status_line = "Update available: v" + g_update_latest;
        status_color = g_theme.green;
        hint_line = "Installed v" LIGHTAPO_VERSION_ANSI
                    ". Open the release page to download and install the new version.";
    } else if (checking) {
        status_line = "Checking for updates...";
        status_color = g_theme.text2;
        hint_line = "Installed v" LIGHTAPO_VERSION_ANSI ". Contacting GitHub Releases.";
    } else if (g_update_error) {
        status_line = "Could not check for updates";
        status_color = g_theme.text2;
        hint_line = "Installed v" LIGHTAPO_VERSION_ANSI
                    ". Check your internet connection and try again.";
    } else if (g_update_checked) {
        status_line = "You're up to date";
        status_color = g_theme.text2;
        hint_line = "Installed v" LIGHTAPO_VERSION_ANSI
                    ". Checks GitHub Releases once a day. No personal data is sent.";
    } else {
        status_line = "Not checked yet";
        status_color = g_theme.text2;
        hint_line = "Installed v" LIGHTAPO_VERSION_ANSI
                    ". Checks GitHub Releases once a day. No personal data is sent.";
    }
    draw_text(dc, status_line.c_str(), 44, kUpdateCardY + 25, 690, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_font, status_color);
    draw_text(dc, hint_line.c_str(), 44, kUpdateCardY + 51, 690, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_small_font,
              g_theme.text2);

    const char* btn_label = available ? "Update now" : (checking ? "Checking..." : "Check now");
    draw_plain_button(dc, kUpdateBtnL, kUpdateBtnT, kUpdateBtnR, kUpdateBtnB, btn_label,
                      g_update_btn_hover, g_update_btn_pressed, checking);

    draw_card_rect(dc, kCardX, kDiagCardY, kCardW, kDiagCardH);
    draw_text(dc, "Diagnostics", 44, kDiagCardY + 9, 118, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    draw_text(dc, "Copy a system report to paste into bug reports.", 168, kDiagCardY + 9, 586, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_small_font,
              g_theme.text2);
    draw_plain_button(dc, kDiagBtnL, kDiagBtnT, kDiagBtnR, kDiagBtnB, "Copy report",
                      g_diag_btn_hover, g_diag_btn_pressed, false);
}

static void paint_microphone(HDC dc)
{
    paint_page_header(dc, "Microphone");
    if (!g_mic_available) {
        draw_card_rect(dc, kCardX, kDriverCardY, kCardW, 180);
        draw_text(dc, "No Realtek microphone detected", 44, kDriverCardY + 30, 840, 24,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text2);
        return;
    }

    // Main volume, mute and microphone boost.
    draw_card_rect(dc, kCardX, kMicVolCardY, kCardW, kMicVolCardH);
    draw_text(dc, "Main Volume", 44, kMicVolCardY + 10, 300, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    char buf[64];
    snprintf(buf, sizeof(buf), "%.0f%%", g_mic_volume * 100.0f);
    draw_text(dc, buf, 700, kMicVolCardY + 10, 120, 20,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);

    float cy = (float)kMicVolY;
    fill_round(dc, (float)kMicVolTrackL, cy - 2, (float)kMicVolTrackR, cy + 2, 2, g_theme.track);
    float hx = (float)(kMicVolTrackL + clamp_d(g_mic_volume, 0.0, 1.0) * (kMicVolTrackR - kMicVolTrackL));
    fill_round(dc, (float)kMicVolTrackL, cy - 2, hx, cy + 2, 2, g_theme.accent);
    draw_thumb(dc, hx, cy, 9.0f, g_mic_hover == MIC_CTL_VOLUME || g_mic_dragging_volume,
               g_mic_pressed == MIC_CTL_VOLUME || g_mic_dragging_volume);

    if (g_mic_hover == MIC_CTL_MUTE || g_mic_pressed == MIC_CTL_MUTE) {
        fill_round(dc, (float)(kMicMuteL - 6), (float)(kMicVolY - 15),
                   (float)(kMicMuteR), (float)(kMicVolY + 15), 4, g_theme.control_hover);
    }
    int cbx = kMicMuteL, cby = kMicVolY - 9;
    fill_round(dc, (float)cbx, (float)cby, (float)(cbx + 18), (float)(cby + 18), 3,
               g_mic_muted ? g_theme.accent : g_theme.control,
               g_mic_muted ? &g_theme.accent : &g_theme.control_border);
    if (g_mic_muted) {
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
        HPEN old = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, px((float)(cbx + 4)), px((float)(cby + 9)), nullptr);
        LineTo(dc, px((float)(cbx + 8)), px((float)(cby + 13)));
        LineTo(dc, px((float)(cbx + 15)), px((float)(cby + 5)));
        SelectObject(dc, old);
        DeleteObject(pen);
    }
    draw_text(dc, "Mute", kMicMuteL + 26, kMicVolY - 12, 60, 24,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);

    draw_text(dc, "Microphone Boost", 44, kMicBoostT + 8, 170, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    fill_round(dc, (float)kMicBoostL, (float)kMicBoostT, (float)kMicBoostR, (float)kMicBoostB, 4,
               g_theme.control, &g_theme.control_border);
    if (g_mic_boost_ok) {
        if (g_mic_boost_db >= 0.0f)
            snprintf(buf, sizeof(buf), "+%.0f dB", g_mic_boost_db);
        else
            snprintf(buf, sizeof(buf), "%.0f dB", g_mic_boost_db);
    } else {
        snprintf(buf, sizeof(buf), "-- dB");
    }
    int btn_x = kMicBoostR - 28;
    draw_text(dc, buf, kMicBoostL + 6, kMicBoostT, btn_x - kMicBoostL - 12,
              kMicBoostB - kMicBoostT, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              g_font, g_mic_boost_ok ? g_theme.text : g_theme.text2);
    fill_round(dc, (float)btn_x, (float)(kMicBoostT + 3), (float)(btn_x + 1),
               (float)(kMicBoostB - 3), 0, g_theme.card_border);
    int up_h = (kMicBoostB - kMicBoostT) / 2;
    if (g_mic_hover == MIC_CTL_BOOST_UP || g_mic_pressed == MIC_CTL_BOOST_UP)
        fill_round(dc, (float)(btn_x + 2), (float)(kMicBoostT + 2), (float)(kMicBoostR - 2),
                   (float)(kMicBoostT + up_h), 3, g_theme.control_hover);
    if (g_mic_hover == MIC_CTL_BOOST_DOWN || g_mic_pressed == MIC_CTL_BOOST_DOWN)
        fill_round(dc, (float)(btn_x + 2), (float)(kMicBoostT + up_h), (float)(kMicBoostR - 2),
                   (float)(kMicBoostB - 2), 3, g_theme.control_hover);
    draw_chevron(dc, btn_x + 14, kMicBoostT + up_h / 2, true);
    draw_chevron(dc, btn_x + 14, kMicBoostT + up_h + up_h / 2, false);

    // Microphone effects.
    draw_card_rect(dc, kCardX, kMicFxCardY, kCardW, kMicFxCardH);
    draw_text(dc, "Microphone Effects", 44, kMicFxCardY + 10, 400, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);

    struct EffectRow { int top; const char* label; const char* desc; bool on; bool available; int ctl; };
    EffectRow rows[2] = {
        { kMicNsRowT, "Noise suppression",
          "Reduces ambient stationary noise while recording.", g_mic_ns, g_mic_ns_ok, MIC_CTL_NS },
        { kMicAecRowT, "Acoustic Echo Cancellation (AEC)",
          "Removes speaker echo picked up by the microphone.", g_mic_aec, g_mic_aec_ok, MIC_CTL_AEC }
    };
    for (int i = 0; i < 2; i++) {
        const EffectRow& row = rows[i];
        if (g_mic_hover == row.ctl || g_mic_pressed == row.ctl) {
            fill_round(dc, 28, (float)(row.top + 2), 932, (float)(row.top + kMicRowH - 2),
                       6, g_theme.control_hover);
        }
        draw_text(dc, row.label, 44, row.top + 4, 800, 20,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font,
                  row.available ? g_theme.text : g_theme.text2);
        draw_text(dc, row.desc, 44, row.top + 24, 800, 18,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
        draw_switch(dc, kMicToggleX, row.top + 12, row.on, !row.available);
    }
    draw_text(dc, "The function will become valid starting from the next recording.", 44,
              kMicAecRowT + 52, 800, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

    // Default format.
    draw_card_rect(dc, kCardX, kMicFmtCardY, kCardW, kMicFmtCardH);
    draw_text(dc, "Default Format", 44, kMicFmtCardY + 10, 400, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    draw_text(dc, "Select the sample rate and bit depth to be used when running in shared mode.",
              44, kMicFmtCardY + 34, 840, 18,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    bool fmt_hover = (g_mic_hover == MIC_CTL_FORMAT || g_mic_hover == MIC_CTL_RESET) && g_mic_format_ok;
    (void)fmt_hover;
    bool f_hover = g_mic_hover == MIC_CTL_FORMAT && g_mic_format_ok;
    bool f_pressed = g_mic_pressed == MIC_CTL_FORMAT && g_mic_format_ok;
    COLORREF f_fill = !g_mic_format_ok ? g_theme.control
                      : (f_pressed && f_hover ? g_theme.control_pressed
                         : f_hover ? g_theme.control_hover : g_theme.control);
    fill_round(dc, (float)kMicFmtFieldL, (float)kMicFmtFieldT, (float)kMicFmtFieldR,
               (float)kMicFmtFieldB, 4, f_fill, &g_theme.control_border);
    std::string fmt_label = g_mic_format_ok ? mic_format_label(g_mic_format) : "--";
    draw_text(dc, fmt_label, kMicFmtFieldL + 12, kMicFmtFieldT,
              kMicFmtFieldR - kMicFmtFieldL - 42, kMicFmtFieldB - kMicFmtFieldT,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font,
              g_mic_format_ok ? g_theme.text : g_theme.text2);
    draw_chevron(dc, kMicFmtFieldR - 18, (kMicFmtFieldT + kMicFmtFieldB) / 2, false);
    draw_plain_button(dc, kMicFmtResetL, kMicFmtFieldT, kMicFmtResetR, kMicFmtFieldB,
                      "Reset", g_mic_hover == MIC_CTL_RESET, g_mic_pressed == MIC_CTL_RESET,
                      !g_mic_format_ok);
}

static COLORREF connector_role_color(const RtkJackPin& pin)
{
    (void)pin;
    switch (pin.role) {
    case 0: return RGB(34, 184, 255);
    case 1: return RGB(255, 92, 168);
    case 2:
    case 4: return RGB(34, 232, 122);
    case 5: return RGB(80, 90, 116);
    case 6: return RGB(255, 152, 32);
    case 7: return RGB(155, 168, 192);
    default: return RGB(127, 139, 176);
    }
}

static void paint_connectors(HDC dc)
{
    paint_page_header(dc, "Connectors");

    // Connector settings toggle.
    draw_card_rect(dc, kCardX, kConnPopupCardY, kCardW, kConnPopupCardH);
    if (g_conn_hover == CONN_CTL_POPUP || g_conn_pressed == CONN_CTL_POPUP) {
        fill_round(dc, (float)kSetRowX, (float)(kConnPopupCardY + 2),
                   (float)(kSetRowX + kSetRowW), (float)(kConnPopupCardY + kConnPopupCardH - 2),
                   6, g_theme.control_hover);
    }
    draw_text(dc, "Connector Settings", 44, kConnPopupCardY + 8, 300, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_text(dc, "Disable front panel popup dialog", 44, kConnPopupCardY + 26, 760, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    draw_text(dc, "Keep front and rear outputs active without the jack popup.", 44,
              kConnPopupCardY + 48, 760, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_switch(dc, 880, kConnPopupCardY + 30, g_conn_popup_disabled, !g_realtek_detected);

    // Connector retasking.
    draw_card_rect(dc, kCardX, kConnRetaskCardY, kCardW, kConnRetaskCardH);
    draw_text(dc, "Connector Retasking", 44, kConnRetaskCardY + 8, 400, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    draw_text(dc, "Back Panel", 44, kConnRetaskCardY + 36, 300, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    draw_text(dc, "Front Panel", 480, kConnRetaskCardY + 36, 300, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    if (g_conn_pins.empty()) {
        const char* msg = g_realtek_detected
            ? "Jack information is unavailable on this audio driver"
            : "No Realtek audio driver detected";
        draw_text(dc, msg, 44, kConnRetaskCardY + 72, 840, 20,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text2);
    }
    for (int i = 0; i < (int)g_conn_pins.size(); i++) {
        int l = 0, t = 0, r = 0, b = 0;
        if (!connector_jack_rect(i, &l, &t, &r, &b))
            continue;
        int ctl = CONN_CTL_JACK_BASE + i;
        if (g_conn_hover == ctl || g_conn_pressed == ctl)
            fill_round(dc, (float)l, (float)t, (float)r, (float)b, 4, g_theme.control_hover);
        int cy = (t + b) / 2;
        fill_circle(dc, (float)(l + 18), (float)cy, 6.0f, connector_role_color(g_conn_pins[i]),
                    &g_theme.control_border);
        draw_text(dc, rtk_role_name(g_conn_pins[i].role), l + 34, t, r - l - 60, b - t,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
        draw_chevron(dc, r - 18, cy, false);
    }

    // Recording device mode.
    draw_card_rect(dc, kCardX, kConnRecCardY, kCardW, kConnRecCardH);
    draw_text(dc, "Recording Device", 44, kConnRecCardY + 10, 400, 22,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    struct RecOption { int top; bool selected; int ctl; const char* label; };
    RecOption opts[2] = {
        { kConnRecTieT, !g_conn_rec_separate, CONN_CTL_REC_TIE,
          "Tie up same type of input jacks, i.e. line-in or microphone, as an input device." },
        { kConnRecSepT, g_conn_rec_separate, CONN_CTL_REC_SEP,
          "Separate all input jacks as independent input devices." }
    };
    for (int i = 0; i < 2; i++) {
        const RecOption& opt = opts[i];
        if (g_conn_hover == opt.ctl || g_conn_pressed == opt.ctl) {
            fill_round(dc, 28, (float)(opt.top + 2), 932, (float)(opt.top + kConnRecH - 2),
                       6, g_theme.control_hover);
        }
        int cy = opt.top + kConnRecH / 2;
        int cx = 60;
        COLORREF border = opt.selected ? g_theme.accent : g_theme.control_border;
        fill_circle(dc, (float)cx, (float)cy, 8.0f, g_theme.control, &border);
        if (opt.selected)
            fill_circle(dc, (float)cx, (float)cy, 4.0f, g_theme.accent, nullptr);
        draw_text(dc, opt.label, 82, opt.top, 830, kConnRecH,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    }
}

static double header_band_db(double f)
{
    if (g_cfg.bands.empty())
        return 0.0;
    if (f <= g_cfg.bands.front().freq)
        return g_cfg.bands.front().gain;
    for (size_t i = 1; i < g_cfg.bands.size(); i++) {
        double f0 = g_cfg.bands[i - 1].freq;
        double f1 = g_cfg.bands[i].freq;
        if (f <= f1) {
            double base = f0 > 1.0 ? f0 : 1.0;
            double denom = f1 / base;
            if (denom < 1.01) denom = 1.01;
            double t = std::log(f / base) / std::log(denom);
            return g_cfg.bands[i - 1].gain +
                   (g_cfg.bands[i].gain - g_cfg.bands[i - 1].gain) * t;
        }
    }
    return g_cfg.bands.back().gain;
}

static double header_eq_db(double f)
{
    double db = g_cfg.preamp_db + header_band_db(f);
    if (std::fabs(g_cfg.lowshelf_gain_db) > 0.001) {
        double fc = g_cfg.lowshelf_fc > 20.0 ? g_cfg.lowshelf_fc : 20.0;
        double ratio = f / fc;
        db += g_cfg.lowshelf_gain_db / (1.0 + ratio * ratio);
    }
    return db;
}

static void draw_header_panel(HDC dc)
{
    draw_card_rect(dc, kCardX, kHeaderCardY, kTitleCardW, kHeaderCardH);
    bool enabled = g_cfg.enabled;

    if (g_status[0]) {
        draw_text(dc, g_status, kCardX + 16, 12, kTitleCardW - 32, 15,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                  g_small_font, g_theme.text);
    } else {
        draw_text(dc, "EQ response", kCardX + 16, 12, 150, 15,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
        draw_text(dc, enabled ? "Active" : "Bypassed", kCardX + kTitleCardW - 100, 12, 84, 15,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  enabled ? g_theme.green : g_theme.text2);
    }

    const float l = (float)(kCardX + 16);
    const float r = (float)(kCardX + kTitleCardW - 16);
    const float t = 30.0f;
    const float b = 55.0f;
    const float mid = (t + b) * 0.5f;
    const float half_h = (b - t) * 0.5f - 1.0f;
    const int N = 96;
    Gdiplus::PointF pts[N];
    for (int i = 0; i < N; i++) {
        double frac = (double)i / (double)(N - 1);
        double f = 20.0 * std::pow(1000.0, frac);
        double db = clamp_d(header_eq_db(f), -12.0, 12.0);
        pts[i].X = l + (r - l) * (float)frac;
        pts[i].Y = mid - (float)(db / 12.0) * half_h;
    }

    COLORREF curve_color = enabled ? g_theme.accent : g_theme.text2;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.ScaleTransform(g_scale, g_scale);

    // Single 0 dB reference line; no background grid.
    Gdiplus::Pen zero_pen(gp(g_theme.card_border), 1.0f);
    g.DrawLine(&zero_pen, l, mid, r, mid);

    Gdiplus::GraphicsPath fill_path;
    fill_path.AddLines(pts, N);
    fill_path.AddLine(pts[N - 1], Gdiplus::PointF(pts[N - 1].X, b));
    fill_path.AddLine(Gdiplus::PointF(pts[N - 1].X, b), Gdiplus::PointF(pts[0].X, b));
    fill_path.CloseFigure();
    Gdiplus::Color fill_color((BYTE)58, GetRValue(curve_color), GetGValue(curve_color), GetBValue(curve_color));
    Gdiplus::SolidBrush fill_brush(fill_color);
    g.FillPath(&fill_brush, &fill_path);

    Gdiplus::GraphicsPath line_path;
    line_path.AddLines(pts, N);
    Gdiplus::Pen curve_pen(gp(curve_color), 2.0f);
    curve_pen.SetStartCap(Gdiplus::LineCapRound);
    curve_pen.SetEndCap(Gdiplus::LineCapRound);
    curve_pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&curve_pen, &line_path);
}

static void paint_recorder_module(HDC dc)
{
    draw_card_rect(dc, kCardX, kRecCardY, kCardW, kRecCardH);
    bool recording = recorder_is_recording();
    bool paused = recorder_is_paused();

    draw_text(dc, "Recorder", 44, kRecCardY + 8, 100, 20,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_font, g_theme.text);
    if (recording) {
        draw_text(dc, paused ? "PAUSED" : "REC", 132, kRecCardY + 8, 100, 20,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  paused ? g_theme.yellow : g_theme.red);
    }
    std::string src_label = recorder_source_name(g_rec_source);
    if (g_rec_source == RECORDER_SOURCE_BOTH)
        src_label += g_rec_auto_level ? " (auto-level)" : " (manual)";
    draw_text(dc, src_label, 44, kRecCardY + 26, 240, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, g_small_font, g_theme.text2);
    std::string last = recorder_last_file();
    size_t slash = last.find_last_of("\\/");
    if (slash != std::string::npos)
        last = last.substr(slash + 1);
    last = last.empty() ? "No recordings yet" : "Saved: " + last;
    draw_text(dc, last, 44, kRecCardY + 42, 240, 16,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
              g_small_font, g_theme.text2);

    draw_plain_button(dc, kRecSettingsL, kRecSettingsT, kRecSettingsR, kRecSettingsB, "Source",
                      g_rec_hover == REC_CTL_SETTINGS, g_rec_pressed == REC_CTL_SETTINGS, recording);
    draw_plain_button(dc, kRecListBtnL, kRecListBtnT, kRecListBtnR, kRecListBtnB, "Recordings",
                      g_rec_hover == REC_CTL_LIST, g_rec_pressed == REC_CTL_LIST, false);

    draw_action_button(dc, kRecButtonL, kRecButtonT, kRecButtonR, kRecButtonB,
                       recording ? "Stop" : "Record",
                       recording ? RGB(196, 43, 28) : g_theme.accent,
                       g_rec_hover == REC_CTL_RECORD, g_rec_pressed == REC_CTL_RECORD);

    draw_plain_button(dc, kRecPauseL, kRecPauseT, kRecPauseR, kRecPauseB,
                      paused ? "Resume" : "Pause",
                      g_rec_hover == REC_CTL_PAUSE, g_rec_pressed == REC_CTL_PAUSE, !recording);

    int total = recording ? (int)recorder_elapsed_seconds() : 0;
    char timer[32];
    snprintf(timer, sizeof(timer), "%02d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
    draw_text(dc, timer, kRecTimerX, kRecTimerY, kRecTimerW, kRecTimerH,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_header_font, g_theme.text);

    // Manual source volumes (moving either slider switches auto-level off).
    struct RecSlider { int l, r, ctl; const char* label; float db; };
    RecSlider sliders[2] = {
        { kRecMicL, kRecMicR, REC_CTL_MIC_SLIDER, "Mic", g_rec_mic_db },
        { kRecStereoL, kRecStereoR, REC_CTL_STEREO_SLIDER, "Stereo", g_rec_stereo_db }
    };
    for (int i = 0; i < 2; i++) {
        const RecSlider& sl = sliders[i];
        draw_text(dc, sl.label, sl.l, kRecSliderLabelY, 80, 16,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
        char val[32];
        snprintf(val, sizeof(val), sl.db >= 0.0f ? "+%.1f dB" : "%.1f dB", sl.db);
        draw_text(dc, val, sl.r - 80, kRecSliderLabelY, 80, 16,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text);
        float frac = (float)clamp_d((sl.db + 24.0) / 48.0, 0.0, 1.0);
        float x = (float)sl.l + frac * (float)(sl.r - sl.l);
        float cy = (float)kRecSliderTrackY;
        fill_round(dc, (float)sl.l, cy - 2.0f, (float)sl.r, cy + 2.0f, 2.0f, g_theme.track);
        fill_round(dc, (float)sl.l, cy - 2.0f, x, cy + 2.0f, 2.0f, g_theme.accent);
        draw_thumb(dc, x, cy, 8.0f, g_rec_hover == sl.ctl, g_rec_pressed == sl.ctl);
    }

    // Recording level meter (L/R), same style and dBFS scale as the peak meter.
    float peaks[2] = { g_rec_meter_l, g_rec_meter_r };
    float num_peaks[2] = { g_rec_num_l, g_rec_num_r };
    const int value_x = kRecMeterBarL + kRecMeterBarW + 8;
    for (int r = 0; r < 2; r++) {
        int by = r == 0 ? kRecMeterBarY1 : kRecMeterBarY2;
        draw_text(dc, r == 0 ? "L" : "R", kRecMeterBarL - 28, by - 6, 18, 18,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font, g_theme.text2);

        fill_round(dc, (float)kRecMeterBarL, (float)by,
                   (float)(kRecMeterBarL + kRecMeterBarW), (float)(by + kRecMeterBarH),
                   3, g_theme.track);
        float peak = peaks[r];
        float frac = meter_bar_fraction(peak);
        float w = frac * (float)kRecMeterBarW;
        if (w > 4.0f) {
            float db = peak > 1e-6f ? 20.0f * std::log10(peak) : -200.0f;
            COLORREF color = peak >= 1.0f ? g_theme.red
                             : (db > -3.0f ? g_theme.yellow : g_theme.green);
            fill_round(dc, (float)kRecMeterBarL, (float)by,
                       (float)kRecMeterBarL + w, (float)(by + kRecMeterBarH), 3, color);
        }
        char val[32];
        float live_peak = num_peaks[r];
        if (live_peak <= 1e-5f)
            snprintf(val, sizeof(val), "-inf dBFS");
        else {
            float db = 20.0f * std::log10(live_peak);
            snprintf(val, sizeof(val), db >= 0.0f ? "+%.1f dBFS" : "%.1f dBFS", db);
        }
        draw_text(dc, val, value_x, by - 6, 84, 18,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE, g_small_font,
                  live_peak >= 1.0f ? g_theme.red : g_theme.text);
    }
    int scale_y = kRecCardY + 164;
    for (int i = 0; i < 5; i++) {
        int cx = kRecMeterBarL + (kRecMeterBarW * i) / 4;
        draw_text(dc, kMeterTicks[i], cx - 30, scale_y, 60, 14,
                  DT_CENTER | DT_SINGLELINE, g_small_font, g_theme.text2);
    }
}

static void paint_all(HDC dc)
{
    RECT all = { 0, 0, px((float)kClientW), px((float)kClientH) };
    HBRUSH bg = CreateSolidBrush(g_theme.bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    if (g_view == 1) {
        paint_settings(dc);
        return;
    }
    if (g_view == 2) {
        paint_microphone(dc);
        return;
    }
    if (g_view == 3) {
        paint_connectors(dc);
        return;
    }

    draw_header_panel(dc);
    draw_card_rect(dc, kPresetCardX, kHeaderCardY, kPresetCardW, kHeaderCardH);
    draw_profile_button(dc);
    draw_save_button(dc);
    draw_ignore_button(dc);
    draw_settings_button(dc);
    draw_mixer_button(dc);
    draw_bypass_button(dc);

    draw_card(dc, kTopCardY, kTopCardH);
    draw_card(dc, kBandCardY, kBandCardH);
    draw_card(dc, kMeterCardY, kMeterCardH);

    char buf[64];
    snprintf(buf, sizeof(buf), "%.2f dB", g_cfg.preamp_db);
    draw_top_slider(dc, "Preamp", g_cfg.preamp_db, kPreampMin, kPreampMax, kPreampY, buf,
                    DRAG_PREAMP, kTopLabelX, 100, kTrackX, kTrackW, kValueX, 76);

    snprintf(buf, sizeof(buf), "%.2f dB", g_cfg.lowshelf_gain_db);
    draw_top_slider(dc, "Bass gain", g_cfg.lowshelf_gain_db, kBassGainMin, kBassGainMax,
                    kBassGainY, buf, DRAG_BASS_GAIN, kTopLabelX, 100, kTrackX, kTrackW,
                    kValueX, 76);

    snprintf(buf, sizeof(buf), "%.0f Hz", g_cfg.lowshelf_fc);
    draw_top_slider(dc, "Bass freq", g_cfg.lowshelf_fc, kBassFreqMin, kBassFreqMax, kBassFreqY,
                    buf, DRAG_BASS_FREQ, kTopLabelX, 100, kTrackX, kTrackW, kValueX, 76);

    draw_band_card(dc);
    draw_meter(dc);
    paint_recorder_module(dc);
}

// ---- Windows theme, accent color and DPI ------------------------------------

static void load_theme()
{
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    g_dark = light == 0;

    if (g_dark) {
        g_theme = { RGB(32, 32, 32), RGB(43, 43, 43), RGB(29, 29, 29),
                    RGB(255, 255, 255), RGB(200, 200, 200),
                    RGB(96, 205, 255), RGB(0, 0, 0),
                    RGB(55, 55, 55), RGB(61, 61, 61), RGB(50, 50, 50), RGB(72, 72, 72),
                    RGB(69, 69, 69), RGB(84, 84, 84), RGB(58, 58, 58), RGB(56, 56, 56),
                    RGB(108, 203, 95), RGB(252, 225, 0), RGB(255, 153, 164) };
    } else {
        g_theme = { RGB(243, 243, 243), RGB(251, 251, 251), RGB(229, 229, 229),
                    RGB(26, 26, 26), RGB(96, 96, 96),
                    RGB(0, 95, 184), RGB(255, 255, 255),
                    RGB(255, 255, 255), RGB(246, 246, 246), RGB(240, 240, 240), RGB(210, 210, 210),
                    RGB(255, 255, 255), RGB(196, 196, 196), RGB(234, 234, 234), RGB(240, 240, 240),
                    RGB(15, 123, 15), RGB(157, 93, 0), RGB(196, 43, 28) };
    }

    // User accent color. Windows uses "Light 2" on dark and "Dark 1" on light.
    BYTE palette[32];
    DWORD bytes = sizeof(palette);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                     L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &bytes) == ERROR_SUCCESS &&
        bytes == sizeof(palette)) {
        const BYTE* c = palette + (g_dark ? 1 : 4) * 4;
        g_theme.accent = RGB(c[0], c[1], c[2]);
    }
}

// Title bar matching the window. Loaded at run time; ignored on older Windows.
static void apply_title_bar(HWND hwnd)
{
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm)
        return;
    typedef HRESULT (WINAPI *SetAttr)(HWND, DWORD, LPCVOID, DWORD);
    SetAttr set_attr = reinterpret_cast<SetAttr>(
        reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    if (set_attr) {
        BOOL dark = g_dark ? TRUE : FALSE;
        set_attr(hwnd, 20, &dark, sizeof(dark));                   // immersive dark mode
        set_attr(hwnd, 35, &g_theme.bg, sizeof(g_theme.bg));       // caption color
        set_attr(hwnd, 36, &g_theme.text, sizeof(g_theme.text));   // caption text
    }
    FreeLibrary(dwm);
}

static void* user32_proc(const char* name)
{
    return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), name));
}

static void enable_dpi_awareness()
{
    typedef BOOL (WINAPI *Fn)(HANDLE);
    Fn fn = reinterpret_cast<Fn>(user32_proc("SetProcessDpiAwarenessContext"));
    if (!fn || !fn(reinterpret_cast<HANDLE>(-4)))   // per monitor v2
        SetProcessDPIAware();
}

static UINT window_dpi(HWND hwnd)
{
    typedef UINT (WINAPI *Fn)(HWND);
    Fn fn = reinterpret_cast<Fn>(user32_proc("GetDpiForWindow"));
    if (fn)
        return fn(hwnd);
    HDC dc = GetDC(hwnd);
    UINT dpi = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(hwnd, dc);
    return dpi;
}

static SIZE window_size_for_client(DWORD style, UINT dpi)
{
    RECT rc = { 0, 0, px((float)kClientW), px((float)kClientH) };
    typedef BOOL (WINAPI *Fn)(LPRECT, DWORD, BOOL, DWORD, UINT);
    Fn fn = reinterpret_cast<Fn>(user32_proc("AdjustWindowRectExForDpi"));
    if (fn)
        fn(&rc, style, FALSE, 0, dpi);
    else
        AdjustWindowRect(&rc, style, FALSE);
    SIZE s = { rc.right - rc.left, rc.bottom - rc.top };
    return s;
}

// Use the monitor's DPI, but never make the window larger than the work area.
static float fit_scale(UINT dpi, const RECT& work)
{
    float s = dpi / 96.0f;
    float max_w = (float)(work.right - work.left) / (float)(kClientW + 16);
    float max_h = (float)(work.bottom - work.top) / (float)(kClientH + 40);
    if (s > max_w) s = max_w;
    if (s > max_h) s = max_h;
    return s;
}

static HFONT make_font(int size, int weight, const wchar_t* face, const wchar_t* fallback)
{
    HFONT font = CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, face);
    // Windows 10 has no Segoe UI Variable: check what was really selected.
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE] = {};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    if (lstrcmpiW(actual, face) != 0) {
        DeleteObject(font);
        font = CreateFontW(-px((float)size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH, fallback);
    }
    return font;
}

static void create_gdi_objects()
{
    g_font = make_font(14, FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    g_small_font = make_font(11, FW_NORMAL, L"Segoe UI Variable Small", L"Segoe UI");
    g_title_font = make_font(14, FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    g_header_font = make_font(26, FW_SEMIBOLD, L"Segoe UI Variable Display", L"Segoe UI");
}

static void destroy_gdi_objects()
{
    if (g_font) DeleteObject(g_font);
    if (g_small_font) DeleteObject(g_small_font);
    if (g_title_font) DeleteObject(g_title_font);
    if (g_header_font) DeleteObject(g_header_font);
    g_font = g_small_font = g_title_font = g_header_font = nullptr;
}

static void update_hover(HWND hwnd, int x, int y)
{
    int kind = DRAG_NONE, band = -1;
    if (point_in_preamp_slider(x, y))
        kind = DRAG_PREAMP;
    else if (point_in_bass_gain_slider(x, y))
        kind = DRAG_BASS_GAIN;
    else if (point_in_bass_freq_slider(x, y))
        kind = DRAG_BASS_FREQ;
    else if (point_in(x, y, kBandLeft, kFaderTop - 8, kBandRight, kFaderBottom + 8)) {
        kind = DRAG_BAND;
        band = nearest_band(x);
    }
    bool profile = point_in_profile(x, y);
    bool save = point_in_save(x, y);
    bool ignore = point_in_ignore(x, y);
    bool settings = point_in_settings(x, y);
    bool mixer = point_in_mixer(x, y);
    bool bypass = point_in_bypass(x, y);
    bool clip = point_in_clip(x, y);
    int rec = recorder_control_at(x, y);
    if (kind != g_hover_kind || band != g_hover_band ||
        profile != g_profile_hover || save != g_save_hover || ignore != g_ignore_hover ||
        settings != g_settings_hover || bypass != g_bypass_hover || clip != g_clip_hover ||
        rec != g_rec_hover || mixer != g_mixer_hover) {
        g_mixer_hover = mixer;
        g_hover_kind = kind;
        g_hover_band = band;
        g_profile_hover = profile;
        g_save_hover = save;
        g_ignore_hover = ignore;
        g_settings_hover = settings;
        g_bypass_hover = bypass;
        g_clip_hover = clip;
        g_rec_hover = rec;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

static int logical_x(int physical)
{
    return (int)std::lround(physical / g_scale);
}

static void hit_test_and_begin_drag(HWND hwnd, int x, int y)
{
    if (point_in_bypass(x, y)) {
        g_bypass_pressed = true;
        g_bypass_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_clip(x, y)) {
        g_clip_pressed = true;
        g_clip_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    int rec = recorder_control_at(x, y);
    if (rec != REC_CTL_NONE) {
        g_rec_pressed = rec;
        g_rec_hover = rec;
        if (rec == REC_CTL_MIC_SLIDER)
            update_rec_slider_from_x(hwnd, x, 0);
        else if (rec == REC_CTL_STEREO_SLIDER)
            update_rec_slider_from_x(hwnd, x, 1);
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_settings(x, y)) {
        g_settings_pressed = true;
        g_settings_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_mixer(x, y)) {
        g_mixer_pressed = true;
        g_mixer_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_profile(x, y)) {
        g_profile_pressed = true;
        g_profile_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_save(x, y)) {
        g_save_pressed = true;
        g_save_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (point_in_ignore(x, y)) {
        g_ignore_pressed = true;
        g_ignore_hover = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }

    if (point_in_preamp_slider(x, y)) {
        g_drag_kind = DRAG_PREAMP;
        SetCapture(hwnd);
        update_from_mouse(hwnd, x, y);
        return;
    }
    if (point_in_bass_gain_slider(x, y)) {
        g_drag_kind = DRAG_BASS_GAIN;
        SetCapture(hwnd);
        update_from_mouse(hwnd, x, y);
        return;
    }
    if (point_in_bass_freq_slider(x, y)) {
        g_drag_kind = DRAG_BASS_FREQ;
        SetCapture(hwnd);
        update_from_mouse(hwnd, x, y);
        return;
    }
    if (point_in(x, y, kBandLeft, kFaderTop - 8, kBandRight, kFaderBottom + 8)) {
        g_drag_band = nearest_band(x);
        if (g_drag_band >= 0) {
            g_drag_kind = DRAG_BAND;
            SetCapture(hwnd);
            update_from_mouse(hwnd, x, y);
        }
        return;
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_msg_taskbar_created && msg == g_msg_taskbar_created) {
        add_tray_icon(hwnd);
        return 0;
    }

    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            refresh_settings_cache();
            if (g_view == 1 || g_view == 3)
                InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_CREATE:
        g_main_hwnd = hwnd;
        open_meter_shared();
        add_tray_icon(hwnd);
        SetTimer(hwnd, TIMER_METER, 33, nullptr);
        SetTimer(hwnd, TIMER_RECORDER, 33, nullptr);
        SetTimer(hwnd, TIMER_UPDATE_START, 4500, nullptr);
        SetTimer(hwnd, TIMER_UPDATE_POLL, 1800000, nullptr);
        SetTimer(hwnd, TIMER_CONFIG_WATCH, 500, nullptr);
        return 0;

    case WM_UPDATE_RESULT: {
        UpdateResult* res = (UpdateResult*)lp;
        if (res) {
            handle_update_result(hwnd, res);
            delete res;
        }
        return 0;
    }

    case WM_SHOW_EXISTING:
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(hwnd);
        return 0;

    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_MINIMIZE) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        break;

    case WM_TRAY_CALLBACK:
        switch (LOWORD(lp)) {
        case WM_LBUTTONUP:
            if (GetTickCount() - g_last_tray_dblclick > GetDoubleClickTime())
                SetTimer(hwnd, TIMER_TRAY_CLICK, GetDoubleClickTime(), nullptr);
            break;
        case WM_LBUTTONDBLCLK:
            KillTimer(hwnd, TIMER_TRAY_CLICK);
            g_last_tray_dblclick = GetTickCount();
            ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
            SetForegroundWindow(hwnd);
            break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            KillTimer(hwnd, TIMER_TRAY_CLICK);
            show_tray_menu(hwnd);
            break;
        }
        return 0;

    case WM_CLOSE:
        if (!g_really_quit && g_minimize_on_close) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        g_really_quit = true;
        DestroyWindow(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client;
        GetClientRect(hwnd, &client);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        IntersectClipRect(mem, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);
        paint_all(mem);
        BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
               ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        if (g_view != 0) {
            if (point_in_back(x, y)) {
                g_back_pressed = true;
                g_back_hover = true;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (g_view == 1) {
                if (point_in(x, y, kMicNavL, kMicNavT, kMicNavR, kMicNavB)) {
                    g_mic_nav_pressed = true;
                    g_mic_nav_hover = true;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (point_in(x, y, kConnNavL, kConnNavT, kConnNavR, kConnNavB)) {
                    g_conn_nav_pressed = true;
                    g_conn_nav_hover = true;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (point_in_update_button(x, y) && !g_update_checking) {
                    g_update_btn_pressed = true;
                    g_update_btn_hover = true;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (point_in_diag_button(x, y)) {
                    g_diag_btn_pressed = true;
                    g_diag_btn_hover = true;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    int row = setting_row_at(x, y);
                    if (row >= 0) {
                        g_pressed_setting = row;
                        g_hover_setting = row;
                        SetCapture(hwnd);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
            } else if (g_view == 2) {
                int ctl = mic_control_at(x, y);
                if (ctl != MIC_CTL_NONE) {
                    g_mic_pressed = ctl;
                    g_mic_hover = ctl;
                    if (ctl == MIC_CTL_VOLUME) {
                        g_mic_dragging_volume = true;
                        update_mic_volume_from_x(hwnd, x);
                    }
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (g_view == 3) {
                int ctl = connector_control_at(x, y);
                if (ctl != CONN_CTL_NONE) {
                    g_conn_pressed = ctl;
                    g_conn_hover = ctl;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        hit_test_and_begin_drag(hwnd, x, y);
        return 0;
    }

    case WM_MOUSEMOVE: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        if (g_view != 0) {
            bool changed = false;
            if (g_back_pressed) {
                bool over = point_in_back(x, y);
                if (over != g_back_hover) {
                    g_back_hover = over;
                    changed = true;
                }
            } else if (g_view == 1) {
                bool mh = point_in(x, y, kMicNavL, kMicNavT, kMicNavR, kMicNavB);
                bool ch = point_in(x, y, kConnNavL, kConnNavT, kConnNavR, kConnNavB);
                if (g_mic_nav_pressed) {
                    if (mh != g_mic_nav_hover) {
                        g_mic_nav_hover = mh;
                        changed = true;
                    }
                } else if (g_conn_nav_pressed) {
                    if (ch != g_conn_nav_hover) {
                        g_conn_nav_hover = ch;
                        changed = true;
                    }
                } else if (g_update_btn_pressed) {
                    bool over = point_in_update_button(x, y);
                    if (over != g_update_btn_hover) {
                        g_update_btn_hover = over;
                        changed = true;
                    }
                } else if (g_diag_btn_pressed) {
                    bool over = point_in_diag_button(x, y);
                    if (over != g_diag_btn_hover) {
                        g_diag_btn_hover = over;
                        changed = true;
                    }
                } else if (g_pressed_setting >= 0) {
                    int row = setting_row_at(x, y);
                    int hover = (row == g_pressed_setting) ? row : -1;
                    if (hover != g_hover_setting) {
                        g_hover_setting = hover;
                        changed = true;
                    }
                } else {
                    bool bh = point_in_back(x, y);
                    int hr = setting_row_at(x, y);
                    bool uh = point_in_update_button(x, y) && !g_update_checking;
                    bool dh = point_in_diag_button(x, y);
                    if (bh != g_back_hover || hr != g_hover_setting || uh != g_update_btn_hover ||
                        dh != g_diag_btn_hover || mh != g_mic_nav_hover || ch != g_conn_nav_hover) {
                        g_back_hover = bh;
                        g_hover_setting = hr;
                        g_update_btn_hover = uh;
                        g_diag_btn_hover = dh;
                        g_mic_nav_hover = mh;
                        g_conn_nav_hover = ch;
                        changed = true;
                    }
                }
            } else if (g_view == 2) {
                int h = mic_control_at(x, y);
                if (g_mic_dragging_volume) {
                    update_mic_volume_from_x(hwnd, x);
                    h = MIC_CTL_VOLUME;
                } else if (g_mic_pressed != MIC_CTL_NONE) {
                    if (h != g_mic_pressed)
                        h = MIC_CTL_NONE;
                }
                bool bh = !g_mic_dragging_volume && g_mic_pressed == MIC_CTL_NONE &&
                          point_in_back(x, y);
                if (h != g_mic_hover || bh != g_back_hover) {
                    g_mic_hover = h;
                    g_back_hover = bh;
                    changed = true;
                }
            } else if (g_view == 3) {
                int h = connector_control_at(x, y);
                if (g_conn_pressed != CONN_CTL_NONE && h != g_conn_pressed)
                    h = CONN_CTL_NONE;
                bool bh = g_conn_pressed == CONN_CTL_NONE && point_in_back(x, y);
                if (h != g_conn_hover || bh != g_back_hover) {
                    g_conn_hover = h;
                    g_back_hover = bh;
                    changed = true;
                }
            }
            if (changed)
                InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_profile_pressed) {
            bool over = point_in_profile(x, y);
            if (over != g_profile_hover) {
                g_profile_hover = over;
                invalidate_logical(hwnd, kProfileL - 2, kProfileT - 2, kProfileR + 2, kProfileB + 2);
            }
        } else if (g_save_pressed) {
            bool over = point_in_save(x, y);
            if (over != g_save_hover) {
                g_save_hover = over;
                invalidate_logical(hwnd, kSaveL - 2, kSaveT - 2, kSaveR + 2, kSaveB + 2);
            }
        } else if (g_ignore_pressed) {
            bool over = point_in_ignore(x, y);
            if (over != g_ignore_hover) {
                g_ignore_hover = over;
                invalidate_logical(hwnd, kIgnoreL - 2, kIgnoreT - 2, kIgnoreR + 2, kIgnoreB + 2);
            }
        } else if (g_mixer_pressed) {
            bool over = point_in_mixer(x, y);
            if (over != g_mixer_hover) {
                g_mixer_hover = over;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        } else if (g_settings_pressed) {
            bool over = point_in_settings(x, y);
            if (over != g_settings_hover) {
                g_settings_hover = over;
                invalidate_logical(hwnd, kSettingsL - 2, kSettingsT - 2, kSettingsR + 2, kSettingsB + 2);
            }
        } else if (g_bypass_pressed) {
            bool over = point_in_bypass(x, y);
            if (over != g_bypass_hover) {
                g_bypass_hover = over;
                invalidate_logical(hwnd, kBypassL - 2, kBypassT - 2, kBypassR + 2, kBypassB + 2);
            }
        } else if (g_clip_pressed) {
            bool over = point_in_clip(x, y);
            if (over != g_clip_hover) {
                g_clip_hover = over;
                invalidate_logical(hwnd, 876, 500, 932, 536);
            }
        } else if (g_rec_pressed == REC_CTL_MIC_SLIDER) {
            update_rec_slider_from_x(hwnd, x, 0);
        } else if (g_rec_pressed == REC_CTL_STEREO_SLIDER) {
            update_rec_slider_from_x(hwnd, x, 1);
        } else if (g_rec_pressed != REC_CTL_NONE) {
            int h = recorder_control_at(x, y);
            if (h != g_rec_pressed)
                h = REC_CTL_NONE;
            if (h != g_rec_hover) {
                g_rec_hover = h;
                invalidate_logical(hwnd, kCardX, kRecCardY, kCardX + kCardW, kRecCardY + kRecCardH);
            }
        } else if (g_drag_kind != DRAG_NONE && GetCapture() == hwnd) {
            update_from_mouse(hwnd, x, y);
        } else {
            update_hover(hwnd, x, y);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        g_hover_kind = DRAG_NONE;
        g_hover_band = -1;
        g_profile_hover = false;
        g_save_hover = false;
        g_ignore_hover = false;
        g_settings_hover = false;
        g_mixer_hover = false;
        g_bypass_hover = false;
        g_clip_hover = false;
        g_back_hover = false;
        g_hover_setting = -1;
        g_update_btn_hover = false;
        g_update_btn_pressed = false;
        g_diag_btn_hover = false;
        g_diag_btn_pressed = false;
        g_mic_nav_hover = false;
        g_conn_nav_hover = false;
        g_mic_hover = MIC_CTL_NONE;
        g_conn_hover = CONN_CTL_NONE;
        g_rec_hover = REC_CTL_NONE;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_LBUTTONUP: {
        int x = logical_x((short)LOWORD(lp));
        int y = logical_x((short)HIWORD(lp));
        if (g_view != 0) {
            if (g_back_pressed) {
                g_back_pressed = false;
                bool click = point_in_back(x, y);
                if (GetCapture() == hwnd)
                    ReleaseCapture();
                if (click) {
                    if (g_view == 1)
                        g_view = 0;
                    else
                        g_view = 1;
                    reset_page_interaction();
                    g_hover_setting = -1;
                    g_pressed_setting = -1;
                    set_status("");
                } else {
                    g_back_hover = false;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (g_view == 1) {
                if (g_mic_nav_pressed) {
                    g_mic_nav_pressed = false;
                    bool click = point_in(x, y, kMicNavL, kMicNavT, kMicNavR, kMicNavB);
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        g_view = 2;
                        reset_page_interaction();
                        g_hover_setting = -1;
                        g_pressed_setting = -1;
                        refresh_microphone_state();
                        set_status("");
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g_conn_nav_pressed) {
                    g_conn_nav_pressed = false;
                    bool click = point_in(x, y, kConnNavL, kConnNavT, kConnNavR, kConnNavB);
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        g_view = 3;
                        reset_page_interaction();
                        g_hover_setting = -1;
                        g_pressed_setting = -1;
                        refresh_connectors_state();
                        set_status("");
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g_update_btn_pressed) {
                    g_update_btn_pressed = false;
                    bool click = point_in_update_button(x, y) && !g_update_checking;
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        if (update_available())
                            open_update_url();
                        else
                            start_update_check(hwnd, true);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g_diag_btn_pressed) {
                    g_diag_btn_pressed = false;
                    bool click = point_in_diag_button(x, y);
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        if (copy_text_to_clipboard(hwnd, build_diagnostics_report())) {
                            log_line("diagnostics copied to clipboard");
                            set_status("Diagnostics copied to clipboard");
                        } else {
                            set_status("Could not copy diagnostics");
                        }
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g_pressed_setting >= 0) {
                    int row = g_pressed_setting;
                    g_pressed_setting = -1;
                    bool click = setting_row_at(x, y) == row;
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click)
                        toggle_setting(hwnd, kSettingIds[row]);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                return 0;
            }
            if (g_view == 2) {
                if (g_mic_dragging_volume) {
                    update_mic_volume_from_x(hwnd, x);
                    g_mic_dragging_volume = false;
                    g_mic_pressed = MIC_CTL_NONE;
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g_mic_pressed != MIC_CTL_NONE) {
                    int ctl = g_mic_pressed;
                    g_mic_pressed = MIC_CTL_NONE;
                    bool click = mic_control_at(x, y) == ctl;
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        if (ctl == MIC_CTL_MUTE) {
                            bool target = !g_mic_muted;
                            if (rtk_mic_set_muted(target)) {
                                refresh_microphone_state();
                                set_status(target ? "Microphone muted" : "Microphone unmuted");
                            } else {
                                set_status("Could not update mute");
                            }
                        } else if (ctl == MIC_CTL_BOOST_UP) {
                            adjust_mic_boost(hwnd, g_mic_boost_step);
                        } else if (ctl == MIC_CTL_BOOST_DOWN) {
                            adjust_mic_boost(hwnd, -g_mic_boost_step);
                        } else if (ctl == MIC_CTL_NS) {
                            toggle_mic_ns(hwnd);
                        } else if (ctl == MIC_CTL_AEC) {
                            toggle_mic_aec(hwnd);
                        } else if (ctl == MIC_CTL_FORMAT) {
                            show_mic_format_menu(hwnd);
                        } else if (ctl == MIC_CTL_RESET) {
                            reset_mic_format(hwnd);
                        }
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                return 0;
            }
            if (g_view == 3) {
                if (g_conn_pressed != CONN_CTL_NONE) {
                    int ctl = g_conn_pressed;
                    g_conn_pressed = CONN_CTL_NONE;
                    bool click = connector_control_at(x, y) == ctl;
                    if (GetCapture() == hwnd)
                        ReleaseCapture();
                    if (click) {
                        if (ctl == CONN_CTL_POPUP)
                            toggle_connector_popup(hwnd);
                        else if (ctl == CONN_CTL_REC_TIE)
                            set_recording_separate(hwnd, false);
                        else if (ctl == CONN_CTL_REC_SEP)
                            set_recording_separate(hwnd, true);
                        else if (ctl >= CONN_CTL_JACK_BASE)
                            show_jack_role_menu(hwnd, ctl - CONN_CTL_JACK_BASE);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                return 0;
            }
            return 0;
        }
        if (g_bypass_pressed) {
            g_bypass_pressed = false;
            bool click = point_in_bypass(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (click)
                toggle_eq(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_clip_pressed) {
            g_clip_pressed = false;
            bool click = point_in_clip(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (click)
                toggle_clip_guard(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_rec_pressed != REC_CTL_NONE) {
            int ctl = g_rec_pressed;
            if (ctl == REC_CTL_MIC_SLIDER || ctl == REC_CTL_STEREO_SLIDER) {
                g_rec_pressed = REC_CTL_NONE;
                update_rec_slider_from_x(hwnd, x, ctl == REC_CTL_MIC_SLIDER ? 0 : 1);
                if (GetCapture() == hwnd)
                    ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            g_rec_pressed = REC_CTL_NONE;
            bool click = recorder_control_at(x, y) == ctl;
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (click) {
                if (ctl == REC_CTL_RECORD)
                    toggle_recording(hwnd);
                else if (ctl == REC_CTL_PAUSE)
                    toggle_recording_pause(hwnd);
                else if (ctl == REC_CTL_SETTINGS)
                    show_recorder_source_menu(hwnd);
                else if (ctl == REC_CTL_LIST)
                    open_recordings_window(hwnd);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_mixer_pressed) {
            g_mixer_pressed = false;
            bool click = point_in_mixer(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            if (click)
                open_mixer(hwnd);
            return 0;
        }
        if (g_settings_pressed) {
            g_settings_pressed = false;
            bool click = point_in_settings(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            if (click) {
                g_view = 1;
                g_hover_setting = -1;
                g_pressed_setting = -1;
                g_mic_nav_hover = g_mic_nav_pressed = false;
                g_conn_nav_hover = g_conn_nav_pressed = false;
                g_back_hover = false;
                g_back_pressed = false;
                g_hover_kind = DRAG_NONE;
                g_hover_band = -1;
                g_profile_hover = g_save_hover = g_ignore_hover = g_settings_hover = false;
                g_update_btn_hover = false;
                g_update_btn_pressed = false;
                g_diag_btn_hover = false;
                g_diag_btn_pressed = false;
                refresh_settings_cache();
                maybe_auto_update_check(hwnd);
                set_status("");
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        if (g_profile_pressed) {
            g_profile_pressed = false;
            bool click = point_in_profile(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            if (click)
                open_presets_window(hwnd);
            return 0;
        }
        if (g_save_pressed) {
            g_save_pressed = false;
            bool click = point_in_save(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (click) {
                g_save_hover = false;
                action_save_prompt(hwnd);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_ignore_pressed) {
            g_ignore_pressed = false;
            bool click = point_in_ignore(x, y);
            if (GetCapture() == hwnd)
                ReleaseCapture();
            if (click) {
                g_ignore_hover = false;
                select_profile(hwnd, g_profile);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (g_drag_kind != DRAG_NONE) {
            update_from_mouse(hwnd, x, y);
            g_drag_kind = DRAG_NONE;
            g_drag_band = -1;
        }
        if (GetCapture() == hwnd)
            ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_CAPTURECHANGED:
        g_profile_pressed = false;
        g_profile_hover = false;
        g_save_pressed = false;
        g_save_hover = false;
        g_ignore_pressed = false;
        g_ignore_hover = false;
        g_settings_pressed = false;
        g_settings_hover = false;
        g_mixer_pressed = false;
        g_mixer_hover = false;
        g_bypass_pressed = false;
        g_bypass_hover = false;
        g_clip_pressed = false;
        g_clip_hover = false;
        g_rec_pressed = REC_CTL_NONE;
        g_rec_hover = REC_CTL_NONE;
        g_mic_nav_pressed = false;
        g_mic_nav_hover = false;
        g_conn_nav_pressed = false;
        g_conn_nav_hover = false;
        g_back_pressed = false;
        g_back_hover = false;
        g_pressed_setting = -1;
        g_mic_pressed = MIC_CTL_NONE;
        g_mic_hover = MIC_CTL_NONE;
        g_conn_pressed = CONN_CTL_NONE;
        g_conn_hover = CONN_CTL_NONE;
        g_mic_dragging_volume = false;
        g_drag_kind = DRAG_NONE;
        g_drag_band = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_SETTINGCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
        load_theme();
        apply_title_bar(hwnd);
        mixer_set_theme(g_theme);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_DPICHANGED: {
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoA(MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST), &mi);
        UINT dpi = HIWORD(wp);
        g_scale = fit_scale(dpi, mi.rcWork);
        destroy_gdi_objects();
        create_gdi_objects();
        SIZE s = window_size_for_client((DWORD)GetWindowLongA(hwnd, GWL_STYLE), dpi);
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, s.cx, s.cy,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && g_view != 0) {
            if (g_view == 2 || g_view == 3)
                g_view = 1;
            else
                g_view = 0;
            reset_page_interaction();
            g_hover_setting = -1;
            g_pressed_setting = -1;
            set_status("");
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        return 0;

    case WM_MOUSEWHEEL: {
        if (g_view != 0)
            return 0;
        POINT pt;
        pt.x = (short)LOWORD(lp);
        pt.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &pt);
        pt.x = logical_x(pt.x);
        pt.y = logical_x(pt.y);
        // Precision touchpads send small deltas; add them up.
        g_wheel_accum += GET_WHEEL_DELTA_WPARAM(wp);
        int delta = g_wheel_accum / WHEEL_DELTA;
        g_wheel_accum -= delta * WHEEL_DELTA;
        if (delta == 0)
            return 0;

        bool changed = false;
        if (point_in_preamp_slider(pt.x, pt.y)) {
            g_cfg.preamp_db = clamp_d(g_cfg.preamp_db + delta * kPreampStep, kPreampMin, kPreampMax);
            changed = true;
        } else if (point_in_bass_gain_slider(pt.x, pt.y)) {
            g_cfg.lowshelf_gain_db = clamp_d(g_cfg.lowshelf_gain_db + delta * kBassGainStep, kBassGainMin, kBassGainMax);
            changed = true;
        } else if (point_in_bass_freq_slider(pt.x, pt.y)) {
            g_cfg.lowshelf_fc = clamp_d(g_cfg.lowshelf_fc + delta * kBassFreqStep, kBassFreqMin, kBassFreqMax);
            changed = true;
        } else if (point_in(pt.x, pt.y, kBandLeft, kFaderTop - 8, kBandRight, kFaderBottom + 8)) {
            int idx = nearest_band(pt.x);
            if (idx >= 0) {
                g_cfg.bands[idx].gain = clamp_d(g_cfg.bands[idx].gain + delta * kBandStep, kBandMin, kBandMax);
                char buf[128];
                snprintf(buf, sizeof(buf), "%.0f Hz: %.1f dB", g_cfg.bands[idx].freq, g_cfg.bands[idx].gain);
                set_status(buf);
                changed = true;
            }
        }
        if (changed) {
            g_unsaved = true;
            InvalidateRect(hwnd, nullptr, FALSE);
            schedule_save(hwnd);
        }
        return 0;
    }

    case WM_TIMER:
        if (wp == TIMER_TRAY_CLICK) {
            KillTimer(hwnd, TIMER_TRAY_CLICK);
            show_tray_menu(hwnd);
            return 0;
        }
        if (wp == TIMER_SAVE) {
            KillTimer(hwnd, TIMER_SAVE);
            g_save_pending = false;
            if (!write_engine_config())
                set_status("Could not write config.txt");
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (wp == TIMER_METER) {
            float pl = 0.0f, pr = 0.0f;
            float gr_db = 0.0f;
            bool active = false;
            bool auto_clipped = false;
            if (g_meter && g_meter->magic == LIGHTEQ_METER_MAGIC) {
                LONG tick = InterlockedCompareExchange(&g_meter->update_tick, 0, 0);
                LONG age = (LONG)((DWORD)GetTickCount() - (DWORD)tick);
                if (g_meter->active && age >= 0 && age < 250) {
                    pl = leqm_bits_to_float(InterlockedCompareExchange(&g_meter->peak_l_bits, 0, 0));
                    pr = leqm_bits_to_float(InterlockedCompareExchange(&g_meter->peak_r_bits, 0, 0));
                    gr_db = leqm_bits_to_float(InterlockedCompareExchange(&g_meter->limiter_gr_bits, 0, 0));
                    active = true;
                }
                // The limiter already controls peaks, so Auto clip does not lower the preamp.
                if (g_clip_guard && !g_cfg.limiter_enabled) {
                    LONG ct = InterlockedCompareExchange(&g_meter->clip_tick, 0, 0);
                    LONG clip_age = (LONG)((DWORD)GetTickCount() - (DWORD)ct);
                    ULONGLONG now64 = GetTickCount64();
                    if (ct != 0 && clip_age >= 0 && clip_age < 250 &&
                        ct != g_clip_last_tick && now64 - g_clip_last_reduce >= 300) {
                        g_clip_last_tick = ct;
                        g_clip_last_reduce = now64;
                        double next_preamp = clamp_d(g_cfg.preamp_db - 1.0, kPreampMin, kPreampMax);
                        if (next_preamp < g_cfg.preamp_db - 0.001) {
                            g_cfg.preamp_db = next_preamp;
                            g_unsaved = true;
                            if (write_engine_config()) {
                                auto_clipped = true;
                                char msg[96];
                                snprintf(msg, sizeof(msg), "Auto clip: preamp %.2f dB",
                                         g_cfg.preamp_db);
                                set_status(msg);
                            } else {
                                set_status("Could not write config.txt");
                            }
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                    }
                }
            }
            (void)auto_clipped;
            g_limiter_gr_db = active ? gr_db : 0.0f;
            if (active) {
                g_disp_l += (pl - g_disp_l) * 0.5f;
                g_disp_r += (pr - g_disp_r) * 0.5f;
            } else {
                g_disp_l *= 0.965f;
                g_disp_r *= 0.965f;
            }
            if (g_disp_l < 0.0005f) g_disp_l = 0.0f;
            if (g_disp_r < 0.0005f) g_disp_r = 0.0f;
            if (++g_meter_text_div >= 4) {
                g_meter_text_div = 0;
                g_num_l = g_disp_l;
                g_num_r = g_disp_r;
            }
            if (g_status[0] && GetTickCount64() >= g_status_until) {
                g_status[0] = '\0';
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            invalidate_meter(hwnd);
            return 0;
        }
        if (wp == TIMER_UPDATE_START || wp == TIMER_UPDATE_POLL) {
            if (wp == TIMER_UPDATE_START)
                KillTimer(hwnd, TIMER_UPDATE_START);
            maybe_auto_update_check(hwnd);
            return 0;
        }
        if (wp == TIMER_CONFIG_WATCH) {
            check_external_config_change(hwnd);
            static int mixer_ticks = 0;
            if (++mixer_ticks % 4 == 0)
                mixer_service();
            return 0;
        }
        if (wp == TIMER_RECORDER) {
            RecorderVisualizer rv;
            recorder_get_visualizer(&rv);
            bool recording = recorder_is_recording();
            if (g_rec_ui_active && !recording) {
                g_rec_ui_active = false;
                std::string err = recorder_last_error();
                if (!err.empty()) {
                    log_line("recording stopped: %s", err.c_str());
                    std::string msg = err;
                    std::string last = recorder_last_file();
                    if (!last.empty())
                        msg += "\n\nThe recorded audio was saved.";
                    prompt_alert(hwnd, "Recorder", msg.c_str());
                    set_status("Recording stopped: audio device disconnected");
                }
                recorder_stop();
                update_tray_icon(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            bool active = recording && !recorder_is_paused();
            if (active) {
                g_rec_meter_l += (rv.peak_l - g_rec_meter_l) * 0.45f;
                g_rec_meter_r += (rv.peak_r - g_rec_meter_r) * 0.45f;
            } else {
                g_rec_meter_l *= 0.85f;
                g_rec_meter_r *= 0.85f;
            }
            if (g_rec_meter_l < 0.0005f) g_rec_meter_l = 0.0f;
            if (g_rec_meter_r < 0.0005f) g_rec_meter_r = 0.0f;
            if (++g_rec_text_div >= 4) {
                g_rec_text_div = 0;
                g_rec_num_l = g_rec_meter_l;
                g_rec_num_r = g_rec_meter_r;
            }
            if (g_view == 0 && (recording || g_rec_meter_l > 0.0f || g_rec_meter_r > 0.0f))
                invalidate_logical(hwnd, kCardX, kRecCardY, kCardX + kCardW,
                                   kRecCardY + kRecCardH + 2);
            return 0;
        }
        return 0;

    case WM_DESTROY:
        if (g_remember_pos)
            save_window_position(hwnd);
        remove_tray_icon();
        // Do not lose a change made just before closing.
        if (g_save_pending) {
            KillTimer(hwnd, TIMER_SAVE);
            write_engine_config();
            g_save_pending = false;
        }
        recorder_stop();
        mixer_shutdown();
        KillTimer(hwnd, TIMER_METER);
        KillTimer(hwnd, TIMER_RECORDER);
        KillTimer(hwnd, TIMER_UPDATE_START);
        KillTimer(hwnd, TIMER_UPDATE_POLL);
        KillTimer(hwnd, TIMER_CONFIG_WATCH);
        close_meter_shared();
        destroy_gdi_objects();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HICON make_tray_icon_variant(bool bypass, bool recording)
{
    if (!g_icon_small)
        return nullptr;
    Gdiplus::Bitmap* base = Gdiplus::Bitmap::FromHICON(g_icon_small);
    if (!base)
        return nullptr;
    UINT w = base->GetWidth(), h = base->GetHeight();
    Gdiplus::Bitmap bmp(w, h, PixelFormat32bppARGB);
    Gdiplus::Rect rect(0, 0, (INT)w, (INT)h);
    Gdiplus::BitmapData src = {}, dst = {};
    bool src_ok = base->LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &src) == Gdiplus::Ok;
    bool dst_ok = src_ok && bmp.LockBits(&rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &dst) == Gdiplus::Ok;
    if (src_ok && dst_ok) {
        for (UINT y = 0; y < h; y++) {
            BYTE* sp = (BYTE*)src.Scan0 + (size_t)y * (size_t)src.Stride;
            BYTE* dp = (BYTE*)dst.Scan0 + (size_t)y * (size_t)dst.Stride;
            for (UINT x = 0; x < w; x++) {
                BYTE b = sp[x * 4 + 0], g = sp[x * 4 + 1], r = sp[x * 4 + 2], a = sp[x * 4 + 3];
                if (bypass && a > 0) {
                    bool white = (r > 190 && g > 190 && b > 190);
                    if (!white) {
                        float lum = 0.30f * r + 0.59f * g + 0.11f * b;
                        r = (BYTE)lum;
                        g = (BYTE)lum;
                        b = (BYTE)lum;
                    }
                }
                dp[x * 4 + 0] = b;
                dp[x * 4 + 1] = g;
                dp[x * 4 + 2] = r;
                dp[x * 4 + 3] = a;
            }
        }
    }
    if (dst_ok)
        bmp.UnlockBits(&dst);
    if (src_ok)
        base->UnlockBits(&src);
    delete base;

    if (recording) {
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float min_dim = (float)(w < h ? w : h);
        float rad = min_dim * 0.27f;
        float cx = (float)w - rad - 0.5f;
        float cy = (float)h - rad - 0.5f;
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.FillEllipse(&white, cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
        Gdiplus::SolidBrush red(Gdiplus::Color(255, 215, 35, 35));
        g.FillEllipse(&red, cx - rad + 1.2f, cy - rad + 1.2f,
                      (rad - 1.2f) * 2.0f, (rad - 1.2f) * 2.0f);
    }
    HICON icon = nullptr;
    bmp.GetHICON(&icon);
    return icon;
}

static void init_tray_state_icons()
{
    for (int i = 0; i < 4; i++) {
        if (g_tray_icons[i]) {
            DestroyIcon(g_tray_icons[i]);
            g_tray_icons[i] = nullptr;
        }
        g_tray_icons[i] = make_tray_icon_variant((i & 1) != 0, (i & 2) != 0);
    }
}

static void destroy_tray_state_icons()
{
    for (int i = 0; i < 4; i++) {
        if (g_tray_icons[i]) {
            DestroyIcon(g_tray_icons[i]);
            g_tray_icons[i] = nullptr;
        }
    }
}

// Returns false when another instance is already running in this session.
// The mutex is held until the process exits.
static bool claim_single_instance(bool show_existing)
{
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\LightAPO.SingleInstance");
    if (!mutex || GetLastError() != ERROR_ALREADY_EXISTS)
        return true;
    // The other instance may still be starting or closing, so retry for a moment.
    for (int i = 0; i < 30; i++) {
        HWND existing = FindWindowA("LightAPOWindow", nullptr);
        if (existing) {
            if (show_existing) {
                DWORD pid = 0;
                GetWindowThreadProcessId(existing, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageA(existing, WM_SHOW_EXISTING, 0, 0);
            }
            break;
        }
        DWORD wait = WaitForSingleObject(mutex, 100);
        if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            return true;
    }
    CloseHandle(mutex);
    return false;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show)
{
    (void)prev;
    bool start_hidden = (cmdline && strstr(cmdline, "--minimized") != nullptr);
    if (!claim_single_instance(!start_hidden))
        return 0;
    load_settings();
    rtk_audio_init();
    load_audio_driver_info();
    refresh_settings_cache();
    if (g_start_minimized)
        start_hidden = true;

    init_profiles();
    LightEqConfig saved_cfg = {};
    bool have_cfg = load_lighteq_config(lighteq_config_path(), &saved_cfg);
    bool enabled = have_cfg ? saved_cfg.enabled : true;
    LightEqConfig prof_cfg;
    if (load_profile_file(g_profile, &prof_cfg)) {
        g_cfg = prof_cfg;
        g_cfg.enabled = enabled;
    } else if (have_cfg) {
        g_cfg = saved_cfg;
    } else {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = enabled;
    }
    if (g_cfg.bands.empty()) {
        g_cfg = default_lighteq_config();
        g_cfg.enabled = enabled;
    }
    g_unsaved = false;
    write_engine_config();
    log_line("started LightAPO v" LIGHTAPO_VERSION_ANSI " profile=%s enabled=%d",
             g_profile.c_str(), g_cfg.enabled ? 1 : 0);
    mixer_init();

    enable_dpi_awareness();
    Gdiplus::GdiplusStartupInput gdiplus_input;
    if (Gdiplus::GdiplusStartup(&g_gdiplus_token, &gdiplus_input, nullptr) != Gdiplus::Ok)
        return 1;
    load_theme();

    g_msg_taskbar_created = RegisterWindowMessageA("TaskbarCreated");
    g_icon_big = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                   LR_DEFAULTCOLOR);
    g_icon_small = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                     LR_DEFAULTCOLOR);
    init_tray_state_icons();

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hIcon = g_icon_big ? g_icon_big : LoadIconW(nullptr, (LPCWSTR)IDI_APPLICATION);
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = "LightAPOWindow";
    if (!RegisterClassA(&wc))
        return 1;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    RECT work;
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0)) {
        work.left = 0; work.top = 0;
        work.right = GetSystemMetrics(SM_CXSCREEN);
        work.bottom = GetSystemMetrics(SM_CYSCREEN);
    }

    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "LightAPO v" LIGHTAPO_VERSION_ANSI, style,
                                work.left, work.top, 100, 100, nullptr, nullptr, inst, nullptr);
    if (!hwnd)
        return 1;

    if (g_icon_big)
        SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small)
        SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);

    UINT dpi = window_dpi(hwnd);
    g_scale = fit_scale(dpi, work);
    create_gdi_objects();
    SIZE size = window_size_for_client(style, dpi);
    int x = work.left + (work.right - work.left - size.cx) / 2;
    int y = work.top + (work.bottom - work.top - size.cy) / 2;
    SetWindowPos(hwnd, nullptr, x, y, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_remember_pos) {
        DWORD wx = reg_get_dword(L"WindowX", 0xFFFFFFFF);
        DWORD wy = reg_get_dword(L"WindowY", 0xFFFFFFFF);
        if (wx != 0xFFFFFFFF && wy != 0xFFFFFFFF)
            SetWindowPos(hwnd, nullptr, (int)(LONG)wx, (int)(LONG)wy, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (g_always_on_top)
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    apply_title_bar(hwnd);

    ShowWindow(hwnd, start_hidden ? SW_HIDE : show);
    if (!start_hidden)
        UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    destroy_tray_state_icons();
    if (g_icon_big)
        DestroyIcon(g_icon_big);
    if (g_icon_small)
        DestroyIcon(g_icon_small);
    Gdiplus::GdiplusShutdown(g_gdiplus_token);
    return 0;
}