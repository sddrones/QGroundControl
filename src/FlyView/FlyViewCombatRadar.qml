import QtQuick
import QtQuick.Layouts
import QtPositioning

import QGroundControl
import QGroundControl.Controls

Rectangle {
    id: radarRoot

    readonly property real _scaleFactor: 2 / 3

    width: ScreenTools.defaultFontPixelHeight * 12 * _scaleFactor
    height: width + titleLabel.implicitHeight + distanceLabel.implicitHeight + ScreenTools.defaultFontPixelHeight * _scaleFactor
    radius: ScreenTools.defaultFontPixelHeight / 2 * _scaleFactor
    color: Qt.rgba(0.08, 0.10, 0.12, 0.75)
    border.width: 1
    border.color: Qt.rgba(1, 1, 1, 0.20)

    property var _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    property var _vehicles: QGroundControl.multiVehicleManager.vehicles
    property var _videoManager: QGroundControl.videoManager
    property bool _combatMode: _videoManager.strikeTargetTrackingEnabled
    property var _targetCoordinate: _videoManager.strikeTargetLatestCoordinate
    property var _lockedReferenceCoordinate: QtPositioning.coordinate()
    property bool _hasTargetCoordinate: _targetCoordinate.isValid
    property bool _canDrawTarget: _combatMode && _hasTargetCoordinate
    property bool _targetBlinkOn: true

    visible: _combatMode

    Connections {
        target: _videoManager
        function onStrikeTargetAppeared(targetId) {
            const ref = radarRoot._resolveReferenceCoordinate()
            radarRoot._lockedReferenceCoordinate = ref && ref.isValid ? ref : QtPositioning.coordinate()
        }
        function onStrikeTargetDisappeared(targetId) {
            radarRoot._lockedReferenceCoordinate = QtPositioning.coordinate()
        }
    }

    function _resolveReferenceCoordinate() {
        if (_activeVehicle && _activeVehicle.coordinate && _activeVehicle.coordinate.isValid) {
            return _activeVehicle.coordinate
        }

        if (_vehicles && _vehicles.count) {
            for (let i = 0; i < _vehicles.count; i++) {
                const vehicle = _vehicles.get(i)
                if (vehicle && vehicle.coordinate && vehicle.coordinate.isValid) {
                    return vehicle.coordinate
                }
            }
        }

        if (QGroundControl.flightMapPosition && QGroundControl.flightMapPosition.isValid) {
            return QGroundControl.flightMapPosition
        }

        return QtPositioning.coordinate()
    }

    function _distanceMeters() {
        const reference = (_lockedReferenceCoordinate && _lockedReferenceCoordinate.isValid)
            ? _lockedReferenceCoordinate
            : _resolveReferenceCoordinate()
        if (!reference.isValid || !_targetCoordinate.isValid) {
            return 0
        }
        return reference.distanceTo(_targetCoordinate)
    }

    function _bearingDeg() {
        const reference = (_lockedReferenceCoordinate && _lockedReferenceCoordinate.isValid)
            ? _lockedReferenceCoordinate
            : _resolveReferenceCoordinate()
        if (!reference.isValid || !_targetCoordinate.isValid) {
            return 0
        }
        return reference.azimuthTo(_targetCoordinate)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: ScreenTools.defaultFontPixelHeight / 3 * radarRoot._scaleFactor
        spacing: ScreenTools.defaultFontPixelHeight / 6 * radarRoot._scaleFactor

        QGCLabel {
            id: titleLabel
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Combat Radar")
            color: "white"
            font.bold: true
            font.pointSize: ScreenTools.smallFontPointSize
        }

        Canvas {
            id: radarCanvas
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: radarRoot.width - ScreenTools.defaultFontPixelHeight * radarRoot._scaleFactor
            Layout.preferredHeight: Layout.preferredWidth

            function toPoint(bearingDeg, distanceMeters, maxRangeMeters, radius) {
                const clamped = Math.min(distanceMeters, maxRangeMeters)
                const ratio = maxRangeMeters > 0 ? clamped / maxRangeMeters : 0
                const angleRad = (bearingDeg - 90) * Math.PI / 180.0
                return Qt.point(
                    width / 2 + Math.cos(angleRad) * radius * ratio,
                    height / 2 + Math.sin(angleRad) * radius * ratio
                )
            }

            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()

                const cx = width / 2
                const cy = height / 2
                const radius = Math.min(width, height) / 2 - 2

                ctx.strokeStyle = "rgba(255,255,255,0.25)"
                ctx.lineWidth = 1
                for (let i = 1; i <= 3; i++) {
                    ctx.beginPath()
                    ctx.arc(cx, cy, radius * i / 3, 0, Math.PI * 2, false)
                    ctx.stroke()
                }

                ctx.beginPath()
                ctx.moveTo(cx - radius, cy)
                ctx.lineTo(cx + radius, cy)
                ctx.moveTo(cx, cy - radius)
                ctx.lineTo(cx, cy + radius)
                ctx.stroke()

                if (radarRoot._canDrawTarget) {
                    const reference = (radarRoot._lockedReferenceCoordinate && radarRoot._lockedReferenceCoordinate.isValid)
                        ? radarRoot._lockedReferenceCoordinate
                        : radarRoot._resolveReferenceCoordinate()
                    const hasReference = reference.isValid
                    const targetDistance = hasReference ? reference.distanceTo(radarRoot._targetCoordinate) : 0
                    const targetBearing = hasReference ? reference.azimuthTo(radarRoot._targetCoordinate) : 0
                    const displayRange = Math.max(200, targetDistance * 1.25)
                    const targetPoint = hasReference
                        ? toPoint(targetBearing, targetDistance, displayRange, radius)
                        : Qt.point(cx, cy - radius * 0.75)
                    if (radarRoot._targetBlinkOn) {
                        ctx.fillStyle = "#FF8C00"
                        ctx.beginPath()
                        ctx.arc(targetPoint.x, targetPoint.y, 3.5, 0, Math.PI * 2, false)
                        ctx.fill()
                    }
                }
            }
        }

        QGCLabel {
            id: distanceLabel
            Layout.alignment: Qt.AlignHCenter
            font.pointSize: ScreenTools.smallFontPointSize
            text: _hasTargetCoordinate
                  ? qsTr("Distance: %1 m  BRG: %2°")
                        .arg(Math.round(_distanceMeters()))
                        .arg(Math.round(_bearingDeg()))
                  : qsTr("Waiting target")
            color: "white"
        }
    }

    Timer {
        interval: 250
        running: radarRoot.visible
        repeat: true
        onTriggered: radarCanvas.requestPaint()
    }

    Timer {
        interval: 350
        running: radarRoot.visible && radarRoot._canDrawTarget
        repeat: true
        onTriggered: {
            radarRoot._targetBlinkOn = !radarRoot._targetBlinkOn
            radarCanvas.requestPaint()
        }
    }
}
