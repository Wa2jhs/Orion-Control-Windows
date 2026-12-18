// SPDX-License-Identifier: GPL-2.0-or-later
#include "cw/OmniKeyer.h"
#include "cw/CwSidetone.h"
#include "radio/RadioController.h"

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QTimer>
#include <algorithm>

namespace ttc {

namespace {
// Test aid: TTC_CWLOG=<file> appends every hand-over, buffer reading and
// sidetone character with a millisecond clock. Off unless set.
void cwlog(const QString& line) {
    static const QString path = qEnvironmentVariable("TTC_CWLOG");
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::Append | QIODevice::Text))
        f.write((QDateTime::currentDateTime().toString("HH:mm:ss.zzz ") + line + "\n").toUtf8());
}
constexpr int kPollMs = 60;              // ?C2K cadence while sending
constexpr int kLostMs = 400;             // an unanswered query is given up
constexpr int kDeadPolls = 10;           // ...and this many in a row = error
} // namespace

// Letters, digits, the word space, and the symbols on p.57 of the
// programmer's reference. Anything else is dropped here rather than handed
// to a radio that would ignore it.
bool OmniKeyer::sendable(QChar c) {
    const QChar u = c.toUpper();
    if (u == QLatin1Char(' ')) return true;
    if ((u >= QLatin1Char('A') && u <= QLatin1Char('Z'))
        || (u >= QLatin1Char('0') && u <= QLatin1Char('9')))
        return true;
    static const QString kSymbols = QStringLiteral("\"'()+*,-./:;=?@_!><%&");
    return kSymbols.contains(u);
}

OmniKeyer::OmniKeyer(RadioController* radio, QObject* parent)
    : CwKeyer(parent), radio_(radio) {
    tone_ = new CwSidetone(this);
    poll_ = new QTimer(this);
    poll_->setInterval(kPollMs);
    connect(poll_, &QTimer::timeout, this, &OmniKeyer::poll);
    if (radio_)
        connect(radio_, &RadioController::cwBufferReported, this,
                &OmniKeyer::onBuffer);
    if (radio_)
        connect(radio_, &RadioController::modeReported, this,
                [this](Rx rx, Mode m) {
                    if (rx == Rx::Main)
                        cwMode_ = (m == Mode::CWU || m == Mode::CWL) ? 1 : 0;
                });
    if (radio_)
        connect(radio_, &RadioController::cwSidetonePitchReported, this,
                [this](int hz) { tone_->setPitch(hz); });
}

bool OmniKeyer::open() {
    if (!radio_ || !radio_->connected()) {
        err_ = "no radio connected";
        return false;
    }
    if (!radio_->caps().catCwKeying || !radio_->caps().catCwBuffer) {
        err_ = "typed CW needs the Omni VII over Ethernet (REMOTE mode)";
        return false;
    }
    // Turning the internal keyer on makes the radio read its KEY jack as a
    // paddle: a WinKeyer still plugged in there would key a held dit.
    // CwWindow asks before switching to this backend for that reason.
    radio_->setCwKeyerEnabled(true);
    radio_->setCwKeyerSpeed(wpm_);
    tone_->setWpm(wpm_);
    handed_.clear();
    open_ = true;
    err_.clear();
    idle_ = -1;                          // calibrate ?C2K before sending
    lastRaw_ = -1;
    highRaw_ = 0;
    steady_.invalidate();
    unacked_ = 0;
    waiting_ = false;
    silentPolls_ = 0;
    poll_->start();
    return true;
}

void OmniKeyer::close() {
    stop();
    poll_->stop();
    if (radio_ && open_) radio_->setCwKeyerEnabled(false);
    open_ = false;
}

void OmniKeyer::setSpeed(int wpm) {
    wpm_ = std::clamp(wpm, kCaps.wpmMin, kCaps.wpmMax);
    tone_->setWpm(wpm_);
    if (open_ && radio_) radio_->setCwKeyerSpeed(wpm_);
}

void OmniKeyer::send(const QString& text) {
    cwlog(QString("send(\"%1\") open=%2 mode=%3").arg(text).arg(open_).arg(cwMode_));
    if (!open_) return;
    if (cwMode_ == 0) {                  // the radio would swallow it silently
        err_ = "the radio is not in CW mode — switch to CW to send";
        emit errorOccurred(err_);
        return;
    }
    for (QChar c : text.toUpper())
        if (sendable(c)) pending_.enqueue(c);
    if (pending_.isEmpty()) return;
    setBusy(true);
    if (!poll_->isActive()) poll_->start();
    if (idle_ >= 0 && !waiting_) feed(lastInRadio_ + unacked_);
}

