// SPDX-License-Identifier: GPL-3.0-or-later
// The 0-beat tune bar's estimator — AetherSDR's TuningEstimator /
// TuningSteadiness (#1494, v26.12.3, GPL-3) as the Orion fork carries them,
// re-based on the console's own radix-2 FFT (no FFTW) at the SignaLink's
// 48 kHz. Pure code: audio in, readings out, no Qt.
#pragma once
#include <deque>
#include <span>
#include <vector>
#include "dsp/Fft.h"

namespace ttc {

// Where a received tone sits: one FFT of the newest fftSize samples (Hann),
// the strongest local maximum in a search window refined by parabolic
// interpolation of the dB spectrum, the noise reference = the median bin of
// the noise band outside the peak's main lobe, and the strongest OTHER peak
// outside the lobe (competing-signal margin).
class TuningEstimator {
public:
    struct Window { int lowHz; int highHz; };
    struct Frame {
        bool valid = false;       // false: too few samples, no peak, too few noise bins
        double peakHz = 0.0;
        double peakDb = 0.0;      // dB re a full-scale sine
        double noiseDb = 0.0;
        int    noiseBins = 0;
        double snrDb = 0.0;
        double competingDb = 0.0;
        double competingHz = 0.0;
        bool   hasCompeting = false;
    };
    // 8192 at 48 kHz = 5.86 Hz/bin, the upstream's 4096 at 24 kHz.
    explicit TuningEstimator(int fftSize = 8192, double sampleRate = 48000.0);
    int    fftSize() const { return n_; }
    double binHz() const { return rate_ / n_; }
    static constexpr int kCompetingSkipBins = 3;   // clears the Hann lobe (+/-2)
    // An RTTY tone's own keying sidebands sit ~half the baud from it (23 Hz =
    // 4 bins) and are not a second station: RTTY skips +/-5 bins.
    static constexpr int kRttyCompetingSkipBins = 6;
    Frame analyze(std::span<const float> mono, Window search, Window noise = {0, 0},
                  int competingSkipBins = kCompetingSkipBins);
private:
    int n_;
    double rate_;
    Fft fft_;
    std::vector<float> win_;
    std::vector<std::complex<float>> buf_;
    std::vector<double> db_;
};

// A reading is trusted only when it holds still: over the last holdFrames,
// the frames whose peak stands minSnrDb above the hold's median noise are the
// keyed ones; their median frequency is the answer when enough lie within
// toleranceHz of it and no competing peak came within competingMarginDb.
class TuningSteadiness {
public:
    struct Params {
        int    holdFrames = 20;        // 1 s at 20 frames/s
        double minSnrDb = 14.0;
        int    minFrames = 3;
        double minFraction = 0.6;
        double toleranceHz = 20.0;
        double competingMarginDb = 6.0;
        double thinNoiseDb = 40.0;     // extra SNR demanded while the hold fills
    };
    struct Reading {
        bool   confident = false;
        double toneHz = 0.0;
        int    keyedFrames = 0;
        int    steadyFrames = 0;
        bool   competing = false;
    };
    void setParams(const Params& p) { p_ = p; }
    Reading push(const TuningEstimator::Frame& f);
    void reset() { frames_.clear(); }
private:
    Params p_;
    std::deque<TuningEstimator::Frame> frames_;
};

} // namespace ttc
