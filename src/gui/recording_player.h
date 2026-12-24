#pragma once

#include <string>

// Decodes and plays saved recordings (MP3/MP4) through Media Foundation and
// waveOut so audio-only files never create a video window.
bool recording_player_start(const std::wstring& path);
void recording_player_stop();
bool recording_player_is_playing();
