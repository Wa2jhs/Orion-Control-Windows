// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/RemoteWebServer.h"
#include "net/RemoteWebPage.h"

#include <QBuffer>
#include <QColor>
#include <QFont>
#include <QHostAddress>
#include <QImage>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QPainter>
#include <QPen>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

namespace ttc {

namespace {
constexpr int kMaxHeadBytes = 8192;
constexpr int kMaxBodyBytes = 16384;

QByteArray remoteManifestJson() {
    return R"json({
  "name": "Orion II Remote",
  "short_name": "Orion II",
  "description": "Remote control for Ten-Tec Orion Windows Control",
  "start_url": "/",
  "display": "standalone",
  "orientation": "any",
  "background_color": "#0c1016",
  "theme_color": "#0c1016",
  "icons": [
    { "src": "/icon-192.png", "sizes": "192x192", "type": "image/png", "purpose": "any" },
    { "src": "/icon-512.png", "sizes": "512x512", "type": "image/png", "purpose": "any maskable" },
    { "src": "/icon.svg", "sizes": "any", "type": "image/svg+xml", "purpose": "any" }
  ]
})json";
}

QByteArray renderRemoteIconPng(int size) {
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor("#0c1016"));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const qreal s = size / 180.0;
    p.scale(s, s);

    // Outer card matching /icon.svg
    p.setPen(QPen(QColor("#2a3644"), 4.0));
    p.setBrush(QColor("#141c26"));
    p.drawRoundedRect(QRectF(14, 14, 152, 152), 28, 28);

    // Frequency readout bezel
    p.setPen(QPen(QColor("#314154"), 2.0));
    p.setBrush(QColor("#0a0e14"));
    p.drawRoundedRect(QRectF(28, 34, 124, 50), 10, 10);

    // Amber dial readout
    QFont f;
    f.setFamily(QStringLiteral("Sans Serif"));
    f.setPixelSize(30);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor("#ffd23c"));
    p.drawText(QRectF(28, 34, 124, 50), Qt::AlignCenter, QStringLiteral("7.150"));

    // Main tuning knob + dimple
    p.setPen(QPen(QColor("#6aa5d8"), 4.0));
    p.setBrush(QColor("#1d2938"));
    p.drawEllipse(QPointF(90, 126), 28, 28);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#ffd23c"));
    p.drawEllipse(QPointF(102, 115), 5, 5);
    p.end();

    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return out;
}

const QByteArray& remoteIconPng192() {
    static const QByteArray png = renderRemoteIconPng(192);
    return png;
}

const QByteArray& remoteIconPng512() {
    static const QByteArray png = renderRemoteIconPng(512);
    return png;
}

QByteArray remoteIconSvg() {
    return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 180 180">
  <rect width="180" height="180" rx="38" fill="#0c1016"/>
  <rect x="14" y="14" width="152" height="152" rx="28" fill="#141c26" stroke="#2a3644" stroke-width="4"/>
  <rect x="28" y="34" width="124" height="50" rx="10" fill="#0a0e14" stroke="#314154" stroke-width="2"/>
  <text x="90" y="69" text-anchor="middle" font-family="-apple-system,Helvetica,Arial,sans-serif" font-size="30" font-weight="800" fill="#ffd23c">7.150</text>
  <circle cx="90" cy="126" r="28" fill="#1d2938" stroke="#6aa5d8" stroke-width="4"/>
  <circle cx="102" cy="115" r="5" fill="#ffd23c"/>
</svg>)svg";
}
} // namespace

RemoteWebServer::RemoteWebServer(QObject* parent) : QObject(parent) {
    connect(&server_, &QTcpServer::newConnection, this, &RemoteWebServer::onNewConnection);
}

bool RemoteWebServer::start(quint16 port, const QString& pin) {
    stop();
    pin_ = pin.trimmed();
    lastError_.clear();
    if (!server_.listen(QHostAddress::AnyIPv4, port)) {
        lastError_ = server_.errorString();
        emit statusChanged(false);
        return false;
    }
    emit statusChanged(true);
    return true;
}

void RemoteWebServer::stop() {
    if (server_.isListening()) {
        server_.close();
        emit statusChanged(false);
    }
    for (auto it = buffers_.begin(); it != buffers_.end(); ++it) {
        if (it.key()) {
            it.key()->disconnect(this);
            it.key()->close();
            it.key()->deleteLater();
        }
    }
    buffers_.clear();
}

