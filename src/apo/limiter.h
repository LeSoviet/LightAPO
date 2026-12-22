#pragma once

#include <vector>

// Lookahead peak limiter.
//
// The structure follows Geraint Luff, "Designing a straightforward limiter" (2022):
// a moving minimum of the allowed gain, a release stage and cascaded box filters,
// with the audio delayed by the same length. The smoothed gain is never above the
// gain each sample needs, so the output stays under the ceiling without clipping.
// All channels share one gain, which keeps the stereo image in place.
class SoftLimiter {
public:
    // Allocates every buffer. A release of 0 is automatic.
    void init(double sample_rate, int channels, double ceiling_db, double lookahead_ms,
              double release_ms);
    void reset();

    // Processes one interleaved frame in place, without allocating.
    void process_frame(float* frame);

    int latency_samples() const { return length_; }
    double gain() const { return gain_; }

private:
    struct Box {
        std::vector<double> data;
        int pos = 0;
        double sum = 0.0;

        void init(int length);
        void reset();
        double push(double x);
    };

    double next_gain(double peak);

    int channels_ = 0;
    int length_ = 0;
    int window_ = 0;
    double ceiling_ = 1.0;
    double release_ = 0.0;
    bool automatic_ = true;

    std::vector<float> delay_;
    int delay_pos_ = 0;

    // Moving minimum: ring of candidates with increasing gain.
    std::vector<long long> min_time_;
    std::vector<double> min_gain_;
    int min_head_ = 0;
    int min_count_ = 0;
    long long time_ = 0;

    double fast_ = 1.0;
    double slow_ = 1.0;
    double slow_attack_ = 0.0;
    double slow_release_ = 0.0;
    Box box_[3];
    double gain_ = 1.0;
};
