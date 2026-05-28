#include "StrikeMissionController.h"
#include "StrikeIntercept.h"
#include "Fact.h"
#include "MultiVehicleManager.h"
#include "ParameterManager.h"
#include "QGCApplication.h"
#include "SettingsManager.h"
#include "FlyViewSettings.h"
#include "Vehicle.h"
#include "VideoManager.h"

#include <QtCore/QtGlobal>
#include <QtCore/QStringList>
#include <QtCore/QDateTime>
#include <QtCore/QLoggingCategory>
#include <QtCore/QSet>
#include <QtCore/QtMath>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <cmath>

Q_LOGGING_CATEGORY(strikeMissionControllerLog, "Video.StrikeMissionController")

namespace {

double _paramSpeedMps(ParameterManager *pm, int comp, const QString &name, double scaleToMps)
{
    if (!pm->parameterExists(comp, name)) {
        return NAN;
    }
    const double raw = pm->getParameter(comp, name)->rawValue().toDouble();
    if (!std::isfinite(raw) || raw <= 0.0) {
        return NAN;
    }
    return raw * scaleToMps;
}

/// ArduPilot mixed conventions: small values treated as m/s, large as cm/s (e.g. Q_WP_SPEED).
double _paramHorizontalSpeedHeuristicMps(ParameterManager *pm, int comp, const QString &name)
{
    if (!pm->parameterExists(comp, name)) {
        return NAN;
    }
    const double raw = pm->getParameter(comp, name)->rawValue().toDouble();
    if (!std::isfinite(raw) || raw <= 0.0) {
        return NAN;
    }
    if (raw <= 35.0) {
        return raw;
    }
    return raw * 0.01;
}

static QSet<int> s_strikeSpeedFallbackWarnedVehicleIds;

/// QuadPlane reports MAV_TYPE_FIXED_WING but hovers in VTOL with ~0 airspeed. Vehicle::inFwdFlight() is always true
/// for fixed-wing classes, while EXTENDED_SYS_STATE only drives vtolInFwdFlight when Vehicle::vtol() — false for
/// FIXED_WING — so using plane-style DO_REPOSITION loiter radius during Q-hover breaks guided (full throttle, ~0 speed).
constexpr double kStrikeFwStyleRepositionMinAirspeedMps = 6.0;

static double strikeGotoForwardFlightLoiterRadForVehicle(Vehicle *v)
{
    if (!v) {
        return 0.;
    }
    const double asp = v->airSpeed()->rawValue().toDouble();

    if (v->vtol()) {
        return v->vtolInFwdFlight()
                ? SettingsManager::instance()->flyViewSettings()->forwardFlightGoToLocationLoiterRad()->rawValue().toDouble()
                : 0.;
    }
    if (v->fixedWing()) {
        if (std::isfinite(asp) && asp >= kStrikeFwStyleRepositionMinAirspeedMps) {
            return SettingsManager::instance()->flyViewSettings()->forwardFlightGoToLocationLoiterRad()->rawValue().toDouble();
        }
        return 0.;
    }
    return 0.;
}

/// Avoid multicopter-style MAV_CMD_DO_CHANGE_SPEED (ground) every tick while QuadPlane is in Q-mode on a FIXED_WING heartbeat.
static bool strikeSkipGroundSpeedChangeForPlaneHover(Vehicle *v)
{
    if (!v || !v->fixedWing() || v->vtol()) {
        return false;
    }
    const double asp = v->airSpeed()->rawValue().toDouble();
    return !std::isfinite(asp) || asp < kStrikeFwStyleRepositionMinAirspeedMps;
}

constexpr int kStrikeMissionTickIntervalMs = 1000;
constexpr qint64 kStrikeGotoMinIntervalMs = 2000;
constexpr double kStrikeUdpDestMoveResendM = 20.0;

double strikeGuidedGroundSpeedFromSettings()
{
    return SettingsManager::instance()->flyViewSettings()->strikeGuidedGroundSpeedMps()->rawValue().toDouble();
}

} // namespace

bool StrikeMissionController::_strikeSendGuidedGotoThisTick(Vehicle *vehicle, const QGeoCoordinate &dest, bool forceSend)
{
    if (!vehicle) {
        return false;
    }
    const int id = vehicle->id();
    if (forceSend || _forceGotoNextTickByVehicle.value(id, false)) {
        return true;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!_lastStrikeGotoCommandMsByVehicleId.contains(id)) {
        return true;
    }
    if (now - _lastStrikeGotoCommandMsByVehicleId.value(id) >= kStrikeGotoMinIntervalMs) {
        return true;
    }
    const QGeoCoordinate last = _lastStrikeGotoDestByVehicleId.value(id);
    if (!last.isValid() || last.distanceTo(dest) >= kStrikeUdpDestMoveResendM) {
        return true;
    }
    return false;
}

bool StrikeMissionController::interceptVisualizationEnabled() const
{
    if (!_missionActive) {
        return false;
    }
    return SettingsManager::instance()->flyViewSettings()->strikeVisualizationEnabled()->rawValue().toBool();
}

StrikeMissionController::StrikePhase StrikeMissionController::_phaseForVehicle(int vehicleId) const
{
    return _phaseByVehicle.value(vehicleId, StrikePhase::ApproachToG);
}

int StrikeMissionController::_participantIndex(int vehicleId) const
{
    return _participantIds.indexOf(vehicleId);
}

double StrikeMissionController::_courseFromTrajectoryFallback() const
{
    const QVariantList trajectory = _videoManager->strikeTargetTrajectory();
    if (trajectory.size() < 2) {
        return 0.0;
    }
    const QGeoCoordinate a = trajectory.at(trajectory.size() - 2).value<QGeoCoordinate>();
    const QGeoCoordinate b = trajectory.at(trajectory.size() - 1).value<QGeoCoordinate>();
    if (!a.isValid() || !b.isValid()) {
        return 0.0;
    }
    return a.azimuthTo(b);
}

void StrikeMissionController::_clearInterceptGeometry()
{
    _interceptPointA = {};
    _interceptPointB = {};
    _interceptPointG = {};
    _interceptPointC = {};
    _interceptPointD = {};
    _interceptSectorPath.clear();
    _interceptCircleGPath.clear();
    _interceptCircleAPath.clear();
    _interceptCircleGDashSegments.clear();
    _interceptCircleADashSegments.clear();
}

