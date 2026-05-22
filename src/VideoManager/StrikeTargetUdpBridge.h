#pragma once

#include "StrikeIntercept.h"

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QVariantList>
#include <QtPositioning/QGeoCoordinate>
#include <QtCore/QList>

class QUdpSocket;
class QTimer;

class StrikeTargetUdpBridge : public QObject
{
    Q_OBJECT

public:
    explicit StrikeTargetUdpBridge(QObject *parent = nullptr);
    ~StrikeTargetUdpBridge() override;

    void setEnabled(bool enabled);
    bool enabled() const { return _enabled; }

    void setListenPort(quint16 port);
    quint16 listenPort() const { return _listenPort; }

    QGeoCoordinate latestCoordinate() const { return _latestCoordinate; }
    StrikeIntercept::Kinematics latestKinematics() const { return _kinematics; }
    QString latestTargetId() const { return _latestTargetId; }
    QVariantList trajectory() const { return _trajectory; }
    QVariantList trajectorySegments() const { return _trajectorySegments; }
    void clearTrack();

signals:
    void latestCoordinateChanged();
    void latestTargetIdChanged();
    void trajectoryChanged();
    void targetAppeared(const QString &targetId);
    void targetDisappeared(const QString &targetId);

private slots:
    void _readPendingDatagrams();

private:
    void _restartSocket();
    void _clearState();
    void _handleTargetSeen(const QString &targetId, qint64 tsMs);
    void _checkTargetTimeout();
    /// Ground speed / course / climb from consecutive radar positions (no speed in UDP).
    void _updateKinematicsFromTrackDelta(const QGeoCoordinate &coordinate, qint64 tsMs);

    struct TimedPoint {
        qint64 tsMs = 0;
        QGeoCoordinate coord;
    };

    static constexpr qint64 kTrackWindowMs = 30000;
    static constexpr qint64 kSignalTimeoutMs = 20000;

    QUdpSocket *_rxSocket = nullptr;
    QTimer *_timeoutTimer = nullptr;
    bool _enabled = false;
    quint16 _listenPort = 5901;
    QGeoCoordinate _latestCoordinate;
    StrikeIntercept::Kinematics _kinematics;
    QString _latestTargetId;
    QVariantList _trajectory;
    QVariantList _trajectorySegments;
    QList<TimedPoint> _timedPoints;
    bool _targetActive = false;
    QString _activeTargetId;
    qint64 _lastSignalTsMs = 0;
};
