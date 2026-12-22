#include "limiter.h"

#include <algorithm>
#include <cmath>

namespace {

const double kHoldSeconds = 0.010;       // keeps the gain still across low-frequency cycles
const double kAutoReleaseMs = 50.0;      // fast stage of the automatic release
const double kSlowAttackSeconds = 0.400; // slow stage: ignores single hits, follows sustained loudness
const double kSlowReleaseSeconds = 0.200;

double one_pole(double seconds, double sample_rate)
{
    return 1.0 - std::exp(-1.0 / (seconds * sample_rate));
}

} // namespace

void SoftLimiter::Box::init(int length)
{
    data.assign((size_t)std::max(1, length), 1.0);
    reset();
}

void SoftLimiter::Box::reset()
{
    pos = 0;
    std::fill(data.begin(), data.end(), 1.0);
    sum = (double)data.size();
}

double SoftLimiter::Box::push(double x)
{
    sum += x - data[pos];
    data[pos] = x;
    if (++pos == (int)data.size()) {
        pos = 0;
        // Recompute once per cycle so rounding errors do not build up.
        sum = 0.0;
        for (double v : data)
            sum += v;
    }
    return sum / (double)data.size();
}

void SoftLimiter::init(double sample_rate, int channels, double ceiling_db, double lookahead_ms,
                       double release_ms)
{
    channels_ = std::max(1, channels);
    length_ = std::max(8, (int)std::lround(lookahead_ms * sample_rate / 1000.0));
    window_ = length_ + 1 + (int)(kHoldSeconds * sample_rate);
    ceiling_ = std::pow(10.0, ceiling_db / 20.0);
    automatic_ = release_ms <= 0.0;
    release_ = one_pole((automatic_ ? kAutoReleaseMs : release_ms) / 1000.0, sample_rate);
    slow_attack_ = one_pole(kSlowAttackSeconds, sample_rate);
    slow_release_ = one_pole(kSlowReleaseSeconds, sample_rate);
    delay_.assign((size_t)length_ * channels_, 0.0f);
    min_time_.assign((size_t)window_ + 1, 0);
    min_gain_.assign(min_time_.size(), 1.0);
    // The three averages together span exactly the lookahead.
    box_[0].init(length_ / 2);
    box_[1].init(length_ / 3);
    box_[2].init(length_ - length_ / 2 - length_ / 3 + 2);
    reset();
}

void SoftLimiter::reset()
{
    std::fill(delay_.begin(), delay_.end(), 0.0f);
    delay_pos_ = 0;
    min_head_ = min_count_ = 0;
    time_ = 0;
    fast_ = slow_ = gain_ = 1.0;
    for (Box& b : box_)
        b.reset();
}

double SoftLimiter::next_gain(double peak)
{
    const double needed = peak > ceiling_ ? ceiling_ / peak : 1.0;
    const int capacity = (int)min_time_.size();
    while (min_count_ > 0 &&
           min_gain_[(min_head_ + min_count_ - 1) % capacity] >= needed)
        min_count_--;
    const int slot = (min_head_ + min_count_) % capacity;
    min_time_[slot] = time_;
    min_gain_[slot] = needed;
    min_count_++;
    while (min_time_[min_head_] <= time_ - window_) {
        min_head_ = (min_head_ + 1) % capacity;
        min_count_--;
    }
    time_++;
    const double held = min_gain_[min_head_];

    fast_ = std::min(held, fast_ + (1.0 - fast_) * release_);
    slow_ += (held - slow_) * (held < slow_ ? slow_attack_ : slow_release_);
    if (held >= 1.0) {
        if (fast_ > 0.99999) fast_ = 1.0;
        if (slow_ > 0.99999) slow_ = 1.0;
    }
    // Automatic: short peaks recover fast, sustained loudness recovers slowly.
    const double target = automatic_ ? std::min(fast_, slow_) : fast_;
    return box_[2].push(box_[1].push(box_[0].push(target)));
}

void SoftLimiter::process_frame(float* frame)
{
    double peak = 0.0;
    for (int c = 0; c < channels_; c++) {
        if (!std::isfinite(frame[c]))
            frame[c] = 0.0f;
        peak = std::max(peak, (double)std::fabs(frame[c]));
    }
    gain_ = next_gain(peak);
    float* delayed = &delay_[(size_t)delay_pos_ * channels_];
    for (int c = 0; c < channels_; c++) {
        const float y = (float)(delayed[c] * gain_);
        delayed[c] = frame[c];
        frame[c] = y;
    }
    if (++delay_pos_ == length_)
        delay_pos_ = 0;
}
