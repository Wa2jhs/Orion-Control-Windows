// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QElapsedTimer>
#include <algorithm>
#include <QQueue>
#include <QString>
#include "cw/CwKeyer.h"

class QTimer;

#include <QList>

namespace ttc {

class RadioController;
class CwSidetone;

// Typed CW through the Omni VII's own keyer over Ethernet (REMOTE mode):
// *C2K hands it one ASCII character at a time and the radio keys it with
// its own speed, weighting and envelope -- the path Ten-Tec's One Plug
// "CWType" window used, and the one that works from anywhere on the
// network, since no keying timing crosses the link.
//
// Unlike the Orion (OrionKeyer), the Omni REPORTS its type-ahead buffer
// (?C2K), so there is no timing model here: characters are released only
// while the radio holds fewer than kCushion of them. That cushion is the
// whole STOP story -- the reference documents no way to empty the radio's
// buffer, so whatever was already handed over still goes out, and keeping
// that to a few characters is what makes STOP mean stop.
//
// ?C2K's meaning is contradictory in the reference (Rev 1.009: the command
// table says "# chars remaining", the worked example says "slots
// available", 16 when empty). open() reads it while nothing is queued and
// takes that idle value as the zero point: idle 0 = it counts characters
// waiting; idle >0 = it counts free slots out of that many.
class OmniKeyer : public CwKeyer {
    Q_OBJECT
public:
    explicit OmniKeyer(RadioController* radio, QObject* parent = nullptr);

    const Caps& caps() const override { return kCaps; }
    bool open() override;
    void close() override;
    bool isOpen() const override { return open_; }
    QString lastError() const override { return err_; }

    void setSpeed(int wpm) override;
    void send(const QString& text) override;
    void sendProsign(char a, char b) override;
    void stop() override;
    void tune(bool) override {}          // caps().tune is false
    void backspace() override;
    int heldBack() const override { return int(pending_.size()); }

    // The Omni's own symbol table (prog ref p.57), prosigns included.
    // backspace = true: the console holds everything past the radio's
    // kCushion characters, and those it can take back (Live keys).
    static constexpr Caps kCaps{"Omni keyer", true, false, false, false,
                               5, 63,
                               "+ AR   > SK   = BT   ( KN   < AA   * AS"};

    // Characters the radio may hold at once (of its 20). The radio takes a
    // character out of the buffer the moment it starts keying it (measured
    // 2026-12-18: buffer readings step at each letter's start, gaps match
    // 19 wpm), and the feed loop answers in 60-100 ms, so three is ample
    // even at 40 wpm (an E is 120 ms). It is also what STOP cannot recall:
    // switching the keyer off and on does NOT clear the radio's buffer
    // (on air: six went out after STOP with a cushion of six).
    static constexpr int kCushion = 3;
    // True for a character the Omni's table can send (prog ref p.57).
    static bool sendable(QChar c);
    // Characters the radio has started since the last report: everything
    // handed over before the query, less what it still holds.
    static int startedSince(int handed, int unacked, int inRadio) {
        return std::max(0, handed - unacked - inRadio);
    }
    // A ?C2K reading unchanged this long, with nothing handed over in the
    // meantime, is the radio's empty: the longest character at 5 wpm is
    // about 5 s. Settable so the test need not wait it out.
    void setSettleMs(int ms) { settleMs_ = ms; }
    bool busy() const { return busy_; }

private:
    void poll();
    void onBuffer(int raw);
    void feed(int inRadio);
    void setBusy(bool b);

    RadioController* radio_ = nullptr;
    QQueue<QChar> pending_;
    QTimer* poll_ = nullptr;
    QElapsedTimer asked_;                // when the outstanding ?C2K went out
    bool open_ = false;
    bool busy_ = false;
    bool waiting_ = false;               // a ?C2K is outstanding
    int idle_ = -1;                      // ?C2K value with the buffer empty
    int unacked_ = 0;                    // sent after the outstanding query
    int lastInRadio_ = 0;
    int lastRaw_ = -1;                   // the previous ?C2K reading
    int highRaw_ = 0;                    // readings in a row above idle_
    QElapsedTimer steady_;               // since lastRaw_ changed or a hand-over
    int settleMs_ = 8000;
    int silentPolls_ = 0;                // queries that never came back
    int wpm_ = 20;
    // The internal keyer sends only in CW: in SSB the radio takes the
    // characters and keys nothing, which looked like "sending" with no RF
    // (live-found 2026-12-18 on 3.626 LSB). Unknown until the first report.
    int cwMode_ = -1;                    // -1 unknown, 0 not CW, 1 CW
    // Characters handed to the radio and not yet started, oldest first.
    // When ?C2K shows the radio holding fewer, the ones it took are
    // sounded on the computer sidetone (the radio's own can't be heard
    // over Ethernet).
    QList<QChar> handed_;
    CwSidetone* tone_ = nullptr;
    QString err_;
};

} // namespace ttc
