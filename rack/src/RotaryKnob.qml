import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root
    implicitWidth: 58
    implicitHeight: 74

    property string label: ""
    property string valueText: ""
    property real value: 0.5
    property real from: 0.0
    property real to: 1.0
    property real defaultValue: 0.5
    property color capColor: theme.accent
    property int knobSize: 40

    signal moved(real newValue)

    readonly property real normalized: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    ColumnLayout {
        anchors.fill: parent
        spacing: 3

        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.knobSize + 12
            Layout.preferredHeight: root.knobSize + 10

            // Scale tick marks around the 270-degree sweep (-135 to +135 degrees).
            Repeater {
                model: 11
                Item {
                    anchors.centerIn: parent
                    width: root.knobSize + 10
                    height: root.knobSize + 10
                    rotation: -135 + index * 27

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        width: 2
                        height: 4
                        radius: 1
                        color: (index / 10.0) <= root.normalized + 0.01 ? root.capColor : "#383842"
                    }
                }
            }

            // Outer dark skirt (true circle).
            Rectangle {
                id: knobBody
                anchors.centerIn: parent
                width: root.knobSize
                height: root.knobSize
                radius: width / 2
                color: "#17171c"
                border.width: 2
                border.color: dragArea.pressed || dragArea.containsMouse ? root.capColor : "#2e2e38"

                // Inner colored cap inspired by TR-808 pot caps (true circle).
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width - 12
                    height: parent.height - 12
                    radius: width / 2
                    color: "#22222a"
                    border.width: 2
                    border.color: root.capColor

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width - 6
                        height: parent.height - 6
                        radius: width / 2
                        color: root.capColor
                        opacity: 0.22
                    }
                }

                // Pointer line rotating from -135 deg to +135 deg.
                Item {
                    anchors.fill: parent
                    rotation: -135 + root.normalized * 270

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 3
                        width: 3
                        height: parent.height * 0.36
                        radius: 1
                        color: "#ffffff"
                    }
                }
            }

            MouseArea {
                id: dragArea
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                acceptedButtons: Qt.LeftButton

                property real startY: 0
                property real startNorm: 0
                property bool wheelScrolling: false
                property real wheelNorm: 0

                Timer {
                    id: wheelIdleTimer
                    interval: 350
                    repeat: false
                    onTriggered: {
                        if (dragArea.wheelScrolling) {
                            dragArea.wheelScrolling = false
                            backend.endGesture()
                        }
                    }
                }

                onPressed: function(mouse) {
                    if (wheelScrolling) {
                        wheelIdleTimer.stop()
                        wheelScrolling = false
                        backend.endGesture()
                    }
                    startY = mouse.y
                    startNorm = root.normalized
                    backend.beginGesture()
                }

                onPositionChanged: function(mouse) {
                    if (!pressed)
                        return
                    var delta = (startY - mouse.y) / 140.0
                    var nextNorm = Math.max(0.0, Math.min(1.0, startNorm + delta))
                    root.moved(root.from + nextNorm * (root.to - root.from))
                }

                onReleased: backend.endGesture()
                onCanceled: backend.endGesture()

                onDoubleClicked: {
                    root.moved(root.defaultValue)
                }

                onWheel: function(wheel) {
                    if (!wheelScrolling) {
                        wheelScrolling = true
                        wheelNorm = root.normalized
                        backend.beginGesture()
                    }
                    wheelIdleTimer.restart()

                    var deltaNorm = 0.0
                    if (wheel.pixelDelta.y !== 0) {
                        deltaNorm = -wheel.pixelDelta.y / 320.0
                    } else if (wheel.angleDelta.y !== 0) {
                        deltaNorm = -wheel.angleDelta.y / 2400.0
                    }
                    deltaNorm = Math.max(-0.08, Math.min(0.08, deltaNorm))

                    wheelNorm = Math.max(0.0, Math.min(1.0, wheelNorm + deltaNorm))
                    root.moved(root.from + wheelNorm * (root.to - root.from))
                    wheel.accepted = true
                }
            }
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            readonly property bool activeAdjust: dragArea.pressed || dragArea.wheelScrolling
            text: activeAdjust && root.valueText.length > 0 ? root.valueText : root.label
            color: activeAdjust ? root.capColor : "#b8b8c4"
            font.pixelSize: 11
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
    }
}
