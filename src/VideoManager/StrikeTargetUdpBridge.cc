#include "StrikeTargetUdpBridge.h"

#include <QtCore/QString>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QLoggingCategory>
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QtMath>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <QtNetwork/QAbstractSocket>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkDatagram>
#include <QtNetwork/QUdpSocket>
#include <cmath>
#include <limits>

Q_LOGGING_CATEGORY(strikeTargetUdpBridgeLog, "Video.StrikeTargetUdpBridge")

namespace {
constexpr qint64 kMinTrackDtMs = 200;
constexpr qint64 kMaxTrackSegmentDtMs = 10000;
constexpr int kMaxTrackSegmentsForVelocity = 5;
constexpr double kMaxReasonableGroundSpeedMps = 150.0;
} // namespace

StrikeTargetUdpBridge::StrikeTargetUdpBridge(QObject *parent)
    : QObject(parent)
{
    _timeoutTimer = new QTimer(this);
    _timeoutTimer->setInterval(1000);
    connect(_timeoutTimer, &QTimer::timeout, this, &StrikeTargetUdpBridge::_checkTargetTimeout);
}

StrikeTargetUdpBridge::~StrikeTargetUdpBridge() = default;

void StrikeTargetUdpBridge::clearTrack()
{
    _clearState();
}

void StrikeTargetUdpBridge::setEnabled(bool enabled)
{
    if (_enabled == enabled) {
        return;
    }

    _enabled = enabled;
    _restartSocket();
    if (_enabled) {
        _timeoutTimer->start();
    } else {
        _timeoutTimer->stop();
    }
    if (!_enabled) {
        _clearState();
    }
}

void StrikeTargetUdpBridge::setListenPort(quint16 port)
{
    if (_listenPort == port || port == 0) {
        return;
    }

    _listenPort = port;
    if (_enabled) {
        _restartSocket();
    }
}

void StrikeTargetUdpBridge::_restartSocket()
{
    if (_rxSocket) {
        _rxSocket->close();
        _rxSocket->deleteLater();
        _rxSocket = nullptr;
    }

    if (!_enabled) {
        return;
    }

    _rxSocket = new QUdpSocket(this);
    const bool ok = _rxSocket->bind(QHostAddress::AnyIPv4,
                                    _listenPort,
                                    QAbstractSocket::ReuseAddressHint | QAbstractSocket::ShareAddress);
    if (!ok) {
        qCWarning(strikeTargetUdpBridgeLog) << "bind failed on port" << _listenPort << _rxSocket->errorString();
        _rxSocket->deleteLater();
        _rxSocket = nullptr;
        return;
    }

    connect(_rxSocket, &QUdpSocket::readyRead, this, &StrikeTargetUdpBridge::_readPendingDatagrams);
    qCDebug(strikeTargetUdpBridgeLog) << "listening on port" << _listenPort;
}

void StrikeTargetUdpBridge::_clearState()
{
    if (_targetActive) {
        emit targetDisappeared(_activeTargetId);
    }
    _targetActive = false;
    _activeTargetId.clear();
    _lastSignalTsMs = 0;
    _latestCoordinate = QGeoCoordinate();
    _kinematics = StrikeIntercept::Kinematics{};
    if (!_latestTargetId.isEmpty()) {
        _latestTargetId.clear();
        emit latestTargetIdChanged();
    }
    _trajectory.clear();
    _trajectorySegments.clear();
    _timedPoints.clear();
    emit latestCoordinateChanged();
    emit trajectoryChanged();
}

