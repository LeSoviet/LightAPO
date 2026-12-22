#pragma once

#include <string>
#include <vector>

#include "connectors.h"

// What only the Realtek driver offers. The code for any driver is in audio_devices.* and microphone.*.

void rtk_audio_init();

struct RtkDriver {
    std::string name;     // empty without a Realtek driver
    std::string version;
};
RtkDriver rtk_driver();

// mic: Windows id of the microphone. False when its driver does not have the effect.
bool rtk_mic_read_ns(const std::wstring& mic, bool* on);
bool rtk_mic_set_ns(const std::wstring& mic, bool on);
bool rtk_mic_read_aec(const std::wstring& mic, bool* on);
bool rtk_mic_set_aec(const std::wstring& mic, bool on);

bool rtk_popup_disabled();
bool rtk_set_popup_disabled(bool disabled);
bool rtk_get_recording_separate(bool* separate);
bool rtk_set_recording_separate(bool separate);
bool rtk_get_jack_pins(std::vector<Jack>* pins);
bool rtk_pin_config_present();
bool rtk_retask_jack(unsigned widget, unsigned role);
