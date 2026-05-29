#pragma once



#include <QtCore/QHash>

#include <QtCore/QList>

#include <QtCore/QObject>

#include <QtCore/QVariantList>

#include <QtPositioning/QGeoCoordinate>

#include <QtQmlIntegration/QtQmlIntegration>

#include "StrikeIntercept.h"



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

    Q_PROPERTY(bool interceptVisualizationEnabled READ interceptVisualizationEnabled NOTIFY interceptVisualizationEnabledChanged)

    Q_PROPERTY(QVariantList interceptSectorPath READ interceptSectorPath NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList friendlyLockSectorBands READ friendlyLockSectorBands NOTIFY friendlyLockSectorChanged)
    Q_PROPERTY(QVariantList friendlyLockSectorCenterlineDash READ friendlyLockSectorCenterlineDash NOTIFY friendlyLockSectorChanged)

    Q_PROPERTY(QGeoCoordinate interceptPointA READ interceptPointA NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QGeoCoordinate interceptPointB READ interceptPointB NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QGeoCoordinate interceptPointG READ interceptPointG NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QGeoCoordinate interceptPointC READ interceptPointC NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QGeoCoordinate interceptPointD READ interceptPointD NOTIFY interceptGeometryChanged)

    Q_PROPERTY(bool interceptHeadOnMode READ interceptHeadOnMode NOTIFY interceptGeometryChanged)

    Q_PROPERTY(double interceptApproachCaptureRadiusM READ interceptApproachCaptureRadiusM NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleGPath READ interceptCircleGPath NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleAPath READ interceptCircleAPath NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleGDashSegments READ interceptCircleGDashSegments NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleADashSegments READ interceptCircleADashSegments NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleCDashSegments READ interceptCircleCDashSegments NOTIFY interceptGeometryChanged)

    Q_PROPERTY(QVariantList interceptCircleDDashSegments READ interceptCircleDDashSegments NOTIFY interceptGeometryChanged)



public:

    explicit StrikeMissionController(VideoManager *videoManager);



    enum class StrikePhase {

        ApproachToG,

        ApproachToA,

        TailTurnBack,

        ApproachToD,

        ApproachToC,

        Intercept,

    };

    Q_ENUM(StrikePhase)



    bool missionActive() const { return _missionActive; }

    bool strikeLocked() const { return false; }

    QVariantList participantVehicleIds() const { return _participantIdsVariant; }

    QVariantList friendlyStrikePaths() const { return _friendlyStrikePaths; }

    bool interceptVisualizationEnabled() const;

    QVariantList interceptSectorPath() const { return _interceptSectorPath; }

    QVariantList friendlyLockSectorBands() const { return _friendlyLockSectorBands; }

    QVariantList friendlyLockSectorCenterlineDash() const { return _friendlyLockSectorCenterlineDash; }

    QGeoCoordinate interceptPointA() const { return _interceptPointA; }

    QGeoCoordinate interceptPointB() const { return _interceptPointB; }

    QGeoCoordinate interceptPointG() const { return _interceptPointG; }

    QGeoCoordinate interceptPointC() const { return _interceptPointC; }

    QGeoCoordinate interceptPointD() const { return _interceptPointD; }

    bool interceptHeadOnMode() const { return _headOnMode; }

    double interceptApproachCaptureRadiusM() const;

    QVariantList interceptCircleGPath() const { return _interceptCircleGPath; }

    QVariantList interceptCircleAPath() const { return _interceptCircleAPath; }

    QVariantList interceptCircleGDashSegments() const { return _interceptCircleGDashSegments; }

    QVariantList interceptCircleADashSegments() const { return _interceptCircleADashSegments; }

    QVariantList interceptCircleCDashSegments() const { return _interceptCircleCDashSegments; }

    QVariantList interceptCircleDDashSegments() const { return _interceptCircleDDashSegments; }



    Q_INVOKABLE void startMission(const QVariantList &vehicleIds);

    Q_INVOKABLE void cancelMission();

    Q_INVOKABLE bool isParticipant(int vehicleId) const;



    Q_SIGNAL void missionActiveChanged();

    Q_SIGNAL void participantVehicleIdsChanged();

    Q_SIGNAL void friendlyStrikePathsChanged();

    Q_SIGNAL void interceptVisualizationEnabledChanged();

    Q_SIGNAL void interceptGeometryChanged();

    Q_SIGNAL void friendlyLockSectorChanged();



private slots:

    void _onTick();

    void _onEnemyDisappeared(const QString &targetId);

    void _onStrikeTargetLatestCoordinateChanged();



