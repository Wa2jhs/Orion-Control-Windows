// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/FilterBox.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <cstdlib>

namespace ttc {

namespace {
QString label(int hz) {
    return hz >= 1000 ? QString("%1K").arg(hz / 1000.0, 0, 'f', (hz % 1000) ? 1 : 0)
                      : QString::number(hz);
}
}  // namespace

QVector<int> FilterBox::presetsFor(Mode m) {
    switch (m) {
        case Mode::CWU:
        case Mode::CWL: return {250, 500, 1000, 1800};
        // AetherSDR lists the RF widths 6/9/12 kHz; ours are the indicated
        // (audio) widths, half of those, plus the radio's 9000 ceiling.
        case Mode::AM:  return {3000, 4500, 6000, 9000};
        case Mode::FM:  return {6000};
        default:        return {1800, 2400, 2800, 3000, 3200, 3600, 4000, 6000};
    }
}

FilterBox::FilterBox(QWidget* parent) : QWidget(parent) {
    setStyleSheet(
        "QWidget { background: transparent; color: #c8d4e0; font-size: 11px; }"
        "QPushButton { background: #1c2430; border: 1px solid #2a3644;"
        " border-radius: 3px; color: #c8d4e0; font-size: 11px; padding: 0; }"
        "QPushButton:hover { border-color: #4a5a6e; }"
        "QPushButton:checked { background: #2a5d9f; border-color: #4a8adf; color: white; }"
        "QPushButton:disabled { color: #4a5663; }");
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(8, 6, 8, 6);
    v->setSpacing(5);
    auto* head = new QHBoxLayout;
    readout_ = new QLabel;
    readout_->setStyleSheet("color: #8fa3b8; font-size: 10px; font-weight: bold;");
    pbtBtn_ = new QPushButton("CENTER");
    pbtBtn_->setFocusPolicy(Qt::NoFocus);
    pbtBtn_->setFixedHeight(22);
    pbtBtn_->setFixedWidth(58);
    pbtBtn_->setToolTip("PBT back to 0 — recenter the passband (width kept)");
    connect(pbtBtn_, &QPushButton::clicked, this, &FilterBox::pbtZeroRequested);
    head->addWidget(readout_, 1);
    head->addWidget(pbtBtn_);
    v->addLayout(head);
    row_ = new QWidget;
    auto* grid = new QGridLayout(row_);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(4);
    v->addWidget(row_);
    rebuild();
}

void FilterBox::rebuild() {
    for (auto* b : btns_) delete b;
    btns_.clear();
    delete row_->layout();
    widths_ = presetsFor(mode_);
    auto* l = new QGridLayout(row_);
    l->setContentsMargins(0, 0, 0, 0);
    l->setHorizontalSpacing(4);
    l->setVerticalSpacing(4);
    const int n = widths_.size();
    const int cols = (n <= 5) ? qMax(1, n) : (n + 1) / 2;
    for (int i = 0; i < n; ++i) {
        const int w = widths_[i];
        auto* b = new QPushButton(label(w));
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedHeight(26);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setToolTip(mode_ == Mode::AM
                          ? QString("%1 Hz audio width (%2 Hz on the air)").arg(w).arg(2 * w)
                          : QString("%1 Hz").arg(w));
        connect(b, &QPushButton::clicked, this, [this, w] {
            if (!locked_) emit widthRequested(w);
            refreshLabel();     // snap the lit button back to the real width
        });
        l->addWidget(b, i / cols, i % cols);
        btns_.push_back(b);
    }
    refreshLabel();
}

void FilterBox::showState(Mode m, int bwHz, bool sub) {
    const bool remake = (m != mode_);
    mode_ = m; bw_ = bwHz; sub_ = sub;
    if (remake) rebuild(); else refreshLabel();
}

void FilterBox::setLocked(bool locked, const QString& why) {
    if (locked == locked_ && why == why_) return;
    locked_ = locked; why_ = why;
    refreshLabel();
}

void FilterBox::refreshLabel() {
    readout_->setText(QString("%1  %2 Hz%3")
                          .arg(sub_ ? "SUB" : "MAIN").arg(bw_)
                          .arg(locked_ ? "  · " + why_ : QString()));
    for (int i = 0; i < btns_.size(); ++i) {
        btns_[i]->setEnabled(!locked_);
        QSignalBlocker b(btns_[i]);
        btns_[i]->setChecked(widths_[i] == bw_);
    }
    pbtBtn_->setEnabled(!locked_ && !sub_);   // PBT is main-only
}

} // namespace ttc
