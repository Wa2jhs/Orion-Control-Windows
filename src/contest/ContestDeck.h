// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QTimer>
#include <QWidget>
#include <functional>
#include "ui/TuningBar.h"

#include "contest/ContestDb.h"
#include "contest/ContestEngine.h"

class QDialog;
class QHBoxLayout;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QShortcut;
class QSpinBox;
class QTableWidget;

namespace ttc {

class CtyLookup;
class CwWindow;
class PracticeEngine;
class QrzLookup;
class MultWindow;
class OnlineScore;
class QtcDialog;
class RotorLink;
class SntpCheck;

// The contest deck: the strip that replaces the WATERFALL while contest
// mode is on (the operator's sketch, 2026-09-05). The spectrum above it
// is the band map; this is everything the hands touch per QSO:
//
//   [ CW READ ] [ SUPER CHECK          ] [ CW TYPE ]
//              [ N1MM-style entry+Fkeys ]
//
// Keys are deliberately chord-free: F1–F11 macros (right-click a key to
// edit it), F12 = WIPE always, Enter = ESM, Esc = stop keying, ←/→ walk
// the panadapter spots while the call box is empty, PgUp/PgDn = speed.
// The heavier screens (log grid, setup/resume, Cabrillo, statistics)
// live in the contest manager window behind one button.
class ContestDeck : public QWidget {
    Q_OBJECT
public:
    ContestDeck(ContestDb* db, const CtyLookup* cty, CwWindow* cw,
                RotorLink* rotor, QrzLookup* qrz = nullptr,
                QWidget* parent = nullptr);

    void setRig(qint64 hz, const QString& adifMode);
    void setMasterScp(const QSet<QString>& scp) { scp_ = scp; }
    // Phone contests: {VK1}..{VK4} macros play DVR slots through these.
    // play returns false when nothing went out (slot not recorded) so
    // the ESM beats stay honest.
    void setVoiceKeyer(std::function<bool(int)> play,
                       std::function<void()> stop);
    // RTTY contests (2026-11-13): every keyed message goes out as ONE
    // RTTY over through the console's own modem (the main window's
    // rttySend: PTT up, the text, the queue drains, PTT down) instead of
    // the CW keyer; stop = Esc. The deck still owns nothing.
    void setRttyKeyer(std::function<void(const QString&)> send,
                      std::function<void()> stop);
    // ↑/↓ anywhere in contest mode: keying speed (CW contests only).
    void nudgeSpeed(int delta);
    // The call frame: knob-tuned onto a spotted station, its call shows
    // beside CALL and Space (empty box) grabs it. Empty call = no spot
    // near the dial.
    void setNearbySpot(const QString& call, char cls, qint64 hz);
    bool scpHas(const QString& call) const { return scp_.contains(call); }
    bool openContestId(qint64 id);
    bool contestActive() const { return contestId_ >= 0; }
    qint64 currentContestId() const { return contestId_; }
    void closeContest();             // the open contest was deleted

