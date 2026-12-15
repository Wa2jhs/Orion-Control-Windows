// SPDX-License-Identifier: GPL-3.0-or-later
// The 0-beat tune bar's brain (AetherSDR #1494's TuningIndicatorModel, CW
// half, GPL-3): feeds on the SignaLink's 48 kHz audio, reports where the
// received tone sits against the CW pitch. VISUAL ONLY — it never tunes
// (the 0-BEAT button does that).
#pragma once
#include <QObject>
#include <QTimer>
#include <vector>
#include "dsp/TuningEstimator.h"

namespace ttc {

class TuningModel : public QObject {
    Q_OBJECT
public:
    enum class State { Hidden, NoSignal, Centered, Off };
    // One RTTY tone, read like a CW signal.
    struct Tone {
        State state = State::NoSignal;
        int offsetHz = 0;
        int segment = 0;
        bool operator==(const Tone&) const = default;
    };
    struct Reading {
        State state = State::Hidden;  // RTTY: Centered only when BOTH tones are
        int offsetHz = 0;          // + = dial tuned ABOVE the signal (RTTY: the tones' mean)
        int segment = 0;           // block position, -n..+n; 0 = centre
        int segmentsPerSide = 0;
        bool rtty = false;         // two tones, below
        Tone lower;                // the lower RF tone (left on the bar)
        Tone upper;                // the upper RF tone (right)
        bool operator==(const Reading&) const = default;
    };
    static constexpr int kCenteredHz = 20;   // centre segment +/-20 Hz
    static constexpr int kSegmentHz = 40;    // every other segment
    static constexpr int kTxTailMs = 500;    // blank after TX (our own keying)
    static constexpr int kStaleMs = 1000;    // no audio this long: no signal
    static constexpr int kGapHoldMs = 1500;  // a trusted reading rides out a gap

    explicit TuningModel(QObject* parent = nullptr);
    // active = a CW mode. sign: +1 CWU, -1 CWL (the tone moves the other way).
    void setCw(bool active, int pitchHz, int bandwidthHz, int sign);
    // RTTY (two tones, named by RF like Aether's: never mark/space — a
    // reversed station swaps them). markHz/shiftHz are the engine's audio
    // tones (space = mark + shift); `usb` is the radio's sideband, which
    // decides which audio tone is the upper RF one. Wins over setCw.
    void setRtty(bool active, int markHz, int shiftHz, bool usb);
    void setTransmitting(bool on);
    // Raw 48 kHz mono float, any chunk size, any thread that owns the model.
    void feed(const float* s, int n);
    const Reading& reading() const { return reading_; }

    static Reading mapReading(const TuningSteadiness::Reading& steady, int pitchHz,
                              TuningEstimator::Window window, int sign);
    static Reading mapRttyReading(const TuningSteadiness::Reading& lower,
                                  const TuningSteadiness::Reading& upper,
                                  int lowerHz, int upperHz, int shiftHz, int sign);
    static TuningEstimator::Window rttyWindow(int toneHz, int shiftHz);
signals:
    void readingChanged();

private:
    void clearAll();
    void publish();
    void reconfigure();
    struct Track {
        TuningEstimator::Window window{0, 0};
        TuningSteadiness steady;
        TuningSteadiness::Reading shown;
        int untrusted = 0;
        int toneHz = 0;            // where this track expects its tone
    };
    int trackCount() const { return rtty_ ? 2 : 1; }
    TuningEstimator est_;
    Track tracks_[2];              // CW: [0]; RTTY: [0] lower RF tone, [1] upper
    std::vector<float> buf_;
    int sinceFrame_ = 0, skip_ = 0;
    bool active_ = false, tx_ = false, rtty_ = false, cwOn_ = false;
    int pitch_ = 0, bw_ = 0, sign_ = 1;
    int mark_ = 0, shift_ = 0;
    bool usb_ = false;
    QTimer stale_;
    Reading reading_;
};

} // namespace ttc