double StrikeMissionController::_strikeTurnRadiusMForVehicle(Vehicle *vehicle) const
{
    constexpr double kDefault = kDefaultStrikeTurnRadiusM;
    if (!vehicle) {
        return kDefault;
    }

    ParameterManager *const pm = vehicle->parameterManager();
    const int comp = ParameterManager::defaultComponentId;

    auto readPositiveM = [&](const QString &name) -> double {
        const double v = _paramSpeedMps(pm, comp, name, 1.0);
        if (std::isfinite(v) && v >= kMinStrikeTurnRadiusM) {
            return v;
        }
        return NAN;
    };

    if (vehicle->apmFirmware() && (vehicle->fixedWing() || vehicle->vtol())) {
        const double wpRadius = readPositiveM(QStringLiteral("WP_RADIUS"));
        if (std::isfinite(wpRadius)) {
            return wpRadius;
        }
        const double loiterRad = readPositiveM(QStringLiteral("WP_LOITER_RAD"));
        if (std::isfinite(loiterRad)) {
            return loiterRad;
        }
    }

    if (vehicle->px4Firmware()) {
        const double loiterRad = readPositiveM(QStringLiteral("NAV_LOITER_RAD"));
        if (std::isfinite(loiterRad)) {
            return loiterRad;
        }
    }

    return kDefault;
}

double StrikeMissionController::_strikeTurnRadiusM() const
{
    if (_participantIds.isEmpty()) {
        return kDefaultStrikeTurnRadiusM;
    }
    return _strikeTurnRadiusMForVehicle(_vehicleForId(_participantIds.first()));
}

double StrikeMissionController::interceptApproachCaptureRadiusM() const
{
    const double r = _strikeTurnRadiusM();
    if (!std::isfinite(r) || r <= 0.0) {
        return 0.0;
    }
    return r * kApproachCaptureRadiusScale;
}

double StrikeMissionController::_headOnApproachCaptureRadiusM() const
{
    return interceptApproachCaptureRadiusM();
}

void StrikeMissionController::_rebuildHeadOnApproachCirclePaths()
{
    _interceptCircleGPath.clear();
    _interceptCircleAPath.clear();
    _interceptCircleGDashSegments.clear();
    _interceptCircleADashSegments.clear();
    if (!_headOnMode || !_missionActive) {
        return;
    }

    const double aCaptureR = _headOnApproachCaptureRadiusM();
    const double gCaptureR = _strikeTurnRadiusM() * kApproachGCaptureRadiusScale;
    if (aCaptureR <= 1.0 && gCaptureR <= 1.0) {
        return;
    }

    auto appendCircle = [&](const QGeoCoordinate &center, double radiusM, QVariantList &outPath, QVariantList &outDash) {
        if (radiusM <= 1.0) {
            return;
        }
        const QList<QGeoCoordinate> coords = StrikeIntercept::buildMapCirclePath(center, radiusM);
        outPath.reserve(coords.size());
        for (const QGeoCoordinate &c : coords) {
            outPath.append(QVariant::fromValue(c));
        }

        const QList<QList<QGeoCoordinate>> dashSegs = StrikeIntercept::buildDashedMapCircleSegments(center, radiusM);
        outDash.reserve(dashSegs.size());
        for (const QList<QGeoCoordinate> &seg : dashSegs) {
            QVariantList pathVar;
            pathVar.reserve(seg.size());
            for (const QGeoCoordinate &c : seg) {
                pathVar.append(QVariant::fromValue(c));
            }
            QVariantMap m;
            m.insert(QStringLiteral("path"), pathVar);
            outDash.append(m);
        }
    };

    if (_interceptPointG.isValid()) {
        appendCircle(_interceptPointG, gCaptureR, _interceptCircleGPath, _interceptCircleGDashSegments);
    }
    if (_interceptPointA.isValid()) {
        appendCircle(_interceptPointA, aCaptureR, _interceptCircleAPath, _interceptCircleADashSegments);
    }
}

bool StrikeMissionController::_vehicleInApproachPhase(int vehicleId) const
{
    const StrikePhase phase = _phaseForVehicle(vehicleId);
    if (_headOnMode) {
        return phase == StrikePhase::ApproachToG || phase == StrikePhase::ApproachToA;
    }
    return phase == StrikePhase::ApproachToB;
}

void StrikeMissionController::_emitInterceptGeometryChanged()
{
    emit interceptGeometryChanged();
}

void StrikeMissionController::_lockHeadOnModeFromLead()
{
    if (_participantIds.isEmpty()) {
        return;
    }

    FlyViewSettings *const settings = SettingsManager::instance()->flyViewSettings();
    const double viewAngleDeg = settings->strikeViewAngleDeg()->rawValue().toDouble();
    const QGeoCoordinate enemy = _videoManager->strikeTargetLatestCoordinate();
    const StrikeIntercept::Kinematics kin = _videoManager->strikeTargetKinematics();
    const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());

    Vehicle *const lead = _vehicleForId(_participantIds.first());
    if (lead && lead->coordinate().isValid() && enemy.isValid()) {
        _headOnMode = StrikeIntercept::isWithinStrikeSector(enemy, lead->coordinate(), courseDeg, viewAngleDeg);
    } else {
        _headOnMode = true;
    }
}

void StrikeMissionController::_lockApproachModes()
{
    if (_approachModesLocked || _participantIds.isEmpty()) {
        return;
    }

    _lockHeadOnModeFromLead();

    _phaseByVehicle.clear();
    for (int id : std::as_const(_participantIds)) {
        _phaseByVehicle.insert(id, _headOnMode ? StrikePhase::ApproachToG : StrikePhase::ApproachToB);
    }

    _approachModesLocked = true;
    _updateInterceptGeometry();
    if (_headOnMode && !_interceptPointGLocked) {
        _computeAndLockPointG(false);
    }

    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] approach mode locked"
            << (_headOnMode ? "head_on" : "tail_chase");
}

