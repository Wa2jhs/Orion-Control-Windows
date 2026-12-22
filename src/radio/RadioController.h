// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QString>
#include <cstdint>
#include <string>

namespace ttc {

enum class Rx { Main, Sub };

enum class Mode { USB, LSB, CWU, CWL, AM, FM };

// What a given radio can actually do. Drives UI gating and how the
// panadapter passband-drag gesture is quantized.
struct CapabilityProfile {
    std::string name;
    int   bandwidthMinHz   = 100;
    int   bandwidthMaxHz   = 6000;
    int   bandwidthStepHz  = 1;      // Orion: 1 (continuous). Omni VII: preset ladder.
    int   pbtRangeHz       = 8000;   // ± range
    bool  continuousFilter = true;   // false => snap width to a preset table
    bool  dualReceiver     = true;
    bool  needsHwHandshake = false;  // Omni VII serial requires RTS/CTS
    bool  catTxControls    = true;   // power/mic/proc/txbw/tune over CAT.
                                     // Omni VII: only in REMOTE (Ethernet).
    bool  catCwControls    = false;  // CW & keyer group (sidetone level/pitch,
                                     // QSK delay, envelope). Orion only.
    bool  catCwKeying      = false;  // can key CW over CAT ("/c"). Orion v3.
                                     // Omni VII over Ethernet (*C2K).
    bool  catCwBuffer      = false;  // the radio reports its CW type-ahead
                                     // buffer (queryCwBuffer). Omni VII.
    bool  remoteSpeaker    = false;  // SPKR: radio speaker vs the computer's
                                     // stream (Omni VII over Ethernet, *C2O)
    bool  radioTune        = false;  // TUNE = the radio's own front-panel
                                     // TUNE cycle (setRadioTune). Omni VII
                                     // over Ethernet (*C2A).
};

// Radio-agnostic control surface + report signals. Drivers override what
// their radio supports; the default implementations are no-ops so a driver
// with a smaller CAT surface (Omni VII in RADIO mode) simply ignores the
// rest. MainWindow and the rigctld server talk only to this class.
class RadioController : public QObject {
    Q_OBJECT
public:
    explicit RadioController(QObject* parent = nullptr) : QObject(parent) {}

    virtual const CapabilityProfile& caps() const = 0;
    virtual bool connected() const = 0;
    virtual bool open(const std::string& device) = 0;
    // Why open() last failed, in words fit for the status bar; empty when
    // the driver has nothing more specific than "it failed".
    virtual QString lastError() const { return {}; }
    // The console is quitting: put back what it changed in the radio for
    // its own use, so the next program (or the front panel) finds the
    // radio as it expects. Default: nothing to put back.
    virtual void leaveRadio() {}

    // Tuning / mode / receive filter.
    virtual void setFrequencyHz(Rx, uint64_t) {}
    virtual void setMode(Rx, Mode) {}
    virtual void setPassband(Rx, int /*loEdgeHz*/, int /*hiEdgeHz*/) {}
    virtual void setBandwidthHz(Rx, int) {}
    virtual void setPbtHz(Rx, int) {}
    virtual void queryFrequency(Rx) {}
    virtual void queryFilter(Rx) {}
    virtual void queryMode(Rx) {}

    // Receiver front end / DSP.
    virtual void setAgc(Rx, char /*F M S P O*/) {}
    virtual void setAgcThreshold(Rx, double /*uV*/) {}
    virtual void setAgcHang(Rx, double /*sec*/) {}
    virtual void setAgcDecay(Rx, int) {}
    virtual void setRfGain(Rx, int /*0-100*/) {}
    virtual void setAttenuator(Rx, int /*0-3*/) {}
    virtual void setPreamp(Rx, bool) {}
    virtual void setNoiseReduction(Rx, int) {}
    virtual void setNoiseBlanker(Rx, int) {}
    virtual void setAutoNotch(Rx, int) {}
    virtual void setHardwareNb(Rx, bool) {}
    virtual void setNotchCenter(Rx, int) {}
    virtual void setNotchWidth(Rx, int) {}
    virtual void setNotchEngaged(Rx, bool) {}
    virtual void setSaf(Rx, bool) {}
    virtual void queryAgc(Rx) {}
    virtual void queryAgcThreshold(Rx) {}
    virtual void queryAgcHang(Rx) {}
    virtual void queryAgcDecay(Rx) {}
    virtual void queryRfGain(Rx) {}
    virtual void queryAttenuator(Rx) {}
    virtual void queryPreamp(Rx) {}
    virtual void queryNotch(Rx) {}
    virtual void queryDspLevels(Rx) {}

