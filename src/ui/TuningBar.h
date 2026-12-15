// SPDX-License-Identifier: GPL-3.0-or-later
// The 0-beat tune bar (AetherSDR #1494, GPL-3): a fixed pointer over the
// centre of seven segments and one block that steps along them. Green block
// under the pointer = centred (+/-20 Hz); amber = off, on the side the dial
// is tuned (right = above the signal); no block = no signal. Takes no space
// outside CW. Visual only.
#pragma once
#include <QWidget>
#include "ui/TuningModel.h"

namespace ttc {
class TuningBar : public QWidget {
    Q_OBJECT
public:
    explicit TuningBar(QWidget* parent = nullptr);
    void setReading(const TuningModel::Reading& r);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override;
private:
    TuningModel::Reading r_;
};
} // namespace ttc
