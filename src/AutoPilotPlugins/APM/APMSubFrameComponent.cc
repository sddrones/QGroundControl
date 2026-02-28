#include "APMSubFrameComponent.h"

APMSubFrameComponent::APMSubFrameComponent(Vehicle *vehicle, AutoPilotPlugin *autopilot, QObject *parent)
    : VehicleComponent(vehicle, autopilot, AutoPilotPlugin::UnknownVehicleComponent, parent)
{

}
#include "moc_APMSubFrameComponent.cpp"
