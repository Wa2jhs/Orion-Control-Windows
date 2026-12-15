// SPDX-License-Identifier: GPL-2.0-or-later
#include "log/QslUploader.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>

#include "log/HrdSync.h"
#include "log/LogDb.h"

namespace ttc {

namespace {
// An empty stored value means "use the default" — the setup dialog writes
// live on every keystroke, so type-then-clear leaves an empty string
// BEHIND the key and QSettings' own default kicks in only for absent
// keys. (Live-found: Test TQSL launched "" and reported a bad path.)
QString cfg(const QString& key, const QString& def = QString()) {
    const QString v = QSettings().value("up/" + key).toString().trimmed();
    return v.isEmpty() ? def : v;
}
bool on(const QString& svc) {
    return QSettings().value("up/" + svc + "/enabled", false).toBool();
}
QString tqslDefault() {
#ifdef Q_OS_WIN
    return QStringLiteral(
        "C:/Program Files (x86)/TrustedQSL/tqsl.exe");
#else
    return QStringLiteral("tqsl");
#endif
}
// Query strings are built by hand — QUrlQuery re-encodes on output, which
// double-encodes anything passed through toPercentEncoding first.
QByteArray enc(const QString& s) {
    return QUrl::toPercentEncoding(s);
}
} // namespace

QslUploader::QslUploader(LogDb* db, QObject* parent)
    : QObject(parent), db_(db) {
    net_ = new QNetworkAccessManager(this);
    // Every result also becomes a line in the scrolling traffic print.
    connect(this, &QslUploader::serviceResult, this,
            [this](const QString& svc, bool ok, const QString& d) {
                const QString line =
                    QDateTime::currentDateTimeUtc().toString("HH:mm:ss ")
                    + (ok ? QStringLiteral("✓ ") : QStringLiteral("✕ "))
                    + svc + "  " + d;
                traffic_.append(line);
                while (traffic_.size() > 100) traffic_.removeFirst();
                emit trafficLine(line);
            });
    // One catch-up sweep after startup (QSOs logged while a service was
    // down); beyond that, failures wait for the Retry button — no
    // periodic background retrying (operator's call).
    sweepSoon(15000);
    // And one QSL download, cqrlog-style, once the startup dust settles.
    QTimer::singleShot(25000, this, [this] {
        if (on("lotw")) syncLotwQsls();
    });
}

void QslUploader::syncLotwQsls() {
    const QString user = cfg("lotw/login"), pass = cfg("lotw/password");
    if (user.isEmpty() || pass.isEmpty()) {
        emit serviceResult("lotw", false,
                           "QSL sync needs the LoTW login + password");
        return;
    }
    const QString since =
        cfg("lotw/qslSince", QStringLiteral("1900-01-01"));
    QUrl url("https://lotw.arrl.org/lotwuser/lotwreport.adi");
    url.setQuery(QString::fromLatin1(
                     "login=" + enc(user) + "&password=" + enc(pass)
                     + "&qso_query=1&qso_qsl=yes&qso_qslsince="
                     + enc(since)),
                 QUrl::StrictMode);
    QNetworkReply* rep = net_->get(QNetworkRequest(url));
    connect(rep, &QNetworkReply::finished, this, [this, rep] {
        rep->deleteLater();
        const QByteArray body = rep->readAll();
        if (rep->error() != QNetworkReply::NoError) {
            emit serviceResult("lotw", false,
                               "QSL sync: " + rep->errorString());
            return;
        }
        if (body.contains("password incorrect")
            || body.contains("Username/password")) {
            emit serviceResult("lotw", false,
                               "QSL sync: LoTW rejected the login");
            return;
        }
        const auto recs = Adif::parseBytes(body);
        const int n = db_ ? db_->applyLotwConfirmations(recs) : 0;
        // Watermark a day back so a slow LoTW batch is never skipped.
        QSettings().setValue(
            "up/lotw/qslSince",
            QDate::currentDate().addDays(-1).toString("yyyy-MM-dd"));
        emit serviceResult(
            "lotw", true,
            n > 0 ? QString("QSL sync: %1 new confirmation(s)").arg(n)
                  : QString("QSL sync: no new confirmations (%1 in the"
                            " report)").arg(recs.size()));
    });
}

void QslUploader::pushQso(qint64 id) {
    if (!db_ || id < 0) return;
    const Qso q = db_->qso(id);
    if (q.id < 0) return;
    for (const char* svc : {"eqsl", "qrz", "hrdlog"})
        if (on(QLatin1String(svc))) pushHttp(q, QLatin1String(svc));
    if (on("lotw")) runTqslBatch();
    mirrorToLoggers(q);
}

void QslUploader::repushQso(qint64 id) {
    if (!db_ || id < 0) return;
    db_->resetUploadStates(id);
    const Qso q = db_->qso(id);
    if (q.id < 0) return;
    for (const char* svc : {"eqsl", "qrz", "hrdlog"})
        if (on(QLatin1String(svc))) pushHttp(q, QLatin1String(svc), true);
    if (on("lotw")) runTqslBatch();
    // Not to HRD: its command port can only add, so an edit there became
    // a second entry. MainWindow corrects HRD's copy via
    // HrdSync::updateEdited instead.
    mirrorToLoggers(q, /*hrd=*/false);
}

void QslUploader::sweepSoon(int delayMs) {
    QTimer::singleShot(delayMs, this, [this] { sweep(); });
}

void QslUploader::sweep(const QString& only) {
    if (!db_) return;
    if (sweepInFlight_ > 0) return;        // the running sweep carries on
    sweepOnly_ = only;
    sweepSent_ = 0;
    sweepFull_ = false;
    sweepFailed_ = false;
    for (const char* svc : {"eqsl", "qrz", "hrdlog"}) {
        if (!only.isEmpty() && only != QLatin1String(svc)) continue;
        if (!on(QLatin1String(svc))) continue;
        const auto pend = db_->pendingUploads(QLatin1String(svc), 10);
        if (pend.size() >= 10) sweepFull_ = true;
        for (const Qso& q : pend)
            pushHttp(q, QLatin1String(svc), false, true);
    }
    if (only.isEmpty() && on("lotw")) runTqslBatch();
}

int QslUploader::pendingCount(const QString& svc) const {
    return db_ ? db_->pendingCount(svc) : 0;
}

QString QslUploader::writeClubLogAdif(QList<qint64>* ids) {
    if (!db_) return QString();
    const auto pend = db_->pendingUploads("club", 1000000);
    if (pend.isEmpty()) return QString();
    const QString path = QDir::homePath() + "/clublog-upload.adi";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return QString();
    f.write(Adif::fileHeader().toUtf8());
    for (const Qso& q : pend) {
        f.write((adifFor(q, "club") + "\n").toUtf8());
        if (ids) ids->push_back(q.id);
    }
    f.close();
    return path;
}

int QslUploader::markSent(const QString& svc, const QList<qint64>& ids) {
    int n = 0;
    if (db_)
        for (const qint64 id : ids)
            if (db_->setUploadState(id, svc, 'Y')) ++n;
    return n;
}

int QslUploader::syncService(const QString& svc) {
    const int n = pendingCount(svc);
    if (n == 0) {
        emit serviceResult(svc, true, "nothing pending — all sent");
        return 0;
    }
    if (!on(svc)) {
        emit serviceResult(svc, false, "tick the box to turn this service on");
        return n;
    }
    if (sweepInFlight_ > 0) {
        emit serviceResult(svc, true, "already sending…");
        return n;
    }
    emit serviceResult(svc, true, QString("sending %1 QSO(s)…").arg(n));
    sweep(svc);
    return n;
}

QString QslUploader::adifFor(const Qso& q, const QString& svc) const {
    AdifRecord r = LogDb::toAdif(q);
    // QSL-received flags describe MY log, not the outgoing report.
    r.remove("QSL_RCVD");
    r.remove("LOTW_QSL_RCVD");
    r.remove("EQSL_QSL_RCVD");
    if (svc == "qrz") {                 // the QRZ API rejects these fields
        r.remove("POTA_REF");
        r.remove("SIG");
        r.remove("SIG_INFO");
    }
    return Adif::writeRecord(r).trimmed();
}

void QslUploader::pushHttp(const Qso& q, const QString& svc, bool replace,
                           bool fromSweep) {
    const QString adif = adifFor(q, svc);
    const qint64 id = q.id;
    QNetworkReply* rep = nullptr;

    if (svc == "eqsl") {
        const QString user = cfg("eqsl/user"), pass = cfg("eqsl/password");
        if (user.isEmpty() || pass.isEmpty()) return;
        QByteArray qs = "ADIFData="
            + enc("<PROGRAMID:14>tentec-console <EOH>\r\n" + adif)
            + "&EQSL_USER=" + enc(user) + "&EQSL_PSWD=" + enc(pass);
        const QString nick = cfg("eqsl/nickname");
        if (!nick.isEmpty()) qs += "&EQSL_QTH_NICKNAME=" + enc(nick);
        QUrl url("https://www.eQSL.cc/qslcard/importADIF.cfm");
        url.setQuery(QString::fromLatin1(qs), QUrl::StrictMode);
        rep = net_->get(QNetworkRequest(url));
    } else if (svc == "qrz") {
        const QString key = cfg("qrz/key");
        if (key.isEmpty()) return;
        QNetworkRequest req(QUrl("https://logbook.qrz.com/api"));
        req.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");
        QByteArray body =
            "KEY=" + enc(key) + "&ACTION=INSERT&ADIF=" + enc(adif);
        if (replace) body += "&OPTION=REPLACE";
        rep = net_->post(req, body);
    } else if (svc == "hrdlog") {
        const QString call = cfg("hrdlog/call"), code = cfg("hrdlog/code");
        if (call.isEmpty() || code.isEmpty()) return;
        QNetworkRequest req(QUrl("https://www.hrdlog.net/NewEntry.aspx"));
        req.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");
        const QByteArray body = "Callsign=" + enc(call) + "&Code="
            + enc(code) + "&App=tentec-console&ADIFData=" + enc(adif);
        rep = net_->post(req, body);
    }
    if (!rep) return;
    if (fromSweep) { ++sweepInFlight_; ++sweepSent_; }

    const QString call = q.call;
    connect(rep, &QNetworkReply::finished, this,
            [this, rep, svc, id, call, replace, fromSweep] {
        rep->deleteLater();
        const QString body = QString::fromUtf8(rep->readAll());
        bool ok = rep->error() == QNetworkReply::NoError;
        bool dupe = false;
        QString why = ok ? QString() : rep->errorString();
        if (ok) {
            if (svc == "eqsl") {
                if (body.contains("Duplicate", Qt::CaseInsensitive))
                    dupe = true;                  // already there = delivered
                else if (body.contains("Error", Qt::CaseInsensitive)
                         || body.contains("No such",  Qt::CaseInsensitive)) {
                    ok = false;
                    why = body.contains("Username", Qt::CaseInsensitive)
                        ? "eQSL rejected the credentials"
                        : "eQSL rejected the record";
                }
            } else if (svc == "qrz") {
                if (body.contains("STATUS=FAIL", Qt::CaseInsensitive)) {
                    if (body.contains("duplicate", Qt::CaseInsensitive))
                        dupe = true;
                    else {
                        ok = false;
                        why = "QRZ: " + body.left(120);
                    }
                }
            }
            // club/hrdlog: HTTP success is the acknowledgment we get.
        }
        db_->setUploadState(id, svc, ok ? QChar('Y') : QChar('E'));
        if (fromSweep) {
            if (!ok) sweepFailed_ = true;
            if (--sweepInFlight_ == 0 && sweepFull_ && !sweepFailed_
                && sweepSent_ > 0)
                QTimer::singleShot(1000, this, [this] { sweep(sweepOnly_); });
        }
        // Every outcome is announced — accepted, duplicate, or failed —
        // GridTracker-style, so the operator sees each QSO land.
        emit serviceResult(svc, ok,
                           ok ? call + (dupe ? " — duplicate, already there"
                                      : replace ? " corrected" : " accepted")
                              : call + ": " + why);
    });
}

void QslUploader::runTqslBatch() {
    if (tqslRunning_ || !db_) return;
    const QString station = cfg("lotw/station");
    const QString tqsl = cfg("lotw/tqslPath", tqslDefault());
    if (station.isEmpty()) return;
    const auto pend = db_->pendingUploads("lotw", 100);
    if (pend.isEmpty()) return;

    QString text = "<PROGRAMID:14>tentec-console <EOH>\n";
    QList<qint64> ids;
    for (const Qso& q : pend) {
        text += Adif::writeRecord(LogDb::toAdif(q));
        ids.push_back(q.id);
    }
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString path = dir + QString("/ttc-lotw-%1.adi")
                                   .arg(QCoreApplication::applicationPid());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(text.toUtf8());
    f.close();

    QStringList args{"-a", "all", "-l", station};
    const QString pw = cfg("lotw/tqslPassword");
    if (!pw.isEmpty()) { args << "-p" << pw; }
    args << "-q" << "-x" << "-d" << "-u" << path;

    tqslRunning_ = true;
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this,
            [this, p, path, ids](int code, QProcess::ExitStatus st) {
        const QString err = QString::fromUtf8(p->readAllStandardError());
        p->deleteLater();
        tqslRunning_ = false;
        QFile::remove(path);
        const bool dupes = err.contains("duplicate", Qt::CaseInsensitive);
        const bool ok = st == QProcess::NormalExit
            && (err.contains("Final Status: Success") || dupes
                || code == 0);
        for (const qint64 id : ids)
            db_->setUploadState(id, "lotw", ok ? QChar('Y') : QChar('E'));
        if (ok)
            emit serviceResult(
                "lotw", true,
                dupes ? QString("%1 QSO(s) — duplicates, already at LoTW")
                            .arg(ids.size())
                      : QString("%1 QSO(s) signed and uploaded")
                            .arg(ids.size()));
        else
            emit serviceResult(
                "lotw", false,
                err.isEmpty() ? QString("tqsl exit %1").arg(code)
                              : err.right(160).trimmed());
    });
    connect(p, &QProcess::errorOccurred, this,
            [this, p, path, ids](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;   // finished handles others
        p->deleteLater();
        tqslRunning_ = false;
        QFile::remove(path);
        for (const qint64 id : ids) db_->setUploadState(id, "lotw", 'E');
        emit serviceResult("lotw", false, "can't run tqsl — check the path");
    });
    p->start(tqsl, args);
    QTimer::singleShot(60000, p, [p] {
        if (p->state() != QProcess::NotRunning) p->kill();
    });
}

