// SPDX-License-Identifier: GPL-2.0-or-later
#include "log/HrdSync.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QHostAddress>
#include <QPointer>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QThread>
#include <QTimeZone>
#include <QUuid>

#include <cstdlib>
#include <memory>

#include "log/Adif.h"
#include "log/LogDb.h"

namespace ttc {

namespace {

// Open HRD's Access file on a private connection — read-only unless the
// caller is updateEdited. The caller owns the name and must
// removeDatabase() it after the handle is gone.
bool openMdb(const QString& conn, QString* err, bool writable = false) {
    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC", conn);
    db.setDatabaseName(
        QString("DRIVER={Microsoft Access Driver (*.mdb, *.accdb)};"
                "DBQ=%1;%2")
            .arg(QDir::toNativeSeparators(HrdSync::mdbPath()),
                 writable ? QString() : QStringLiteral("ReadOnly=1;")));
    if (!writable)
        db.setConnectOptions("SQL_ATTR_ACCESS_MODE=SQL_MODE_READ_ONLY");
    if (db.open()) return true;
    if (err) *err = db.lastError().text();
    return false;
}

// Access hands DATETIME back as a zone-less local QDateTime; HRD stores
// UTC wall time in it, so keep the digits and call them UTC.
QDateTime utcOf(const QVariant& v) {
    const QDateTime t = v.toDateTime();
    if (!t.isValid()) return {};
    return QDateTime(t.date(), t.time(), QTimeZone::utc());
}

QString str(const QSqlQuery& q, int i) {
    return q.value(i).isNull() ? QString() : q.value(i).toString().trimmed();
}

const char* kPullCols =
    "COL_PRIMARY_KEY, COL_TIME_ON, COL_CALL, COL_FREQ, COL_BAND, COL_MODE,"
    " COL_SUBMODE, COL_RST_SENT, COL_RST_RCVD, COL_NAME, COL_QTH,"
    " COL_GRIDSQUARE, COL_COUNTRY, COL_CQZ, COL_ITUZ, COL_QSL_RCVD,"
    " COL_LOTW_QSL_RCVD, COL_EQSL_QSL_RCVD, COL_SIG, COL_SIG_INFO,"
    " COL_COMMENT";

// One pull: HRD rows past the watermark as ADIF.
struct PullResult {
    QByteArray adif;
    qint64 maxKey = 0;
    int rows = 0;
    QString err;
};

PullResult readNewRows(qint64 afterKey) {
    PullResult out;
    out.maxKey = afterKey;
    const QString conn = "hrd-pull-" + QUuid::createUuid().toString();
    {
        if (!openMdb(conn, &out.err)) {
            QSqlDatabase::removeDatabase(conn);
            return out;
        }
        QSqlQuery q(QSqlDatabase::database(conn));
        q.setForwardOnly(true);
        if (!q.exec(QString("SELECT %1 FROM TABLE_HRD_CONTACTS_V01"
                            " WHERE COL_PRIMARY_KEY > %2"
                            " ORDER BY COL_PRIMARY_KEY")
                        .arg(QLatin1String(kPullCols))
                        .arg(afterKey))) {
            out.err = q.lastError().text();
        } else {
            while (q.next()) {
                ++out.rows;
                const qint64 key = q.value(0).toLongLong();
                if (key > out.maxKey) out.maxKey = key;
                const QDateTime ts = utcOf(q.value(1));
                const QString call = str(q, 2).toUpper();
                if (!ts.isValid() || call.isEmpty()) continue;
                AdifRecord r;
                r.insert("CALL", call);
                r.insert("QSO_DATE", ts.toString("yyyyMMdd"));
                r.insert("TIME_ON", ts.toString("HHmmss"));
                const qint64 hz = q.value(3).toLongLong();   // HRD: Hz
                if (hz > 0) r.insert("FREQ", QString::number(hz / 1e6, 'f', 6));
                const auto put = [&](const char* k, int i) {
                    const QString v = str(q, i);
                    if (!v.isEmpty()) r.insert(QLatin1String(k), v);
                };
                put("BAND", 4);
                put("MODE", 5);
                put("SUBMODE", 6);
                put("RST_SENT", 7);
                put("RST_RCVD", 8);
                put("NAME", 9);
                put("QTH", 10);
                put("GRIDSQUARE", 11);
                put("COUNTRY", 12);
                if (q.value(13).toInt() > 0) put("CQZ", 13);
                if (q.value(14).toInt() > 0) put("ITUZ", 14);
                put("QSL_RCVD", 15);
                put("LOTW_QSL_RCVD", 16);
                put("EQSL_QSL_RCVD", 17);
                put("SIG", 18);
                put("SIG_INFO", 19);
                put("COMMENT", 20);
                out.adif += Adif::writeRecord(r).toUtf8();
            }
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return out;
}

// HRD's whole log as CALL|BAND -> epoch seconds (the compare side).
QHash<QString, QList<qint64>> readAllKeys(QString* err) {
    QHash<QString, QList<qint64>> have;
    const QString conn = "hrd-check-" + QUuid::createUuid().toString();
    {
        if (!openMdb(conn, err)) {
            QSqlDatabase::removeDatabase(conn);
            return have;
        }
        QSqlQuery q(QSqlDatabase::database(conn));
        q.setForwardOnly(true);
        if (!q.exec("SELECT COL_CALL, COL_BAND, COL_TIME_ON"
                    " FROM TABLE_HRD_CONTACTS_V01")) {
            if (err) *err = q.lastError().text();
        } else {
            while (q.next()) {
                const QDateTime ts = utcOf(q.value(2));
                if (!ts.isValid()) continue;
                have[str(q, 0).toUpper() + '|' + str(q, 1).toUpper()]
                    << ts.toSecsSinceEpoch();
            }
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return have;
}

quint16 hrdPort() {
    return quint16(QSettings().value("up/hrd/port", 7826).toUInt());
}
QString hrdHost() {
    return QSettings().value("up/hrd/ip", "127.0.0.1").toString();
}


// The band a frequency is in, "" outside the ham bands. A log can carry a
// wrong band label; the frequency does not lie.
QString bandOfHz(qint64 hz) {
    static const struct { qint64 lo, hi; const char* name; } bands[] = {
        {1800000, 2000000, "160M"}, {3500000, 4000000, "80M"},
        {5250000, 5450000, "60M"},  {7000000, 7300000, "40M"},
        {10100000, 10150000, "30M"}, {14000000, 14350000, "20M"},
        {18068000, 18168000, "17M"}, {21000000, 21450000, "15M"},
        {24890000, 24990000, "12M"}, {28000000, 29700000, "10M"},
        {50000000, 54000000, "6M"},  {144000000, 148000000, "2M"},
        {420000000, 450000000, "70CM"}};
    for (const auto& b : bands)
        if (hz >= b.lo && hz <= b.hi) return QLatin1String(b.name);
    return {};
}

} // namespace

HrdSync::HrdSync(LogDb* db, const CtyLookup* cty, QObject* parent)
    : QObject(parent), db_(db), cty_(cty) {
    lastKey_ = QSettings().value("log/hrdSyncKey", 0).toLongLong();
    timer_.setInterval(2 * 60 * 1000);
    connect(&timer_, &QTimer::timeout, this, [this] { pull(); });
}

QString HrdSync::mdbPath() {
    const QString set = QSettings().value("log/hrdMdb").toString();
    if (!set.isEmpty()) return set;
    // %APPDATA%\HRDLLC\HRD Logbook\HRD My Logbook.mdb — HRD's default.
    const QString roaming = QDir::fromNativeSeparators(
        QString::fromLocal8Bit(qgetenv("APPDATA")));
    return roaming + "/HRDLLC/HRD Logbook/HRD My Logbook.mdb";
}

void HrdSync::start() {
    if (!QSettings().value("log/hrdSync", true).toBool()) return;
    if (!QFileInfo::exists(mdbPath())) return;   // no HRD on this PC
    timer_.start();
    pullSoon(8000);                              // let startup settle first
}

void HrdSync::pullSoon(int delayMs) {
    QTimer::singleShot(delayMs, this, [this] { pull(); });
}

void HrdSync::pull() {
    if (busy_ || !db_) return;
    // Cheap gate: nothing to read unless HRD's file changed since we last
    // looked (HRD writes it on every saved contact).
    const QFileInfo fi(mdbPath());
    if (!fi.exists()) return;
    static QDateTime lastSeen;
    if (lastKey_ > 0 && fi.lastModified() == lastSeen) return;
    lastSeen = fi.lastModified();

    busy_ = true;
    const qint64 after = lastKey_;
    QPointer<HrdSync> self(this);
    QThread* t = QThread::create([self, after] {
        const PullResult r = readNewRows(after);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, r] {
            if (!self) return;
            self->busy_ = false;
            if (!r.err.isEmpty()) {
                std::fprintf(stderr, "[hrd] can't read HRD's log: %s\n",
                             qPrintable(r.err));
                return;
            }
            if (r.maxKey <= self->lastKey_) return;
            int added = 0;
            if (!r.adif.isEmpty()) {
                QBuffer buf;
                buf.setData(r.adif);
                buf.open(QIODevice::ReadOnly);
                added = self->db_->importAdif(buf, self->cty_);
            }
            self->lastKey_ = r.maxKey;
            QSettings().setValue("log/hrdSyncKey", self->lastKey_);
            std::fprintf(stderr, "[hrd] read %d HRD row(s), %d new to the "
                         "station log\n", r.rows, added);
            if (added > 0) emit self->pulled(added);
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowPriority);
}

void HrdSync::checkMissing() {
    if (busy_ || !db_) return;
    if (!QFileInfo::exists(mdbPath())) {
        emit missingReady({}, "HRD Logbook's log file not found");
        return;
    }
    busy_ = true;
    // The console side is read here, on our own thread, before the worker
    // starts: LogDb's connection belongs to this thread.
    const QList<Qso> mine = db_->allQsos();
    QPointer<HrdSync> self(this);
    QThread* t = QThread::create([self, mine] {
        QString err;
        const auto have = readAllKeys(&err);
        QList<qint64> missing;
        if (err.isEmpty()) {
            for (const Qso& q : mine) {
                const qint64 secs = q.tsUtc.toUTC().toSecsSinceEpoch();
                bool found = false;
                const QString call = q.call.trimmed().toUpper() + '|';
                for (const QString& band : {q.band.trimmed().toUpper(),
                                            bandOfHz(q.freqHz)})
                    for (const qint64 h : have.value(call + band))
                        if (std::llabs(h - secs) <= 600) found = true;
                if (!found) missing << q.id;
            }
        }
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, missing, err] {
            if (!self) return;
            self->busy_ = false;
            emit self->missingReady(missing,
                                    err.isEmpty() ? QString()
                                                  : "can't read HRD's log: " + err);
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowPriority);
}

QByteArray HrdSync::dbAddCommand(const Qso& q) {
    AdifRecord r = LogDb::toAdif(q);
    // HRD wants the frequency in Hz digits, no decimal point.
    if (r.contains("FREQ"))
        r["FREQ"] = QString::number(q.freqHz);
    const QString band = bandOfHz(q.freqHz);
    if (!band.isEmpty()) r["BAND"] = band;
    QString cmd = "db add {";
    for (auto it = r.constBegin(); it != r.constEnd(); ++it) {
        QString v = it.value();
        v.replace('"', '\'');            // a quote would end the value early
        v.replace('\r', ' ').replace('\n', ' ');   // one command, one line
        cmd += it.key() + "=\"" + v + "\" ";
    }
    cmd += "}\r";
    return cmd.toUtf8();
}

namespace {

// HRD hangs up on a client that leaves before its answer, and often on a
// new connection that follows another closely (both found on the air). So
// every command waits for HRD's "[c]", several commands share one
// connection, and a hang-up before any answer is redialled.

// One command, blocking (the edit path: one contact at a time). True when
// HRD answered it; for "db add", only when it says it added it.
bool sendHrdLine(const QByteArray& line) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        QTcpSocket s;
        s.connectToHost(hrdHost(), hrdPort());
        if (!s.waitForConnected(800)) return false;          // not open
        s.write(line);
        s.waitForBytesWritten(800);
        QByteArray reply;
        while (!reply.contains("[c]") && s.waitForReadyRead(5000))
            reply += s.readAll();
        reply += s.readAll();
        if (reply.contains("[c]"))
            return !line.startsWith("db add") || reply.contains("Added");
        if (!reply.isEmpty() || s.state() == QAbstractSocket::ConnectedState)
            return false;                  // answered badly, or never did
        QThread::msleep(300);
    }
    return false;
}

struct HrdTalk {
    QList<QByteArray> lines;
    int next = 0;
    int added = 0;
    int redials = 0;
    bool answered = false;                 // on the current connection
    QByteArray reply;
    QString host;
    quint16 port = 0;
    std::function<void(int, const QString&)> done;
};

void dial(QObject* owner, std::shared_ptr<HrdTalk> talk) {
    auto* sock = new QTcpSocket(owner);
    auto* limit = new QTimer(sock);
    talk->answered = false;
    talk->reply.clear();
    auto close = [sock, limit] {
        limit->stop();
        sock->disconnect();
        sock->disconnectFromHost();
        sock->deleteLater();
    };
    auto write = [sock, limit, talk] {
        talk->reply.clear();
        limit->start(15000);
        sock->write(talk->lines.at(talk->next));
    };
    QObject::connect(sock, &QTcpSocket::connected, sock, write);
    QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, talk, close, write] {
        talk->reply += sock->readAll();
        if (!talk->reply.contains("[c]")) return;
        talk->answered = true;
        if (talk->lines.at(talk->next).startsWith("db add")) {
            if (!talk->reply.contains("Added")) {
                const QString why = QString::fromUtf8(talk->reply).remove("[c]").simplified();
                close();
                talk->done(talk->added, why);
                return;
            }
            ++talk->added;
        }
        if (++talk->next < talk->lines.size()) {
            write();
            return;
        }
        close();
        talk->done(talk->added, QString());
    });
    QObject::connect(sock, &QTcpSocket::errorOccurred, sock,
                     [sock, owner, talk, close](QAbstractSocket::SocketError e) {
        const QString why = sock->errorString();
        const bool hungUp = e == QAbstractSocket::RemoteHostClosedError
                            && !talk->answered && talk->reply.isEmpty();
        close();
        if (hungUp && ++talk->redials <= 20) {
            QTimer::singleShot(500, owner, [owner, talk] { dial(owner, talk); });
            return;
        }
        talk->done(talk->added, e == QAbstractSocket::ConnectionRefusedError
                       ? QStringLiteral("HRD Logbook is not open - start it and try again")
                       : why);
    });
    QObject::connect(limit, &QTimer::timeout, sock, [talk, close] {
        close();
        talk->done(talk->added, QStringLiteral("no answer from HRD Logbook"));
    });
    limit->setSingleShot(true);
    limit->start(15000);
    sock->connectToHost(talk->host, talk->port);
}

} // namespace

void HrdSync::talk(const QList<QByteArray>& lines, QObject* owner,
                   const QString& host, quint16 port,
                   std::function<void(int, const QString&)> done) {
    if (lines.isEmpty()) return;
    auto t = std::make_shared<HrdTalk>();
    t->lines = lines;
    t->host = host;
    t->port = port;
    t->done = std::move(done);
    dial(owner, t);
}

QString HrdSync::updateEdited(const Qso& before, const Qso& now) {
    if (!QFileInfo::exists(mdbPath()))
        return QStringLiteral("HRD: its log file isn't here — not updated");
    QString msg;
    const QString conn = "hrd-edit-" + QUuid::createUuid().toString();
    {
        QString err;
        if (!openMdb(conn, &err, /*writable=*/true)) {
            QSqlDatabase::removeDatabase(conn);
            return "HRD: can't open its log to correct it — " + err;
        }
        QSqlDatabase db = QSqlDatabase::database(conn);
        QSqlQuery q(db);
        q.prepare("SELECT COL_PRIMARY_KEY, COL_TIME_ON FROM"
                  " TABLE_HRD_CONTACTS_V01 WHERE UCASE(COL_CALL)=?"
                  " AND UCASE(COL_BAND)=?");
        q.addBindValue(before.call.trimmed().toUpper());
        q.addBindValue(before.band.trimmed().toUpper());
        QList<qint64> keys;
        const qint64 was = before.tsUtc.toUTC().toSecsSinceEpoch();
        if (q.exec())
            while (q.next())
                if (std::llabs(utcOf(q.value(1)).toSecsSinceEpoch() - was) <= 600)
                    keys << q.value(0).toLongLong();
        q.finish();
        if (keys.size() > 1) {
            msg = QString("HRD: %1 entries match %2 — left alone, correct it "
                          "there").arg(keys.size()).arg(before.call);
        } else if (keys.isEmpty()) {
            msg = sendHrdLine(dbAddCommand(now))
                ? QString("HRD: %1 wasn't there — added").arg(now.call)
                : QString("HRD: %1 isn't there and HRD is closed").arg(now.call);
        } else {
            // Literals, not bound parameters: the Access ODBC driver
            // refuses to bind a timestamp ("Optional feature not
            // implemented", test-found). Strings are quote-doubled.
            const auto lit = [](const QString& s) {
                return "'" + QString(s).replace('\'', "''") + "'";
            };
            // HRD keeps UTC digits in a zone-less DATETIME.
            const QDateTime ts = now.tsUtc.toUTC();
            QString mode = now.mode.trimmed().toUpper(), sub;
            if (mode == "FT4") { mode = "MFSK"; sub = "FT4"; }
            // Key fields always; the rest only when the console has a
            // value, so HRD's own lookups (name, QTH...) aren't blanked.
            QStringList sets = {
                "COL_CALL=" + lit(now.call.trimmed().toUpper()),
                "COL_BAND=" + lit(now.band.trimmed().toUpper()),
                "COL_MODE=" + lit(mode),
                "COL_SUBMODE=" + lit(sub),
                "COL_TIME_ON=#" + ts.toString("yyyy-MM-dd HH:mm:ss") + "#"};
            const auto opt = [&](const char* col, const QString& v) {
                if (v.trimmed().isEmpty()) return;
                sets << QString("%1=%2").arg(QLatin1String(col), lit(v.trimmed()));
            };
            if (now.freqHz > 0)                   // Access INTEGER: Hz
                sets << QString("COL_FREQ=%1").arg(now.freqHz);
            opt("COL_RST_SENT", now.rstS);
            opt("COL_RST_RCVD", now.rstR);
            opt("COL_NAME", now.name);
            opt("COL_QTH", now.qth);
            opt("COL_GRIDSQUARE", now.grid.toUpper());
            opt("COL_COMMENT", now.comment);
            if (!now.pota.trimmed().isEmpty()) {
                opt("COL_SIG", QStringLiteral("POTA"));
                opt("COL_SIG_INFO", now.pota.toUpper());
            }
            QSqlQuery u(db);
            if (u.exec(QString("UPDATE TABLE_HRD_CONTACTS_V01 SET %1"
                               " WHERE COL_PRIMARY_KEY=%2")
                           .arg(sets.join(", ")).arg(keys.first()))
                && u.numRowsAffected() == 1) {
                msg = QString("HRD: %1 corrected in place").arg(now.call);
                sendHrdLine("db refresh\r");   // HRD redraws
            } else {
                msg = "HRD: correction failed — " + u.lastError().text();
            }
        }
    }
    QSqlDatabase::removeDatabase(conn);
    std::fprintf(stderr, "[hrd] %s\n", qPrintable(msg));
    return msg;
}

void HrdSync::sendMissing(const QList<qint64>& ids) {
    if (!db_ || ids.isEmpty() || sending_) return;
    QList<QByteArray> lines;
    for (const qint64 id : ids) {
        const Qso q = db_->qso(id);
        if (q.id >= 0) lines << dbAddCommand(q);
    }
    if (lines.isEmpty()) return;
    const int total = lines.size();
    lines << QByteArrayLiteral("db refresh\r");   // HRD redraws its list
    sending_ = true;
    talk(lines, this, hrdHost(), hrdPort(),
         [this, total](int added, const QString& why) {
        sending_ = false;
        std::fprintf(stderr, "[hrd] added %d of %d %s\n", added, total,
                     qPrintable(why));
        emit pushed(added, added == total ? QString() : why);
    });
}

} // namespace ttc
