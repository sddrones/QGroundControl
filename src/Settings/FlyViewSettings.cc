#include "FlyViewSettings.h"

#include <QtCore/QSettings>

namespace {

/// Copy values from the retired QSettings "Strike" group into "FlyView" once.
void migrateRetiredStrikeSettingsGroup()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("Strike"));
    const QVariant targetTrackingEnabled = settings.value(QStringLiteral("targetTrackingEnabled"));
    const QVariant targetUdpListenPort = settings.value(QStringLiteral("targetUdpListenPort"));
    settings.endGroup();

    if (!targetTrackingEnabled.isValid() && !targetUdpListenPort.isValid()) {
        return;
    }

    settings.beginGroup(QStringLiteral("FlyView"));
    if (!settings.contains(QStringLiteral("targetTrackingEnabled")) && targetTrackingEnabled.isValid()) {
        settings.setValue(QStringLiteral("targetTrackingEnabled"), targetTrackingEnabled);
    }
    if (!settings.contains(QStringLiteral("targetUdpListenPort")) && targetUdpListenPort.isValid()) {
        settings.setValue(QStringLiteral("targetUdpListenPort"), targetUdpListenPort);
    }
    settings.endGroup();

    settings.beginGroup(QStringLiteral("Strike"));
    settings.remove(QStringLiteral("targetTrackingEnabled"));
    settings.remove(QStringLiteral("targetUdpListenPort"));
    settings.endGroup();
}

} // namespace

DECLARE_SETTINGGROUP(FlyView, "FlyView")
{
    migrateRetiredStrikeSettingsGroup();
}

DECLARE_SETTINGSFACT(FlyViewSettings, guidedMinimumAltitude)
DECLARE_SETTINGSFACT(FlyViewSettings, guidedMaximumAltitude)
DECLARE_SETTINGSFACT(FlyViewSettings, showLogReplayStatusBar)
DECLARE_SETTINGSFACT(FlyViewSettings, showAdditionalIndicatorsCompass)
DECLARE_SETTINGSFACT(FlyViewSettings, lockNoseUpCompass)
DECLARE_SETTINGSFACT(FlyViewSettings, maxGoToLocationDistance)
DECLARE_SETTINGSFACT(FlyViewSettings, forwardFlightGoToLocationLoiterRad)
DECLARE_SETTINGSFACT(FlyViewSettings, goToLocationRequiresConfirmInGuided)
DECLARE_SETTINGSFACT(FlyViewSettings, keepMapCenteredOnVehicle)
DECLARE_SETTINGSFACT(FlyViewSettings, showSimpleCameraControl)
DECLARE_SETTINGSFACT(FlyViewSettings, showObstacleDistanceOverlay)
DECLARE_SETTINGSFACT(FlyViewSettings, updateHomePosition)
DECLARE_SETTINGSFACT(FlyViewSettings, instrumentQmlFile2)
DECLARE_SETTINGSFACT(FlyViewSettings, requestControlAllowTakeover)
DECLARE_SETTINGSFACT(FlyViewSettings, requestControlTimeout)
DECLARE_SETTINGSFACT(FlyViewSettings, showJoystickIndicatorInToolbar)
DECLARE_SETTINGSFACT(FlyViewSettings, enableAutomaticMissionPopups)
DECLARE_SETTINGSFACT(FlyViewSettings, targetTrackingEnabled)
DECLARE_SETTINGSFACT(FlyViewSettings, targetUdpListenPort)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeGuidedGroundSpeedMps)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeLockDistanceM)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeCutInDistanceM)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeTailPointCDistanceM)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeTailPointDDistanceM)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeViewAngleDeg)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeFriendlyLockViewAngleDeg)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeFriendlyLockBandSpacingM)
DECLARE_SETTINGSFACT(FlyViewSettings, strikeVisualizationEnabled)
#include "moc_FlyViewSettings.cpp"
