// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/ControlPanel.h"
#include "app/Bands.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <QVBoxLayout>

namespace ttc {

namespace {

const struct { const char* label; Mode mode; } kModes[] = {
    {"USB", Mode::USB}, {"LSB", Mode::LSB},
    {"CWU", Mode::CWU}, {"CWL", Mode::CWL},
    {"AM",  Mode::AM},  {"FM",  Mode::FM},
};

const struct { const char* label; char agc; } kAgcs[] = {
    {"F", 'F'}, {"M", 'M'}, {"S", 'S'}, {"P", 'P'}, {"OFF", 'O'},
};

const char* kAttenLabels[] = {"0", "6", "12", "18"};

QPushButton* makeButton(const QString& text) {
    auto* b = new QPushButton(text);
    b->setCheckable(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setMinimumHeight(26);
    return b;
}

QGroupBox* makeGroup(const QString& title) {
    auto* g = new QGroupBox(title);
    g->setFlat(true);
    return g;
}

} // namespace

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
    setFixedWidth(200);
    // Flex-ish dark theme; keep it on the panel so the app-wide palette is untouched.
    setStyleSheet(R"(
        ControlPanel { background: #10151c; }
        QGroupBox { color: #8fa3b8; border: none; margin-top: 14px;
                    font-size: 10px; font-weight: bold; }
        QGroupBox::title { subcontrol-origin: margin; left: 4px; }
        QPushButton { background: #1c2430; color: #c8d4e0; border: 1px solid #2a3644;
                      border-radius: 3px; font-size: 11px; }
        QPushButton:hover { background: #26303e; }
        QPushButton:checked { background: #2b5c8a; color: #ffffff;
                              border-color: #3f7cb4; }
        QLabel { color: #c8d4e0; font-size: 11px; }
        QSlider::groove:horizontal { height: 4px; background: #2a3644; border-radius: 2px; }
        QSlider::handle:horizontal { width: 12px; margin: -5px 0; border-radius: 6px;
                                     background: #6aa5d8; }
    )");
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(0x10, 0x15, 0x1c));
    setPalette(pal);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(8, 4, 8, 8);
    lay->setSpacing(4);

    // --- Band ------------------------------------------------------------
    auto* bandBox = makeGroup("BAND");
    auto* bandGrid = new QGridLayout(bandBox);
    bandGrid->setContentsMargins(0, 4, 0, 0);
    bandGrid->setSpacing(3);
    bandGroup_ = new QButtonGroup(this);
    bandGroup_->setExclusive(true);
    for (int i = 0; i < kBandCount; ++i) {
        auto* b = makeButton(kBands[i].label);
        b->setMinimumHeight(22);
        bandGroup_->addButton(b, i);
        bandGrid->addWidget(b, i / 4, i % 4);
    }
    connect(bandGroup_, &QButtonGroup::idClicked, this,
            [this](int id) { emit bandSelected(id); });
    // Band-stack indicator: which of the 4 registers (A-D) is active.
    // Pressing the active band's button again cycles the stack.
    stackLbl_ = new QLabel("STACK --");
    stackLbl_->setStyleSheet("color: #6f87a0; font-size: 10px;");
    bandGrid->addWidget(stackLbl_, (kBandCount + 3) / 4, 0, 1, 4,
                        Qt::AlignRight | Qt::AlignVCenter);
    lay->addWidget(bandBox);
    groups_[Band] = bandBox;

    // --- Mode ------------------------------------------------------------
    auto* modeBox = makeGroup("MODE");
    auto* modeGrid = new QGridLayout(modeBox);
    modeGrid->setContentsMargins(0, 4, 0, 0);
    modeGrid->setSpacing(4);
    // Synced MAIN | SUB selector right inside MODE so either receiver's mode
    // can be switched directly from here (mirrored with the toggle in RX).
    modeRxRow_ = new QWidget;
    auto* modeRxLay = new QHBoxLayout(modeRxRow_);
    modeRxLay->setContentsMargins(0, 0, 0, 0);
    modeRxLay->setSpacing(3);
    modeRxMainBtn_ = makeButton("MAIN");
    modeRxSubBtn_  = makeButton("SUB");
    modeRxMainBtn_->setMinimumHeight(22);
    modeRxSubBtn_->setMinimumHeight(22);
    modeRxMainBtn_->setChecked(true);
    modeRxMainBtn_->setToolTip("MODE buttons drive the main receiver (VFO A)");
    modeRxSubBtn_->setToolTip("MODE buttons drive the sub receiver (VFO B)");
    modeRxLay->addWidget(modeRxMainBtn_);
    modeRxLay->addWidget(modeRxSubBtn_);
    auto* modeRxGroup = new QButtonGroup(this);
    modeRxGroup->setExclusive(true);
    modeRxGroup->addButton(modeRxMainBtn_, 0);
    modeRxGroup->addButton(modeRxSubBtn_, 1);
    connect(modeRxGroup, &QButtonGroup::idClicked, this, [this](int id) {
        showRxTarget(id == 1);
        emit rxTargetChanged(id == 1);
    });
    modeGrid->addWidget(modeRxRow_, 0, 0, 1, 2);
    modeGroup_ = new QButtonGroup(this);
    modeGroup_->setExclusive(true);
    for (int i = 0; i < 6; ++i) {
        auto* b = makeButton(kModes[i].label);
        modeGroup_->addButton(b, i);
        modeGrid->addWidget(b, i / 2 + 1, i % 2);
    }
    connect(modeGroup_, &QButtonGroup::idClicked, this,
            [this](int id) { emit modeSelected(kModes[id].mode); });
    // Row 4, balancing the grid: SAM under AM — pseudo-sync-AM
    // (ECSS: USB with the carrier zero-beaten; the wheel drops to 10/1 Hz
    // steps while lit). DIG under FM — line-in vs mic audio switch.
    samBtn_ = makeButton("SAM");
    samBtn_->setToolTip("Synchronous-AM style reception: switches to a sideband —\n"
                        "zero-beat the AM carrier; wheel steps 10 Hz, 1 Hz with Shift.\n"
                        "Turning it off returns to your previous mode and filter.");
    modeGrid->addWidget(samBtn_, 4, 0);
    connect(samBtn_, &QPushButton::toggled, this, [this](bool on) {
        if (!samBtn_->signalsBlocked()) emit samToggled(on);
    });
    digBtn_ = makeButton("DIG");
    digBtn_->setToolTip("Digital audio: rear line-in on, mic + speech processor off\n"
                        "(your voice settings come back when turned off)");
    modeGrid->addWidget(digBtn_, 4, 1);
    connect(digBtn_, &QPushButton::toggled, this, [this](bool on) {
        if (!digBtn_->signalsBlocked()) emit digitalToggled(on);
    });
    // Row 5: FreeDV (left), the console's digital-voice mode — like SAM, a
    // pseudo-mode that sets the radio, receiver and transmitter up and
    // puts everything back when it's turned off.
    fdvBtn_ = makeButton("FreeDV");
    fdvBtn_->setToolTip("FreeDV digital voice (RADE): LSB on 160/80/40 m, USB on 60 m and up\n"
                        "(FreeDV's calling-frequency table; USB/LSB flip it), wide filter, speech processor off,\n"
                        "line input, SDR decoding RADE (power stays yours), transmit by MOX /\n"
                        "space with your callsign at the end of each over, and the FreeDV\n"
                        "window (stations on the air, heard calls, Log QSO). Off restores\n"
                        "everything as it was.");
    modeGrid->addWidget(fdvBtn_, 5, 0);
    connect(fdvBtn_, &QPushButton::toggled, this, [this](bool on) {
        if (!fdvBtn_->signalsBlocked()) emit fdvToggled(on);
    });
    // ...and FT8 under DIG: starts WSJT-X + GridTracker2 (MainWindow owns
    // the launching). Lit while WSJT-X is heard — showFt8(), never the
    // click itself, so a launch that fails stays dark.
    ft8Btn_ = makeButton("FT8");
    ft8Btn_->setToolTip("Start WSJT-X + GridTracker2 (or bring them to the front);\n"
                        "press again to close both. Lit while WSJT-X is running —\n"
                        "DIG stays on and LIVE stands down; MOX / voice keyer /\n"
                        "over-air replay are refused while it transmits.");
    modeGrid->addWidget(ft8Btn_, 5, 1);
    connect(ft8Btn_, &QPushButton::clicked, this, [this] {
        const QSignalBlocker b(ft8Btn_);
        ft8Btn_->setChecked(!ft8Btn_->isChecked());   // the light is ours
        emit ft8Clicked();
    });
    // Row 6: RTTY (left), the console's own RTTY modem — AFSK on LSB,
    // decoded from the radio's audio, keyed through the SignaLink. Like
    // FreeDV a pseudo-mode: it sets the radio up and puts it back.
    rttyBtn_ = makeButton("RTTY");
    rttyBtn_->setToolTip("RTTY (AFSK, 45.45 Bd, 170 Hz, mark 2125 Hz): LSB, line input,\n"
                         "the RTTY deck under the pan reading the radio's audio and\n"
                         "sending through the SignaLink with CAT PTT. USB/LSB flip the\n"
                         "sideband; off restores mode, filter and TX filter.");
    modeGrid->addWidget(rttyBtn_, 6, 0);
    connect(rttyBtn_, &QPushButton::toggled, this, [this](bool on) {
        if (!rttyBtn_->signalsBlocked()) emit rttyToggled(on);
    });
    lay->addWidget(modeBox);
    groups_[ModeGroup] = modeBox;

    // --- AGC --------------------------------------------------------------
    auto* agcBox = makeGroup("AGC");
    auto* agcCol = new QVBoxLayout(agcBox);
    agcCol->setContentsMargins(0, 4, 0, 0);
    agcCol->setSpacing(4);
    // MAIN | SUB: which receiver the AGC .. auto-notch controls talk to.
    // PBT stays the main's (the radio's filter tracking slaves the sub).
    // (The sub has its own AGC, gain, preamp, NR/NB/auto-notch — live-probed
    // 2026-12-05; hardware NB and the notch marker stay on the main.)
    rxRow_ = new QWidget;
    auto* rxLay = new QHBoxLayout(rxRow_);
    rxLay->setContentsMargins(0, 0, 0, 0);
    rxLay->setSpacing(3);
    rxMainBtn_ = makeButton("MAIN");
    rxSubBtn_  = makeButton("SUB");
    rxMainBtn_->setChecked(true);
    rxMainBtn_->setToolTip("AGC, gain, preamp, NR/NB/auto notch drive the main receiver");
    rxSubBtn_->setToolTip("... or the sub receiver (VFO B)");
    rxLay->addWidget(rxMainBtn_);
    rxLay->addWidget(rxSubBtn_);
    auto* rxGroup = new QButtonGroup(this);
    rxGroup->setExclusive(true);
    rxGroup->addButton(rxMainBtn_, 0);
    rxGroup->addButton(rxSubBtn_, 1);
    connect(rxGroup, &QButtonGroup::idClicked, this, [this](int id) {
        showRxTarget(id == 1);
        emit rxTargetChanged(id == 1);
    });
    agcCol->addWidget(rxRow_);
    auto* agcRow = new QHBoxLayout;
    agcRow->setSpacing(3);
    agcGroup_ = new QButtonGroup(this);
    agcGroup_->setExclusive(true);
    for (int i = 0; i < 5; ++i) {
        auto* b = makeButton(kAgcs[i].label);
        agcGroup_->addButton(b, i);
        agcRow->addWidget(b);
    }
    connect(agcGroup_, &QButtonGroup::idClicked, this,
            [this](int id) { emit agcSelected(kAgcs[id].agc); });
    agcCol->addLayout(agcRow);
    // Programmable-AGC group (*RMAT/*RMAH/*RMAD — acts with 'P' selected):
    // threshold in µV, hang in tenths of a second (0 = off), decay rate.
    // The radio quantizes; readbacks show its actual values.
    auto agcSubRow = [&](const char* cap, QSlider*& sl, QLabel*& val,
                         int lo, int hi, QTimer*& tx, int& pend, auto sig) {
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        auto* c = new QLabel(cap);
        c->setFixedWidth(26);
        row->addWidget(c);
        sl = new QSlider(Qt::Horizontal);
        sl->setRange(lo, hi);
        sl->setSingleStep(1);
        sl->setPageStep(5);
        auto makeStep = [this, &sl, cap](const char* txt, int delta) {
            auto* b = new QToolButton;
            b->setText(QString::fromUtf8(txt));
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedSize(20, 20);
            b->setAutoRepeat(true);
            b->setAutoRepeatDelay(350);
            b->setAutoRepeatInterval(60);
            b->setToolTip(QString("%1 %2 by 1").arg(delta < 0 ? "Decrease" : "Increase").arg(cap));
            b->setStyleSheet(
                "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
                " border-radius: 3px; color: #c8d4e0; font-size: 11px; font-weight: bold;"
                " padding: 0; }"
                "QToolButton:hover { border-color: #4a5a6e; }"
                "QToolButton:pressed { background: #2a3c52; }");
            QSlider* target = sl;
            connect(b, &QToolButton::clicked, this, [target, delta] {
                if (target->isEnabled()) target->setValue(target->value() + delta);
            });
            return b;
        };
        row->addWidget(makeStep("\xe2\x88\x92", -1));
        row->addWidget(sl, 1);
        row->addWidget(makeStep("+", +1));
        val = new QLabel("--");
        val->setFixedWidth(46);
        val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(val);
        agcCol->addLayout(row);
        tx = new QTimer(this);
        tx->setSingleShot(true);
        tx->setInterval(40);
        connect(tx, &QTimer::timeout, this, [this, &pend, sig] {
            if (pend >= 0) { (this->*sig)(pend); pend = -1; }
        });
        connect(sl, &QSlider::valueChanged, this, [this, &pend, tx](int v) {
            pend = v;
            if (!tx->isActive()) tx->start();
        });
    };
    agcSubRow("THR", agcThr_, agcThrVal_, 1, 150,
              agcThrTx_, pendAgcThr_, &ControlPanel::agcThresholdChanged);
    agcSubRow("HNG", agcHang_, agcHangVal_, 0, 100,      // tenths of a second
              agcHangTx_, pendAgcHang_, &ControlPanel::agcHangChanged);
    agcSubRow("DCY", agcDecay_, agcDecayVal_, 1, 500,
              agcDecayTx_, pendAgcDecay_, &ControlPanel::agcDecayChanged);
    connect(agcThr_, &QSlider::valueChanged, this,
            [this](int v) { agcThrVal_->setText(QString("%1 µV").arg(v)); });
    connect(agcHang_, &QSlider::valueChanged, this, [this](int v) {
        agcHangVal_->setText(v == 0 ? QString("off")
                                    : QString("%1 s").arg(v / 10.0, 0, 'f', 1));
    });
    connect(agcDecay_, &QSlider::valueChanged, this,
            [this](int v) { agcDecayVal_->setText(QString::number(v)); });
    lay->addWidget(agcBox);
    groups_[Agc] = agcBox;

    // --- Front end: attenuator + preamp --------------------------------------
    auto* attBox = makeGroup("ATTEN (dB) / PREAMP");
    auto* attRow = new QHBoxLayout(attBox);
    attRow->setContentsMargins(0, 4, 0, 0);
    attRow->setSpacing(3);
    attenGroup_ = new QButtonGroup(this);
    attenGroup_->setExclusive(true);
    for (int i = 0; i < 4; ++i) {
        auto* b = makeButton(kAttenLabels[i]);
        attenGroup_->addButton(b, i);
        attRow->addWidget(b);
    }
    connect(attenGroup_, &QButtonGroup::idClicked, this,
            [this](int id) { emit attenSelected(id); });
    attRow->addSpacing(6);
    preBtn_ = makeButton("PRE");
    attRow->addWidget(preBtn_);
    connect(preBtn_, &QPushButton::toggled, this,
            [this](bool on) { emit preampToggled(on); });
    lay->addWidget(attBox);
    groups_[Atten] = attBox;

    // --- RF gain ------------------------------------------------------------
    auto* rfBox = makeGroup("RF GAIN");
    auto* rfRow = new QHBoxLayout(rfBox);
    rfRow->setContentsMargins(0, 4, 0, 0);
    rfRow->setSpacing(4);
    rfGain_ = new QSlider(Qt::Horizontal);
    rfGain_->setRange(0, 100);
    rfGain_->setSingleStep(1);
    rfGain_->setPageStep(5);
    rfGain_->setValue(100);
    auto makeRfStep = [this](const char* txt, int delta) {
        auto* b = new QToolButton;
        b->setText(QString::fromUtf8(txt));
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(20, 20);
        b->setAutoRepeat(true);
        b->setAutoRepeatDelay(350);
        b->setAutoRepeatInterval(60);
        b->setToolTip(delta < 0 ? "Decrease RF gain by 1" : "Increase RF gain by 1");
        b->setStyleSheet(
            "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
            " border-radius: 3px; color: #c8d4e0; font-size: 11px; font-weight: bold;"
            " padding: 0; }"
            "QToolButton:hover { border-color: #4a5a6e; }"
            "QToolButton:pressed { background: #2a3c52; }");
        connect(b, &QToolButton::clicked, this, [this, delta] {
            if (rfGain_->isEnabled()) rfGain_->setValue(rfGain_->value() + delta);
        });
        return b;
    };
    rfGainVal_ = new QLabel("100");
    rfGainVal_->setFixedWidth(26);
    rfGainVal_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rfRow->addWidget(makeRfStep("\xe2\x88\x92", -1));
    rfRow->addWidget(rfGain_);
    rfRow->addWidget(makeRfStep("+", +1));
    rfRow->addWidget(rfGainVal_);
    lay->addWidget(rfBox);
    groups_[RfGain] = rfBox;

    gainTx_ = new QTimer(this);
    gainTx_->setSingleShot(true);
    gainTx_->setInterval(40);
    connect(gainTx_, &QTimer::timeout, this, [this] {
        if (pendGain_ >= 0) { emit rfGainChanged(pendGain_); pendGain_ = -1; }
    });
    connect(rfGain_, &QSlider::valueChanged, this, [this](int v) {
        rfGainVal_->setText(QString::number(v));
        pendGain_ = v;
        if (!gainTx_->isActive()) gainTx_->start();
    });

    // --- PBT ------------------------------------------------------------------
    // Slider for deliberate passband-tuning shifts (Ctrl+drag in the passband
    // does the same by mouse), plus the quick re-center: "PBT 0" snaps back to
    // the detent (bandwidth kept). Also on double-click of a passband edge.
    auto* pbtBox = makeGroup("PBT");
    pbtBox_ = pbtBox;
    auto* pbtCol = new QVBoxLayout(pbtBox);
    pbtCol->setContentsMargins(0, 4, 0, 0);
    pbtCol->setSpacing(4);
    pbt_ = new QSlider(Qt::Horizontal);
    pbt_->setRange(-2000, 2000);
    pbt_->setSingleStep(10);
    pbt_->setPageStep(100);
    auto makePbtStep = [this](const char* txt, int delta) {
        auto* b = new QToolButton;
        b->setText(QString::fromUtf8(txt));
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(20, 20);
        b->setAutoRepeat(true);
        b->setAutoRepeatDelay(350);
        b->setAutoRepeatInterval(60);
        b->setToolTip(delta < 0 ? "Shift PBT down by 10 Hz" : "Shift PBT up by 10 Hz");
        b->setStyleSheet(
            "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
            " border-radius: 3px; color: #c8d4e0; font-size: 11px; font-weight: bold;"
            " padding: 0; }"
            "QToolButton:hover { border-color: #4a5a6e; }"
            "QToolButton:pressed { background: #2a3c52; }");
        connect(b, &QToolButton::clicked, this, [this, delta] {
            if (pbt_->isEnabled()) pbt_->setValue(pbt_->value() + delta);
        });
        return b;
    };
    auto* pbtSliderRow = new QHBoxLayout;
    pbtSliderRow->setContentsMargins(0, 0, 0, 0);
    pbtSliderRow->setSpacing(4);
    pbtSliderRow->addWidget(makePbtStep("\xe2\x88\x92", -10));
    pbtSliderRow->addWidget(pbt_, 1);
    pbtSliderRow->addWidget(makePbtStep("+", +10));
    pbtCol->addLayout(pbtSliderRow);
    auto* pbtRow = new QHBoxLayout;
    auto* pbtBtn = new QPushButton("PBT 0");
    pbtBtn->setFocusPolicy(Qt::NoFocus);
    pbtBtn->setMinimumHeight(26);
    pbtVal_ = new QLabel("0 Hz");
    pbtVal_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    pbtRow->addWidget(pbtBtn);
    pbtRow->addWidget(pbtVal_, 1);
    pbtCol->addLayout(pbtRow);
    connect(pbtBtn, &QPushButton::clicked, this,
            [this] { emit pbtZeroRequested(); });
    pbtTx_ = new QTimer(this);
    pbtTx_->setSingleShot(true);
    pbtTx_->setInterval(40);
    connect(pbtTx_, &QTimer::timeout, this, [this] {
        if (pendPbt_ != -9999) { emit pbtChanged(pendPbt_); pendPbt_ = -9999; }
    });
    connect(pbt_, &QSlider::valueChanged, this, [this](int v) {
        pbtVal_->setText(QString("%1%2 Hz").arg(v > 0 ? "+" : "").arg(v));
        pendPbt_ = v;
        if (!pbtTx_->isActive()) pbtTx_->start();
    });
    lay->addWidget(pbtBox);
    groups_[Pbt] = pbtBox;

    // --- DSP: NR / NB / auto-notch -------------------------------------------
    // Queryable on v3 despite the docs (undocumented ?R.NR/NB/NA) — synced
    // from the radio at startup.
    lay->addWidget(groups_[Nr] = makeDspRow("NR", nr_, nrVal_, true));
    lay->addWidget(groups_[Nb] = makeDspRow("NB", nb_, nbVal_, true));

    // Hardware noise blanker (undocumented *RMNH, strict on/off).
    auto* hwBox = makeGroup("HARDWARE NB");
    auto* hwRow = new QHBoxLayout(hwBox);
    hwRow->setContentsMargins(0, 4, 0, 0);
    hwNbBtn_ = makeButton("ON");
    hwRow->addWidget(hwNbBtn_);
    connect(hwNbBtn_, &QPushButton::toggled, this,
            [this](bool on) { emit hwNbToggled(on); });
    lay->addWidget(hwBox);
    groups_[HwNb] = hwBox;

    lay->addWidget(groups_[AutoNotch] = makeDspRow("AUTO NOTCH", an_, anVal_, true));

    // Manual notch / SAF: one DSP engine in the radio, two flavors — NOTCH
    // rejects the marked band, SAF (v3) peaks it instead (CW pileup picker).
    // Same center/width parameters drive both; engaging one steals the
    // engine from the other, exactly like the front-panel menu toggle.
    // Placement is on the panadapter (drag the marker; wheel = width).
    auto* notchBox = makeGroup("MANUAL NOTCH / SAF");
    auto* notchRow = new QHBoxLayout(notchBox);
    notchRow->setContentsMargins(0, 4, 0, 0);
    notchBtn_ = makeButton("NOTCH");
    notchBtn_->setToolTip("Reject the marked band");
    safBtn_ = makeButton("SAF");
    safBtn_->setToolTip("Spot Audio Filter: peak the marked band instead of "
                        "rejecting it (same marker, same width)");
    notchVal_ = new QLabel("--");
    notchVal_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    notchRow->addWidget(notchBtn_);
    notchRow->addWidget(safBtn_);
    notchRow->addWidget(notchVal_, 1);
    connect(notchBtn_, &QPushButton::toggled, this,
            [this](bool on) { emit notchToggled(on); });
    connect(safBtn_, &QPushButton::toggled, this,
            [this](bool on) { emit safToggled(on); });
    lay->addWidget(notchBox);
    groups_[Notch] = notchBox;
    connect(nr_, &QSlider::valueChanged, this, [this](int v) {
        nrVal_->setText(v ? QString::number(v) : "off");
        emit nrChanged(v);
    });
    connect(nb_, &QSlider::valueChanged, this, [this](int v) {
        nbVal_->setText(v ? QString::number(v) : "off");
        emit nbChanged(v);
    });
    connect(an_, &QSlider::valueChanged, this, [this](int v) {
        anVal_->setText(v ? QString::number(v) : "off");
        emit autoNotchChanged(v);
    });

    lay->addStretch(1);

    // Clock parked at the panel's very bottom (moved out of the top strip —
    // it was costing horizontal width the meter/VFO row needs). MainWindow's
    // ticker feeds it; the DISPLAY "Clock" checkbox shows/hides it.
    // The two lines share one widget so a layout can move the clock as a
    // whole (the Original view pins it under its sidebar).
    clock_ = new QWidget(this);
    auto* clockLay = new QVBoxLayout(clock_);
    clockLay->setContentsMargins(0, 0, 0, 0);
    clockLay->setSpacing(4);
    clockUtc_ = new QLabel(clock_);
    clockLoc_ = new QLabel(clock_);
    clockUtc_->setStyleSheet("color: #ffd23c; font-size: 13px; font-weight: bold;");
    clockLoc_->setStyleSheet("color: #8fa3b8; font-size: 12px; font-weight: bold;");
    clockUtc_->setAlignment(Qt::AlignHCenter);
    clockLoc_->setAlignment(Qt::AlignHCenter);
    clockLay->addWidget(clockUtc_);
    clockLay->addWidget(clockLoc_);
    clockWx_ = new QLabel(clock_);
    clockWx_->setStyleSheet("color: #7fb8ff; font-size: 12px; font-weight: bold;");
    clockWx_->setAlignment(Qt::AlignHCenter);
    clockWx_->hide();                       // until a reading arrives
    clockLay->addWidget(clockWx_);
    lay->addWidget(clock_);
}

void ControlPanel::showClock(const QString& utc, const QString& local) {
    clockUtc_->setText(utc);
    clockLoc_->setText(local);
}

void ControlPanel::setClockVisible(bool on) {
    clockUtc_->setVisible(on);
    clockLoc_->setVisible(on);
    clockWx_->setVisible(on && !clockWx_->text().isEmpty());
}

void ControlPanel::setWeather(const QString& text, const QString& tip) {
    clockWx_->setText(text);
    clockWx_->setToolTip(tip);
    clockWx_->setVisible(!text.isEmpty() && clockLoc_->isVisible());
}

QWidget* ControlPanel::makeDspRow(const QString& name, QSlider*& slider, QLabel*& value,
                                  bool stepButtons) {
    auto* box = makeGroup(name);
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 4, 0, 0);
    row->setSpacing(4);
    slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 9);
    slider->setSingleStep(1);
    slider->setPageStep(1);
    slider->setValue(0);
    value = new QLabel("off");
    value->setFixedWidth(26);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (stepButtons) {
        auto makeStep = [this, slider, name](const char* txt, int delta) {
            auto* b = new QToolButton;
            b->setText(QString::fromUtf8(txt));
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedSize(20, 20);
            b->setAutoRepeat(true);
            b->setAutoRepeatDelay(350);
            b->setAutoRepeatInterval(60);
            b->setToolTip(QString("%1 %2 by 1").arg(delta < 0 ? "Decrease" : "Increase").arg(name));
            b->setStyleSheet(
                "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
                " border-radius: 3px; color: #c8d4e0; font-size: 11px; font-weight: bold;"
                " padding: 0; }"
                "QToolButton:hover { border-color: #4a5a6e; }"
                "QToolButton:pressed { background: #2a3c52; }");
            connect(b, &QToolButton::clicked, this, [slider, delta] {
                if (slider->isEnabled()) slider->setValue(slider->value() + delta);
            });
            return b;
        };
        row->addWidget(makeStep("\xe2\x88\x92", -1));
        row->addWidget(slider, 1);
        row->addWidget(makeStep("+", +1));
    } else {
        row->addWidget(slider, 1);
    }
    row->addWidget(value);
    return box;
}

void ControlPanel::showBand(int bandIdx) {
    QSignalBlocker block(bandGroup_);
    if (bandIdx < 0 || bandIdx >= kBandCount) {
        // Out of every ham band: uncheck whatever is lit.
        if (auto* b = bandGroup_->checkedButton()) {
            bandGroup_->setExclusive(false);
            b->setChecked(false);
            bandGroup_->setExclusive(true);
        }
        return;
    }
    if (auto* b = bandGroup_->button(bandIdx)) b->setChecked(true);
}

void ControlPanel::showBandStack(int regIdx) {
    if (regIdx < 0 || regIdx >= kStackCount) stackLbl_->setText("STACK --");
    else stackLbl_->setText(QString("STACK %1").arg(kStackNames[regIdx]));
}

void ControlPanel::showBandStackText(const QString& text) {
    stackLbl_->setText(text);                 // channelized bands (60 m CH1..CH5)
}

void ControlPanel::showMode(Mode m) {
    for (int i = 0; i < 6; ++i)
        if (kModes[i].mode == m) {
            QSignalBlocker block(modeGroup_);
            if (auto* b = modeGroup_->button(i)) b->setChecked(true);
            return;
        }
}

void ControlPanel::showRxTarget(bool sub) {
    subTarget_ = sub;
    {
        QSignalBlocker b1(rxMainBtn_), b2(rxSubBtn_);
        rxMainBtn_->setChecked(!sub);
        rxSubBtn_->setChecked(sub);
    }
    if (modeRxMainBtn_ && modeRxSubBtn_) {
        QSignalBlocker b1(modeRxMainBtn_), b2(modeRxSubBtn_);
        modeRxMainBtn_->setChecked(!sub);
        modeRxSubBtn_->setChecked(sub);
    }
    // Pseudo-modes (SAM/DIG/FreeDV/FT8/RTTY) drive the main receiver and TX
    // audio chain; grey them while SUB is selected so only USB..FM act on SUB.
    for (QPushButton* b : {samBtn_, fdvBtn_, ft8Btn_, rttyBtn_}) {
        if (!b) continue;
        b->setEnabled(!sub);
        if (sub) b->setToolTip(QStringLiteral("Main receiver only"));
    }
    if (digBtn_ && !reduced_) {
        digBtn_->setEnabled(!sub);
        digBtn_->setToolTip(sub
            ? QStringLiteral("Main receiver only")
            : QStringLiteral("Digital audio: rear line-in on, mic + speech processor off\n"
                             "(your voice settings come back when turned off)"));
    }
    if (!sub) {
        if (samBtn_) samBtn_->setToolTip(
            "Synchronous-AM style reception: switches to a sideband —\n"
            "zero-beat the AM carrier; wheel steps 10 Hz, 1 Hz with Shift.\n"
            "Turning it off returns to your previous mode and filter.");
        if (fdvBtn_) fdvBtn_->setToolTip(
            "FreeDV digital voice (RADE): LSB on 160/80/40 m, USB on 60 m and up\n"
            "(FreeDV's calling-frequency table; USB/LSB flip it), wide filter, speech processor off,\n"
            "line input, SDR decoding RADE (power stays yours), transmit by MOX /\n"
            "space with your callsign at the end of each over, and the FreeDV\n"
            "window (stations on the air, heard calls, Log QSO). Off restores\n"
            "everything as it was.");
        if (ft8Btn_) ft8Btn_->setToolTip(
            "Start WSJT-X + GridTracker2 (or bring them to the front);\n"
            "press again to close both. Lit while WSJT-X is running —\n"
            "DIG stays on and LIVE stands down; MOX / voice keyer /\n"
            "over-air replay are refused while it transmits.");
        if (rttyBtn_) rttyBtn_->setToolTip(
            "RTTY (AFSK, 45.45 Bd, 170 Hz, mark 2125 Hz): LSB, line input,\n"
            "the RTTY deck under the pan reading the radio's audio and\n"
            "sending through the SignaLink with CAT PTT. USB/LSB flip the\n"
            "sideband; off restores mode, filter and TX filter.");
    }
    // Hardware NB answers as the main's on the sub, and the notch / SAF
    // marker lives on the main's passband: grey them while SUB is selected.
    // PBT follows rxTarget_ (MAIN -> *RMP, SUB -> *RSP).
    if (pbtBox_) {
        pbtBox_->setEnabled(true);
        pbtBox_->setToolTip(sub ? QStringLiteral("Sub receiver PBT (VFO B)")
                                : QStringLiteral("Main receiver PBT (VFO A)"));
    }
    const bool on = !sub && !reduced_;
    for (QWidget* w : {static_cast<QWidget*>(hwNbBtn_), static_cast<QWidget*>(notchBtn_),
                       static_cast<QWidget*>(safBtn_), static_cast<QWidget*>(notchVal_)}) {
        if (!w) continue;
        w->setEnabled(on);
        w->setToolTip(sub ? QStringLiteral("Main receiver only")
                          : reduced_ ? QStringLiteral("Not available on this radio")
                                     : QString());
    }
}

void ControlPanel::showAgc(char agc) {
    for (int i = 0; i < 5; ++i)
        if (kAgcs[i].agc == agc) {
            QSignalBlocker block(agcGroup_);
            if (auto* b = agcGroup_->button(i)) b->setChecked(true);
            return;
        }
}

void ControlPanel::showAtten(int step) {
    if (step < 0 || step > 3) return;
    QSignalBlocker block(attenGroup_);
    if (auto* b = attenGroup_->button(step)) b->setChecked(true);
}

void ControlPanel::showPreamp(bool on) {
    QSignalBlocker block(preBtn_);
    preBtn_->setChecked(on);
}

void ControlPanel::showRfGain(int gain) {
    QSignalBlocker block(rfGain_);
    rfGain_->setValue(gain);
    rfGainVal_->setText(QString::number(gain));
}

static void showDspLevel(QSlider* slider, QLabel* value, int level) {
    QSignalBlocker block(slider);
    slider->setValue(level);
    value->setText(level ? QString::number(level) : "off");
}

void ControlPanel::showNr(int level)        { showDspLevel(nr_, nrVal_, level); }
void ControlPanel::showNb(int level)        { showDspLevel(nb_, nbVal_, level); }
void ControlPanel::showAutoNotch(int level) { showDspLevel(an_, anVal_, level); }

void ControlPanel::showNotch(bool on, int centerHz, int widthHz) {
    QSignalBlocker block(notchBtn_);
    notchBtn_->setChecked(on);
    notchVal_->setText(QString("%1 Hz x %2").arg(centerHz).arg(widthHz));
}

void ControlPanel::showSaf(bool on) {
    QSignalBlocker block(safBtn_);
    safBtn_->setChecked(on);
}

void ControlPanel::showHwNb(bool on) {
    QSignalBlocker block(hwNbBtn_);
    hwNbBtn_->setChecked(on);
}

void ControlPanel::showAgcThreshold(double uv) {
    {
        QSignalBlocker b(agcThr_);
        agcThr_->setValue(std::clamp(static_cast<int>(std::lround(uv)), 1, 150));
    }
    agcThrVal_->setText(QString("%1 µV").arg(uv, 0, 'f', uv < 10.0 ? 1 : 0));
}

void ControlPanel::showSam(bool on) {
    QSignalBlocker b(samBtn_);
    samBtn_->setChecked(on);
}

void ControlPanel::setSamLabel(const QString& t) { samBtn_->setText(t); }

void ControlPanel::clearModeSelection() {
    QSignalBlocker block(modeGroup_);
    modeGroup_->setExclusive(false);      // exclusive groups refuse "none"
    for (auto* b : modeGroup_->buttons()) b->setChecked(false);
    modeGroup_->setExclusive(true);
}

void ControlPanel::showFdv(bool on) {
    QSignalBlocker b(fdvBtn_);
    fdvBtn_->setChecked(on);
}

void ControlPanel::showFt8(bool on) {
    QSignalBlocker b(ft8Btn_);
    ft8Btn_->setChecked(on);
}

void ControlPanel::showRtty(bool on) {
    if (!rttyBtn_) return;
    const QSignalBlocker b(rttyBtn_);
    rttyBtn_->setChecked(on);
}

void ControlPanel::showDigital(bool on) {
    QSignalBlocker b(digBtn_);
    digBtn_->setChecked(on);
}

void ControlPanel::showAgcHang(double sec) {
    {
        QSignalBlocker b(agcHang_);
        agcHang_->setValue(std::clamp(static_cast<int>(std::lround(sec * 10.0)), 0, 100));
    }
    agcHangVal_->setText(sec < 0.05 ? QString("off")
                                    : QString("%1 s").arg(sec, 0, 'f', 1));
}

void ControlPanel::showAgcDecay(int rate) {
    {
        QSignalBlocker b(agcDecay_);
        agcDecay_->setValue(std::clamp(rate, 1, 500));
    }
    agcDecayVal_->setText(QString::number(rate));
}

void ControlPanel::showPbt(int pbtHz) {
    {   // slider mirrors radio state without re-emitting; pegs beyond +/-2 kHz
        QSignalBlocker b(pbt_);
        pbt_->setValue(std::clamp(pbtHz, -2000, 2000));
    }
    pbtVal_->setText(QString("%1%2 Hz").arg(pbtHz > 0 ? "+" : "").arg(pbtHz));
    // Make an off-center passband visible at a glance.
    pbtVal_->setStyleSheet(pbtHz == 0 ? "color: #c8d4e0;" : "color: #f0b040;");
}

void ControlPanel::setReducedCatSet(bool reduced) {
    reduced_ = reduced;
    if (rxRow_) rxRow_->setVisible(!reduced);       // the Omni has no sub RX
    if (modeRxRow_) modeRxRow_->setVisible(!reduced);
    const bool on = !reduced;
    const QString tip = on ? QString()
                           : QStringLiteral("Not available on this radio");
    const std::initializer_list<QWidget*> ws = {
        preBtn_,
        agcThr_, agcThrVal_, agcHang_, agcHangVal_, agcDecay_, agcDecayVal_,
        agcGroup_ ? agcGroup_->button(3) : nullptr,   // 'P' — no programmable AGC
    };
    for (QWidget* w : ws) {
        if (!w) continue;
        w->setEnabled(on);
        if (!on) w->setToolTip(tip);
    }
    showRxTarget(subTarget_ && !reduced);           // hw NB / notch: main-only too
    // DIG is the Orion/SignaLink line-in swap (drives the C1 gain group).
    // On the Omni VII it's a trap on BOTH transports: RADIO-mode serial
    // ignores the C1 commands entirely, and in remote it parks the mic gain
    // that TRIP voice depends on (live-found: 0 W FT8 until unlatched).
    // Omni digital lives on the radio's own front controls (serial) or
    // SDR > TX audio > Digital (remote).
    digBtn_->setEnabled(on);
    if (!on)
        digBtn_->setToolTip("Omni VII: choose the TX audio source on the "
                            "radio's front panel (serial), or SDR ▸ TX "
                            "audio ▸ Digital when remote");
}

} // namespace ttc