void StrikeMissionController::_updateInterceptGeometry()
{
    if (!_missionActive) {
        return;
    }

    const QGeoCoordinate enemy = _videoManager->strikeTargetLatestCoordinate();
    if (!enemy.isValid() || !std::isfinite(enemy.altitude()) || qIsNaN(enemy.altitude())) {
        _clearInterceptGeometry();
        _emitInterceptGeometryChanged();
        return;
    }

    FlyViewSettings *const settings = SettingsManager::instance()->flyViewSettings();
    const double lockDistM = settings->strikeLockDistanceM()->rawValue().toDouble();
    const double cutInDistM = settings->strikeCutInDistanceM()->rawValue().toDouble();
    const double tailDistCM = settings->strikeTailPointCDistanceM()->rawValue().toDouble();
    const double tailDistCDM = settings->strikeTailPointDDistanceM()->rawValue().toDouble();
    const double viewAngleDeg = settings->strikeViewAngleDeg()->rawValue().toDouble();
    const StrikeIntercept::Kinematics kin = _videoManager->strikeTargetKinematics();
    const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());
    const double axisAz = StrikeIntercept::interceptAxisAzimuthDeg(courseDeg, _headOnMode);
    const double altAmsl = enemy.altitude() - kAltitudeBelowTargetMeters;

    if (_headOnMode) {
        _interceptPointC = {};
        _interceptPointD = {};
        const double distAM = lockDistM;
        const double distBM = lockDistM + cutInDistM;
        _interceptPointA = StrikeIntercept::pointOnInterceptAxis(enemy, axisAz, distAM, altAmsl);
        _interceptPointB = StrikeIntercept::pointOnInterceptAxis(enemy, axisAz, distBM, altAmsl);
    } else {
        _interceptPointA = {};
        _interceptPointB = {};
        _interceptPointG = {};
        const double distDM = tailDistCM + tailDistCDM;
        _interceptPointC = StrikeIntercept::pointOnInterceptAxis(enemy, axisAz, tailDistCM, altAmsl);
        _interceptPointD = StrikeIntercept::pointOnInterceptAxis(enemy, axisAz, distDM, altAmsl);
    }

    double nearestFriendlyDistM = -1.0;
    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v || !v->coordinate().isValid()) {
            continue;
        }
        const double d = enemy.distanceTo(v->coordinate());
        if (nearestFriendlyDistM < 0.0 || d < nearestFriendlyDistM) {
            nearestFriendlyDistM = d;
        }
    }
    const double minSectorRadiusM = _headOnMode
            ? (lockDistM + cutInDistM) * 2.0
            : (tailDistCM + tailDistCDM) * 2.0;
    double sectorRadiusM = minSectorRadiusM;
    if (nearestFriendlyDistM > 1.0) {
        sectorRadiusM = qMax(minSectorRadiusM, nearestFriendlyDistM * kSectorRadiusScale);
    }

    const QList<QGeoCoordinate> sectorCoords = StrikeIntercept::buildStrikeSectorPath(
            enemy, axisAz, sectorRadiusM, viewAngleDeg);
    _interceptSectorPath.clear();
    _interceptSectorPath.reserve(sectorCoords.size());
    for (const QGeoCoordinate &c : sectorCoords) {
        _interceptSectorPath.append(QVariant::fromValue(c));
    }

    if (_headOnMode) {
        _maybeRecomputeLockedPointG();
        _rebuildHeadOnApproachCirclePaths();
    } else {
        _interceptCircleGPath.clear();
        _interceptCircleAPath.clear();
        _interceptCircleGDashSegments.clear();
        _interceptCircleADashSegments.clear();
    }

    _emitInterceptGeometryChanged();
}

StrikeIntercept::Kinematics StrikeMissionController::_effectiveTargetKinematics() const
{
    return _videoManager->strikeTargetKinematics();
}

void StrikeMissionController::_computeAndLockPointG(bool allowRelock)
{
    if (_interceptPointGLocked && !allowRelock) {
        return;
    }

    if (_participantIds.isEmpty() || !_interceptPointB.isValid()) {
        return;
    }

    const QGeoCoordinate enemy = _videoManager->strikeTargetLatestCoordinate();
    if (!enemy.isValid()) {
        return;
    }

    Vehicle *const lead = _vehicleForId(_participantIds.first());
    if (!lead || !lead->coordinate().isValid()) {
        return;
    }
    const QGeoCoordinate interceptorPos = lead->coordinate();

    const StrikeIntercept::Kinematics kin = _effectiveTargetKinematics();
    const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());
    FlyViewSettings *const settings = SettingsManager::instance()->flyViewSettings();
    const double altAmsl = enemy.altitude() - kAltitudeBelowTargetMeters;
    const double speedMps = strikeGuidedGroundSpeedFromSettings();
    if (speedMps < 0.5) {
        return;
    }

    const QGeoCoordinate pointBAtLock = _interceptPointB;
    const double distAM = settings->strikeLockDistanceM()->rawValue().toDouble();
    const double distBM = distAM + settings->strikeCutInDistanceM()->rawValue().toDouble();
    const double axisAz = StrikeIntercept::interceptAxisAzimuthDeg(courseDeg, _headOnMode);
    const QGeoCoordinate predictedG = StrikeIntercept::predictGToMeetPointBOnAxis(
            interceptorPos,
            pointBAtLock,
            enemy,
            axisAz,
            distAM,
            distBM,
            kin,
            speedMps,
            altAmsl,
            _headOnMode);

    if (!predictedG.isValid()) {
        return;
    }

    const double distGtoBNow = predictedG.distanceTo(pointBAtLock);
    const double vSpeed = kin.valid ? kin.speedMps : 0.0;
    if (!kin.valid) {
        qCInfo(strikeMissionControllerLog)
                << "[StrikeMission] defer G lock: need at least two radar fixes for target velocity";
        return;
    }

    _interceptPointG = predictedG;
    _interceptPointGLocked = true;
    _gLockCourseDeg = courseDeg;
    _gLockSpeedMps = kin.valid ? kin.speedMps : 0.0;
    _approachGotoSentByVehicle.clear();
    if (allowRelock) {
        for (int id : std::as_const(_participantIds)) {
            _forceGotoNextTickByVehicle.insert(id, true);
        }
    }

    const double distGtoEnemy = _interceptPointG.distanceTo(enemy);
    const double distBtoEnemy = pointBAtLock.distanceTo(enemy);
    const double distGtoInterceptorAtLock = _interceptPointG.distanceTo(interceptorPos);
    const double distBtoInterceptorAtLock = pointBAtLock.distanceTo(interceptorPos);
    const double leadAlongAxisM = qAbs(StrikeIntercept::signedAxisDistanceFromEnemyM(enemy, _interceptPointG, axisAz)
            - StrikeIntercept::signedAxisDistanceFromEnemyM(enemy, pointBAtLock, axisAz));
    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] locked G dist_G_to_B_now_m" << distGtoBNow
            << "lead_along_axis_m" << leadAlongAxisM
            << "range_interceptor_to_B_m" << distBtoInterceptorAtLock
            << "dist_G_to_enemy_m" << distGtoEnemy << "dist_B_to_enemy_m" << distBtoEnemy
            << "dist_G_to_interceptor_at_lock_m" << distGtoInterceptorAtLock
            << "head_on" << _headOnMode << "tail_chase" << (!_headOnMode)
            << "target_speed_mps" << vSpeed
            << "interceptor_speed_mps" << speedMps << "kin_valid" << kin.valid;

    _rebuildHeadOnApproachCirclePaths();
    _emitInterceptGeometryChanged();
}

void StrikeMissionController::_maybeRecomputeLockedPointG()
{
    if (!_approachModesLocked || !_headOnMode) {
        return;
    }

    if (!_interceptPointGLocked) {
        _computeAndLockPointG(false);
        return;
    }

    if (!_enemyTrajectoryChangedSignificantly()) {
        return;
    }

    qCInfo(strikeMissionControllerLog) << "[StrikeMission] enemy trajectory changed; recomputing locked G";
    _computeAndLockPointG(true);
}

bool StrikeMissionController::_enemyTrajectoryChangedSignificantly() const
{
    const StrikeIntercept::Kinematics kin = _effectiveTargetKinematics();
    const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());
    if (StrikeIntercept::smallestAngleDiffDeg(courseDeg, _gLockCourseDeg) > kTrajectoryCourseChangeDeg) {
        return true;
    }

    const double speedMps = kin.valid ? kin.speedMps : 0.0;
    if (_gLockSpeedMps >= 0.5 && speedMps >= 0.5) {
        const double delta = qAbs(speedMps - _gLockSpeedMps);
        if (delta > qMax(kTrajectorySpeedChangeMinMps, _gLockSpeedMps * 0.25)) {
            return true;
        }
    } else if ((_gLockSpeedMps < 0.5) != (speedMps < 0.5)) {
        return true;
    }

    return false;
}

