// SPDX-License-Identifier: GPL-3.0-or-later
#include "net/RemoteAudioServer.h"

#ifdef HAVE_QTMULTIMEDIA
#include "audio/AudioIo.h"
#endif

#include <QDateTime>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QWebSocket>
#include <QWebSocketServer>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ttc {

RemoteAudioServer::RemoteAudioServer(QObject* parent) : QObject(parent) {
    server_ = new QWebSocketServer(
        QStringLiteral("OrionRemoteAudio"),
        QWebSocketServer::NonSecureMode,
        this);
    connect(server_, &QWebSocketServer::newConnection,
            this, &RemoteAudioServer::onNewConnection);

    watchdog_ = new QTimer(this);
    watchdog_->setInterval(250);
    connect(watchdog_, &QTimer::timeout, this, &RemoteAudioServer::onWatchdog);
}

RemoteAudioServer::~RemoteAudioServer() {
    stop();
}

bool RemoteAudioServer::isRunning() const {
    return server_ && server_->isListening();
}

bool RemoteAudioServer::start(quint16 port, const QString& pin) {
    stop();
    pin_ = pin.trimmed();
    port_ = port;
    lastError_.clear();
    if (!server_->listen(QHostAddress::AnyIPv4, port)) {
        lastError_ = server_->errorString();
        return false;
    }
    return true;
}

void RemoteAudioServer::stop() {
    stopTxInternal(txActive_);
#ifdef HAVE_QTMULTIMEDIA
    if (capture_) {
        capture_->stop();
        capture_.reset();
    }
    if (sink_) {
        sink_->stop();
        sink_.reset();
    }
#endif
    rxClients_.clear();
    for (QWebSocket* ws : std::as_const(clients_)) {
        if (!ws) continue;
        ws->disconnect(this);
        ws->close();
        ws->deleteLater();
    }
    clients_.clear();
    if (watchdog_) watchdog_->stop();
    if (server_ && server_->isListening()) server_->close();
    notifyCounts();
}

void RemoteAudioServer::setDevices(const QString& rxInputMatch, const QString& txOutputMatch) {
    const bool rxChanged = (rxMatch_ != rxInputMatch);
    const bool txChanged = (txMatch_ != txOutputMatch);
    rxMatch_ = rxInputMatch.trimmed();
    txMatch_ = txOutputMatch.trimmed();
#ifdef HAVE_QTMULTIMEDIA
    if (rxChanged && capture_) {
        capture_->stop();
        capture_.reset();
        ensureRxState();
    }
    if (txChanged && sink_) {
        sink_->stop();
        sink_.reset();
    }
#else
    Q_UNUSED(rxChanged);
    Q_UNUSED(txChanged);
#endif
}

bool RemoteAudioServer::checkPin(const QString& got) const {
    if (pin_.isEmpty()) return true;
    const QString t = got.trimmed();
    if (t.size() != pin_.size()) return false;
    int diff = 0;
    for (int i = 0; i < pin_.size(); ++i)
        diff |= (t[i].unicode() ^ pin_[i].unicode());
    return diff == 0;
}

void RemoteAudioServer::onNewConnection() {
    while (QWebSocket* ws = server_->nextPendingConnection()) {
        const QUrlQuery q(ws->requestUrl());
        if (!checkPin(q.queryItemValue(QStringLiteral("pin")))) {
            ws->close(static_cast<QWebSocketProtocol::CloseCode>(4001),
                      QStringLiteral("Invalid PIN"));
            ws->deleteLater();
            continue;
        }
        clients_.insert(ws);
        connect(ws, &QWebSocket::textMessageReceived,
                this, &RemoteAudioServer::onTextMessage);
        connect(ws, &QWebSocket::binaryMessageReceived,
                this, &RemoteAudioServer::onBinaryMessage);
        connect(ws, &QWebSocket::disconnected,
                this, &RemoteAudioServer::onSocketDisconnected);

        const QJsonObject hello{
            {"type", "hello"},
            {"rate", kSampleRate},
            {"rxSupported",
#ifdef HAVE_QTMULTIMEDIA
                true
#else
                false
#endif
            }
        };
        ws->sendTextMessage(QString::fromUtf8(QJsonDocument(hello).toJson(QJsonDocument::Compact)));
        notifyCounts();
    }
}

