#include "loudness.h"

#include <algorithm>
#include <cmath>

static const double kPi = 3.14159265358979323846;

static double to_lufs(double energy)
{
    return energy > 0.0 ? -0.691 + 10.0 * std::log10(energy) : (double)LoudnessMeter::kSilence;
}


void LoudnessMeter::init(double rate, int channels)
{
    channels_ = std::max(channels, 0);
    states_.assign((size_t)channels_ * 2, State());
    // Front and center count once, the subwoofer nothing, and the surround channels 1.41 times.
    weights_.assign((size_t)channels_, 1.0);
    if (channels_ >= 6) {
        weights_[3] = 0.0;
        for (int c = 4; c < channels_; c++)
            weights_[c] = 1.41;
    }

    // K-weighting, calculated for the real sample rate.
    double k = std::tan(kPi * 1681.974450955533 / rate), q = 0.7071752369554196;
    const double vh = std::pow(10.0, 3.999843853973347 / 20.0), vb = std::pow(vh, 0.4996667741545416);
    double a0 = 1.0 + k / q + k * k;
    shelf_ = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
               2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
    k = std::tan(kPi * 38.13547087602444 / rate);
    q = 0.5003270373238773;
    a0 = 1.0 + k / q + k * k;
    highpass_ = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };

    part_frames_ = (unsigned)std::max(1L, std::lround(rate / 10.0));
    part_pos_ = 0;
    part_sum_ = 0.0;
    parts_.fill(0.0);
    part_index_ = part_count_ = 0;
    short_term_ = kSilence;
    reset();
}

void LoudnessMeter::reset()
{
    bin_energy_.fill(0.0);
    bin_count_.fill(0);
    integrated_ = kSilence;
}

void LoudnessMeter::add(const float* frames, unsigned count)
{
    while (count > 0) {
        const unsigned n = std::min(count, part_frames_ - part_pos_);
        for (int c = 0; c < channels_; c++) {
            if (weights_[c] == 0.0)
                continue;
            State s = states_[(size_t)c * 2], h = states_[(size_t)c * 2 + 1];
            double sum = 0.0;
            for (unsigned i = 0; i < n; i++) {
                const double x = frames ? frames[(size_t)i * channels_ + c] : 0.0;
                const double y = shelf_.b0 * x + s.x1;
                s.x1 = shelf_.b1 * x - shelf_.a1 * y + s.x2;
                s.x2 = shelf_.b2 * x - shelf_.a2 * y;
                const double z = y + h.x1;
                h.x1 = -2.0 * y - highpass_.a1 * z + h.x2;
                h.x2 = y - highpass_.a2 * z;
                sum += z * z;
            }
            auto settle = [](double& v) { if (!(std::fabs(v) > 1e-15 && std::fabs(v) < 1e6)) v = 0.0; };
            settle(s.x1); settle(s.x2); settle(h.x1); settle(h.x2);
            states_[(size_t)c * 2] = s;
            states_[(size_t)c * 2 + 1] = h;
            part_sum_ += std::isfinite(sum) ? sum * weights_[c] : 0.0;
        }
        if (frames)
            frames += (size_t)n * channels_;
        count -= n;
        part_pos_ += n;
        if (part_pos_ == part_frames_)
            end_part();
    }
}

void LoudnessMeter::end_part()
{
    parts_[part_index_] = part_sum_ / part_frames_;
    part_index_ = (part_index_ + 1) % kParts;
    part_count_ = std::min(part_count_ + 1, kParts);
    part_sum_ = 0.0;
    part_pos_ = 0;

    double sum = 0.0;
    for (double p : parts_)
        sum += p;
    short_term_ = (float)std::max((double)kSilence, to_lufs(sum / kParts));

    if (part_count_ < 4)
        return;
    // 400 ms block, a new one every 100 ms. Blocks under -70 LUFS never count.
    double block = 0.0;
    for (int i = 1; i <= 4; i++)
        block += parts_[(part_index_ - i + kParts) % kParts] / 4.0;
    const double level = to_lufs(block);
    if (level <= -70.0)
        return;
    const int bin = std::min(kBins - 1, (int)((level + 70.0) * 10.0));
    bin_energy_[bin] += block;
    bin_count_[bin]++;

    // Second gate: 10 LU under the average of what passed the first one.
    double energy = 0.0, n = 0.0;
    for (int i = 0; i < kBins; i++) {
        energy += bin_energy_[i];
        n += bin_count_[i];
    }
    const int from = std::max(0, (int)std::ceil((to_lufs(energy / n) - 10.0 + 70.0) * 10.0));
    energy = n = 0.0;
    for (int i = from; i < kBins; i++) {
        energy += bin_energy_[i];
        n += bin_count_[i];
    }
    if (n > 0.0)
        integrated_ = (float)to_lufs(energy / n);
}
