#pragma once

#include <vector>

#include "limiter.h"

// ReplayGain 1.0 normalizer, analysed on the fly.
//
// Every 50 ms block of equal-loudness filtered audio goes into a histogram that
// covers the last 30 s. The loudness is the level that only the loudest 5% of
// those blocks exceed. An APO gets no track changes, so 1.5 s of silence also
// starts a new measurement (the current gain is kept until there is new audio).
//
// The loudness filter barely hears deep bass, so the gain is also capped by the
// highest sample of the window: it never pushes peaks above -1 dBFS (unless that
// needs more than max_cut_db). Gain rises at most 2 dB/s and falls at most
// 12 dB/s; the safety limiter covers the peaks while the gain is still falling. The gain starts at 0 dB, moves towards
// (ReplayGain + target_db) with the response time, and is clamped between
// -max_cut_db and +max_boost_db.
class Normalizer {
public:
    void init(double sample_rate, int channels, double target_db, double max_boost_db,
              double max_cut_db, double response_ms);
    void reset();

    // Takes over the state of the normalizer being replaced, so a config change
    // does not restart from 0 dB. Does not allocate.
    void carry_over(const Normalizer& previous);

    // Processes one interleaved frame in place, without allocating.
    void process_frame(float* frame);

    // Current linear gain and its dB value.
    double gain() const { return gain_lin_; }
    double gain_db() const { return gain_db_; }
    // Latency added by the internal safety limiter.
    int latency_samples() const { return limiter_.latency_samples(); }

private:
    struct ChannelFilter {
        double sum = 0.0;                     // samples being decimated
        double x[11] = {}, y[11] = {};        // equal-loudness filter history
        double h[3] = {};                     // high pass output history
    };

    void finish_block();
    void clear_history();
    void clear_peaks();
    void update_cap();

    int channels_ = 0;
    std::vector<ChannelFilter> filters_;
    std::vector<unsigned> histogram_;
    std::vector<int> recent_;                 // histogram bin of each block in the window
    std::vector<float> recent_peak_;          // highest sample of each block
    int recent_pos_ = 0;
    float block_peak_ = 0.0f;
    float window_peak_ = 0.0f;
    double cap_db_ = 120.0;                   // highest gain the peaks allow
    double max_rise_ = 0.0;                   // dB per sample
    double max_fall_ = 0.0;
    int silent_blocks_ = 0;
    SoftLimiter limiter_;
    int rate_index_ = 0;
    int decimation_ = 1;
    int phase_ = 0;
    int block_size_ = 2400;
    int block_count_ = 0;
    double block_energy_ = 0.0;
    unsigned blocks_ = 0;
    double target_db_ = 0.0;
    double max_boost_db_ = 10.0;
    double max_cut_db_ = 25.0;
    double smoothing_ = 0.0;
    double desired_db_ = 0.0;
    double gain_db_ = 0.0;
    double gain_lin_ = 1.0;
};