    // Contest coloring for a spot: 'M' new mult, 'N' new, 'W' worked/
    // dupe, 'Z' zero points. 0 = leave the normal colors. hz picks the
    // band the spot LIVES on (the cross-band spot table's whole point);
    // 0 = the band under the dial.
    char classifySpot(const QString& call, qint64 hz = 0) const;
    // "CW" / "SSB" / "MIXED" — the running contest's mode category, for
    // the spot-feed mode fence. Empty when no contest is open.
    // The second receiver (VFO B) for the SUB line: polled once a second.
    void setVfoBSource(std::function<qint64()> hz) { vfoB_ = std::move(hz); }
    // SO2V (2026-10-28): run on A, hunt with B from the keyboard. While
    // the SO2V button is lit AND RUN is lit, ←/→ walk VFO B through the
    // spots and the landing goes to the SUB line; in S&P the arrows walk
    // A as always. The main window owns the ears, the B reader and the
    // transmitter moves — the deck only says what it wants.
    bool running() const { return runMode_; }
    bool rttyContest() const;        // the open contest keys RTTY
    bool so2vOn() const { return so2v_; }
    // Never in an RTTY contest: the second receiver has no RTTY reader,
    // so a walk on B lands nowhere useful (live-found, WAE RTTY: SO2V
    // still lit from the CW weekend, "the arrows are not working").
    bool arrowsWalkB() const { return so2v_ && runMode_ && !rttyContest(); }
    // A B-walk landing: the spot's call into the SUB box, classified.
    void setSubCall(const QString& call, qint64 hz);
    // Take the SUB line's call: pounce (SO2V) or hand it to A. False
    // when SUB holds nothing loggable.
    bool takeSub();
    void pounceKey();                    // Ctrl+S: pounce, with the refusals said
    // The pounce in progress (TX on B): logNow logs at B's frequency and
    // setRig judges abandonment against B, not the run dial.
    bool pounceOn() const { return pounceOn_; }
    QString contestModeCategory() const {
        return def_ ? def_->modeCategory : QString();
    }

public slots:
    void appendRead(const QString& text);   // decoded CW rides in here
    // The RTTY modem's print, in the same pane — shown only while an RTTY
    // contest is open (and then the CW readers' text is dropped instead).
    void appendRttyRead(const QString& text);
    // The CW deck's readouts, in the CW READ title row (2026-11-07):
    // the reader's speed and the measured tone, green within 10 Hz of
    // the CW pitch; the 0-BEAT button beside them.
    void setRxWpm(int wpm);
    void setRxPitch(double hz);             // < 0 = no tone
    void setTuning(const ttc::TuningModel::Reading& r);   // the 0-beat bar
    void appendSubRead(const QString& text); // VFO B's reader (SO2V strip)
    // Spot click / arrow landing / Space grab. hz anchors the call at
    // the frequency it lives on (QSY-abandon detection); 0 = the dial.
    void prefillCall(const QString& call, qint64 hz = 0);

signals:
    void zeroBeatRequested();               // the 0-BEAT button
    void walkSpots(int dir);                // ←/→ on an empty call box
    void openManagerRequested();            // "Contest log…"
    // A TYPED, unworked call abandoned by turning the knob — parked as
    // a local spot at the frequency it was heard on (N1MM's "QSYing
    // wipes the call and spots it in the bandmap").
    void callParked(const QString& call, qint64 hz);
    // Spot button: send the entered call up to the cluster.
    void spotDxRequested(const QString& call, qint64 hz);
    // SUB line: the operator found a station on VFO B and wants to work
    // it — swap A/B so the transmitter goes there, then the call lands in
    // the main entry.
    void subTakeRequested(const QString& call);
    // SO2V: the button flipped (ears, B reader, B shown on the pan).
    void so2vChanged(bool on);
    // SO2V pounce: put the TRANSMITTER on B (A untouched, no swap) — the
    // call is already in the main entry, anchored at B. pounceDone says
    // the QSO logged or was wiped: TX back to A, CQ resumes.
    void subPounceRequested(const QString& call);
    void pounceDone();
    // Phone contests: Space in the entry is the console's MOX toggle, as
    // everywhere else (operator, 2026-10-23: he speaks, hands on the
    // keyboard). CW keeps N1MM's Space = prefill + jump to the exchange.
    void pttToggleRequested();
    // SP/LP pressed: the rotor was told to go to azDeg for this call —
    // the rose follows (live-found 2026-10-23: it kept showing the
    // previous call and its red line while the antenna went elsewhere).
    void rotorAimed(double azDeg, double distKm, const QString& label);

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void buildUi();
    void openContest(qint64 id);
    void rebuildEntryFields();
    void refreshAll();
    void enterPressed();                    // ESM
    void execPlan(const QList<EsmAct>& plan, bool updateOnly);
    void updateEsmHint();
    void logNow();
    void wipe();                            // F12
    // Cursor to the field that needs COPY: first empty required field,
    // else the first non-RST field. Space once dumped the operator into
    // the preset 59 box and his age landed there — AGE stayed empty and
    // Enter refused all afternoon (the JI2MED trace).
    void focusExchange();
    void flashRefusal(QLineEdit* field, const QString& msg);
    void keyFkey(int idx0);
    void editFkey(int idx0);                // right-click editor
    QString fkeySpec(int key) const;        // override -> def fallback
    void applyFkeyLabels();
    void onCallEdited();
    void autoFillExch();             // QRZ zone -> the ZONE field
    void verifyExch();               // amber-flag a zone that mismatches
    void historyPrefill();                  // space in the call box
    void refreshScp();
    void keyText(const QString& text);
    void stopEverything();           // Esc: dump keyer/voice, kill auto-CQ
    // PRACTICE mode (Morse-Runner-in-the-deck). While on, keyText routes
    // to the simulator (the transmitter NEVER keys), logNow verifies
    // against the sim's truth (contest.db is NEVER written), spots and
    // QRZ lookups are fenced off. The four isolation guarantees live at
    // those choke points — keep them there.
    void setPractice(bool on);
    bool practiceOn() const;
    void practiceVerdict();          // practice-mode logNow
    CQsoValues collectValues() const;
    // True heading: QRZ grid > call-history grid > entity centre, and
    // the label SAYS which one is on screen (the "rose stuck at 228°"
    // evening was an unlabeled centroid, not a bug).
    void updateHeading();
    void refreshRotorLbl();          // "ROT 245°" / "ROT 245° → 120°"
    void requestQrz(const QString& call);
    QString currentBand() const;
    QString modeNow() const;         // rig mode as the contest mode
    // CW or RTTY: Enter can send, Space is a text key. Otherwise phone.
    bool keyedContest() const;
    QString rstPreset() const;       // "599" CW, "59" phone
    void trace(const QString& line);
    void backupNow(const QString& why);   // contest.db -> contest-backups/
    // Delete a logged QSO from the deck (right-click a LAST QSOs row, or
    // Ctrl+D for the newest) — one confirm, no manager window. In
    // practice it removes from the drill's own list.
    void deleteQsoAt(int newestFirstIdx);
    void postScoreIfDue();
    void refreshSub();
    QString histValueFor(const HistoryRow& h, const QString& col) const;

