import QtQuick

import QGroundControl

/// Shared multi-vehicle selection helpers for Fly View panels.
QtObject {
    id: root

    readonly property var selectedVehicles: QGroundControl.multiVehicleManager.selectedVehicles
    readonly property var vehicles:         QGroundControl.multiVehicleManager.vehicles

    function isSelected(vehicleId) {
        if (!selectedVehicles) {
            return false
        }
        for (var i = 0; i < selectedVehicles.count; i++) {
            if (selectedVehicles.get(i).id === vehicleId) {
                return true
            }
        }
        return false
    }

    function selectVehicle(vehicleId) {
        QGroundControl.multiVehicleManager.selectVehicle(vehicleId)
    }

    function deselectVehicle(vehicleId) {
        QGroundControl.multiVehicleManager.deselectVehicle(vehicleId)
    }

    function toggleSelect(vehicleId) {
        if (!isSelected(vehicleId)) {
            selectVehicle(vehicleId)
        } else {
            deselectVehicle(vehicleId)
        }
    }

    function selectAll() {
        for (var i = 0; i < vehicles.count; i++) {
            var vehicle = vehicles.get(i)
            if (!isSelected(vehicle.id)) {
                selectVehicle(vehicle.id)
            }
        }
    }

    function deselectAll() {
        QGroundControl.multiVehicleManager.deselectAllVehicles()
    }

    function flightModesContains(vehicle, modeName) {
        if (!vehicle || !modeName) {
            return false
        }
        var modes = vehicle.flightModes
        for (var i = 0; i < modes.length; i++) {
            if (modes[i] === modeName) {
                return true
            }
        }
        return false
    }

    function resolveFlightModeName(vehicle, modeKind) {
        if (!vehicle) {
            return ""
        }
        if (modeKind === "auto") {
            return vehicle.missionFlightMode
        }
        if (modeKind === "guided") {
            return vehicle.gotoFlightMode
        }
        return ""
    }

    function vehicleRtlAvailable(vehicle) {
        if (!vehicle) {
            return false
        }
        var rtlMode = vehicle.rtlFlightMode
        var smartRtlMode = vehicle.smartRTLFlightMode
        return vehicle.armed
                && vehicle.guidedModeSupported
                && vehicle.flying
                && vehicle.flightMode !== rtlMode
                && vehicle.flightMode !== smartRtlMode
    }

    function vehicleFlightModeAvailable(vehicle, modeKind) {
        if (!vehicle || !vehicle.flightModeSetAvailable) {
            return false
        }
        var modeName = resolveFlightModeName(vehicle, modeKind)
        return flightModesContains(vehicle, modeName)
    }
}
