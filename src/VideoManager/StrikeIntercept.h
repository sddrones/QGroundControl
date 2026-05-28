#pragma once

#include <QtCore/QList>
#include <QtCore/QtMath>
#include <QtPositioning/QGeoCoordinate>

#include <cmath>

/// Horizontal intercept / lead-collision helpers for strike guided GOTO (header-only).
namespace StrikeIntercept {

/// Filled from consecutive radar fixes (position delta / delta time), not from UDP speed fields.
struct Kinematics {
    bool valid = false;
    double speedMps = 0.0;
    /// Course over ground, degrees clockwise from true north (Qt azimuth convention).
    double courseDegFromNorth = 0.0;
    double climbMps = 0.0;
};

namespace detail {

inline constexpr double kMinSpeedMps = 0.5;
inline constexpr double kMaxInterceptTimeSec = 600.0;

inline void geoOffsetEastNorth(const QGeoCoordinate &origin, const QGeoCoordinate &point, double *eastM, double *northM)
{
    const double distM = origin.distanceTo(point);
    const double azDeg = origin.azimuthTo(point);
    const double azRad = qDegreesToRadians(azDeg);
    *eastM = distM * qSin(azRad);
    *northM = distM * qCos(azRad);
}

inline QGeoCoordinate geoFromEastNorth(const QGeoCoordinate &origin, double eastM, double northM, double altAmsl)
{
    const double distM = std::hypot(eastM, northM);
    if (distM < 1e-3) {
        QGeoCoordinate c = origin;
        c.setAltitude(altAmsl);
        return c;
    }
    const double azDeg = qRadiansToDegrees(std::atan2(eastM, northM));
    return origin.atDistanceAndAzimuth(distM, azDeg, altAmsl - origin.altitude());
}

inline void velocityEnFromCourse(double speedMps, double courseDegFromNorth, double *eastMps, double *northMps)
{
    const double azRad = qDegreesToRadians(courseDegFromNorth);
    *eastMps = speedMps * qSin(azRad);
    *northMps = speedMps * qCos(azRad);
}

inline QGeoCoordinate leadPursuitWaypoint(const QGeoCoordinate &interceptorPos,
                                        const QGeoCoordinate &targetPos,
                                        double targetVelEastMps,
                                        double targetVelNorthMps,
                                        double targetClimbMps,
                                        double interceptorSpeedMps,
                                        double altBelowTargetM)
{
    double relE = 0.0;
    double relN = 0.0;
    geoOffsetEastNorth(interceptorPos, targetPos, &relE, &relN);
    const double rangeM = std::hypot(relE, relN);
    const double targetSpeed = std::hypot(targetVelEastMps, targetVelNorthMps);
    double leadT = rangeM / qMax(interceptorSpeedMps, kMinSpeedMps);
    if (targetSpeed >= kMinSpeedMps) {
        const double closing = interceptorSpeedMps - targetSpeed;
        if (closing > kMinSpeedMps) {
            leadT = rangeM / closing;
        } else {
            leadT = rangeM / qMax(targetSpeed, kMinSpeedMps);
        }
    }
    leadT = qBound(0.0, leadT, kMaxInterceptTimeSec);

    const double predE = relE + targetVelEastMps * leadT;
    const double predN = relN + targetVelNorthMps * leadT;
    const double altAmsl = targetPos.altitude() + targetClimbMps * leadT - altBelowTargetM;
    return geoFromEastNorth(interceptorPos, predE, predN, altAmsl);
}

} // namespace detail

/// Solve intercept time (s) in local East-North (m). Returns false if no positive solution.
inline bool solveInterceptTimeSeconds(double relEastM,
                                    double relNorthM,
                                    double targetVelEastMps,
                                    double targetVelNorthMps,
                                    double interceptorSpeedMps,
                                    double *outTimeSec)
{
    using namespace detail;

    if (!outTimeSec || interceptorSpeedMps < kMinSpeedMps) {
        return false;
    }

    const double vt2 = targetVelEastMps * targetVelEastMps + targetVelNorthMps * targetVelNorthMps;
    const double vi = interceptorSpeedMps;
    const double a = vt2 - vi * vi;
    const double b = 2.0 * (targetVelEastMps * relEastM + targetVelNorthMps * relNorthM);
    const double c = relEastM * relEastM + relNorthM * relNorthM;

    auto pickSmallestPositive = [&](double t1, double t2) -> bool {
        double best = -1.0;
        if (t1 > 0.0 && t1 <= kMaxInterceptTimeSec) {
            best = t1;
        }
        if (t2 > 0.0 && t2 <= kMaxInterceptTimeSec) {
            if (best < 0.0 || t2 < best) {
                best = t2;
            }
        }
        if (best < 0.0) {
            return false;
        }
        *outTimeSec = best;
        return true;
    };

    if (std::abs(a) < 1e-6) {
        if (std::abs(b) < 1e-6) {
            return false;
        }
        const double t = -c / b;
        return pickSmallestPositive(t, -1.0);
    }

    const double disc = b * b - 4.0 * a * c;
    if (disc < 0.0) {
        return false;
    }
    const double sqrtDisc = std::sqrt(disc);
    const double tA = (-b - sqrtDisc) / (2.0 * a);
    const double tB = (-b + sqrtDisc) / (2.0 * a);
    return pickSmallestPositive(tA, tB);
}

/// Intercept / lead waypoint for one interceptor vs. a moving target.
inline QGeoCoordinate guidedWaypointForIntercept(const QGeoCoordinate &interceptorPos,
                                                 const QGeoCoordinate &targetPos,
                                                 const Kinematics &targetKin,
                                                 double interceptorSpeedMps,
                                                 double altBelowTargetM)
{
    using namespace detail;

    if (!interceptorPos.isValid() || !targetPos.isValid()) {
        return {};
    }
    if (!std::isfinite(targetPos.altitude()) || qIsNaN(targetPos.altitude())) {
        return {};
    }

    if (!targetKin.valid || targetKin.speedMps < kMinSpeedMps || interceptorSpeedMps < kMinSpeedMps) {
        QGeoCoordinate c = targetPos;
        c.setAltitude(targetPos.altitude() - altBelowTargetM);
        return c;
    }

    double vtE = 0.0;
    double vtN = 0.0;
    velocityEnFromCourse(targetKin.speedMps, targetKin.courseDegFromNorth, &vtE, &vtN);

    double relE = 0.0;
    double relN = 0.0;
    geoOffsetEastNorth(interceptorPos, targetPos, &relE, &relN);

    double interceptT = -1.0;
    if (solveInterceptTimeSeconds(relE, relN, vtE, vtN, interceptorSpeedMps, &interceptT)) {
        const double predAlt = targetPos.altitude() + targetKin.climbMps * interceptT - altBelowTargetM;
        return geoFromEastNorth(interceptorPos, relE + vtE * interceptT, relN + vtN * interceptT, predAlt);
    }

    return leadPursuitWaypoint(interceptorPos, targetPos, vtE, vtN, targetKin.climbMps, interceptorSpeedMps, altBelowTargetM);
}

inline double normalizedAngleDeg(double deg)
{
    double d = std::fmod(deg, 360.0);
    if (d < 0.0) {
        d += 360.0;
    }
    return d;
}

inline double smallestAngleDiffDeg(double aDeg, double bDeg)
{
    double d = std::abs(normalizedAngleDeg(aDeg) - normalizedAngleDeg(bDeg));
    if (d > 180.0) {
        d = 360.0 - d;
    }
    return d;
}

inline double resolveTargetCourseDeg(const Kinematics &targetKin, double fallbackCourseDeg)
{
    if (targetKin.valid) {
        return targetKin.courseDegFromNorth;
    }
    return fallbackCourseDeg;
}

/// True when friendly lies in the head-on strike sector in front of the enemy.
inline bool isWithinStrikeSector(const QGeoCoordinate &enemyPos,
                                 const QGeoCoordinate &friendlyPos,
                                 double courseDegFromNorth,
                                 double fullAngleDeg)
{
    if (!enemyPos.isValid() || !friendlyPos.isValid() || fullAngleDeg <= 0.0) {
        return false;
    }
    const double bearingToFriendly = enemyPos.azimuthTo(friendlyPos);
    return smallestAngleDiffDeg(bearingToFriendly, courseDegFromNorth) <= (fullAngleDeg * 0.5);
}

inline QGeoCoordinate pointOnInterceptAxis(const QGeoCoordinate &enemyPos,
                                           double axisAzimuthDeg,
                                           double distanceM,
                                           double altAmsl)
{
    if (!enemyPos.isValid() || distanceM < 0.0) {
        return {};
    }
    QGeoCoordinate c = enemyPos.atDistanceAndAzimuth(distanceM, axisAzimuthDeg);
    c.setAltitude(altAmsl);
    return c;
}

inline double interceptAxisAzimuthDeg(double courseDegFromNorth, bool headOn)
{
    return headOn ? courseDegFromNorth : normalizedAngleDeg(courseDegFromNorth + 180.0);
}

inline double signedAxisDistanceFromEnemyM(const QGeoCoordinate &enemyPos,
                                           const QGeoCoordinate &point,
                                           double axisAzimuthDeg)
{
    if (!enemyPos.isValid() || !point.isValid()) {
        return 0.0;
    }
    const double distM = enemyPos.distanceTo(point);
    if (distM < 1e-3) {
        return 0.0;
    }
    const double bearingDeg = enemyPos.azimuthTo(point);
    const double diffDeg = smallestAngleDiffDeg(bearingDeg, axisAzimuthDeg);
    return distM * qCos(qDegreesToRadians(diffDeg));
}

inline double targetVelocityAlongAxisMps(double courseDegFromNorth, double speedMps, double axisAzimuthDeg)
{
    if (speedMps < detail::kMinSpeedMps) {
        return 0.0;
    }
    const double diffDeg = smallestAngleDiffDeg(courseDegFromNorth, axisAzimuthDeg);
    return speedMps * qCos(qDegreesToRadians(diffDeg));
}

/// Fixed point to fly to now so the interceptor reaches point B (moving with targetKin) at the same time.
inline QGeoCoordinate predictGToMeetPointB(const QGeoCoordinate &interceptorPos,
                                           const QGeoCoordinate &pointBNow,
                                           const Kinematics &targetKin,
                                           double interceptorSpeedMps,
                                           double altAmsl)
{
    using namespace detail;

    if (!interceptorPos.isValid() || !pointBNow.isValid()) {
        return {};
    }
    if (!std::isfinite(altAmsl) || qIsNaN(altAmsl)) {
        return {};
    }

    double vtE = 0.0;
    double vtN = 0.0;
    if (targetKin.valid) {
        velocityEnFromCourse(targetKin.speedMps, targetKin.courseDegFromNorth, &vtE, &vtN);
    }

    double relE = 0.0;
    double relN = 0.0;
    geoOffsetEastNorth(interceptorPos, pointBNow, &relE, &relN);
    const double rangeToBM = std::hypot(relE, relN);

    double interceptT = -1.0;
    if (targetKin.valid && interceptorSpeedMps >= kMinSpeedMps) {
        (void) solveInterceptTimeSeconds(relE, relN, vtE, vtN, interceptorSpeedMps, &interceptT);
    }
    if (interceptT <= 0.0) {
        interceptT = qBound(0.0, rangeToBM / qMax(interceptorSpeedMps, kMinSpeedMps), kMaxInterceptTimeSec);
    }

    return geoFromEastNorth(pointBNow, vtE * interceptT, vtN * interceptT, altAmsl);
}

/// G where the interceptor meets moving point B. If 2D G falls inside B–A, use B(t) or axis lead beyond B.
inline QGeoCoordinate predictGToMeetPointBOnAxis(const QGeoCoordinate &interceptorPos,
                                                 const QGeoCoordinate &pointBNow,
                                                 const QGeoCoordinate &enemyPos,
                                                 double axisAzimuthDeg,
                                                 double distAM,
                                                 double distBM,
                                                 const Kinematics &targetKin,
                                                 double interceptorSpeedMps,
                                                 double altAmsl,
                                                 bool headOnMode)
{
    using namespace detail;

    Q_UNUSED(distAM);

    QGeoCoordinate g = predictGToMeetPointB(
            interceptorPos, pointBNow, targetKin, interceptorSpeedMps, altAmsl);
    if (!g.isValid()) {
        return {};
    }

    double dG = signedAxisDistanceFromEnemyM(enemyPos, g, axisAzimuthDeg);
    if (dG > distBM + 5.0) {
        return g;
    }

    if (!targetKin.valid) {
        return g;
    }

    double vtE = 0.0;
    double vtN = 0.0;
    velocityEnFromCourse(targetKin.speedMps, targetKin.courseDegFromNorth, &vtE, &vtN);

    double relE = 0.0;
    double relN = 0.0;
    geoOffsetEastNorth(interceptorPos, pointBNow, &relE, &relN);
    const double rangeToBM = std::hypot(relE, relN);

    double interceptT = -1.0;
    (void)solveInterceptTimeSeconds(relE, relN, vtE, vtN, interceptorSpeedMps, &interceptT);
    if (interceptT <= 0.0) {
        interceptT = qBound(0.0, rangeToBM / qMax(interceptorSpeedMps, kMinSpeedMps), kMaxInterceptTimeSec);
    } else {
        interceptT = qMin(interceptT, kMaxInterceptTimeSec);
    }

    const QGeoCoordinate enemyAtT = geoFromEastNorth(enemyPos, vtE * interceptT, vtN * interceptT, altAmsl);
    QGeoCoordinate gMeet = pointOnInterceptAxis(enemyAtT, axisAzimuthDeg, distBM, altAmsl);
    dG = signedAxisDistanceFromEnemyM(enemyPos, gMeet, axisAzimuthDeg);
    if (dG > distBM + 5.0) {
        return gMeet;
    }

    const double leadM = (rangeToBM / qMax(interceptorSpeedMps, kMinSpeedMps)) * targetKin.speedMps;
    return pointOnInterceptAxis(enemyPos, axisAzimuthDeg, distBM + leadM, altAmsl);
}

inline QGeoCoordinate guidedWaypointToMovingPoint(const QGeoCoordinate &interceptorPos,
                                                  const QGeoCoordinate &movingPointNow,
                                                  const Kinematics &targetKin,
                                                  double interceptorSpeedMps,
                                                  double altAmsl)
{
    return predictGToMeetPointB(interceptorPos, movingPointNow, targetKin, interceptorSpeedMps, altAmsl);
}

/// Head-on intercept: guide behind the enemy (tail axis) so fixed-wing does not orbit a point ahead.
inline QGeoCoordinate headOnInterceptGuideBehindEnemy(const QGeoCoordinate &enemyPos,
                                                      double courseDegFromNorth,
                                                      double distanceBehindM,
                                                      double altAmsl)
{
    if (!enemyPos.isValid() || distanceBehindM < 0.0) {
        return {};
    }
    const double tailAxisAz = interceptAxisAzimuthDeg(courseDegFromNorth, false);
    return pointOnInterceptAxis(enemyPos, tailAxisAz, distanceBehindM, altAmsl);
}

inline QList<QGeoCoordinate> buildMapCirclePath(const QGeoCoordinate &center,
                                                double radiusM,
                                                int samples = 64)
{
    QList<QGeoCoordinate> path;
    if (!center.isValid() || radiusM <= 1.0) {
        return path;
    }
    const int n = qMax(12, samples);
    path.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        const double az = (360.0 * static_cast<double>(i)) / static_cast<double>(n);
        path.append(center.atDistanceAndAzimuth(radiusM, az));
    }
    return path;
}