    ContestDb* db_;
    const CtyLookup* cty_;
    CwWindow* cw_;
    RotorLink* rotor_;
    QrzLookup* qrz_ = nullptr;
    QHash<QString, QString> qrzGrid_;    // call -> grid (hits only)
    QHash<QString, int> qrzCqz_;         // call -> QRZ CQ zone (explicit/derived)
    QHash<QString, int> qrzItuz_;        // call -> QRZ ITU zone
    QSet<QString> qrzAsked_;             // in flight / answered — don't re-ask
    QTimer qrzTimer_;                    // debounce while typing

    qint64 contestId_ = -1;
    const ContestDef* def_ = nullptr;
    ContestRow row_;
    ContestContext ctx_;
    QList<ContestQso> qsos_;
    QList<CQsoValues> values_;
    ScoreBreakdown sb_;
    QSet<QString> scp_;
    bool runMode_ = true;
    bool esmOn_ = true;
    bool myCallSent_ = false, exchSent_ = false;
    bool callFromSpot_ = false;      // box filled by walk/click, untouched
    QString confirmPending_;         // no-country call awaiting 2nd Enter
    bool exchAutoLock_ = false;      // operator overtyped an auto-fill
    int  expectedCqz_ = 0, expectedItuz_ = 0;  // QRZ zones for the call
    bool callUnverified_ = false;              // mark is "?": not in master/log/history
    QString askedCall_;                        // call we already keyed "CALL?" for
    int  histCqz_ = 0;                         // zone he sent in a past CQ WW log
    double myLat_ = 0, myLon_ = 0;
    int hdg_ = -1;
    double hdgKm_ = -1.0;            // distance to the heading's place

    qint64 rigHz_ = 0;
    QString rigMode_ = "CW";

    // Pop-out panes: CW READ, CW TYPE and LAST QSOs each carry a ⧉
    // button — the pane floats as its own window to size and park
    // anywhere; closing it returns it to the deck. State + geometry
    // persist (contest/float/*).
    struct PaneSlot {
        QWidget* pane = nullptr;
        QString title;
        QDialog* fly = nullptr;
        std::function<void(QWidget*)> reinsert;
        bool allowed = true;         // phone hides the CW panes
    };
    QHash<QString, PaneSlot> panes_;
    void addPopout(const QString& key, const QString& title,
                   QWidget* pane, QHBoxLayout* headerRow,
                   std::function<void(QWidget*)> reinsert);
    void floatPane(const QString& key);
    void unfloatPane(const QString& key, bool saveGeom);
    void applyPaneVisibility();

