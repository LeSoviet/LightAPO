#pragma once

#include <array>
#include <vector>

// Loudness of the signal as defined by ITU-R BS.1770-4 and EBU R 128 (LUFS).
// Memory is taken in init(); add() can run on the audio thread.
class LoudnessMeter {
public:
    static constexpr float kSilence = -200.0f; // no value yet

    void init(double sample_rate, int channels);
    void reset(); // starts the average again
    void add(const float* frames, unsigned count); // interleaved; nullptr = silence

    float short_term() const { return short_term_; } // last 3 seconds
    float integrated() const { return integrated_; } // gated average since reset

private:
    struct Biquad { double b0, b1, b2, a1, a2; };
    struct State { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    static const int kParts = 30;   // 100 ms parts in the 3 second window
    static const int kBins = 800;   // -70 to +10 LUFS in steps of 0.1

    void end_part();

    Biquad shelf_ = {}, highpass_ = {};
    int channels_ = 0;
    unsigned part_frames_ = 4800, part_pos_ = 0;
    double part_sum_ = 0.0;
    std::vector<State> states_;     // two per channel
    std::vector<double> weights_;
    std::array<double, kParts> parts_ = {};
    int part_index_ = 0, part_count_ = 0;
    std::array<double, kBins> bin_energy_ = {};
    std::array<unsigned, kBins> bin_count_ = {};
    float short_term_ = kSilence, integrated_ = kSilence;
};
