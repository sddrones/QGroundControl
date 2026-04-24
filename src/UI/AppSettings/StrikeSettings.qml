import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.FactControls
import QGroundControl.Controls

SettingsPage {
    property var _settingsManager: QGroundControl.settingsManager
    property var _strikeSettings: _settingsManager.strikeSettings

    SettingsGroupLayout {
        Layout.fillWidth: true
        heading: qsTr("Target Tracking")

        FactCheckBoxSlider {
            Layout.fillWidth: true
            text: qsTr("Enable target tracking")
            fact: _strikeSettings.targetTrackingEnabled
            visible: fact.visible
        }

        LabelledFactTextField {
            Layout.fillWidth: true
            label: qsTr("UDP Listen Port")
            fact: _strikeSettings.targetUdpListenPort
            visible: fact.visible
            enabled: _strikeSettings.targetTrackingEnabled.rawValue
        }
    }
}
