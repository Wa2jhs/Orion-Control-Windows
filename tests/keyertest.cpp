// SPDX-License-Identifier: GPL-2.0-or-later
// OrionKeyer against a stub radio: proves the queue and the pacing
// without keying anything. The pacing IS the safety mechanism (the real
// radio buffers and *TU cannot abort), so it deserves a test that runs
// on every build rather than an on-air trial.
#include "cw/CwSidetone.h"
#include "cw/OmniKeyer.h"
#include "cw/OrionKeyer.h"
#include "radio/RadioController.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>

using namespace ttc;

namespace {

class StubRadio : public RadioController {
public:
    StubRadio() { caps_.catCwKeying = true; }
    const CapabilityProfile& caps() const override { return caps_; }
    bool connected() const override { return true; }
    bool open(const std::string&) override { return true; }

    void sendCwChar(char c) override {
        chars.push_back(c);
        atMs.push_back(clock.isValid() ? clock.elapsed() : 0);
    }
    void setCwKeyerEnabled(bool on) override { keyerOn = on; }
    void setCwKeyerSpeed(int wpm) override { speed = wpm; }
    void setPtt(bool on) override { ptt = on; }

    CapabilityProfile caps_;
    std::vector<char> chars;
    std::vector<qint64> atMs;
    QElapsedTimer clock;
    bool keyerOn = false, ptt = false;
    int speed = 0;
};

// The Omni: a 16-slot type-ahead buffer that keys one character every
// charMs and answers ?C2K a few ms later, either as free slots (the
// reference's worked example) or as characters waiting (its table).
class OmniStub : public RadioController {
public:
    explicit OmniStub(bool slotsFree) : slotsFree_(slotsFree) {
        caps_.catCwKeying = true;
        caps_.catCwBuffer = true;
        drain.setInterval(charMs);
        QObject::connect(&drain, &QTimer::timeout, [this] {
            if (!buf.empty()) { keyed.push_back(buf.front()); buf.erase(buf.begin()); }
        });
        drain.start();
    }
    const CapabilityProfile& caps() const override { return caps_; }
    bool connected() const override { return true; }
    bool open(const std::string&) override { return true; }
    void sendCwChar(char c) override {
        if (int(buf.size()) >= 16) { ++overflow; return; }
        buf.push_back(c);
        maxHeld = std::max(maxHeld, int(buf.size()));
    }
    void setCwKeyerEnabled(bool on) override { keyerOn = on; ++keyerToggles; }
    void setCwKeyerSpeed(int wpm) override { speed = wpm; }
    void queryCwBuffer() override {
        const int n = int(buf.size());
        int v = slotsFree_ ? 16 - n : n;
        if (glitch) { v += glitch; glitch = 0; }   // one stray reading
        QTimer::singleShot(5, [this, v] { emit cwBufferReported(v); });
    }
    CapabilityProfile caps_;
    QTimer drain;
    int charMs = 40;
    std::vector<char> buf, keyed;
    int maxHeld = 0, overflow = 0, speed = 0, keyerToggles = 0, glitch = 0;
    bool keyerOn = false;
    bool slotsFree_;
};

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("  %-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

// Drive the event loop for ms so the release timer actually fires.
void pump(int ms) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // The model is the RADIO'S MEASURED behaviour, not textbook Morse:
    // char gap kCharGapUnits (~4.2) instead of 3, plus kCmdOverheadMs.
    // Modelling the textbook 3 units is what silently dropped macro text.
    const double U = 60.0;                       // 20 wpm: 60 ms per unit
    const double G = OrionKeyer::kCharGapUnits;
    const int    O = OrionKeyer::kCmdOverheadMs;
    std::printf("character timing at 20 wpm (60 ms/unit, gap %.1f units,"
                " +%d ms)\n", G, O);
    check(OrionKeyer::charMs('E', 20) == int((1 + G) * U) + O,
          "E is one dit plus the rig's real gap and overhead");
    check(OrionKeyer::charMs('O', 20) == int((11 + G) * U) + O,
          "O is three dahs, two in-char gaps, then the same");
    check(OrionKeyer::charMs('e', 20) == OrionKeyer::charMs('E', 20),
          "lowercase times the same as upper");
    check(OrionKeyer::charMs('E', 40) == int((1 + G) * U / 2) + O,
          "halving the unit does NOT halve it — the overhead is fixed");
    // The rig already emits its gap after the word's last letter, so a
    // space only makes up the rest of a 7-unit word gap.
    check(OrionKeyer::charMs(' ', 20) == int((7.0 - G) * U),
          "a space adds only the REMAINDER of the word gap");
    check(OrionKeyer::charMs(' ', 20) < int(4 * U),
          "which is less than a full word gap (that made words sound long)");
    check(OrionKeyer::charMs('#', 20) == 0,   "unsendable character is 0 ms");
    std::printf("      (E %d ms, O %d ms, space %d ms)\n",
                OrionKeyer::charMs('E', 20), OrionKeyer::charMs('O', 20),
                OrionKeyer::charMs(' ', 20));

    {
        std::printf("\na whole word is handed over as one burst\n");
        StubRadio r; OrionKeyer k(&r);
        check(k.open(), "open() succeeds on a CAT-keying radio");
        check(r.keyerOn, "open() enables the radio's internal keyer");
        k.setSpeed(20);
        r.clock.start();
        k.send("PARIS IS A WORD");
        pump(60);
        // THE invariant. Metering letter-by-letter let the rig's queue run
        // dry between characters and it restarted each time — heard as
        // "5 n n m i". A word must arrive complete so the rig's own keyer
        // owns the spacing inside it.
        std::string first(r.chars.begin(), r.chars.end());
        check(first == "PARIS", "the first WHOLE word goes out immediately");
        std::printf("      (rig received \"%s\" within 60 ms)\n",
                    first.c_str());
        check(r.atMs.size() >= 5 && r.atMs[4] - r.atMs[0] < 40,
              "and as one burst, not spread over the air time");
        pump(1200);
        check(std::string(r.chars.begin(), r.chars.end()) == "PARIS",
              "the NEXT word waits — it is not dumped too");
    }
    {
        std::printf("\na word gap is real time, not just bookkeeping\n");
        StubRadio r; OrionKeyer k(&r);
        k.open(); k.setSpeed(20);
        r.clock.start();
        k.send("E E");
        pump(2000);
        check(r.chars.size() == 2, "the space itself is never sent to the rig");
        const qint64 gap = r.atMs.size() > 1 ? r.atMs[1] - r.atMs[0] : 0;
        check(gap >= OrionKeyer::charMs('E', 20),
              "the second word waits for a real word gap");
        std::printf("      (gap %lld ms; E %d + word-gap remainder %d)\n",
                    static_cast<long long>(gap), OrionKeyer::charMs('E', 20),
                    OrionKeyer::charMs(' ', 20));
    }
    {
        std::printf("\nstop() is the abort the radio itself cannot do\n");
        StubRadio r; OrionKeyer k(&r);
        k.open(); k.setSpeed(20);
        k.send("PARIS PARIS");
        pump(50);
        k.stop();
        const size_t sent = r.chars.size();
        pump(1200);
        check(r.chars.size() == sent,
              "nothing further is committed after stop()");
        // The abort budget is the buffer depth: whatever the radio already
        // holds still goes out, because *TU cannot flush it.
        check(sent <= 5, "only the word already handed over had left");
        std::printf("      (%zu of 10 characters had left)\n", sent);
    }
    {
        std::printf("\nbackspace edits the queue, but is not promised\n");
        check(!OrionKeyer::kCaps.backspace,
              "caps do NOT claim backspace (the burst outruns it)");
        StubRadio r; OrionKeyer k(&r);
        k.open(); k.setSpeed(20);
        // Long enough that the tail is still queued behind the cushion.
        k.send("PARIS PARIS PARIS PARIS X");
        pump(30);
        k.backspace();               // drop the trailing X, still queued
        pump(9000);
        std::string got(r.chars.begin(), r.chars.end());
        check(got.find('X') == std::string::npos,
              "a character still queued is dropped by backspace");
        std::printf("      (sent \"%s\")\n", got.c_str());
    }
    {
        std::printf("\nrefusals and plumbing\n");
        StubRadio r; r.caps_.catCwKeying = false;
        OrionKeyer k(&r);
        check(!k.open(), "refuses a radio that cannot key over CAT");
        check(k.lastError().contains("cannot key"), "and says why");

        StubRadio r2; OrionKeyer k2(&r2);
        k2.open();
        k2.setSpeed(99);
        check(r2.speed == 60, "speed clamps to the radio's 10-60 range");
        k2.tune(true);  check(r2.ptt, "tune() keys a steady carrier");
        k2.tune(false); check(!r2.ptt, "and drops it");
        k2.send("~~~");
        pump(60);
        check(r2.chars.empty(), "unsendable characters are dropped, not keyed");
        // The rig's own table (prg guide p34): * AA, + AR, $ SK, ^ KN.
        for (char ps : {'*', '+', '$', '^'})
            check(OrionKeyer::charMs(QChar(ps), 20) > 0,
                  ps == '*' ? "prosign * (AA) is sendable"
                  : ps == '+' ? "prosign + (AR) is sendable"
                  : ps == '$' ? "prosign $ (SK) is sendable"
                              : "prosign ^ (KN) is sendable");
        check(OrionKeyer::charMs('$', 20) > OrionKeyer::charMs('+', 20),
              "SK (6 elements) outlasts AR (5)");

        // sendProsign: the rig has no merge command, so the four in its
        // own table become ONE character and the rest fall back to two.
        StubRadio r3; OrionKeyer k3(&r3);
        k3.open(); k3.setSpeed(20);
        k3.sendProsign('A', 'R'); pump(1200);
        check(std::string(r3.chars.begin(), r3.chars.end()) == "+",
              "AR becomes the rig's single '+' character");
        r3.chars.clear();
        k3.sendProsign('S', 'K'); pump(1200);
        check(std::string(r3.chars.begin(), r3.chars.end()) == "$",
              "SK becomes '$'");
        r3.chars.clear();
        k3.sendProsign('K', 'N'); pump(1200);
        check(std::string(r3.chars.begin(), r3.chars.end()) == "^",
              "KN becomes '^'");
        r3.chars.clear();
        k3.sendProsign('S', 'N'); pump(2000);
        check(std::string(r3.chars.begin(), r3.chars.end()) == "SN",
              "SN has no rig character, so falls back to two letters");
        k2.close();
        check(!r2.keyerOn, "close() puts the internal keyer back off");
    }

    for (bool slotsFree : {true, false}) {
        std::printf("\nOmniKeyer, ?C2K counting %s:\n",
                    slotsFree ? "free slots" : "characters waiting");
        OmniStub r(slotsFree);
        OmniKeyer k(&r);
        check(k.open(), "open() succeeds on an Omni over Ethernet");
        check(r.keyerOn, "open() turns the internal keyer on");
        k.setSpeed(30);
        check(r.speed == 30, "speed reaches the radio");
        pump(100);                                   // calibrate while idle
        const std::string msg = "CQ CQ DE N8EM N8EM K";
        k.send(QString::fromStdString(msg));
        pump(2500);
        check(std::string(r.keyed.begin(), r.keyed.end()) == msg,
              "every character keyed, in order, spaces included");
        check(r.maxHeld <= OmniKeyer::kCushion,
              "the radio never holds more than the cushion");
        check(r.overflow == 0, "the 16-slot buffer never overflows");

        r.keyed.clear();
        k.sendProsign('S', 'K'); k.sendProsign('K', 'N'); k.sendProsign('A', 'R');
        k.sendProsign('B', 'K');
        pump(600);
        check(std::string(r.keyed.begin(), r.keyed.end()) == ">(+BK",
              "SK KN AR use the Omni's symbols, BK falls back to letters");

        r.keyed.clear();
        r.drain.setInterval(200);                    // slow: build a backlog
        k.send(QStringLiteral("THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG"));
        pump(500);
        k.stop();
        const size_t handed = r.keyed.size() + r.buf.size();
        pump(400);
        check(handed <= size_t(OmniKeyer::kCushion + 3),
              "STOP: no more than the cushion was ever handed over");
        check(r.keyed.size() + r.buf.size() == handed,
              "STOP: nothing further is handed over after it");
        k.send(QStringLiteral("~#"));                // nothing sendable
        pump(100);
        check(r.keyed.size() + r.buf.size() == handed,
              "characters off the Omni's table are dropped, not sent");
        k.close();
        check(!r.keyerOn, "close() puts the internal keyer back off");
    }

    {
        // Live keys: the console keeps all but kCushion letters, and those
        // it can take back; the ones in the radio it cannot.
        std::printf("\nOmniKeyer, Live keys backspace:\n");
        OmniStub r(true);
        r.drain.setInterval(300);                    // slow: letters wait
        OmniKeyer k(&r);
        k.open();
        pump(100);
        check(OmniKeyer::kCaps.backspace, "caps claim backspace (Live keys on)");
        k.send(QStringLiteral("ABCDEFG"));
        pump(100);
        const int held = k.heldBack();
        check(held == 7 - OmniKeyer::kCushion,
              "heldBack() = what has not gone to the radio");
        for (int i = 0; i < held; ++i) k.backspace();
        check(k.heldBack() == 0, "backspace takes those back");
        k.backspace();                               // one already in the radio
        pump(2000);
        check(std::string(r.keyed.begin(), r.keyed.end()) == "ABC",
              "only the letters in the radio are sent");
        k.close();
    }

    {
        std::printf("\nOmniKeyer, a stray ?C2K reading:\n");
        OmniStub r(true);
        OmniKeyer k(&r);
        k.setSettleMs(600);
        k.open();
        pump(100);                                   // calibrate: 16 = empty
        r.glitch = 1;                                // the radio says 17, once
        k.send(QStringLiteral("N8EM"));
        pump(800);
        check(std::string(r.keyed.begin(), r.keyed.end()) == "N8EM",
              "one reading above empty is not adopted as the new empty");
        check(!k.busy(), "...so the send finishes instead of waiting forever");

        // The phantom case itself, as the live console had it: empty
        // believed one higher than it is. The steady reading corrects it.
        OmniStub r2(true);
        OmniKeyer k2(&r2);
        k2.setSettleMs(600);
        k2.open();
        r2.glitch = 1;                               // calibrates on 17
        pump(100);
        k2.send(QStringLiteral("CQ"));
        pump(1500);
        check(std::string(r2.keyed.begin(), r2.keyed.end()) == "CQ",
              "a wrong empty still keys everything");
        check(!k2.busy(), "a reading that stays put is taken as the real empty");
        k2.close();
        k.close();
    }

    {
        std::printf("\ncomputer sidetone for the Omni:\n");
        const int rate = 24000, wpm = 20;
        const double unitSamples = 1.2 / wpm * rate;     // 1440
        qint64 total = 0;
        for (QChar c : QStringLiteral("PARIS "))
            total += CwSidetone::render(c, wpm, 600, rate, 0.5).size() / 2;
        check(std::llabs(total - qint64(50 * unitSamples)) <= 6,
              "PARIS plus its word gap is exactly 50 units");
        const QByteArray e = CwSidetone::render(QLatin1Char('E'), wpm, 600, rate, 0.5);
        check(e.size() / 2 == qint64(4 * unitSamples),
              "E is one dit and a three-unit letter gap");
        check(CwSidetone::render(QLatin1Char('~'), wpm, 600, rate, 0.5).isEmpty(),
              "a character off the table makes no sound");
        check(CwSidetone::pattern(QLatin1Char('>')) == "...-.-"
                  && CwSidetone::pattern(QLatin1Char('(')) == "-.--.",
              "SK and KN sound as the radio sends them");
        int peak = 0;
        for (int i = 0; i + 1 < e.size(); i += 2)
            peak = std::max(peak, std::abs(int(qint16(quint8(e[i]) | (quint8(e[i + 1]) << 8)))));
        check(peak > 15000 && peak < 17000, "the level follows the gain (0.5 of full scale)");
        const int first = std::abs(int(qint16(quint8(e[0]) | (quint8(e[1]) << 8))));
        check(first < 200, "the tone starts from silence (no click)");
        check(OmniKeyer::startedSince(6, 2, 3) == 1,
              "one started: six handed, two after the query, three still held");
        check(OmniKeyer::startedSince(4, 4, 0) == 0,
              "nothing counts as started before the radio has heard of it");
    }

    std::printf("\n%s\n", failures ? "FAILURES" : "all passed");
    return failures ? 1 : 0;
}