QStringList RemoteWebServer::localUrls(quint16 port, const QString& pin) {
    QStringList urls;
    const QString suffix = pin.isEmpty() ? QString() : QString("?pin=%1").arg(pin);
    QStringList tailscale;
    QStringList lan;
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol) continue;
            const QString s = ip.toString();
            if (s.startsWith("169.254.")) continue;
            const QString url = QString("http://%1:%2/%3").arg(s).arg(port).arg(suffix);
            // Tailscale CGNAT range: 100.64.0.0/10
            const quint32 v = ip.toIPv4Address();
            if ((v & 0xFFC00000u) == 0x64400000u) tailscale << url;
            else lan << url;
        }
    }
    urls << lan << tailscale;
    if (urls.isEmpty())
        urls << QString("http://127.0.0.1:%1/%2").arg(port).arg(suffix);
    return urls;
}

void RemoteWebServer::onNewConnection() {
    while (QTcpSocket* sock = server_.nextPendingConnection()) {
        buffers_.insert(sock, {});
        connect(sock, &QTcpSocket::readyRead, this, &RemoteWebServer::onReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &RemoteWebServer::onDisconnected);
    }
}

void RemoteWebServer::onDisconnected() {
    auto* sock = qobject_cast<QTcpSocket*>(sender());
    if (!sock) return;
    buffers_.remove(sock);
    sock->deleteLater();
}

void RemoteWebServer::onReadyRead() {
    auto* sock = qobject_cast<QTcpSocket*>(sender());
    if (!sock) return;
    QByteArray& buf = buffers_[sock];
    buf.append(sock->readAll());
    if (buf.size() > kMaxHeadBytes + kMaxBodyBytes) {
        sendJson(sock, 413, {{"ok", false}, {"error", "Request too large"}});
        return;
    }

    // Loop to handle HTTP/1.1 keep-alive (multiple sequential requests per socket).
    while (sock && buffers_.contains(sock)) {
        const int headEnd = buf.indexOf("\r\n\r\n");
        if (headEnd < 0) {
            if (buf.size() > kMaxHeadBytes)
                sendJson(sock, 400, {{"ok", false}, {"error", "Header too large"}});
            return;
        }

        const QByteArray head = buf.left(headEnd);
        const int bodyStart = headEnd + 4;
        int contentLen = 0;
        const QList<QByteArray> lines = head.split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines[i].trimmed();
            const int col = line.indexOf(':');
            if (col > 0 && line.left(col).trimmed().toLower() == "content-length") {
                contentLen = std::clamp(line.mid(col + 1).trimmed().toInt(), 0, kMaxBodyBytes);
                break;
            }
        }

        if (buf.size() - bodyStart < contentLen) return; // wait for full body
        const QByteArray body = buf.mid(bodyStart, contentLen);
        buf.remove(0, bodyStart + contentLen);

        handleHttpRequest(sock, head, body);
    }
}

bool RemoteWebServer::checkPin(const QByteArray& headPin, const QString& queryPin) const {
    if (pin_.isEmpty()) return true;
    const QString got = !headPin.isEmpty() ? QString::fromUtf8(headPin).trimmed() : queryPin.trimmed();
    if (got.size() != pin_.size()) return false;
    int diff = 0;
    for (int i = 0; i < pin_.size(); ++i)
        diff |= (got[i].unicode() ^ pin_[i].unicode());
    return diff == 0;
}

