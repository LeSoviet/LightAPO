// A made-up sound card for LightAPOTest.exe. The UI tests can press every control without
// touching the volume, the microphone, the connectors or the apps of the real PC.
// TestCard in the registry key of the tests: 0 Realtek, 1 Realtek that does not say where its
// connectors are, 2 another driver, 3 no microphone.

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>

#include "app_identity.h"
#include "audio_devices.h"
#include "audio_recorder.h"
#include "mixer_sessions.h"
#include "rtk_audio.h"

static DWORD card()
{
    static const DWORD kind = [] {
        DWORD value = 0, size = sizeof(value);
        RegGetValueW(HKEY_CURRENT_USER, LIGHTAPO_REG_KEY, L"TestCard", RRF_RT_REG_DWORD, nullptr, &value, &size);
        return value;
    }();
    return kind;
}

static bool realtek()
{
    return card() == 0 || card() == 1;
}

// ---- audio_devices ----

static float g_volume = 0.62f;

std::wstring default_output_guid()
{
    return L"{test}";
}

bool output_volume(float* volume)
{
    *volume = g_volume;
    return true;
}

bool output_set_volume(float volume)
{
    g_volume = volume;
    return true;
}

void output_changed()
{
}

// ---- rtk_audio ----

static struct {
    float volume = 0.8f, boost = 10.0f;
    bool muted = false, ns = true, aec = false, popup_off = false, separate = false;
    RtkCaptureFormat format;
} g_fake_mic;

static std::vector<RtkJackPin> g_pins;

bool rtk_audio_init() { return true; }

RtkDriver rtk_driver()
{
    RtkDriver driver;
    if (realtek()) {
        driver.name = "Realtek(R) Audio (test)";
        driver.version = "1.0";
    }
    return driver;
}

const std::string& rtk_mic_endpoint_id()
{
    static const std::string id = card() == 3 ? "" : "test";
    return id;
}

bool rtk_mic_read_volume(float* scalar, bool* muted)
{
    *scalar = g_fake_mic.volume;
    *muted = g_fake_mic.muted;
    return true;
}

bool rtk_mic_set_volume(float scalar) { g_fake_mic.volume = scalar; return true; }
bool rtk_mic_set_muted(bool muted) { g_fake_mic.muted = muted; return true; }

bool rtk_mic_read_boost(float* db, float* min_db, float* max_db, float* step_db)
{
    *db = g_fake_mic.boost;
    *min_db = 0.0f;
    *max_db = 30.0f;
    *step_db = 10.0f;
    return realtek();
}

bool rtk_mic_set_boost(float db) { g_fake_mic.boost = db; return true; }
bool rtk_mic_read_ns(bool* on) { *on = g_fake_mic.ns; return realtek(); }
bool rtk_mic_set_ns(bool on) { g_fake_mic.ns = on; return true; }
bool rtk_mic_read_aec(bool* on) { *on = g_fake_mic.aec; return realtek(); }
bool rtk_mic_set_aec(bool on) { g_fake_mic.aec = on; return true; }
bool rtk_mic_get_format(RtkCaptureFormat* format) { *format = g_fake_mic.format; return true; }
bool rtk_mic_set_format(const RtkCaptureFormat& format) { g_fake_mic.format = format; return true; }
bool rtk_mic_reset_format() { g_fake_mic.format = RtkCaptureFormat(); return true; }

void rtk_mic_list_formats(std::vector<RtkCaptureFormat>* formats)
{
    *formats = { { 44100, 16, 2 }, { 48000, 16, 2 }, { 48000, 24, 2 }, { 96000, 24, 2 } };
}

bool rtk_popup_disabled() { return g_fake_mic.popup_off; }
bool rtk_set_popup_disabled(bool disabled) { g_fake_mic.popup_off = disabled; return true; }
bool rtk_get_recording_separate(bool* separate) { *separate = g_fake_mic.separate; return realtek(); }
bool rtk_set_recording_separate(bool separate) { g_fake_mic.separate = separate; return true; }

bool rtk_get_jack_pins(std::vector<RtkJackPin>* pins)
{
    if (g_pins.empty() && realtek()) {
        struct Pin { unsigned widget; bool front; unsigned role, color; bool plugged; };
        for (const Pin& p : { Pin{ 0x1B, true, 2, 4, true }, Pin{ 0x19, true, 1, 9, false }, Pin{ 0x14, false, 4, 4, true },
                              Pin{ 0x18, false, 1, 9, false }, Pin{ 0x1A, false, 0, 3, false } }) {
            RtkJackPin pin;
            pin.widget = p.widget;
            pin.located = card() == 0;
            pin.front = pin.located && p.front;
            pin.role = p.role;
            pin.color = pin.located ? p.color : 0;
            pin.plugged = p.plugged;
            pin.supported_mask = 0xF7;
            g_pins.push_back(pin);
        }
    }
    *pins = g_pins;
    return !pins->empty();
}

