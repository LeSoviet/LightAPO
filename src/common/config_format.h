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

enum EqMode { EQ_ORIGINAL, EQ_SIMPLE, EQ_ADVANCED };

enum class EqShape { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch };

// One point of the Simple and Advanced modes.
struct EqPoint {
    EqShape shape = EqShape::Bell;
    double freq = 1000.0;
    double gain = 0.0;
    double q = 1.0;
    bool on = true;
};

// Each mode keeps its own bands. The low shelf (Bass), the preamp and the limiter are common.
struct LightEqConfig {
    bool enabled = true;
    double preamp_db;
    double lowshelf_fc;
    double lowshelf_gain_db;
    int mode = EQ_ORIGINAL;
    std::vector<EqBand> bands;      // Original
    std::vector<EqPoint> simple;    // empty: not used yet
    std::vector<EqPoint> advanced;
    std::vector<EqBand> curve;      // graphic_eq as read from the file, when it is not "bands"
    bool limiter_enabled = false;
    double limiter_ceiling_db = -1.0;
    double limiter_release_ms = 0.0; // 0 = automatic
    double limiter_lookahead_ms = 3.0;
};

const wchar_t* lighteq_data_dir();
const wchar_t* lighteq_profiles_dir();
const wchar_t* lighteq_history_dir();
const wchar_t* lighteq_active_profile_path();
const wchar_t* lighteq_config_path();
const wchar_t* lighteq_meter_path();
const wchar_t* lighteq_flat_path();
std::wstring lighteq_flat_path_for_endpoint(const wchar_t* endpoint_guid);
std::wstring lighteq_meter_path_for_endpoint(const wchar_t* endpoint_guid);
LightEqConfig default_lighteq_config();
void clamp_lighteq_config(LightEqConfig* cfg);
// "graphic_eq" is always what the engine plays, so any version of LightAPO can play any preset.
bool load_lighteq_config(const wchar_t* path, LightEqConfig* out);
bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg);
// Everything but the switch, with the precision of the file.
bool same_lighteq_settings(LightEqConfig a, LightEqConfig b);
