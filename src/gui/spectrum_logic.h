#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

// Turns the last moments of sound into the levels drawn behind the curve.
// No Windows calls, so it can be tested.
class SpectrumLevels {
public:
    static const int kPoints = 229;       // from 20 Hz to 20 kHz, equal steps are equal ratios
    static constexpr float kFloor = -100.0f;

    static double freq(double point) { return 20.0 * std::pow(1000.0, point / (kPoints - 1.0)); }
    // Sound needed for one picture: about 85 ms, enough to tell the bass notes apart.
    static int frames(double rate) { return rate > 96000.0 ? 16384 : rate > 50000.0 ? 8192 : 4096; }

    const std::vector<float>& db() const { return db_; } // 0 dB = a full scale sine
    bool empty() const { return empty_; }

    // stereo: frames(rate) pairs of samples, the oldest first. seconds: since the last call.
    void update(const float* stereo, double rate, double seconds)
    {
        const int n = frames(rate);
        prepare(n);
        // Both channels go in one transform and are separated afterwards.
        for (int i = 0; i < n; i++)
            work_[reversed_[i]] = { stereo[i * 2] * window_[i], stereo[i * 2 + 1] * window_[i] };
        for (int size = 2; size <= n; size *= 2)
            for (int i = 0; i < n; i += size)
                for (int k = 0; k < size / 2; k++) {
                    const std::complex<float> a = work_[i + k], b = work_[i + k + size / 2], w = turn_[k * (n / size)];
                    const std::complex<float> t(b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real());
                    work_[i + k] = a + t;
                    work_[i + k + size / 2] = a - t;
                }
        const float scale = 4.0f / n; // the window halves a sine and the transform splits it in two
        const auto power = [&](int bin) {
            bin = std::max(1, std::min(n / 2 - 1, bin));
            return (std::norm(work_[bin]) + std::norm(work_[n - bin])) * 0.25f * scale * scale;
        };
        std::vector<float> now(kPoints, kFloor);
        for (int p = 0; p < kPoints; p++) {
            const double from = freq(p - 0.5) * n / rate, to = freq(p + 0.5) * n / rate;
            if (from >= n / 2 - 1)
                break;
            float most = 0.0f;
            if (to - from < 1.0) { // between two steps of the transform
                const double at = freq(p) * n / rate;
                const int bin = (int)at;
                const float part = (float)(at - bin);
                most = power(bin) * (1.0f - part) + power(bin + 1) * part;
            } else {
                for (int bin = (int)std::ceil(from); bin <= (int)to; bin++)
                    most = std::max(most, power(bin));
            }
            now[p] = most > 1e-10f ? 10.0f * std::log10(most) : kFloor;
        }
        blend(now, seconds);
    }

    void fall(double seconds) { blend(std::vector<float>(kPoints, kFloor), seconds); }

private:
    // Rises at once and falls slowly, like a meter.
    void blend(const std::vector<float>& now, double seconds)
    {
        const float down = (float)(60.0 * std::max(0.0, std::min(1.0, seconds)));
        db_.resize(kPoints, kFloor);
        empty_ = true;
        for (int p = 0; p < kPoints; p++) {
            db_[p] = std::max(now[p], std::max(kFloor, db_[p] - down));
            empty_ = empty_ && db_[p] <= kFloor;
        }
    }

    void prepare(int n)
    {
        if ((int)window_.size() == n)
            return;
        const double pi = 3.14159265358979323846;
        window_.resize(n);
        reversed_.assign(n, 0);
        turn_.resize(n / 2);
        work_.resize(n);
        for (int i = 0; i < n; i++) {
            window_[i] = (float)(0.5 - 0.5 * std::cos(2.0 * pi * i / n));
            reversed_[i] = i ? (reversed_[i / 2] / 2 + (i % 2 ? n / 2 : 0)) : 0;
        }
        for (int i = 0; i < n / 2; i++)
            turn_[i] = { (float)std::cos(2.0 * pi * i / n), (float)-std::sin(2.0 * pi * i / n) };
    }

    std::vector<float> db_, window_;
    std::vector<int> reversed_;
    std::vector<std::complex<float>> turn_, work_;
    bool empty_ = true;
};
