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

bool StrikeMissionController::_strikeSendGuidedGotoThisTick(Vehicle *vehicle, const QGeoCoordinate &dest)
{
    if (!vehicle) {
        return false;
    }
    const int id = vehicle->id();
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

    const double interceptorSpeedMps = strikeGuidedGroundSpeedFromSettings();
    if (!vehicle || !vehicle->coordinate().isValid() || interceptorSpeedMps < 0.5) {
        QGeoCoordinate c = target;
        c.setAltitude(alt - kAltitudeBelowTargetMeters);
        return c;
    }

    const QGeoCoordinate wp = StrikeIntercept::guidedWaypointForIntercept(
            vehicle->coordinate(),
            target,
            _videoManager->strikeTargetKinematics(),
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

    _missionActive = false;
    _participantIds.clear();
    _participantIdsVariant.clear();
    _pathsByVehicle.clear();
    _friendlyStrikePaths.clear();

    emit missionActiveChanged();
    emit participantVehicleIdsChanged();
    emit friendlyStrikePathsChanged();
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

    _missionActive = true;
    _strikeGotoDiagTick = 0;
    emit missionActiveChanged();
    emit participantVehicleIdsChanged();
    emit friendlyStrikePathsChanged();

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

        _sendGotoAll();
        _tickTimer->start();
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

void StrikeMissionController::_sendGotoAll()
{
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
        const double fwdLoiterRad = strikeGotoForwardFlightLoiterRadForVehicle(v);
        if (!_strikeSendGuidedGotoThisTick(v, dest)) {
            continue;
        }
        _forceStrikeNavSpeedParams(v, strikeGuidedGroundSpeedFromSettings());
        _applyStrikeGuidedMaxGroundSpeed(v);
        v->guidedModeGotoLocationWithGroundSpeed(dest, fwdLoiterRad, true, strikeGuidedGroundSpeedFromSettings());
        _lastStrikeGotoDestByVehicleId.insert(id, dest);
        _lastStrikeGotoCommandMsByVehicleId.insert(id, QDateTime::currentMSecsSinceEpoch());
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

    _appendPathsFromVehiclePositions();
    _sendGotoAll();
    _rebuildPathsVariant();
}
