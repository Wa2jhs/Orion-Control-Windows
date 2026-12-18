// SPDX-License-Identifier: GPL-2.0-or-later
#include "radio/TripAudio.h"

#include <QFile>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>
#include <cstdio>

#if defined(Q_OS_WIN) && defined(HAVE_QTMULTIMEDIA)
#include "audio/AudioIo.h"
#define TTC_TRIP_QTMM 1
#endif

namespace {
constexpr int kSampleRate = 7013;
constexpr int kSamplesPerPkt = 128;
}

namespace ttc {

TripAudio::TripAudio(QObject* parent) : QObject(parent) {
    selftest_ = qEnvironmentVariableIsSet("TTC_SELFTEST");
}

TripAudio::~TripAudio() { stop(); }

// 8 bits leave no room to waste: the stream used to be the s16's high byte
// as captured, and a computer mic at a normal Windows level peaked near
// -16 dBFS with speech at -35 -- ~39 of the 256 levels, quantization noise
// riding every word. Lowering the radio's line-in gain only made that
// quieter ("still driven hard at 27"; measured 2026-12-18). So the stream
// is brought up to the 8-bit range here (radio/tripGainDb, default +12 dB)
// and the radio's line-in gain sets the drive, as it does for digital.
QByteArray TripAudio::packetize(quint8& counter, const char* s16le, float gain) {
    QByteArray p;
    p.reserve(1 + 128);
    p.append(char(counter++));                   // wraps at 256
    const auto* s = reinterpret_cast<const uchar*>(s16le);
    for (int i = 0; i < 128; ++i) {
        const int16_t v = int16_t(s[2 * i] | (s[2 * i + 1] << 8));
        float x = float(v) / 32768.0f * gain;
        // Soft knee above 0.7 (-3 dBFS): transparent below, no hard
        // 8-bit clipping on a loud syllable.
        const float a = std::fabs(x);
        if (a > 0.7f) x = std::copysign(0.7f + 0.3f * std::tanh((a - 0.7f) / 0.3f), x);
        p.append(char(std::clamp(int(std::lround(x * 127.0f)), -127, 127)));
    }
    return p;
}

bool TripAudio::start(quint32 host, quint16 cmdPort, const QString& source) {
    if (sock_) return true;
    host_ = host;
    audioPort_ = quint16(cmdPort + 4);
    counter_ = 0;
    {
        // Voice only. Digital audio (WSJT-X / fldigi through the cable) is
        // already leveled by its program and a limiter would splatter it.
        QSettings st;
        const QString dig = st.value("radio/tripSourceDigital").toString().trimmed();
        const bool digital = !dig.isEmpty() && source.trimmed() == dig;
        gain_ = digital ? 1.0f
                        : std::pow(10.0f, std::clamp(st.value("radio/tripGainDb", 12.0).toFloat(),
                                                     -20.0f, 30.0f) / 20.0f);
    }
    acc_.clear();
    pkts_ = 0;
    sock_ = new QUdpSocket(this);
    // Symmetric ports, same rule as RIP/command: bind the audio port locally.
    if (!sock_->bind(QHostAddress::AnyIPv4, audioPort_)) {
        delete sock_;
        sock_ = nullptr;
        return false;
    }
    if (selftest_) return true;                  // no capture under the harness
#ifdef TTC_TRIP_QTMM
    // Windows capture endpoint (AudioIo resamples device rate → 7013).
    // radio/tripSource matches the input's description on this platform.
    cap_ = new AudioCapture(this);
    connect(cap_, &AudioCapture::chunk, this, [this](const QByteArray& c) {
        acc_ += c;                               // drain() sends, same as ever
        const int cap = kSampleRate * 2 / 2;     // 0.5 s of s16 mono
        if (acc_.size() > cap) acc_.remove(0, (acc_.size() - cap) & ~255);
    });
    // 500 ms queue: the 80 ms default overflowed whenever the GUI thread
    // stalled (keying, repaints), and the lost audio went out as ~1% of
    // short dropouts -- the "stutter" (measured on VK2, 2026-12-18).
    if (!cap_->start(source.trimmed(), kSampleRate, 500)) {
        cap_->deleteLater();
        cap_ = nullptr;                          // no capture: keyed, but silent
    }
    dumpOpen();
#else
    rec_ = new QProcess(this);
    // Pulse-layer capture (parec -> raw s16 stdout), not pw-record:
    // live-measured that native capture reads sink MONITORS ~22 dB low
    // (clip playback arrived at the radio as ±6 of the 8-bit range) while
    // the pulse layer reads them at unity — same family as the native
    // playback wedge. --latency-msec keeps the chunks small; the pacer
    // below smooths whatever jitter remains.
    QStringList args{"--format=s16le", "--rate=7013", "--channels=1",
                     "--latency-msec=20"};
    const QString src = source.trimmed();
    if (!src.isEmpty()) args << "-d" << src;
    connect(rec_, &QProcess::readyReadStandardOutput, this,
            &TripAudio::onCapture);
    rec_->start("parec", args);
    if (!rec_->waitForStarted(1500)) {
        rec_->deleteLater();
        rec_ = nullptr;                          // no capture: keyed, but silent
    }
#endif
    // Pace packets out at the audio rate. The radio's transmit buffer needs a
    // STEADY ~55 pkt/s; dumping each capture burst onto the wire immediately
    // floods then starves it (gated/"dashed" TX audio). onCapture only fills
    // acc_; this timer drains it on a real-time schedule.
    paced_ = 0;
    streaming_ = false;
    clock_.start();
    pacer_ = new QTimer(this);
    pacer_->setInterval(4);
    connect(pacer_, &QTimer::timeout, this, &TripAudio::drain);
    pacer_->start();
    return true;
}

void TripAudio::stop() {
    if (pacer_) {
        pacer_->stop();
        pacer_->deleteLater();
        pacer_ = nullptr;
    }
    if (rec_) {
        rec_->terminate();
        rec_->waitForFinished(500);
        rec_->deleteLater();
        rec_ = nullptr;
    }
#ifdef TTC_TRIP_QTMM
    if (cap_) {
        cap_->stop();
        cap_->deleteLater();
        cap_ = nullptr;
    }
#endif
    if (sock_) {
        sock_->deleteLater();
        sock_ = nullptr;
    }
    dumpClose();
    acc_.clear();
    if (selftest_)
        fprintf(stderr, "[trip] %llu audio pkts sent\n",
                static_cast<unsigned long long>(pkts_));
}

void TripAudio::onCapture() {
    if (!rec_) return;
    acc_ += rec_->readAllStandardOutput();       // buffer only; drain() sends
    // Cap latency: if capture ran ahead (bursty delivery), don't let the
    // backlog grow past ~0.5 s of audio — drop oldest whole packets.
    const int cap = kSampleRate * 2 / 2;         // 0.5 s of s16 mono
    if (acc_.size() > cap) acc_.remove(0, (acc_.size() - cap) & ~255);
}

// Emit packets on a real-time schedule: the number that SHOULD have gone out
// by now is elapsed * rate / samplesPerPkt. Send until caught up (or the
// buffer runs dry), so bursty capture becomes a steady ~55 pkt/s stream.
void TripAudio::drain() {
    if (!sock_) return;
    // Jitter buffer: build ~120 ms of cushion before the first packet (and
    // after any underrun), so brief pw-record delivery stalls don't starve
    // the radio's transmit buffer — the cause of the residual chops.
    constexpr int kPrebuffer = kSampleRate * 2 * 120 / 1000;   // ~120 ms s16
    if (!streaming_) {
        if (acc_.size() < kPrebuffer) return;
        streaming_ = true;
        clock_.restart();
        paced_ = 0;
    }
    const qint64 ns = clock_.nsecsElapsed();
    const quint64 due =
        quint64(ns * kSampleRate / (qint64(kSamplesPerPkt) * 1000000000LL));
    int guard = 0;                               // cap catch-up per tick
    while (paced_ < due && acc_.size() >= 256 && guard++ < 3) {
        const QByteArray pkt = packetize(counter_, acc_.constData(), gain_);
        if (!dumpBase_.isEmpty()) {
            dumpS16_.append(acc_.constData(), 256);
            dump8_.append(pkt.constData() + 1, 128);
        }
        sock_->writeDatagram(pkt, QHostAddress(host_), audioPort_);
        acc_.remove(0, 256);
        ++paced_;
        ++pkts_;
    }
    // Underrun: behind schedule but the buffer's dry. Forfeit the missed
    // slots (accept a tiny gap) rather than bursting to catch up later.
    if (paced_ < due && acc_.size() < 256) paced_ = due;
}

static QByteArray wavHeader(int rate, int bits, qsizetype dataBytes) {
    QByteArray h;
    auto u32 = [&h](quint32 v) { for (int i = 0; i < 4; ++i) h.append(char(v >> (8 * i))); };
    auto u16 = [&h](quint16 v) { h.append(char(v)); h.append(char(v >> 8)); };
    const int bpf = bits / 8;
    h += "RIFF"; u32(quint32(36 + dataBytes)); h += "WAVEfmt ";
    u32(16); u16(1); u16(1); u32(quint32(rate)); u32(quint32(rate * bpf));
    u16(quint16(bpf)); u16(quint16(bits));
    h += "data"; u32(quint32(dataBytes));
    return h;
}

void TripAudio::dumpOpen() {
    dumpBase_ = qEnvironmentVariable("TTC_TRIPDUMP");
    dumpS16_.clear();
    dump8_.clear();
    if (dumpBase_.isEmpty()) return;
    QFile t(dumpBase_ + ".txt");
    if (t.open(QIODevice::WriteOnly | QIODevice::Text)) {
#ifdef TTC_TRIP_QTMM
        if (cap_)
            t.write(QString("device=%1\nrate=%2\nchannels=%3\nsampleFormat=%4\n")
                        .arg(cap_->deviceDescription())
                        .arg(cap_->deviceRate())
                        .arg(cap_->deviceChannels())
                        .arg(cap_->deviceSampleFormat())
                        .toUtf8());
        else
            t.write("device=NONE (capture failed)\n");
#endif
    }
}

void TripAudio::dumpClose() {
    if (dumpBase_.isEmpty() || dump8_.isEmpty()) { dumpBase_.clear(); return; }
    QFile a(dumpBase_ + "-s16.wav");
    if (a.open(QIODevice::WriteOnly)) {
        a.write(wavHeader(kSampleRate, 16, dumpS16_.size()));
        a.write(dumpS16_);
    }
    QByteArray u8 = dump8_;                      // WAV 8-bit is unsigned
    for (char& c : u8) c = char(quint8(c) ^ 0x80);
    QFile b(dumpBase_ + "-8bit.wav");
    if (b.open(QIODevice::WriteOnly)) {
        b.write(wavHeader(kSampleRate, 8, u8.size()));
        b.write(u8);
    }
    dumpS16_.clear();
    dump8_.clear();
    dumpBase_.clear();
}

} // namespace ttc