    // Transmitter / TX audio.
    virtual void setPtt(bool) {}
    virtual void setTxPower(int /*pct*/) {}
    virtual void setMicGain(int) {}
    virtual void setSpeechProc(int /*0-9*/) {}
    virtual void setTxFilter(int /*hz*/) {}
    virtual void setAuxInputGain(int) {}
    virtual void setMonitor(int) {}
    virtual void setTunerEnabled(bool) {}
    virtual void startTune() {}
    // The radio's own TUNE (caps().radioTune): a plain carrier at the
    // radio's tune power, no mode/drive/PTT from the console. on=false stops
    // it; radioTuneEnded() fires whenever the cycle is over, however it ended.
    virtual void setRadioTune(bool /*on*/) {}
    // The TUNE carrier's key (manual tune / SWR sweep). PTT on most radios;
    // the Omni over Ethernet keys the way Ten-Tec OnePlug does.
    virtual void setTuneKey(bool on) { setPtt(on); }
    // SPKR: true = listen on the radio's own speaker (computer stream off),
    // false = the computer plays the stream and the speaker is muted.
    virtual void setRadioSpeaker(bool /*on*/) {}
    virtual void queryTxPower() {}
    virtual void queryTxAudio() {}
    virtual void queryTxFilter() {}
    virtual void querySpeechProc() {}
    virtual void queryMicGain() {}
    virtual void queryAuxInputGain() {}
    virtual void queryTuner() {}
    // Omni VII extras (REMOTE mode only): TX EQ in dB, LF rolloff in Hz.
    virtual void setTxEq(int /*-20..20 dB*/) {}
    virtual void setTxRolloff(int /*70-300 Hz*/) {}

    // CW & keyer group. These four are RADIO-side: the rig makes the
    // sidetone and shapes the CW envelope whenever it transmits CW, no
    // matter what did the keying — its own keyer, a WinKeyer, or a
    // straight key. So they are worth having even though the console
    // never touches the internal keyer (*CK/*CS/*CW), which would fight
    // the WinKeyer for the key jack.
    virtual void setCwSidetoneVol(int /*0-100*/) {}
    virtual void setCwSidetonePitch(int /*300-1200 Hz*/) {}
    virtual void setCwQskDelay(int /*0-100*/) {}
    virtual void setCwAttackDecay(int /*3-10 ms*/) {}
    virtual void queryCw() {}
    // Sidetone pitch alone. It is the one value in the group that steers
    // the CONSOLE (reader mixer, zero-beat target, notch guard) rather
    // than just filling a slider, so it is worth polling far more often
    // than the rest — one cheap query instead of seven.
    virtual void queryCwPitch() {}

    // CW keying over CAT. Operator-verified on the Orion (v3 fw) 2026-08-23:
    // ONE character per command ("/abc" sends only 'a'), the radio buffers
    // what it is given, and *TU does NOT abort a send in flight — so a
    // caller must release characters one at a time or it loses the ability
    // to stop at all. Sending also starves the link (6/20 queries answered
    // during a 10-character burst), which is the other reason to pace.
    virtual void sendCwChar(char c) {}
    virtual void setCwKeyerEnabled(bool on) {}
    virtual void setCwKeyerSpeed(int wpm) {}
    // Omni VII: ask how full the internal keyer's type-ahead buffer is;
    // the answer comes back as cwBufferReported (the raw count -- the
    // programmer's reference contradicts itself on whether it is slots
    // free or characters waiting, so OmniKeyer calibrates it while idle).
    virtual void queryCwBuffer() {}

