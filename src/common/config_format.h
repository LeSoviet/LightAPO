#pragma once

#include <vector>
#include <string>

// Limits shared by the UI and the audio engine.
static const double kPreampMin = -30.0, kPreampMax = 30.0;
static const double kBassGainMin = -20.0, kBassGainMax = 20.0;
static const double kBassFreqMin = 20.0, kBassFreqMax = 200.0;
static const double kBandMin = -30.0, kBandMax = 30.0;
static const double kLimiterCeilingMin = -12.0, kLimiterCeilingMax = 0.0;
static const double kLimiterLookaheadMin = 1.5, kLimiterLookaheadMax = 6.0;
static const double kLimiterReleaseMin = 0.0, kLimiterReleaseMax = 1000.0;

struct EqBand {
    double freq;
    double gain;
};

// What Save writes into a preset file. Loading always applies every section
// stored in the file, regardless of this scope.
static const int kPresetScopeEq = 0;
static const int kPresetScopeMixer = 1;
static const int kPresetScopeFull = 2;

struct PresetMixerApp {
    std::string app; // lower-case executable file name or "system"
    float volume = 1.0f;
    float pan = 0.0f;
    bool muted = false;
};

struct PresetMixerState {
    bool present = false;
    bool has_master = false;
    float master_volume = 1.0f;
    std::vector<PresetMixerApp> apps;
};

struct LightEqConfig {
    bool enabled = true;
    double preamp_db;
    double lowshelf_fc;
    double lowshelf_gain_db;
    std::vector<EqBand> bands;
    bool limiter_enabled = false;
    double limiter_ceiling_db = -1.0;
    double limiter_release_ms = 0.0; // 0 = automatic
    double limiter_lookahead_ms = 3.0;
    bool limiter_present = false; // true when the file contained limiter keys
    bool auto_clip = false;       // auto-clip guard belongs to the EQ; stored in every preset
    bool clip_present = false;    // true when the file contained auto_clip
    PresetMixerState mixer;       // optional mixer section stored in preset files
};

const wchar_t* lighteq_data_dir();
const wchar_t* lighteq_profiles_dir();
const wchar_t* lighteq_history_dir();
const wchar_t* lighteq_active_profile_path();
const wchar_t* lighteq_config_path();
const wchar_t* lighteq_working_path();
const wchar_t* lighteq_meter_path();
const wchar_t* lighteq_flat_path();
std::wstring lighteq_flat_path_for_endpoint(const wchar_t* endpoint_guid);
LightEqConfig default_lighteq_config();
void clamp_lighteq_config(LightEqConfig* cfg);
bool load_lighteq_config(const wchar_t* path, LightEqConfig* out);
bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg);
bool save_preset_config(const wchar_t* path, const LightEqConfig& cfg, int scope,
                        const PresetMixerState& mixer);