void StrikeMissionController::_switchMissionToTailChase()
{
    _headOnToTailSwitchDone = true;
    _headOnOutsideSectorTickStreak = 0;
    _headOnMode = false;
    _interceptPointGLocked = false;
    _gLockCourseDeg = 0.0;
    _gLockSpeedMps = 0.0;
    _interceptPointG = {};
    _approachGotoSentByVehicle.clear();

    for (int id : std::as_const(_participantIds)) {
        _forceGotoNextTickByVehicle.insert(id, true);
        if (_phaseForVehicle(id) == StrikePhase::Intercept) {
            _phaseByVehicle.insert(id, StrikePhase::ApproachToB);
        }
    }

    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] head-on intercept failed (friendly outside strike sector);"
            << "switching to tail_chase and re-approach via point D";

    _updateInterceptGeometry();
    _rebuildHeadOnApproachCirclePaths();
    _emitInterceptGeometryChanged();
}

void StrikeMissionController::_maybeSwitchHeadOnToTailChase()
{
    if (!_missionActive || !_approachModesLocked || !_headOnMode || _headOnToTailSwitchDone) {
        _headOnOutsideSectorTickStreak = 0;
        return;
    }
    if (_participantIds.isEmpty()) {
        return;
    }

    Vehicle *const lead = _vehicleForId(_participantIds.first());
    if (!lead || !lead->coordinate().isValid()) {
        _headOnOutsideSectorTickStreak = 0;
        return;
    }
    if (_phaseForVehicle(lead->id()) != StrikePhase::Intercept) {
        _headOnOutsideSectorTickStreak = 0;
        return;
    }

    const QGeoCoordinate enemy = _videoManager->strikeTargetLatestCoordinate();
    if (!enemy.isValid()) {
        return;
    }

    FlyViewSettings *const settings = SettingsManager::instance()->flyViewSettings();
    const double viewAngleDeg = settings->strikeViewAngleDeg()->rawValue().toDouble();
    const StrikeIntercept::Kinematics kin = _effectiveTargetKinematics();
    const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());

    if (StrikeIntercept::isWithinStrikeSector(enemy, lead->coordinate(), courseDeg, viewAngleDeg)) {
        _headOnOutsideSectorTickStreak = 0;
        return;
    }

    ++_headOnOutsideSectorTickStreak;
    if (_headOnOutsideSectorTickStreak < kHeadOnToTailOutsideSectorTicks) {
        return;
    }

    _switchMissionToTailChase();
}

void StrikeMissionController::_checkApproachPhaseTransitions()
{
    if (!_approachModesLocked) {
        return;
    }

    if (_headOnMode && !_interceptPointGLocked) {
        return;
    }
    if (!_headOnMode && !_interceptPointD.isValid()) {
        return;
    }

    for (int id : std::as_const(_participantIds)) {
        if (!_vehicleInApproachPhase(id)) {
            continue;
        }
        Vehicle *v = _vehicleForId(id);
        if (!v || !v->coordinate().isValid()) {
            continue;
        }

        const StrikePhase phase = _phaseForVehicle(id);
        const double turnRadiusM = _strikeTurnRadiusMForVehicle(v);
        double captureRadiusM = turnRadiusM * kApproachCaptureRadiusScale;
        if (_headOnMode && phase == StrikePhase::ApproachToG) {
            captureRadiusM = turnRadiusM * kApproachGCaptureRadiusScale;
        }
        if (captureRadiusM <= 1.0) {
            continue;
        }
        QGeoCoordinate captureCenter;
        if (_headOnMode) {
            if (phase == StrikePhase::ApproachToG) {
                if (!_interceptPointG.isValid()) {
                    continue;
                }
                captureCenter = _interceptPointG;
            } else if (phase == StrikePhase::ApproachToA) {
                if (!_interceptPointA.isValid()) {
                    continue;
                }
                captureCenter = _interceptPointA;
            } else {
                continue;
            }
        } else {
            if (!_interceptPointD.isValid()) {
                continue;
            }
            captureCenter = _interceptPointD;
        }

        const double distToCenter = v->coordinate().distanceTo(captureCenter);
        if (distToCenter > captureRadiusM) {
            continue;
        }

        if (_headOnMode && phase == StrikePhase::ApproachToG) {
            _phaseByVehicle.insert(id, StrikePhase::ApproachToA);
            _approachGotoSentByVehicle.remove(id);
            _forceGotoNextTickByVehicle.insert(id, true);
            const double asp = v->airSpeed()->rawValue().toDouble();
            const double gspd = v->groundSpeed()->rawValue().toDouble();
            const double thr = v->throttlePct()->rawValue().toDouble();
            const double hdg = v->heading()->rawValue().toDouble();
            const QString fmode = v->flightMode();
            const QGeoCoordinate nextA = _approachWaypointForVehicle(v);
            const QGeoCoordinate enemy = _videoManager->strikeTargetLatestCoordinate();
            qCInfo(strikeMissionControllerLog)
                    << "[StrikeMission] vehicle" << id << "entered G capture circle (2R)"
                    << "dist_to_G_m" << distToCenter << "capture_radius_m" << captureRadiusM
                    << "airspeed_mps" << asp
                    << "groundspeed_mps" << gspd
                    << "throttle_pct" << thr
                    << "heading_deg" << hdg
                    << "flight_mode" << fmode
                    << "enemy_deg" << enemy.latitude() << enemy.longitude()
                    << "G_deg" << _interceptPointG.latitude() << _interceptPointG.longitude()
                    << "A_deg" << nextA.latitude() << nextA.longitude()
                    << "guiding_to_A";
            continue;
        }

        _phaseByVehicle.insert(id, StrikePhase::Intercept);
        _forceGotoNextTickByVehicle.insert(id, true);
        qCInfo(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << id
                << (_headOnMode ? "entered A capture circle (1.2R) dist_to_A_m" : "entered D capture circle dist_to_D_m")
                << distToCenter << "capture_radius_m" << captureRadiusM
                << "switching to intercept phase";
    }
}

QGeoCoordinate StrikeMissionController::_approachWaypointForVehicle(Vehicle *vehicle) const
{
    if (!vehicle) {
        return {};
    }

    const StrikeIntercept::Kinematics kin = _effectiveTargetKinematics();
    const double courseDeg = _interceptPointGLocked
            ? _gLockCourseDeg
            : StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());
    const int index = _participantIndex(vehicle->id());

    if (_headOnMode) {
        const StrikePhase phase = _phaseForVehicle(vehicle->id());
        if (phase == StrikePhase::ApproachToG) {
            if (!_interceptPointG.isValid()) {
                return {};
            }
            return StrikeIntercept::staggerFromSharedG(_interceptPointG, courseDeg, index, kGuideStaggerMeters);
        }
        if (phase == StrikePhase::ApproachToA) {
            if (!_interceptPointA.isValid()) {
                return {};
            }
            return StrikeIntercept::staggerFromSharedG(_interceptPointA, courseDeg, index, kGuideStaggerMeters);
        }
        return {};
    }

    if (!_interceptPointD.isValid()) {
        return {};
    }
    return StrikeIntercept::staggerFromSharedG(_interceptPointD, courseDeg, index, kGuideStaggerMeters);
}

