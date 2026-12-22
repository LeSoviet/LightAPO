#pragma once

#include <vector>

// The sound behind the curve. While it runs, the audio engine leaves the last seconds of sound
// (before the equalizer) in the same shared file that the recorder uses; stopping erases them.

bool spectrum_update();  // reads the last moments of sound; true when the picture changed
void spectrum_stop();
const std::vector<float>& spectrum_db(); // SpectrumLevels::kPoints values, or none without sound