    // widgets
    QWidget* readPane_ = nullptr;    // CW READ column (hidden on phone)
    QWidget* typeTop_ = nullptr;     // CW TYPE box (hidden on phone)
    QWidget* logPane_ = nullptr;     // LAST QSOs wrapper
    QPlainTextEdit* read_ = nullptr;
    QLabel* rxInfo_ = nullptr;           // "nn WPM · nnn Hz" (score line)
    QPushButton* zbBtn_ = nullptr;
    QTimer* rxTimer_ = nullptr;          // the 500 ms tone presenter
    QList<double> rxPitches_;            // last ~1.2 s of measurements
    int rxWpm_ = 0;
    double rxPitch_ = -1.0;
    ttc::TuningBar* tuneBar_ = nullptr;              // what is shown
    QWidget* scpRow_ = nullptr;
    QLabel* title_ = nullptr;
    QLabel* score_ = nullptr;
    QLabel* clock_ = nullptr;
    QPushButton* runBtn_ = nullptr;
    QPushButton* spBtn_ = nullptr;
    QPushButton* autoBtn_ = nullptr;     // AUTO CQ toggle
    QSpinBox* autoSecs_ = nullptr;       // seconds between CQ starts
    QTimer autoCqTimer_;
    bool autoPaused_ = false;            // typing pauses; log/wipe resumes
    QLabel* frameLbl_ = nullptr;         // knob-tune call frame
    QString frameCall_;
    qint64 frameHz_ = 0;
    // Where the call in the box was ACQUIRED (typed, grabbed, landed).
    // Rolling >1 kHz from here means abandoned: typed calls park,
    // spot-sourced calls just clear (their spot is already on the map).
    qint64 anchorHz_ = 0;
    QSpinBox* wpm_ = nullptr;
    QLineEdit* call_ = nullptr;
    QLabel* callMark_ = nullptr;         // N1MM's ✓ / ? at the call box's right end
    void setCallMark(const QString& mark, const QString& color);
    QLineEdit* rstS_ = nullptr;
    QLabel* sentNr_ = nullptr;
    QWidget* fieldsBox_ = nullptr;
    QList<QPair<ExchCol, QLineEdit*>> edits_;
    QLabel* dupe_ = nullptr;
    QLabel* info_ = nullptr;
    QLabel* hint_ = nullptr;
    QLabel* hdgLbl_ = nullptr;
    QLabel* hdgSrcLbl_ = nullptr;        // "HDG · QRZ" / "hist" / "cty ctr"
    QLabel* rotLbl_ = nullptr;           // the antenna's actual heading
    QPushButton* fk_[12] = {};
    QLineEdit* type_ = nullptr;
    QLabel* sent_ = nullptr;
    QTableWidget* lastLog_ = nullptr;    // the last few QSOs, always on
    QLabel* status_ = nullptr;
    QPushButton* qtcBtn_ = nullptr;      // WAE only
    QtcDialog* qtc_ = nullptr;           // lazy
    // Never lose a contact: a complete entry (call + his number) that is
    // about to be wiped or replaced by another station asks first.
    bool guardUnlogged();            // true = it logged/handled, caller stops
    QString prevCall_;
    bool wipeQuiet_ = false, guarding_ = false;
    void ensureQtc();                    // build it (WAE RTTY: at the first print)
    bool entryReady() const;             // call + his number are in the entry
    std::function<bool(int)> playVk_;    // 0-based DVR slot; false = silent
    std::function<void()> stopVoice_;
    std::function<void(const QString&)> rttySend_;
    std::function<void()> rttyStop_;
    QLabel* readTitle_ = nullptr;        // "CW READ …" / "RTTY READ …"
    QLabel* typeTitle_ = nullptr;
    QPushButton* esmBtn_ = nullptr;      // Enter-sends-message toggle
    QPushButton* pracBtn_ = nullptr;     // PRACTICE toggle (amber when on)
    PracticeEngine* practice_ = nullptr;
    // The drill's own throwaway log while PRACTICE is on: score line,
    // rates, LAST QSOs and MULTS read it instead of contest.db, and it is
    // dropped when practice ends. contest.db is never written.
    QList<ContestQso> pracQsos_;
    QList<QShortcut*> shortcuts_;
    // Robustness pieces (2026-10-22): mult grid, timed backups, clock
    // check, online score, the SUB (VFO B) line.
    MultWindow* multWin_ = nullptr;
    QTimer backupTimer_;
    SntpCheck* sntp_ = nullptr;
    QTimer sntpTimer_;
    qint64 clockOffMs_ = 0;
    bool clockKnown_ = false;
    OnlineScore* cos_ = nullptr;
    QPushButton* cosBtn_ = nullptr;
    QTimer cosTimer_;
    qint64 cosLastTotal_ = -1;
    int cosLastQsos_ = -1;
    std::function<qint64()> vfoB_;
    QLineEdit* subCall_ = nullptr;
    QLabel* subInfo_ = nullptr;
    QLabel* subHint_ = nullptr;          // the Ctrl+S / Ctrl+R line under SUB
    void refreshSubHint();
    QPushButton* so2vBtn_ = nullptr;
    QLabel* subRead_ = nullptr;          // B's decoded CW, last few dozen chars
    QString subReadBuf_;
    bool so2v_ = false;
    bool pounceOn_ = false;
    qint64 pounceHz_ = 0;
    QTimer clockTimer_;
};

} // namespace ttc
