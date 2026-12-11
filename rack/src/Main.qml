import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1200
    height: 740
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
        if (win.width >= 960 && win.height >= 480) return "full"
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

    function routeColor(mode) {
        if (mode === 1) return "#FF9100" // TAPE
        if (mode === 2) return "#BB86FC" // CHORUS
        if (mode === 3) return "#00E5FF" // BOTH
        return "#38384a"                 // MAIN
    }

    function requestQuit() {
        if (backend.dirty) win.pendingConfirmAction = "quit"
        else Qt.quit()
    }

    function requestNewSession() {
        if (backend.dirty) win.pendingConfirmAction = "new"
        else backend.newSession()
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
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: backend.cycleInstrumentRouteMode(backend.selectedInstrument) }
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
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                anchors.leftMargin: 2; anchors.rightMargin: 2; height: 3
                Rectangle { width: parent.width * 0.25; height: 3; color: "#E53935" }
                Rectangle { width: parent.width * 0.25; height: 3; color: "#FF9100" }
                Rectangle { width: parent.width * 0.25; height: 3; color: "#BB86FC" }
                Rectangle { width: parent.width * 0.25; height: 3; color: theme.accent }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 10; anchors.topMargin: 6; anchors.bottomMargin: 9
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 50; Layout.preferredHeight: 34; radius: Math.min(4, theme.radius)
                    color: theme.accent
                    Text { anchors.centerIn: parent; text: "RACK"; color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Black }
                }

                Rectangle {
                    Layout.preferredWidth: 72; Layout.preferredHeight: 38; radius: theme.radius
                    color: backend.playing ? "#2a1818" : "#1f1f27"
                    border.width: 2; border.color: backend.playing ? "#E53935" : theme.accent
                    RowLayout {
                        anchors.centerIn: parent; spacing: 5
                        Rectangle { width: 7; height: 7; radius: 4; color: backend.playing ? "#ff3b30" : "#442222" }
                        Text { text: backend.playing ? qsTr("STOP") : qsTr("PLAY"); color: "#fff"; font.pixelSize: 12; font.weight: Font.Black }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                }

                Rectangle {
                    Layout.preferredWidth: 84; Layout.preferredHeight: 38; radius: theme.radius
                    color: "#09090b"; border.width: 1; border.color: "#2c2c36"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 2
                        Text {
                            text: "−"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold
                            MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(-1.0) }
                        }
                        Text {
                            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                            text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            color: "#ff453a"; font.pixelSize: 16; font.family: "monospace"; font.weight: Font.Black
                        }
                        Text {
                            text: "+"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold
                            MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(1.0) }
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: Math.max(72, barKeyText.implicitWidth + 14); Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius); color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                    Text { id: barKeyText; anchors.centerIn: parent; text: (translator.language, backend.revision, backend.keySignature); color: "#00E5FF"; font.pixelSize: 12; font.weight: Font.Bold }
                    MouseArea {
                        anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; cursorShape: Qt.PointingHandCursor
                        onClicked: function(m) { if (m.button === Qt.RightButton) backend.cycleScale(1); else backend.cycleRootNote(1) }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 40; Layout.preferredHeight: 34; radius: Math.min(4, theme.radius)
                    color: "#1f1f28"; border.width: 1; border.color: theme.accent
                    Text { anchors.centerIn: parent; text: (backend.revision, backend.chainAB ? "A+B" : (backend.activeBank === 0 ? "A" : "B")); color: theme.accent; font.pixelSize: 11; font.weight: Font.Black }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cyclePatternMode() }
                }

                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 28; color: "#2c2c38" }

                // Live Connected Instrument Pills + Bus A / Bus B FX Return Pills.
                Flickable {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 160
                    Layout.preferredHeight: 42
                    contentWidth: barInstRow.implicitWidth
                    contentHeight: height
                    interactive: contentWidth > width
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
                                readonly property real volVal: (backend.mixTick, backend.instrumentVolume(modelData.index))
                                readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                                readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                                readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                                readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                                readonly property bool isFocused: (backend.metaTick, backend.instrumentFocused(modelData.index))
                                width: Math.max(132, barPillContent.implicitWidth + 16)
                                height: 38
                                radius: Math.min(4, theme.radius)
                                color: isFocused ? "#252532" : "#1b1b22"
                                border.width: isFocused ? 2 : 1
                                border.color: isFocused ? modelData.accentColor : "#2e2e3a"

                                RowLayout {
                                    id: barPillContent
                                    anchors.fill: parent; anchors.leftMargin: 7; anchors.rightMargin: 7; spacing: 6

                                    Rectangle { width: 6; height: 22; radius: 2; color: barPill.modelData.accentColor; opacity: barPill.isAudible ? 1.0 : 0.3 }

                                    Item {
                                        Layout.preferredWidth: Math.max(48, barLblText.implicitWidth)
                                        Layout.preferredHeight: 26
                                        Column {
                                            anchors.verticalCenter: parent.verticalCenter; width: parent.width; spacing: 2
                                            Text { id: barLblText; text: barPill.modelData.instanceLabel; color: barPill.isAudible ? "#f2f2f8" : "#6c6c7c"; font.pixelSize: 12; font.weight: Font.Black }
                                            Rectangle {
                                                width: parent.width; height: 4; radius: 1; color: "#111116"
                                                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width * barPill.peakVal; radius: 1; color: barPill.modelData.accentColor }
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.focusInstrument(barPill.modelData.index)
                                            onDoubleClicked: backend.zoomInstrument(barPill.modelData.index)
                                            onWheel: function(w) {
                                                var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                                d = Math.max(-0.08, Math.min(0.08, d))
                                                backend.setInstrumentVolume(barPill.modelData.index, barPill.volVal + d)
                                                w.accepted = true
                                            }
                                        }
                                    }

                                    Rectangle {
                                        width: 20; height: 20; radius: Math.min(3, theme.radius)
                                        color: barPill.isMuted ? "#E53935" : "#252530"
                                        Text { anchors.centerIn: parent; text: "M"; color: barPill.isMuted ? "#fff" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentMute(barPill.modelData.index) }
                                    }
                                    Rectangle {
                                        width: 20; height: 20; radius: Math.min(3, theme.radius)
                                        color: barPill.isSolo ? "#FDD835" : "#252530"
                                        Text { anchors.centerIn: parent; text: "S"; color: barPill.isSolo ? "#111" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentSolo(barPill.modelData.index) }
                                    }
                                }
                            }
                        }

                        // Compact Bus A (Tape) & Bus B (Chorus) return pills.
                        Rectangle {
                            width: 122; height: 38; radius: Math.min(4, theme.radius)
                            color: "#1f1b16"; border.width: 1; border.color: "#FF9100"
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 7; anchors.rightMargin: 6; spacing: 5
                                Column {
                                    Layout.fillWidth: true; spacing: 2
                                    Text { text: qsTr("TAPE"); color: backend.tapeAudible ? "#FF9100" : "#6c6c7c"; font.pixelSize: 11; font.weight: Font.Black }
                                    Rectangle {
                                        width: 48; height: 4; radius: 1; color: "#111116"
                                        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width * backend.tapePeak; color: "#FF9100" }
                                    }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 3; color: backend.tapeMuted ? "#E53935" : "#29231d"
                                    Text { anchors.centerIn: parent; text: "M"; color: backend.tapeMuted ? "#fff" : "#b89c78"; font.pixelSize: 10; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleTapeMute() }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 3; color: backend.tapeSolo ? "#FDD835" : "#29231d"
                                    Text { anchors.centerIn: parent; text: "S"; color: backend.tapeSolo ? "#111" : "#b89c78"; font.pixelSize: 10; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleTapeSolo() }
                                }
                            }
                        }

                        Rectangle {
                            width: 122; height: 38; radius: Math.min(4, theme.radius)
                            color: "#1b1724"; border.width: 1; border.color: "#BB86FC"
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 7; anchors.rightMargin: 6; spacing: 5
                                Column {
                                    Layout.fillWidth: true; spacing: 2
                                    Text { text: qsTr("CHOR"); color: backend.chorusAudible ? "#BB86FC" : "#6c6c7c"; font.pixelSize: 11; font.weight: Font.Black }
                                    Rectangle {
                                        width: 48; height: 4; radius: 1; color: "#111116"
                                        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width * backend.chorusPeak; color: "#BB86FC" }
                                    }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 3; color: backend.chorusMuted ? "#E53935" : "#251f33"
                                    Text { anchors.centerIn: parent; text: "M"; color: backend.chorusMuted ? "#fff" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleChorusMute() }
                                }
                                Rectangle {
                                    width: 20; height: 20; radius: 3; color: backend.chorusSolo ? "#FDD835" : "#251f33"
                                    Text { anchors.centerIn: parent; text: "S"; color: backend.chorusSolo ? "#111" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleChorusSolo() }
                                }
                            }
                        }

                        Repeater {
                            model: backend.availableLaunchers
                            Rectangle {
                                required property var modelData
                                width: 54; height: 34; anchors.verticalCenter: parent.verticalCenter
                                radius: Math.min(4, theme.radius); color: "#1c1c24"; border.width: 1; border.color: "#323240"
                                opacity: modelData.installed ? 1.0 : 0.45
                                Text { anchors.centerIn: parent; text: "+" + modelData.appId.toUpperCase(); color: modelData.accentColor; font.pixelSize: 11; font.weight: Font.Black }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.launchInstrument(modelData.appId) }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: false; Layout.preferredWidth: 74; Layout.minimumWidth: 74; Layout.maximumWidth: 74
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
                        Layout.fillWidth: true; height: 7; radius: 2; color: "#111116"; border.width: 1; border.color: "#2c2c36"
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

            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: false
                Layout.preferredHeight: 50; Layout.minimumHeight: 50; Layout.maximumHeight: 50
                color: "#151519"; radius: theme.radius; border.width: 1; border.color: "#282832"
                RowLayout {
                    anchors.fill: parent; anchors.margins: 6; spacing: 6
                    Rectangle {
                        Layout.preferredWidth: 44; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: theme.accent
                        Text { anchors.centerIn: parent; text: "RACK"; color: theme.accentForeground; font.pixelSize: 11; font.weight: Font.Black }
                    }
                    Rectangle {
                        Layout.preferredWidth: 62; Layout.fillHeight: true; radius: theme.radius
                        color: backend.playing ? "#2a1818" : "#1f1f27"; border.width: 2; border.color: backend.playing ? "#E53935" : theme.accent
                        Text { anchors.centerIn: parent; text: backend.playing ? qsTr("STOP") : qsTr("PLAY"); color: "#fff"; font.pixelSize: 11; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; radius: theme.radius; color: "#09090b"; border.width: 1; border.color: "#2c2c36"
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                            Text { text: "−"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold; MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: backend.adjustBpm(-1.0) } }
                            Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0)); color: "#ff453a"; font.pixelSize: 15; font.family: "monospace"; font.weight: Font.Black }
                            Text { text: "+"; color: "#888896"; font.pixelSize: 14; font.weight: Font.Bold; MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: backend.adjustBpm(1.0) } }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: false
                Layout.preferredHeight: 28; Layout.minimumHeight: 28; Layout.maximumHeight: 28
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: "#1a1a22"; border.width: 1; border.color: "#2e2e3a"
                    Text { anchors.centerIn: parent; text: (translator.language, backend.revision, backend.keySignature); color: "#00E5FF"; font.pixelSize: 11; font.weight: Font.Bold }
                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; cursorShape: Qt.PointingHandCursor; onClicked: function(m) { if (m.button === Qt.RightButton) backend.cycleScale(1); else backend.cycleRootNote(1) } }
                }
                Rectangle {
                    Layout.preferredWidth: 44; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: "#1f1f28"; border.width: 1; border.color: theme.accent
                    Text { anchors.centerIn: parent; text: (backend.revision, backend.chainAB ? "A+B" : (backend.activeBank === 0 ? "A" : "B")); color: theme.accent; font.pixelSize: 11; font.weight: Font.Black }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cyclePatternMode() }
                }
            }

            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true
                color: "#141418"; radius: theme.radius; border.width: 1; border.color: "#282832"; clip: true

                ListView {
                    anchors.fill: parent; anchors.margins: 6; spacing: 5; model: backend.instruments; clip: true
                    delegate: Rectangle {
                        id: microRow
                        required property var modelData
                        readonly property real volVal: (backend.mixTick, backend.instrumentVolume(modelData.index))
                        readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                        readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                        readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                        readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                        readonly property int routeMode: (backend.mixTick, backend.instrumentRouteMode(modelData.index))
                        readonly property bool isFocused: (backend.metaTick, backend.instrumentFocused(modelData.index))
                        width: ListView.view.width; height: 36; radius: Math.min(4, theme.radius)
                        color: isFocused ? "#252532" : "#1c1c24"
                        border.width: isFocused ? 2 : 1; border.color: isFocused ? modelData.accentColor : "#2e2e3a"

                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 5
                            Rectangle { width: 5; height: 20; radius: 2; color: microRow.modelData.accentColor; opacity: microRow.isAudible ? 1.0 : 0.3 }
                            Item {
                                Layout.fillWidth: true; Layout.preferredHeight: 24
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter; width: parent.width; spacing: 2
                                    Text { width: parent.width; text: microRow.modelData.instanceLabel; color: microRow.isAudible ? "#f2f2f8" : "#6c6c7c"; font.pixelSize: 12; font.weight: Font.Black; elide: Text.ElideRight }
                                    Rectangle {
                                        width: parent.width; height: 3; radius: 1; color: "#111116"
                                        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width * microRow.peakVal; color: microRow.modelData.accentColor }
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.focusInstrument(microRow.modelData.index)
                                    onDoubleClicked: backend.zoomInstrument(microRow.modelData.index)
                                    onWheel: function(w) {
                                        var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                        d = Math.max(-0.08, Math.min(0.08, d))
                                        backend.setInstrumentVolume(microRow.modelData.index, microRow.volVal + d)
                                        w.accepted = true
                                    }
                                }
                            }
                            Rectangle {
                                width: 34; height: 20; radius: 3; color: "#22222e"; border.width: 1; border.color: win.routeColor(microRow.routeMode)
                                Text { anchors.centerIn: parent; text: (backend.mixTick, backend.instrumentRouteLabel(microRow.modelData.index)); color: microRow.routeMode === 0 ? "#a0a0b4" : win.routeColor(microRow.routeMode); font.pixelSize: 8; font.weight: Font.Black }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleInstrumentRouteMode(microRow.modelData.index) }
                            }
                            Rectangle {
                                width: 20; height: 20; radius: 3; color: microRow.isMuted ? "#E53935" : "#252530"
                                Text { anchors.centerIn: parent; text: "M"; color: microRow.isMuted ? "#fff" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; onClicked: backend.toggleInstrumentMute(microRow.modelData.index) }
                            }
                            Rectangle {
                                width: 20; height: 20; radius: 3; color: microRow.isSolo ? "#FDD835" : "#252530"
                                Text { anchors.centerIn: parent; text: "S"; color: microRow.isSolo ? "#111" : "#9090a0"; font.pixelSize: 10; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; onClicked: backend.toggleInstrumentSolo(microRow.modelData.index) }
                            }
                        }
                    }
                }
                Text { anchors.centerIn: parent; width: parent.width - 16; visible: backend.instrumentCount === 0; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; text: qsTr("No instruments linked"); color: "#7c7c8e"; font.pixelSize: 11 }
            }

            // Compact Bus A (Tape) & Bus B (Chorus) quick M/S strips.
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: false
                Layout.preferredHeight: 30; Layout.minimumHeight: 30; Layout.maximumHeight: 30
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: "#1d1914"; border.width: 1; border.color: "#FF9100"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 5; spacing: 4
                        Text { Layout.fillWidth: true; text: qsTr("TAPE"); color: backend.tapeAudible ? "#FF9100" : "#6c6c7c"; font.pixelSize: 10; font.weight: Font.Black }
                        Rectangle { width: 18; height: 18; radius: 3; color: backend.tapeMuted ? "#E53935" : "#2a231c"; Text { anchors.centerIn: parent; text: "M"; color: backend.tapeMuted ? "#fff" : "#b89c78"; font.pixelSize: 9; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleTapeMute() } }
                        Rectangle { width: 18; height: 18; radius: 3; color: backend.tapeSolo ? "#FDD835" : "#2a231c"; Text { anchors.centerIn: parent; text: "S"; color: backend.tapeSolo ? "#111" : "#b89c78"; font.pixelSize: 9; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleTapeSolo() } }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: "#1b1724"; border.width: 1; border.color: "#BB86FC"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 5; spacing: 4
                        Text { Layout.fillWidth: true; text: qsTr("CHOR"); color: backend.chorusAudible ? "#BB86FC" : "#6c6c7c"; font.pixelSize: 10; font.weight: Font.Black }
                        Rectangle { width: 18; height: 18; radius: 3; color: backend.chorusMuted ? "#E53935" : "#251f33"; Text { anchors.centerIn: parent; text: "M"; color: backend.chorusMuted ? "#fff" : "#a898c8"; font.pixelSize: 9; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleChorusMute() } }
                        Rectangle { width: 18; height: 18; radius: 3; color: backend.chorusSolo ? "#FDD835" : "#251f33"; Text { anchors.centerIn: parent; text: "S"; color: backend.chorusSolo ? "#111" : "#a898c8"; font.pixelSize: 9; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleChorusSolo() } }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: false
                Layout.preferredHeight: 28; Layout.minimumHeight: 28; Layout.maximumHeight: 28
                spacing: 6
                Repeater {
                    model: backend.availableLaunchers
                    Rectangle {
                        required property var modelData
                        Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(4, theme.radius); color: "#1c1c24"; border.width: 1; border.color: "#323240"
                        Text { anchors.centerIn: parent; text: "+" + modelData.appId.toUpperCase(); color: modelData.accentColor; font.pixelSize: 11; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.launchInstrument(modelData.appId) }
                    }
                }
            }
        }

        // =====================================================================
        // TIERS: FULL & MEDIUM (Full Studio Console + FX Busses / Half-Tile)
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.tier === "full" ? 14 : 10
            spacing: win.tier === "full" ? 10 : 8
            visible: win.tier === "full" || win.tier === "medium"

            // Master Transport & Global Settings Header.
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: false
                Layout.preferredHeight: win.tier === "full" ? 94 : 74
                Layout.maximumHeight: win.tier === "full" ? 94 : 74
                color: "#151519"; radius: theme.radius; border.width: 1; border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2; height: 3
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#E53935" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#FF9100" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#BB86FC" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12; anchors.topMargin: 6; anchors.bottomMargin: 9
                    spacing: win.tier === "full" ? 10 : 8

                    ColumnLayout {
                        Layout.fillWidth: false; Layout.preferredWidth: win.tier === "full" ? 186 : 118
                        spacing: 4
                        RowLayout {
                            spacing: 7
                            Rectangle {
                                width: 48; height: 22; radius: Math.min(4, theme.radius); color: theme.accent
                                Text { anchors.centerIn: parent; text: "RACK"; color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Black }
                            }
                            Text { Layout.fillWidth: true; visible: win.tier === "full"; text: qsTr("Studio Hub"); color: "#00E5FF"; font.pixelSize: 15; font.weight: Font.Bold; elide: Text.ElideRight }
                        }
                        RowLayout {
                            spacing: 6
                            Rectangle { width: 7; height: 7; radius: 4; color: (backend.dbusActive || backend.instrumentCount > 0) ? "#39FF14" : "#E53935" }
                            Text { Layout.fillWidth: true; text: (translator.language, backend.revision, qsTr("%n instruments", "", backend.instrumentCount)); color: "#9898aa"; font.pixelSize: 11; elide: Text.ElideRight }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: false; spacing: 8
                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 90 : 74; Layout.preferredHeight: win.tier === "full" ? 58 : 48
                            radius: theme.radius; color: backend.playing ? "#2a1818" : "#1f1f27"; border.width: 2; border.color: backend.playing ? "#E53935" : theme.accent
                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 2
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter; spacing: 5
                                    Rectangle { width: 8; height: 8; radius: 4; color: backend.playing ? "#ff3b30" : "#442222" }
                                    Text { text: backend.playing ? qsTr("STOP") : qsTr("START"); color: "#fff"; font.pixelSize: 13; font.weight: Font.Black }
                                }
                                Text { Layout.alignment: Qt.AlignHCenter; visible: win.tier === "full"; text: "Space"; color: "#8a8a98"; font.pixelSize: 10 }
                            }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                        }

                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 100 : 86; Layout.preferredHeight: win.tier === "full" ? 58 : 48
                            radius: theme.radius; color: "#09090b"; border.width: 1; border.color: "#2c2c36"
                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 2
                                Text { Layout.alignment: Qt.AlignHCenter; text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 1)); color: "#ff453a"; font.pixelSize: win.tier === "full" ? 20 : 16; font.family: "monospace"; font.weight: Font.Black }
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter; spacing: 8
                                    Text { text: "−"; color: "#888896"; font.pixelSize: 13; font.weight: Font.Bold; MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(-1.0) } }
                                    Text { text: qsTr("BPM"); color: "#7a7a88"; font.pixelSize: 10; font.weight: Font.Bold }
                                    Text { text: "+"; color: "#888896"; font.pixelSize: 13; font.weight: Font.Bold; MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(1.0) } }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: false; spacing: 2
                        RotaryKnob {
                            visible: win.tier === "full"; label: qsTr("Tempo"); value: (backend.revision, backend.bpm)
                            from: 40.0; to: 240.0; defaultValue: 124.0; capColor: "#FB8C00"
                            valueText: (translator.language, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            onMoved: function(v) { backend.setBpm(v) }
                        }
                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32; implicitWidth: win.tier === "full" ? 58 : 48; implicitHeight: win.tier === "full" ? 72 : 56
                            label: qsTr("Swing"); value: (backend.revision, backend.swing); from: 0.0; to: 0.75; defaultValue: 0.0; capColor: "#FDD835"
                            valueText: (translator.language, Number(backend.swing * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setSwing(v) }
                        }
                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32; implicitWidth: win.tier === "full" ? 58 : 48; implicitHeight: win.tier === "full" ? 72 : 56
                            label: qsTr("Master"); value: (backend.revision, backend.masterVolume); from: 0.0; to: 1.0; defaultValue: 0.85; capColor: theme.accent
                            valueText: (translator.language, Number(backend.masterVolume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterVolume(v) }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: false; spacing: 5
                        RowLayout {
                            spacing: 4
                            Rectangle {
                                Layout.preferredWidth: 36; Layout.preferredHeight: 26; radius: Math.min(4, theme.radius); color: "#1d1d24"; border.width: 1; border.color: "#00E5FF"
                                Text { anchors.centerIn: parent; text: (backend.revision, backend.rootNoteName); color: "#00E5FF"; font.pixelSize: 12; font.weight: Font.Black }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function(m) { backend.cycleRootNote(m.button === Qt.RightButton ? -1 : 1) } }
                            }
                            Rectangle {
                                Layout.preferredWidth: 76; Layout.preferredHeight: 26; radius: Math.min(4, theme.radius); color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                                Text { anchors.centerIn: parent; text: (translator.language, backend.revision, backend.scaleLabel); color: "#e4e4ee"; font.pixelSize: 11; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleScale(1) }
                            }
                        }
                        RowLayout {
                            spacing: 4
                            Repeater {
                                model: [{ label: "A", bank: 0, chain: false }, { label: "B", bank: 1, chain: false }, { label: "A+B", bank: 0, chain: true }]
                                Rectangle {
                                    required property var modelData
                                    width: modelData.chain ? 46 : 32; height: 24; radius: Math.min(4, theme.radius)
                                    readonly property bool active: (backend.revision, modelData.chain ? backend.chainAB : (!backend.chainAB && backend.activeBank === modelData.bank))
                                    color: active ? theme.accent : "#202028"; border.width: 1; border.color: active ? theme.accent : "#343440"
                                    Text { anchors.centerIn: parent; text: parent.modelData.label; color: parent.active ? theme.accentForeground : "#d0d0dc"; font.pixelSize: 11; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { if (parent.modelData.chain) backend.setChainAB(true); else backend.setPatternBank(parent.modelData.bank) } }
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    RowLayout {
                        visible: win.tier === "full"; Layout.fillWidth: false; spacing: 6
                        Repeater {
                            model: [
                                { text: qsTr("Open"), action: "open", accent: false },
                                { text: qsTr("Save"), action: "save", accent: false },
                                { text: qsTr("Mix WAV"), action: "export", accent: true },
                                { text: "?", action: "help", accent: false }
                            ]
                            Rectangle {
                                id: hdrBtn; required property var modelData
                                Layout.preferredHeight: 34; Layout.preferredWidth: modelData.action === "help" ? 32 : Math.max(54, hdrLbl.implicitWidth + 18)
                                radius: theme.radius; color: modelData.accent ? theme.accent : "#202028"; border.width: 1; border.color: modelData.accent ? theme.accent : "#343442"
                                Text { id: hdrLbl; anchors.centerIn: parent; text: hdrBtn.modelData.text; color: hdrBtn.modelData.accent ? theme.accentForeground : "#e4e4ee"; font.pixelSize: 12; font.weight: Font.Bold }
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

            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 30
                visible: backend.hubError.length > 0; radius: theme.radius; color: "#331c1c"; border.width: 1; border.color: "#E53935"
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 12; text: backend.hubError; color: "#ff9f9a"; font.pixelSize: 12 }
            }

            // Master 16-Step Sync Clock & Bar Progress Strip.
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 34; Layout.maximumHeight: 34
                color: "#151519"; radius: theme.radius; border.width: 1; border.color: "#282832"
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                    Text {
                        Layout.preferredWidth: 72
                        text: (translator.language, backend.playing ? qsTr("BAR %1 · %2").arg(backend.currentBar).arg(backend.playingBank === 0 ? "A" : "B") : qsTr("CLOCK"))
                        color: backend.playing ? theme.accent : "#88889a"; font.pixelSize: 11; font.family: "monospace"; font.weight: Font.Black
                    }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 4
                        Repeater {
                            model: 16
                            Rectangle {
                                required property int index
                                Layout.fillWidth: true; Layout.preferredHeight: 15; radius: Math.min(3, theme.radius)
                                readonly property bool active: backend.playing && backend.currentStep === index
                                color: active ? win.stepGroupColor(index) : (index % 4 === 0 ? "#242430" : "#1b1b24")
                                border.width: 1; border.color: active ? "#ffffff" : "#2d2d3a"
                                Text { visible: win.tier === "full" && (index % 4 === 0); anchors.centerIn: parent; text: (index / 4) + 1; color: parent.active ? "#111114" : "#6c6c7e"; font.pixelSize: 9; font.weight: Font.Black }
                            }
                        }
                    }
                    Rectangle {
                        Layout.preferredWidth: 92; Layout.preferredHeight: 10; radius: 2; color: "#111116"; border.width: 1; border.color: "#2e2e3a"
                        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: Math.max(0, Math.min(parent.width - 2, (parent.width - 2) * backend.masterPeak)); radius: 1; color: backend.masterPeak > 0.85 ? "#E53935" : (backend.masterPeak > 0.6 ? "#FDD835" : theme.accent) }
                    }
                }
            }

            // =================================================================
            // FULL TIER MAIN AREA: Left = Instrument Mixer Strips | Right = FX Bus Rack
            // =================================================================
            RowLayout {
                visible: win.tier === "full"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                // Connected Instruments Mixer Console.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: "#141418"
                    radius: theme.radius
                    border.width: 1; border.color: "#282832"
                    clip: true

                    // Empty patchbay prompt when no instruments connected yet.
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 32, 480)
                        spacing: 14
                        visible: backend.instrumentCount === 0

                        Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: qsTr("Modular Rack Ready"); color: "#f4f4fa"; font.pixelSize: 20; font.weight: Font.Black }
                        Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; text: qsTr("Launch any Omarchy instrument from the launcher or below. It auto-connects on D-Bus, locks to this master clock, and routes into Tape Delay & BBD Chorus busses."); color: "#9898aa"; font.pixelSize: 12 }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter; spacing: 8
                            Repeater {
                                model: backend.availableLaunchers
                                Rectangle {
                                    required property var modelData
                                    width: 130; height: 48; radius: theme.radius; color: "#1c1c25"; border.width: 2; border.color: modelData.accentColor
                                    ColumnLayout {
                                        anchors.centerIn: parent; spacing: 2
                                        Text { Layout.alignment: Qt.AlignHCenter; text: "+ " + modelData.displayName; color: "#fff"; font.pixelSize: 12; font.weight: Font.Black }
                                        Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Tile & auto-link"); color: modelData.accentColor; font.pixelSize: 10 }
                                    }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.launchInstrument(modelData.appId) }
                                }
                            }
                            Rectangle {
                                width: 142; height: 48; radius: theme.radius; color: theme.accent
                                ColumnLayout {
                                    anchors.centerIn: parent; spacing: 2
                                    Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Launch 808 + 303"); color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Black }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Instant tiled jam"); color: theme.accentForeground; opacity: 0.78; font.pixelSize: 10 }
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.launchJamPair() }
                            }
                        }
                    }

                    // Instrument Vertical Channel Strips with Send A (Tape), Send B (Chorus), and Direct Route!
                    Flickable {
                        anchors.fill: parent; anchors.margins: 10
                        visible: backend.instrumentCount > 0
                        contentWidth: Math.max(width, fullMixerRow.implicitWidth)
                        contentHeight: height
                        interactive: fullMixerRow.implicitWidth > width
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: fullMixerRow
                            height: parent.height
                            spacing: 10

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
                                    readonly property int routeMode: (backend.mixTick, backend.instrumentRouteMode(modelData.index))
                                    readonly property string routeLbl: (backend.mixTick, backend.instrumentRouteLabel(modelData.index))
                                    readonly property real sendT: (backend.mixTick, backend.instrumentSendTape(modelData.index))
                                    readonly property real sendC: (backend.mixTick, backend.instrumentSendChorus(modelData.index))
                                    readonly property bool isFocused: (backend.metaTick, backend.instrumentFocused(modelData.index))
                                    readonly property bool isFullscreen: (backend.metaTick, backend.instrumentFullscreen(modelData.index))
                                    readonly property string presetTxt: (backend.metaTick, backend.instrumentPreset(modelData.index))
                                    readonly property string tileBadgeTxt: (backend.metaTick, backend.instrumentTileBadge(modelData.index))
                                    readonly property bool selected: backend.selectedInstrument === modelData.index

                                    width: 222
                                    height: fullMixerRow.height
                                    radius: theme.radius
                                    color: isFocused ? "#20202b" : "#191921"
                                    border.width: (selected || isFocused) ? 2 : 1
                                    border.color: isFocused ? modelData.accentColor : (selected ? theme.accent : "#2c2c38")

                                    Rectangle {
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 1
                                        height: 4; color: stripCard.modelData.accentColor; opacity: stripCard.isAudible ? 1.0 : 0.25
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent; anchors.margins: 10; anchors.topMargin: 12; spacing: 7

                                        // Header: Badge, Label, Workspace·Tile Badge.
                                        Item {
                                            Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 32
                                            RowLayout {
                                                anchors.fill: parent; spacing: 7
                                                Rectangle {
                                                    width: 38; height: 26; radius: Math.min(4, theme.radius); color: stripCard.modelData.accentColor
                                                    Text { anchors.centerIn: parent; text: stripCard.modelData.appId.toUpperCase(); color: "#111114"; font.pixelSize: 11; font.weight: Font.Black }
                                                }
                                                ColumnLayout {
                                                    Layout.fillWidth: true; spacing: 1
                                                    Text { Layout.fillWidth: true; text: stripCard.modelData.instanceLabel; color: "#f4f4fa"; font.pixelSize: 13; font.weight: Font.Black; elide: Text.ElideRight }
                                                    Text { Layout.fillWidth: true; text: stripCard.presetTxt.length > 0 ? stripCard.presetTxt : stripCard.modelData.kind; color: "#8e8ea2"; font.pixelSize: 10; elide: Text.ElideRight }
                                                }
                                                Rectangle {
                                                    visible: stripCard.tileBadgeTxt.length > 0
                                                    width: tileBadgeLbl.implicitWidth + 10; height: 20; radius: Math.min(3, theme.radius)
                                                    color: stripCard.isFullscreen ? theme.accent : "#242430"
                                                    border.width: 1; border.color: stripCard.isFocused ? stripCard.modelData.accentColor : "#363646"
                                                    Text {
                                                        id: tileBadgeLbl; anchors.centerIn: parent
                                                        text: stripCard.tileBadgeTxt
                                                        color: stripCard.isFullscreen ? theme.accentForeground : "#c8c8d8"
                                                        font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Black
                                                    }
                                                }
                                            }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.selectInstrument(stripCard.modelData.index); onDoubleClicked: backend.focusInstrument(stripCard.modelData.index) }
                                        }

                                        // Direct Bus Output Routing Selector (MAIN / TAPE / CHOR / BOTH).
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 24
                                            radius: Math.min(4, theme.radius)
                                            color: stripCard.routeMode === 0 ? "#1f1f2a" : "#25202a"
                                            border.width: 1; border.color: win.routeColor(stripCard.routeMode)
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                                Text { text: qsTr("OUT"); color: "#88889c"; font.pixelSize: 9; font.weight: Font.Bold }
                                                Item { Layout.fillWidth: true }
                                                Text {
                                                    text: stripCard.routeLbl + " ▸"
                                                    color: stripCard.routeMode === 0 ? "#e4e4f2" : win.routeColor(stripCard.routeMode)
                                                    font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Black
                                                }
                                            }
                                            MouseArea {
                                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cycleInstrumentRouteMode(stripCard.modelData.index)
                                            }
                                        }

                                        // Dual Aux Send Knobs: Send A (Tape Delay) & Send B (Chorus).
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 68
                                            radius: Math.min(4, theme.radius); color: "#14141b"; border.width: 1; border.color: "#262634"
                                            RowLayout {
                                                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 4
                                                RotaryKnob {
                                                    Layout.fillWidth: true; knobSize: 32; implicitWidth: 68; implicitHeight: 58
                                                    label: (stripCard.routeMode === 1 || stripCard.routeMode === 3) ? qsTr("Tape DIR") : qsTr("Tape")
                                                    value: (stripCard.routeMode === 1 || stripCard.routeMode === 3) ? 1.0 : stripCard.sendT
                                                    defaultValue: 0.0; capColor: "#FF9100"
                                                    valueText: (stripCard.routeMode === 1 || stripCard.routeMode === 3)
                                                               ? qsTr("DIRECT")
                                                               : (translator.language, Number(stripCard.sendT * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                                                    onMoved: function(v) { backend.setInstrumentSendTape(stripCard.modelData.index, v) }
                                                }
                                                RotaryKnob {
                                                    Layout.fillWidth: true; knobSize: 32; implicitWidth: 68; implicitHeight: 58
                                                    label: (stripCard.routeMode === 2 || stripCard.routeMode === 3) ? qsTr("Chor DIR") : qsTr("Chorus")
                                                    value: (stripCard.routeMode === 2 || stripCard.routeMode === 3) ? 1.0 : stripCard.sendC
                                                    defaultValue: 0.0; capColor: "#BB86FC"
                                                    valueText: (stripCard.routeMode === 2 || stripCard.routeMode === 3)
                                                               ? qsTr("DIRECT")
                                                               : (translator.language, Number(stripCard.sendC * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                                                    onMoved: function(v) { backend.setInstrumentSendChorus(stripCard.modelData.index, v) }
                                                }
                                            }
                                        }

                                        // Tall Vertical Volume Fader + 14-Segment Stereo Peak VU Meter.
                                        RowLayout {
                                            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
                                            Item {
                                                id: faderTrack
                                                Layout.fillWidth: true; Layout.fillHeight: true
                                                readonly property real capH: 18
                                                Rectangle {
                                                    anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.top; anchors.bottom: parent.bottom
                                                    anchors.topMargin: faderTrack.capH * 0.5; anchors.bottomMargin: faderTrack.capH * 0.5
                                                    width: 10; radius: 3; color: "#0e0e13"; border.width: 1
                                                    border.color: (faderMouse.pressed || faderMouse.containsMouse) ? stripCard.modelData.accentColor : "#2c2c38"
                                                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 1; height: Math.max(0, (parent.height - 2) * stripCard.volVal); radius: 2; color: stripCard.modelData.accentColor; opacity: stripCard.isAudible ? 0.85 : 0.3 }
                                                }
                                                Rectangle {
                                                    anchors.horizontalCenter: parent.horizontalCenter
                                                    y: Math.max(0, Math.min(parent.height - height, (1.0 - stripCard.volVal) * (parent.height - height)))
                                                    width: 40; height: faderTrack.capH; radius: Math.min(3, theme.radius)
                                                    color: faderMouse.pressed ? "#3a3a4c" : (faderMouse.containsMouse ? "#323242" : "#2c2c38")
                                                    border.width: 2; border.color: (faderMouse.pressed || faderMouse.containsMouse) ? "#ffffff" : stripCard.modelData.accentColor
                                                    Rectangle { anchors.centerIn: parent; width: 22; height: 2; color: "#ffffff" }
                                                }
                                                MouseArea {
                                                    id: faderMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.SizeVerCursor
                                                    preventStealing: true
                                                    function updateFromY(my) {
                                                        var travel = Math.max(1.0, faderTrack.height - faderTrack.capH)
                                                        var norm = 1.0 - Math.max(0.0, Math.min(1.0, (my - faderTrack.capH * 0.5) / travel))
                                                        backend.setInstrumentVolume(stripCard.modelData.index, norm)
                                                    }
                                                    onPressed: function(m) { backend.selectInstrument(stripCard.modelData.index); updateFromY(m.y) }
                                                    onPositionChanged: function(m) { if (pressed) updateFromY(m.y) }
                                                    onDoubleClicked: backend.setInstrumentVolume(stripCard.modelData.index, 0.85)
                                                    onWheel: function(wheel) {
                                                        var d = 0.0
                                                        if (wheel.pixelDelta.y !== 0) d = -wheel.pixelDelta.y / 320.0
                                                        else if (wheel.angleDelta.y !== 0) d = -wheel.angleDelta.y / 2400.0
                                                        d = Math.max(-0.08, Math.min(0.08, d))
                                                        backend.setInstrumentVolume(stripCard.modelData.index, stripCard.volVal + d)
                                                        wheel.accepted = true
                                                    }
                                                }
                                            }
                                            Column {
                                                Layout.preferredWidth: 24; Layout.fillHeight: true; spacing: 2
                                                Repeater {
                                                    model: 12
                                                    Rectangle {
                                                        required property int index
                                                        readonly property real threshold: (11 - index) / 12.0
                                                        readonly property bool lit: stripCard.peakVal > threshold
                                                        width: 24; height: Math.max(4, (parent.height - 11 * 2) / 12); radius: 1
                                                        color: lit ? (index < 2 ? "#E53935" : (index < 4 ? "#FDD835" : stripCard.modelData.accentColor)) : "#1e1e28"
                                                    }
                                                }
                                            }
                                        }

                                        Text { Layout.alignment: Qt.AlignHCenter; text: (translator.language, Number(stripCard.volVal * 100).toLocaleString(Qt.locale(), 'f', 0) + "%"); color: "#c8c8d8"; font.pixelSize: 11; font.family: "monospace"; font.weight: Font.Bold }

                                        RowLayout {
                                            Layout.fillWidth: true; Layout.fillHeight: false; spacing: 5
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 26; radius: Math.min(4, theme.radius)
                                                color: stripCard.isMuted ? "#E53935" : "#242430"; border.width: 1; border.color: stripCard.isMuted ? "#ff6961" : "#343444"
                                                Text { anchors.centerIn: parent; text: qsTr("MUTE"); color: stripCard.isMuted ? "#fff" : "#b8b8c8"; font.pixelSize: 10; font.weight: Font.Black }
                                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentMute(stripCard.modelData.index) }
                                            }
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 26; radius: Math.min(4, theme.radius)
                                                color: stripCard.isSolo ? "#FDD835" : "#242430"; border.width: 1; border.color: stripCard.isSolo ? "#fff176" : "#343444"
                                                Text { anchors.centerIn: parent; text: qsTr("SOLO"); color: stripCard.isSolo ? "#111" : "#b8b8c8"; font.pixelSize: 10; font.weight: Font.Black }
                                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentSolo(stripCard.modelData.index) }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true; Layout.fillHeight: false; spacing: 5
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 24; radius: Math.min(4, theme.radius); color: "#1e1e28"; border.width: 1; border.color: "#323242"
                                                Text { anchors.centerIn: parent; text: qsTr("Focus"); color: "#d4d4e4"; font.pixelSize: 10; font.weight: Font.DemiBold }
                                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.focusInstrument(stripCard.modelData.index) }
                                            }
                                            Rectangle {
                                                Layout.fillWidth: true; Layout.preferredHeight: 24; radius: Math.min(4, theme.radius)
                                                color: stripCard.isFullscreen ? theme.accent : "#1e1e28"; border.width: 1; border.color: stripCard.isFullscreen ? theme.accent : "#323242"
                                                Text { anchors.centerIn: parent; text: qsTr("Zoom ⛶"); color: stripCard.isFullscreen ? theme.accentForeground : "#d4d4e4"; font.pixelSize: 10; font.weight: Font.DemiBold }
                                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.zoomInstrument(stripCard.modelData.index) }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // =============================================================
                // FX BUSSES RACK (BUS A: TAPE DELAY + BUS B: ANALOG BBD CHORUS)
                // =============================================================
                ColumnLayout {
                    Layout.fillWidth: false
                    Layout.preferredWidth: 386
                    Layout.minimumWidth: 360
                    Layout.maximumWidth: 410
                    Layout.fillHeight: true
                    spacing: 10

                    // BUS A — TAPE DELAY MODULE (Space Echo inspired).
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 58
                        color: "#15151a"
                        radius: theme.radius
                        border.width: 1; border.color: backend.tapeSolo ? "#FDD835" : "#382c20"

                        Rectangle {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 1
                            height: 3; color: "#FF9100"; opacity: backend.tapeAudible ? 1.0 : 0.25
                        }

                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; anchors.topMargin: 12; spacing: 6

                            // Bus A Header: Badge, Sync Division, Meter, M/S.
                            RowLayout {
                                Layout.fillWidth: true; Layout.fillHeight: false; spacing: 6

                                Rectangle {
                                    width: 44; height: 22; radius: Math.min(4, theme.radius); color: "#FF9100"
                                    Text { anchors.centerIn: parent; text: "BUS A"; color: "#111114"; font.pixelSize: 10; font.weight: Font.Black }
                                }
                                Text {
                                    Layout.fillWidth: true; text: qsTr("Tape Delay"); color: "#f4f4fa"; font.pixelSize: 13; font.weight: Font.Black; elide: Text.ElideRight
                                }
                                Rectangle {
                                    width: 58; height: 22; radius: Math.min(4, theme.radius); color: "#211c17"; border.width: 1; border.color: "#FF9100"
                                    Text { anchors.centerIn: parent; text: backend.tapeSyncLabel + " ▸"; color: "#FF9100"; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Black }
                                    MouseArea {
                                        anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; cursorShape: Qt.PointingHandCursor
                                        onClicked: function(m) { backend.cycleTapeSyncDivision(m.button === Qt.RightButton ? -1 : 1) }
                                    }
                                }
                                Rectangle {
                                    width: 48; height: 8; radius: 2; color: "#111116"; border.width: 1; border.color: "#32281e"
                                    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: (parent.width - 2) * backend.tapePeak; color: "#FF9100" }
                                }
                                Rectangle {
                                    width: 22; height: 22; radius: Math.min(3, theme.radius); color: backend.tapeMuted ? "#E53935" : "#252220"
                                    Text { anchors.centerIn: parent; text: "M"; color: backend.tapeMuted ? "#fff" : "#b8a088"; font.pixelSize: 10; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleTapeMute() }
                                }
                                Rectangle {
                                    width: 22; height: 22; radius: Math.min(3, theme.radius); color: backend.tapeSolo ? "#FDD835" : "#252220"
                                    Text { anchors.centerIn: parent; text: "S"; color: backend.tapeSolo ? "#111" : "#b8a088"; font.pixelSize: 10; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleTapeSolo() }
                                }
                            }

                            // 2x4 Grid of Tape Delay Knobs.
                            GridLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                columns: 4; rowSpacing: 2; columnSpacing: 2

                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Time"); value: backend.tapeTimeMs; from: 40.0; to: 1200.0; defaultValue: 350.0; capColor: "#FF9100"
                                    valueText: Math.round(backend.tapeTimeMs) + "ms"
                                    onMoved: function(v) { backend.setTapeTimeMs(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Feedb"); value: backend.tapeFeedback; from: 0.0; to: 1.15; defaultValue: 0.52; capColor: "#E53935"
                                    valueText: Math.round(backend.tapeFeedback * 100) + "%"
                                    onMoved: function(v) { backend.setTapeFeedback(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Wow"); value: backend.tapeWow; defaultValue: 0.28; capColor: "#FDD835"
                                    valueText: Math.round(backend.tapeWow * 100) + "%"
                                    onMoved: function(v) { backend.setTapeWow(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Tone"); value: backend.tapeTone; defaultValue: 0.58; capColor: "#F5F5F5"
                                    valueText: Math.round(backend.tapeTone * 100) + "%"
                                    onMoved: function(v) { backend.setTapeTone(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Drive"); value: backend.tapeDrive; defaultValue: 0.35; capColor: "#FF5252"
                                    valueText: Math.round(backend.tapeDrive * 100) + "%"
                                    onMoved: function(v) { backend.setTapeDrive(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Spread"); value: backend.tapeSpread; defaultValue: 0.65; capColor: "#00E5FF"
                                    valueText: Math.round(backend.tapeSpread * 100) + "%"
                                    onMoved: function(v) { backend.setTapeSpread(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("→Chor"); value: backend.tapeSendToChorus; defaultValue: 0.20; capColor: "#BB86FC"
                                    valueText: Math.round(backend.tapeSendToChorus * 100) + "%"
                                    onMoved: function(v) { backend.setTapeSendToChorus(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 64; implicitHeight: 62
                                    label: qsTr("Return"); value: backend.tapeReturnLevel; defaultValue: 0.80; capColor: theme.accent
                                    valueText: Math.round(backend.tapeReturnLevel * 100) + "%"
                                    onMoved: function(v) { backend.setTapeReturnLevel(v) }
                                }
                            }
                        }
                    }

                    // BUS B — ANALOG BBD CHORUS MODULE (Juno-60 inspired).
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 42
                        color: "#15151a"
                        radius: theme.radius
                        border.width: 1; border.color: backend.chorusSolo ? "#FDD835" : "#2f2442"

                        Rectangle {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 1
                            height: 3; color: "#BB86FC"; opacity: backend.chorusAudible ? 1.0 : 0.25
                        }

                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; anchors.topMargin: 12; spacing: 6

                            RowLayout {
                                Layout.fillWidth: true; Layout.fillHeight: false; spacing: 6
                                Rectangle {
                                    width: 44; height: 22; radius: Math.min(4, theme.radius); color: "#BB86FC"
                                    Text { anchors.centerIn: parent; text: "BUS B"; color: "#111114"; font.pixelSize: 10; font.weight: Font.Black }
                                }
                                Text {
                                    Layout.fillWidth: true; text: qsTr("BBD Chorus"); color: "#f4f4fa"; font.pixelSize: 13; font.weight: Font.Black; elide: Text.ElideRight
                                }
                                // Classic Juno Chorus Mode buttons: I / II / I+II.
                                Row {
                                    spacing: 3
                                    Repeater {
                                        model: [{ label: "I", id: 0 }, { label: "II", id: 1 }, { label: "I+II", id: 2 }]
                                        Rectangle {
                                            required property var modelData
                                            width: modelData.id === 2 ? 32 : 22; height: 22; radius: Math.min(3, theme.radius)
                                            readonly property bool active: backend.chorusMode === modelData.id
                                            color: active ? "#BB86FC" : "#221e2e"; border.width: 1; border.color: active ? "#d6b4ff" : "#3a324e"
                                            Text { anchors.centerIn: parent; text: parent.modelData.label; color: parent.active ? "#111114" : "#b8a8d8"; font.pixelSize: 9; font.weight: Font.Black }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.setChorusMode(parent.modelData.id) }
                                        }
                                    }
                                }
                                Rectangle {
                                    width: 42; height: 8; radius: 2; color: "#111116"; border.width: 1; border.color: "#2e2440"
                                    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: (parent.width - 2) * backend.chorusPeak; color: "#BB86FC" }
                                }
                                Rectangle {
                                    width: 22; height: 22; radius: Math.min(3, theme.radius); color: backend.chorusMuted ? "#E53935" : "#242030"
                                    Text { anchors.centerIn: parent; text: "M"; color: backend.chorusMuted ? "#fff" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleChorusMute() }
                                }
                                Rectangle {
                                    width: 22; height: 22; radius: Math.min(3, theme.radius); color: backend.chorusSolo ? "#FDD835" : "#242030"
                                    Text { anchors.centerIn: parent; text: "S"; color: backend.chorusSolo ? "#111" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleChorusSolo() }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 2
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 62; implicitHeight: 62
                                    label: qsTr("Rate"); value: backend.chorusRate; defaultValue: 0.36; capColor: "#BB86FC"
                                    valueText: Math.round(backend.chorusRate * 100) + "%"
                                    onMoved: function(v) { backend.setChorusRate(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 62; implicitHeight: 62
                                    label: qsTr("Depth"); value: backend.chorusDepth; defaultValue: 0.58; capColor: "#00E5FF"
                                    valueText: Math.round(backend.chorusDepth * 100) + "%"
                                    onMoved: function(v) { backend.setChorusDepth(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 62; implicitHeight: 62
                                    label: qsTr("Width"); value: backend.chorusWidth; defaultValue: 0.85; capColor: "#39FF14"
                                    valueText: Math.round(backend.chorusWidth * 100) + "%"
                                    onMoved: function(v) { backend.setChorusWidth(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 62; implicitHeight: 62
                                    label: qsTr("Tone"); value: backend.chorusTone; defaultValue: 0.72; capColor: "#F5F5F5"
                                    valueText: Math.round(backend.chorusTone * 100) + "%"
                                    onMoved: function(v) { backend.setChorusTone(v) }
                                }
                                RotaryKnob {
                                    Layout.fillWidth: true; knobSize: 34; implicitWidth: 62; implicitHeight: 62
                                    label: qsTr("Return"); value: backend.chorusReturnLevel; defaultValue: 0.80; capColor: theme.accent
                                    valueText: Math.round(backend.chorusReturnLevel * 100) + "%"
                                    onMoved: function(v) { backend.setChorusReturnLevel(v) }
                                }
                            }
                        }
                    }
                }
            }

            // =================================================================
            // MEDIUM TIER MAIN AREA: Horizontal Channel Strips + Compact FX Bus Bar
            // =================================================================
            ColumnLayout {
                visible: win.tier === "medium"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    color: "#141418"; radius: theme.radius; border.width: 1; border.color: "#282832"; clip: true

                    Flickable {
                        anchors.fill: parent; anchors.margins: 8
                        visible: backend.instrumentCount > 0
                        contentWidth: width; contentHeight: mediumMixerCol.implicitHeight
                        interactive: contentHeight > height
                        clip: true; boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: mediumMixerCol; width: parent.width; spacing: 6
                            Repeater {
                                model: backend.instruments
                                Rectangle {
                                    id: medStrip; required property var modelData
                                    readonly property real volVal: (backend.mixTick, backend.instrumentVolume(modelData.index))
                                    readonly property real peakVal: (backend.meterTick, backend.instrumentPeak(modelData.index))
                                    readonly property bool isMuted: (backend.mixTick, backend.instrumentMuted(modelData.index))
                                    readonly property bool isSolo: (backend.mixTick, backend.instrumentSolo(modelData.index))
                                    readonly property bool isAudible: (backend.mixTick, backend.isInstrumentAudible(modelData.index))
                                    readonly property int routeMode: (backend.mixTick, backend.instrumentRouteMode(modelData.index))
                                    readonly property real sendT: (backend.mixTick, backend.instrumentSendTape(modelData.index))
                                    readonly property real sendC: (backend.mixTick, backend.instrumentSendChorus(modelData.index))
                                    readonly property bool isFocused: (backend.metaTick, backend.instrumentFocused(modelData.index))
                                    readonly property string presetTxt: (backend.metaTick, backend.instrumentPreset(modelData.index))
                                    width: mediumMixerCol.width; height: 54; radius: theme.radius
                                    color: isFocused ? "#232330" : "#1a1a22"
                                    border.width: isFocused ? 2 : 1; border.color: isFocused ? modelData.accentColor : "#2d2d3a"

                                    RowLayout {
                                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 7

                                        Rectangle {
                                            width: 38; height: 26; radius: Math.min(4, theme.radius); color: medStrip.modelData.accentColor
                                            Text { anchors.centerIn: parent; text: medStrip.modelData.appId.toUpperCase(); color: "#111114"; font.pixelSize: 11; font.weight: Font.Black }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.focusInstrument(medStrip.modelData.index) }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: false; Layout.preferredWidth: 100; Layout.maximumWidth: 116; spacing: 1
                                            Text { Layout.fillWidth: true; text: medStrip.modelData.instanceLabel; color: medStrip.isAudible ? "#f2f2f8" : "#6c6c7c"; font.pixelSize: 12; font.weight: Font.Black; elide: Text.ElideRight }
                                            Text { Layout.fillWidth: true; text: medStrip.presetTxt.length > 0 ? medStrip.presetTxt : medStrip.modelData.kind; color: "#8a8a9e"; font.pixelSize: 9; elide: Text.ElideRight }
                                        }

                                        // Direct route pill.
                                        Rectangle {
                                            width: 44; height: 24; radius: 3; color: "#21212c"; border.width: 1; border.color: win.routeColor(medStrip.routeMode)
                                            Text { anchors.centerIn: parent; text: (backend.mixTick, backend.instrumentRouteLabel(medStrip.modelData.index)); color: medStrip.routeMode === 0 ? "#c8c8da" : win.routeColor(medStrip.routeMode); font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Black }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleInstrumentRouteMode(medStrip.modelData.index) }
                                        }

                                        // Mini Tape & Chorus send bars.
                                        Column {
                                            Layout.fillWidth: false; Layout.preferredWidth: 58; spacing: 4
                                            Item {
                                                id: medSendT; width: 58; height: 11
                                                Rectangle { anchors.fill: parent; radius: 2; color: "#101016"; border.width: 1; border.color: (medSendTMouse.pressed || medSendTMouse.containsMouse) ? "#FF9100" : "#382c20" }
                                                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: (parent.width - 2) * ((medStrip.routeMode === 1 || medStrip.routeMode === 3) ? 1.0 : medStrip.sendT); color: "#FF9100" }
                                                MouseArea {
                                                    id: medSendTMouse
                                                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.SizeHorCursor; preventStealing: true
                                                    onPressed: function(m) { backend.setInstrumentSendTape(medStrip.modelData.index, Math.max(0, Math.min(1, m.x / medSendT.width))) }
                                                    onPositionChanged: function(m) { if (pressed) backend.setInstrumentSendTape(medStrip.modelData.index, Math.max(0, Math.min(1, m.x / medSendT.width))) }
                                                    onDoubleClicked: backend.setInstrumentSendTape(medStrip.modelData.index, 0.0)
                                                    onWheel: function(w) {
                                                        var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                                        d = Math.max(-0.08, Math.min(0.08, d))
                                                        backend.setInstrumentSendTape(medStrip.modelData.index, medStrip.sendT + d)
                                                        w.accepted = true
                                                    }
                                                }
                                            }
                                            Item {
                                                id: medSendC; width: 58; height: 11
                                                Rectangle { anchors.fill: parent; radius: 2; color: "#101016"; border.width: 1; border.color: (medSendCMouse.pressed || medSendCMouse.containsMouse) ? "#BB86FC" : "#302444" }
                                                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: (parent.width - 2) * ((medStrip.routeMode === 2 || medStrip.routeMode === 3) ? 1.0 : medStrip.sendC); color: "#BB86FC" }
                                                MouseArea {
                                                    id: medSendCMouse
                                                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.SizeHorCursor; preventStealing: true
                                                    onPressed: function(m) { backend.setInstrumentSendChorus(medStrip.modelData.index, Math.max(0, Math.min(1, m.x / medSendC.width))) }
                                                    onPositionChanged: function(m) { if (pressed) backend.setInstrumentSendChorus(medStrip.modelData.index, Math.max(0, Math.min(1, m.x / medSendC.width))) }
                                                    onDoubleClicked: backend.setInstrumentSendChorus(medStrip.modelData.index, 0.0)
                                                    onWheel: function(w) {
                                                        var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                                        d = Math.max(-0.08, Math.min(0.08, d))
                                                        backend.setInstrumentSendChorus(medStrip.modelData.index, medStrip.sendC + d)
                                                        w.accepted = true
                                                    }
                                                }
                                            }
                                        }

                                        Item {
                                            id: medFader; Layout.fillWidth: true; Layout.minimumWidth: 70; Layout.preferredHeight: 28
                                            readonly property real capW: 12
                                            Rectangle {
                                                anchors.verticalCenter: parent.verticalCenter
                                                anchors.left: parent.left; anchors.right: parent.right
                                                anchors.leftMargin: medFader.capW * 0.5; anchors.rightMargin: medFader.capW * 0.5
                                                height: 10; radius: 3; color: "#0e0e13"; border.width: 1
                                                border.color: (medFaderMouse.pressed || medFaderMouse.containsMouse) ? medStrip.modelData.accentColor : "#2c2c38"
                                                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: (parent.width - 2) * medStrip.volVal; radius: 2; color: medStrip.modelData.accentColor; opacity: medStrip.isAudible ? 0.55 : 0.2 }
                                                Rectangle { anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 1; height: 3; width: (parent.width - 2) * medStrip.peakVal; color: "#ffffff" }
                                            }
                                            Rectangle {
                                                anchors.verticalCenter: parent.verticalCenter
                                                x: Math.max(0, Math.min(parent.width - width, medStrip.volVal * (parent.width - width)))
                                                width: medFader.capW; height: 22; radius: 3
                                                color: medFaderMouse.pressed ? "#3a3a4c" : (medFaderMouse.containsMouse ? "#323242" : "#2c2c38")
                                                border.width: 2; border.color: (medFaderMouse.pressed || medFaderMouse.containsMouse) ? "#ffffff" : medStrip.modelData.accentColor
                                                Rectangle { anchors.centerIn: parent; width: 2; height: 12; color: "#ffffff" }
                                            }
                                            MouseArea {
                                                id: medFaderMouse
                                                anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.SizeHorCursor; preventStealing: true
                                                function setFromX(mx) {
                                                    var travel = Math.max(1.0, medFader.width - medFader.capW)
                                                    var norm = Math.max(0.0, Math.min(1.0, (mx - medFader.capW * 0.5) / travel))
                                                    backend.setInstrumentVolume(medStrip.modelData.index, norm)
                                                }
                                                onPressed: function(m) { backend.selectInstrument(medStrip.modelData.index); setFromX(m.x) }
                                                onPositionChanged: function(m) { if (pressed) setFromX(m.x) }
                                                onDoubleClicked: backend.setInstrumentVolume(medStrip.modelData.index, 0.85)
                                                onWheel: function(w) {
                                                    var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                                    d = Math.max(-0.08, Math.min(0.08, d))
                                                    backend.setInstrumentVolume(medStrip.modelData.index, medStrip.volVal + d)
                                                    w.accepted = true
                                                }
                                            }
                                        }

                                        Rectangle {
                                            width: 24; height: 24; radius: 3; color: medStrip.isMuted ? "#E53935" : "#252530"
                                            Text { anchors.centerIn: parent; text: "M"; color: medStrip.isMuted ? "#fff" : "#a0a0b0"; font.pixelSize: 10; font.weight: Font.Black }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentMute(medStrip.modelData.index) }
                                        }
                                        Rectangle {
                                            width: 24; height: 24; radius: 3; color: medStrip.isSolo ? "#FDD835" : "#252530"
                                            Text { anchors.centerIn: parent; text: "S"; color: medStrip.isSolo ? "#111" : "#a0a0b0"; font.pixelSize: 10; font.weight: Font.Black }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleInstrumentSolo(medStrip.modelData.index) }
                                        }
                                        Rectangle {
                                            width: 26; height: 24; radius: 3; color: "#22222c"; border.width: 1; border.color: "#363646"
                                            Text { anchors.centerIn: parent; text: "⛶"; color: "#e0e0ec"; font.pixelSize: 11 }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.zoomInstrument(medStrip.modelData.index) }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Text { anchors.centerIn: parent; visible: backend.instrumentCount === 0; text: qsTr("Launch 808 or 303 below to connect"); color: "#88889a"; font.pixelSize: 12 }
                }

                // Compact FX Bus Row (Medium Tier).
                RowLayout {
                    Layout.fillWidth: true; Layout.fillHeight: false
                    Layout.preferredHeight: 68; Layout.maximumHeight: 68
                    spacing: 8

                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; radius: theme.radius; color: "#171514"; border.width: 1; border.color: "#FF9100"
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                            Column {
                                spacing: 3
                                Text { text: qsTr("BUS A · TAPE"); color: "#FF9100"; font.pixelSize: 11; font.weight: Font.Black }
                                Rectangle {
                                    width: 52; height: 18; radius: 3; color: "#231d17"; border.width: 1; border.color: "#FF9100"
                                    Text { anchors.centerIn: parent; text: backend.tapeSyncLabel; color: "#FF9100"; font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleTapeSyncDivision(1) }
                                }
                            }
                            RotaryKnob { knobSize: 28; implicitWidth: 46; implicitHeight: 52; label: qsTr("Feedb"); value: backend.tapeFeedback; from: 0.0; to: 1.15; defaultValue: 0.52; capColor: "#E53935"; onMoved: function(v) { backend.setTapeFeedback(v) } }
                            RotaryKnob { knobSize: 28; implicitWidth: 46; implicitHeight: 52; label: qsTr("Ret"); value: backend.tapeReturnLevel; defaultValue: 0.80; capColor: "#FF9100"; onMoved: function(v) { backend.setTapeReturnLevel(v) } }
                            Item { Layout.fillWidth: true }
                            Rectangle { width: 22; height: 22; radius: 3; color: backend.tapeMuted ? "#E53935" : "#28221c"; Text { anchors.centerIn: parent; text: "M"; color: backend.tapeMuted ? "#fff" : "#c0a080"; font.pixelSize: 10; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleTapeMute() } }
                            Rectangle { width: 22; height: 22; radius: 3; color: backend.tapeSolo ? "#FDD835" : "#28221c"; Text { anchors.centerIn: parent; text: "S"; color: backend.tapeSolo ? "#111" : "#c0a080"; font.pixelSize: 10; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleTapeSolo() } }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true; radius: theme.radius; color: "#17151f"; border.width: 1; border.color: "#BB86FC"
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                            Column {
                                spacing: 3
                                Text { text: qsTr("BUS B · CHOR"); color: "#BB86FC"; font.pixelSize: 11; font.weight: Font.Black }
                                Rectangle {
                                    width: 44; height: 18; radius: 3; color: "#231e30"; border.width: 1; border.color: "#BB86FC"
                                    Text { anchors.centerIn: parent; text: backend.chorusModeLabel; color: "#BB86FC"; font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Black }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleChorusMode() }
                                }
                            }
                            RotaryKnob { knobSize: 28; implicitWidth: 46; implicitHeight: 52; label: qsTr("Depth"); value: backend.chorusDepth; defaultValue: 0.58; capColor: "#00E5FF"; onMoved: function(v) { backend.setChorusDepth(v) } }
                            RotaryKnob { knobSize: 28; implicitWidth: 46; implicitHeight: 52; label: qsTr("Ret"); value: backend.chorusReturnLevel; defaultValue: 0.80; capColor: "#BB86FC"; onMoved: function(v) { backend.setChorusReturnLevel(v) } }
                            Item { Layout.fillWidth: true }
                            Rectangle { width: 22; height: 22; radius: 3; color: backend.chorusMuted ? "#E53935" : "#251f33"; Text { anchors.centerIn: parent; text: "M"; color: backend.chorusMuted ? "#fff" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleChorusMute() } }
                            Rectangle { width: 22; height: 22; radius: 3; color: backend.chorusSolo ? "#FDD835" : "#251f33"; Text { anchors.centerIn: parent; text: "S"; color: backend.chorusSolo ? "#111" : "#a898c8"; font.pixelSize: 10; font.weight: Font.Bold } MouseArea { anchors.fill: parent; onClicked: backend.toggleChorusSolo() } }
                        }
                    }
                }
            }

            // Bottom Instrument Dock & Status Bar.
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 28
                spacing: 8

                Repeater {
                    model: backend.availableLaunchers
                    Rectangle {
                        required property var modelData
                        Layout.preferredHeight: 26; Layout.preferredWidth: Math.max(82, dockLbl.implicitWidth + 16)
                        radius: Math.min(4, theme.radius); color: "#1b1b24"; border.width: 1; border.color: modelData.accentColor
                        opacity: modelData.installed ? 1.0 : 0.45
                        Text { id: dockLbl; anchors.centerIn: parent; text: "+ " + modelData.displayName; color: modelData.accentColor; font.pixelSize: 11; font.weight: Font.Bold }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.launchInstrument(modelData.appId) }
                    }
                }

                Text {
                    visible: win.tier === "full"
                    text: qsTr("Space Play/Stop · [/] BPM · K/L Key/Scale · R Route Bus · 1–5 Focus · F Zoom · ? Shortcuts")
                    color: "#7e7e90"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true
                }

                Item { Layout.fillWidth: true; visible: win.tier !== "full" }

                Text { visible: backend.statusMessage.length > 0; text: backend.statusMessage; color: theme.accent; font.pixelSize: 11; font.weight: Font.DemiBold }
            }
        }

        // Keyboard Shortcuts Overlay (`?`).
        Rectangle {
            anchors.fill: parent; visible: win.helpVisible; color: "#cc08080a"
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 28, 560); height: Math.min(parent.height - 28, 460)
                radius: theme.radius; color: "#16161c"; border.width: 2; border.color: theme.accent

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 20; spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: qsTr("Keyboard Shortcuts"); color: "#fff"; font.pixelSize: 17; font.weight: Font.Black }
                        Text { text: "Esc / ?"; color: theme.accent; font.pixelSize: 12; font.family: "monospace" }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c38" }
                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        columns: width > 420 ? 2 : 1; columnSpacing: 14; rowSpacing: 6
                        Repeater {
                            model: [
                                { k: "Space", d: qsTr("Start / Stop master clock") },
                                { k: "[ / ] · { / }", d: qsTr("Adjust BPM (−1/+1 or −5/+5)") },
                                { k: "K / Shift+K", d: qsTr("Cycle session root key") },
                                { k: "L", d: qsTr("Cycle musical scale") },
                                { k: "Tab", d: qsTr("Cycle Pattern A / B / A+B") },
                                { k: "R", d: qsTr("Cycle bus route (MAIN/TAPE/CHOR/BOTH)") },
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
                                id: sRow; required property var modelData
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 118; Layout.preferredHeight: 22; radius: Math.min(4, theme.radius); color: "#23232e"; border.width: 1; border.color: "#383846"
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
            anchors.fill: parent; visible: win.pendingConfirmAction !== ""; color: "#cc08080a"
            Rectangle {
                anchors.centerIn: parent; width: Math.min(parent.width - 28, 400); height: 170
                radius: theme.radius; color: "#181820"; border.width: 2; border.color: theme.accent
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
                                    var act = win.pendingConfirmAction; win.pendingConfirmAction = ""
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
