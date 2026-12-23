#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "audio_devices.h"
#include "config_format.h"
#include "diagnostics_logic.h"
#include "microphone.h"
#include "ui_kit.h"
#include "window_fit.h"

// State and actions of the main window, shared by its pages. They live in eq_gui.cpp.

extern int g_client_w, g_client_h; // size of the page in logical pixels, never under kBaseW and kBaseH
inline int main_column_w() { return g_client_w - 208; } // the cards at the left of the master

enum Page {
    PAGE_MAIN,
    PAGE_MICROPHONE,
    PAGE_CONNECTORS,
    PAGE_EQUALIZER,
    PAGE_RECORDING,
    PAGE_APPEARANCE,
    PAGE_GENERAL,
    PAGE_HELP,
    PAGE_PRESETS,
    PAGE_RECORDINGS,
    PAGE_COUNT
};

enum Setting {
    SETTING_STARTUP,
    SETTING_START_IN_TRAY,
    SETTING_CLOSE_TO_TRAY,
    SETTING_TOPMOST,
    SETTING_REMEMBER_POSITION,
    SETTING_UPDATES,
    SETTING_MPO,
    SETTING_SPECTRUM
};

extern HWND g_main_hwnd;
extern int g_page;
extern LightEqConfig g_cfg;
extern std::string g_profile;
extern bool g_unsaved;

void repaint();
void show_page(int page);
void focus_key(const std::string& key); // moves the keyboard to that control
void set_status(const char* text);
void eq_changed();                 // after changing g_cfg: marks the preset and writes the file soon
bool ask(const std::string& title, const std::string& message, const char* yes, const char* no);
int popup_menu(int l, int b, const std::vector<std::string>& items, int checked); // index or -1; an empty item is a line

bool read_setting(int setting);
void toggle_setting(int setting);
void set_theme(int theme);         // -1 keeps the current value
void set_theme_colors(int tone, int accent);
ThemeChoice theme_choice();

std::string signed_db(double db, int decimals = 1); // "+3.0", "0.0", "-1.25"
std::string hz_unit(double freq);                    // "70 Hz", "2.6 kHz"
std::string hz_text(double freq);                    // "70", "2.6k"

// Equalizer, in page_eq.cpp
void equalizer(Ui& ui, int y, int height);
void mode_selector(Ui& ui, int l, int t);
int simple_bands();
void set_simple_bands(int count);  // asks first when bands with changes would go

// Main page
void open_presets();               // the menu of the main page
void save_preset();
void save_preset_as();
void rename_preset();
void delete_preset();
bool select_profile(HWND hwnd, const std::string& name);
void load_earlier_version(const std::string& path);
void revert_preset();
void toggle_eq();
void toggle_auto_clip();
bool auto_clip();

struct OutputMeter {
    bool active = false;           // audio is passing through LightAPO now
    float peak[2] = {}, max[2] = {}, rms[2] = {};
    float lufs_short = -200.0f, lufs_average = -200.0f;
    float reduction_db = 0.0f;
    float volume = -1.0f;          // of the Windows output, 0 to 1; -1 unknown
};
extern OutputMeter g_out;
void reset_max();
void reset_loudness();
void set_volume(double volume);

// Mixer, in page_mixer.cpp
static const int kMixerClosedH = 36, kMixerOpenH = 260;
extern bool g_mixer_open;
void toggle_mixer();
void mixer_panel(Ui& ui, int y, bool open);
void mixer_refresh();              // reads the apps and their volumes
void mixer_update_levels(HWND hwnd, int y);
void mixer_service();              // while hidden: gives back the sound of apps muted by a solo
void mixer_end_solo();
void mixer_shutdown();

// Recorder
static const int kRecorderH = 84;
extern int g_rec_source;           // RecorderSource
extern bool g_rec_auto_level;
extern float g_rec_mic_db, g_rec_pc_db;
extern float g_rec_level[2], g_rec_mic_level;
int recorder_top();                // y of the recorder on the main page
double level_fraction(double linear); // place of a level between -60 and 0 dB, 0 to 1
void toggle_recording();
void toggle_recording_pause();
void set_rec_source(int source);
void set_rec_auto_level(bool on);
void set_rec_gain(bool mic, double db);
extern std::wstring g_rec_mic;      // id of the microphone to record, empty for the one of Windows
void set_rec_microphone(const std::wstring& id);
void open_recordings();
void playback_changed();
void open_recordings_folder();

// Microphone and connectors
struct MicState {
    std::vector<MicDevice> devices; // the ones ready to use
    int chosen = -1;                 // the one that the page shows
    float volume = 1.0f;
    bool muted = false;
    bool boost_ok = false;
    float boost = 0.0f, boost_min = 0.0f, boost_max = 30.0f, boost_step = 10.0f;
    bool agc_ok = false, agc = false, ns_ok = false, ns = false, aec_ok = false, aec = false;
    bool format_ok = false;
    MicFormat format;
    std::vector<MicFormat> formats;
};
extern MicState g_mic;
extern float g_mic_level;            // while its page is on screen
void choose_microphone(int index);
void set_mic_volume(double percent);
void toggle_mic_mute();
void set_mic_boost(double db);
void toggle_mic_agc();
void toggle_mic_noise();
void toggle_mic_echo();
void set_mic_format(int index);
void reset_mic_format();
std::string mic_format_label(const MicFormat& f);

extern bool g_realtek_detected;
extern bool g_front_popup_disabled;
extern bool g_inputs_separate;
extern std::vector<SoundCard> g_cards;
extern int g_card;                  // the one that the page shows
bool card_is_realtek();
void choose_card(int index);
void toggle_front_popup();
void toggle_inputs_separate();
void set_jack_role(int index, unsigned role);

// Help
std::string update_status();
bool update_ready();
bool update_checking();
void update_pressed();             // checks, or opens the page of the new version
DiagnosticsSnapshot diagnostics_snapshot();
void help_page(Ui& ui);
void help_boxes(HWND hwnd);        // makes, places or removes the text boxes of the page
void help_command(HWND box, int code);
LRESULT help_colors(HDC dc);
void text_box_focused(int id);     // the keyboard went to a text box by itself

// The pages
void main_page(Ui& ui);
void settings_page(Ui& ui);
void presets_page(Ui& ui);
void recordings_page(Ui& ui);
void refresh_lists();              // reads again what the page on screen lists
