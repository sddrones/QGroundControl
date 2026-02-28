#include "ScriptingComponent.h"

ScriptingComponent::ScriptingComponent(Vehicle *vehicle, AutoPilotPlugin *autopilot, QObject *parent)
    : VehicleComponent(vehicle, autopilot, AutoPilotPlugin::UnknownVehicleComponent, parent)
    , _name(tr("Scripting"))
{

}
#include "moc_ScriptingComponent.cpp"