double StrikeMissionController::_strikeGuidedMaxGroundSpeedMps(Vehicle *vehicle)
{
    if (!vehicle) {
        return NAN;
    }

    // Uses max(WP_SPD, WPNAV_SPEED, …) via firmware plugin (see apmCopterMaximumHorizontalSpeedMps).
    const double pluginMps = vehicle->maximumHorizontalSpeedMultirotor();
    if (std::isfinite(pluginMps) && pluginMps >= 0.5) {
        return pluginMps;
    }

    ParameterManager *const pm = vehicle->parameterManager();
    const int comp = ParameterManager::defaultComponentId;

    double maxMps = NAN;
    auto consider = [&](const QString &name, double scale) {
        const double s = _paramSpeedMps(pm, comp, name, scale);
        if (std::isfinite(s) && s >= 0.5) {
            maxMps = std::isfinite(maxMps) ? qMax(maxMps, s) : s;
        }
    };
    consider(QStringLiteral("WP_SPD"), 1.0);
    consider(QStringLiteral("WPNAV_SPEED"), 0.01);
    consider(QStringLiteral("WPNAV_LOIT_SPEED"), 0.01);
    consider(QStringLiteral("LOIT_SPEED"), 0.01);
    consider(QStringLiteral("WP_SPEED"), 1.0);
    if (std::isfinite(maxMps)) {
        return maxMps;
    }

    double v = _paramHorizontalSpeedHeuristicMps(pm, comp, QStringLiteral("Q_WP_SPEED"));
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }
    v = _paramSpeedMps(pm, comp, QStringLiteral("MPC_XY_VEL_MAX"), 1.0);
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }

    if (!s_strikeSpeedFallbackWarnedVehicleIds.contains(vehicle->id())) {
        (void) s_strikeSpeedFallbackWarnedVehicleIds.insert(vehicle->id());
        qCWarning(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << vehicle->id()
                << "no speed cap from FC/QGC; using fallback" << kStrikeFallbackMaxGroundSpeedMps << "m/s";
    }
    return kStrikeFallbackMaxGroundSpeedMps;
}

StrikeMissionController::StrikeMissionController(VideoManager *videoManager)
    : QObject(videoManager)
    , _videoManager(videoManager)
{
    Q_ASSERT(_videoManager != nullptr);

    _tickTimer = new QTimer(this);
    _tickTimer->setInterval(kStrikeMissionTickIntervalMs);
    connect(_tickTimer, &QTimer::timeout, this, &StrikeMissionController::_onTick);

    connect(_videoManager, &VideoManager::strikeTargetDisappeared,
            this, &StrikeMissionController::_onEnemyDisappeared);
}

Vehicle *StrikeMissionController::_vehicleForId(int vehicleId) const
{
    return MultiVehicleManager::instance()->getVehicleById(vehicleId);
}

bool StrikeMissionController::isParticipant(int vehicleId) const
{
    return _participantIds.contains(vehicleId);
}

void StrikeMissionController::_rebuildParticipantVariant()
{
    _participantIdsVariant.clear();
    for (int id : std::as_const(_participantIds)) {
        _participantIdsVariant.append(id);
    }
}

void StrikeMissionController::_rebuildPathsVariant()
{
    QVariantList list;
    list.reserve(_pathsByVehicle.size());
    for (auto it = _pathsByVehicle.constBegin(); it != _pathsByVehicle.constEnd(); ++it) {
        QVariantMap m;
        m.insert(QStringLiteral("vehicleId"), it.key());
        QVariantList pathVar;
        pathVar.reserve(it.value().size());
        for (const QGeoCoordinate &c : it.value()) {
            pathVar.append(QVariant::fromValue(c));
        }
        m.insert(QStringLiteral("path"), pathVar);
        list.append(m);
    }
    _friendlyStrikePaths = list;
    emit friendlyStrikePathsChanged();
}

QGeoCoordinate StrikeMissionController::_strikeWaypointCoordinate() const
{
    return _strikeWaypointCoordinateForVehicle(nullptr);
}

QGeoCoordinate StrikeMissionController::_strikeWaypointCoordinateForVehicle(Vehicle *vehicle) const
{
    const QGeoCoordinate target = _videoManager->strikeTargetLatestCoordinate();
    if (!target.isValid()) {
        return {};
    }
    const double alt = target.altitude();
    if (!std::isfinite(alt) || qIsNaN(alt)) {
        return {};
    }

    if (vehicle && _approachModesLocked && _vehicleInApproachPhase(vehicle->id())) {
        if (_headOnMode) {
            if (_phaseForVehicle(vehicle->id()) == StrikePhase::ApproachToG && !_interceptPointGLocked) {
                return {};
            }
        } else if (!_interceptPointD.isValid()) {
            return {};
        }
        return _approachWaypointForVehicle(vehicle);
    }

    if (vehicle && _approachModesLocked && _headOnMode
            && _phaseForVehicle(vehicle->id()) == StrikePhase::Intercept) {
        const StrikeIntercept::Kinematics kin = _effectiveTargetKinematics();
        const double courseDeg = StrikeIntercept::resolveTargetCourseDeg(kin, _courseFromTrajectoryFallback());
        const double turnR = _strikeTurnRadiusMForVehicle(vehicle);
        const double altAmsl = alt - kAltitudeBelowTargetMeters;
        const int index = _participantIndex(vehicle->id());
        QGeoCoordinate behind = StrikeIntercept::headOnInterceptGuideBehindEnemy(
                target,
                courseDeg,
                kHeadOnInterceptBehindScale * turnR,
                altAmsl);
        if (behind.isValid() && index > 0) {
            behind = StrikeIntercept::staggerFromSharedG(behind, courseDeg, index, kGuideStaggerMeters);
        }
        if (behind.isValid()) {
            return behind;
        }
    }

    const double interceptorSpeedMps = strikeGuidedGroundSpeedFromSettings();
    if (!vehicle || !vehicle->coordinate().isValid() || interceptorSpeedMps < 0.5) {
        QGeoCoordinate c = target;
        c.setAltitude(alt - kAltitudeBelowTargetMeters);
        return c;
    }

    const QGeoCoordinate wp = StrikeIntercept::guidedWaypointForIntercept(
            vehicle->coordinate(),
            target,
            _effectiveTargetKinematics(),
            interceptorSpeedMps,
            kAltitudeBelowTargetMeters);
    if (!wp.isValid() || !std::isfinite(wp.altitude()) || qIsNaN(wp.altitude())) {
        QGeoCoordinate c = target;
        c.setAltitude(alt - kAltitudeBelowTargetMeters);
        return c;
    }
    return wp;
}

