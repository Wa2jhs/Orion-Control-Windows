// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QByteArray>
#include <QChar>
#include <QObject>
#include <QString>

namespace ttc {

class PcmSink;

// A sidetone made on the computer, for a radio whose own sidetone cannot
// reach the operator: the Omni VII over Ethernet mutes its speaker and
// sends no receive audio while it transmits, so typed CW went out with
// nothing to hear but a delayed KiwiSDR (operator, 2026-12-18).
//
// It does not time anything itself. OmniKeyer calls play() for a character
// when the radio's type-ahead buffer shows the radio has started it, so the
// tone follows the radio's keying one poll behind (~60-100 ms), not the
// operator's typing.
class CwSidetone : public QObject {
    Q_OBJECT
public:
    explicit CwSidetone(QObject* parent = nullptr);
    ~CwSidetone() override;

    void setWpm(int wpm) { wpm_ = wpm; }
    void setPitch(int hz) { if (hz >= 200 && hz <= 1500) hz_ = hz; }
    void play(QChar c);                  // queue one character's tone
    void flush();                        // STOP: silence now

    // One character as s16 mono PCM at rateHz: the elements with 5 ms
    // raised-cosine edges, then the 3-unit letter gap; a space is the
    // remaining 4 units of a 7-unit word gap. Empty for a character
    // outside the table. Public and static so it is testable.
    static QByteArray render(QChar c, int wpm, int hz, int rateHz, double gain);
    // The element pattern ('.' and '-') for a character the Omni sends.
    static QString pattern(QChar c);

private:
    bool ensureOpen();

    PcmSink* sink_ = nullptr;
    QString dev_;
    int wpm_ = 20;
    int hz_ = 600;
};

} // namespace ttc
