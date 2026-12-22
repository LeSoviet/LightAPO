#pragma once

#include <vector>
#include <string>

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
};

const wchar_t* lighteq_data_dir();
const wchar_t* lighteq_profiles_dir();
const wchar_t* lighteq_history_dir();
const wchar_t* lighteq_active_profile_path();
const wchar_t* lighteq_config_path();
const wchar_t* lighteq_meter_path();
const wchar_t* lighteq_flat_path();
LightEqConfig default_lighteq_config();
bool load_lighteq_config(const wchar_t* path, LightEqConfig* out);
bool save_lighteq_config(const wchar_t* path, const LightEqConfig& cfg);
