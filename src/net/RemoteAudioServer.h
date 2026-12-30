// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <memory>

class QTimer;
class QWebSocket;
class QWebSocketServer;

namespace ttc {

class AudioCapture;
class PcmSink;

// Bidirectional live PCM audio bridge (16 kHz mono Int16 LE) over WebSocket
// for the built-in iPhone remote web app.
//   - PC -> iPhone (RX): captures from the selected ACC/RX input device only
//     while at least one authenticated client enables RX audio.
//   - iPhone -> PC (TX): plays incoming mic PCM to the selected ACC/TX output
//     device only while a client has TX audio active, with a watchdog that
//     auto-stops TX and notifies MainWindow to unkey MOX on silence/disconnect.
class RemoteAudioServer : public QObject {
    Q_OBJECT
public:
    static constexpr int kSampleRate = 16000;

    explicit RemoteAudioServer(QObject* parent = nullptr);
    ~RemoteAudioServer() override;

    bool start(quint16 port, const QString& pin);
    void stop();

    bool isRunning() const;
    quint16 port() const { return port_; }
    QString lastError() const { return lastError_; }
    void setPin(const QString& pin) { pin_ = pin.trimmed(); }

    void setDevices(const QString& rxInputMatch, const QString& txOutputMatch);
    QString rxDeviceMatch() const { return rxMatch_; }
    QString txDeviceMatch() const { return txMatch_; }

    int rxClientCount() const { return rxClients_.size(); }
    bool txActive() const { return txClient_ != nullptr; }

signals:
    void txPttRequested(bool on);     // emitted when iPhone starts/stops TX audio
    void clientCountChanged(int total, int rxListening, bool txActive);
    void statusMessage(const QString& msg);

private slots:
    void onNewConnection();
    void onTextMessage(const QString& msg);
    void onBinaryMessage(const QByteArray& data);
    void onSocketDisconnected();
    void onWatchdog();

private:
    bool checkPin(const QString& got) const;
    void ensureRxState();
    void stopTxInternal(bool emitUnkey);
    void notifyCounts();

    QWebSocketServer* server_ = nullptr;
    QSet<QWebSocket*> clients_;
    QSet<QWebSocket*> rxClients_;
    QWebSocket* txClient_ = nullptr;
    bool txActive_ = false;
    qint64 lastTxPacketMs_ = 0;
    qint64 txBytes_ = 0;
    qint64 lastTxAckMs_ = 0;
    int txPeak_ = 0;
    int txMaxPeak_ = 0;
    QTimer* watchdog_ = nullptr;

    quint16 port_ = 8081;
    QString pin_;
    QString rxMatch_;
    QString txMatch_;
    QString lastError_;
    QByteArray rxBatch_;

#ifdef HAVE_QTMULTIMEDIA
    std::unique_ptr<AudioCapture> capture_;
    std::unique_ptr<PcmSink> sink_;
#endif
};

} // namespace ttc
