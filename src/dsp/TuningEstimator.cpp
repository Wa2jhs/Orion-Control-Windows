// SPDX-License-Identifier: GPL-3.0-or-later
// See TuningEstimator.h — AetherSDR #1494 (GPL-3), console FFT.
#include "dsp/TuningEstimator.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ttc {
namespace {
constexpr int kMainLobeBins = 3;   // noise reference skips bins this near the peak
constexpr int kMinNoiseBins = 3;

double medianOf(std::vector<double>& v) {
    const auto mid = v.begin() + std::ptrdiff_t(v.size() / 2);
    std::nth_element(v.begin(), mid, v.end());
    if (v.size() % 2 != 0) return *mid;
    return 0.5 * (*mid + *std::max_element(v.begin(), mid));
}
} // namespace

TuningEstimator::TuningEstimator(int fftSize, double sampleRate)
    : n_(std::max(fftSize, 16)), rate_(sampleRate > 0 ? sampleRate : 48000.0),
      fft_(n_), win_(size_t(n_)), buf_(size_t(n_)), db_(size_t(n_ / 2 + 1), 0.0) {
    for (int i = 0; i < n_; ++i)
        win_[size_t(i)] = float(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / n_));
}

TuningEstimator::Frame TuningEstimator::analyze(std::span<const float> mono,
                                                Window search, Window noise,
                                                int competingSkipBins) {
    Frame f;
    const int n = n_;
    if (int(mono.size()) < n) return f;
    const double bin = binHz();
    const int lastBin = n / 2 - 1;
    const int kLo = std::max(1, int(std::ceil(search.lowHz / bin)));
    const int kHi = std::min(lastBin, int(std::floor(search.highHz / bin)));
    if (kHi - kLo < 2) return f;

    const auto newest = mono.subspan(mono.size() - size_t(n));
    for (int i = 0; i < n; ++i)
        buf_[size_t(i)] = {newest[size_t(i)] * win_[size_t(i)], 0.0f};
    fft_.forward(buf_);

    // A full-scale sine centred on a bin reads 0 dB (|X| = A*sum(w)/2, sum(Hann) = n/2).
    const double scale = 4.0 / n;
    for (int k = kLo - 1; k <= kHi + 1; ++k)
        db_[size_t(k)] = 20.0 * std::log10(std::max(std::abs(buf_[size_t(k)]) * scale, 1e-12));
    const auto dbAt = [this](int k) { return db_[size_t(k)]; };

    // Strongest LOCAL MAXIMUM in the window (the strongest bin can be the
    // skirt of a tone outside it, which would read as the window's edge).
    int kPeak = -1;
    for (int k = kLo; k <= kHi; ++k)
        if (dbAt(k) >= dbAt(k - 1) && dbAt(k) > dbAt(k + 1)
            && (kPeak < 0 || dbAt(k) > dbAt(kPeak)))
            kPeak = k;
    if (kPeak < 0) return f;
    const double a = dbAt(kPeak - 1), b = dbAt(kPeak), c = dbAt(kPeak + 1);
    const double den = a - 2.0 * b + c;
    const double delta = den < 0.0 ? std::clamp(0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
    f.peakHz = (kPeak + delta) * bin;
    f.peakDb = b - 0.25 * (a - c) * delta;

    int nLo = kLo, nHi = kHi;
    if (noise.highHz > noise.lowHz) {
        nLo = std::max(kLo, int(std::ceil(noise.lowHz / bin)));
        nHi = std::min(kHi, int(std::floor(noise.highHz / bin)));
    }
    std::vector<double> levels;
    for (int k = nLo; k <= nHi; ++k)
        if (std::abs(k - kPeak) >= kMainLobeBins) levels.push_back(dbAt(k));
    if (int(levels.size()) < kMinNoiseBins) return f;   // too narrow to tell tone from noise
    f.noiseBins = int(levels.size());
    f.noiseDb = medianOf(levels);
    f.snrDb = f.peakDb - f.noiseDb;

    for (int k = kLo; k <= kHi; ++k) {
        if (std::abs(k - kPeak) < competingSkipBins) continue;
        if (dbAt(k) >= dbAt(k - 1) && dbAt(k) > dbAt(k + 1)
            && (!f.hasCompeting || dbAt(k) > f.competingDb)) {
            f.hasCompeting = true;
            f.competingDb = dbAt(k);
            f.competingHz = k * bin;
        }
    }
    f.valid = true;
    return f;
}

TuningSteadiness::Reading TuningSteadiness::push(const TuningEstimator::Frame& frame) {
    frames_.push_back(frame);
    while (int(frames_.size()) > std::max(p_.holdFrames, 1)) frames_.pop_front();

    // Noise reference = the median over the hold, not each frame's own (a
    // narrow filter leaves a frame a few bins and its median swings 10 dB).
    std::vector<double> noiseLevels;
    int noiseBins = 0;
    for (const auto& f : frames_)
        if (f.valid) { noiseLevels.push_back(f.noiseDb); noiseBins += f.noiseBins; }
    const double noiseDb = noiseLevels.empty() ? 0.0 : medianOf(noiseLevels);
    double minSnr = p_.minSnrDb;
    if (noiseBins > 0) {
        const double fullBins = std::max(p_.holdFrames, 1) * double(noiseBins) / double(noiseLevels.size());
        minSnr += p_.thinNoiseDb * std::max(0.0, 1.0 / std::sqrt(double(noiseBins)) - 1.0 / std::sqrt(fullBins));
    }
    Reading r;
    std::vector<double> keyed;
    int competing = 0;
    for (const auto& f : frames_) {
        if (!(f.valid && f.peakDb - noiseDb >= minSnr)) continue;
        keyed.push_back(f.peakHz);
        if (f.hasCompeting && f.peakDb - f.competingDb < p_.competingMarginDb) ++competing;
    }
    r.keyedFrames = int(keyed.size());
    if (r.keyedFrames < p_.minFrames) return r;
    std::vector<double> sorted = keyed;
    const double median = medianOf(sorted);
    std::vector<double> steady;
    for (double hz : keyed)
        if (std::abs(hz - median) <= p_.toleranceHz) steady.push_back(hz);
    r.steadyFrames = int(steady.size());
    r.competing = 2 * competing > r.keyedFrames;
    if (r.steadyFrames >= p_.minFrames && r.steadyFrames >= p_.minFraction * r.keyedFrames
        && !r.competing) {
        r.confident = true;
        r.toneHz = medianOf(steady);
    }
    return r;
}

} // namespace ttc
