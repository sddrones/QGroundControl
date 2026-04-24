#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>

class QUdpSocket;

/// A simple UDP bridge for OnlyDigital JSON telemetry.
///
/// - Receives UDP datagrams on a local port (default 5601)
/// - Parses JSON and keeps the latest valid payload in receive order
/// - Exposes the latest valid JSON payload
/// - Can also send JSON to a target host/port (default 127.0.0.1:5601)
class OnlyDigitalUdpBridge : public QObject
{
    Q_OBJECT

public:
    explicit OnlyDigitalUdpBridge(QObject* parent = nullptr);
    ~OnlyDigitalUdpBridge() override;

    QString latestJson() const { return _latestJson; }
    qint64 latestTimestampUnixMs() const { return _latestTimestampUnixMs; }
    bool enabled() const { return _enabled; }

    void sendOnlyDigitalJson(const QString& jsonStr);
    void setEnabled(bool enabled);

signals:
    void onlyDigitalJsonUpdated(const QString& jsonStr, qint64 timestampUnixMs);

private slots:
    void _readPendingDatagrams();

private:
    QUdpSocket* _rxSocket = nullptr;
    QUdpSocket* _txSocket = nullptr;
    QString _latestJson;
    qint64 _latestTimestampUnixMs = 0;

    QString _txHost = QStringLiteral("127.0.0.1");
    quint16 _txPort = 5601;
    quint16 _rxPort = 5601;
    bool _enabled = false;
};

