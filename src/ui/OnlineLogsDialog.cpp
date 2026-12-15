// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/OnlineLogsDialog.h"

#include <QCheckBox>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMessageBox>
#include <QUrl>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include "log/QslUploader.h"

namespace ttc {

namespace {
const char* kEditBase =
    "QLineEdit { background: #1c2430; color: #cfe0b9; border: 1px solid"
    " #3a4a5e; border-radius: 3px; padding: 5px 8px; font-size: 13px;"
    " font-family: monospace; }";
const char* kEditMissing =
    "QLineEdit { background: #33201c; color: #ffb0a4; border: 1px solid"
    " #8a3a2e; border-radius: 3px; padding: 5px 8px; font-size: 13px;"
    " font-family: monospace; }";
} // namespace

OnlineLogsDialog::OnlineLogsDialog(QslUploader* up, QWidget* parent)
    : QDialog(parent), up_(up) {
    setModal(false);
    setWindowTitle("Setup — Online Logs");
    // No hard pixel width: the row contents set the size, so the dialog
    // fits whatever font metrics the platform brings (a 1010 px pin tuned
    // on Windows squeezed every label on Linux until they clipped).
    setStyleSheet(
        "QDialog { background: #141b24; color: #dde7f0; font-size: 14px; }"
        "QLabel { color: #b8c8d8; font-size: 13px; }"
        "QCheckBox::indicator { width: 17px; height: 17px; }"
        "QPushButton { background: #24303e; color: #dde7f0; border: 1px"
        " solid #3a4a5e; border-radius: 3px; padding: 6px 10px;"
        " font-size: 12px; font-weight: bold; min-width: 104px; }"
        "QPushButton:hover { border-color: #6aa5d8; }");

    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(16, 12, 16, 12);
    v->setSpacing(0);

    grid_ = new QGridLayout;
    grid_->setHorizontalSpacing(16);
    grid_->setVerticalSpacing(0);
    grid_->setColumnMinimumWidth(0, 104);      // service
    grid_->setColumnMinimumWidth(1, 40);       // enable
    grid_->setColumnStretch(2, 1);             // details
    grid_->setColumnMinimumWidth(4, 210);      // result
    // No letter-spacing in these label styles: QSS spacing is invisible to
    // QFontMetrics, so the size hint under-measures and the painted text
    // clips at the right edge ("QTH NICKNA" — live-found on Linux).
    const auto header = [this](int col, const char* t) {
        auto* l = new QLabel(QLatin1String(t), this);
        l->setStyleSheet("QLabel { color: #77869a; font-size: 11px;"
                         " font-weight: 600; }");
        grid_->addWidget(l, 0, col);
    };
    header(0, "SERVICE");
    header(1, "LOG?");
    header(2, "DETAILS");
    header(3, "TEST");
    header(4, "RESULT");
    row_ = 1;

    // Each service occupies two grid rows: a spacer/separator row and the
    // content row — the separator lines are what make it read as a table.
    const auto beginRow = [this](const char* name, const QString& svc,
                                 bool withEnable = true) {
        auto* sep = new QFrame(this);
        sep->setFrameShape(QFrame::HLine);
        sep->setStyleSheet("QFrame { color: #212b38; background: #212b38;"
                           " max-height: 1px; border: none; }");
        grid_->addWidget(sep, row_, 0, 1, 5);
        ++row_;
        grid_->setRowMinimumHeight(row_, 56);
        auto* l = new QLabel(QLatin1String(name), this);
        l->setStyleSheet("QLabel { color: #e6edf5; font-weight: 600;"
                         " font-size: 14px; padding-top: 10px; }");
        grid_->addWidget(l, row_, 0, Qt::AlignTop);
        if (!withEnable) return;
        auto* c = enableBox(svc);
        auto* cw = new QWidget(this);
        auto* cl = new QVBoxLayout(cw);
        cl->setContentsMargins(0, 10, 0, 0);
        cl->addWidget(c);
        cl->addStretch(1);
        grid_->addWidget(cw, row_, 1, Qt::AlignTop);
    };
    const auto detailBox = [this] {
        auto* w = new QWidget(this);
        auto* lay = new QVBoxLayout(w);
        lay->setContentsMargins(0, 8, 0, 8);
        lay->setSpacing(6);
        grid_->addWidget(w, row_, 2);
        return lay;
    };
    const auto lineOf = [](QVBoxLayout* box) {
        auto* h = new QHBoxLayout;
        h->setSpacing(8);
        box->addLayout(h);
        h->addStretch(1);
        return h;
    };
    const auto pair = [this](QHBoxLayout* lay, const char* label,
                             QLineEdit* e) {
        auto* l = new QLabel(QLatin1String(label), this);
        l->setStyleSheet("QLabel { color: #77869a; font-size: 10px; }");
        const int at = lay->count() - 1;       // before the stretch
        lay->insertWidget(at, l);
        lay->insertWidget(at + 1, e);
        lay->insertSpacing(at + 2, 8);
    };
    const auto testCol = [this](std::initializer_list<QPushButton*> btns) {
        auto* w = new QWidget(this);
        auto* lay = new QVBoxLayout(w);
        lay->setContentsMargins(0, 8, 0, 8);
        lay->setSpacing(6);
        for (QPushButton* b : btns) lay->addWidget(b);
        lay->addStretch(1);
        grid_->addWidget(w, row_, 3, Qt::AlignTop);
    };
    const auto resultLabel = [this](const QString& svc) {
        auto* l = new QLabel("—", this);
        l->setWordWrap(true);
        l->setStyleSheet("QLabel { color: #6d7b8c; font-size: 12px;"
                         " padding-top: 12px; }");
        l->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        grid_->addWidget(l, row_, 4, Qt::AlignTop);
        results_.insert(svc, l);
    };
    const auto testBtn = [this](const char* text) {
        auto* b = new QPushButton(QLatin1String(text), this);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    const auto syncBtn = [this, testBtn](const char* svc) {
        auto* b = testBtn("Sync");
        b->setToolTip("Send every QSO this service has not acknowledged\n"
                      "(the number is how many are waiting). Stops on the\n"
                      "first failure; the services dedupe, so a QSO they\n"
                      "already hold just answers 'duplicate'.");
        const QString key = QLatin1String(svc);
        syncBtns_.insert(key, b);
        connect(b, &QPushButton::clicked, this, [this, key] {
            up_->syncService(key);
            refreshPending();
        });
        return b;
    };

    // ---- LoTW ---------------------------------------------------------
    {
        beginRow("LoTW", "lotw");
        auto* box = detailBox();
        auto* r1 = lineOf(box);
        pair(r1, "LOGIN",
             field("lotw/login", "LoTW username", 110, false, this));
        pair(r1, "PASSWORD", field("lotw/password", "", 120, true, this));
        pair(r1, "STATION",
             field("lotw/station", "TQSL station name", 140, false, this));
        auto* r2 = lineOf(box);
        pair(r2, "TQSL PATH",
             field("lotw/tqslPath", "", 340, false, this,
#ifdef Q_OS_WIN
                   "C:/Program Files (x86)/TrustedQSL/tqsl.exe"
#else
                   "tqsl"
#endif
                   ));
        pair(r2, "TQSL PASSWORD",
             field("lotw/tqslPassword", "usually empty", 120, true, this));
        auto* t1 = testBtn("Test Download");
        auto* t2 = testBtn("Test TQSL");
        auto* t3 = testBtn("Sync QSLs");
        t3->setToolTip("Download LoTW's confirmations now and mark the "
                       "matching QSOs\n(also runs by itself shortly after "
                       "every console start)");
        testCol({t1, t2, t3});
        resultLabel("lotw");
        connect(t1, &QPushButton::clicked, this,
                [this] { up_->testLotwDownload(); });
        connect(t2, &QPushButton::clicked, this,
                [this] { up_->testTqsl(); });
        connect(t3, &QPushButton::clicked, this,
                [this] { up_->syncLotwQsls(); });
        ++row_;
    }
    // ---- eQSL ---------------------------------------------------------
    {
        beginRow("eQSL.cc", "eqsl");
        auto* box = detailBox();
        auto* r = lineOf(box);
        pair(r, "USER",
             field("eqsl/user", "eQSL username", 110, false, this));
        pair(r, "PASSWORD", field("eqsl/password", "", 120, true, this));
        pair(r, "QTH NICKNAME",
             field("eqsl/nickname", "optional", 110, false, this));
        auto* t = testBtn("Test");
        auto* sy = syncBtn("eqsl");
        testCol({t, sy});
        resultLabel("eqsl");
        connect(t, &QPushButton::clicked, this,
                [this] { up_->testEqsl(); });
        ++row_;
    }
    // ---- QRZ ----------------------------------------------------------
    {
        beginRow("QRZ.com", "qrz");
        auto* box = detailBox();
        auto* r = lineOf(box);
        pair(r, "LOGBOOK API KEY", field("qrz/key", "", 240, true, this));
        auto* r2 = lineOf(box);
        pair(r2, "XML USER",
             field("qrzweb/user", "website login", 110, false, this));
        pair(r2, "XML PASSWORD",
             field("qrzweb/password", "", 120, true, this));
        auto* note = new QLabel("for the LOG window's QRZ callbook button",
                                this);
        note->setStyleSheet("QLabel { color: #5f6e7e; font-size: 11px; }");
        r2->insertWidget(r2->count() - 1, note);
        auto* t = testBtn("Test");
        auto* sy = syncBtn("qrz");
        testCol({t, sy});
        resultLabel("qrz");
        connect(t, &QPushButton::clicked, this, [this] { up_->testQrz(); });
        ++row_;
    }
    // ---- ClubLog ------------------------------------------------------
    // No application API key from Club Log, so no automatic uploads: write
    // what they have not got as an ADIF file, open their upload page, and
    // mark those QSOs sent once the operator has uploaded it.
    {
        beginRow("ClubLog", "club", false);
        auto* box = detailBox();
        auto* r = lineOf(box);
        auto* note = new QLabel(
            "Upload by hand: Write ADIF saves the QSOs Club Log has not got "
            "and opens its upload page;\nchoose the file there, then press "
            "Mark sent.", this);
        note->setStyleSheet("QLabel { color: #8a99ab; font-size: 12px; }");
        r->insertWidget(r->count() - 1, note);
        auto* w = testBtn("Write ADIF");
        auto* mk = testBtn("Mark sent");
        clubWrite_ = w;
        clubMark_ = mk;
        w->setToolTip("Write every QSO not yet sent to Club Log into\n"
                      "~/clublog-upload.adi, copy that path, and open\n"
                      "Club Log's upload page in the browser");
        mk->setToolTip("After the upload finished on Club Log's page:\n"
                       "record the QSOs in that file as sent");
        testCol({w, mk});
        resultLabel("club");
        connect(w, &QPushButton::clicked, this, [this] {
            QList<qint64> ids;
            const QString path = up_->writeClubLogAdif(&ids);
            if (ids.isEmpty()) {
                onResult("club", !path.isNull() || up_->pendingCount("club") == 0,
                         up_->pendingCount("club") == 0
                             ? QStringLiteral("nothing to send — all sent")
                             : QStringLiteral("could not write the file"));
                return;
            }
            QVariantList keep;
            for (const qint64 id : ids) keep << id;
            QSettings().setValue("up/club/written", keep);
            QGuiApplication::clipboard()->setText(path);
            QDesktopServices::openUrl(QUrl("https://clublog.org/upload.php"));
            onResult("club", true,
                     QString("%1 QSO(s) in %2 (path copied). Upload it on "
                             "Club Log, then Mark sent.")
                         .arg(ids.size()).arg(path));
            refreshPending();
        });
        connect(mk, &QPushButton::clicked, this, [this] {
            QList<qint64> ids;
            for (const QVariant& v :
                 QSettings().value("up/club/written").toList())
                ids << v.toLongLong();
            if (ids.isEmpty()) {
                onResult("club", false, "write the ADIF file first");
                return;
            }
            if (QMessageBox::question(
                    this, "Mark sent",
                    QString("Did Club Log accept the upload?\n\nThis "
                            "records the %1 QSO(s) in clublog-upload.adi "
                            "as sent.").arg(ids.size()))
                != QMessageBox::Yes)
                return;
            const int n = up_->markSent("club", ids);
            QSettings().remove("up/club/written");
            onResult("club", true, QString("%1 QSO(s) marked sent").arg(n));
            refreshPending();
        });
        ++row_;
    }
    // ---- HRDLOG.net ---------------------------------------------------
    {
        beginRow("HRDLOG.net", "hrdlog");
        auto* box = detailBox();
        auto* r = lineOf(box);
        pair(r, "CALLSIGN",
             field("hrdlog/call", "your callsign", 110, false, this));
        pair(r, "UPLOAD CODE", field("hrdlog/code", "", 140, true, this));
        auto* t = testBtn("Check");
        auto* sy = syncBtn("hrdlog");
        testCol({t, sy});
        resultLabel("hrdlog");
        connect(t, &QPushButton::clicked, this,
                [this] { up_->testHrdlogNet(); });
        ++row_;
    }
    // ---- HRD Logbook (local mirror) -----------------------------------
    {
        beginRow("HRD Logbook", "hrd");
        auto* box = detailBox();
        auto* r = lineOf(box);
        pair(r, "IP",
             field("hrd/ip", "", 120, false, this, "127.0.0.1"));
        pair(r, "PORT", field("hrd/port", "", 70, false, this, "7826"));
        auto* t = testBtn("Test");
        testCol({t});
        resultLabel("hrd");
        connect(t, &QPushButton::clicked, this,
                [this] { up_->testLoggerPush("hrd"); });
        ++row_;
    }
    // ---- N1MM+ (local mirror) -----------------------------------------
    {
        beginRow("N1MM Logger+", "n1mm");
        auto* box = detailBox();
        auto* r = lineOf(box);
        pair(r, "IP",
             field("n1mm/ip", "", 120, false, this, "127.0.0.1"));
        pair(r, "PORT", field("n1mm/port", "", 70, false, this, "2333"));
        auto* t = testBtn("Test");
        testCol({t});
        resultLabel("n1mm");
        connect(t, &QPushButton::clicked, this,
                [this] { up_->testLoggerPush("n1mm"); });
        ++row_;
    }

    v->addLayout(grid_);
    v->addSpacing(12);
    auto* foot = new QLabel(
        "Uploads fire the moment LOG QSO is pressed; failures park locally "
        "and go out on the next console start or the Retry button — nothing "
        "retries in the background. Corrections re-send (the services "
        "dedupe). Deletes stay local, by design.", this);
    foot->setWordWrap(true);
    foot->setStyleSheet("QLabel { color: #6d7b8c; font-size: 12px; }");
    v->addWidget(foot);
    v->addSpacing(8);
    auto* retry = new QPushButton("Retry failed uploads", this);
    retry->setToolTip("Re-send every QSO whose last push failed —\n"
                      "nothing retries in the background on its own");
    auto* close = new QPushButton("Close", this);
    auto* fr = new QHBoxLayout;
    fr->addWidget(retry);
    fr->addStretch(1);
    fr->addWidget(close);
    v->addLayout(fr);
    connect(retry, &QPushButton::clicked, this,
            [this] { up_->retryFailedNow(); });
    connect(close, &QPushButton::clicked, this, &QDialog::accept);

    if (up_)
        connect(up_, &QslUploader::serviceResult, this,
                [this](const QString& svc, bool ok, const QString& d) {
                    onResult(svc, ok, d);
                    refreshPending();
                });
    refreshPending();
}

void OnlineLogsDialog::refreshPending() {
    if (!up_) return;
    for (auto it = syncBtns_.begin(); it != syncBtns_.end(); ++it) {
        const int n = up_->pendingCount(it.key());
        it.value()->setText(n > 0 ? QString("Sync (%1)").arg(n)
                                  : QStringLiteral("Sync"));
    }
    if (clubWrite_) {
        const int n = up_->pendingCount("club");
        clubWrite_->setText(n > 0 ? QString("Write ADIF (%1)").arg(n)
                                  : QStringLiteral("Write ADIF"));
    }
    if (clubMark_)
        clubMark_->setEnabled(
            !QSettings().value("up/club/written").toList().isEmpty());
}

QLineEdit* OnlineLogsDialog::field(const QString& key,
                                   const QString& placeholder, int width,
                                   bool secret, QWidget* parent,
                                   const QString& def) {
    // A field with a working default carries the REAL value (seeded into
    // settings), and placeholders are gray DESCRIPTIONS of what belongs
    // here — never example values. A hint that looks like a filled-in
    // answer reads as one, and a red field showing its own default reads
    // as broken (both live-found, 2026-09-01).
    if (!def.isEmpty()
        && QSettings().value("up/" + key).toString().trimmed().isEmpty())
        QSettings().setValue("up/" + key, def);
    auto* e = new QLineEdit(QSettings().value("up/" + key).toString(),
                            parent);
    e->setPlaceholderText(placeholder);
    e->setFixedWidth(width);
    if (secret) e->setEchoMode(QLineEdit::Password);
    const auto paint = [e] {
        e->setStyleSheet(e->text().trimmed().isEmpty() ? kEditMissing
                                                       : kEditBase);
    };
    const bool optional = key.endsWith("tqslPassword")
        || key.endsWith("nickname") || key.startsWith("qrzweb/");
    if (optional) e->setStyleSheet(kEditBase);
    else paint();
    connect(e, &QLineEdit::textChanged, this,
            [key, paint, optional](const QString& t) {
                QSettings().setValue("up/" + key, t.trimmed());
                if (!optional) paint();
            });
    return e;
}

QCheckBox* OnlineLogsDialog::enableBox(const QString& svc) {
    auto* c = new QCheckBox(this);
    c->setChecked(QSettings().value("up/" + svc + "/enabled",
                                    false).toBool());
    connect(c, &QCheckBox::toggled, this, [svc](bool onNow) {
        QSettings().setValue("up/" + svc + "/enabled", onNow);
    });
    return c;
}

void OnlineLogsDialog::onResult(const QString& svc, bool ok,
                                const QString& detail) {
    // LoTW's two tests share the row's label.
    QString key = svc;
    if (svc == "lotw-dl" || svc == "lotw-tqsl") key = "lotw";
    auto* l = results_.value(key);
    if (!l) return;
    l->setText((ok ? "✓ " : "✕ ") + detail);
    l->setStyleSheet(ok ? "QLabel { color: #82de8c; font-size: 12px;"
                          " padding-top: 12px; }"
                        : "QLabel { color: #ff5c46; font-size: 12px;"
                          " padding-top: 12px; }");
}

} // namespace ttc
