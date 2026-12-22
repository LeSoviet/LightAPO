#pragma once

#include "config_format.h"

// Simple and Advanced: a few points turned into the curve that the audio engine plays.
// No Windows calls here.

static const int kEqAdvancedMax = 24;
static const double kEqFreqMin = 20.0, kEqFreqMax = 20000.0;
static const double kEqQMin = 0.1, kEqQMax = 18.0;
static const int kEqCurvePoints = 512;

inline bool eq_shape_has_gain(EqShape s)
{
    return s == EqShape::Bell || s == EqShape::LowShelf || s == EqShape::HighShelf;
}

const char* eq_shape_name(EqShape s);
double eq_point_db(const EqPoint& p, double freq);              // one band at one frequency
double eq_points_db(const std::vector<EqPoint>& points, double freq);
double eq_bass_db(double corner_hz, double gain_db, double freq); // same filter as the engine
double eq_bands_db(const std::vector<EqBand>& bands, double freq);

// Total response of the current mode, without the preamp.
double eq_response_db(const LightEqConfig& cfg, double freq);
const std::vector<EqPoint>& eq_points(const LightEqConfig& cfg);
std::vector<EqPoint>& eq_points(LightEqConfig& cfg);

// What the engine plays: the 31 bands in Original, 512 calculated points in the other modes.
std::vector<EqBand> eq_played_bands(const LightEqConfig& cfg);

std::vector<EqPoint> eq_simple_defaults(int count);             // 4, 6 or 8 points at 0 dB
int eq_simple_loss(const std::vector<EqPoint>& points, int count); // bands with changes that would go
void eq_simple_resize(std::vector<EqPoint>* points, int count);
void eq_clamp_points(std::vector<EqPoint>* points, size_t max);
