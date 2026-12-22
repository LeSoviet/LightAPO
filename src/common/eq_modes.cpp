#include "eq_modes.h"

#include <algorithm>
#include <cmath>

static const double kPi = 3.14159265358979323846;
static const double kRate = 48000.0; // the curve is drawn and sampled as if at 48 kHz

const char* eq_shape_name(EqShape s)
{
    switch (s) {
    case EqShape::LowShelf: return "Low shelf";
    case EqShape::HighShelf: return "High shelf";
    case EqShape::LowCut: return "Low cut";
    case EqShape::HighCut: return "High cut";
    case EqShape::Notch: return "Notch";
    default: return "Bell";
    }
}

struct Coefficients {
    double b0, b1, b2, a0, a1, a2;
};

static double magnitude_db(const Coefficients& k, double freq)
{
    const double w = 2.0 * kPi * std::min(freq, 0.499 * kRate) / kRate;
    const double c1 = std::cos(w), c2 = std::cos(2.0 * w), s1 = std::sin(w), s2 = std::sin(2.0 * w);
    const double nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = k.b1 * s1 + k.b2 * s2;
    const double dr = k.a0 + k.a1 * c1 + k.a2 * c2, di = k.a1 * s1 + k.a2 * s2;
    return 10.0 * std::log10((nr * nr + ni * ni + 1e-20) / (dr * dr + di * di + 1e-20));
}

static Coefficients shelf(double A, double c, double beta, double side) // side: 1 low, -1 high
{
    const double p = A + 1.0, m = (A - 1.0) * side;
    return { A * (p - m * c + beta), 2.0 * A * side * (A - 1.0 - side * p * c), A * (p - m * c - beta),
             p + m * c + beta, -2.0 * side * (A - 1.0 + side * p * c), p + m * c - beta };
}