void QslUploader::mirrorToLoggers(const Qso& q, bool hrd) {
    // N1MM+: a raw ADIF record as one UDP datagram (WSJT-X convention).
    if (on("n1mm")) {
        const QString ip = cfg("n1mm/ip", "127.0.0.1");
        const quint16 port =
            quint16(QSettings().value("up/n1mm/port", 2333).toUInt());
        QUdpSocket s;
        s.writeDatagram(adifFor(q, "n1mm").toUtf8(), QHostAddress(ip), port);
    }
    // HRD Logbook: its TCP command console ("db add {F=\"v\" ...}").
    if (hrd && on("hrd")) {
        const QString ip = cfg("hrd/ip", "127.0.0.1");
        const quint16 port =
            quint16(QSettings().value("up/hrd/port", 7826).toUInt());
        // Same command HrdSync's catch-up sends.
        const QByteArray cmd = HrdSync::dbAddCommand(q);
        auto* sock = new QTcpSocket(this);
        connect(sock, &QTcpSocket::connected, this, [sock, cmd] {
            sock->write(cmd);
            sock->flush();
            sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock,
                &QObject::deleteLater);
        connect(sock, &QTcpSocket::errorOccurred, this,
                [this, sock](QAbstractSocket::SocketError) {
            emit serviceResult("hrd", false,
                               "HRD Logbook not reachable: "
                                   + sock->errorString());
            sock->deleteLater();
        });
        sock->connectToHost(ip, port);
    }
}

// ---- Setup-window tests ----------------------------------------------

void QslUploader::testLotwDownload() {
    const QString user = cfg("lotw/login"), pass = cfg("lotw/password");
    if (user.isEmpty() || pass.isEmpty()) {
        emit serviceResult("lotw-dl", false, "enter LoTW login + password");
        return;
    }
    QUrl url("https://lotw.arrl.org/lotwuser/lotwreport.adi");
    url.setQuery(QString::fromLatin1(
                     "login=" + enc(user) + "&password=" + enc(pass)
                     + "&qso_query=1&qso_qsosince=2100-01-01"),
                 QUrl::StrictMode);                  // auth check, no data
    QNetworkReply* rep = net_->get(QNetworkRequest(url));
    connect(rep, &QNetworkReply::finished, this, [this, rep] {
        rep->deleteLater();
        const QString body = QString::fromUtf8(rep->readAll());
        if (rep->error() != QNetworkReply::NoError)
            emit serviceResult("lotw-dl", false, rep->errorString());
        else if (body.contains("password incorrect", Qt::CaseInsensitive)
                 || body.contains("Username/password", Qt::CaseInsensitive))
            emit serviceResult("lotw-dl", false, "LoTW rejected the login");
        else
            emit serviceResult("lotw-dl", true, "logged in OK");
    });
}

void QslUploader::testTqsl() {
    const QString tqsl = cfg("lotw/tqslPath", tqslDefault());
    auto* p = new QProcess(this);
    connect(p, &QProcess::finished, this,
            [this, p](int code, QProcess::ExitStatus st) {
        const QString err =
            QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        // tqsl -q -v prints the version to stderr and exits NONZERO even
        // when perfectly healthy (live-verified: 2.7.3 exits 255) — the
        // version line is the success signal, not the exit code.
        if (st != QProcess::NormalExit
            || !err.contains("TQSL Version", Qt::CaseInsensitive))
            emit serviceResult("lotw-tqsl", false,
                               err.isEmpty()
                                   ? QString("tqsl exit %1").arg(code)
                                   : err.left(120));
        else {
            QString d = err.left(80);
            const QString pw = cfg("lotw/tqslPassword");
            d += pw.isEmpty() ? " · no key password (correct for this"
                                " station's certificates)"
                              : " · key password set";
            emit serviceResult("lotw-tqsl", true, d);
        }
    });
    connect(p, &QProcess::errorOccurred, this,
            [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        emit serviceResult("lotw-tqsl", false,
                           "can't run tqsl — check the path");
        p->deleteLater();
    });
    p->start(tqsl, {"-q", "-v"});
}

void QslUploader::testEqsl() {
    const QString user = cfg("eqsl/user"), pass = cfg("eqsl/password");
    if (user.isEmpty() || pass.isEmpty()) {
        emit serviceResult("eqsl", false, "enter eQSL user + password");
        return;
    }
    QUrl url("https://www.eQSL.cc/qslcard/DownloadInBox.cfm");
    url.setQuery(QString::fromLatin1("UserName=" + enc(user) + "&Password="
                                     + enc(pass) + "&RcvdSince=21000101"),
                 QUrl::StrictMode);
    QNetworkReply* rep = net_->get(QNetworkRequest(url));
    connect(rep, &QNetworkReply::finished, this, [this, rep] {
        rep->deleteLater();
        const QString body = QString::fromUtf8(rep->readAll());
        if (rep->error() != QNetworkReply::NoError)
            emit serviceResult("eqsl", false, rep->errorString());
        else if (body.contains("No such Username", Qt::CaseInsensitive)
                 || body.contains("incorrect password",
                                  Qt::CaseInsensitive))
            emit serviceResult("eqsl", false, "eQSL rejected the login");
        else
            emit serviceResult("eqsl", true, "logged in OK");
    });
}

void QslUploader::testQrz() {
    const QString key = cfg("qrz/key");
    if (key.isEmpty()) {
        emit serviceResult("qrz", false, "enter the logbook API key");
        return;
    }
    QNetworkRequest req(QUrl("https://logbook.qrz.com/api"));
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  "application/x-www-form-urlencoded");
    QNetworkReply* rep =
        net_->post(req, "KEY=" + enc(key) + "&ACTION=STATUS");
    connect(rep, &QNetworkReply::finished, this, [this, rep] {
        rep->deleteLater();
        const QString body = QString::fromUtf8(rep->readAll());
        if (rep->error() != QNetworkReply::NoError)
            emit serviceResult("qrz", false, rep->errorString());
        else if (body.contains("RESULT=OK", Qt::CaseInsensitive)) {
            QString n;
            for (const QString& kv : body.split('&'))
                if (kv.startsWith("COUNT=")) n = kv.mid(6);
            emit serviceResult("qrz", true,
                               n.isEmpty() ? "key OK"
                                           : n + " records in the logbook");
        } else
            emit serviceResult("qrz", false,
                               "QRZ rejected the key: " + body.left(100));
    });
}

