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
static const double kNormalizerTargetMin = -12.0, kNormalizerTargetMax = 12.0;
static const double kNormalizerBoostMin = 0.0, kNormalizerBoostMax = 24.0;
static const double kNormalizerCutMin = 0.0, kNormalizerCutMax = 36.0;
static const double kNormalizerResponseMin = 250.0, kNormalizerResponseMax = 4000.0;

struct EqBand {
    double freq;
    double gain;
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
    bool normalizer_enabled = false;
    double normalizer_target_db = 0.0; // loudness offset in dB; 0 dB = -18 LUFS ReplayGain reference
    double normalizer_max_boost_db = 10.0;
    double normalizer_max_cut_db = 25.0; // positive attenuation magnitude
    double normalizer_response_ms = 1000.0;
};

const wchar_t* lighteq_data_dir();
const wchar_t* lighteq_profiles_dir();
const wchar_t* lighteq_history_dir();
const wchar_t* lighteq_active_profile_path();
const wchar_t* lighteq_config_path();
const wchar_t* lighteq_meter_path();
const wchar_t* lighteq_flat_path();
std::wstring lighteq_flat_path_for_endpoint(const wchar_t* endpoint_guid);
LightEqConfig default_lighteq_config();
void clamp_lighteq_config(LightEqConfig* cfg);
bool load_lighteq_config(const wchar_t* path, LightEqConfig* out);
bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg);