void RemoteAudioServer::onSocketDisconnected() {
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws) return;
    clients_.remove(ws);
    rxClients_.remove(ws);
    if (txClient_ == ws) stopTxInternal(true);
    ensureRxState();
    ws->deleteLater();
    notifyCounts();
}

void RemoteAudioServer::onTextMessage(const QString& msg) {
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws) return;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(msg.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return;
    const QJsonObject o = doc.object();

    if (o.contains("rx")) {
        if (o.value("rx").toBool()) rxClients_.insert(ws);
        else rxClients_.remove(ws);
        ensureRxState();
        notifyCounts();
    }

    if (o.contains("tx")) {
        const bool wantTx = o.value("tx").toBool();
        if (wantTx) {
            if (txClient_ && txClient_ != ws) {
                ws->sendTextMessage(QStringLiteral(R"({"type":"error","msg":"Another phone is transmitting"})"));
                return;
            }
            txClient_ = ws;
            txActive_ = true;
            txBytes_ = 0;
            txPeak_ = 0;
            txMaxPeak_ = 0;
            lastTxPacketMs_ = QDateTime::currentMSecsSinceEpoch();
            lastTxAckMs_ = lastTxPacketMs_;
#ifdef HAVE_QTMULTIMEDIA
            if (!sink_) {
                sink_ = std::make_unique<PcmSink>();
                sink_->useOwnThread();
                connect(sink_.get(), &PcmSink::errorText, this, [this](const QString& e) {
                    std::fprintf(stderr, "[remote-audio] TX sink error: %s\n", e.toUtf8().constData());
                    emit statusMessage(QString("Remote TX audio error: %1").arg(e));
                });
            }
            if (!sink_->running()) {
                // Generous 160 ms device buffer / 1500 ms queue cap absorbs LTE/DERP jitter.
                if (!sink_->start(txMatch_, kSampleRate, 160, 1500)) {
                    std::fprintf(stderr, "[remote-audio] TX failed to open output: %s\n",
                                 txMatch_.toUtf8().constData());
                    emit statusMessage(QStringLiteral("Remote TX audio: failed to open output device"));
                    stopTxInternal(false);
                    ws->sendTextMessage(QStringLiteral(R"({"type":"txStopped","reason":"PC TX audio output failed"})"));
                    return;
                }
            }
#endif
            std::fprintf(stderr, "[remote-audio] TX started -> %s\n",
                         txMatch_.isEmpty() ? "(default)" : txMatch_.toUtf8().constData());
            if (watchdog_ && !watchdog_->isActive()) watchdog_->start();
            emit txPttRequested(true);
            emit statusMessage(QStringLiteral("Remote TX audio ACTIVE"));
            notifyCounts();
        } else if (txClient_ == ws) {
            stopTxInternal(true);
            notifyCounts();
        }
    }
}

void RemoteAudioServer::onBinaryMessage(const QByteArray& data) {
    auto* ws = qobject_cast<QWebSocket*>(sender());
    if (!ws || ws != txClient_ || !txActive_ || data.isEmpty()) return;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    lastTxPacketMs_ = nowMs;
    const qint64 evenBytes = data.size() & ~1LL;
    if (evenBytes <= 0) return;
    txBytes_ += evenBytes;
    const auto* s = reinterpret_cast<const int16_t*>(data.constData());
    const qint64 n = evenBytes / 2;
    for (qint64 i = 0; i < n; ++i) {
        const int a = std::abs(int(s[i]));
        if (a > txPeak_) txPeak_ = a;
        if (a > txMaxPeak_) txMaxPeak_ = a;
    }
#ifdef HAVE_QTMULTIMEDIA
    if (sink_ && sink_->running()) {
        sink_->write(data.constData(), evenBytes);
    }
#endif
    if (nowMs - lastTxAckMs_ >= 500) {
        const QJsonObject ack{
            {"type", "txAck"},
            {"bytes", static_cast<double>(txBytes_)},
            {"peak", txPeak_}
        };
        ws->sendTextMessage(QString::fromUtf8(QJsonDocument(ack).toJson(QJsonDocument::Compact)));
        txPeak_ = 0;
        lastTxAckMs_ = nowMs;
    }
}

