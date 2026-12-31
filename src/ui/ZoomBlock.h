// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QComboBox;
class QHBoxLayout;
class QLabel;
class QSlider;
class QWidget;

namespace ttc {

// The panadapter zoom control: "ZOOM" label + slider (log scale, 0 = full
// span .. 100 = deepest zoom), plus a compact tuning STEP selector (10 Hz /
// 100 Hz / 1 kHz). Builds the widgets only — MainWindow wires them up.
class ZoomBlock {
public:
    explicit ZoomBlock(QWidget* parent);
    QHBoxLayout* layout() const { return row_; }
    QSlider* slider() const { return slider_; }
    QComboBox* stepCombo() const { return stepCombo_; }

private:
    QHBoxLayout* row_;
    QLabel* label_;
    QSlider* slider_;
    QLabel* stepLbl_;
    QComboBox* stepCombo_;
};

} // namespace ttc
