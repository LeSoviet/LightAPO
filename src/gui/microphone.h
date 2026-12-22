#pragma once

#include <string>
#include <vector>

// The microphone through Core Audio: it works with any driver, and a device can say that it does
// not offer something. What only Realtek offers is in rtk_audio.*.

struct MicFormat {
    int sample_rate = 48000;
    int bits = 16;
    int channels = 2;
    int container = 16; // bits that each sample takes
};

// The microphone that the functions below read and change.
void mic_select(const std::wstring& id);
const std::wstring& mic_selected();

bool mic_read_volume(float* scalar, bool* muted);
bool mic_set_volume(float scalar);
bool mic_set_muted(bool muted);
bool mic_read_boost(float* db, float* min_db, float* max_db, float* step_db);
bool mic_set_boost(float db);
bool mic_read_agc(bool* on);
bool mic_set_agc(bool on);
bool mic_get_format(MicFormat* format);
bool mic_set_format(const MicFormat& format);
bool mic_reset_format();
std::vector<MicFormat> mic_formats();

// Level of the microphone, 0 to 1. Windows only measures it while an app listens, so this opens
// the microphone without reading or keeping what it hears.
void mic_level_start();
void mic_level_stop();
float mic_level();
