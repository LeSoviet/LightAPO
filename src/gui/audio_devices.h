#pragma once

#include <string>

// Core Audio code that works with any driver. What only Realtek offers is in rtk_audio.*.

// Id that Windows gives the default output, the one the audio engine uses to name its files.
std::wstring default_output_guid();
