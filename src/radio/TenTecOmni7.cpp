// SPDX-License-Identifier: GPL-2.0-or-later
#include "radio/TenTecOmni7.h"

#include "radio/RipAudio.h"
#include "radio/TripAudio.h"

#include <QFile>
#include <QDateTime>
#include <QHostAddress>
#include <QSettings>
#include <QTimer>
#include <QUdpSocket>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <QThread>
#include <cstdio>
#include <cstdlib>

namespace ttc {

namespace {

int clampi(int v, int lo, int hi) { return std::clamp(v, lo, hi); }

// The 38 receive-filter presets, *W id 0..37 (doc table, 14 kHz .. 200 Hz).
constexpr int kRxFilt[] = {
    14000, 9000, 8000, 7500, 7000, 6500, 6000, 5500, 5000, 4500,
    4000, 3800, 3600, 3400, 3200, 3000, 2800, 2600, 2500, 2400,
    2200, 2000, 1800, 1600, 1400, 1200, 1000, 900, 800, 700,
    600, 500, 450, 400, 350, 300, 250, 200,
};
constexpr int kRxFiltCount = static_cast<int>(std::size(kRxFilt));

// The 17 sideband TX bandwidth presets, *C1O id 0..16.
constexpr int kTxFilt[] = {
    4000, 3800, 3600, 3400, 3200, 3000, 2800, 2600, 2500, 2400,
    2200, 2000, 1800, 1600, 1400, 1200, 1000,
};
constexpr int kTxFiltCount = static_cast<int>(std::size(kTxFilt));

int nearestIdx(const int* table, int n, int hz) {
    int best = 0;
    for (int i = 1; i < n; ++i)
        if (std::abs(table[i] - hz) < std::abs(table[best] - hz)) best = i;
    return best;
}

// Inverse of SMeterWidget's hamlib TT565 cal table: the Omni reports
// S-units + dB directly, the console's meter wants Orion raw units.
int rawFromDbS9(double db) {
    struct Pt { double raw, dbv; };
    static const Pt cal[] = {
        {10, -48}, {24, -42}, {38, -36}, {47, -30}, {61, -24}, {70, -18},
        {79, -12}, {84, -6},  {94, 0},   {103, 10}, {118, 20}, {134, 30},
        {147, 40}, {161, 50},
    };
    constexpr int n = static_cast<int>(std::size(cal));
    if (db <= cal[0].dbv)     return static_cast<int>(cal[0].raw);
    if (db >= cal[n - 1].dbv) return static_cast<int>(cal[n - 1].raw);
    for (int i = 1; i < n; ++i)
        if (db <= cal[i].dbv) {
            const double f = (db - cal[i - 1].dbv) / (cal[i].dbv - cal[i - 1].dbv);
            return static_cast<int>(cal[i - 1].raw + f * (cal[i].raw - cal[i - 1].raw));
        }
    return static_cast<int>(cal[n - 1].raw);
}

} // namespace

TenTecOmni7::TenTecOmni7(QObject* parent) : RadioController(parent) {
    caps_.name             = "Ten-Tec Omni VII (Omni 8)";
    caps_.bandwidthMinHz   = 200;
    caps_.bandwidthMaxHz   = 14000;
    caps_.bandwidthStepHz  = 0;      // preset ladder, not continuous
    caps_.pbtRangeHz       = 8192;
    caps_.continuousFilter = false;
    caps_.dualReceiver     = false;  // one receiver; B is a TX-split dial
    caps_.needsHwHandshake = true;
    caps_.catTxControls    = false;  // the C1/C2 group answers only in REMOTE
                                     // mode; open() flips this on for udp:
    trace_ = qEnvironmentVariableIsSet("TTC_TRACE");
    serial_.setRawMode(true);
    connect(&serial_, &SerialPort::bytesReceived, this, &TenTecOmni7::onBytes);

    pttKeepalive_ = new QTimer(this);
    pttKeepalive_->setInterval(2000);   // radio drops TX after 5 s of silence
    connect(pttKeepalive_, &QTimer::timeout, this,
            [this] { send(QByteArray("*T\x04", 3) + txD0_); });

    tuneKeyAlive_ = new QTimer(this);
    tuneKeyAlive_->setInterval(2000);   // the radio drops TX after 5 s of silence
    connect(tuneKeyAlive_, &QTimer::timeout, this,
            [this] { sendAudioPort(QByteArray("*T") + keyD1_ + char(0x03)); });

    tunePoll_ = new QTimer(this);
    tunePoll_->setInterval(500);        // as OnePlug: watch the cycle's b1
    connect(tunePoll_, &QTimer::timeout, this, [this] { send("?C2A"); });
    tuneLimit_ = new QTimer(this);
    tuneLimit_->setSingleShot(true);
    tuneLimit_->setInterval(15000);     // a TUNE carrier never outlives 15 s
    connect(tuneLimit_, &QTimer::timeout, this,
            [this] { endRadioTune(QStringLiteral("TUNE: 15 s limit, stopped")); });
}

bool TenTecOmni7::open(const std::string& device) {
    const QString dev = QString::fromStdString(device);
    if (dev.startsWith(QStringLiteral("udp:"))) {
        // One Plug Ethernet (radio booted into REMOTE mode, hold-2 power-on):
        // udp:HOST[:PORT], default CMD port 49152.
        const QString spec = dev.mid(4);
        const int colon = spec.lastIndexOf(':');
        const QString host = colon > 0 ? spec.left(colon) : spec;
        netPort_ = colon > 0 ? quint16(spec.mid(colon + 1).toUInt()) : 49152;
        netAddr_ = QHostAddress(host).toIPv4Address();
        if (!netAddr_ || !netPort_) return false;
        netPass_ = quint16(QSettings().value("radio/netPasscode", 0).toUInt());
        udp_ = new QUdpSocket(this);
        // Symmetric ports: the radio replies TO the CMD port, so we must own
        // it locally — an ephemeral source port gets silence (live-found
        // during bring-up; the One Plug audio streams work the same way).
        // TTC_OMNI_LOCALPORT (tests only): bind another local port, so a fake
        // radio on loopback can own the CMD port beside a running console.
        const quint16 localPort = qEnvironmentVariableIsSet("TTC_OMNI_LOCALPORT")
            ? quint16(qEnvironmentVariableIntValue("TTC_OMNI_LOCALPORT")) : netPort_;
        if (!udp_->bind(QHostAddress::AnyIPv4, localPort)) {
            delete udp_;
            udp_ = nullptr;
            return false;
        }
        connect(udp_, &QUdpSocket::readyRead, this, [this] {
            while (udp_ && udp_->hasPendingDatagrams()) {
                QByteArray d(int(udp_->pendingDatagramSize()), 0);
                udp_->readDatagram(d.data(), d.size());
                onBytes(d);                    // datagrams carry whole frames
            }
        });
        // RX audio over the same wire (RIP) — the radio's speaker audio
        // into the computer, level following the radio's AF volume.
        if (QSettings().value("radio/ripAudio", true).toBool()) {
            rip_ = new RipAudio(this);
            rip_->start(netAddr_, netPort_, netPass_, localPort);
            ripVol_ = QSettings().value("radio/ripVolume", 100).toInt();
            rip_->setVolume(ripVol_);
            rip_->setTap([this](const QByteArray& p, int r) { emit rxAudioPcm(p, r); });
        }
        // SPKR (radio/remoteSpeaker): the operator listens on the radio's
        // own speaker, so the computer's stream stays off.
        const bool spkr = QSettings().value("radio/remoteSpeaker", false).toBool();
        spkr_ = spkr;
        if (spkr && rip_) rip_->setMuted(true, false);
        QTimer::singleShot(0, this, [this] { emit rxAudioViaStream(listeningOnComputer()); });
        // TX audio over Ethernet (TRIP) — created only when explicitly
        // enabled (default OFF); it streams solely while the rig is keyed,
        // driven from setPtt. No streaming happens here.
        if (QSettings().value("radio/tripAudio", false).toBool())
            trip_ = new TripAudio(this);
        caps_.catTxControls = true;    // REMOTE mode: power/mic/proc/tune live
        caps_.radioTune = true;        // TUNE = the radio's own *C2A cycle
        caps_.remoteSpeaker = true;    // SPKR button
        caps_.catCwKeying = true;      // typed CW: *C2K into the internal keyer
        caps_.catCwBuffer = true;      // ?C2K reports its type-ahead buffer
        caps_.catCwControls = true;    // sidetone/QSK/envelope (*C1Q/L/M/C)
        send("?C2F");                  // keyer mode A/B, kept when we enable it
        send("?C1P");                  // tuner in/out, for TUNE's restore
        send("?C1N");                  // transmitter enable, TUNE's gate
        // Remote work: silence the radio's speaker (*C2O, ASCII digit —
        // muted-speaker note in the prog ref says headphones, and therefore
        // the AF chain feeding RIP, are unaffected). The AF slider can then
        // sit healthy-high for 8-bit stream S/N without blasting the shack.
        // radio/muteSpeakerRemote=false opts back into an audible speaker;
        // sent explicitly both ways so toggling the setting takes effect on
        // the next connect.
        send(!spkr && QSettings().value("radio/muteSpeakerRemote", true).toBool()
                 ? QByteArray("*C2O1") : QByteArray("*C2O0"));
        send("?C2O");                  // the SPKR button shows the radio's word
        return true;
    }
    return serial_.open(device, 57600, /*hwHandshake=*/true);
}

void TenTecOmni7::send(const QByteArray& payload) {
    if (trace_) {
        fprintf(stderr, "[omni->]");
        for (char c : payload) fprintf(stderr, " %02x", static_cast<unsigned char>(c));
        fprintf(stderr, "\n");
    }
    if (udp_) {
        QByteArray d;
        d.append(char(netPass_ >> 8));         // 2-byte BE NET PASSCODE
        d.append(char(netPass_ & 0xff));
        d.append(payload);
        d.append('\r');
        udp_->writeDatagram(d, QHostAddress(netAddr_), netPort_);
        return;
    }
    serial_.write(payload + '\r');
}

// ---- tuning / mode / filter -------------------------------------------------

void TenTecOmni7::setFrequencyHz(Rx rx, uint64_t hz) {
    QByteArray p;
    p += (rx == Rx::Main) ? "*A" : "*B";
    const uint32_t f = static_cast<uint32_t>(hz);
    p += char((f >> 24) & 0xff);
    p += char((f >> 16) & 0xff);
    p += char((f >> 8) & 0xff);
    p += char(f & 0xff);
    send(p);
}

void TenTecOmni7::queryFrequency(Rx rx) { send(rx == Rx::Main ? "?A" : "?B"); }

char TenTecOmni7::modeChar(Mode m) {
    switch (m) {                       // Omni numbering (Jupiter-compatible)
        case Mode::AM:  return '0';
        case Mode::USB: return '1';
        case Mode::LSB: return '2';
        case Mode::CWU: return '3';
        case Mode::FM:  return '4';
        case Mode::CWL: return '5';
    }
    return '1';
}

Mode TenTecOmni7::charMode(char c) {
    switch (c) {
        case '0': return Mode::AM;
        case '1': return Mode::USB;
        case '2': return Mode::LSB;
        case '3': return Mode::CWU;
        case '4': return Mode::FM;
        case '5': return Mode::CWL;
        case '6': return Mode::USB;   // FSK: closest console mode
    }
    return Mode::USB;
}

void TenTecOmni7::setMode(Rx rx, Mode m) {
    // *M carries BOTH VFOs at once; first char is VFO A (live-verified —
    // set *M25 and ?RMM still answered LSB for the main).
    (rx == Rx::Main ? modeA_ : modeB_) = m;
    send(QByteArray("*M") + modeChar(modeA_) + modeChar(modeB_));
}

void TenTecOmni7::queryMode(Rx) { send("?M"); }

void TenTecOmni7::setBandwidthHz(Rx rx, int bwHz) {
    if (rx != Rx::Main) return;        // the sub dial has no separate filter
    send(QByteArray("*W") + char(nearestIdx(kRxFilt, kRxFiltCount, bwHz)));
}

void TenTecOmni7::setPbtHz(Rx rx, int pbtHz) {
    if (rx != Rx::Main) return;
    const int v = clampi(pbtHz, -8192, 8192);
    send(QByteArray("*P") + char((v >> 8) & 0xff) + char(v & 0xff));
}

void TenTecOmni7::queryFilter(Rx rx) {
    if (rx != Rx::Main) return;
    send("?W");
    send("?P");
}

// ---- receiver front end -----------------------------------------------------

void TenTecOmni7::setAgc(Rx, char agc) {
    char c = '2';
    switch (agc) {                     // no programmable AGC: 'P' -> medium
        case 'F': c = '3'; break;
        case 'M': case 'P': c = '2'; break;
        case 'S': c = '1'; break;
        case 'O': c = '0'; break;
    }
    send(QByteArray("*G") + c);
}

void TenTecOmni7::queryAgc(Rx) { send("?G"); }

void TenTecOmni7::setRfGain(Rx, int pct) {
    // Doc claims 0 = full gain / 127 = minimum, but the real radio runs the
    // scale the ordinary way up (on-air verified: the doc's inversion made
    // the console slider work backwards). Third doc error on this rig.
    send(QByteArray("*I") + char(clampi(pct, 0, 100) * 127 / 100));
}

void TenTecOmni7::queryRfGain(Rx) { send("?I"); }
void TenTecOmni7::setAttenuator(Rx, int step) {
    send(QByteArray("*J") + char('0' + clampi(step, 0, 3)));
}
void TenTecOmni7::queryAttenuator(Rx) { send("?J"); }
void TenTecOmni7::setPreamp(Rx, bool on) { send(QByteArray("*C1Z") + char(on ? 1 : 0)); }
void TenTecOmni7::queryPreamp(Rx) { send("?C1Z"); }

void TenTecOmni7::sendKTriple() {
    send(QByteArray("*K") + char(nb_) + char(nr_) + char(an_));
}
void TenTecOmni7::setNoiseBlanker(Rx, int l)   { nb_ = clampi(l, 0, 7); sendKTriple(); }
void TenTecOmni7::setNoiseReduction(Rx, int l) { nr_ = clampi(l, 0, 9); sendKTriple(); }
void TenTecOmni7::setAutoNotch(Rx, int l)      { an_ = clampi(l, 0, 9); sendKTriple(); }
void TenTecOmni7::queryDspLevels(Rx) { send("?K"); }

// ---- transmitter ------------------------------------------------------------

void TenTecOmni7::setPtt(bool on) {
    // Over Ethernet with no TX audio stream (WSJT-X / fldigi through the
    // SignaLink, MOX on the radio's own mic): key the way OnePlug does —
    // the *T 04 00 below, on the command port, never keys this radio (0 W
    // on air). setTuneKey's frame carries "audio from the rig itself".
    // With TX audio on (SDR > TX audio (remote) > Microphone/Digital) the
    // same OnePlug key goes out with the "audio from the rig itself" bit
    // (0x08) clear, so the radio takes the TRIP stream instead of its own
    // jacks. The setting is read on every key, so the menu works live.
    if (udp_) {
        const bool tripOn = QSettings().value("radio/tripAudio", false).toBool();
        if (tripOn && !trip_) trip_ = new TripAudio(this);
        if (on) {
            keyD1_ = tripOn ? char(0x04) : char(0x0C);
            setTuneKey(true);
            if (tripOn)
                trip_->start(netAddr_, netPort_,
                             QSettings().value("radio/tripSource").toString());
        } else {
            if (trip_) trip_->stop();          // stop streaming before un-keying
            setTuneKey(false);
            keyD1_ = char(0x0C);
        }
        return;
    }
    pttOn_ = on;
    if (on) {
        // RIP must pause first: its keepalive sends *T with the TX bit clear
        // (would un-key us) and its inbound audio collides with TRIP on the
        // half-duplex link — the cause of transmit stutter/dropouts.
        if (rip_) rip_->pause();
        // When streaming TX audio over Ethernet, key with the 8-bit TRIP
        // compression bit set (d0 bit0) and start the capture stream; the
        // radio then takes its transmit audio from the stream, not the mic.
        txD0_ = trip_ ? char(0x01) : char(0x00);
        send(QByteArray("*T\x04", 3) + txD0_);
        pttKeepalive_->start();        // radio un-keys after 5 s without this
        if (trip_)
            trip_->start(netAddr_, netPort_,
                         QSettings().value("radio/tripSource").toString());
    } else {
        if (trip_) trip_->stop();      // stop streaming before un-keying
        pttKeepalive_->stop();
        txD0_ = char(0x00);
        send(QByteArray("*T") + char(0x00) + char(0x00));
        if (rip_) rip_->resume();      // RX audio back after un-key
    }
}

void TenTecOmni7::setTxPower(int pct)     { send(QByteArray("*C1X") + char(clampi(pct, 0, 100) * 127 / 100)); }
void TenTecOmni7::queryTxPower()          { send("?C1X"); }
// Over Ethernet with TX audio streamed (TRIP), the radio sets the level of
// the streamed audio with its LINE-IN gain (*C1E), not its mic gain — live
// 2026-12-18: the computer mic went silent after FT8 handed back "mic 47,
// line-in 0", and came back with line-in 100 / mic 0. So the MIC slider
// drives line-in there, and shows it.
bool TenTecOmni7::micViaStream() const {
    return udp_ && QSettings().value("radio/tripAudio", false).toBool();
}
void TenTecOmni7::setMicGain(int pct) {
    send(QByteArray(micViaStream() ? "*C1E" : "*C1D") + char(clampi(pct, 0, 100) * 127 / 100));
}
void TenTecOmni7::queryMicGain()          { send(micViaStream() ? "?C1E" : "?C1D"); }
void TenTecOmni7::setSpeechProc(int l)    { send(QByteArray("*C1F") + char(clampi(l, 0, 9) * 127 / 9)); }
void TenTecOmni7::querySpeechProc()       { send("?C1F"); }
void TenTecOmni7::setAuxInputGain(int p)  { send(QByteArray("*C1E") + char(clampi(p, 0, 100) * 127 / 100)); }
void TenTecOmni7::queryAuxInputGain()     { send("?C1E"); }
void TenTecOmni7::setMonitor(int p)       { send(QByteArray("*C1W") + char(clampi(p, 0, 100) * 127 / 100)); }
void TenTecOmni7::setTxFilter(int hz)     { send(QByteArray("*C1O") + char(nearestIdx(kTxFilt, kTxFiltCount, hz))); }
void TenTecOmni7::queryTxFilter()         { send("?C1O"); }
void TenTecOmni7::setTxEq(int db)         { send(QByteArray("*C1I") + char(clampi(db + 20, 0, 40) * 127 / 40)); }
void TenTecOmni7::setTxRolloff(int hz)    { send(QByteArray("*C1J") + char(clampi((hz - 70) / 10, 0, 23))); }
void TenTecOmni7::setAntenna(int sel)     { send(QByteArray("*C1V") + char(clampi(sel, 0, 3))); }
void TenTecOmni7::queryAntenna()          { send("?C1V"); }
void TenTecOmni7::setTunerEnabled(bool o) { tunerIn_ = o ? 1 : 0; send(QByteArray("*C1P") + char(o ? 1 : 0)); }
// ---- Typed CW (REMOTE mode only; prog ref Rev 1.009 pp.46, 48, 57-58) ------
// *C2K <count> <ASCII>: the internal keyer clocks the character out at its
// own speed, weighting and rise/fall, IF it is on (*C2F bit 2). A count equal
// to the last one is ignored by the radio, so each character goes twice
// with the same count: a lost UDP datagram costs nothing, and a duplicate
// is not a second letter.
void TenTecOmni7::sendCwChar(char c) {
    if (!udp_) return;
    const QByteArray cmd = QByteArray("*C2K") + char(++cwCount_) + c;
    if (qEnvironmentVariableIsSet("TTC_CWLOG")) {
        QFile f(qEnvironmentVariable("TTC_CWLOG"));
        if (f.open(QIODevice::Append | QIODevice::Text))
            f.write(QString("             *C2K count=0x%1 char='%2'\n")
                        .arg(cwCount_, 2, 16, QLatin1Char('0')).arg(QLatin1Char(c)).toUtf8());
    }
    send(cmd);
    send(cmd);
}

// *C2F: b0 Curtis mode A, b1 mode B, b2 internal keyer on. The operator's
// A/B choice (read at connect) is kept; mode A if the radio never said.
// Quitting over Ethernet: leave the radio the way another computer, the
// SignaLink or the operator at the front panel expects it. UDP has no
// session to close, but the console's own settings stay in the radio: a
// muted speaker (SPKR dark) made the next program hear nothing.
void TenTecOmni7::leaveRadio() {
    if (!udp_) return;
    if (pttOn_) setPtt(false);                       // never leave it keyed
    if (trip_) trip_->stop();
    if (rip_) rip_->stop();                          // RIP off: *T 00 00
    if (c2f_ >= 0 && (c2f_ & 0x04)) setCwKeyerEnabled(false);
    send("*C2O0");                                   // the radio's speaker on
    // UDP is fire-and-forget and the process is about to vanish: say it
    // all once more after a moment, and give the datagrams time to leave.
    QThread::msleep(250);
    sendAudioPort(QByteArray("*T\x00\x00", 4));   // RIP off, again
    send("*C2O0");
    QThread::msleep(250);
    std::fprintf(stderr, "[omni] leaving the radio: speaker on, RIP and keyer off\n");
}

void TenTecOmni7::setCwKeyerEnabled(bool on) {
    if (!udp_) return;
    int ab = c2f_ >= 0 ? (c2f_ & 0x03) : 0;
    if (ab == 0 || ab == 0x03) ab = 0x01;
    c2f_ = ab | (on ? 0x04 : 0);
    send(QByteArray("*C2F") + char(c2f_));
}

// *C2L: 5..63 wpm, sent as wpm * 127 / 63.
void TenTecOmni7::setCwKeyerSpeed(int wpm) {
    if (!udp_) return;
    send(QByteArray("*C2L") + char(clampi(wpm, 5, 63) * 127 / 63));
}

void TenTecOmni7::queryCwBuffer() { if (udp_) send("?C2K"); }

// RADIO — CW panel (prog ref Rev 1.009 quick list p.12, envelope p.30).
// Sidetone volume *C1Q 0..0x7f; sidetone pitch *C1L in 10 Hz steps
// (0..1270 Hz); QSK delay *C1M 0 = full break-in .. 0x7f ~ 1 s; rise/fall
// *C1C 0..7 = 3..10 ms.
void TenTecOmni7::setCwSidetoneVol(int pct) {
    if (udp_) send(QByteArray("*C1Q") + char(clampi(pct, 0, 100) * 127 / 100));
}
void TenTecOmni7::setCwSidetonePitch(int hz) {
    if (udp_) send(QByteArray("*C1L") + char(clampi((hz + 5) / 10, 30, 120)));
}
void TenTecOmni7::setCwQskDelay(int val) {
    if (udp_) send(QByteArray("*C1M") + char(clampi(val, 0, 100) * 127 / 100));
}
void TenTecOmni7::setCwAttackDecay(int ms) {
    if (udp_) send(QByteArray("*C1C") + char(clampi(ms, 3, 10) - 3));
}
void TenTecOmni7::queryCw() {
    if (!udp_) return;
    send("?C1Q");
    send("?C1L");
    send("?C1M");
    send("?C1C");
    send("?C2L");
    send("?C2G");
    send("?C2F");
}
void TenTecOmni7::queryCwPitch() { if (udp_) send("?C1L"); }

void TenTecOmni7::startTune()             { send("*C2A"); }
void TenTecOmni7::queryTuner()            { send("?C2A"); }

// SPKR: the radio's own speaker (*C2O0) with the computer's RIP stream off,
// or the computer's stream with the speaker muted (*C2O1, ASCII digit as the
// connect-time mute has always sent it). Read back with ?C2O.
void TenTecOmni7::setRadioSpeaker(bool on) {
    if (!udp_) return;
    send(on ? QByteArray("*C2O0") : QByteArray("*C2O1"));
    if (rip_) rip_->setMuted(on, pttOn_);
    spkr_ = on;
    emit rxAudioViaStream(listeningOnComputer());
    send("?C2O");
    // The A slider follows what is heard: show the new source's level.
    if (listeningOnComputer()) emit afVolumeReported(Rx::Main, ripVol_);
    else send("?U");
}

// TUNE carrier key over Ethernet, as Ten-Tec OnePlug keys: *T <d1> <d0> sent
// three times to the radio's AUDIO port (CMD + 2). d1 = 0x0C: transmit (4) +
// audio from the rig itself, no TRIP stream (8), RIP bit clear; d0 = 3.
// Key-up *T 00 03. The earlier *T 04 00 to the command port never keyed the
// radio (0 W, live). RIP is paused first: its keepalive (*T 01 02 on the same
// port) would un-key us. The carrier itself comes from the mode the console
// set (FM) at the drive it set (*C1X = the TUNE watts).
void TenTecOmni7::sendAudioPort(const QByteArray& payload) {
    if (trace_) {
        fprintf(stderr, "[omni->audio]");
        for (char c : payload) fprintf(stderr, " %02x", static_cast<unsigned char>(c));
        fprintf(stderr, "\n");
    }
    QByteArray d;
    d.append(char(netPass_ >> 8));
    d.append(char(netPass_ & 0xff));
    d.append(payload);
    d.append('\r');
    for (int i = 0; i < 3; ++i)                // OnePlug sends each *T 3 times
        udp_->writeDatagram(d, QHostAddress(netAddr_), quint16(netPort_ + 2));
}

void TenTecOmni7::setTuneKey(bool on) {
    if (!udp_) { setPtt(on); return; }
    if (on) {
        if (rip_) rip_->pause();
        pttOn_ = true;
        sendAudioPort(QByteArray("*T") + keyD1_ + char(0x03));
        tuneKeyAlive_->start();
    } else {
        tuneKeyAlive_->stop();
        sendAudioPort(QByteArray("*T\x00\x03", 4));
        send(QByteArray("*T\x00\x00", 4));   // key-up on the command port too
        pttOn_ = false;
        if (rip_) rip_->resume();
    }
}

// ---- TUNE: the radio's own front-panel TUNE (live-proven 2026-12-17) --------
// As Ten-Tec OnePlug (Main.frm cmdTune_Click) and the programmer's reference:
// *C2A starts the radio's tune cycle, *C2A again stops it; ?C2A answers
// "C2A <b>": b0 tuner enabled, b1 tuning, b2 tuned. The radio makes the CW
// carrier itself at its own tune power (~15 W; no command sets it), so the
// console changes no mode or drive and sends no *T. The tuner is taken out
// first (*C1P 0) for a plain carrier and put back afterwards. *C2A is sent to
// stop ONLY when the last reply showed b1: a stop sent to an idle radio would
// start a new cycle. The old FM + *T carrier gave 0 W on this radio.
void TenTecOmni7::setRadioTune(bool on) {
    if (!on) { endRadioTune(QString()); return; }
    if (tuneCycle_ || !udp_) return;
    if (trace_)
        fprintf(stderr, "[omni] TUNE start: mode A=%c B=%c (0 AM 1 USB 2 LSB 3 CWU 4 FM 5 CWL) tuner(C1P)=%d "
                        "txEnable(C1N)=%d ptt=%d\n", modeChar(modeA_), modeChar(modeB_),
                tunerIn_, txEnable_, int(pttOn_));
    // OnePlug's cmdTune_Click gates, and nothing else (no mode handling):
    // the transmitter must be enabled (C1N bit 0) and not already keyed.
    if (txEnable_ == 0) {
        send("?C1N");
        emit radioTuneEnded(QStringLiteral("TUNE refused: the radio's transmitter "
                                           "is disabled (Transmit Enable, C1N = 0)"));
        return;
    }
    if (pttOn_) {
        emit radioTuneEnded(QStringLiteral("TUNE refused: un-key first "
                                           "(as OnePlug: no TUNE while transmitting)"));
        return;
    }
    tuneCycle_ = true;
    tuneSeenTuning_ = false;
    tuneBits_ = -1;
    tuneStopSentMs_ = -1;
    tunerRestore_ = (tunerIn_ == 1);
    if (tunerIn_ != 0) send(QByteArray("*C1P") + char(0));   // tuner out
    send("*C2A");                                             // radio's TUNE
    send("?C2A");
    tunePoll_->start();
    tuneLimit_->start();
}

void TenTecOmni7::onTuneBits(int bits) {
    tuneBits_ = bits;
    const bool tuning = (bits & 0x02) != 0;
    if (!tuneCycle_) {
        // Our stop crossed a silent spell and the cycle still runs: stop it
        // once more (only within 30 s of the stop we owed it).
        if (tuning && tuneStopSentMs_ >= 0
            && QDateTime::currentMSecsSinceEpoch() - tuneStopSentMs_ < 30000) {
            send("*C2A");
            tuneStopSentMs_ = -1;
        }
        return;
    }
    if (tuning) { tuneSeenTuning_ = true; return; }
    if (tuneSeenTuning_)                       // the radio ended it itself
        endRadioTune(QStringLiteral("TUNE: the radio ended the tune"));
}

void TenTecOmni7::endRadioTune(const QString& why) {
    if (!tuneCycle_) return;
    tuneCycle_ = false;
    tunePoll_->stop();
    tuneLimit_->stop();
    if (tuneBits_ >= 0 && (tuneBits_ & 0x02)) {
        send("*C2A");                          // radio is tuning: stop it
        tuneStopSentMs_ = -1;
    } else if (tuneBits_ < 0) {
        tuneStopSentMs_ = QDateTime::currentMSecsSinceEpoch();   // never heard
    }
    if (tunerRestore_) send(QByteArray("*C1P") + char(1));   // tuner back in
    tunerRestore_ = false;
    send("?C2A");                              // read the state back
    send("?C1P");
    emit radioTuneEnded(why.isEmpty()
        ? (tuneSeenTuning_ ? QStringLiteral("TUNE: stopped")
                           : QStringLiteral("TUNE: stopped (the radio never reported tuning)"))
        : why);
}

void TenTecOmni7::queryTxAudio() {
    send("?C1D");
    send("?C1F");
    send("?C1O");
    send("?C1W");
}

// ---- audio / VFO plumbing ---------------------------------------------------

void TenTecOmni7::setAfVolume(Rx rx, int pct) {
    if (rx != Rx::Main) return;        // single receiver
    // Over Ethernet, A is the volume of what is being heard: the computer's
    // RIP playback (the radio's AF does not change the RIP level — operator,
    // 2026-12-17), or the radio's AF when SPKR has the speaker on.
    if (listeningOnComputer()) {
        ripVol_ = clampi(pct, 0, 100);
        rip_->setVolume(ripVol_);
        if (ripVol_ > 0)               // a MUTE (0) is not the level to keep
            QSettings().setValue("radio/ripVolume", ripVol_);
        return;
    }
    send(QByteArray("*U") + char(clampi(pct, 0, 100) * 127 / 100));
}

void TenTecOmni7::queryAfVolume(Rx rx) {
    if (rx != Rx::Main) return;
    if (listeningOnComputer()) emit afVolumeReported(Rx::Main, ripVol_);
    else send("?U");
}

void TenTecOmni7::setRipVolume(int pct) {
    if (rip_) rip_->setVolume(pct);
}

void TenTecOmni7::setVfoAssignment(char, char, char tx) {
    // The Omni has no VFO matrix — just a split flag (TX on B).
    send(QByteArray("*N") + char(tx == 'B' ? 1 : 0));
    emit vfoAssignmentReported('A', 'B', tx == 'B' ? 'B' : 'A');
}

void TenTecOmni7::queryVfoAssignment() { send("?N"); }
void TenTecOmni7::querySMeter() { send("?S"); }

// ---- response parsing -------------------------------------------------------

// Expected payload length (bytes between the prefix and the CR) for fixed-
// size binary responses; -1 = ASCII, read to CR; -2 = unknown prefix.
static int payloadLen(const QByteArray& b) {
    switch (b[0]) {
        case 'A': case 'B': return 4;
        case 'M': case 'P': return 2;
        case 'W': case 'G': case 'J': case 'N':
        case 'H': case 'I': case 'U': return 1;
        case 'K': case 'L': return 3;
        case 'V': case '@': case 'X': return -1;
        case 'Z': return -1;           // error echo: 0-1 ASCII chars
        case 'S':
            if (b.size() < 2) return -3;               // need the next byte
            return (static_cast<unsigned char>(b[1]) & 0x80) ? 2 : -1;
        case 'C': {
            if (b.size() < 3) return -3;
            const char grp = b[1], ltr = b[2];
            int n = 1;
            if (grp == '1' && ltr == 'T') n = 2;
            if (grp == '1' && ltr == 'X') n = 3;
            return 2 + n;              // group+letter chars count toward payload
        }
        default: return -2;
    }
}

void TenTecOmni7::onBytes(const QByteArray& chunk) {
    buf_ += chunk;
    for (;;) {
        if (buf_.isEmpty()) return;
        const int len = payloadLen(buf_);
        if (len == -3) return;                          // need more bytes to decide
        if (len == -2) { buf_.remove(0, 1); continue; } // resync byte-by-byte
        int end;                                        // index of the CR
        if (len == -1) {
            end = buf_.indexOf('\r');
            if (end < 0) return;
        } else {
            if (buf_.size() < 1 + len + 1) return;      // prefix + payload + CR
            end = 1 + len;
            if (buf_[end] != '\r') {                    // framing slip: resync
                buf_.remove(0, 1);
                continue;
            }
        }
        const QByteArray msg = buf_.left(end);
        buf_.remove(0, end + 1);
        if (!msg.isEmpty()) handleMsg(msg);
    }
}

void TenTecOmni7::handleMsg(const QByteArray& m) {
    if (trace_) {
        fprintf(stderr, "[omni<-]");
        for (char c : m) fprintf(stderr, " %02x", static_cast<unsigned char>(c));
        fprintf(stderr, "\n");
    }
    const auto u8 = [&](int i) { return static_cast<int>(static_cast<unsigned char>(m[i])); };
    switch (m[0]) {
        case 'A': case 'B': {
            if (m.size() < 5) return;
            const uint64_t hz = (uint64_t(u8(1)) << 24) | (u8(2) << 16)
                              | (u8(3) << 8) | u8(4);
            emit frequencyReported(m[0] == 'A' ? Rx::Main : Rx::Sub, hz);
            return;
        }
        case 'M':
            if (m.size() < 3) return;
            modeA_ = charMode(m[1]);                     // first char = VFO A
            modeB_ = charMode(m[2]);
            emit modeReported(Rx::Main, modeA_);
            emit modeReported(Rx::Sub, modeB_);
            return;
        case 'W':
            if (m.size() < 2) return;
            if (u8(1) < kRxFiltCount)
                emit bandwidthReported(Rx::Main, kRxFilt[u8(1)]);
            return;
        case 'P': {
            if (m.size() < 3) return;
            const int v = static_cast<int16_t>((u8(1) << 8) | u8(2));
            emit pbtReported(Rx::Main, v);
            return;
        }
        case 'G': {
            if (m.size() < 2) return;
            char a = 'M';
            switch (m[1]) { case '0': a = 'O'; break; case '1': a = 'S'; break;
                            case '2': a = 'M'; break; case '3': a = 'F'; break; }
            emit agcReported(Rx::Main, a);
            return;
        }
        case 'J':
            if (m.size() < 2) return;
            emit attenReported(Rx::Main, clampi(m[1] - '0', 0, 3));
            return;
        case 'I':
            if (m.size() < 2) return;
            emit rfGainReported(Rx::Main, u8(1) * 100 / 127);
            return;
        case 'U':
            if (m.size() < 2) return;
            if (listeningOnComputer()) return;   // A is the computer's level
            emit afVolumeReported(Rx::Main, u8(1) * 100 / 127);
            return;
        case 'K':
            if (m.size() < 4) return;
            nb_ = u8(1); nr_ = u8(2); an_ = u8(3);
            emit nbReported(Rx::Main, nb_);
            emit nrReported(Rx::Main, nr_);
            emit autoNotchReported(Rx::Main, an_);
            return;
        case 'N':
            if (m.size() < 2) return;
            emit vfoAssignmentReported('A', 'B', m[1] ? 'B' : 'A');
            return;
        case 'S': {
            if (m.size() >= 2 && (u8(1) & 0x80)) {       // transmit: fwd/refl watts
                const double fwd = u8(1) & 0x7f, refl = m.size() >= 3 ? u8(2) : 0;
                double swr = 1.0;
                if (fwd > 0 && refl > 0 && refl < fwd) {
                    const double rho = std::sqrt(refl / fwd);
                    swr = (1 + rho) / (1 - rho);
                }
                emit txMeterReported(fwd, refl, swr);
            } else if (m.size() >= 5) {                  // receive: "SABCD" ASCII
                const int sUnits = (m[1] - '0') * 10 + (m[2] - '0');
                const int dbOver = (m[3] - '0') * 10 + (m[4] - '0');
                const double dbS9 = (sUnits - 9) * 6.0 + dbOver;
                emit sMeterReported(rawFromDbS9(dbS9), 0);
            }
            return;
        }
        case 'C': {                                      // REMOTE-mode extras
            if (m.size() < 4) return;
            const QByteArray key = m.left(3);
            if (key == "C1X") emit txPowerReported(u8(3) * 100 / 127);
            else if (key == "C1D") { if (!micViaStream()) emit micGainReported(u8(3) * 100 / 127); }
            else if (key == "C1F") emit speechProcReported(u8(3) * 9 / 127);
            else if (key == "C1E") {
                emit auxInputGainReported(u8(3) * 100 / 127);
                if (micViaStream()) emit micGainReported(u8(3) * 100 / 127);
            }
            else if (key == "C1W") emit monitorReported(u8(3) * 100 / 127);
            else if (key == "C1O") { if (u8(3) < kTxFiltCount) emit txFilterReported(kTxFilt[u8(3)]); }
            else if (key == "C1I") emit txEqReported(u8(3) * 40 / 127 - 20);
            else if (key == "C1J") emit txRolloffReported(70 + clampi(u8(3), 0, 23) * 10);
            else if (key == "C1Z") emit preampReported(Rx::Main, m[3] != 0);
            else if (key == "C1V") {
                // doc shows ASCII-digit examples but binary in the field
                // table — accept either encoding.
                int v = static_cast<unsigned char>(m[3]);
                if (v >= '0' && v <= '3') v -= '0';
                if (v >= 0 && v <= 3) emit antennaReported(v);
            }
            else if (key == "C1N") txEnable_ = u8(3) & 0x01;   // as OnePlug
            else if (key == "C2O") {               // speaker mute, ASCII or binary
                int v = u8(3);
                if (v == '0' || v == '1') v -= '0';
                if (v == 0 || v == 1) emit radioSpeakerReported(v == 0);
            }
            else if (key == "C1P") {
                int v = u8(3);                     // binary, or an ASCII digit
                if (v == '0' || v == '1') v -= '0';
                if (v == 0 || v == 1) tunerIn_ = v;
            }
            else if (key == "C2K" || key == "CWK")    // the doc spells it both ways
                emit cwBufferReported(u8(3));
            else if (key == "C2F") {
                c2f_ = u8(3) & 0x07;
                emit cwKeyerEnabledReported(c2f_ & 0x04);
            }
            else if (key == "C2L") emit cwKeyerSpeedReported(u8(3) * 63 / 127);
            else if (key == "C2G") emit cwKeyerWeightReported(u8(3) * 50 / 127);
            else if (key == "C1Q") emit cwSidetoneVolReported(u8(3) * 100 / 127);
            else if (key == "C1L") emit cwSidetonePitchReported(u8(3) * 10);
            else if (key == "C1M") emit cwQskDelayReported(u8(3) * 100 / 127);
            else if (key == "C1C") emit cwAttackDecayReported(clampi(u8(3), 0, 7) + 3);
            else if (key == "C2A") {
                if (tunerIn_ < 0) tunerIn_ = u8(3) & 0x01;
                emit tunerReported(u8(3) & 0x01);
                onTuneBits(u8(3));
            }
            return;
        }
        default:
            return;                                      // V/X/@/Z etc: informational
    }
}

} // namespace ttc
