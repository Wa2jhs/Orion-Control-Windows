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

    // The Omni's own symbol table (prog ref p.57), prosigns included.
    static constexpr Caps kCaps{"Omni keyer", false, false, false, false,
                               5, 63,
                               "+ AR   > SK   = BT   ( KN   < AA   * AS"};

    // Characters the radio may hold at once (of its 16). At 25 wpm that is
    // ~2-3 s of overhang after STOP, and ~6x the feed loop's latency of
    // cushion against running dry between letters.
    static constexpr int kCushion = 6;
    // True for a character the Omni's table can send (prog ref p.57).
    static bool sendable(QChar c);
    // Characters the radio has started since the last report: everything
    // handed over before the query, less what it still holds.
    static int startedSince(int handed, int unacked, int inRadio) {
        return std::max(0, handed - unacked - inRadio);
    }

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
