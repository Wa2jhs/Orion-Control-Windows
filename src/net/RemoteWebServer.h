// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTcpServer>
#include <functional>

class QTcpSocket;

namespace ttc {

// Lightweight embedded HTTP/1.1 + JSON server providing a mobile-first
// Progressive Web App (PWA) for remote iPhone control of the Orion console
// over home Wi-Fi or Tailscale. No extra dependencies (uses Qt6::Network).
class RemoteWebServer : public QObject {
    Q_OBJECT
public:
    using StateProvider = std::function<QJsonObject()>;
    using CommandHandler = std::function<QJsonObject(const QJsonObject&)>;

    explicit RemoteWebServer(QObject* parent = nullptr);

    void setStateProvider(StateProvider fn) { stateProvider_ = std::move(fn); }
    void setCommandHandler(CommandHandler fn) { commandHandler_ = std::move(fn); }

    bool start(quint16 port, const QString& pin);
    void stop();

    bool isRunning() const { return server_.isListening(); }
    quint16 port() const { return server_.serverPort(); }
    QString pin() const { return pin_; }
    void setPin(const QString& pin) { pin_ = pin.trimmed(); }
    QString lastError() const { return lastError_; }
    QString lastClientIp() const { return lastClientIp_; }
    QDateTime lastClientSeen() const { return lastClientSeen_; }

    // Discover usable LAN / Tailscale URLs to open on an iPhone.
    static QStringList localUrls(quint16 port, const QString& pin);

signals:
    void clientActivity(const QString& ip);
    void statusChanged(bool running);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();

private:
    void handleHttpRequest(QTcpSocket* sock, const QByteArray& rawHead, const QByteArray& body);
    void sendResponse(QTcpSocket* sock, int code, const QByteArray& reason,
                      const QByteArray& contentType, const QByteArray& body);
    void sendJson(QTcpSocket* sock, int code, const QJsonObject& obj);
    bool checkPin(const QByteArray& headPin, const QString& queryPin) const;

    QTcpServer server_;
    QHash<QTcpSocket*, QByteArray> buffers_;
    StateProvider stateProvider_;
    CommandHandler commandHandler_;
    QString pin_;
    QString lastError_;
    QString lastClientIp_;
    QDateTime lastClientSeen_;
};

} // namespace ttc