void StrikeTargetUdpBridge::_readPendingDatagrams()
{
    if (!_rxSocket) {
        return;
    }

    // Keep draining datagrams in this callback so UI updates as soon as data arrives.
    while (_rxSocket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = _rxSocket->receiveDatagram();
        if (!datagram.isValid() || datagram.data().isEmpty()) {
            continue;
        }

        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(datagram.data(), &parseError);
        if (doc.isNull() || !doc.isObject()) {
            continue;
        }

        const QJsonObject obj = doc.object();
        double lat = std::numeric_limits<double>::quiet_NaN();
        double lon = std::numeric_limits<double>::quiet_NaN();
        double alt = std::numeric_limits<double>::quiet_NaN();
        qint64 tsMs = 0;

        if (obj.contains(QStringLiteral("position")) && obj.value(QStringLiteral("position")).isObject()) {
            const QJsonObject posObj = obj.value(QStringLiteral("position")).toObject();
            lat = posObj.value(QStringLiteral("latitudeDeg")).toDouble(std::numeric_limits<double>::quiet_NaN());
            lon = posObj.value(QStringLiteral("longitudeDeg")).toDouble(std::numeric_limits<double>::quiet_NaN());
            // altitudeM: target AMSL in meters (required for strike mission cruise altitude).
            if (posObj.contains(QStringLiteral("altitudeM"))) {
                alt = posObj.value(QStringLiteral("altitudeM")).toDouble(std::numeric_limits<double>::quiet_NaN());
            } else {
                alt = std::numeric_limits<double>::quiet_NaN();
            }
        } else {
            lat = obj.value(QStringLiteral("latitudeDeg")).toDouble(std::numeric_limits<double>::quiet_NaN());
            lon = obj.value(QStringLiteral("longitudeDeg")).toDouble(std::numeric_limits<double>::quiet_NaN());
            if (obj.contains(QStringLiteral("altitudeM"))) {
                alt = obj.value(QStringLiteral("altitudeM")).toDouble(std::numeric_limits<double>::quiet_NaN());
            } else {
                alt = std::numeric_limits<double>::quiet_NaN();
            }
        }

        if (!std::isfinite(lat) || !std::isfinite(lon)) {
            continue;
        }

        QString targetId = obj.value(QStringLiteral("targetId")).toString();
        if (targetId.isEmpty()) {
            targetId = QStringLiteral("UNKNOWN");
        }

        const QJsonValue tsVal = obj.value(QStringLiteral("timestampUnixMs"));
        if (tsVal.isDouble()) {
            tsMs = static_cast<qint64>(tsVal.toDouble());
        } else if (tsVal.isString()) {
            tsMs = tsVal.toString().toLongLong();
        }
        if (tsMs <= 0) {
            tsMs = QDateTime::currentMSecsSinceEpoch();
        }
        const QGeoCoordinate coordinate(lat, lon, alt);
        if (!coordinate.isValid()) {
            continue;
        }

        if (_latestTargetId != targetId) {
            _timedPoints.clear();
            _trajectory.clear();
            _trajectorySegments.clear();
            _kinematics = StrikeIntercept::Kinematics{};
        }

        _latestCoordinate = coordinate;
        _updateKinematicsFromTrackDelta(coordinate, tsMs);
        if (_latestTargetId != targetId) {
            _latestTargetId = targetId;
            emit latestTargetIdChanged();
        }
        _handleTargetSeen(targetId, tsMs);
        _timedPoints.append({tsMs, coordinate});

        _trajectory.clear();
        _trajectory.reserve(_timedPoints.size());
        for (const TimedPoint &pt : _timedPoints) {
            _trajectory.append(QVariant::fromValue(pt.coord));
        }

        _trajectorySegments.clear();
        if (_timedPoints.size() >= 2) {
            _trajectorySegments.reserve(_timedPoints.size() - 1);
            for (int i = 1; i < _timedPoints.size(); ++i) {
                const TimedPoint &a = _timedPoints.at(i - 1);
                const TimedPoint &b = _timedPoints.at(i);
                const qreal ageRatio = qBound<qreal>(0.0, qreal(tsMs - b.tsMs) / qreal(kTrackWindowMs), 1.0);
                const qreal alpha = 0.2 + (1.0 - ageRatio) * 0.8; // near: opaque, far: transparent
                const int alphaByte = qBound(0, int(alpha * 255.0), 255);
                const QString color = QStringLiteral("#%1FF0000").arg(alphaByte, 2, 16, QLatin1Char('0')).toUpper();

                QVariantMap seg;
                QVariantList path;
                path.append(QVariant::fromValue(a.coord));
                path.append(QVariant::fromValue(b.coord));
                seg.insert(QStringLiteral("path"), path);
                seg.insert(QStringLiteral("color"), color);
                _trajectorySegments.append(seg);
            }
        }

        emit latestCoordinateChanged();
        emit trajectoryChanged();
    }
}

