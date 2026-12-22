#pragma once

#include <string>

enum RecorderSource {
    RECORDER_SOURCE_MIC = 0,
    RECORDER_SOURCE_STEREO = 1,
    RECORDER_SOURCE_BOTH = 2
};

struct RecorderVisualizer {
    float peak_l;
    float peak_r;
    float bars[64];
    int bar_count;
};

bool recorder_start(int source, bool auto_level);
void recorder_stop();
void recorder_set_auto_level(bool enabled);
void recorder_set_manual_gains(float mic_db, float stereo_db);
void recorder_pause();
void recorder_resume();
bool recorder_is_recording();
bool recorder_is_paused();
double recorder_elapsed_seconds();
void recorder_get_visualizer(RecorderVisualizer* out);
std::string recorder_last_file();
std::string recorder_save_folder();
std::wstring recorder_save_folder_wide();
const char* recorder_last_error();
