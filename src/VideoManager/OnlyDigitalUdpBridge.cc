#include "OnlyDigitalUdpBridge.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QLoggingCategory>
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtNetwork/QUdpSocket>
#include <QtNetwork/QAbstractSocket>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkDatagram>

Q_LOGGING_CATEGORY(onlyDigitalUdpBridgeLog, "Video.OnlyDigitalUdpBridge")

OnlyDigitalUdpBridge::OnlyDigitalUdpBridge(QObject* parent)
    : QObject(parent)
{
    _rxSocket = new QUdpSocket(this);
    _txSocket = new QUdpSocket(this);

    connect(_rxSocket, &QUdpSocket::readyRead, this, &OnlyDigitalUdpBridge::_readPendingDatagrams);
}

OnlyDigitalUdpBridge::~OnlyDigitalUdpBridge() = default;

void OnlyDigitalUdpBridge::sendOnlyDigitalJson(const QString& jsonStr)
{
    if (!jsonStr.isEmpty()) {
        const QByteArray payload = jsonStr.toUtf8();
        const qint64 written = _txSocket->writeDatagram(payload, QHostAddress(_txHost), _txPort);
        if (written < 0) {
            qCWarning(onlyDigitalUdpBridgeLog) << "OnlyDigitalUdpBridge: send failed" << _txSocket->errorString();
        }
    }
}

void OnlyDigitalUdpBridge::setEnabled(bool enabled)
{
    if (_enabled == enabled || !_rxSocket) {
        return;
    }

    _enabled = enabled;
    if (_enabled) {
        const bool ok = _rxSocket->bind(QHostAddress::AnyIPv4,
                                        _rxPort,
                                        QAbstractSocket::ReuseAddressHint | QAbstractSocket::ShareAddress);
        if (!ok) {
            qCWarning(onlyDigitalUdpBridgeLog)
                << "OnlyDigitalUdpBridge: bind failed on port" << _rxPort << _rxSocket->errorString();
            _enabled = false;
        } else {
            qCDebug(onlyDigitalUdpBridgeLog) << "OnlyDigitalUdpBridge: listening on port" << _rxPort;
        }
    } else if (_rxSocket->state() == QAbstractSocket::BoundState) {
        _rxSocket->close();
        qCDebug(onlyDigitalUdpBridgeLog) << "OnlyDigitalUdpBridge: stopped listening on port" << _rxPort;
    }
}

void OnlyDigitalUdpBridge::_readPendingDatagrams()
{
    if (!_rxSocket) {
        return;
    }

    while (_rxSocket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = _rxSocket->receiveDatagram();
        if (!datagram.isValid()) {
            continue;
        }

        const QByteArray payload = datagram.data();
        if (payload.isEmpty()) {
            continue;
        }

        // Fast filter: Only try to parse if the payload "looks like" JSON.
        // This prevents log spam when other local software sends non-JSON UDP to the same port.
        int firstNonWs = -1;
        for (int i = 0; i < payload.size(); ++i) {
            const char c = payload.at(i);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                continue;
            }
            firstNonWs = i;
            break;
        }
        if (firstNonWs < 0) {
            continue;
        }
        const char first = payload.at(firstNonWs);
        if (first != '{' && first != '[') {
            continue;
        }

        const QString jsonStr = QString::fromUtf8(payload);
        QJsonParseError parseError {};
        const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseError);
        if (doc.isNull() || !doc.isObject()) {
            qCWarning(onlyDigitalUdpBridgeLog)
                << "OnlyDigitalUdpBridge: invalid JSON:"
                << parseError.errorString()
                << "offset=" << parseError.offset
                << "sender=" << datagram.senderAddress().toString() << ":" << datagram.senderPort()
                << "payloadLen=" << payload.size()
                << "payloadHexPrefix=" << payload.left(64).toHex(' ');
            continue;
        }

        const QJsonObject obj = doc.object();
        const QJsonValue tsVal = obj.value(QStringLiteral("timestampUnixMs"));
        qint64 ts = 0;
        if (tsVal.isDouble()) {
            ts = static_cast<qint64>(tsVal.toDouble());
        } else if (tsVal.isString()) {
            ts = tsVal.toString().toLongLong();
        }
        // New OSD packets may omit timestampUnixMs entirely. Keep the payload
        // in receive order and stamp with local receive time for freshness checks.
        if (ts <= 0) {
            ts = QDateTime::currentMSecsSinceEpoch();
        }

        _latestTimestampUnixMs = ts;
        _latestJson = jsonStr;
        emit onlyDigitalJsonUpdated(_latestJson, _latestTimestampUnixMs);
    }
}

