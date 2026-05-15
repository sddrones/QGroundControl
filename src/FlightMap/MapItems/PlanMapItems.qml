import QtQuick
import QtLocation
import QtPositioning

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FlightMap

// Adds visual items associated with the Flight Plan to the map.
// Used by Fly View (interactive guided actions) and Plan View overlays (readOnlyOverlay).
Item {
    id: _root

    property var    map                     ///< Map control to show items on
    property bool   largeMapView            ///< true: map takes up entire view, false: map is in small window
    property var    planMasterController    ///< Reference to PlanMasterController for vehicle
    property var    vehicle                 ///< Vehicle associated with these items
    /// When true: mission is display-only (45% opacity, no drag/click editing) for other vehicles in Plan view.
    property bool   readOnlyOverlay:        false
    property real   overlayVisualOpacity:   readOnlyOverlay ? 0.45 : 1.0

    property var    _map:                       map
    property var    _vehicle:                   vehicle
    property var    _missionController:         planMasterController.missionController
    property var    _geoFenceController:        planMasterController.geoFenceController
    property var    _rallyPointController:      planMasterController.rallyPointController
    property var    _guidedController:          globals.guidedControllerFlyView
    property var    _missionLineViewComponent

    property string fmode: vehicle.flightMode

    // Add the mission item visuals to the map
    Repeater {
        model: largeMapView ? _missionController.visualItems : 0

        delegate: MissionItemMapVisual {
            map:            _map
            vehicle:        _vehicle
            opacity:        _root.overlayVisualOpacity
            interactive:    !_root.readOnlyOverlay
            onClicked: function(sequenceNumber) {
                if (!_root.readOnlyOverlay) {
                    _guidedController.confirmAction(_guidedController.actionSetWaypoint, Math.max(sequenceNumber, 1))
                }
            }
        }
    }

    Component.onCompleted: {
        _missionLineViewComponent = missionLineViewComponent.createObject(map)
        if (_missionLineViewComponent.status === Component.Error)
            console.log(_missionLineViewComponent.errorString())
        map.addMapItemGroup(_missionLineViewComponent)
    }

    Component.onDestruction: {
        if (_missionLineViewComponent) {
            // Must remove MapItemGroup before destruction, otherwise we crash on quit
            map.removeMapItemGroup(_missionLineViewComponent)
            _missionLineViewComponent.destroy()
        }
    }

    Component {
        id: missionLineViewComponent

        MapItemGroup {
            MissionLineView {
                opacity:    _root.overlayVisualOpacity
                model:      _missionController.simpleFlightPathSegments
            }

            MapItemView {
                model: _missionController.directionArrows

                delegate: MapLineArrow {
                    fromCoord:      object ? object.coordinate1 : undefined
                    toCoord:        object ? object.coordinate2 : undefined
                    arrowPosition:  3
                    z:              QGroundControl.zOrderWaypointLines + 1
                    opacity:        _root.overlayVisualOpacity
                }
            }
        }
    }
}
