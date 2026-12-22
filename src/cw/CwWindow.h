// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDialog>
#include <QString>

#include "cw/CwMacros.h"
#include "ui/TuningBar.h"

class QLineEdit;
class QLabel;
class QSpinBox;
class QPushButton;
class QCheckBox;
class QComboBox;
class QSlider;
class QGroupBox;
class QUdpSocket;
class QPlainTextEdit;
class QAbstractButton;

namespace ttc {

class CwKeyer;
class QsoContext;
class RadioController;

// CW sending window (the CWX idea): type-ahead line, twelve F-key macros,
// speed control synced both ways with the WinKeyer pot, TUNE and STOP.
// The paddle always wins — the keyer halts buffered sending in hardware
// the instant it's touched, and we just clear the display.
//
// Macros are written in plain language — "[his call] DE [my call] UR RST
// [rst sent]" — see cw/CwMacros.h; the fields come from the shared
// QsoContext, so the call and report you type in the LOG window are what
// F-keys send, and vice versa. F1-F12 key them from the keyboard while
// this window has focus; right-click a button to edit label and text.
// Stored as "label|text" in cw/fkey/F1..F12 (the old cw/mem1..4 texts are
// migrated on first run, and their %mc / %c spellings still expand).
//
// While the keyer is open the window also serves the cwdaemon UDP protocol
// (default 127.0.0.1:6789): plain text = send, ESC-4 = abort, ESC-2<n> =
// speed. Point cqrlog's CW interface at cwdaemon and both programs can key
// through the one WinKeyer, console arbitrating — same single-master
// pattern as rig control on :4532.
class CwWindow : public QDialog {
    Q_OBJECT
public:
    explicit CwWindow(RadioController* radio = nullptr,
                      QWidget* parent = nullptr);

    void setMyCall(const QString& call)  { myCall_ = call; }
    // The shared current-QSO record (log/QsoContext): the DX box mirrors
    // its call both ways, and the macros read every other field from it.
    void setContext(QsoContext* ctx);
    // Arms the %c macro AND shows the call in the DX box, so every click
    // path (spot, decode pane, skimmer) is visible and correctable.
    void setHisCall(const QString& call);
    void openKeyer();                    // connect + handshake (idempotent)
    bool keyerOpen() const;              // holds the serial port right now?
    // The live backend, for the WinKeyer control panel. Null before the
    // first open; may be an OrionKeyer, so callers must qobject_cast.
    CwKeyer* keyer() const { return keyer_; }

    // Contest-window keying: the cwdaemon rails (txImminent, lazy keyer
    // open, cwdaemon prosign convention) without the UDP hop — and, like
    // that path, fully working while this window stays closed. Anything
    // less re-creates the old "F-keys silent until the CW window is up"
    // trap from the external-logger days.
    void keyExternal(const QString& text);
    void stopKeying();                   // dump buffer, key up NOW
    void setSpeedWpm(int wpm);           // clamps to the keyer's range
    int  speedWpm() const;

    // The CW deck (cw/CwDeck, 2026-11-02) is a second front end on this
    // window's keyer, decoder settings and rig controls — it must never
    // grow a keyer of its own (two owners of one serial port). These are
    // the hooks it drives; the window stays the single master.
    // Typed text with the plain-language fields expanded; returns the
    // name of an empty field the text asked for (nothing keyed), or "".
    QString sendTyped(const QString& text);
    void streamChars(const QString& chars);  // live keys: raw, no expansion
    int unsendChars(int n);                  // live keys: backspace; returns
                                             // how many were already sent
    enum class Toggle { Engine, Som, Deep, RadioSrc, Nr, Live, Word };
    QAbstractButton* toggle(Toggle t) const; // the window's own check box
    enum class RigCtl { Vol, Pitch, Qsk, Rise, Keyer };
    QSlider* rigSlider(RigCtl c) const;      // the window's own slider
    QString rigKeyerText() const;            // "rig keyer: off · 29 wpm"
    bool rigCwAvailable() const;
    void setTune(bool on);                   // the TUNE button, from outside
    void editFkey(int i);                    // the F-key editor dialog

public slots:
    void appendRx(const QString& text);  // decoded CW from the SDR reader
    void setRxWpm(int wpm);
    void setTuning(const ttc::TuningModel::Reading& r);   // the 0-beat bar
    void setRxPitch(double hz);          // fldigi-equivalent audio pitch

