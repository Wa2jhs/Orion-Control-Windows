// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ZoomBlock.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>

namespace ttc {

ZoomBlock::ZoomBlock(QWidget* parent) {
    label_ = new QLabel("ZOOM", parent);
    label_->setStyleSheet("color: #8fa3b8; font-size: 10px; font-weight: bold;");
    slider_ = new QSlider(Qt::Horizontal, parent);
    slider_->setRange(0, 100);
    slider_->setToolTip("Zoom (span) — Ctrl+wheel on the panadapter does the same");
    slider_->setStyleSheet(
        "QSlider::groove:horizontal { height: 4px; background: #2a3644; border-radius: 2px; }"
        "QSlider::handle:horizontal { width: 12px; margin: -5px 0; border-radius: 6px;"
        " background: #6aa5d8; }");

    stepLbl_ = new QLabel("STEP", parent);
    stepLbl_->setStyleSheet("color: #8fa3b8; font-size: 10px; font-weight: bold;");
    stepCombo_ = new QComboBox(parent);
    stepCombo_->setFocusPolicy(Qt::NoFocus);
    stepCombo_->addItem("10 Hz", 10);
    stepCombo_->addItem("100 Hz", 100);
    stepCombo_->addItem("1 kHz", 1000);
    stepCombo_->setCurrentIndex(1);               // default 100 Hz
    stepCombo_->setFixedHeight(19);
    stepCombo_->setToolTip("Tuning step for mouse wheel (hold Shift for 1/10 fine step)");
    stepCombo_->setStyleSheet(
        "QComboBox { background: #1c2430; color: #dbe5f0; border: 1px solid #2a3644;"
        " border-radius: 3px; padding: 0 5px; font-size: 10px; font-weight: bold; }"
        "QComboBox:hover { border-color: #4a5a6e; }"
        "QComboBox::drop-down { border: 0; width: 14px; }"
        "QComboBox QAbstractItemView { background: #141c26; color: #dbe5f0;"
        " selection-background-color: #213d57; border: 1px solid #2a3644; }");

    row_ = new QHBoxLayout;
    row_->setContentsMargins(0, 0, 0, 0);
    row_->addWidget(label_);
    row_->addSpacing(4);
    row_->addWidget(slider_, 1);                    // fills the rest of its column
    row_->addSpacing(8);
    row_->addWidget(stepLbl_);
    row_->addSpacing(4);
    row_->addWidget(stepCombo_);
}

} // namespace ttc