    // Audio outputs.
    virtual void setAfVolume(Rx, int /*pct*/) {}
    // Computer-side playback level of the RIP receive-audio stream (Omni VII
    // over Ethernet only; no-op elsewhere). 0-100, 100 = unity. Separate from
    // the radio's AF: AF feeds the 8-bit stream (keep it healthy-high for
    // S/N), this trims how loud the computer plays it.
    virtual void setRipVolume(int /*pct*/) {}
    virtual void setAudioRouting(char, char, char) {}
    virtual void queryAfVolume(Rx) {}
    virtual void queryAudioRouting() {}

    // VFO/antenna plumbing and meters.
    virtual void setVfoAssignment(char /*mainRx*/, char /*subRx*/, char /*tx*/) {}
    virtual void setAntennaRouting(char, char, char) {}
    // Omni VII antenna relay (*C1V, REMOTE only): 0 = ANT1 RX+TX,
    // 1 = ANT2 RX+TX, 2 = RX aux + TX ANT1, 3 = RX aux + TX ANT2.
    virtual void setAntenna(int /*sel*/) {}
    virtual void queryAntenna() {}
    virtual void setVfoLock(char /*A|B*/, bool) {}
    virtual void queryVfoAssignment() {}
    virtual void queryAntennaRouting() {}
    virtual void queryVfoLock(char) {}
    virtual void querySMeter() {}

signals:
    void frequencyReported(Rx rx, uint64_t hz);
    void bandwidthReported(Rx rx, int bwHz);
    void pbtReported(Rx rx, int pbtHz);
    void modeReported(Rx rx, Mode mode);
    void sMeterReported(int mainRaw, int subRaw); // Orion raw-unit scale
    void txMeterReported(double fwdWatts, double refWatts, double swr);
    void agcReported(Rx rx, char agc);
    void agcThresholdReported(Rx rx, double uv);
    void agcHangReported(Rx rx, double sec);
    void agcDecayReported(Rx rx, int rate);
    void rfGainReported(Rx rx, int gain);
    void attenReported(Rx rx, int step);
    void preampReported(Rx rx, bool on);
    void notchCenterReported(Rx rx, int hz);
    void notchWidthReported(Rx rx, int hz);
    void notchEngagedReported(Rx rx, bool on);
    void safReported(Rx rx, bool on);
    void nrReported(Rx rx, int level);
    void nbReported(Rx rx, int level);
    void autoNotchReported(Rx rx, int level);
    void hardwareNbReported(Rx rx, bool on);
    void txPowerReported(int pct);
    void micGainReported(int pct);
    void speechProcReported(int level);
    void txFilterReported(int hz);
    void auxInputGainReported(int pct);
    void monitorReported(int pct);
    void afVolumeReported(Rx rx, int pct);
    void audioRoutingReported(char left, char right, char speaker);
    void tunerReported(bool on);
    void radioTuneEnded(const QString& why);  // setRadioTune cycle over
    void radioSpeakerReported(bool on);        // radio's speaker audible
    // The radio's receive audio arrives over the network (Omni RIP) and the
    // speaker is muted: decoders must take rxAudioPcm, not the sound card.
    void rxAudioViaStream(bool on);
    void rxAudioPcm(const QByteArray& s16, int rateHz);
    void vfoAssignmentReported(char mainRx, char subRx, char tx);
    void antennaRoutingReported(char ant1, char ant2, char rxAnt);
    void antennaReported(int sel);           // Omni *C1V selection 0..3
    void vfoLockReported(char vfo, bool locked);
    void txEqReported(int db);
    void txRolloffReported(int hz);
    void cwSidetoneVolReported(int pct);
    void cwSidetonePitchReported(int hz);    // drives the decoder's pitch
    void cwQskDelayReported(int val);
    void cwAttackDecayReported(int ms);
    void cwKeyerSpeedReported(int wpm);      // read-only: the RADIO's keyer,
    void cwKeyerWeightReported(int pct);     // not the WinKeyer's speed pot
    void cwKeyerEnabledReported(bool on);
    void cwBufferReported(int raw);          // Omni VII ?C2K, see queryCwBuffer
};

} // namespace ttc