void StrikeMissionController::_rtlAllParticipants()
{
    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v) {
            continue;
        }
        v->guidedModeRTL(false);
    }
}

void StrikeMissionController::_finishMission(bool rtl)
{
    QStringList idStrs;
    for (int id : std::as_const(_participantIds)) {
        idStrs.append(QString::number(id));
    }
    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] finish rtl=" << rtl << "participant_vehicle_ids" << idStrs.join(QLatin1Char(','));

    _tickTimer->stop();
    if (rtl) {
        _rtlAllParticipants();
    }

    s_strikeSpeedFallbackWarnedVehicleIds.clear();
    _lastStrikeGuidedSpeedInfoMps.clear();
    _strikeGotoDiagTick = 0;
    _lastStrikeGotoDestByVehicleId.clear();
    _lastStrikeGotoCommandMsByVehicleId.clear();
    _phaseByVehicle.clear();
    _forceGotoNextTickByVehicle.clear();
    _approachGotoSentByVehicle.clear();
    _approachModesLocked = false;
    _interceptPointGLocked = false;
    _gLockCourseDeg = 0.0;
    _gLockSpeedMps = 0.0;
    _headOnMode = true;
    _headOnToTailSwitchDone = false;
    _headOnOutsideSectorTickStreak = 0;
    _clearInterceptGeometry();

    _missionActive = false;
    _participantIds.clear();
    _participantIdsVariant.clear();
    _pathsByVehicle.clear();
    _friendlyStrikePaths.clear();

    emit missionActiveChanged();
    emit participantVehicleIdsChanged();
    emit friendlyStrikePathsChanged();
    emit interceptVisualizationEnabledChanged();
    _emitInterceptGeometryChanged();
}

void StrikeMissionController::_onEnemyDisappeared(const QString &targetId)
{
    Q_UNUSED(targetId);
    if (!_missionActive) {
        return;
    }

    qgcApp()->showAppMessage(tr("Strike target disappeared. Mission vehicles are returning."));
    _finishMission(true);
}

void StrikeMissionController::cancelMission()
{
    if (!_missionActive) {
        return;
    }

    qgcApp()->showAppMessage(tr("Strike mission canceled."));
    _finishMission(true);
}

void StrikeMissionController::startMission(const QVariantList &vehicleIds)
{
    if (_missionActive) {
        qgcApp()->showAppMessage(tr("A strike mission is already active. Cancel it first."));
        return;
    }

    QList<int> ids;
    ids.reserve(vehicleIds.size());
    for (const QVariant &v : vehicleIds) {
        bool ok = false;
        const int id = v.toInt(&ok);
        if (!ok || id <= 0) {
            continue;
        }
        if (_vehicleForId(id)) {
            ids.append(id);
        }
    }

    if (ids.isEmpty()) {
        qgcApp()->showAppMessage(tr("Select at least one connected vehicle."));
        return;
    }

    const QGeoCoordinate targetCoord = _videoManager->strikeTargetLatestCoordinate();
    if (!targetCoord.isValid()) {
        qgcApp()->showAppMessage(tr("No valid strike target coordinate is currently available."));
        return;
    }
    if (!std::isfinite(targetCoord.altitude()) || qIsNaN(targetCoord.altitude())) {
        qgcApp()->showAppMessage(tr("Strike target is missing a valid altitude: the UDP packet must provide altitudeM (AMSL altitude in meters)."));
        return;
    }

    _participantIds = ids;
    _rebuildParticipantVariant();
    _pathsByVehicle.clear();
    for (int id : std::as_const(_participantIds)) {
        _pathsByVehicle.insert(id, {});
    }
    _lastStrikeGotoDestByVehicleId.clear();
    _lastStrikeGotoCommandMsByVehicleId.clear();
    _lastStrikeGuidedSpeedInfoMps.clear();
    _phaseByVehicle.clear();
    _forceGotoNextTickByVehicle.clear();
    _approachGotoSentByVehicle.clear();
    _approachModesLocked = false;
    _interceptPointGLocked = false;
    _gLockCourseDeg = 0.0;
    _gLockSpeedMps = 0.0;
    _headOnMode = true;
    _headOnToTailSwitchDone = false;
    _headOnOutsideSectorTickStreak = 0;
    _clearInterceptGeometry();

    _missionActive = true;
    _strikeGotoDiagTick = 0;
    emit missionActiveChanged();
    emit participantVehicleIdsChanged();
    emit friendlyStrikePathsChanged();
    emit interceptVisualizationEnabledChanged();

    _lockHeadOnModeFromLead();
    _updateInterceptGeometry();
    _tickTimer->start();

    {
        QStringList idStrs;
        for (int id : std::as_const(_participantIds)) {
            idStrs.append(QString::number(id));
        }
        qCInfo(strikeMissionControllerLog)
                << "[StrikeMission] start participant_vehicle_ids" << idStrs.join(QLatin1Char(','))
                << "udp_target_lat" << targetCoord.latitude() << "udp_target_lon" << targetCoord.longitude()
                << "udp_target_alt" << targetCoord.altitude();
    }

    int delayMs = 0;
    for (int id : std::as_const(_participantIds)) {
        QTimer::singleShot(delayMs, this, [this, id]() {
            if (!_missionActive) {
                return;
            }
            Vehicle *v = _vehicleForId(id);
            if (!v) {
                return;
            }
            if (!v->armed()) {
                v->setArmedShowError(true);
            }
        });
        delayMs += 400;
    }

    const int armPhaseMs = delayMs + 2800;
    QTimer::singleShot(armPhaseMs, this, [this]() {
        if (!_missionActive) {
            return;
        }
        const QGeoCoordinate strikeWp = _strikeWaypointCoordinate();
        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v) {
                continue;
            }
            double takeoffRel = qMax(v->minimumTakeoffAltitudeMeters(), 15.0);
            if (strikeWp.isValid() && std::isfinite(strikeWp.altitude())) {
                const QGeoCoordinate home = v->homePosition();
                if (home.isValid() && std::isfinite(home.altitude()) && !qIsNaN(home.altitude())) {
                    const double strikeRel = strikeWp.altitude() - home.altitude();
                    if (std::isfinite(strikeRel)) {
                        takeoffRel = qMax(takeoffRel, qMax(kGotoMinRelAltMeters, strikeRel));
                    }
                }
            }
            qCInfo(strikeMissionControllerLog)
                    << "[StrikeMission] takeoff vehicle" << v->id() << "rel_alt_m" << takeoffRel
                    << "strike_wp_amsl_m" << strikeWp.altitude();
            v->guidedModeTakeoff(takeoffRel);
        }
    });

    // Short fixed delay after takeoff command, then wait until relative altitude indicates climb (ArduPilot
    // often ignores DO_REPOSITION while still in takeoff / on ground).
    const int gotoPhaseMs = armPhaseMs + 2000;
    QTimer::singleShot(gotoPhaseMs, this, [this]() {
        if (!_missionActive) {
            return;
        }
        _tryStartGotoPhaseWithRetry(0);
    });
}

