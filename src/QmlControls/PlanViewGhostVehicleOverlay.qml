import QtQuick

import QGroundControl
import QGroundControl.FlightMap

/// Read-only mission overlay for one vehicle on the Plan map (non-active aircraft).
Item {
    id: root

    property var overlayMap
    property var overlayVehicle

    width: 0
    height: 0

    PlanMasterController {
        id: ghostPlanMaster
    }

    PlanMapItems {
        map: root.overlayMap
        largeMapView: true
        readOnlyOverlay: true
        overlayVisualOpacity: 0.45
        vehicle: root.overlayVehicle
        planMasterController: ghostPlanMaster
    }

    // After children exist and map/vehicle are bound, load mission from vehicle (same idea as FlyViewMap).
    Component.onCompleted: {
        if (root.overlayVehicle) {
            ghostPlanMaster.startStaticActiveVehicle(root.overlayVehicle)
        }
    }
}