    // The radio's own CW settings, arriving from the CAT poll. Each one
    // moves its slider without echoing a set back down the link.
    void showRigSidetoneVol(int pct);
    void showRigSidetonePitch(int hz);
    void showRigQskDelay(int val);
    void showRigAttackDecay(int ms);
    void showRigKeyerSpeed(int wpm);     // the RADIO's keyer, read-only —
    void showRigKeyerWeight(int pct);    // the WinKeyer owns our speed
    void showRigKeyerEnabled(bool on);
    void setRigCwAvailable(bool on);     // gray out on a radio without them
    // Re-read the keyer choice (Station setup just changed it). Applying
    // only on the next window open was a trap: the operator selects the
    // radio's keyer, nothing changes, and there is no way to tell why.
    void reloadKeyer();

signals:
    // True while the window is visible with RX decode checked — gates the
    // IQ-side decoder so it costs nothing when the window is closed.
    void rxDecodeWanted(bool on);
    void rxSourceChanged(bool radioAudio);  // RADIO src box toggled
    // The operator just asked the keyer to make RF (send/tune/macro/
    // cwdaemon) — the TX monitor can drop SDR gain BEFORE the first
    // element instead of reacting to its overload.
    void txImminent();
    void rxNrChanged(bool on);              // RNNoise toggle (RADIO source)
    void zeroBeatRequested();               // 0-BEAT button (Z lives here now)
    // Double-click on a callsign-shaped token in the decode pane: the
    // fldigi move — copy says who they are, one gesture logs them.
    void callDoubleClicked(const QString& call);
    // A hand-typed DX call is finished: it rides the same rails as a
    // clicked one (cqrlog New QSO prefill). Fires when the operator leaves
    // the box, presses Enter, or spends %c on the air — never per
    // keystroke, and never twice for the same call.
    void hisCallEntered(const QString& call);
    // Decode-engine adjustments changed (engine, som, deep, attack, decay).
    void rxDecodeConfigChanged(bool eng, bool som, bool deep, int atk,
                               int dcy);
    // Noise squelch changed (fldigi metric gate, 0..40 on the SQL slider).
    void rxSquelchChanged(int sql);
    // Radio-side CW settings the operator dragged. Throttled — the CAT
    // link is shared with the poll rotation, so a drag must not flood it.
    void rigSidetoneVolChanged(int pct);
    void rigSidetonePitchChanged(int hz);
    void rigQskDelayChanged(int val);
    void rigAttackDecayChanged(int ms);
    void rigKeyerSpeedChanged(int wpm);      // the RADIO's keyer (*CS)
    // Keying speed moved (spin, pot, cwdaemon, deck) — mirrors follow.
    void speedChanged(int wpm);
    void rigKeyerTextChanged(const QString& line);
    void rigCwAvailableChanged(bool on);
    // LOG button / Enter in an RST box: log the shared QsoContext as it
    // stands (the main window owns the log and the fan-out).
    void logRequested();

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* ev) override;  // rx_ dbl-click

private:
    // The fields an F-key macro can spend, read fresh at every press.
    CwMacroFields macroFields() const;
    QString substitute(QString t) const;    // plain-language fields
    QString sendText(const QString& t);     // returns the empty field name
    QString gapAfterBusy(QString out);      // word gap after a send still going
    void editMemory(int i);
    void migrateFkeys();                    // CW1-4 texts -> F1-F12, ONCE
    QString fkeySpec(int i) const;          // "label|text", i = 0..7
    void applyFkeyButton(int i);            // face + tooltip from the spec
    void updateStatus(const QString& s = QString());
    void tintDxCall();                   // amber until it looks like a call
    void announceHisCall();              // hand a typed call to cqrlog, once
    void sendDaemonText(const QString& t);  // cwdaemon prosign convention
    void updateRigKeyerLine();           // "rig keyer: off · 29 wpm · wt 119"
    // Backend selection. Which engine is live is a TX-safety
    // question, not a preference: see applyKeyerChoice().
    QString resolveKeyerKind() const;
    void applyKeyerChoice();
    void wireKeyer();
    void applyKeyerCaps();