void StrikeMissionController::_tryStartGotoPhaseWithRetry(int attempt)
{
    if (!_missionActive) {
        return;
    }

    bool allReady = true;
    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v) {
            allReady = false;
            break;
        }
        const double relAlt = v->altitudeRelative()->rawValue().toDouble();
        if (qIsNaN(relAlt) || relAlt < kGotoMinRelAltMeters) {
            allReady = false;
            break;
        }
    }

    if (allReady || attempt >= kGotoPhaseMaxRetries) {
        if (!allReady && attempt >= kGotoPhaseMaxRetries) {
            qCWarning(strikeMissionControllerLog)
                    << "[StrikeMission] goto phase: timeout after"
                    << (kGotoPhaseMaxRetries * kGotoPhaseRetryIntervalMs) << "ms waiting for rel alt >="
                    << kGotoMinRelAltMeters << "m; sending GOTO anyway";
        }

        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v || !v->coordinate().isValid()) {
                continue;
            }
            const QGeoCoordinate dest = _strikeWaypointCoordinateForVehicle(v);
            if (!dest.isValid()) {
                continue;
            }
            qCInfo(strikeMissionControllerLog)
                    << "[StrikeMission] goto phase start vehicle" << v->id()
                    << "horizontal_dist_to_intercept_wp_m" << v->coordinate().distanceTo(dest);
        }

        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v) {
                continue;
            }
            const double mps = strikeGuidedGroundSpeedFromSettings();
            _forceStrikeNavSpeedParams(v, mps);
            _lastStrikeGuidedSpeedInfoMps.remove(id);
        }

        _lockApproachModes();
        _sendGotoAll(true);
        return;
    }

    QTimer::singleShot(kGotoPhaseRetryIntervalMs, this, [this, attempt]() {
        _tryStartGotoPhaseWithRetry(attempt + 1);
    });
}

void StrikeMissionController::_forceStrikeNavSpeedParams(Vehicle *vehicle, double targetMps)
{
    if (!vehicle || !vehicle->apmFirmware() || !vehicle->multiRotor() || vehicle->inFwdFlight()) {
        return;
    }
    if (!std::isfinite(targetMps) || targetMps < 0.5) {
        return;
    }

    ParameterManager *const pm = vehicle->parameterManager();
    const int comp = ParameterManager::defaultComponentId;
    const double wpNavCmS = targetMps * 100.0;

    static const QString kWpNavSpeed = QStringLiteral("WPNAV_SPEED");
    static const QString kWpSpd = QStringLiteral("WP_SPD");
    const bool hasWpNav = pm->parameterExists(comp, kWpNavSpeed);
    const bool hasWpSpd = pm->parameterExists(comp, kWpSpd);
    const double wpNavMps = hasWpNav ? _paramSpeedMps(pm, comp, kWpNavSpeed, 0.01) : NAN;
    const double wpSpdMps = hasWpSpd ? _paramSpeedMps(pm, comp, kWpSpd, 1.0) : NAN;
    const bool wpNavLow = hasWpNav && (!std::isfinite(wpNavMps) || wpNavMps < targetMps - 0.5);
    const bool wpSpdLow = hasWpSpd && (!std::isfinite(wpSpdMps) || wpSpdMps < targetMps - 0.5);

    auto forceAtLeast = [pm, comp](const QString &name, double raw, double minRaw) {
        if (!pm->parameterExists(comp, name)) {
            return;
        }
        Fact *const fact = pm->getParameter(comp, name);
        if (fact->rawValue().toDouble() < minRaw) {
            fact->setRawValue(raw);
        }
    };

    // ArduCopter 4.6+: always sync WP_SPD to strike target (UI may show 100 while FC still uses older value).
    if (hasWpSpd) {
        Fact *const wpSpdFact = pm->getParameter(comp, kWpSpd);
        if (qAbs(wpSpdFact->rawValue().toDouble() - targetMps) > 0.5) {
            wpSpdFact->setRawValue(targetMps);
        }
    }

    if (!wpNavLow && !wpSpdLow) {
        return;
    }

    if (wpNavLow) {
        forceAtLeast(kWpNavSpeed, wpNavCmS, wpNavCmS - 50.0);
        forceAtLeast(QStringLiteral("LOIT_SPEED"), wpNavCmS, wpNavCmS - 50.0);
        forceAtLeast(QStringLiteral("WPNAV_LOIT_SPEED"), wpNavCmS, wpNavCmS - 50.0);
    }
    if (wpSpdLow) {
        forceAtLeast(kWpSpd, targetMps, targetMps - 0.5);
    }

    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] vehicle" << vehicle->id() << "raised nav params toward" << targetMps << "m/s"
            << "was_WPNAV_mps" << wpNavMps << "was_WP_SPD_mps" << wpSpdMps;
}

