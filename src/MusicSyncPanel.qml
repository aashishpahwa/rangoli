/*
 * Copyright (C) 2023 Debayan Sutradhar (rnayabed) (debayansutradhar3@gmail.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Controls.Material

import Rangoli

Popup {
    id: musicSyncPopup

    anchors.centerIn: parent
    margins: 10
    modal: true

    Material.roundedScale: GlobalProps.roundedScale

    readonly property var musicSync: keyboardConfiguratorController.musicSync

    property string lastError: ""

    Connections {
        target: musicSync

        function onSyncFailed(message)
        {
            lastError = message
        }
    }

    onOpened: lastError = ""

    Item {
        id: musicSyncPopupItem

        implicitWidth: 340
        implicitHeight: musicSyncColumn.implicitHeight

        Column {
            id: musicSyncColumn

            width: parent.width
            spacing: 12

            Label {
                text: qsTr("Music Sync")
                font.bold: true
                font.pixelSize: 15
            }

            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                opacity: 0.8
                font.pixelSize: 12
                text: qsTr("Reacts to your system audio in real time. Requires the keyboard to already be set to \"Custom\" light mode and saved at least once.")
            }

            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Material.color(Material.Orange)
                visible: !keyboardConfiguratorController.isCustomLightModeSelected
                text: qsTr("Select \"Custom\" light mode and save it to the keyboard first.")
            }

            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Material.color(Material.Red)
                visible: lastError.length > 0
                text: qsTr("Music sync stopped: %1").arg(lastError)
            }

            CheckBox {
                id: riskCheckBox

                width: parent.width
                visible: !musicSync.riskAcknowledged

                text: qsTr("I understand this streams frequent updates over an unofficial, reverse-engineered protocol, which carries some risk to my keyboard.")

                contentItem: Label {
                    text: riskCheckBox.text
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    leftPadding: riskCheckBox.indicator.width + riskCheckBox.spacing
                }

                checked: musicSync.riskAcknowledged
                onToggled: musicSync.riskAcknowledged = checked
            }

            Switch {
                id: enabledSwitch

                text: qsTr("Enabled")

                checked: musicSync.enabled
                enabled: musicSync.canEnable || musicSync.enabled

                onToggled: musicSync.enabled = checked
            }

            Rectangle {
                width: parent.width
                height: 8
                radius: 4
                color: (Material.theme === Material.Light) ? "#e0e0e0" : "#4a4a4a"

                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: parent.width * Math.max(0, Math.min(1, musicSync.audioLevel))
                    color: Material.accentColor

                    Behavior on width {
                        SmoothedAnimation { duration: 80 }
                    }
                }
            }

            Row {
                spacing: 8

                EnhancedButton {
                    text: qsTr("Spectrum")
                    checkable: true
                    checked: musicSync.subMode === MusicSyncController.Spectrum
                    onClicked: musicSync.subMode = MusicSyncController.Spectrum
                }

                EnhancedButton {
                    text: qsTr("Pulse")
                    checkable: true
                    checked: musicSync.subMode === MusicSyncController.Pulse
                    onClicked: musicSync.subMode = MusicSyncController.Pulse
                }
            }

            Row {
                spacing: 10

                Label {
                    text: qsTr("Colour")
                    anchors.verticalCenter: parent.verticalCenter
                }

                ComboBox {
                    id: colourModeComboBox

                    width: 130

                    model: [qsTr("Single"), qsTr("Rainbow"), qsTr("Gradient")]
                    currentIndex: musicSync.colourMode

                    onActivated: musicSync.colourMode = currentIndex
                }

                Rectangle {
                    width: 24
                    height: 24
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: musicSync.baseColour
                    border.width: 1
                    border.color: (Material.theme === Material.Light) ? "#80000000" : "#80ffffff"

                    visible: musicSync.colourMode !== MusicSyncController.Rainbow

                    MouseArea {
                        anchors.fill: parent
                        onClicked: musicSyncColourDialog.open()
                    }
                }
            }

            ColorDialog {
                id: musicSyncColourDialog

                selectedColor: musicSync.baseColour
                options: ColorDialog.DontUseNativeDialog

                onAccepted: musicSync.baseColour = selectedColor
            }

            Grid {
                columns: 3
                columnSpacing: 10
                rowSpacing: 6

                verticalItemAlignment: Grid.AlignVCenter

                Label { text: qsTr("Sensitivity") }

                Slider {
                    id: sensitivitySlider
                    from: 0
                    to: 100
                    stepSize: 1
                    width: 120

                    value: musicSync.sensitivity

                    onMoved: musicSync.sensitivity = value
                }

                Label {
                    width: 30
                    text: Math.round(sensitivitySlider.value)
                }

                Label { text: qsTr("Update rate") }

                Slider {
                    id: updateRateSlider
                    from: 5
                    to: 30
                    stepSize: 1
                    width: 120

                    value: musicSync.updateRateHz

                    onMoved: musicSync.updateRateHz = value
                }

                Label {
                    width: 30
                    text: qsTr("%1 Hz").arg(Math.round(updateRateSlider.value))
                }
            }

            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                opacity: 0.7
                font.pixelSize: 11
                text: qsTr("Higher update rates react faster but send more updates to the keyboard over time.")
            }

            Item { width: 1; height: 4 }

            Button {
                text: qsTr("Close")
                anchors.right: parent.right
                onClicked: musicSyncPopup.close()
            }
        }
    }
}
