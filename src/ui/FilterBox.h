// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QVector>
#include <QWidget>

#include "radio/RadioController.h"

class QLabel;
class QPushButton;

namespace ttc {

// The FILTER sidebar box (2026-12-15): the receive filter's WIDTH as preset
// buttons, after AetherSDR's Orion backend (it declares these per mode, from
// the radio's own range). Stand-alone: nothing here knows a VFO flag.
//
// Deliberately stateless — a click sends the width and nothing else (PBT is
// untouched: the Orion's nominal low-cut is not CAT-readable, so absolute
// edges would fight the overlay), and no width is remembered per mode (that
// memory was pulled 2026-12-09; the radio's own band-stack recall is the only
// one). show*() never emit; the box follows MAIN | SUB from the RECEIVE box.
class FilterBox : public QWidget {
    Q_OBJECT
public:
    explicit FilterBox(QWidget* parent = nullptr);

    // The widths offered for a mode, in the console's units (AM = the
    // indicated audio width, the RF passband is twice it).
    static QVector<int> presetsFor(Mode m);

    void showState(Mode m, int bwHz, bool sub);   // current mode/width/target
    void setLocked(bool locked, const QString& why);   // a mode owns the width

signals:
    void widthRequested(int hz);
    void pbtZeroRequested();

private:
    void rebuild();
    void refreshLabel();

    Mode mode_ = Mode::USB;
    int  bw_ = 0;
    bool sub_ = false, locked_ = false;
    QString why_;
    QVector<int> widths_;
    QVector<QPushButton*> btns_;
    QLabel* readout_ = nullptr;
    QWidget* row_ = nullptr;
    QPushButton* pbtBtn_ = nullptr;
};

} // namespace ttc