double eq_point_db(const EqPoint& p, double freq)
{
    if (!p.on)
        return 0.0;
    const double w = 2.0 * kPi * std::min(p.freq, 23000.0) / kRate;
    const double c = std::cos(w), al = std::sin(w) / (2.0 * p.q), A = std::pow(10.0, p.gain / 40.0);
    switch (p.shape) {
    case EqShape::LowShelf: return magnitude_db(shelf(A, c, 2.0 * std::sqrt(A) * al, 1.0), freq);
    case EqShape::HighShelf: return magnitude_db(shelf(A, c, 2.0 * std::sqrt(A) * al, -1.0), freq);
    case EqShape::LowCut:
        return magnitude_db({ (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al }, freq);
    case EqShape::HighCut:
        return magnitude_db({ (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al }, freq);
    case EqShape::Notch: return magnitude_db({ 1, -2 * c, 1, 1 + al, -2 * c, 1 - al }, freq);
    default:
        return magnitude_db({ 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A }, freq);
    }
}

double eq_points_db(const std::vector<EqPoint>& points, double freq)
{
    double db = 0.0;
    for (const EqPoint& p : points)
        db += eq_point_db(p, freq);
    return db;
}

double eq_bass_db(double corner_hz, double gain_db, double freq)
{
    if (std::fabs(gain_db) < 1e-9 || !(corner_hz > 0.0))
        return 0.0;
    // Keep in step with EqEngine::design_low_shelf (slope 0.9, corner frequency).
    const double s = 0.9;
    const double f = std::min(corner_hz * std::pow(10.0, std::fabs(gain_db) / 80.0 / s), 0.49 * kRate);
    const double A = std::pow(10.0, gain_db / 40.0), w = 2.0 * kPi * f / kRate;
    const double alpha = std::sin(w) / 2.0 * std::sqrt((A + 1.0 / A) * (1.0 / s - 1.0) + 2.0);
    return magnitude_db(shelf(A, std::cos(w), 2.0 * std::sqrt(A) * alpha, 1.0), freq);
}

double eq_bands_db(const std::vector<EqBand>& bands, double freq)
{
    if (bands.empty())
        return 0.0;
    if (freq <= bands.front().freq)
        return bands.front().gain;
    for (size_t i = 1; i < bands.size(); i++) {
        const EqBand &a = bands[i - 1], &b = bands[i];
        if (freq <= b.freq)
            return b.freq > a.freq
                ? a.gain + (b.gain - a.gain) * std::log(freq / a.freq) / std::log(b.freq / a.freq)
                : b.gain;
    }
    return bands.back().gain;
}

std::vector<EqPoint>& eq_points(LightEqConfig& cfg)
{
    return cfg.mode == EQ_ADVANCED ? cfg.advanced : cfg.simple;
}

const std::vector<EqPoint>& eq_points(const LightEqConfig& cfg)
{
    return cfg.mode == EQ_ADVANCED ? cfg.advanced : cfg.simple;
}

double eq_response_db(const LightEqConfig& cfg, double freq)
{
    return eq_bass_db(cfg.lowshelf_fc, cfg.lowshelf_gain_db, freq) +
           (cfg.mode == EQ_ORIGINAL ? eq_bands_db(cfg.bands, freq) : eq_points_db(eq_points(cfg), freq));
}

std::vector<EqBand> eq_played_bands(const LightEqConfig& cfg)
{
    if (cfg.mode == EQ_ORIGINAL)
        return cfg.bands;
    std::vector<EqBand> out;
    out.reserve(kEqCurvePoints);
    const std::vector<EqPoint>& points = eq_points(cfg);
    for (int i = 0; i < kEqCurvePoints; i++) {
        const double f = kEqFreqMin * std::pow(kEqFreqMax / kEqFreqMin, i / (kEqCurvePoints - 1.0));
        double db = std::max(kBandMin, std::min(kBandMax, eq_points_db(points, f)));
        db = std::round(db * 1000.0) / 1000.0; // flat stays exactly 0, so the engine can skip it
        out.push_back({ f, db == 0.0 ? 0.0 : db });
    }
    return out;
}

std::vector<EqPoint> eq_simple_defaults(int count)
{
    static const double four[] = { 250, 1200, 4200, 10000 };
    static const double six[] = { 180, 420, 1000, 2600, 5600, 11000 };
    static const double eight[] = { 160, 320, 640, 1250, 2500, 4500, 8000, 13000 };
    const double* freqs = count == 4 ? four : count == 8 ? eight : six;
    if (count != 4 && count != 8)
        count = 6;
    std::vector<EqPoint> out;
    for (int i = 0; i < count; i++) {
        const bool last = i == count - 1;
        out.push_back({ last ? EqShape::HighShelf : EqShape::Bell, freqs[i], 0.0, last ? 0.71 : 1.0, true });
    }
    return out;
}

static bool is_flat(const EqPoint& p)
{
    return std::fabs(p.gain) < 0.05;
}

int eq_simple_loss(const std::vector<EqPoint>& points, int count)
{
    int used = 0;
    for (const EqPoint& p : points)
        used += is_flat(p) ? 0 : 1;
    return std::max(0, used - count);
}

void eq_simple_resize(std::vector<EqPoint>* points, int count)
{
    std::vector<EqPoint>& v = *points;
    bool touched = false;
    for (const EqPoint& p : v)
        touched = touched || !is_flat(p);
    if (!touched) {
        v = eq_simple_defaults(count);
        return;
    }
    while ((int)v.size() > count) { // the smallest change goes first
        size_t worst = 0;
        for (size_t i = 1; i < v.size(); i++)
            if (std::fabs(v[i].gain) < std::fabs(v[worst].gain))
                worst = i;
        v.erase(v.begin() + worst);
    }
    while ((int)v.size() < count) { // a flat point in the widest gap
        std::vector<double> at = { 100.0, 16000.0 };
        for (const EqPoint& p : v)
            at.push_back(p.freq);
        std::sort(at.begin(), at.end());
        size_t best = 1;
        for (size_t i = 2; i < at.size(); i++)
            if (at[i] / at[i - 1] > at[best] / at[best - 1])
                best = i;
        v.push_back({ EqShape::Bell, std::round(std::sqrt(at[best] * at[best - 1])), 0.0, 1.0, true });
    }
    std::stable_sort(v.begin(), v.end(), [](const EqPoint& a, const EqPoint& b) { return a.freq < b.freq; });
}

void eq_clamp_points(std::vector<EqPoint>* points, size_t max)
{
    auto limit = [](double v, double lo, double hi, double fallback) {
        return std::isfinite(v) ? std::max(lo, std::min(hi, v)) : fallback;
    };
    if (points->size() > max)
        points->resize(max);
    for (EqPoint& p : *points) {
        p.freq = limit(p.freq, kEqFreqMin, kEqFreqMax, 1000.0);
        p.gain = eq_shape_has_gain(p.shape) ? limit(p.gain, kBandMin, kBandMax, 0.0) : 0.0;
        p.q = limit(p.q, kEqQMin, kEqQMax, 1.0);
    }
}
