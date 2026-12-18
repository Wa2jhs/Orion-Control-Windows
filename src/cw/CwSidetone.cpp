// SPDX-License-Identifier: GPL-2.0-or-later
#include "cw/CwSidetone.h"

#include <QHash>
#include <QSettings>
#include <algorithm>
#include <cmath>

#if defined(Q_OS_WIN) && defined(HAVE_QTMULTIMEDIA)
#include "audio/AudioIo.h"
#define TTC_SIDETONE_AUDIO 1
#endif

namespace ttc {

namespace {
constexpr int kRate = 24000;
constexpr double kEdgeMs = 5.0;          // raised-cosine rise and fall
constexpr double kPi = 3.14159265358979323846;
}

QString CwSidetone::pattern(QChar c) {
    // The Omni VII's character table (programmer's reference p.57).
    static const QHash<QChar, QString> t = {
        {'A', ".-"},   {'B', "-..."}, {'C', "-.-."}, {'D', "-.."},
        {'E', "."},    {'F', "..-."}, {'G', "--."},  {'H', "...."},
        {'I', ".."},   {'J', ".---"}, {'K', "-.-"},  {'L', ".-.."},
        {'M', "--"},   {'N', "-."},   {'O', "---"},  {'P', ".--."},
        {'Q', "--.-"}, {'R', ".-."},  {'S', "..."},  {'T', "-"},
        {'U', "..-"},  {'V', "...-"}, {'W', ".--"},  {'X', "-..-"},
        {'Y', "-.--"}, {'Z', "--.."},
        {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"},
        {'4', "....-"}, {'5', "....."}, {'6', "-...."}, {'7', "--..."},
        {'8', "---.."}, {'9', "----."},
        {'"', ".-..-."}, {'\'', ".----."}, {'(', "-.--."}, {')', "-.--.-"},
        {'+', ".-.-."},  {'*', ".-..."},   {',', "--..--"}, {'-', "-....-"},
        {'.', ".-.-.-"}, {'/', "-..-."},   {':', "---..."}, {';', "-.-.-."},
        {'=', "-...-"},  {'?', "..--.."},  {'@', ".--.-."}, {'_', "..--.-"},
        {'!', "-.-.--"}, {'>', "...-.-"},  {'<', ".-.-"},   {'%', "-.-.-"},
        {'&', "...-."},
    };
    return t.value(c.toUpper());
}

QByteArray CwSidetone::render(QChar c, int wpm, int hz, int rateHz, double gain) {
    const double unit = 1.2 / std::clamp(wpm, 5, 99) * rateHz;   // samples
    const auto silence = [](QByteArray& out, double samples) {
        out.append(QByteArray(qsizetype(std::lround(samples)) * 2, '\0'));
    };
    QByteArray out;
    if (c == QLatin1Char(' ')) {
        silence(out, 4 * unit);          // the letter gap already gave 3
        return out;
    }
    const QString p = pattern(c);
    if (p.isEmpty()) return out;
    const double edge = kEdgeMs / 1000.0 * rateHz;
    const double w = 2.0 * kPi * hz / rateHz;
    for (int e = 0; e < p.size(); ++e) {
        const int n = int(std::lround((p[e] == '-' ? 3 : 1) * unit));
        for (int i = 0; i < n; ++i) {
            double env = 1.0;
            if (i < edge) env = 0.5 - 0.5 * std::cos(kPi * i / edge);
            else if (n - i < edge) env = 0.5 - 0.5 * std::cos(kPi * (n - i) / edge);
            const auto v = qint16(std::lround(std::sin(w * i) * env * gain * 32767.0));
            out.append(char(v & 0xff));
            out.append(char((v >> 8) & 0xff));
        }
        silence(out, e + 1 < p.size() ? unit : 3 * unit);
    }
    return out;
}

CwSidetone::CwSidetone(QObject* parent) : QObject(parent) {
    hz_ = std::clamp(QSettings().value("cw/pitchHz", 600).toInt(), 200, 1500);
}

CwSidetone::~CwSidetone() { flush(); }

bool CwSidetone::ensureOpen() {
#ifdef TTC_SIDETONE_AUDIO
    // Same speakers the receive stream plays on, so it is where the
    // operator is listening; follows a change of that device.
    const QString dev = QSettings().value("radio/ripSink").toString().trimmed();
    if (sink_ && dev == dev_) return true;
    if (sink_) { sink_->stop(); sink_->deleteLater(); sink_ = nullptr; }
    sink_ = new PcmSink(this);
    if (!sink_->start(dev, kRate, 40, 3000)) {
        sink_->deleteLater();
        sink_ = nullptr;
        return false;
    }
    dev_ = dev;
    return true;
#else
    return false;
#endif
}

void CwSidetone::play(QChar c) {
    QSettings s;
    if (!s.value("cw/pcSidetone", true).toBool()) return;
    // SPKR on = the operator is at the radio and hears its own sidetone.
    if (s.value("radio/remoteSpeaker", false).toBool()) return;
    const double gain = std::clamp(s.value("cw/pcSidetoneVol", 35).toInt(), 0, 100) / 100.0;
    if (gain <= 0.0 || !ensureOpen()) return;
#ifdef TTC_SIDETONE_AUDIO
    sink_->write(render(c, wpm_, hz_, kRate, gain));
#endif
}

void CwSidetone::flush() {
#ifdef TTC_SIDETONE_AUDIO
    if (sink_) { sink_->stop(); sink_->deleteLater(); sink_ = nullptr; dev_.clear(); }
#endif
}

} // namespace ttc