void QslUploader::testHrdlogNet() {
    // hrdlog.net has no cheap auth probe that doesn't insert a QSO; the
    // honest test is field presence (the first real upload proves it).
    const QString call = cfg("hrdlog/call"), code = cfg("hrdlog/code");
    if (call.isEmpty() || code.isEmpty())
        emit serviceResult("hrdlog", false, "enter callsign + upload code");
    else
        emit serviceResult("hrdlog", true,
                           "fields set — verified on first upload");
}

void QslUploader::testLoggerPush(const QString& svc) {
    const QString ip = cfg(svc + "/ip", "127.0.0.1");
    const quint16 port = quint16(QSettings()
        .value("up/" + svc + "/port", svc == "hrd" ? 7826 : 2333).toUInt());
    auto* sock = new QTcpSocket(this);
    connect(sock, &QTcpSocket::connected, this, [this, sock, svc] {
        emit serviceResult(svc, true, "reachable");
        sock->disconnectFromHost();
        sock->deleteLater();
    });
    connect(sock, &QTcpSocket::errorOccurred, this,
            [this, sock, svc](QAbstractSocket::SocketError) {
        emit serviceResult(svc, false,
                           svc == "n1mm"
                               ? "nothing listening (UDP is fire-and-forget;"
                                 " this checks a TCP listener)"
                               : "not reachable: " + sock->errorString());
        sock->deleteLater();
    });
    sock->connectToHost(ip, port);
}

} // namespace ttc
