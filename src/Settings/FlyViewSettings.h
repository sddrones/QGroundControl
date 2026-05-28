#pragma once

#include <QtQmlIntegration/QtQmlIntegration>

#include "SettingsGroup.h"

class FlyViewSettings : public SettingsGroup
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
public:
    FlyViewSettings(QObject* parent = nullptr);

    DEFINE_SETTING_NAME_GROUP()

    DEFINE_SETTINGFACT(guidedMinimumAltitude)
    DEFINE_SETTINGFACT(guidedMaximumAltitude)
    DEFINE_SETTINGFACT(showLogReplayStatusBar)
    DEFINE_SETTINGFACT(showAdditionalIndicatorsCompass)
    DEFINE_SETTINGFACT(lockNoseUpCompass)
    DEFINE_SETTINGFACT(maxGoToLocationDistance)
    DEFINE_SETTINGFACT(forwardFlightGoToLocationLoiterRad)
    DEFINE_SETTINGFACT(goToLocationRequiresConfirmInGuided)
    DEFINE_SETTINGFACT(keepMapCenteredOnVehicle)
    DEFINE_SETTINGFACT(showSimpleCameraControl)
    DEFINE_SETTINGFACT(showObstacleDistanceOverlay)
    DEFINE_SETTINGFACT(updateHomePosition)
    DEFINE_SETTINGFACT(instrumentQmlFile2)
    DEFINE_SETTINGFACT(requestControlAllowTakeover)
    DEFINE_SETTINGFACT(requestControlTimeout)
    DEFINE_SETTINGFACT(showJoystickIndicatorInToolbar)
    DEFINE_SETTINGFACT(enableAutomaticMissionPopups)
    DEFINE_SETTINGFACT(targetTrackingEnabled)
    DEFINE_SETTINGFACT(targetUdpListenPort)
    DEFINE_SETTINGFACT(strikeGuidedGroundSpeedMps)
    DEFINE_SETTINGFACT(strikeLockDistanceM)
    DEFINE_SETTINGFACT(strikeCutInDistanceM)
    DEFINE_SETTINGFACT(strikeTailPointCDistanceM)
    DEFINE_SETTINGFACT(strikeTailPointDDistanceM)
    DEFINE_SETTINGFACT(strikeViewAngleDeg)
    DEFINE_SETTINGFACT(strikeFriendlyLockViewAngleDeg)
    DEFINE_SETTINGFACT(strikeFriendlyLockBandSpacingM)
    DEFINE_SETTINGFACT(strikeVisualizationEnabled)
};
