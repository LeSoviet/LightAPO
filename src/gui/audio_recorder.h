#pragma once

#include <string>

enum RecorderSource {
    RECORDER_SOURCE_MIC = 0,
    RECORDER_SOURCE_STEREO = 1,
    RECORDER_SOURCE_BOTH = 2
};

struct RecorderLevels {
    float left = 0.0f;  // of the recording
    float right = 0.0f;
    float mic = 0.0f;   // of the microphone after its gain
};

// mic_id: Windows id of the microphone, empty for the default one.
bool recorder_start(int source, bool auto_level, const std::wstring& mic_id);
void recorder_stop();
void recorder_set_auto_level(bool enabled);
void recorder_set_manual_gains(float mic_db, float stereo_db);
void recorder_pause();
void recorder_resume();
bool recorder_is_recording();
bool recorder_is_paused();
double recorder_elapsed_seconds();
RecorderLevels recorder_levels();
std::string recorder_last_file();
std::string recorder_save_folder();
std::wstring recorder_save_folder_wide();
std::string recorder_last_error();