void StrikeTargetUdpBridge::_handleTargetSeen(const QString &targetId, qint64 tsMs)
{
    _lastSignalTsMs = tsMs;

    if (!_targetActive) {
        _targetActive = true;
        _activeTargetId = targetId;
        emit targetAppeared(_activeTargetId);
        return;
    }

    if (_activeTargetId != targetId) {
        emit targetDisappeared(_activeTargetId);
        _activeTargetId = targetId;
        emit targetAppeared(_activeTargetId);
    }
}

void StrikeTargetUdpBridge::_updateKinematicsFromTrackDelta(const QGeoCoordinate &coordinate, qint64 tsMs)
{
    StrikeIntercept::Kinematics kin;

    if (_timedPoints.isEmpty()) {
        _kinematics = kin;
        return;
    }

    // Weighted average of recent radar segments (newest segment ends at incoming coordinate).
    double sumVe = 0.0;
    double sumVn = 0.0;
    double sumClimb = 0.0;
    double sumW = 0.0;
    int segmentsUsed = 0;

    const int n = _timedPoints.size();
    const int oldestIdx = qMax(0, n - kMaxTrackSegmentsForVelocity);
    for (int i = n - 1; i >= oldestIdx; --i) {
        const TimedPoint &a = _timedPoints.at(i);
        const QGeoCoordinate &bCoord = (i == n - 1) ? coordinate : _timedPoints.at(i + 1).coord;
        const qint64 bTsMs = (i == n - 1) ? tsMs : _timedPoints.at(i + 1).tsMs;
        const qint64 dtMs = bTsMs - a.tsMs;
        if (dtMs < kMinTrackDtMs || dtMs > kMaxTrackSegmentDtMs) {
            continue;
        }

        const double dtSec = dtMs * 0.001;
        const double horizDist = a.coord.distanceTo(bCoord);
        const double segSpeed = horizDist / dtSec;
        if (!std::isfinite(segSpeed) || segSpeed < 0.5 || segSpeed > kMaxReasonableGroundSpeedMps) {
            continue;
        }

        const double azRad = qDegreesToRadians(a.coord.azimuthTo(bCoord));
        const double w = static_cast<double>(dtMs);
        sumVe += segSpeed * qSin(azRad) * w;
        sumVn += segSpeed * qCos(azRad) * w;
        if (std::isfinite(a.coord.altitude()) && std::isfinite(bCoord.altitude())) {
            sumClimb += (bCoord.altitude() - a.coord.altitude()) / dtSec * w;
        }
        sumW += w;
        ++segmentsUsed;
    }

    if (segmentsUsed > 0 && sumW > 0.0) {
        const double ve = sumVe / sumW;
        const double vn = sumVn / sumW;
        const double speed = std::hypot(ve, vn);
        if (speed >= 0.5 && speed <= kMaxReasonableGroundSpeedMps) {
            kin.valid = true;
            kin.speedMps = speed;
            kin.courseDegFromNorth = qRadiansToDegrees(std::atan2(ve, vn));
            if (kin.courseDegFromNorth < 0.0) {
                kin.courseDegFromNorth += 360.0;
            }
            kin.climbMps = sumClimb / sumW;
        }
    }

    _kinematics = kin;
}

void StrikeTargetUdpBridge::_checkTargetTimeout()
{
    if (!_enabled || !_targetActive || _lastSignalTsMs <= 0) {
        return;
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if ((nowMs - _lastSignalTsMs) > kSignalTimeoutMs) {
        const QString lostId = _activeTargetId;
        _targetActive = false;
        _activeTargetId.clear();
        _lastSignalTsMs = 0;
        emit targetDisappeared(lostId);
    }
}
