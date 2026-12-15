// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/TuningBar.h"
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <cstdlib>

namespace ttc {
namespace {
constexpr int kSegW = 5, kSegGap = 2, kSegH = 8, kPointerH = 4, kMaxPerSide = 3;
}

TuningBar::TuningBar(QWidget* parent) : QWidget(parent) {
    setObjectName("cap");                 // the decks' shrink loop leaves it
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TranslucentBackground);
}

void TuningBar::setReading(const TuningModel::Reading& r) {
    if (r == r_) return;
    using S = TuningModel::State;
    const bool vis = (r_.state == S::Hidden) != (r.state == S::Hidden);
    r_ = r;
    QString tip;
    switch (r.state) {
    case S::Centered: tip = r.rtty ? "Both RTTY tones centred" : "0-beat: centred on the CW pitch"; break;
    case S::Off:
        tip = r.rtty && (r.lower.state == TuningModel::State::NoSignal
                         || r.upper.state == TuningModel::State::NoSignal)
                  ? QString("RTTY: only one tone steady")
                  : QString("%1: tuned %2 Hz %3").arg(r.rtty ? "RTTY" : "0-beat")
                        .arg(std::abs(r.offsetHz)).arg(r.offsetHz > 0 ? "high" : "low");
        break;
    case S::NoSignal: tip = "0-beat: no steady signal in the filter"; break;
    case S::Hidden: break;
    }
    setToolTip(tip);
    if (vis) updateGeometry();
    update();
}

QSize TuningBar::sizeHint() const {
    const int h = kPointerH + 1 + kSegH;
    if (r_.state == TuningModel::State::Hidden) return {0, h};
    const int n = 2 * kMaxPerSide + 1;
    return {n * kSegW + (n - 1) * kSegGap, h};
}

void TuningBar::paintEvent(QPaintEvent*) {
    using S = TuningModel::State;
    if (r_.state == S::Hidden) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    const int pitch = kSegW + kSegGap;
    const double cx = width() / 2.0;
    const int top = kPointerH + 1;
    const auto scale = [&](double x, int per, S state, int segment) {
        p.setBrush(QColor("#6aa5d8"));
        p.drawPolygon(QPolygonF{{x - kSegW / 2.0, 0.0}, {x + kSegW / 2.0, 0.0},
                                {x, double(kPointerH)}});
        const bool block = state == S::Centered || state == S::Off;
        const QColor on(state == S::Centered ? "#8fd48f" : "#e0b060");
        for (int i = -per; i <= per; ++i) {
            p.setBrush(block && i == segment ? on : QColor("#2a3a4c"));
            p.drawRect(QRectF(x - kSegW / 2.0 + i * pitch, top, kSegW, kSegH));
        }
    };
    if (r_.rtty) {   // the same 7 slots as two halves of 3, middle slot empty
        scale(cx - 2 * pitch, 1, r_.lower.state, r_.lower.segment);
        scale(cx + 2 * pitch, 1, r_.upper.state, r_.upper.segment);
        return;
    }
    scale(cx, std::clamp(r_.segmentsPerSide, 1, kMaxPerSide), r_.state, r_.segment);
}

} // namespace ttc
