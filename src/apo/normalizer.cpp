#include "normalizer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "config_format.h"
#include "rg_filters.h"

namespace {

const double kSafetyCeilingDb = -0.1; // keeps output out of clip detection
const double kSafetyLookaheadMs = 1.5;
const double kPinkReference = 64.82;  // ReplayGain calibration (89 dB SPL)
const int kStepsPerDb = 100;
const int kMaxDb = 120;
const double kSilenceDb = 30.0;       // blocks around -60 dBFS are not counted
const int kWindowBlocks = 600;        // 30 s of 50 ms blocks
const int kNewTrackBlocks = 30;       // 1.5 s of silence
const double kPeakCeilingDb = -1.0;   // the gain never pushes peaks above this
const double kMaxRiseDbPerS = 2.0;
const double kMaxFallDbPerS = 12.0;

} // namespace

void Normalizer::init(double sample_rate, int channels, double target_db, double max_boost_db,
                      double max_cut_db, double response_ms)
{
    channels_ = std::max(1, channels);
    target_db_ = std::isfinite(target_db) ? target_db : 0.0;
    max_boost_db_ = std::isfinite(max_boost_db) ? std::max(0.0, max_boost_db) : 10.0;
    max_cut_db_ = std::isfinite(max_cut_db) ? std::max(0.0, max_cut_db) : 25.0;
    if (!(response_ms > 0.0) || !std::isfinite(response_ms))
        response_ms = 1000.0;
    response_ms = std::max(kNormalizerResponseMin, std::min(kNormalizerResponseMax, response_ms));
    if (!(sample_rate > 0.0))
        sample_rate = 48000.0;

    // The filter tables stop at 48 kHz: higher rates are averaged down for analysis only.
    decimation_ = std::max(1, (int)std::ceil(sample_rate / 48000.0 - 1e-9));
    const double analysis_rate = sample_rate / decimation_;
    rate_index_ = 0;
    for (int i = 1; i < 9; i++)
        if (std::fabs(rg::kRates[i] - analysis_rate) < std::fabs(rg::kRates[rate_index_] - analysis_rate))
            rate_index_ = i;
    block_size_ = std::max(1, (int)std::lround(analysis_rate * 0.050));

    filters_.assign((size_t)channels_, ChannelFilter());
    histogram_.assign((size_t)(kStepsPerDb * kMaxDb), 0u);
    recent_.assign((size_t)kWindowBlocks, 0);
    recent_peak_.assign((size_t)kWindowBlocks, 0.0f);
    max_rise_ = kMaxRiseDbPerS / sample_rate;
    max_fall_ = kMaxFallDbPerS / sample_rate;
    smoothing_ = 1.0 - std::exp(-1.0 / (response_ms / 1000.0 * sample_rate));
    limiter_.init(sample_rate, channels_, kSafetyCeilingDb, kSafetyLookaheadMs, 0.0);
    reset();
}

void Normalizer::reset()
{
    for (ChannelFilter& f : filters_)
        f = ChannelFilter();
    clear_history();
    silent_blocks_ = 0;
    phase_ = 0;
    block_count_ = 0;
    block_energy_ = 0.0;
    desired_db_ = 0.0;
    gain_db_ = 0.0;
    gain_lin_ = 1.0;
    limiter_.reset();
}

void Normalizer::clear_history()
{
    std::fill(histogram_.begin(), histogram_.end(), 0u);
    blocks_ = 0;
    recent_pos_ = 0;
    clear_peaks();
}

void Normalizer::clear_peaks()
{
    std::fill(recent_peak_.begin(), recent_peak_.end(), 0.0f);
    block_peak_ = 0.0f;
    window_peak_ = 0.0f;
    cap_db_ = 120.0;
}

void Normalizer::update_cap()
{
    const double peak = std::max(window_peak_, block_peak_);
    cap_db_ = peak > 1e-6 ? kPeakCeilingDb - 20.0 * std::log10(peak) : 120.0;
}