private:

    Vehicle *_vehicleForId(int vehicleId) const;

    void _finishMission(bool rtl);

    void _sendStrikeTargetNotifyToParticipants(const QGeoCoordinate &targetCoord);

    void _rtlAllParticipants();

    void _sendGotoAll(bool forceSend = false);

    static double _strikeGuidedMaxGroundSpeedMps(Vehicle *vehicle);

    void _forceStrikeNavSpeedParams(Vehicle *vehicle, double targetMps);

    void _applyStrikeGuidedMaxGroundSpeed(Vehicle *vehicle);

    void _appendPathsFromVehiclePositions();

    void _rebuildPathsVariant();

    void _rebuildParticipantVariant();

    QGeoCoordinate _strikeWaypointCoordinate() const;

    QGeoCoordinate _strikeWaypointCoordinateForVehicle(Vehicle *vehicle) const;

    void _tryStartGotoPhaseWithRetry(int attempt);

    bool _strikeSendGuidedGotoThisTick(Vehicle *vehicle, const QGeoCoordinate &dest, bool forceSend);

    void _lockHeadOnModeFromLead();

    void _lockApproachModes();

    void _updateInterceptGeometry();

    void _updateFriendlyLockSectorPath();

    void _checkApproachPhaseTransitions();

    QGeoCoordinate _approachWaypointForVehicle(Vehicle *vehicle) const;
    QGeoCoordinate _tailTurnBackWaypointForVehicle(Vehicle *vehicle) const;

    int _participantIndex(int vehicleId) const;

    StrikePhase _phaseForVehicle(int vehicleId) const;

    bool _vehicleInApproachPhase(int vehicleId) const;

    double _strikeTurnRadiusMForVehicle(Vehicle *vehicle) const;

    double _strikeTurnRadiusM() const;

    double _headOnApproachCaptureRadiusM() const;

    void _rebuildHeadOnApproachCirclePaths();

    double _courseFromTrajectoryFallback() const;

    void _clearInterceptGeometry();

    void _emitInterceptGeometryChanged();

    StrikeIntercept::Kinematics _effectiveTargetKinematics() const;

    void _computeAndLockPointG(bool allowRelock);

    void _maybeRecomputeLockedPointG();

    bool _enemyTrajectoryChangedSignificantly() const;

    void _maybeSwitchHeadOnToTailChase();

    void _switchMissionToTailChase();



    VideoManager *_videoManager = nullptr;

    QTimer *_tickTimer = nullptr;



    bool _missionActive = false;

    QList<int> _participantIds;

    QVariantList _participantIdsVariant;

    QVariantList _friendlyStrikePaths;

    QHash<int, QList<QGeoCoordinate>> _pathsByVehicle;

    QHash<int, double> _lastStrikeGuidedSpeedInfoMps;

    int _strikeGotoDiagTick = 0;

    QHash<int, QGeoCoordinate> _lastStrikeGotoDestByVehicleId;

    QHash<int, qint64> _lastStrikeGotoCommandMsByVehicleId;

    QHash<int, StrikePhase> _phaseByVehicle;

    QHash<int, bool> _forceGotoNextTickByVehicle;

    QHash<int, bool> _approachGotoSentByVehicle;
    QHash<int, bool> _tailApproachDGuideSentByVehicle;
    QHash<int, bool> _tailApproachCGuideSentByVehicle;
    QHash<int, QGeoCoordinate> _tailTurnCenterByVehicle;
    QHash<int, double> _tailTurnLastBearingByVehicle;
    QHash<int, double> _tailTurnAccumulatedDegByVehicle;

    bool _headOnMode = true;

    bool _headOnToTailSwitchDone = false;

    int _headOnOutsideSectorTickStreak = 0;

    bool _approachModesLocked = false;

    bool _interceptPointGLocked = false;

    double _gLockCourseDeg = 0.0;

    double _gLockSpeedMps = 0.0;

    QGeoCoordinate _interceptPointA;

    QGeoCoordinate _interceptPointB;

    QGeoCoordinate _interceptPointG;

    QGeoCoordinate _interceptPointC;

    QGeoCoordinate _interceptPointD;

    QVariantList _interceptSectorPath;

    QVariantList _friendlyLockSectorBands;

    QVariantList _friendlyLockSectorCenterlineDash;

    static constexpr double kFriendlyLockSectorRadiusM = 2000.0;

    QVariantList _interceptCircleGPath;

    QVariantList _interceptCircleAPath;

    QVariantList _interceptCircleGDashSegments;

    QVariantList _interceptCircleADashSegments;

    QVariantList _interceptCircleCDashSegments;

    QVariantList _interceptCircleDDashSegments;

    static constexpr double kDefaultStrikeTurnRadiusM = 120.0;

    static constexpr double kMinStrikeTurnRadiusM = 25.0;

    static constexpr double kHeadOnInterceptBehindScale = 2.0;

    static constexpr double kTailInterceptAheadScale = 0.5;
    static constexpr double kTailTurnBackExitTurnDeg = 140.0;

    static constexpr double kApproachGCaptureRadiusScale = 2.0;

    static constexpr double kApproachCaptureRadiusScale = 1.2;

    static constexpr double kTrajectoryCourseChangeDeg = 12.0;

    static constexpr double kTrajectorySpeedChangeMinMps = 5.0;



    static constexpr double kAltitudeBelowTargetMeters = 10.0;

    static constexpr double kStrikeFallbackMaxGroundSpeedMps = 40.0;

    static constexpr double kGotoMinRelAltMeters = 8.0;

    static constexpr int kGotoPhaseRetryIntervalMs = 500;

    static constexpr int kGotoPhaseMaxRetries = 50;

    static constexpr int kHeadOnToTailOutsideSectorTicks = 1;

    /// Head-on axis: lead behind enemy center (m). Triggers tail turnback without waiting for sector exit.
    static constexpr double kHeadOnToTailPassEnemyAlongAxisM = 0.0;

    /// Head-on axis: lead beyond B by this margin (m). Catches overshoot while still inside the sector cone.
    static constexpr double kHeadOnToTailPassBMarginM = 50.0;

    static constexpr double kGuideStaggerMeters = 5.0;

    static constexpr double kSectorRadiusScale = 1.2;

};


