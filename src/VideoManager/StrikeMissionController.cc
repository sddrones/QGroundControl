#include "StrikeMissionController.h"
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
constexpr qint64 kStrikeGotoMinIntervalMs = 1000;
constexpr double kStrikeUdpDestMoveResendM = 20.0;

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

    double v = vehicle->maximumHorizontalSpeedMultirotor();
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }

    ParameterManager *const pm = vehicle->parameterManager();
    const int comp = ParameterManager::defaultComponentId;

    v = _paramSpeedMps(pm, comp, QStringLiteral("WPNAV_SPEED"), 0.01);
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }
    v = _paramSpeedMps(pm, comp, QStringLiteral("WPNAV_LOIT_SPEED"), 0.01);
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }
    v = _paramSpeedMps(pm, comp, QStringLiteral("WP_SPEED"), 1.0);
    if (std::isfinite(v) && v >= 0.5) {
        return v;
    }
    v = _paramHorizontalSpeedHeuristicMps(pm, comp, QStringLiteral("Q_WP_SPEED"));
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
    QGeoCoordinate c = _videoManager->strikeTargetLatestCoordinate();
    if (!c.isValid()) {
        return {};
    }
    const double alt = c.altitude();
    // Only offset AMSL when UDP sent a finite altitude; default 0 was misread as "sea level" → -100 m.
    if (std::isfinite(alt)) {
        c.setAltitude(alt - kAltitudeBelowTargetMeters);
    }
    return c;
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

    _participantIds = ids;
    _rebuildParticipantVariant();
    _pathsByVehicle.clear();
    for (int id : std::as_const(_participantIds)) {
        _pathsByVehicle.insert(id, {});
    }
    _lastStrikeGotoDestByVehicleId.clear();
    _lastStrikeGotoCommandMsByVehicleId.clear();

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
        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v) {
                continue;
            }
            const double relAlt = qMax(v->minimumTakeoffAltitudeMeters(), 15.0);
            v->guidedModeTakeoff(relAlt);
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

        const QGeoCoordinate dest = _strikeWaypointCoordinate();
        if (dest.isValid()) {
            for (int id : std::as_const(_participantIds)) {
                Vehicle *v = _vehicleForId(id);
                if (!v || !v->coordinate().isValid()) {
                    continue;
                }
                qCInfo(strikeMissionControllerLog)
                        << "[StrikeMission] goto phase start vehicle" << v->id()
                        << "horizontal_dist_to_strike_wp_m" << v->coordinate().distanceTo(dest);
            }
        }

        _sendGotoAll();
        _tickTimer->start();
        return;
    }

    QTimer::singleShot(kGotoPhaseRetryIntervalMs, this, [this, attempt]() {
        _tryStartGotoPhaseWithRetry(attempt + 1);
    });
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
    const double maxMps = _strikeGuidedMaxGroundSpeedMps(vehicle);
    if (!std::isfinite(maxMps) || maxMps < 0.5) {
        qCDebug(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << vid
                << "skip max ground speed: no valid speed cap (m/s)" << maxMps
                << "MAV_AUTOPILOT" << static_cast<int>(vehicle->firmwareType())
                << "MAV_TYPE" << static_cast<int>(vehicle->vehicleType())
                << "apmFirmware" << vehicle->apmFirmware() << "px4Firmware" << vehicle->px4Firmware();
        return;
    }
    vehicle->guidedModeChangeGroundSpeedMetersSecond(maxMps);

    constexpr double kSpeedLogEpsMps = 0.05;
    const auto prevIt = _lastStrikeGuidedSpeedInfoMps.constFind(vid);
    const bool speedChangedForLog = (prevIt == _lastStrikeGuidedSpeedInfoMps.cend())
            || (qAbs(prevIt.value() - maxMps) > kSpeedLogEpsMps);
    if (speedChangedForLog) {
        _lastStrikeGuidedSpeedInfoMps.insert(vid, maxMps);
        qCInfo(strikeMissionControllerLog)
                << "[StrikeMission] vehicle" << vid << "guided ground speed set to max (m/s):" << maxMps;
    }
}

void StrikeMissionController::_sendGotoAll()
{
    const QGeoCoordinate dest = _strikeWaypointCoordinate();
    if (!dest.isValid()) {
        qCWarning(strikeMissionControllerLog) << "[StrikeMission] _sendGotoAll: strike waypoint invalid (UDP target missing?)";
        return;
    }

    ++_strikeGotoDiagTick;
    if (_strikeGotoDiagTick % 10 == 0) {
        const QGeoCoordinate rawEnemy = _videoManager->strikeTargetLatestCoordinate();
        for (int id : std::as_const(_participantIds)) {
            Vehicle *v = _vehicleForId(id);
            if (!v || !v->coordinate().isValid()) {
                continue;
            }
            const QGeoCoordinate home = v->homePosition();
            const double dVehWp = v->coordinate().distanceTo(dest);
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
                    << "strike_wp_deg" << dest.latitude() << dest.longitude();
        }
    }

    for (int id : std::as_const(_participantIds)) {
        Vehicle *v = _vehicleForId(id);
        if (!v || !v->coordinate().isValid()) {
            continue;
        }
        _applyStrikeGuidedMaxGroundSpeed(v);

        const double fwdLoiterRad = strikeGotoForwardFlightLoiterRadForVehicle(v);
        if (!_strikeSendGuidedGotoThisTick(v, dest)) {
            continue;
        }
        v->guidedModeGotoLocation(dest, fwdLoiterRad, true);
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
