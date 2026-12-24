#pragma once
#include <string>
#include <vector>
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
struct RecorderAppInfo {
    std::string exe;  // full executable path (UTF-8)
    std::string name; // display name
};
// Applications with an audio session on the default output (for the source menu).
bool recorder_list_apps(std::vector<RecorderAppInfo>* out);
// Optional application target (process loopback). When set it replaces the
// stereo mix; if the base source includes the microphone, the result is app + mic.
// Pass empty strings to clear the target.
void recorder_set_app_target(const std::string& exe, const std::string& name);
std::string recorder_app_exe();
std::string recorder_app_name();
bool recorder_start(int source, bool auto_level, bool stereo_eq = false, bool mp4 = false);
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
std::string recorder_last_error();
