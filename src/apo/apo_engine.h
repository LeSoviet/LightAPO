#pragma once

#include "config_format.h"
#include "limiter.h"
#include "normalizer.h"

#include <vector>

class EqEngine {
public:
    EqEngine();
    ~EqEngine();

    bool init(const LightEqConfig& cfg, double sampleRate, int channels);
    void process(float* out, const float* in, unsigned frames);
    void reset();
    void adopt_state(const EqEngine& previous) {
        if (normalizer_enabled_ && previous.normalizer_enabled_)
            normalizer_.carry_over(previous.normalizer_);
    }

    // Internal link used by the APO to retire engines off the real-time thread.
    EqEngine* retire_next = nullptr;

    int channel_count() const { return channels_; }
    int latency_samples() const {
        return ((has_graphic_ || delay_only_ || bypass_) ? block_size_ - 1 : 0) +
               (normalizer_enabled_ ? normalizer_.latency_samples() : 0) +
               (limiter_enabled_ ? limiter_.latency_samples() : 0);
    }
    // Current gain reduction in dB (0 when the limiter is off or not reducing).
    float current_limiter_gr_db() const;
    // Current normalizer gain in dB (0 when the normalizer is off).
    float current_normalizer_gain_db() const;

private:
    struct Complex {
        double re, im;
    };

    struct ComplexF {
        float re, im;
    };

    struct Biquad {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0;
        double y1 = 0.0, y2 = 0.0;

        double process(double x)
        {
            double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            return y;
        }

        void reset()
        {
            x1 = x2 = y1 = y2 = 0.0;
        }
    };

    struct ChannelState {
        Biquad ls;
        std::vector<double> in_block;
        int in_count = 0;
        std::vector<ComplexF> xhist;
        int hist_write = 0;
        std::vector<double> tail;
        std::vector<double> out_ring;
        int out_head = 0;
        int out_count = 0;
        int out_cap = 0;
        std::vector<float> bypass_delay;
        int bypass_pos = 0;
    };

    static void fft(std::vector<Complex>& a, bool inverse);
    static void fft_f(std::vector<ComplexF>& a, bool inverse);
    static void design_low_shelf(double gain_db, double fc, double sampleRate, Biquad* bq);
    static double gain_at(const std::vector<EqBand>& bands, double freq);
    static void generate_minphase_fir(const std::vector<EqBand>& bands, double sampleRate,
                                      std::vector<double>* fir);
    void process_block(ChannelState& ch);
    void apply_output(float* out_frame);

    double sample_rate_ = 48000.0;
    int channels_ = 0;
    double preamp_gain_ = 1.0;
    bool bypass_ = false;
    bool has_ls_ = false;
    bool has_graphic_ = false;
    bool delay_only_ = false;
    Biquad ls_proto_;
    std::vector<double> fir_;
    std::vector<ComplexF> h_spec_;
    int partitions_ = 0;
    int block_size_ = 0;
    int fft_size_ = 0;
    std::vector<ComplexF> scratch_x_;
    std::vector<ComplexF> scratch_y_;
    std::vector<ChannelState> ch_;

    bool normalizer_enabled_ = false;
    Normalizer normalizer_;
    bool limiter_enabled_ = false;
    SoftLimiter limiter_;
    std::vector<float> frame_buf_;
};