void RemoteAudioServer::onWatchdog() {
    if (!txActive_) {
        if (watchdog_) watchdog_->stop();
        return;
    }
    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - lastTxPacketMs_;
    // 3.0 s tolerates cellular LTE handoffs and Tailscale DERP warmup.
    if (elapsed > 3000) {
        std::fprintf(stderr, "[remote-audio] TX watchdog timeout after %lld ms (received %lld bytes, maxPeak=%d)\n",
                     static_cast<long long>(elapsed), static_cast<long long>(txBytes_), txMaxPeak_);
        if (txClient_ && txClient_->isValid()) {
            txClient_->sendTextMessage(
                QStringLiteral(R"json({"type":"txStopped","reason":"No phone mic audio for 3s (unkeyed)"})json"));
        }
        emit statusMessage(QStringLiteral("Remote TX watchdog: no phone audio for 3s — un-keying"));
        stopTxInternal(true);
        notifyCounts();
    }
}

void RemoteAudioServer::stopTxInternal(bool emitUnkey) {
    const bool wasActive = txActive_;
    txActive_ = false;
    txClient_ = nullptr;
    if (watchdog_) watchdog_->stop();
#ifdef HAVE_QTMULTIMEDIA
    if (sink_ && sink_->running()) sink_->stop();
#endif
    if (wasActive && emitUnkey) {
        std::fprintf(stderr, "[remote-audio] TX stopped (received %lld bytes, maxPeak=%d)\n",
                     static_cast<long long>(txBytes_), txMaxPeak_);
        emit txPttRequested(false);
        emit statusMessage(QStringLiteral("Remote TX audio stopped"));
    }
}

void RemoteAudioServer::ensureRxState() {
#ifdef HAVE_QTMULTIMEDIA
    if (rxClients_.isEmpty()) {
        rxBatch_.clear();
        if (capture_) {
            capture_->stop();
            capture_.reset();
        }
        return;
    }
    if (!capture_) {
        capture_ = std::make_unique<AudioCapture>();
        connect(capture_.get(), &AudioCapture::chunk, this, [this](const QByteArray& pcm) {
            if (pcm.isEmpty()) return;
            // Batch into ~40 ms (1280-byte) chunks for smooth iPhone Safari playback.
            rxBatch_.append(pcm);
            while (rxBatch_.size() >= 1280) {
                const QByteArray frame = rxBatch_.left(1280);
                rxBatch_.remove(0, 1280);
                for (QWebSocket* ws : std::as_const(rxClients_)) {
                    if (ws && ws->isValid()) ws->sendBinaryMessage(frame);
                }
            }
        });
        connect(capture_.get(), &AudioCapture::errorText, this, [this](const QString& e) {
            emit statusMessage(QString("Remote RX audio error: %1").arg(e));
        });
    }
    if (!capture_->running()) {
        if (!capture_->start(rxMatch_, kSampleRate)) {
            emit statusMessage(QStringLiteral("Remote RX audio: failed to open input device"));
        } else {
            emit statusMessage(QString("Remote RX audio streaming from: %1")
                                   .arg(capture_->deviceDescription()));
        }
    }
#endif
}

void RemoteAudioServer::notifyCounts() {
    emit clientCountChanged(clients_.size(), rxClients_.size(), txActive_);
}

} // namespace ttc
