// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QString>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace ttc {

class LogDb;
struct Qso;

// GridTracker-style instant uploads: the moment a QSO lands in the log it
// is pushed to every enabled online service, and every outcome is
// ANNOUNCED — accepted, duplicate, or failed (operator's call 2026-09-01:
// confirmations must be visible, like GridTracker's traffic lines).
// Per-QSO state rides in LogDb's up_* columns ('' pending, 'Y' delivered
// — a duplicate counts as delivered and is never re-sent, 'E' failed).
// There is NO periodic retry loop (operator's explicit dislike): one
// catch-up sweep shortly after startup collects QSOs logged while a
// service was down, and retryFailedNow() is wired to a button for the
// rest. Corrections re-send and the services dedupe; deletes stay local
// by design (operator's accepted trade).
//
// Services (settings under up/<svc>/...):
//   lotw    tqsl CLI:  -a all -l <station> [-p pw] -q -x -d -u <file>
//           (batched: one temp ADIF per sweep; "Final Status: Success"
//            or an all-duplicates report both count as delivered)
//   eqsl    GET  eQSL.cc/qslcard/importADIF.cfm (creds as URL params)
//   qrz     POST logbook.qrz.com/api  KEY/ACTION=INSERT/ADIF
//           (POTA/SIG fields stripped — the API rejects them)
//   club    NOT automatic: ClubLog's upload APIs need an application key
//           they would not issue. writeClubLogAdif() writes the unsent
//           QSOs to ~/clublog-upload.adi for the operator to upload on
//           their site, then markSent() records it.
//   hrdlog  POST hrdlog.net/NewEntry.aspx  Callsign/Code/App/ADIFData
// Logger mirrors (no bookkeeping, fire-and-forget like GridTracker's):
//   hrd     TCP "ver\rdb add {F=\"v\" ...}\rexit\r"  (HRD Logbook :7826)
//   n1mm    UDP raw ADIF record                       (N1MM+ :2333)
class QslUploader : public QObject {
    Q_OBJECT
public:
    explicit QslUploader(LogDb* db, QObject* parent = nullptr);

    void pushQso(qint64 id);           // called right after a QSO is logged
    // A corrected QSO (Logbook Edit…): the same push, but QRZ is asked to
    // REPLACE its copy (its API's OPTION=REPLACE on a duplicate) instead
    // of answering "duplicate" and keeping the wrong one. The others
    // dedupe on call/time/band/mode: an unchanged key updates nothing
    // there, a changed key adds a record beside the old.
    void repushQso(qint64 id);
    void sweepSoon(int delayMs = 3000);
    void retryFailedNow() { sweep(); } // the Online Logs window's button
    // The per-service Sync button (eqsl | qrz | hrdlog): send everything
    // that service has not acknowledged, in batches, until none is left
    // or one fails. Returns what was pending when it started.
    int syncService(const QString& svc);
    int pendingCount(const QString& svc) const;
    // Club Log by hand: every QSO not yet sent there, as an ADIF file
    // (path returned, empty if none or unwritable; ids filled in).
    QString writeClubLogAdif(QList<qint64>* ids);
    int markSent(const QString& svc, const QList<qint64>& ids);

    // cqrlog's "auto down": pull LoTW's QSL report (since the stored
    // watermark) and mark matching QSOs confirmed. Runs by itself a
    // little after startup when LoTW is enabled; the Online Logs window
    // has a Sync QSLs button for on-demand runs.
    void syncLotwQsls();

    // Setup-window Test buttons. Each answers via serviceResult(svc,...).
    void testLotwDownload();
    void testTqsl();
    void testEqsl();
    void testQrz();
    void testHrdlogNet();
    void testLoggerPush(const QString& svc);   // "hrd" | "n1mm"

    // The scrolling upload-traffic print (GridTracker's model, operator's
    // spec): every outcome as a timestamped line, newest last, last 100.
    QStringList recentTraffic() const { return traffic_; }

signals:
    // ok=false always carries a human-readable reason; shown by the Setup
    // window's Result column and the status bar.
    void serviceResult(const QString& svc, bool ok, const QString& detail);
    void trafficLine(const QString& line);   // preformatted, for the print

private:
    void sweep(const QString& only = QString());   // retry what is pending
    void pushHttp(const Qso& q, const QString& svc, bool replace = false,
                  bool fromSweep = false);
    void runTqslBatch();
    void mirrorToLoggers(const Qso& q, bool hrd = true);
    QString adifFor(const Qso& q, const QString& svc) const;

    LogDb* db_;
    QNetworkAccessManager* net_;
    QStringList traffic_;
    bool tqslRunning_ = false;
    // A sweep sends 10 per service; when a batch was full and every reply
    // came back OK it goes again (a 108-QSO contest merge used to stop
    // after 10). Any failure ends it — failures wait for Retry.
    int sweepInFlight_ = 0;
    int sweepSent_ = 0;
    bool sweepFull_ = false;
    bool sweepFailed_ = false;
    QString sweepOnly_;                // one service, or empty = all
};

} // namespace ttc