bool rtk_pin_config_present() { return card() == 0; }

bool rtk_retask_jack(unsigned widget, unsigned role)
{
    for (RtkJackPin& pin : g_pins)
        if (pin.widget == widget)
            pin.role = role;
    return true;
}

// ---- audio_recorder ----

static bool g_recording = false, g_pause = false;
static double g_seconds = 0.0;
static ULONGLONG g_since = 0;
static std::string g_file;

bool recorder_start(int, bool)
{
    g_recording = true;
    g_pause = false;
    g_seconds = 0.0;
    g_since = GetTickCount64();
    return true;
}

double recorder_elapsed_seconds()
{
    return g_seconds + (g_recording && !g_pause ? (GetTickCount64() - g_since) / 1000.0 : 0.0);
}

void recorder_stop()
{
    if (!g_recording)
        return;
    g_recording = false;
    CreateDirectoryW(recorder_save_folder_wide().c_str(), nullptr);
    g_file = recorder_save_folder() + "\\LightAPO-test.mp3";
    CloseHandle(CreateFileA(g_file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
}

void recorder_pause()
{
    g_seconds = recorder_elapsed_seconds();
    g_pause = true;
}

void recorder_resume()
{
    g_since = GetTickCount64();
    g_pause = false;
}

void recorder_set_auto_level(bool) {}
void recorder_set_manual_gains(float, float) {}
bool recorder_is_recording() { return g_recording; }
bool recorder_is_paused() { return g_recording && g_pause; }

RecorderLevels recorder_levels()
{
    RecorderLevels levels;
    if (g_recording && !g_pause) {
        levels.left = 0.5f;
        levels.right = 0.35f;
        levels.mic = 0.2f;
    }
    return levels;
}

std::string recorder_last_file() { return g_file; }
std::string recorder_last_error() { return ""; }

std::wstring recorder_save_folder_wide()
{
    wchar_t data[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"ProgramData", data, MAX_PATH);
    return std::wstring(data) + L"\\Recordings";
}

std::string recorder_save_folder()
{
    const std::wstring folder = recorder_save_folder_wide();
    char out[MAX_PATH * 3] = "";
    WideCharToMultiByte(CP_ACP, 0, folder.c_str(), -1, out, sizeof(out), nullptr, nullptr);
    return out;
}

// ---- mixer_sessions ----

static MixerTrack make_track(const wchar_t* name, float volume, float pan, float left, float right)
{
    MixerTrack t;
    t.key = t.exe = t.name = name;
    t.volume = volume;
    t.pan = pan;
    t.can_pan = true;
    t.level_l = left;
    t.level_r = right;
    return t;
}

// Card 1 has more apps than strips and card 3 has none.
MixerSessions::MixerSessions()
{
    if (card() == 3)
        return;
    tracks_ = { make_track(L"Music player", 0.8f, 0.0f, 0.4f, 0.35f), make_track(L"Browser", 1.0f, -0.3f, 0.1f, 0.05f),
                make_track(L"A game with a very long name", 0.5f, 0.0f, 0.25f, 0.3f), make_track(L"Voice chat", 0.9f, 0.2f, 0.0f, 0.0f),
                make_track(L"System sounds", 0.6f, 0.0f, 0.0f, 0.0f) };
    if (card() == 1) {
        tracks_.push_back(make_track(L"Video editor", 1.0f, 0.0f, 0.0f, 0.0f));
        tracks_.push_back(make_track(L"Notes", 1.0f, 0.0f, 0.0f, 0.0f));
        tracks_.back().can_pan = false;
    }
}

void MixerSessions::rebuild_tracks()
{
    for (MixerTrack& t : tracks_) {
        t.muted = state_.user_muted(t.key);
        t.soloed = state_.soloed(t.key);
        t.audible = !state_.should_mute(t.key);
    }
}

void MixerSessions::refresh() { rebuild_tracks(); }
void MixerSessions::update_levels() {}
void MixerSessions::set_volume(size_t i, float volume) { tracks_[i].volume = volume; }
void MixerSessions::set_pan(size_t i, float pan) { tracks_[i].pan = pan; }

void MixerSessions::toggle_mute(size_t i)
{
    state_.set_user_mute(tracks_[i].key, !tracks_[i].muted);
    rebuild_tracks();
}

void MixerSessions::click_solo(size_t i, bool additive)
{
    state_.click(tracks_[i].key, additive);
    rebuild_tracks();
}

void MixerSessions::clear_solo()
{
    state_.clear();
    rebuild_tracks();
}
