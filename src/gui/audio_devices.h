#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "connectors.h"

// Core Audio code that works with any driver. What only Realtek offers is in rtk_audio.*.

// Id that Windows gives the default output, the one the audio engine uses to name its files.
std::wstring default_output_guid();

struct OutputInfo {
    std::string name;
    int sample_rate = 0, bits = 0, channels = 0;
};
OutputInfo default_output();

// Volume of the default output, 0 to 1. The device is looked up again after output_changed().
bool output_volume(float* volume);
bool output_set_volume(float volume);
void output_changed();

struct MicDevice {
    std::wstring id;
    std::string name; // "Microphone (USB headset)"
    bool is_default = false;
};
std::vector<MicDevice> microphones(); // the ones ready to use

enum class CardLink { Unknown, Usb, Bluetooth, Screen, Virtual };

struct SoundCard {
    std::string name;
    CardLink link = CardLink::Unknown;
    bool is_default = false;           // the sound of the PC comes out of it
    std::vector<Jack> connectors; // the ones that Windows knows
};
std::vector<SoundCard> sound_cards();

// Posts the message when a device is connected, removed or chosen in Windows.
void watch_devices(HWND hwnd, UINT message);
