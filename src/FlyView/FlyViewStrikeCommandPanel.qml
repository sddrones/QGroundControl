import QtQuick
import QtQuick.Layouts
import QGroundControl
import QGroundControl.Controls

/// Strike mission panel shown below combat radar when strike tracking is enabled.
Rectangle {
    id: root
    implicitWidth: ScreenTools.defaultFontPixelHeight * 12
    implicitHeight: col.implicitHeight + ScreenTools.defaultFontPixelHeight * 0.75
    radius: ScreenTools.defaultFontPixelHeight / 2
    color: Qt.rgba(0.08, 0.10, 0.12, 0.78)
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.18)

    property var _videoManager: QGroundControl.videoManager
    property var _selectedVehicles: QGroundControl.multiVehicleManager.selectedVehicles
    property var _vehicles: QGroundControl.multiVehicleManager.vehicles
    property var _strikeMission: _videoManager.strikeMission

    visible: _videoManager.strikeTargetTrackingEnabled

    function vehicleSelected(vehicleId) {
        if (!_selectedVehicles) {
            return false
        }
        for (var i = 0; i < _selectedVehicles.count; i++) {
            if (_selectedVehicles.get(i).id === vehicleId) {
                return true
            }
        }
        return false
    }

    function toggleSelect(vehicleId) {
        if (vehicleSelected(vehicleId)) {
            QGroundControl.multiVehicleManager.deselectVehicle(vehicleId)
        } else {
            QGroundControl.multiVehicleManager.selectVehicle(vehicleId)
        }
    }

    function selectedIds() {
        var ids = []
        if (!_selectedVehicles) {
            return ids
        }
        for (var i = 0; i < _selectedVehicles.count; i++) {
            ids.push(_selectedVehicles.get(i).id)
        }
        return ids
    }

    ColumnLayout {
        id: col
        anchors.fill: parent
        anchors.margins: ScreenTools.defaultFontPixelHeight / 3
        spacing: ScreenTools.defaultFontPixelHeight / 6

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("Strike Command")
            color: "white"
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
        }

        QGCLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("Select vehicles below to add them to the mission fleet. Current UDP strike target: %1")
                  .arg(_videoManager.strikeTargetLatestTargetId || qsTr("None"))
            color: Qt.rgba(1, 1, 1, 0.85)
            font.pointSize: ScreenTools.smallFontPointSize
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: vehicleRepeater.implicitHeight + ScreenTools.defaultFontPixelHeight * 0.35
            radius: ScreenTools.defaultFontPixelHeight / 4
            color: Qt.rgba(0, 0, 0, 0.25)

            Column {
                id: vehicleRepeater
                anchors.fill: parent
                anchors.margins: ScreenTools.defaultFontPixelHeight / 5
                spacing: ScreenTools.defaultFontPixelHeight / 10

                Repeater {
                    model: _vehicles ? _vehicles.count : 0

                    Rectangle {
                        width: parent.width
                        height: row.implicitHeight + ScreenTools.defaultFontPixelHeight * 0.35
                        radius: ScreenTools.defaultFontPixelHeight / 6
                        color: Qt.rgba(1, 1, 1, 0.06)
                        border.width: vehicle ? root.vehicleSelected(vehicle.id) ? 2 : 1 : 0
                        border.color: vehicle && root.vehicleSelected(vehicle.id)
                                      ? "#7EC8FF"
                                      : Qt.rgba(1, 1, 1, 0.15)

                        property var vehicle: _vehicles.get(index)

                        QGCMouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (vehicle) {
                                    root.toggleSelect(vehicle.id)
                                }
                            }
                        }

                        RowLayout {
                            id: row
                            anchors.fill: parent
                            anchors.leftMargin: ScreenTools.defaultFontPixelWidth * 0.75
                            anchors.rightMargin: ScreenTools.defaultFontPixelWidth * 0.75

                            QGCLabel {
                                Layout.fillWidth: true
                                text: vehicle ? qsTr("Vehicle %1 - click to select").arg(vehicle.id) : ""
                                color: "white"
                                font.pointSize: ScreenTools.smallFontPointSize
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelWidth

            QGCButton {
                Layout.fillWidth: true
                text: qsTr("Start Strike")
                enabled: !_strikeMission.missionActive && _videoManager.strikeTargetLatestCoordinate.isValid
                onClicked: _strikeMission.startMission(selectedIds())
            }

            QGCButton {
                Layout.fillWidth: true
                text: qsTr("Cancel Mission")
                enabled: _strikeMission.missionActive
                onClicked: _strikeMission.cancelMission()
            }
        }

        QGCLabel {
            Layout.fillWidth: true
            visible: _strikeMission.missionActive
            text: _strikeMission.strikeLocked
                  ? qsTr("Status: intercept locked (<400 m)")
                  : qsTr("Status: route approach")
            color: "#7EC8FF"
            font.pointSize: ScreenTools.smallFontPointSize
        }
    }
}
