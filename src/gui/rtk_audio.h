#pragma once

#include <string>
#include <vector>

struct RtkJackPin {
    unsigned widget = 0;
    bool located = true;  // the driver says if it is at the front or at the back
    bool front = false;
    unsigned role = 0;
    unsigned color = 0;
    bool plugged = false;
    unsigned supported_mask = 0;
};

struct RtkCaptureFormat {
    int sample_rate = 48000;
    int bits = 16;
    int channels = 2;
};

bool rtk_audio_init();

struct RtkDriver {
    std::string name;     // empty without a Realtek driver
    std::string version;
};
RtkDriver rtk_driver();
const std::string& rtk_mic_endpoint_id();

bool rtk_mic_read_volume(float* scalar, bool* muted);
bool rtk_mic_set_volume(float scalar);
bool rtk_mic_set_muted(bool muted);
bool rtk_mic_read_boost(float* db, float* min_db, float* max_db, float* step_db);
bool rtk_mic_set_boost(float db);
bool rtk_mic_read_ns(bool* on);
bool rtk_mic_set_ns(bool on);
bool rtk_mic_read_aec(bool* on);
bool rtk_mic_set_aec(bool on);
bool rtk_mic_get_format(RtkCaptureFormat* format);
bool rtk_mic_set_format(const RtkCaptureFormat& format);
bool rtk_mic_reset_format();
void rtk_mic_list_formats(std::vector<RtkCaptureFormat>* formats);

bool rtk_popup_disabled();
bool rtk_set_popup_disabled(bool disabled);
bool rtk_get_recording_separate(bool* separate);
bool rtk_set_recording_separate(bool separate);
bool rtk_get_jack_pins(std::vector<RtkJackPin>* pins);
bool rtk_pin_config_present();
bool rtk_retask_jack(unsigned widget, unsigned role);
