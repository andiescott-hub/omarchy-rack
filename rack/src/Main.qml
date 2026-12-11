import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 700
    minimumWidth: 240
    minimumHeight: 108
    visible: true
    title: backend.dirty
           ? qsTr("rack — %1 *").arg(backend.sessionName)
           : qsTr("rack — %1").arg(backend.sessionName)
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property string pendingConfirmAction: "" // "" | "quit" | "new"

    // Responsive tile density tiers for Hyprland tiling.
    readonly property string tier: {
        if (win.width >= 900 && win.height >= 440) return "full"
        if (win.width >= 540 && win.height < 230) return "bar"
        if (win.width >= 540 && win.height >= 230) return "medium"
        return "micro"
    }

    function stepGroupColor(step) {
        if (step < 4) return "#E53935"
        if (step < 8) return "#FB8C00"
        if (step < 12) return "#FDD835"
        return "#00E5FF"
    }

    function requestQuit() {
        if (backend.dirty)
            win.pendingConfirmAction = "quit"
        else
            Qt.quit()
    }

    function requestNewSession() {
        if (backend.dirty)
            win.pendingConfirmAction = "new"
        else
            backend.newSession()
    }

    onClosing: function(close) {
        if (backend.dirty && win.pendingConfirmAction !== "force_quit") {
            close.accepted = false
            win.pendingConfirmAction = "quit"
        }
    }

    // Application-wide keyboard shortcuts.
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.pendingConfirmAction !== "") win.pendingConfirmAction = ""
            else if (backend.playing) backend.stop()
        }
    }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.primaryAction() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequence: "Ctrl+Y"; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequence: "Ctrl+N"; context: Qt.ApplicationShortcut; onActivated: win.requestNewSession() }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: backend.openSessionDialog() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveSessionDialog() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveSessionAsDialog() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: backend.exportMixdownDialog() }

    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-1.0) }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(1.0) }
    Shortcut { sequence: "{"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-5.0) }
    Shortcut { sequence: "}"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(5.0) }
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; onActivated: backend.cyclePatternMode() }
    Shortcut { sequence: "K"; context: Qt.ApplicationShortcut; onActivated: backend.cycleRootNote(1) }
    Shortcut { sequence: "Shift+K"; context: Qt.ApplicationShortcut; onActivated: backend.cycleRootNote(-1) }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: backend.cycleScale(1) }

    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: backend.moveInstrumentSelection(-1) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: backend.moveInstrumentSelection(1) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; onActivated: backend.moveInstrumentSelection(-1) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; onActivated: backend.moveInstrumentSelection(1) }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; onActivated: backend.toggleInstrumentMute(backend.selectedInstrument) }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: backend.toggleInstrumentSolo(backend.selectedInstrument) }
    Shortcut { sequence: "Return"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(backend.selectedInstrument) }
    Shortcut { sequence: "Enter"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(backend.selectedInstrument) }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; onActivated: backend.zoomInstrument(backend.selectedInstrument) }

    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(0) }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(1) }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(2) }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(3) }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; onActivated: backend.focusInstrument(4) }
    Shortcut { sequence: "Ctrl+1"; context: Qt.ApplicationShortcut; onActivated: backend.launchInstrument("808") }
    Shortcut { sequence: "Ctrl+2"; context: Qt.ApplicationShortcut; onActivated: backend.launchInstrument("303") }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // =====================================================================
        // TIER: BAR (Slim horizontal top-layer deck, e.g. 1490x130 Hyprland strip)
        // =====================================================================
        Rectangle {
            anchors.fill: parent
            anchors.margins: 6
            visible: win.tier === "bar"
            color: "#151519"
            radius: theme.radius
            border.width: 1
            border.color: "#282832"

            Row {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 2
                anchors.rightMargin: 2
                height: 3
                Rectangle { width: parent.width * 0.25; height: 3; color: "#E53935" }
                Rectangle { width: parent.width * 0.25; height: 3; color: "#FB8C00" }
                Rectangle { width: parent.width * 0.25; height: 3; color: "#00E5FF" }
                Rectangle { width: parent.width * 0.25; height: 3; color: theme.accent }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                anchors.topMargin: 6
                anchors.bottomMargin: 9
                spacing: 8

                // Brand badge.
                Rectangle {
                    Layout.preferredWidth: 50
                    Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius)
                    color: theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: "RACK"
                        color: theme.accentForeground
                        font.pixelSize: 12
                        font.weight: Font.Black
                    }
                }

                // Compact Start / Stop button.
                Rectangle {
                    Layout.preferredWidth: 74
                    Layout.preferredHeight: 38
                    radius: theme.radius
                    color: backend.playing ? "#2a1818" : "#1f1f27"
                    border.width: 2
                    border.color: backend.playing ? "#E53935" : theme.accent

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 5
                        Rectangle {
                            width: 7; height: 7; radius: 4
                            color: backend.playing ? "#ff3b30" : "#442222"
                        }
                        Text {
                            text: backend.playing ? qsTr("STOP") : qsTr("PLAY")
                            color: "#ffffff"
                            font.pixelSize: 12
                            font.weight: Font.Black
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.primaryAction()
                    }
                }

                // Compact LED BPM box.
                Rectangle {
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 38
                    radius: theme.radius
                    color: "#09090b"
                    border.width: 1
                    border.color: "#2c2c36"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        spacing: 2
                        Text {
                            text: "−"
                            color: "#888896"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            MouseArea {
                                anchors.fill: parent; anchors.margins: -4
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.adjustBpm(-1.0)
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            color: "#ff453a"
                            font.pixelSize: 16
                            font.family: "monospace"
                            font.weight: Font.Black
                        }
                        Text {
                            text: "+"
                            color: "#888896"
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            MouseArea {
                                anchors.fill: parent; anchors.margins: -4
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.adjustBpm(1.0)
                            }
                        }
                    }
                }

                // Key & Scale pill (left-click cycles root, right-click cycles scale).
                Rectangle {
                    Layout.preferredWidth: Math.max(76, barKeyText.implicitWidth + 16)
                    Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius)
                    color: "#1d1d24"
                    border.width: 1
                    border.color: "#32323e"
                    Text {
                        id: barKeyText
                        anchors.centerIn: parent
                        text: (translator.language, backend.revision, backend.keySignature)
                        color: "#00E5FF"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) backend.cycleScale(1)
                            else backend.cycleRootNote(1)
                        }
                    }
                }

                // Bank mode toggle pill.
                Rectangle {
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius)
                    color: "#1f1f28"
                    border.width: 1
                    border.color: theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: (backend.revision, backend.chainAB ? "A+B" : (backend.activeBank === 0 ? "A" : "B"))
                        color: theme.accent
                        font.pixelSize: 11
                        font.weight: Font.Black
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.cyclePatternMode()
                    }
                }

                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 28; color: "#2c2c38" }

                // Live Connected Instrument Pills (scroll if many).
                Flickable {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 140
                    Layout.preferredHeight: 42
                    contentWidth: barInstRow.implicitWidth
                    contentHeight: height
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Row {
                        id: barInstRow
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6

                        Repeater {
                            model: backend.instruments

                            Rectangle {
                                id: barPill
                                required property var modelData
                                readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                                readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                                readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                                readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                                width: Math.max(132, barPillContent.implicitWidth + 16)
                                height: 38
                                radius: Math.min(4, theme.radius)
                                color: modelData.windowFocused ? "#252532" : "#1b1b22"
                                border.width: modelData.windowFocused ? 2 : 1
                                border.color: modelData.windowFocused ? modelData.accentColor : "#2e2e3a"

                                RowLayout {
                                    id: barPillContent
                                    anchors.fill: parent
                                    anchors.leftMargin: 7
                                    anchors.rightMargin: 7
                                    spacing: 6

                                    Rectangle {
                                        width: 6; height: 22; radius: 2
                                        color: barPill.modelData.accentColor
                                        opacity: barPill.isAudible ? 1.0 : 0.3
                                    }

                                    Item {
                                        Layout.preferredWidth: Math.max(48, barLblText.implicitWidth)
                                        Layout.preferredHeight: 26

                                        Column {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: parent.width
                                            spacing: 2
                                            Text {
                                                id: barLblText
                                                text: barPill.modelData.instanceLabel
                                                color: barPill.isAudible ? "#f2f2f8" : "#6c6c7c"
                                                font.pixelSize: 12
                                                font.weight: Font.Black
                                            }
                                            Rectangle {
                                                width: parent.width; height: 4; radius: 1
                                                color: "#111116"
                                                Rectangle {
                                                    anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                                                    width: Math.max(0, Math.min(parent.width, parent.width * barPill.peakVal))
                                                    radius: 1
                                                    color: barPill.modelData.accentColor
                                                }
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.focusInstrument(barPill.modelData.index)
                                            onDoubleClicked: backend.zoomInstrument(barPill.modelData.index)
                                        }
                                    }

                                    Rectangle {
                                        width: 20; height: 20; radius: Math.min(3, theme.radius)
                                        color: barPill.isMuted ? "#E53935" : "#252530"
                                        Text {
                                            anchors.centerIn: parent; text: "M"
                                            color: barPill.isMuted ? "#ffffff" : "#9090a0"
                                            font.pixelSize: 10; font.weight: Font.Bold
                                        }
                                        MouseArea {
                                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.toggleInstrumentMute(barPill.modelData.index)
                                        }
                                    }

                                    Rectangle {
                                        width: 20; height: 20; radius: Math.min(3, theme.radius)
                                        color: barPill.isSolo ? "#FDD835" : "#252530"
                                        Text {
                                            anchors.centerIn: parent; text: "S"
                                            color: barPill.isSolo ? "#111114" : "#9090a0"
                                            font.pixelSize: 10; font.weight: Font.Bold
                                        }
                                        MouseArea {
                                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.toggleInstrumentSolo(barPill.modelData.index)
                                        }
                                    }
                                }
                            }
                        }

                        // Compact launch pills when in bar mode.
                        Repeater {
                            model: backend.availableLaunchers
                            Rectangle {
                                required property var modelData
                                width: 58; height: 34; anchors.verticalCenter: parent.verticalCenter
                                radius: Math.min(4, theme.radius)
                                color: "#1c1c24"
                                border.width: 1
                                border.color: "#323240"
                                opacity: modelData.installed ? 1.0 : 0.45
                                Text {
                                    anchors.centerIn: parent
                                    text: "+" + modelData.appId.toUpperCase()
                                    color: modelData.accentColor
                                    font.pixelSize: 11; font.weight: Font.Black
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.launchInstrument(modelData.appId)
                                }
                            }
                        }
                    }
                }

                // Compact step pulse + Master VU meter.
                ColumnLayout {
                    Layout.fillWidth: false
                    Layout.preferredWidth: 74
                    Layout.minimumWidth: 74
                    Layout.maximumWidth: 74
                    spacing: 3
                    Row {
                        spacing: 2
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                width: 16; height: 6; radius: 1
                                readonly property bool lit: backend.playing && Math.floor(backend.currentStep / 4) === index
                                color: lit ? win.stepGroupColor(index * 4) : "#262632"
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true; height: 7; radius: 2
                        color: "#111116"; border.width: 1; border.color: "#2c2c36"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: Math.max(0, Math.min(parent.width - 2, (parent.width - 2) * backend.masterPeak))
                            color: backend.masterPeak > 0.85 ? "#E53935" : theme.accent
                        }
                    }
                }
            }
        }

        // =====================================================================
        // TIER: MICRO (Narrow vertical strip or small corner tile, width < 540)
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6
            visible: win.tier === "micro"

            // Compact transport + BPM header.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 50
                Layout.minimumHeight: 50
                Layout.maximumHeight: 50
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 6

                    Rectangle {
                        Layout.preferredWidth: 44
                        Layout.fillHeight: true
                        radius: Math.min(4, theme.radius)
                        color: theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: "RACK"
                            color: theme.accentForeground
                            font.pixelSize: 11
                            font.weight: Font.Black
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 62
                        Layout.fillHeight: true
                        radius: theme.radius
                        color: backend.playing ? "#2a1818" : "#1f1f27"
                        border.width: 2
                        border.color: backend.playing ? "#E53935" : theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: backend.playing ? qsTr("STOP") : qsTr("PLAY")
                            color: "#ffffff"
                            font.pixelSize: 11
                            font.weight: Font.Black
                        }
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.primaryAction()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: theme.radius
                        color: "#09090b"
                        border.width: 1
                        border.color: "#2c2c36"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6; anchors.rightMargin: 6
                            Text {
                                text: "−"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold
                                MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: backend.adjustBpm(-1.0) }
                            }
                            Text {
                                Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                                text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                                color: "#ff453a"; font.pixelSize: 15; font.family: "monospace"; font.weight: Font.Black
                            }
                            Text {
                                text: "+"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold
                                MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: backend.adjustBpm(1.0) }
                            }
                        }
                    }
                }
            }

            // Key / Bank / Beat pulse strip.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 28
                Layout.minimumHeight: 28
                Layout.maximumHeight: 28
                spacing: 6

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Math.min(4, theme.radius)
                    color: "#1a1a22"
                    border.width: 1; border.color: "#2e2e3a"
                    Text {
                        anchors.centerIn: parent
                        text: (translator.language, backend.revision, backend.keySignature)
                        color: "#00E5FF"; font.pixelSize: 11; font.weight: Font.Bold
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(m) {
                            if (m.button === Qt.RightButton) backend.cycleScale(1)
                            else backend.cycleRootNote(1)
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 44
                    Layout.fillHeight: true
                    radius: Math.min(4, theme.radius)
                    color: "#1f1f28"; border.width: 1; border.color: theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: (backend.revision, backend.chainAB ? "A+B" : (backend.activeBank === 0 ? "A" : "B"))
                        color: theme.accent; font.pixelSize: 11; font.weight: Font.Black
                    }
                    MouseArea {
                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: backend.cyclePatternMode()
                    }
                }
            }

            // Compact stacked instrument rows.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#141418"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"
                clip: true

                ListView {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 5
                    model: backend.instruments
                    clip: true

                    delegate: Rectangle {
                        id: microRow
                        required property var modelData
                        readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                        readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                        readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                        readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                        width: ListView.view.width
                        height: 36
                        radius: Math.min(4, theme.radius)
                        color: modelData.windowFocused ? "#252532" : "#1c1c24"
                        border.width: modelData.windowFocused ? 2 : 1
                        border.color: modelData.windowFocused ? modelData.accentColor : "#2e2e3a"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6; anchors.rightMargin: 6
                            spacing: 6

                            Rectangle {
                                width: 5; height: 20; radius: 2
                                color: microRow.modelData.accentColor
                                opacity: microRow.isAudible ? 1.0 : 0.3
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 24
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    spacing: 2
                                    Text {
                                        width: parent.width
                                        text: microRow.modelData.instanceLabel
                                        color: microRow.isAudible ? "#f2f2f8" : "#6c6c7c"
                                        font.pixelSize: 12; font.weight: Font.Black
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        width: parent.width; height: 3; radius: 1; color: "#111116"
                                        Rectangle {
                                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                                            width: parent.width * microRow.peakVal
                                            color: microRow.modelData.accentColor
                                        }
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.focusInstrument(microRow.modelData.index)
                                    onDoubleClicked: backend.zoomInstrument(microRow.modelData.index)
                                }
                            }

                            Rectangle {
                                width: 20; height: 20; radius: Math.min(3, theme.radius)
                                color: microRow.isMuted ? "#E53935" : "#252530"
                                Text { anchors.centerIn: parent; text: "M"; color: microRow.isMuted ? "#fff" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; onClicked: backend.toggleInstrumentMute(microRow.modelData.index) }
                            }
                            Rectangle {
                                width: 20; height: 20; radius: Math.min(3, theme.radius)
                                color: microRow.isSolo ? "#FDD835" : "#252530"
                                Text { anchors.centerIn: parent; text: "S"; color: microRow.isSolo ? "#111" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; onClicked: backend.toggleInstrumentSolo(microRow.modelData.index) }
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 16
                    visible: backend.instrumentCount === 0
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("No instruments linked")
                    color: "#7c7c8e"
                    font.pixelSize: 11
                }
            }

            // Quick add row at bottom of micro view.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 30
                Layout.minimumHeight: 30
                Layout.maximumHeight: 30
                spacing: 6
                Repeater {
                    model: backend.availableLaunchers
                    Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Math.min(4, theme.radius)
                        color: "#1c1c24"; border.width: 1; border.color: "#323240"
                        Text {
                            anchors.centerIn: parent
                            text: "+" + modelData.appId.toUpperCase()
                            color: modelData.accentColor
                            font.pixelSize: 11; font.weight: Font.Black
                        }
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.launchInstrument(modelData.appId)
                        }
                    }
                }
            }
        }

        // =====================================================================
        // TIERS: FULL & MEDIUM (Full Studio Console / Half-Tile Mixer)
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.tier === "full" ? 14 : 10
            spacing: win.tier === "full" ? 10 : 8
            visible: win.tier === "full" || win.tier === "medium"

            // Master Transport & Global Settings Header.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: win.tier === "full" ? 96 : 78
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2
                    height: 3
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#E53935" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#FB8C00" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#00E5FF" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 6
                    anchors.bottomMargin: 9
                    spacing: win.tier === "full" ? 10 : 8

                    // Brand & Session Name.
                    ColumnLayout {
                        Layout.preferredWidth: win.tier === "full" ? 190 : 120
                        spacing: 4

                        RowLayout {
                            spacing: 7
                            Rectangle {
                                width: 48; height: 22
                                radius: Math.min(4, theme.radius)
                                color: theme.accent
                                Text {
                                    anchors.centerIn: parent
                                    text: "RACK"
                                    color: theme.accentForeground
                                    font.pixelSize: 12
                                    font.weight: Font.Black
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: win.tier === "full"
                                text: qsTr("Studio Hub")
                                color: "#00E5FF"
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                        }

                        RowLayout {
                            spacing: 6
                            Rectangle {
                                width: 7; height: 7; radius: 4
                                color: (backend.dbusActive || backend.instrumentCount > 0) ? "#39FF14" : "#E53935"
                            }
                            Text {
                                Layout.fillWidth: true
                                text: (translator.language, backend.revision,
                                       qsTr("%n instruments", "", backend.instrumentCount))
                                color: "#9898aa"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Start / Stop + LED BPM Display.
                    RowLayout {
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 94 : 78
                            Layout.preferredHeight: win.tier === "full" ? 60 : 50
                            radius: theme.radius
                            color: backend.playing ? "#2a1818" : "#1f1f27"
                            border.width: 2
                            border.color: backend.playing ? "#E53935" : theme.accent

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    spacing: 5
                                    Rectangle {
                                        width: 8; height: 8; radius: 4
                                        color: backend.playing ? "#ff3b30" : "#442222"
                                    }
                                    Text {
                                        text: backend.playing ? qsTr("STOP") : qsTr("START")
                                        color: "#ffffff"
                                        font.pixelSize: 13
                                        font.weight: Font.Black
                                    }
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    visible: win.tier === "full"
                                    text: "Space"
                                    color: "#8a8a98"
                                    font.pixelSize: 10
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.primaryAction()
                            }
                        }

                        // Vintage LED BPM box.
                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 102 : 88
                            Layout.preferredHeight: win.tier === "full" ? 60 : 50
                            radius: theme.radius
                            color: "#09090b"
                            border.width: 1
                            border.color: "#2c2c36"

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 1))
                                    color: "#ff453a"
                                    font.pixelSize: win.tier === "full" ? 20 : 17
                                    font.family: "monospace"
                                    font.weight: Font.Black
                                }
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    spacing: 8
                                    Text {
                                        text: "−"; color: "#888896"; font.pixelSize: 13; font.weight: Font.Bold
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(-1.0) }
                                    }
                                    Text { text: qsTr("BPM"); color: "#7a7a88"; font.pixelSize: 10; font.weight: Font.Bold }
                                    Text {
                                        text: "+"; color: "#888896"; font.pixelSize: 13; font.weight: Font.Bold
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(1.0) }
                                    }
                                }
                            }
                        }
                    }

                    // Master Knobs: Tempo (full only), Swing, Master.
                    RowLayout {
                        spacing: 2

                        RotaryKnob {
                            visible: win.tier === "full"
                            label: qsTr("Tempo")
                            value: (backend.revision, backend.bpm)
                            from: 40.0; to: 240.0; defaultValue: 124.0
                            capColor: "#FB8C00"
                            valueText: (translator.language, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            onMoved: function(v) { backend.setBpm(v) }
                        }

                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32
                            implicitWidth: win.tier === "full" ? 58 : 48
                            implicitHeight: win.tier === "full" ? 74 : 58
                            label: qsTr("Swing")
                            value: (backend.revision, backend.swing)
                            from: 0.0; to: 0.75; defaultValue: 0.0
                            capColor: "#FDD835"
                            valueText: (translator.language, Number(backend.swing * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setSwing(v) }
                        }

                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32
                            implicitWidth: win.tier === "full" ? 58 : 48
                            implicitHeight: win.tier === "full" ? 74 : 58
                            label: qsTr("Master")
                            value: (backend.revision, backend.masterVolume)
                            from: 0.0; to: 1.0; defaultValue: 0.85
                            capColor: theme.accent
                            valueText: (translator.language, Number(backend.masterVolume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterVolume(v) }
                        }
                    }

                    // Key / Scale + Pattern Scene A/B/A+B column.
                    ColumnLayout {
                        spacing: 5

                        RowLayout {
                            spacing: 4
                            Rectangle {
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 26
                                radius: Math.min(4, theme.radius)
                                color: "#1d1d24"; border.width: 1; border.color: "#00E5FF"
                                Text {
                                    anchors.centerIn: parent
                                    text: (backend.revision, backend.rootNoteName)
                                    color: "#00E5FF"; font.pixelSize: 12; font.weight: Font.Black
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: function(m) { backend.cycleRootNote(m.button === Qt.RightButton ? -1 : 1) }
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 78
                                Layout.preferredHeight: 26
                                radius: Math.min(4, theme.radius)
                                color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                                Text {
                                    anchors.centerIn: parent
                                    text: (translator.language, backend.revision, backend.scaleLabel)
                                    color: "#e4e4ee"; font.pixelSize: 11; font.weight: Font.Bold
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.cycleScale(1)
                                }
                            }
                        }

                        RowLayout {
                            spacing: 4
                            Repeater {
                                model: [
                                    { label: "A", bank: 0, chain: false },
                                    { label: "B", bank: 1, chain: false },
                                    { label: "A+B", bank: 0, chain: true }
                                ]
                                Rectangle {
                                    required property var modelData
                                    width: modelData.chain ? 46 : 33
                                    height: 24
                                    radius: Math.min(4, theme.radius)
                                    readonly property bool active: (backend.revision,
                                        modelData.chain ? backend.chainAB : (!backend.chainAB && backend.activeBank === modelData.bank))
                                    color: active ? theme.accent : "#202028"
                                    border.width: 1
                                    border.color: active ? theme.accent : "#343440"
                                    Text {
                                        anchors.centerIn: parent
                                        text: parent.modelData.label
                                        color: parent.active ? theme.accentForeground : "#d0d0dc"
                                        font.pixelSize: 11; font.weight: Font.Bold
                                    }
                                    MouseArea {
                                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (parent.modelData.chain) backend.setChainAB(true)
                                            else backend.setPatternBank(parent.modelData.bank)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Session & Mixdown WAV buttons (full tier only; medium uses shortcuts).
                    RowLayout {
                        visible: win.tier === "full"
                        spacing: 6

                        Repeater {
                            model: [
                                { text: qsTr("Open"), action: "open", accent: false },
                                { text: qsTr("Save"), action: "save", accent: false },
                                { text: qsTr("Mix WAV"), action: "export", accent: true },
                                { text: "?", action: "help", accent: false }
                            ]
                            Rectangle {
                                id: hdrBtn
                                required property var modelData
                                Layout.preferredHeight: 34
                                Layout.preferredWidth: modelData.action === "help" ? 32 : Math.max(54, hdrLbl.implicitWidth + 20)
                                radius: theme.radius
                                color: modelData.accent ? theme.accent : "#202028"
                                border.width: 1
                                border.color: modelData.accent ? theme.accent : "#343442"
                                Text {
                                    id: hdrLbl
                                    anchors.centerIn: parent
                                    text: hdrBtn.modelData.text
                                    color: hdrBtn.modelData.accent ? theme.accentForeground : "#e4e4ee"
                                    font.pixelSize: 12; font.weight: Font.Bold
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var act = hdrBtn.modelData.action
                                        if (act === "open") backend.openSessionDialog()
                                        else if (act === "save") backend.saveSessionDialog()
                                        else if (act === "export") backend.exportMixdownDialog()
                                        else if (act === "help") win.helpVisible = !win.helpVisible
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Explicit D-Bus / hub error banner if another hub owns the bus.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                visible: backend.hubError.length > 0
                radius: theme.radius
                color: "#331c1c"
                border.width: 1
                border.color: "#E53935"
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: 12
                    text: backend.hubError
                    color: "#ff9f9a"
                    font.pixelSize: 12
                }
            }

            // Master 16-Step Sync Clock & Bar Progress Strip.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    Text {
                        Layout.preferredWidth: 72
                        text: (translator.language, backend.playing
                               ? qsTr("BAR %1 · %2").arg(backend.currentBar).arg(backend.playingBank === 0 ? "A" : "B")
                               : qsTr("CLOCK"))
                        color: backend.playing ? theme.accent : "#88889a"
                        font.pixelSize: 11
                        font.family: "monospace"
                        font.weight: Font.Black
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: 16
                            Rectangle {
                                required property int index
                                Layout.fillWidth: true
                                Layout.preferredHeight: 16
                                radius: Math.min(3, theme.radius)
                                readonly property bool active: backend.playing && backend.currentStep === index
                                color: active ? win.stepGroupColor(index) : (index % 4 === 0 ? "#242430" : "#1b1b24")
                                border.width: 1
                                border.color: active ? "#ffffff" : "#2d2d3a"
                                Text {
                                    visible: win.tier === "full" && (index % 4 === 0)
                                    anchors.centerIn: parent
                                    text: (index / 4) + 1
                                    color: parent.active ? "#111114" : "#6c6c7e"
                                    font.pixelSize: 9
                                    font.weight: Font.Black
                                }
                            }
                        }
                    }

                    // Live Master Peak Meter.
                    Rectangle {
                        Layout.preferredWidth: 92
                        Layout.preferredHeight: 10
                        radius: 2
                        color: "#111116"
                        border.width: 1
                        border.color: "#2e2e3a"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: Math.max(0, Math.min(parent.width - 2, (parent.width - 2) * backend.masterPeak))
                            radius: 1
                            color: backend.masterPeak > 0.85 ? "#E53935" : (backend.masterPeak > 0.6 ? "#FDD835" : theme.accent)
                        }
                    }
                }
            }

            // Main Connected Instruments Mixer Console.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#141418"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"
                clip: true

                // Empty Patchbay State (when no instruments connected yet).
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 36, 560)
                    spacing: 14
                    visible: backend.instrumentCount === 0

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Modular Rack Ready")
                        color: "#f4f4fa"
                        font.pixelSize: win.tier === "full" ? 20 : 16
                        font.weight: Font.Black
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: qsTr("Launch any Omarchy instrument from the launcher or below. It auto-connects on D-Bus, locks to this master clock, and adapts its controls to its tile size.")
                        color: "#9898aa"
                        font.pixelSize: 12
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10

                        Repeater {
                            model: backend.availableLaunchers
                            Rectangle {
                                required property var modelData
                                width: 146; height: 52
                                radius: theme.radius
                                color: "#1c1c25"
                                border.width: 2
                                border.color: modelData.accentColor
                                opacity: modelData.installed ? 1.0 : 0.45

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    spacing: 2
                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "+ " + modelData.displayName
                                        color: "#ffffff"
                                        font.pixelSize: 13
                                        font.weight: Font.Black
                                    }
                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: modelData.installed ? qsTr("Tile & auto-link") : qsTr("Not installed")
                                        color: modelData.accentColor
                                        font.pixelSize: 10
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.launchInstrument(modelData.appId)
                                }
                            }
                        }

                        Rectangle {
                            width: 156; height: 52
                            radius: theme.radius
                            color: theme.accent
                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Launch 808 + 303")
                                    color: theme.accentForeground
                                    font.pixelSize: 13
                                    font.weight: Font.Black
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: qsTr("Instant tiled jam")
                                    color: theme.accentForeground
                                    opacity: 0.78
                                    font.pixelSize: 10
                                }
                            }
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: backend.launchJamPair()
                            }
                        }
                    }
                }

                // Connected Instrument Channel Strips (Grid / Horizontal Mixer).
                Flickable {
                    anchors.fill: parent
                    anchors.margins: 12
                    visible: backend.instrumentCount > 0
                    contentWidth: win.tier === "full" ? Math.max(width, fullMixerRow.implicitWidth) : width
                    contentHeight: win.tier === "full" ? height : mediumMixerCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    // FULL TIER: Hardware Console Vertical Channel Strips.
                    Row {
                        id: fullMixerRow
                        visible: win.tier === "full"
                        height: parent.height
                        spacing: 12

                        Repeater {
                            model: backend.instruments

                            Rectangle {
                                id: stripCard
                                required property var modelData
                                readonly property real volVal: (backend.mixTick, backend.instrumentVolume(modelData.index))
                                readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                                readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                                readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                                readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                                width: 224
                                height: fullMixerRow.height
                                radius: theme.radius
                                readonly property bool selected: backend.selectedInstrument === modelData.index
                                color: modelData.windowFocused ? "#20202b" : "#191921"
                                border.width: (selected || modelData.windowFocused) ? 2 : 1
                                border.color: modelData.windowFocused ? modelData.accentColor : (selected ? theme.accent : "#2c2c38")

                                // Top instrument color stripe.
                                Rectangle {
                                    anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                    anchors.margins: 1
                                    height: 4
                                    color: stripCard.modelData.accentColor
                                    opacity: stripCard.isAudible ? 1.0 : 0.25
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    anchors.topMargin: 14
                                    spacing: 10

                                    // Channel header: Badge, Name, Tile tier badge.
                                    Item {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 34

                                        RowLayout {
                                            anchors.fill: parent
                                            spacing: 8

                                            Rectangle {
                                                width: 44; height: 28
                                                radius: Math.min(4, theme.radius)
                                                color: stripCard.modelData.accentColor
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: stripCard.modelData.appId.toUpperCase()
                                                    color: "#111114"
                                                    font.pixelSize: 12; font.weight: Font.Black
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 1
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: stripCard.modelData.instanceLabel
                                                    color: "#f4f4fa"
                                                    font.pixelSize: 14; font.weight: Font.Black
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: stripCard.modelData.preset.length > 0 ? stripCard.modelData.preset : stripCard.modelData.kind
                                                    color: "#8e8ea2"
                                                    font.pixelSize: 11
                                                    elide: Text.ElideRight
                                                }
                                            }

                                            Rectangle {
                                                visible: stripCard.modelData.tileBadge.length > 0
                                                width: tileBadgeLbl.implicitWidth + 10; height: 20
                                                radius: Math.min(3, theme.radius)
                                                color: stripCard.modelData.windowFullscreen ? theme.accent : "#242430"
                                                border.width: 1
                                                border.color: stripCard.modelData.windowFocused ? stripCard.modelData.accentColor : "#363646"
                                                Text {
                                                    id: tileBadgeLbl
                                                    anchors.centerIn: parent
                                                    text: stripCard.modelData.workspaceId > 0
                                                          ? ("W" + stripCard.modelData.workspaceId + "·" + stripCard.modelData.tileBadge)
                                                          : stripCard.modelData.tileBadge
                                                    color: stripCard.modelData.windowFullscreen ? theme.accentForeground : "#c8c8d8"
                                                    font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Black
                                                }
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.selectInstrument(stripCard.modelData.index)
                                            onDoubleClicked: backend.focusInstrument(stripCard.modelData.index)
                                        }
                                    }

                                    // Tall Vertical Volume Fader + Segmented VU Meter.
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        spacing: 14

                                        // Interactive Vertical Channel Fader.
                                        Item {
                                            id: faderTrack
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true

                                            Rectangle {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                anchors.top: parent.top; anchors.bottom: parent.bottom
                                                width: 10; radius: 3
                                                color: "#0e0e13"
                                                border.width: 1; border.color: "#2c2c38"

                                                Rectangle {
                                                    anchors.left: parent.left; anchors.right: parent.right
                                                    anchors.bottom: parent.bottom; anchors.margins: 1
                                                    height: Math.max(0, (parent.height - 2) * stripCard.volVal)
                                                    radius: 2
                                                    color: stripCard.modelData.accentColor
                                                    opacity: stripCard.isAudible ? 0.85 : 0.25
                                                }
                                            }

                                            // Fader cap.
                                            Rectangle {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                y: Math.max(0, Math.min(parent.height - height, (1.0 - stripCard.volVal) * (parent.height - height)))
                                                width: 38; height: 18
                                                radius: Math.min(3, theme.radius)
                                                color: "#2c2c38"
                                                border.width: 2
                                                border.color: stripCard.modelData.accentColor
                                                Rectangle {
                                                    anchors.centerIn: parent
                                                    width: 22; height: 2
                                                    color: "#ffffff"
                                                }
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                preventStealing: true
                                                function updateFromY(my) {
                                                    var norm = 1.0 - Math.max(0.0, Math.min(1.0, my / Math.max(1.0, faderTrack.height)))
                                                    backend.setInstrumentVolume(stripCard.modelData.index, norm)
                                                }
                                                onPressed: function(m) { backend.selectInstrument(stripCard.modelData.index); updateFromY(m.y) }
                                                onPositionChanged: function(m) { if (pressed) updateFromY(m.y) }
                                            }
                                        }

                                        // Vertical 14-Segment Stereo Peak VU Meter.
                                        Column {
                                            Layout.preferredWidth: 26
                                            Layout.fillHeight: true
                                            spacing: 3
                                            Repeater {
                                                model: 14
                                                Rectangle {
                                                    required property int index
                                                    readonly property real threshold: (13 - index) / 14.0
                                                    readonly property bool lit: stripCard.isAudible && stripCard.peakVal > threshold
                                                    width: 26
                                                    height: Math.max(4, (parent.height - 13 * 3) / 14)
                                                    radius: 1
                                                    color: lit ? (index < 2 ? "#E53935" : (index < 5 ? "#FDD835" : stripCard.modelData.accentColor)) : "#1e1e28"
                                                }
                                            }
                                        }
                                    }

                                    // Volume % readout.
                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: (translator.language, Number(stripCard.volVal * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                                        color: "#c8c8d8"
                                        font.pixelSize: 12; font.family: "monospace"; font.weight: Font.Bold
                                    }

                                    // Mute & Solo buttons.
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.preferredHeight: 30
                                            radius: Math.min(4, theme.radius)
                                            color: stripCard.isMuted ? "#E53935" : "#242430"
                                            border.width: 1; border.color: stripCard.isMuted ? "#ff6961" : "#343444"
                                            Text {
                                                anchors.centerIn: parent; text: qsTr("MUTE")
                                                color: stripCard.isMuted ? "#ffffff" : "#b8b8c8"
                                                font.pixelSize: 11; font.weight: Font.Black
                                            }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.toggleInstrumentMute(stripCard.modelData.index)
                                            }
                                        }
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.preferredHeight: 30
                                            radius: Math.min(4, theme.radius)
                                            color: stripCard.isSolo ? "#FDD835" : "#242430"
                                            border.width: 1; border.color: stripCard.isSolo ? "#fff176" : "#343444"
                                            Text {
                                                anchors.centerIn: parent; text: qsTr("SOLO")
                                                color: stripCard.isSolo ? "#111114" : "#b8b8c8"
                                                font.pixelSize: 11; font.weight: Font.Black
                                            }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.toggleInstrumentSolo(stripCard.modelData.index)
                                            }
                                        }
                                    }

                                    // Hyprland Tile Actions: Focus & Fullscreen Zoom.
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.preferredHeight: 26
                                            radius: Math.min(4, theme.radius)
                                            color: "#1e1e28"; border.width: 1; border.color: "#323242"
                                            Text {
                                                anchors.centerIn: parent; text: qsTr("Focus")
                                                color: "#d4d4e4"; font.pixelSize: 11; font.weight: Font.DemiBold
                                            }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.focusInstrument(stripCard.modelData.index)
                                            }
                                        }
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.preferredHeight: 26
                                            radius: Math.min(4, theme.radius)
                                            color: stripCard.modelData.windowFullscreen ? theme.accent : "#1e1e28"
                                            border.width: 1; border.color: stripCard.modelData.windowFullscreen ? theme.accent : "#323242"
                                            Text {
                                                anchors.centerIn: parent; text: qsTr("Zoom ⛶")
                                                color: stripCard.modelData.windowFullscreen ? theme.accentForeground : "#d4d4e4"
                                                font.pixelSize: 11; font.weight: Font.DemiBold
                                            }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.zoomInstrument(stripCard.modelData.index)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // MEDIUM TIER: Compact Horizontal Channel Strips.
                    Column {
                        id: mediumMixerCol
                        visible: win.tier === "medium"
                        width: parent.width
                        spacing: 8

                        Repeater {
                            model: backend.instruments
                            Rectangle {
                                id: medStrip
                                required property var modelData
                                readonly property real volVal: (backend.mixTick, backend.instrumentVolume(modelData.index))
                                readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                                readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                                readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                                readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                                width: mediumMixerCol.width
                                height: 58
                                radius: theme.radius
                                color: modelData.windowFocused ? "#232330" : "#1a1a22"
                                border.width: modelData.windowFocused ? 2 : 1
                                border.color: modelData.windowFocused ? modelData.accentColor : "#2d2d3a"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10; anchors.rightMargin: 10
                                    spacing: 10

                                    Rectangle {
                                        width: 40; height: 28; radius: Math.min(4, theme.radius)
                                        color: medStrip.modelData.accentColor
                                        Text {
                                            anchors.centerIn: parent; text: medStrip.modelData.appId.toUpperCase()
                                            color: "#111114"; font.pixelSize: 11; font.weight: Font.Black
                                        }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.focusInstrument(medStrip.modelData.index) }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: false
                                        Layout.preferredWidth: 132
                                        Layout.minimumWidth: 100
                                        Layout.maximumWidth: 150
                                        spacing: 2
                                        Text {
                                            Layout.fillWidth: true
                                            text: medStrip.modelData.instanceLabel
                                            color: medStrip.isAudible ? "#f2f2f8" : "#6c6c7c"
                                            font.pixelSize: 13; font.weight: Font.Black; elide: Text.ElideRight
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: medStrip.modelData.preset.length > 0 ? medStrip.modelData.preset : medStrip.modelData.kind
                                            color: "#8a8a9e"; font.pixelSize: 10; elide: Text.ElideRight
                                        }
                                    }

                                    // Horizontal volume + VU slider.
                                    Item {
                                        id: medFader
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 90
                                        Layout.preferredHeight: 28

                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: parent.width; height: 10; radius: 3
                                            color: "#0e0e13"; border.width: 1; border.color: "#2c2c38"
                                            Rectangle {
                                                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                                                width: (parent.width - 2) * medStrip.volVal
                                                radius: 2; color: medStrip.modelData.accentColor; opacity: medStrip.isAudible ? 0.5 : 0.2
                                            }
                                            Rectangle {
                                                anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 1
                                                height: 3
                                                width: (parent.width - 2) * medStrip.peakVal
                                                color: "#ffffff"
                                                visible: medStrip.isAudible
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor; preventStealing: true
                                            function setFromX(mx) {
                                                backend.setInstrumentVolume(medStrip.modelData.index, Math.max(0, Math.min(1, mx / Math.max(1, medFader.width))))
                                            }
                                            onPressed: function(m) { setFromX(m.x) }
                                            onPositionChanged: function(m) { if (pressed) setFromX(m.x) }
                                        }
                                    }

                                    Rectangle {
                                        width: 28; height: 26; radius: Math.min(4, theme.radius)
                                        color: medStrip.isMuted ? "#E53935" : "#252530"
                                        Text { anchors.centerIn: parent; text: "M"; color: medStrip.isMuted ? "#fff" : "#a0a0b0"; font.pixelSize: 11; font.weight: Font.Black }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentMute(medStrip.modelData.index) }
                                    }
                                    Rectangle {
                                        width: 28; height: 26; radius: Math.min(4, theme.radius)
                                        color: medStrip.isSolo ? "#FDD835" : "#252530"
                                        Text { anchors.centerIn: parent; text: "S"; color: medStrip.isSolo ? "#111" : "#a0a0b0"; font.pixelSize: 11; font.weight: Font.Black }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentSolo(medStrip.modelData.index) }
                                    }
                                    Rectangle {
                                        width: 30; height: 26; radius: Math.min(4, theme.radius)
                                        color: "#22222c"; border.width: 1; border.color: "#363646"
                                        Text { anchors.centerIn: parent; text: "⛶"; color: "#e0e0ec"; font.pixelSize: 12 }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.zoomInstrument(medStrip.modelData.index) }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Bottom Instrument Dock & Status Bar.
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                spacing: 8

                Repeater {
                    model: backend.availableLaunchers
                    Rectangle {
                        required property var modelData
                        Layout.preferredHeight: 28
                        Layout.preferredWidth: Math.max(82, dockLbl.implicitWidth + 18)
                        radius: Math.min(4, theme.radius)
                        color: "#1b1b24"
                        border.width: 1
                        border.color: modelData.accentColor
                        opacity: modelData.installed ? 1.0 : 0.45
                        Text {
                            id: dockLbl
                            anchors.centerIn: parent
                            text: "+ " + modelData.displayName
                            color: modelData.accentColor
                            font.pixelSize: 11; font.weight: Font.Bold
                        }
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.launchInstrument(modelData.appId)
                        }
                    }
                }

                Text {
                    visible: win.tier === "full"
                    text: qsTr("Space Play/Stop · [/] BPM · K/L Key/Scale · 1–5 Focus Tile · F Zoom Tile · ? Shortcuts")
                    color: "#7e7e90"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Item { Layout.fillWidth: true; visible: win.tier !== "full" }

                Text {
                    visible: backend.statusMessage.length > 0
                    text: backend.statusMessage
                    color: theme.accent
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
        }

        // Keyboard Shortcuts Overlay (`?`).
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc08080a"
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 28, 540)
                height: Math.min(parent.height - 28, 440)
                radius: theme.radius
                color: "#16161c"
                border.width: 2
                border.color: theme.accent

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: qsTr("Keyboard Shortcuts"); color: "#fff"; font.pixelSize: 17; font.weight: Font.Black }
                        Text { text: "Esc / ?"; color: theme.accent; font.pixelSize: 12; font.family: "monospace" }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c38" }

                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        columns: width > 420 ? 2 : 1
                        columnSpacing: 14; rowSpacing: 6

                        Repeater {
                            model: [
                                { k: "Space", d: qsTr("Start / Stop master clock") },
                                { k: "[ / ] · { / }", d: qsTr("Adjust BPM (−1/+1 or −5/+5)") },
                                { k: "K / Shift+K", d: qsTr("Cycle session root key") },
                                { k: "L", d: qsTr("Cycle musical scale") },
                                { k: "Tab", d: qsTr("Cycle Pattern A / B / A+B") },
                                { k: "1–5", d: qsTr("Focus connected instrument tile") },
                                { k: "M / S", d: qsTr("Mute / Solo selected instrument") },
                                { k: "Enter / F", d: qsTr("Focus / Zoom selected tile") },
                                { k: "Ctrl+1 / Ctrl+2", d: qsTr("Launch 808 / 303 into tile") },
                                { k: "Ctrl+O / Ctrl+S", d: qsTr("Open / Save .rack session") },
                                { k: "Ctrl+E", d: qsTr("Export combined mixdown WAV") },
                                { k: "Ctrl+Z / Shift+Z", d: qsTr("Undo / Redo") },
                                { k: "Q", d: qsTr("Quit rack") }
                            ]
                            RowLayout {
                                id: sRow
                                required property var modelData
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 118; Layout.preferredHeight: 22
                                    radius: Math.min(4, theme.radius); color: "#23232e"; border.width: 1; border.color: "#383846"
                                    Text { anchors.centerIn: parent; text: sRow.modelData.k; color: theme.accent; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Bold }
                                }
                                Text { Layout.fillWidth: true; text: sRow.modelData.d; color: "#d8d8e4"; font.pixelSize: 11; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
        }

        // Unsaved session confirmation dialog.
        Rectangle {
            anchors.fill: parent
            visible: win.pendingConfirmAction !== ""
            color: "#cc08080a"

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 28, 400)
                height: 170
                radius: theme.radius
                color: "#181820"
                border.width: 2
                border.color: theme.accent

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 18; spacing: 12
                    Text { Layout.fillWidth: true; text: qsTr("Unsaved session changes"); color: "#fff"; font.pixelSize: 15; font.weight: Font.Bold }
                    Text { Layout.fillWidth: true; text: qsTr("Save changes to your rack session before continuing?"); color: "#b8b8c8"; font.pixelSize: 12; wrapMode: Text.WordWrap }
                    Item { Layout.fillHeight: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            width: 78; height: 30; radius: theme.radius; color: "#24242e"; border.width: 1; border.color: "#3a3a48"
                            Text { anchors.centerIn: parent; text: qsTr("Cancel"); color: "#e0e0ec"; font.pixelSize: 12 }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.pendingConfirmAction = "" }
                        }
                        Rectangle {
                            width: 84; height: 30; radius: theme.radius; color: "#381c1c"; border.width: 1; border.color: "#E53935"
                            Text { anchors.centerIn: parent; text: qsTr("Discard"); color: "#ff9f9a"; font.pixelSize: 12; font.weight: Font.Bold }
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    var act = win.pendingConfirmAction
                                    win.pendingConfirmAction = ""
                                    if (act === "quit") { win.pendingConfirmAction = "force_quit"; Qt.quit() }
                                    else if (act === "new") backend.newSession()
                                }
                            }
                        }
                        Rectangle {
                            width: 78; height: 30; radius: theme.radius; color: theme.accent
                            Text { anchors.centerIn: parent; text: qsTr("Save"); color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Bold }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { win.pendingConfirmAction = ""; backend.saveSessionDialog() } }
                        }
                    }
                }
            }
        }
    }
}
