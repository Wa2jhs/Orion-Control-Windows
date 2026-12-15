// 0-beat tune bar: the model on synthetic 48 kHz audio (no Qt event loop needed
// beyond the model's own timer). Keyed tone at swept offsets in noise.
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <random>
#include "ui/TuningModel.h"
using namespace ttc;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); } } while (0)

static TuningModel::Reading run(double toneHz, int sign, bool tone = true, double snrAmp = 0.05) {
    TuningModel m; m.setCw(true, 550, 500, sign);
    std::mt19937 rng(7); std::normal_distribution<float> nd(0.f, 0.005f);
    std::vector<float> a(48000 / 20);
    double ph = 0; long t = 0;
    for (int blk = 0; blk < 120; ++blk) {            // 6 s
        for (auto& x : a) {
            const bool key = (t++ / 4800) % 2 == 0;   // 10 Hz keying
            x = nd(rng) + (tone && key ? float(snrAmp * std::sin(ph)) : 0.f);
            ph += 2 * M_PI * toneHz / 48000;
        }
        m.feed(a.data(), int(a.size()));
    }
    return m.reading();
}
// RTTY: two steady tones (continuous FSK, one at a time, 45 Bd-ish toggling).
static TuningModel::Reading runRtty(double dHz, bool usb, bool both = true) {
    TuningModel m; m.setRtty(true, 2125, 170, usb);
    std::mt19937 rng(9); std::normal_distribution<float> nd(0.f, 0.005f);
    std::vector<float> a(48000 / 20);
    double p1 = 0, p2 = 0; long t = 0;
    for (int blk = 0; blk < 120; ++blk) {
        for (auto& x : a) {
            const bool mark = (t++ / 1056) % 2 == 0;          // ~45 Bd
            const double f = mark ? 2125 + dHz : 2295 + dHz;
            double& ph = mark ? p1 : p2;
            x = nd(rng) + (both ? float(0.05 * std::sin(ph)) : 0.f);
            ph += 2 * M_PI * f / 48000;
        }
        m.feed(a.data(), int(a.size()));
    }
    return m.reading();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using S = TuningModel::State;
    auto r = run(550, 1);   CHECK(r.state == S::Centered, "550 centred, got %d", int(r.state));
    r = run(560, 1);        CHECK(r.state == S::Centered, "560 within 20");
    r = run(600, 1);        CHECK(r.state == S::Off && r.offsetHz < -30 && r.segment < 0, "600 CWU off low: %d seg %d", r.offsetHz, r.segment);
    r = run(600, -1);       CHECK(r.state == S::Off && r.offsetHz > 30 && r.segment > 0, "600 CWL mirrored");
    r = run(500, 1);        CHECK(r.state == S::Off && r.segment > 0, "500 CWU off high");
    r = run(550, 1, false); CHECK(r.state == S::NoSignal, "noise only must be no signal, got %d", int(r.state));
    r = runRtty(0, false);  CHECK(r.rtty && r.state == S::Centered, "RTTY LSB centred, got %d", int(r.state));
    r = runRtty(0, true);   CHECK(r.rtty && r.state == S::Centered, "RTTY USB centred");
    r = runRtty(40, false); CHECK(r.rtty && r.state == S::Off && r.lower.state == S::Off && r.upper.state == S::Off, "RTTY +40 off both, got %d", int(r.state));
    r = runRtty(40, false); { auto u = runRtty(40, true); CHECK(u.offsetHz == -r.offsetHz, "USB mirrors LSB: %d vs %d", u.offsetHz, r.offsetHz); }
    r = runRtty(0, false, false); CHECK(r.state == S::NoSignal, "RTTY noise only is no signal");
    std::printf(fails ? "tuningtest: %d FAILED\n" : "tuningtest: ok\n", fails);
    return fails ? 1 : 0;
}