/// Dashed circle as polylines: one segment per visible dash (even indices).
inline QList<QList<QGeoCoordinate>> buildDashedMapCircleSegments(const QGeoCoordinate &center,
                                                                 double radiusM,
                                                                 int dashCount = 16,
                                                                 int samplesPerDash = 8)
{
    QList<QList<QGeoCoordinate>> segments;
    if (!center.isValid() || radiusM <= 1.0 || dashCount < 2) {
        return segments;
    }
    const int n = qMax(4, dashCount);
    const int samples = qMax(2, samplesPerDash);
    const double span = 360.0 / static_cast<double>(n);
    segments.reserve(n / 2);
    for (int i = 0; i < n; i += 2) {
        QList<QGeoCoordinate> seg;
        const double startAz = span * static_cast<double>(i);
        const double endAz = startAz + span * 0.55;
        seg.reserve(samples + 1);
        for (int j = 0; j <= samples; ++j) {
            const double az = startAz + (endAz - startAz) * (static_cast<double>(j) / static_cast<double>(samples));
            seg.append(center.atDistanceAndAzimuth(radiusM, az));
        }
        segments.append(seg);
    }
    return segments;
}

inline QGeoCoordinate staggerFromSharedG(const QGeoCoordinate &sharedG,
                                       double courseDegFromNorth,
                                       int vehicleIndex,
                                       double staggerMeters = 5.0)
{
    if (!sharedG.isValid() || vehicleIndex <= 0 || staggerMeters <= 0.0) {
        return sharedG;
    }
    return sharedG.atDistanceAndAzimuth(vehicleIndex * staggerMeters, courseDegFromNorth + 90.0);
}