void RemoteWebServer::handleHttpRequest(QTcpSocket* sock, const QByteArray& rawHead, const QByteArray& body) {
    const QList<QByteArray> lines = rawHead.split('\n');
    if (lines.isEmpty()) {
        sendJson(sock, 400, {{"ok", false}, {"error", "Bad request"}});
        return;
    }
    const QList<QByteArray> reqParts = lines[0].trimmed().split(' ');
    if (reqParts.size() < 2) {
        sendJson(sock, 400, {{"ok", false}, {"error", "Malformed request line"}});
        return;
    }
    const QByteArray method = reqParts[0].toUpper();
    const QUrl url(QString::fromUtf8(reqParts[1]));
    const QString path = url.path();
    const QUrlQuery query(url);

    QByteArray headPin;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const int col = line.indexOf(':');
        if (col > 0 && line.left(col).trimmed().toLower() == "x-pin") {
            headPin = line.mid(col + 1).trimmed();
            break;
        }
    }

    if (method == "OPTIONS") {
        sendResponse(sock, 204, "No Content", "text/plain", {});
        return;
    }

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        sendResponse(sock, 200, "OK", "text/html; charset=utf-8", buildRemoteWebPage());
        return;
    }
    if (method == "GET" && path == "/manifest.json") {
        sendResponse(sock, 200, "OK", "application/manifest+json; charset=utf-8", remoteManifestJson());
        return;
    }
    if (method == "GET" && path == "/icon.svg") {
        sendResponse(sock, 200, "OK", "image/svg+xml", remoteIconSvg());
        return;
    }
    if (method == "GET" && path == "/icon-192.png") {
        sendResponse(sock, 200, "OK", "image/png", remoteIconPng192());
        return;
    }
    if (method == "GET" && path == "/icon-512.png") {
        sendResponse(sock, 200, "OK", "image/png", remoteIconPng512());
        return;
    }
    if (method == "GET" && path == "/api/ping") {
        sendJson(sock, 200, {
            {"ok", true},
            {"app", "Orion Windows Control"},
            {"authRequired", !pin_.isEmpty()}
        });
        return;
    }

    if (path == "/api/state" && method == "GET") {
        if (!checkPin(headPin, query.queryItemValue("pin"))) {
            sendJson(sock, 401, {{"ok", false}, {"error", "Invalid PIN"}});
            return;
        }
        lastClientIp_ = sock->peerAddress().toString();
        lastClientSeen_ = QDateTime::currentDateTime();
        emit clientActivity(lastClientIp_);
        QJsonObject state = stateProvider_ ? stateProvider_() : QJsonObject{};
        state["ok"] = true;
        sendJson(sock, 200, state);
        return;
    }

    if (path == "/api/cmd" && method == "POST") {
        if (!checkPin(headPin, query.queryItemValue("pin"))) {
            sendJson(sock, 401, {{"ok", false}, {"error", "Invalid PIN"}});
            return;
        }
        lastClientIp_ = sock->peerAddress().toString();
        lastClientSeen_ = QDateTime::currentDateTime();
        emit clientActivity(lastClientIp_);
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            sendJson(sock, 400, {{"ok", false}, {"error", "Invalid JSON"}});
            return;
        }
        QJsonObject res = commandHandler_ ? commandHandler_(doc.object())
                                          : QJsonObject{{"ok", false}, {"error", "No handler"}};
        if (!res.contains("ok")) res["ok"] = true;
        sendJson(sock, res["ok"].toBool() ? 200 : 400, res);
        return;
    }

    sendJson(sock, 404, {{"ok", false}, {"error", "Not found"}});
}

void RemoteWebServer::sendResponse(QTcpSocket* sock, int code, const QByteArray& reason,
                                   const QByteArray& contentType, const QByteArray& body) {
    if (!sock || sock->state() != QAbstractSocket::ConnectedState) return;
    QByteArray resp;
    resp.reserve(body.size() + 256);
    resp += "HTTP/1.1 " + QByteArray::number(code) + " " + reason + "\r\n";
    resp += "Content-Type: " + contentType + "\r\n";
    resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    resp += "Cache-Control: no-store\r\n";
    resp += "Access-Control-Allow-Origin: *\r\n";
    resp += "Access-Control-Allow-Headers: Content-Type, X-Pin\r\n";
    resp += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    resp += "Connection: keep-alive\r\n";
    resp += "Keep-Alive: timeout=30, max=1000\r\n\r\n";
    resp += body;
    sock->write(resp);
    sock->flush();
}

void RemoteWebServer::sendJson(QTcpSocket* sock, int code, const QJsonObject& obj) {
    const QByteArray reason = (code == 200) ? "OK"
                            : (code == 400) ? "Bad Request"
                            : (code == 401) ? "Unauthorized"
                            : (code == 404) ? "Not Found"
                            : (code == 413) ? "Payload Too Large"
                                            : "Error";
    sendResponse(sock, code, reason, "application/json; charset=utf-8",
                 QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

} // namespace ttc