// The Omni's table already holds these prosigns as single symbols (p.57).
void OmniKeyer::sendProsign(char a, char b) {
    static const QHash<QString, QChar> kNative = {
        {"AR", '+'}, {"AS", '*'}, {"KN", '('}, {"SK", '>'},
        {"AA", '<'}, {"BT", '='}, {"KA", '%'}, {"SN", '&'},
    };
    const QString pair = (QString(QChar(a)) + QChar(b)).toUpper();
    const QChar native = kNative.value(pair);
    send(native.isNull() ? pair : QString(native));
}

void OmniKeyer::poll() {
    if (!radio_) return;
    if (waiting_) {
        if (asked_.elapsed() < kLostMs) return;
        waiting_ = false;                // lost on the wire: ask again
        if (++silentPolls_ == kDeadPolls) {
            err_ = "the radio is not answering ?C2K — is it in REMOTE mode?";
            emit errorOccurred(err_);
        }
    }
    // Nothing to do once calibrated, idle and empty: stop asking.
    if (idle_ >= 0 && pending_.isEmpty() && !busy_) {
        poll_->stop();
        return;
    }
    unacked_ = 0;                        // the reply will count all sent so far
    waiting_ = true;
    asked_.start();
    radio_->queryCwBuffer();
}

void OmniKeyer::onBuffer(int raw) {
    if (!open_) return;
    waiting_ = false;
    silentPolls_ = 0;
    if (idle_ < 0) {                     // first answer, nothing sent yet
        idle_ = raw;
        lastInRadio_ = 0;
    }
    if (raw != lastRaw_) {
        lastRaw_ = raw;
        steady_.start();
    }
    // Free-slot counting: a value above the idle one means the idle read
    // caught leftovers -- the larger number is the real empty. Only when it
    // repeats: the radio once answered 21 of its 20 slots, a single time,
    // and adopting it left a phantom character "in the radio" for good --
    // the sidetone ran a letter late and only two were ever fed (on air,
    // 2026-12-18).
    if (idle_ > 0 && raw > idle_) {
        if (++highRaw_ >= 2) idle_ = raw;
    } else {
        highRaw_ = 0;
    }
    // The other way round: a reading that sits below idle_ with nothing
    // handed over in all that time is the radio's real empty. Whatever the
    // console still thinks is waiting was long since sent, so it is
    // dropped rather than sounded late.
    if (idle_ > 0 && raw < idle_ && steady_.isValid()
        && steady_.elapsed() >= settleMs_)
    {
        cwlog(QString("  settle: empty is %1, not %2").arg(raw).arg(idle_));
        idle_ = raw;
        handed_.clear();
    }
    const int inRadio = idle_ > 0 ? std::max(0, idle_ - raw) : raw;
    lastInRadio_ = inRadio;
    cwlog(QString("?C2K raw=%1 idle=%2 inRadio=%3 handed=%4 unacked=%5 pending=%6")
              .arg(raw).arg(idle_).arg(inRadio).arg(handed_.size()).arg(unacked_)
              .arg(pending_.size()));
    // The radio has started these: sound them, oldest first.
    for (int n = startedSince(int(handed_.size()), unacked_, inRadio);
         n > 0 && !handed_.isEmpty(); --n)
    {
        const QChar t = handed_.takeFirst();
        cwlog(QString("  tone '%1'").arg(t));
        tone_->play(t);
    }
    feed(inRadio + unacked_);
    if (pending_.isEmpty() && inRadio == 0 && unacked_ == 0) setBusy(false);
}

// Top the radio up to kCushion characters.
void OmniKeyer::feed(int inRadio) {
    int room = kCushion - inRadio;
    while (room-- > 0 && !pending_.isEmpty()) {
        const QChar c = pending_.dequeue();
        radio_->sendCwChar(c.toLatin1());
        cwlog(QString("  hand '%1'").arg(c));
        handed_.append(c);
        ++unacked_;
        steady_.start();
    }
}

void OmniKeyer::stop() {
    cwlog(QString("stop() pending=%1 handed=%2").arg(pending_.size()).arg(handed_.size()));
    pending_.clear();
    handed_.clear();
    tone_->flush();
    // Nothing empties the radio's own buffer: the reference documents no
    // command for it, and dropping the keyer and bringing it straight back
    // was tried on the air and did not (2026-12-18). What it already holds
    // -- at most kCushion characters -- still goes out.
    setBusy(false);
}

void OmniKeyer::backspace() {
    if (!pending_.isEmpty()) pending_.removeLast();
}

void OmniKeyer::setBusy(bool b) {
    if (busy_ == b) return;
    busy_ = b;
    emit busyChanged(b);
}

} // namespace ttc