void StrikeMissionController::_applyStrikeGuidedMaxGroundSpeed(Vehicle *vehicle)
{
    if (!vehicle) {
        qCWarning(strikeMissionControllerLog) << "[StrikeMission] set max guided ground speed: vehicle null";
        return;
    }
    const int vid = vehicle->id();
    if (!vehicle->guidedModeSupported()) {
        qCDebug(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << vid << "skip max ground speed: guided mode not supported";
        return;
    }
    if (strikeSkipGroundSpeedChangeForPlaneHover(vehicle)) {
        return;
    }
    const double paramMps = _strikeGuidedMaxGroundSpeedMps(vehicle);
    double commandMps = strikeGuidedGroundSpeedFromSettings();
    if (std::isfinite(paramMps) && paramMps > commandMps) {
        commandMps = paramMps;
    }
    if (!std::isfinite(commandMps) || commandMps < 0.5) {
        qCDebug(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << vid
                << "skip max ground speed: no valid speed cap (m/s)" << commandMps
                << "MAV_AUTOPILOT" << static_cast<int>(vehicle->firmwareType())
                << "MAV_TYPE" << static_cast<int>(vehicle->vehicleType())
                << "apmFirmware" << vehicle->apmFirmware() << "px4Firmware" << vehicle->px4Firmware();
        return;
    }

    constexpr double kSpeedSendEpsMps = 0.05;
    const auto prevIt = _lastStrikeGuidedSpeedInfoMps.constFind(vid);
    const bool speedChanged = (prevIt == _lastStrikeGuidedSpeedInfoMps.cend())
            || (qAbs(prevIt.value() - commandMps) > kSpeedSendEpsMps);
    if (!speedChanged) {
        return;
    }

    _forceStrikeNavSpeedParams(vehicle, commandMps);
    vehicle->guidedModeChangeGroundSpeedMetersSecond(commandMps);
    _lastStrikeGuidedSpeedInfoMps.insert(vid, commandMps);
    qCInfo(strikeMissionControllerLog)
            << "[StrikeMission] vehicle" << vid << "guided ground speed (m/s):" << commandMps
            << "param_read_mps" << paramMps;
}

void StrikeMissionController::_sendGotoAll(bool forceSend)
{
    if (!_approachModesLocked) {
        return;
    }

    const QGeoCoordinate rawEnemy = _videoManager->strikeTargetLatestCoordinate();
    if (!rawEnemy.isValid() || !std::isfinite(rawEnemy.altitude()) || qIsNaN(rawEnemy.altitude())) {
        qCWarning(strikeMissionControllerLog)
                << "[StrikeMission] _sendGotoAll: strike waypoint invalid (need UDP lat/lon + altitudeM AMSL)";
        return;
    }

    ++_strikeGotoDiagTick;
    if (_strikeGotoDiagTick % 10 == 0) {
        const StrikeIntercept::Kinematics kin = _videoManager->strikeTargetKinematics();
        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v || !v->coordinate().isValid()) {
                continue;
            }
            const QGeoCoordinate dest = _strikeWaypointCoordinateForVehicle(v);
            const QGeoCoordinate home = v->homePosition();
            const double dVehWp = dest.isValid() ? v->coordinate().distanceTo(dest) : -1.0;
            const double dVehHome = home.isValid() ? v->coordinate().distanceTo(home) : -1.0;
            const double dHomeUdp = (home.isValid() && rawEnemy.isValid()) ? home.distanceTo(rawEnemy) : -1.0;
            const double dHomeWp = home.isValid() ? home.distanceTo(dest) : -1.0;
            const double asp = v->airSpeed()->rawValue().toDouble();
            const double gspd = v->groundSpeed()->rawValue().toDouble();
            const double thr = v->throttlePct()->rawValue().toDouble();
            const double fcWpDist = v->distanceToNextWP()->rawValue().toDouble();
            const QString fmode = v->flightMode();
            qCInfo(strikeMissionControllerLog)
                    << "[StrikeMission] diag vehicle" << id
                    << "dist_vehicle_to_strike_wp_m" << dVehWp << "dist_vehicle_to_home_m" << dVehHome
                    << "dist_home_to_udp_target_m" << dHomeUdp
                    << "dist_home_to_strike_wp_m" << dHomeWp << "airspeed_mps" << asp
                    << "groundspeed_mps" << gspd << "throttle_pct" << thr << "flight_mode" << fmode
                    << "fc_nav_wp_dist_m"
                    << (std::isfinite(fcWpDist) ? fcWpDist : -1.0)
                    << "(NAV_CONTROLLER wp_dist; not always equal to dist_vehicle_to_strike_wp_m e.g. RTL)"
                    << "goto_fwd_loiter_rad_m" << strikeGotoForwardFlightLoiterRadForVehicle(v)
                    << "udp_deg" << rawEnemy.latitude() << rawEnemy.longitude()
                    << "strike_wp_deg" << dest.latitude() << dest.longitude()
                    << "target_speed_mps" << (kin.valid ? kin.speedMps : -1.0)
                    << "target_course_deg" << (kin.valid ? kin.courseDegFromNorth : -1.0);
        }
    }

    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v || !v->coordinate().isValid()) {
            continue;
        }
        const QGeoCoordinate dest = _strikeWaypointCoordinateForVehicle(v);
        if (!dest.isValid() || !std::isfinite(dest.altitude()) || qIsNaN(dest.altitude())) {
            continue;
        }
        const bool vehicleForceSend = forceSend || _forceGotoNextTickByVehicle.value(id, false);
        const bool approachPhase = _vehicleInApproachPhase(id);
        const bool headOnInterceptPhase = _headOnMode && _phaseForVehicle(id) == StrikePhase::Intercept;
        if (approachPhase) {
            if (_headOnMode) {
                const StrikePhase phase = _phaseForVehicle(id);
                if (phase == StrikePhase::ApproachToG) {
                    if (!_interceptPointGLocked) {
                        continue;
                    }
                    if (_approachGotoSentByVehicle.value(id, false) && !vehicleForceSend) {
                        continue;
                    }
                } else if (phase == StrikePhase::ApproachToA) {
                    if (!_interceptPointA.isValid()) {
                        continue;
                    }
                    if (!_strikeSendGuidedGotoThisTick(v, dest, vehicleForceSend)) {
                        continue;
                    }
                } else {
                    continue;
                }
            } else if (!_interceptPointD.isValid()) {
                continue;
            } else if (!_strikeSendGuidedGotoThisTick(v, dest, vehicleForceSend)) {
                continue;
            }
        }

        double fwdLoiterRad = strikeGotoForwardFlightLoiterRadForVehicle(v);
        if (approachPhase || headOnInterceptPhase) {
            fwdLoiterRad = 0.0;
        }
        if (!approachPhase && !headOnInterceptPhase && !_strikeSendGuidedGotoThisTick(v, dest, vehicleForceSend)) {
            continue;
        }
        if (headOnInterceptPhase && !_strikeSendGuidedGotoThisTick(v, dest, vehicleForceSend)) {
            continue;
        }
        _forceStrikeNavSpeedParams(v, strikeGuidedGroundSpeedFromSettings());
        _applyStrikeGuidedMaxGroundSpeed(v);
        v->guidedModeGotoLocationWithGroundSpeed(dest, fwdLoiterRad, true, strikeGuidedGroundSpeedFromSettings());
        _lastStrikeGotoDestByVehicleId.insert(id, dest);
        _lastStrikeGotoCommandMsByVehicleId.insert(id, QDateTime::currentMSecsSinceEpoch());
        _forceGotoNextTickByVehicle.remove(id);
        if (approachPhase && _headOnMode && _phaseForVehicle(id) == StrikePhase::ApproachToG) {
            _approachGotoSentByVehicle.insert(id, true);
        }
    }
}

void StrikeMissionController::_appendPathsFromVehiclePositions()
{
    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v || !v->coordinate().isValid()) {
            continue;
        }
        QList<QGeoCoordinate> &path = _pathsByVehicle[id];
        path.append(v->coordinate());
        while (path.size() > 600) {
            path.removeFirst();
        }
    }
}

void StrikeMissionController::_onTick()
{
    if (!_missionActive) {
        _tickTimer->stop();
        return;
    }

    _updateInterceptGeometry();
    _maybeSwitchHeadOnToTailChase();
    _checkApproachPhaseTransitions();

    if (_approachModesLocked) {
        _appendPathsFromVehiclePositions();
        const bool forceSend = !_forceGotoNextTickByVehicle.isEmpty();
        _sendGotoAll(forceSend);
        _rebuildPathsVariant();
    }
}
