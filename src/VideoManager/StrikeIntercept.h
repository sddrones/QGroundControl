#pragma once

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

} // namespace StrikeIntercept