    CwKeyer* keyer_ = nullptr;      // WinKeyer, Orion keyer, or none
    QString keyerKind_;             // "winkeyer" | "radio" | "none"
    RadioController* radio_ = nullptr;
    QUdpSocket* daemon_ = nullptr;       // cwdaemon-protocol server
    QUdpSocket* feed_ = nullptr;         // decode-text feed (localhost UDP)
    quint16 feedPort_ = 2336;            // cw/feedPort — Not1MM dock listens
    quint16 feedPort2_ = 2337;           // cw/feedPort2 — cqrlog reader; 0 = off
    QLineEdit* line_ = nullptr;
    QLineEdit* dxCall_ = nullptr;        // the station being worked (%c)
    QLineEdit* rstS_ = nullptr;          // report given / taken, shared
    QLineEdit* rstR_ = nullptr;          //   with LOG and the CW deck
    QLabel* status_ = nullptr;
    QLabel* sentView_ = nullptr;         // what's queued/sent this over
    QSpinBox* wpm_ = nullptr;
    QsoContext* ctx_ = nullptr;          // shared with the LOG window
    bool ctxEcho_ = false;               // applying ctx -> don't write back
    static constexpr int kFkeys = 12;
    QPushButton* mem_[kFkeys] = {};      // F1..F12
    QPushButton* tuneBtn_ = nullptr;
    QCheckBox* live_ = nullptr;          // stream keystrokes as typed
    QCheckBox* word_ = nullptr;          // space bar releases each word
    QCheckBox* fldEng_ = nullptr;        // fldigi decode engine on/off
    QCheckBox* som_ = nullptr;           // fuzzy character matching
    QCheckBox* deep_ = nullptr;          // weak-signal narrow filter
    QCheckBox* radioSrc_ = nullptr;      // decode from SignaLink audio
    QCheckBox* nr_ = nullptr;            // RNNoise ahead of the decoder
    QComboBox* atk_ = nullptr;           // tracker attack speed
    QComboBox* dcy_ = nullptr;           // tracker decay speed
    QSlider*   sql_ = nullptr;           // noise squelch (metric gate)
    QPlainTextEdit* rx_ = nullptr;       // decoded-CW readout
    QCheckBox* rxOn_ = nullptr;
    QLabel* rxWpm_ = nullptr;
    ttc::TuningBar* tuneBar_ = nullptr;
    int rxWpmVal_ = 0;
    double rxPitchVal_ = -1.0;
    void updateRxInfo();                 // compose "18 WPM · 547 Hz"
    // The radio's own CW settings over CAT (Orion *CV/*CT/*CQ/*CD). Rig-
    // side, so they apply with the WinKeyer doing the keying.
    QGroupBox* rigBox_    = nullptr;
    QSlider* rigVol_      = nullptr;     QLabel* rigVolVal_   = nullptr;
    QSlider* rigPitch_    = nullptr;     QLabel* rigPitchVal_ = nullptr;
    QSlider* rigQsk_      = nullptr;     QLabel* rigQskVal_   = nullptr;
    QSlider* rigRise_     = nullptr;     QLabel* rigRiseVal_  = nullptr;
    QSlider* rigSpeed_    = nullptr;     QLabel* rigSpeedVal_ = nullptr;
    QLabel*  rigKeyer_    = nullptr;     // the radio's keyer, read-only
    int rigKeyerWpm_ = 0, rigKeyerWt_ = 0, rigKeyerOn_ = -1;

    QString myCall_, hisCall_;
    QString pushedCall_;                 // last call handed to cqrlog
    int prevLen_ = 0;                    // live-mode: chars already streamed
    QString lastLive_;                   // live-mode: the line as streamed
    bool keyerBusy_ = false;             // the keyer is still sending
    bool lastEndedGap_ = true;           // the last send ended in a space
};

} // namespace ttc