inline QList<QGeoCoordinate> buildStrikeSectorPath(const QGeoCoordinate &enemyPos,
                                                   double centerAzimuthDeg,
                                                   double sectorRadiusM,
                                                   double fullAngleDeg,
                                                   int arcSamples = 20)
{
    QList<QGeoCoordinate> path;
    if (!enemyPos.isValid() || sectorRadiusM <= 1.0 || fullAngleDeg <= 0.0) {
        return path;
    }

    const int samples = qMax(4, arcSamples);
    const double halfAngle = fullAngleDeg * 0.5;
    const double leftAz = centerAzimuthDeg - halfAngle;
    const double span = fullAngleDeg;

    path.reserve(samples + 2);
    path.append(enemyPos);
    for (int i = 0; i <= samples; ++i) {
        const double az = leftAz + (span * static_cast<double>(i) / static_cast<double>(samples));
        path.append(enemyPos.atDistanceAndAzimuth(sectorRadiusM, az));
    }
    path.append(enemyPos);
    return path;
}

/// Sector ring from innerRadiusM to outerRadiusM (inner 0 = filled wedge to apex).
inline QList<QGeoCoordinate> buildStrikeSectorBandPath(const QGeoCoordinate &apex,
                                                       double centerAzimuthDeg,
                                                       double innerRadiusM,
                                                       double outerRadiusM,
                                                       double fullAngleDeg,
                                                       int arcSamples = 16)
{
    if (!apex.isValid() || outerRadiusM <= 1.0 || fullAngleDeg <= 0.0) {
        return {};
    }
    if (innerRadiusM < 1.0) {
        return buildStrikeSectorPath(apex, centerAzimuthDeg, outerRadiusM, fullAngleDeg, arcSamples);
    }

    QList<QGeoCoordinate> path;
    const int samples = qMax(4, arcSamples);
    const double halfAngle = fullAngleDeg * 0.5;
    const double leftAz = centerAzimuthDeg - halfAngle;
    const double span = fullAngleDeg;

    path.reserve(2 * samples + 2);
    for (int i = 0; i <= samples; ++i) {
        const double az = leftAz + (span * static_cast<double>(i) / static_cast<double>(samples));
        path.append(apex.atDistanceAndAzimuth(outerRadiusM, az));
    }
    for (int i = samples; i >= 0; --i) {
        const double az = leftAz + (span * static_cast<double>(i) / static_cast<double>(samples));
        path.append(apex.atDistanceAndAzimuth(innerRadiusM, az));
    }
    return path;
}

/// Dashed segments along sector centerline from apex to lengthM.
inline QList<QList<QGeoCoordinate>> buildRadialDashedLineSegments(const QGeoCoordinate &origin,
                                                                  double azimuthDeg,
                                                                  double lengthM,
                                                                  double dashLengthM = 100.0,
                                                                  double gapLengthM = 60.0)
{
    QList<QList<QGeoCoordinate>> segments;
    if (!origin.isValid() || lengthM <= 1.0 || dashLengthM <= 1.0) {
        return segments;
    }
    const double gap = qMax(5.0, gapLengthM);
    double along = 0.0;
    bool draw = true;
    while (along < lengthM) {
        const double chunk = draw ? dashLengthM : gap;
        const double next = qMin(along + chunk, lengthM);
        if (draw && next > along + 0.5) {
            QList<QGeoCoordinate> seg;
            seg.append(origin.atDistanceAndAzimuth(along, azimuthDeg));
            seg.append(origin.atDistanceAndAzimuth(next, azimuthDeg));
            segments.append(seg);
        }
        along = next;
        draw = !draw;
    }
    return segments;
}

} // namespace StrikeIntercept