void Normalizer::carry_over(const Normalizer& previous)
{
    if (previous.filters_.size() != filters_.size() || previous.rate_index_ != rate_index_ ||
        previous.decimation_ != decimation_ || previous.block_size_ != block_size_)
        return;
    // Same sizes, so these copies reuse the existing buffers.
    filters_ = previous.filters_;
    histogram_ = previous.histogram_;
    recent_ = previous.recent_;
    recent_pos_ = previous.recent_pos_;
    blocks_ = previous.blocks_;
    silent_blocks_ = previous.silent_blocks_;
    phase_ = previous.phase_;
    block_count_ = previous.block_count_;
    block_energy_ = previous.block_energy_;
    desired_db_ = std::max(-max_cut_db_, std::min(max_boost_db_, previous.desired_db_));
    gain_db_ = previous.gain_db_;
    gain_lin_ = previous.gain_lin_;
    // Peaks depend on the EQ and preamp that just changed: measure them again.
    clear_peaks();
}

void Normalizer::finish_block()
{
    const double mean = block_energy_ / ((double)block_size_ * channels_);
    const double level = 10.0 * std::log10(mean + 1e-37);
    block_energy_ = 0.0;
    block_count_ = 0;
    const float peak = block_peak_;
    block_peak_ = 0.0f;
    if (level < kSilenceDb) {
        if (silent_blocks_ < kNewTrackBlocks && ++silent_blocks_ == kNewTrackBlocks)
            clear_history();
        update_cap();
        return;
    }
    silent_blocks_ = 0;

    const int last = (int)histogram_.size() - 1;
    const int bin = std::min(last, (int)(level * kStepsPerDb));
    if (blocks_ == (unsigned)kWindowBlocks)
        histogram_[(size_t)recent_[(size_t)recent_pos_]]--; // drop the oldest block
    else
        blocks_++;
    recent_[(size_t)recent_pos_] = bin;
    recent_peak_[(size_t)recent_pos_] = peak;
    window_peak_ = *std::max_element(recent_peak_.begin(), recent_peak_.end());
    update_cap();
    recent_pos_ = (recent_pos_ + 1) % kWindowBlocks;
    histogram_[(size_t)bin]++;

    // 95th percentile: walk down from the loudest bin.
    long upper = (long)std::ceil(blocks_ * (1.0 - 0.95f));
    int i = last;
    for (; i > 0; i--) {
        upper -= (long)histogram_[(size_t)i];
        if (upper <= 0)
            break;
    }
    const double replay_gain = kPinkReference - (double)i / kStepsPerDb;
    desired_db_ = std::max(-max_cut_db_, std::min(max_boost_db_, replay_gain + target_db_));
}

void Normalizer::process_frame(float* frame)
{
    if (channels_ <= 0 || !frame || (int)filters_.size() != channels_)
        return;

    for (int c = 0; c < channels_; c++) {
        if (!std::isfinite(frame[c]))
            frame[c] = 0.0f;
        filters_[(size_t)c].sum += (double)frame[c];
        const float level = std::fabs(frame[c]);
        if (level > block_peak_) {
            block_peak_ = level;
            if (level > window_peak_)
                update_cap(); // a new loudest peak counts at once
        }
    }

    if (++phase_ == decimation_) {
        phase_ = 0;
        const double* yule = rg::kYule[rate_index_];
        const double* butter = rg::kButter[rate_index_];
        for (ChannelFilter& f : filters_) {
            for (int k = 10; k > 0; k--) {
                f.x[k] = f.x[k - 1];
                f.y[k] = f.y[k - 1];
            }
            f.x[0] = f.sum / decimation_ * 32768.0; // the tables expect 16-bit scale
            f.sum = 0.0;
            double y = 1e-10 + yule[0] * f.x[0];    // offset avoids denormals
            for (int k = 1; k <= 10; k++)
                y += yule[2 * k] * f.x[k] - yule[2 * k - 1] * f.y[k];
            f.y[0] = y;

            f.h[2] = f.h[1];
            f.h[1] = f.h[0];
            f.h[0] = butter[0] * f.y[0] + butter[2] * f.y[1] + butter[4] * f.y[2]
                     - butter[1] * f.h[1] - butter[3] * f.h[2];
            block_energy_ += f.h[0] * f.h[0];
        }
        if (++block_count_ == block_size_)
            finish_block();
    }

    const double goal = std::max(-max_cut_db_, std::min(desired_db_, cap_db_));
    const double step = (goal - gain_db_) * smoothing_;
    gain_db_ += std::max(-max_fall_, std::min(max_rise_, step));
    gain_lin_ = std::pow(10.0, gain_db_ / 20.0);
    for (int c = 0; c < channels_; c++)
        frame[c] = (float)((double)frame[c] * gain_lin_);
    limiter_.process_frame(frame);
}
