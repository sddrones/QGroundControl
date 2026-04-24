#include "StrikeSettings.h"

DECLARE_SETTINGGROUP(Strike, "Strike")
{
}

DECLARE_SETTINGSFACT(StrikeSettings, targetTrackingEnabled)
DECLARE_SETTINGSFACT(StrikeSettings, targetUdpListenPort)
#include "moc_StrikeSettings.cpp"
