#pragma once

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QVariantList>
#include <QtPositioning/QGeoCoordinate>
#include <QtQmlIntegration/QtQmlIntegration>

class QTimer;
class Vehicle;
class VideoManager;

/// Orchestrates multi-vehicle strike missions against the UDP strike target (VideoManager).
class StrikeMissionController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("Vehicle.h")

    Q_PROPERTY(bool missionActive READ missionActive NOTIFY missionActiveChanged)
    /// Always false (400 m proximity lock removed for debugging longer-range guided flight).
    Q_PROPERTY(bool strikeLocked READ strikeLocked CONSTANT)
    Q_PROPERTY(QVariantList participantVehicleIds READ participantVehicleIds NOTIFY participantVehicleIdsChanged)
    Q_PROPERTY(QVariantList friendlyStrikePaths READ friendlyStrikePaths NOTIFY friendlyStrikePathsChanged)

public:
    explicit StrikeMissionController(VideoManager *videoManager);

    bool missionActive() const { return _missionActive; }
    bool strikeLocked() const { return false; }
    QVariantList participantVehicleIds() const { return _participantIdsVariant; }
    QVariantList friendlyStrikePaths() const { return _friendlyStrikePaths; }

    Q_INVOKABLE void startMission(const QVariantList &vehicleIds);
    Q_INVOKABLE void cancelMission();
    Q_INVOKABLE bool isParticipant(int vehicleId) const;

    // Qt 6: Q_PROPERTY NOTIFY must be public (plain `signals:` is protected).
    Q_SIGNAL void missionActiveChanged();
    Q_SIGNAL void participantVehicleIdsChanged();
    Q_SIGNAL void friendlyStrikePathsChanged();

private slots:
    void _onTick();
    void _onEnemyDisappeared(const QString &targetId);

private:
    Vehicle *_vehicleForId(int vehicleId) const;
    void _finishMission(bool rtl);
    void _rtlAllParticipants();
    void _sendGotoAll();
    /// Max horizontal speed (m/s): firmware plugin first, then common MAVLink parameters (covers Generic plugin / QuadPlane).
    static double _strikeGuidedMaxGroundSpeedMps(Vehicle *vehicle);
    /// Push WPNAV_SPEED / WP_SPD on ArduCopter when below strike speed (stale eeprom often leaves ~10 m/s).
    void _forceStrikeNavSpeedParams(Vehicle *vehicle, double targetMps);
    /// MAV_CMD_DO_CHANGE_SPEED when strike speed setpoint changes.
    void _applyStrikeGuidedMaxGroundSpeed(Vehicle *vehicle);
    void _appendPathsFromVehiclePositions();
    void _rebuildPathsVariant();
    void _rebuildParticipantVariant();
    QGeoCoordinate _strikeWaypointCoordinate() const;
    QGeoCoordinate _strikeWaypointCoordinateForVehicle(Vehicle *vehicle) const;
    /// Wait until takeoff has meaningful relative altitude (or timeout), then start periodic GOTO.
    void _tryStartGotoPhaseWithRetry(int attempt);
    /// Cap DO_REPOSITION rate (mission tick 1 s; allow resend every second, or sooner if strike dest moves ≥20 m horizontally).
    bool _strikeSendGuidedGotoThisTick(Vehicle *vehicle, const QGeoCoordinate &dest);

    VideoManager *_videoManager = nullptr;
    QTimer *_tickTimer = nullptr;

    bool _missionActive = false;
    QList<int> _participantIds;
    QVariantList _participantIdsVariant;
    QVariantList _friendlyStrikePaths;
    QHash<int, QList<QGeoCoordinate>> _pathsByVehicle;
    /// Last strike guided-speed (m/s) sent per vehicle — avoids repeating MAV_CMD_DO_CHANGE_SPEED.
    QHash<int, double> _lastStrikeGuidedSpeedInfoMps;
    int _strikeGotoDiagTick = 0;
    QHash<int, QGeoCoordinate> _lastStrikeGotoDestByVehicleId;
    QHash<int, qint64> _lastStrikeGotoCommandMsByVehicleId;

    static constexpr double kAltitudeBelowTargetMeters = 10.0;
    /// When FC/plugin/param tree yields no horizontal speed cap, guided DO_CHANGE_SPEED uses this (m/s).
    static constexpr double kStrikeFallbackMaxGroundSpeedMps = 40.0;
    static constexpr double kGotoMinRelAltMeters = 8.0;
    static constexpr int kGotoPhaseRetryIntervalMs = 500;
    static constexpr int kGotoPhaseMaxRetries = 50;
};
