// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/VfoBlock.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/FrequencyDisplay.h"

namespace ttc {

VfoBlock::VfoBlock(FrequencyDisplay* disp, int vfo, QWidget* parent)
    : disp_(disp), parent_(parent) {
    auto* col = new QVBoxLayout;
    col_ = col;
    col->setSpacing(3);
    col->addWidget(disp_);
    // Volume + mute right below the readout (KE9NS-style rounded buttons,
    // matching the sidebar controls).
    // Volume on its own row so −, slider, +, and the 0-255 readout never
    // crowd or overlap in the 300 px Panel sidebar; buttons sit cleanly below.
    auto* volRow = new QHBoxLayout;
    volRow->setSpacing(6);
    vol_ = new QSlider(Qt::Horizontal, parent);
    vol_->setRange(0, 100);
    vol_->setSingleStep(1);
    vol_->setPageStep(5);
    vol_->setMinimumWidth(80);
    vol_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    vol_->setFixedHeight(20);
    vol_->setFocusPolicy(Qt::NoFocus);
    vol_->setStyleSheet(
        "QSlider::groove:horizontal { height: 5px; background: #2a3644; border-radius: 2px;"
        " margin: 0 2px; }"
        "QSlider::handle:horizontal { width: 14px; margin: -5px 0; border-radius: 7px;"
        " background: #6aa5d8; }");
    auto makeStepBtn = [this, parent](const char* txt, int delta) {
        auto* b = new QToolButton(parent);
        b->setText(QString::fromUtf8(txt));
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(19, 19);
        b->setAutoRepeat(true);
        b->setAutoRepeatDelay(350);
        b->setAutoRepeatInterval(60);
        b->setToolTip(delta < 0 ? "Decrease volume by 1" : "Increase volume by 1");
        b->setStyleSheet(
            "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
            " border-radius: 3px; color: #c8d4e0; font-size: 11px; font-weight: bold;"
            " padding: 0; }"
            "QToolButton:hover { border-color: #4a5a6e; }"
            "QToolButton:pressed { background: #2a3c52; }");
        QObject::connect(b, &QToolButton::clicked, parent, [this, delta] {
            if (vol_->isEnabled()) vol_->setValue(vol_->value() + delta);
        });
        return b;
    };
    auto* volDown = makeStepBtn("\xe2\x88\x92", -1);
    auto* volUp   = makeStepBtn("+", +1);
    volLbl_ = new QLabel("--", parent);
    volLbl_->setFixedWidth(26);
    volLbl_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    volLbl_->setStyleSheet("color: #8fa3b8; font-size: 11px; font-weight: bold;");
    mute_ = new QToolButton(parent);
    mute_->setText("MUTE");
    mute_->setCheckable(true);
    mute_->setFocusPolicy(Qt::NoFocus);
    mute_->setFixedHeight(19);
    mute_->setStyleSheet(
        "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
        " border-radius: 3px; color: #8fa3b8; font-size: 10px; font-weight: bold;"
        " padding: 0 8px; }"
        "QToolButton:hover { border-color: #4a5a6e; }"
        "QToolButton:checked { background: #8a2727; border-color: #e05d5d;"
        " color: #ffecec; }");
    // LOCK: MainWindow sends the Orion's *AL/*BL (freezes the front-panel
    // knob) and refuses its own tune gestures on that VFO — the radio still
    // accepts CAT tuning while locked (live-verified), so both sides have
    // to hold the line.
    lock_ = new QToolButton(parent);
    lock_->setText("LOCK");
    lock_->setCheckable(true);
    lock_->setFocusPolicy(Qt::NoFocus);
    lock_->setFixedHeight(19);
    lock_->setToolTip(QString("Lock VFO %1: front-panel knob and all "
                              "console tuning (filter edges stay live)")
                          .arg(vfo == 0 ? 'A' : 'B'));
    lock_->setStyleSheet(
        "QToolButton { background: #1c2430; border: 1px solid #2a3644;"
        " border-radius: 3px; color: #8fa3b8; font-size: 10px; font-weight: bold;"
        " padding: 0 8px; }"
        "QToolButton:hover { border-color: #4a5a6e; }"
        "QToolButton:checked { background: #8a6a27; border-color: #e0b45d;"
        " color: #fff6e0; }");
    volRow->addWidget(volDown);
    volRow->addWidget(vol_, 1);
    volRow->addWidget(volUp);
    volRow->addWidget(volLbl_);
    col->addLayout(volRow);

    row_ = new QHBoxLayout;
    row_->setSpacing(6);
    row_->addWidget(mute_);
    row_->addWidget(lock_);
    row_->addStretch(1);
    col->addLayout(row_);
}

void VfoBlock::addRowButton(QToolButton* b) {
    b->setParent(parent_);
    // Keep the trailing stretch on the right so CTUN/VIEW sit directly beside LOCK.
    row_->insertWidget(row_->count() - 1, b);
}

} // namespace ttc
