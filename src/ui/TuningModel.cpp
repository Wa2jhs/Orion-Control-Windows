// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/TuningModel.h"
#include <algorithm>
#include <cmath>

namespace ttc {
namespace {
constexpr int kRate = 48000;
constexpr int kHop = kRate / 20;                 // a reading every 50 ms
constexpr int kGapHoldFrames = TuningModel::kGapHoldMs / 50;
}

TuningModel::TuningModel(QObject* parent) : QObject(parent), est_(8192, kRate) {
    stale_.setSingleShot(true);
    stale_.setInterval(kStaleMs);
    connect(&stale_, &QTimer::timeout, this, [this] { clearAll(); publish(); });
}

void TuningModel::setCw(bool active, int pitchHz, int bandwidthHz, int sign) {
    const int bw = std::max(bandwidthHz, 100);
    if (active == cwOn_ && pitchHz == pitch_ && bw == bw_ && sign == sign_) return;
    cwOn_ = active; pitch_ = pitchHz; bw_ = bw; sign_ = sign;
    reconfigure();
}

void TuningModel::setRtty(bool active, int markHz, int shiftHz, bool usb) {
    if (active == rtty_ && markHz == mark_ && shiftHz == shift_ && usb == usb_) return;
    rtty_ = active; mark_ = markHz; shift_ = shiftHz; usb_ = usb;
    reconfigure();
}

TuningEstimator::Window TuningModel::rttyWindow(int toneHz, int shiftHz) {
    // +/-60 Hz, but short of half the shift so the other tone's lobe stays out.
    const int half = std::min(60, shiftHz / 2 - 12);
    return {toneHz - half, toneHz + half};
}

void TuningModel::reconfigure() {
    active_ = rtty_ ? shift_ > 2 * 12 : cwOn_;
    Track* t = tracks_;
    if (rtty_ && active_) {
        // Audio tones: mark, mark + shift. On LSB the LOWER audio tone is the
        // UPPER RF one; USB the other way round.
        const int aLow = mark_, aHigh = mark_ + shift_;
        t[0].toneHz = usb_ ? aLow : aHigh;     // lower RF tone
        t[1].toneHz = usb_ ? aHigh : aLow;     // upper RF tone
        sign_ = usb_ ? 1 : -1;
        for (int i = 0; i < 2; ++i) {
            t[i].window = rttyWindow(t[i].toneHz, shift_);
            TuningSteadiness::Params p;
            p.thinNoiseDb = 0.0;
            t[i].steady.setParams(p);
        }
    } else if (cwOn_) {
        // The radio's own filter shapes the audio, so bins past its edges
        // hold no noise and would read the filter's skirt as a centred tone:
        // search AND measure noise only inside pitch +/- min(150, bw/2).
        const int half = std::min(150, bw_ / 2);
        t[0].toneHz = pitch_;
        t[0].window = {pitch_ - half, pitch_ + half};
        TuningSteadiness::Params p;
        const double width = t[0].window.highHz - t[0].window.lowHz;
        p.toleranceHz = std::clamp(width / 6.0, 4.0, 20.0);
        if (width >= 120.0) p.thinNoiseDb = 0.0;
        t[0].steady.setParams(p);
    }
    clearAll();
    skip_ = kRate * 300 / 1000;     // in-flight audio from before the change
    publish();
}

void TuningModel::setTransmitting(bool on) {
    if (tx_ == on) return;
    tx_ = on;
    clearAll();
    skip_ = on ? 0 : kRate * kTxTailMs / 1000;
    publish();
}

void TuningModel::clearAll() {
    for (Track& t : tracks_) { t.steady.reset(); t.shown = {}; t.untrusted = 0; }
    buf_.clear();
    sinceFrame_ = 0;
}

void TuningModel::feed(const float* s, int n) {
    if (!active_ || tx_ || n <= 0) return;
    stale_.start();
    const int drop = std::min(n, skip_);
    skip_ -= drop; s += drop; n -= drop;
    const size_t keep = size_t(est_.fftSize());
    while (n > 0) {
        const int take = std::min(n, kHop - sinceFrame_);
        buf_.insert(buf_.end(), s, s + take);
        s += take; n -= take; sinceFrame_ += take;
        if (buf_.size() > 2 * keep) buf_.erase(buf_.begin(), buf_.end() - std::ptrdiff_t(keep));
        if (sinceFrame_ < kHop) continue;
        sinceFrame_ = 0;
        for (int i = 0; i < trackCount(); ++i) {
            Track& t = tracks_[i];
            const auto r = t.steady.push(est_.analyze(buf_, t.window, t.window,
                                   rtty_ ? TuningEstimator::kRttyCompetingSkipBins
                                         : TuningEstimator::kCompetingSkipBins));
            if (r.confident) { t.shown = r; t.untrusted = 0; }
            else if (t.shown.confident && ++t.untrusted > kGapHoldFrames) t.shown = {};
        }
    }
    publish();
}

TuningModel::Reading TuningModel::mapReading(const TuningSteadiness::Reading& steady,
                                             int pitchHz, TuningEstimator::Window w, int sign) {
    Reading r;
    r.state = State::NoSignal;
    r.segmentsPerSide = std::max(1, ((w.highHz - w.lowHz) / 2 - kCenteredHz) / kSegmentHz);
    if (!steady.confident) return r;
    r.offsetHz = int(std::lround(sign * (pitchHz - steady.toneHz)));
    const int mag = std::abs(r.offsetHz);
    if (mag <= kCenteredHz) { r.state = State::Centered; return r; }
    r.state = State::Off;
    const int step = std::min(r.segmentsPerSide, 1 + (mag - kCenteredHz - 1) / kSegmentHz);
    r.segment = r.offsetHz > 0 ? step : -step;
    return r;
}

TuningModel::Reading TuningModel::mapRttyReading(const TuningSteadiness::Reading& lower,
        const TuningSteadiness::Reading& upper, int lowerHz, int upperHz, int shiftHz, int sign) {
    const Reading lo = mapReading(lower, lowerHz, rttyWindow(lowerHz, shiftHz), sign);
    const Reading up = mapReading(upper, upperHz, rttyWindow(upperHz, shiftHz), sign);
    Reading r;
    r.rtty = true;
    r.segmentsPerSide = up.segmentsPerSide;
    r.lower = {lo.state, lo.offsetHz, lo.segment};
    r.upper = {up.state, up.offsetHz, up.segment};
    if (lower.confident && upper.confident) {
        // Centred only when both tones are.
        r.state = lo.state == State::Centered && up.state == State::Centered
                      ? State::Centered : State::Off;
        r.offsetHz = int(std::lround((lo.offsetHz + up.offsetHz) / 2.0));
    } else {
        r.state = lower.confident || upper.confident ? State::Off : State::NoSignal;
    }
    return r;
}

void TuningModel::publish() {
    Reading next;
    if (active_) {
        next = rtty_ ? mapRttyReading(tracks_[0].shown, tracks_[1].shown, tracks_[0].toneHz,
                                      tracks_[1].toneHz, shift_, sign_)
                     : mapReading(tracks_[0].shown, tracks_[0].toneHz, tracks_[0].window, sign_);
    }
    if (next == reading_) return;
    reading_ = next;
    emit readingChanged();
}

} // namespace ttc
