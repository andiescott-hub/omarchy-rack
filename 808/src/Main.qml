import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 800
    minimumWidth: 260
    minimumHeight: 165
    visible: true
    title: backend.dirty ? qsTr("808 — %1 *").arg(backend.currentPreset) : qsTr("808 — %1").arg(backend.currentPreset)
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property string pendingConfirmAction: "" // "" | "quit" | "new"
    property int hoveredVoice: -1
    property int hoveredStep: -1
    property var voiceFlashTimes: [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]

    // Responsive tile density tiers for Hyprland tiling.
    readonly property string tier: {
        if (win.width >= 960 && win.height >= 620) return "full"
        if (win.width >= 600 && win.height >= 400) return "medium"
        if (win.width >= 360 && win.height >= 240) return "compact"
        return "micro"
    }

    readonly property int rowHeaderWidth: tier === "full" ? 196 : (win.width >= 760 ? 156 : 102)

    function stepGroupColor(step) {
        if (step < 4) return "#E53935"  // TR-808 Red
        if (step < 8) return "#FB8C00"  // TR-808 Orange
        if (step < 12) return "#FDD835" // TR-808 Yellow
        return "#F5F5F5"                // TR-808 White
    }

    function stepGroupTextColor(step) {
        if (step < 4) return "#FFFFFF"
        return "#111114"
    }

    function stepIndexFromRowX(rowItem, xPos, headerW) {
        var gridStart = (headerW !== undefined ? headerW : (win.rowHeaderWidth + 4))
        var gridWidth = Math.max(1.0, rowItem.width - gridStart)
        var stepSpan = gridWidth / 16.0
        var idx = Math.floor((xPos - gridStart) / stepSpan)
        return Math.max(0, Math.min(15, idx))
    }

    function requestQuit() {
        if (backend.dirty)
            win.pendingConfirmAction = "quit"
        else
            Qt.quit()
    }

    function requestNewProject() {
        if (backend.dirty)
            win.pendingConfirmAction = "new"
        else
            backend.newProject()
    }

    function toggleStepSmart() {
        if (win.hoveredVoice >= 0 && win.hoveredStep >= 0) {
            backend.selectVoice(win.hoveredVoice)
            backend.setCursorStep(win.hoveredStep)
            backend.toggleStep(win.hoveredVoice, win.hoveredStep)
        } else if (win.hoveredStep >= 0) {
            backend.setCursorStep(win.hoveredStep)
            backend.toggleStep(backend.selectedVoice, win.hoveredStep)
        } else {
            backend.toggleStepAtCursor()
        }
    }

    function toggleAccentSmart() {
        if (win.hoveredStep >= 0) {
            backend.setCursorStep(win.hoveredStep)
            backend.toggleAccent(win.hoveredStep)
        } else {
            backend.toggleAccentAtCursor()
        }
    }

    onClosing: function(close) {
        if (backend.dirty && win.pendingConfirmAction !== "force_quit") {
            close.accepted = false
            win.pendingConfirmAction = "quit"
        }
    }

    Connections {
        target: backend
        function onVoiceTriggered(voice) {
            var copy = win.voiceFlashTimes.slice()
            copy[voice] = Date.now()
            win.voiceFlashTimes = copy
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
    Shortcut { sequence: "Ctrl+N"; context: Qt.ApplicationShortcut; onActivated: win.requestNewProject() }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: backend.openProjectDialog() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveProjectDialog() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveProjectAsDialog() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: backend.exportWavDialog() }
    Shortcut { sequence: "Ctrl+R"; context: Qt.ApplicationShortcut; onActivated: backend.nextPreset() }
    Shortcut { sequence: "Ctrl+L"; context: Qt.ApplicationShortcut; onActivated: backend.toggleRackSync() }

    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; onActivated: backend.moveVoiceSelection(-1) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; onActivated: backend.moveVoiceSelection(1) }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: backend.moveCursorStep(-1) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: backend.moveCursorStep(1) }
    Shortcut { sequence: "Return"; context: Qt.ApplicationShortcut; onActivated: win.toggleStepSmart() }
    Shortcut { sequence: "Enter"; context: Qt.ApplicationShortcut; onActivated: win.toggleStepSmart() }
    Shortcut { sequence: "X"; context: Qt.ApplicationShortcut; onActivated: win.toggleStepSmart() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: win.toggleAccentSmart() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; onActivated: backend.toggleVoiceMute(backend.selectedVoice) }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: backend.toggleVoiceSolo(backend.selectedVoice) }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; onActivated: backend.cycleAudioOutput() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: backend.clearPattern() }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; onActivated: backend.copyBankAToB() }
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; onActivated: backend.cyclePatternMode() }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-1.0) }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(1.0) }
    Shortcut { sequence: "{"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-5.0) }
    Shortcut { sequence: "}"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(5.0) }

    // 12 live voice trigger keys (1..9, 0, -, =).
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(0) }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(1) }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(2) }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(3) }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(4) }
    Shortcut { sequence: "6"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(5) }
    Shortcut { sequence: "7"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(6) }
    Shortcut { sequence: "8"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(7) }
    Shortcut { sequence: "9"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(8) }
    Shortcut { sequence: "0"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(9) }
    Shortcut { sequence: "-"; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(10) }
    Shortcut { sequence: "="; context: Qt.ApplicationShortcut; onActivated: backend.triggerVoice(11) }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // =====================================================================
        // TIER: MICRO (Ultra-compact tile: < 360 wide or < 240 tall)
        // Prioritizes: Sync/Play, 4 core drum mute/drop pads, Drive + Master,
        // and a live 16-step bar for the selected voice.
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6
            visible: win.tier === "micro"

            // Compact header bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 38
                Layout.maximumHeight: 38
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 7; anchors.rightMargin: 7
                    spacing: 6

                    Rectangle {
                        width: 34; height: 22; radius: Math.min(4, theme.radius)
                        color: theme.accent
                        Text { anchors.centerIn: parent; text: "808"; color: theme.accentForeground; font.pixelSize: 11; font.weight: Font.Black }
                    }

                    // Sync LED pill.
                    Rectangle {
                        width: 22; height: 22; radius: Math.min(4, theme.radius)
                        color: backend.rackLinked ? "#162a16" : "#1d1d24"
                        border.width: 1
                        border.color: backend.rackLinked ? "#39FF14" : "#343440"
                        Rectangle {
                            anchors.centerIn: parent
                            width: 8; height: 8; radius: 4
                            color: backend.rackLinked ? "#39FF14" : "#6a6a7c"
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleRackSync() }
                    }

                    Rectangle {
                        width: 52; height: 24; radius: Math.min(4, theme.radius)
                        color: backend.playing ? "#2a1818" : "#1f1f27"
                        border.width: 1.5; border.color: backend.playing ? "#E53935" : theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: backend.playing ? qsTr("STOP") : qsTr("PLAY")
                            color: "#fff"; font.pixelSize: 10; font.weight: Font.Black
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                    }

                    Rectangle {
                        Layout.fillWidth: true; height: 24; radius: Math.min(4, theme.radius)
                        color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                        Text {
                            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                            verticalAlignment: Text.AlignVCenter
                            text: (backend.revision, backend.currentPreset)
                            color: "#ededf4"; font.pixelSize: 10; font.weight: Font.DemiBold; elide: Text.ElideRight
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.nextPreset() }
                    }

                    // Mini VU bar.
                    Rectangle {
                        width: 34; height: 8; radius: 2; color: "#111116"; border.width: 1; border.color: "#2c2c38"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: (parent.width - 2) * backend.peakLevel
                            color: backend.peakLevel > 0.85 ? "#E53935" : theme.accent
                        }
                    }
                }
            }

            // Core 4 Drum Drop Pads (BD, SD, CP, CH) + Drive & Master knobs.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6

                GridLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: 2
                    rowSpacing: 5
                    columnSpacing: 5

                    Repeater {
                        model: [0, 1, 6, 11] // BD, SD, CP, CH
                        Rectangle {
                            id: microPad
                            required property int modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Math.min(4, theme.radius)
                            readonly property bool muted: (backend.revision, backend.voiceMuted(modelData))
                            readonly property bool selected: backend.selectedVoice === modelData
                            color: muted ? "#18181f" : "#22222c"
                            border.width: selected ? 2 : 1
                            border.color: muted ? "#32323e" : backend.voiceColor(modelData)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 7; anchors.rightMargin: 6
                                spacing: 4
                                Rectangle {
                                    width: 6; height: 16; radius: 2
                                    color: backend.voiceColor(microPad.modelData)
                                    opacity: microPad.muted ? 0.25 : 1.0
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: backend.voiceCode(microPad.modelData)
                                    color: microPad.muted ? "#686878" : "#f4f4fa"
                                    font.pixelSize: 12; font.weight: Font.Black
                                }
                                Rectangle {
                                    width: 18; height: 18; radius: 3
                                    color: microPad.muted ? "#E53935" : "#2c2c38"
                                    Text { anchors.centerIn: parent; text: "M"; color: microPad.muted ? "#fff" : "#9898aa"; font.pixelSize: 9; font.weight: Font.Bold }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleVoiceMute(microPad.modelData) }
                                }
                            }
                            MouseArea {
                                anchors.fill: parent; z: -1; cursorShape: Qt.PointingHandCursor
                                onClicked: backend.triggerVoice(microPad.modelData)
                            }
                        }
                    }
                }

                // Drive & Master essential performance knobs.
                Rectangle {
                    Layout.fillWidth: false
                    Layout.preferredWidth: 108
                    Layout.minimumWidth: 104
                    Layout.maximumWidth: 112
                    Layout.fillHeight: true
                    color: "#151519"
                    radius: theme.radius
                    border.width: 1
                    border.color: "#282832"

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 2
                        RotaryKnob {
                            knobSize: 32; implicitWidth: 48; implicitHeight: 60
                            label: qsTr("Drive")
                            value: (backend.revision, backend.masterDrive)
                            defaultValue: 0.25; capColor: "#F5F5F5"
                            valueText: (translator.language, Number(backend.masterDrive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterDrive(v) }
                        }
                        RotaryKnob {
                            knobSize: 32; implicitWidth: 48; implicitHeight: 60
                            label: qsTr("Master")
                            value: (backend.revision, backend.masterVolume)
                            defaultValue: 0.85; capColor: theme.accent
                            valueText: (translator.language, Number(backend.masterVolume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterVolume(v) }
                        }
                    }
                }
            }

            // Live 16-step LED bar for selected voice.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 22
                Layout.maximumHeight: 22
                spacing: 2
                Repeater {
                    model: 16
                    Rectangle {
                        required property int index
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Math.min(3, theme.radius)
                        readonly property bool on: (backend.revision, backend.stepAt(backend.selectedVoice, index))
                        readonly property bool playhead: backend.playing && backend.currentStep === index
                        color: on ? win.stepGroupColor(index) : (playhead ? "#353545" : "#1c1c24")
                        border.width: playhead ? 1.5 : 1
                        border.color: playhead ? "#ffffff" : "#2c2c38"
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.toggleStep(backend.selectedVoice, parent.index)
                        }
                    }
                }
            }
        }

        // =====================================================================
        // TIER: COMPACT (Quarter-tile live performance mode: 360..599 or 240..399)
        // Prioritizes: Sync/Transport, 8 Core Drum Pads with live Mute,
        // Selected Voice 4 Knobs + Drive/Master, and the iconic 16-step TR-808 bar.
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            visible: win.tier === "compact"

            // Compact top bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 50
                Layout.maximumHeight: 50
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2; height: 2
                    Rectangle { width: parent.width * 0.25; height: 2; color: "#E53935" }
                    Rectangle { width: parent.width * 0.25; height: 2; color: "#FB8C00" }
                    Rectangle { width: parent.width * 0.25; height: 2; color: "#FDD835" }
                    Rectangle { width: parent.width * 0.25; height: 2; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8; anchors.rightMargin: 8; anchors.bottomMargin: 2
                    spacing: 6

                    Rectangle {
                        width: 38; height: 24; radius: Math.min(4, theme.radius)
                        color: theme.accent
                        Text { anchors.centerIn: parent; text: "808"; color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Black }
                    }

                    // RackLink status badge.
                    Rectangle {
                        width: compactSyncLbl.implicitWidth + 16; height: 24; radius: Math.min(4, theme.radius)
                        color: backend.rackLinked ? "#152b15" : "#1d1d24"
                        border.width: 1; border.color: backend.rackLinked ? "#39FF14" : "#343440"
                        Row {
                            anchors.centerIn: parent; spacing: 4
                            Rectangle { width: 6; height: 6; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: backend.rackLinked ? "#39FF14" : "#6c6c7e" }
                            Text {
                                id: compactSyncLbl
                                text: backend.rackLinked ? qsTr("LINK") : qsTr("SOLO")
                                color: backend.rackLinked ? "#39FF14" : "#9090a4"
                                font.pixelSize: 10; font.weight: Font.Black
                            }
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleRackSync() }
                    }

                    Rectangle {
                        width: 60; height: 30; radius: theme.radius
                        color: backend.playing ? "#2a1818" : "#1f1f27"
                        border.width: 1.5; border.color: backend.playing ? "#E53935" : theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: backend.playing ? qsTr("STOP") : qsTr("PLAY")
                            color: "#ffffff"; font.pixelSize: 11; font.weight: Font.Black
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                    }

                    // BPM mini LED.
                    Rectangle {
                        width: 52; height: 30; radius: Math.min(4, theme.radius)
                        color: "#09090b"; border.width: 1; border.color: "#2c2c36"
                        Text {
                            anchors.centerIn: parent
                            text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            color: "#ff453a"; font.pixelSize: 14; font.family: "monospace"; font.weight: Font.Black
                        }
                    }

                    // Preset selector.
                    Rectangle {
                        Layout.fillWidth: true; height: 28; radius: Math.min(4, theme.radius)
                        color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                        Text {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            verticalAlignment: Text.AlignVCenter
                            text: (backend.revision, backend.currentPreset) + " ▸"
                            color: "#ededf4"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.nextPreset() }
                    }

                    // Bank mode pill.
                    Rectangle {
                        width: 36; height: 28; radius: Math.min(4, theme.radius)
                        color: "#202028"; border.width: 1; border.color: theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: (backend.revision, backend.chainAB ? "A+B" : (backend.activeBank === 0 ? "A" : "B"))
                            color: theme.accent; font.pixelSize: 10; font.weight: Font.Black
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cyclePatternMode() }
                    }
                }
            }

            // 8 Core Drum Performance Pads (select/trigger + live Mute toggle).
            GridLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: 4
                rowSpacing: 6
                columnSpacing: 6

                Repeater {
                    model: [0, 1, 2, 6, 7, 9, 10, 11] // BD, SD, LT, CP, CB, CY, OH, CH
                    Rectangle {
                        id: cPad
                        required property int modelData
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Math.min(4, theme.radius)
                        readonly property bool sel: backend.selectedVoice === modelData
                        readonly property bool muted: (backend.revision, backend.voiceMuted(modelData))
                        color: sel ? "#262634" : "#1a1a22"
                        border.width: sel ? 2 : 1
                        border.color: sel ? backend.voiceColor(modelData) : "#2e2e3c"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8; anchors.rightMargin: 6
                            spacing: 5
                            Rectangle {
                                width: 6; height: 20; radius: 2
                                color: backend.voiceColor(cPad.modelData)
                                opacity: cPad.muted ? 0.25 : 1.0
                            }
                            Text {
                                Layout.fillWidth: true
                                text: backend.voiceCode(cPad.modelData)
                                color: cPad.muted ? "#686878" : "#f4f4fa"
                                font.pixelSize: 13; font.weight: Font.Black
                            }
                            Rectangle {
                                width: 20; height: 20; radius: Math.min(3, theme.radius)
                                color: cPad.muted ? "#E53935" : "#252530"
                                Text { anchors.centerIn: parent; text: "M"; color: cPad.muted ? "#fff" : "#9090a4"; font.pixelSize: 10; font.weight: Font.Bold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleVoiceMute(cPad.modelData) }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent; z: -1; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.triggerVoice(cPad.modelData)
                        }
                    }
                }
            }

            // Selected Voice 4 Knobs + Drive & Master performance strip.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 74
                Layout.maximumHeight: 74
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8; anchors.rightMargin: 8
                    spacing: 2

                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 0))
                        value: (backend.revision, backend.voiceLevel(backend.selectedVoice))
                        defaultValue: 0.8; capColor: "#E53935"
                        valueText: (translator.language, Number(backend.voiceLevel(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setVoiceLevel(backend.selectedVoice, v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 1))
                        value: (backend.revision, backend.voiceTune(backend.selectedVoice))
                        defaultValue: 0.5; capColor: "#FB8C00"
                        valueText: (translator.language, Number(backend.voiceTune(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setVoiceTune(backend.selectedVoice, v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 2))
                        value: (backend.revision, backend.voiceDecay(backend.selectedVoice))
                        defaultValue: 0.5; capColor: "#FDD835"
                        valueText: (translator.language, Number(backend.voiceDecay(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setVoiceDecay(backend.selectedVoice, v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 3))
                        value: (backend.revision, backend.voiceTone(backend.selectedVoice))
                        defaultValue: 0.5; capColor: "#F5F5F5"
                        valueText: (translator.language, Number(backend.voiceTone(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setVoiceTone(backend.selectedVoice, v) }
                    }

                    Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 46; color: "#2d2d3a" }

                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: qsTr("Drive")
                        value: (backend.revision, backend.masterDrive)
                        defaultValue: 0.25; capColor: "#F5F5F5"
                        valueText: (translator.language, Number(backend.masterDrive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setMasterDrive(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 34; implicitWidth: 50; implicitHeight: 62
                        label: qsTr("Master")
                        value: (backend.revision, backend.masterVolume)
                        defaultValue: 0.85; capColor: theme.accent
                        valueText: (translator.language, Number(backend.masterVolume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setMasterVolume(v) }
                    }
                }
            }

            // Classic 4-color 16-Step TR-808 Switch Strip for the Selected Voice.
            RowLayout {
                id: compactStepRow
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 40
                Layout.maximumHeight: 40
                spacing: 3

                Repeater {
                    model: 16
                    Rectangle {
                        id: cStep
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        radius: Math.min(4, theme.radius)
                        readonly property bool on: (backend.revision, backend.stepAt(backend.selectedVoice, index))
                        readonly property bool playhead: backend.playing && backend.currentStep === index
                        color: win.stepGroupColor(index)
                        opacity: on ? 1.0 : 0.45
                        border.width: playhead ? 2 : 1
                        border.color: playhead ? "#ffffff" : "#141418"

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 2
                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                width: 7; height: 7; radius: 4
                                color: cStep.on ? "#ff1744" : (cStep.playhead ? "#ffffff" : "#2a1818")
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: cStep.index + 1
                                color: win.stepGroupTextColor(cStep.index)
                                font.pixelSize: 9; font.weight: Font.Black
                            }
                        }

                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: backend.toggleStep(backend.selectedVoice, cStep.index)
                        }
                    }
                }
            }
        }

        // =====================================================================
        // TIERS: FULL & MEDIUM (Full Operation & Half-Tile Sequencer Editing)
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.tier === "full" ? 14 : 8
            spacing: win.tier === "full" ? 10 : 6
            visible: win.tier === "full" || win.tier === "medium"

            // Top faceplate header & master transport bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: win.tier === "full" ? 96 : 74
                Layout.maximumHeight: win.tier === "full" ? 96 : 74
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2; height: 3
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#E53935" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#FB8C00" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: "#FDD835" }
                    Rectangle { width: parent.width * 0.25; height: 3; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: win.tier === "full" ? 14 : 10
                    anchors.rightMargin: win.tier === "full" ? 14 : 10
                    anchors.topMargin: 6
                    anchors.bottomMargin: 9
                    spacing: win.tier === "full" ? 10 : 6

                    // Brand, Sync badge & preset selector column.
                    ColumnLayout {
                        Layout.fillWidth: false
                        Layout.preferredWidth: win.tier === "full" ? 244 : 148
                        spacing: 4

                        RowLayout {
                            spacing: 6
                            Rectangle {
                                width: 40; height: 22; radius: Math.min(4, theme.radius)
                                color: theme.accent
                                Text { anchors.centerIn: parent; text: "808"; color: theme.accentForeground; font.pixelSize: 13; font.weight: Font.Black }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: win.tier === "full"
                                text: qsTr("Rhythm Composer")
                                color: "#FB8C00"
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            // Clickable RackLink sync indicator pill.
                            Rectangle {
                                Layout.preferredWidth: linkLbl.implicitWidth + 16
                                Layout.preferredHeight: 20
                                radius: Math.min(4, theme.radius)
                                color: backend.rackLinked ? "#152b15" : "#1d1d24"
                                border.width: 1
                                border.color: backend.rackLinked ? "#39FF14" : "#343440"
                                Row {
                                    anchors.centerIn: parent; spacing: 4
                                    Rectangle { width: 6; height: 6; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: backend.rackLinked ? "#39FF14" : "#6c6c7e" }
                                    Text {
                                        id: linkLbl
                                        text: backend.rackLinked ? qsTr("LINK") : qsTr("SOLO")
                                        color: backend.rackLinked ? "#39FF14" : "#9090a4"
                                        font.pixelSize: 9; font.weight: Font.Black
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.toggleRackSync()
                                }
                            }
                        }

                        RowLayout {
                            spacing: 6
                            Rectangle {
                                Layout.preferredWidth: win.tier === "full" ? 138 : 138
                                Layout.preferredHeight: 24
                                radius: Math.min(4, theme.radius)
                                color: "#1d1d24"
                                border.width: 1
                                border.color: "#32323e"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8; anchors.rightMargin: 8
                                    spacing: 4
                                    Text {
                                        Layout.fillWidth: true
                                        text: (backend.revision, backend.currentPreset) + (backend.dirty ? " *" : "")
                                        color: "#f0f0f5"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                                    }
                                    Text { text: "▸"; color: theme.accent; font.pixelSize: 11 }
                                }

                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.nextPreset()
                                }
                            }

                            Text {
                                visible: win.tier === "full"
                                text: (translator.language, backend.revision, qsTr("%n steps", "", backend.activeStepsCount))
                                color: "#9090a0"; font.pixelSize: 11
                            }
                        }
                    }

                    // Start/Stop button & LED BPM Display.
                    RowLayout {
                        Layout.fillWidth: false
                        spacing: 6

                        Rectangle {
                            id: startStopBtn
                            Layout.preferredWidth: win.tier === "full" ? 92 : 70
                            Layout.preferredHeight: win.tier === "full" ? 60 : 48
                            radius: theme.radius
                            color: backend.playing ? "#2a1818" : "#1f1f27"
                            border.width: 2
                            border.color: backend.playing ? "#E53935" : theme.accent

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter; spacing: 5
                                    Rectangle { width: 8; height: 8; radius: 4; color: backend.playing ? "#ff3b30" : "#442222" }
                                    Text {
                                        text: backend.playing ? qsTr("STOP") : qsTr("START")
                                        color: "#ffffff"; font.pixelSize: 12; font.weight: Font.Black
                                    }
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    visible: win.tier === "full"
                                    text: "Space"; color: "#8a8a98"; font.pixelSize: 10
                                }
                            }

                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: backend.primaryAction()
                            }
                        }

                        // Vintage 7-segment style Tempo LED box.
                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 100 : 78
                            Layout.preferredHeight: win.tier === "full" ? 60 : 48
                            radius: theme.radius
                            color: "#09090b"; border.width: 1; border.color: "#2c2c36"

                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 1
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 1))
                                    color: "#ff453a"; font.pixelSize: win.tier === "full" ? 19 : 16; font.family: "monospace"; font.weight: Font.Black
                                }
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter; spacing: 6
                                    Text {
                                        text: "−"; color: "#888896"; font.pixelSize: 12; font.weight: Font.Bold
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(-1.0) }
                                    }
                                    Text { text: qsTr("BPM"); color: "#7a7a88"; font.pixelSize: 9; font.weight: Font.Bold }
                                    Text {
                                        text: "+"; color: "#888896"; font.pixelSize: 12; font.weight: Font.Bold
                                        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: backend.adjustBpm(1.0) }
                                    }
                                }
                            }
                        }
                    }

                    // Master Knobs (full shows all 5; medium prioritizes Drive + Master + Swing).
                    RowLayout {
                        Layout.fillWidth: false
                        spacing: 2

                        RotaryKnob {
                            visible: win.tier === "full"
                            label: qsTr("Tempo")
                            value: (backend.revision, backend.bpm)
                            from: 40.0; to: 240.0; defaultValue: 120.0; capColor: "#FB8C00"
                            valueText: (translator.language, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 0))
                            onMoved: function(v) { backend.setBpm(v) }
                        }

                        RotaryKnob {
                            visible: win.tier === "full" || win.width >= 760
                            knobSize: win.tier === "full" ? 40 : 32
                            implicitWidth: win.tier === "full" ? 58 : 48
                            implicitHeight: win.tier === "full" ? 74 : 58
                            label: qsTr("Swing")
                            value: (backend.revision, backend.swing)
                            from: 0.0; to: 0.75; defaultValue: 0.0; capColor: "#FDD835"
                            valueText: (translator.language, Number(backend.swing * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setSwing(v) }
                        }

                        RotaryKnob {
                            visible: win.tier === "full"
                            label: qsTr("Accent")
                            value: (backend.revision, backend.accentLevel)
                            from: 0.0; to: 1.0; defaultValue: 0.78; capColor: "#E53935"
                            valueText: (translator.language, Number(backend.accentLevel * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setAccentLevel(v) }
                        }

                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32
                            implicitWidth: win.tier === "full" ? 58 : 48
                            implicitHeight: win.tier === "full" ? 74 : 58
                            label: qsTr("Drive")
                            value: (backend.revision, backend.masterDrive)
                            from: 0.0; to: 1.0; defaultValue: 0.25; capColor: "#F5F5F5"
                            valueText: (translator.language, Number(backend.masterDrive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterDrive(v) }
                        }

                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 32
                            implicitWidth: win.tier === "full" ? 58 : 48
                            implicitHeight: win.tier === "full" ? 74 : 58
                            label: qsTr("Master")
                            value: (backend.revision, backend.masterVolume)
                            from: 0.0; to: 1.0; defaultValue: 0.85; capColor: theme.accent
                            valueText: (translator.language, Number(backend.masterVolume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setMasterVolume(v) }
                        }
                    }

                    // Pattern A / B / A+B & Clear controls.
                    ColumnLayout {
                        Layout.fillWidth: false
                        spacing: 4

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
                                    width: modelData.chain ? 40 : 28
                                    height: 24
                                    radius: Math.min(4, theme.radius)
                                    readonly property bool active: (backend.revision, modelData.chain ? backend.chainAB : (!backend.chainAB && backend.activeBank === modelData.bank))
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

                        RowLayout {
                            spacing: 4
                            Rectangle {
                                width: 48; height: 22; radius: Math.min(4, theme.radius)
                                color: "#202028"; border.width: 1; border.color: "#343440"
                                Text { anchors.centerIn: parent; text: qsTr("A→B"); color: "#c8c8d4"; font.pixelSize: 10; font.weight: Font.DemiBold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.copyBankAToB() }
                            }
                            Rectangle {
                                width: 52; height: 22; radius: Math.min(4, theme.radius)
                                color: "#202028"; border.width: 1; border.color: "#343440"
                                Text { anchors.centerIn: parent; text: qsTr("Clear"); color: "#c8c8d4"; font.pixelSize: 10; font.weight: Font.DemiBold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.clearPattern() }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // File & Export actions (full tier only; shortcuts work in all tiers).
                    RowLayout {
                        visible: win.tier === "full"
                        Layout.fillWidth: false
                        spacing: 6

                        Repeater {
                            model: [
                                { text: qsTr("Open"), action: "open", accent: false },
                                { text: qsTr("Save"), action: "save", accent: false },
                                { text: qsTr("Export WAV"), action: "export", accent: true },
                                { text: "?", action: "help", accent: false }
                            ]

                            Rectangle {
                                id: topBtn
                                required property var modelData
                                Layout.preferredHeight: 34
                                Layout.preferredWidth: modelData.action === "help" ? 32 : Math.max(54, topBtnLabel.implicitWidth + 20)
                                radius: theme.radius
                                color: modelData.accent ? theme.accent : "#202028"
                                border.width: 1
                                border.color: modelData.accent ? theme.accent : "#343442"

                                Text {
                                    id: topBtnLabel
                                    anchors.centerIn: parent
                                    text: topBtn.modelData.text
                                    color: topBtn.modelData.accent ? theme.accentForeground : "#e4e4ee"
                                    font.pixelSize: 12; font.weight: Font.Bold
                                }

                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var act = topBtn.modelData.action
                                        if (act === "open") backend.openProjectDialog()
                                        else if (act === "save") backend.saveProjectDialog()
                                        else if (act === "export") backend.exportWavDialog()
                                        else if (act === "help") win.helpVisible = !win.helpVisible
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Explicit banner if audio output device is missing or unsupported.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 32
                visible: backend.audioError.length > 0
                radius: theme.radius
                color: "#331c1c"; border.width: 1; border.color: "#E53935"

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left; anchors.leftMargin: 12
                    text: backend.audioError; color: "#ff9f9a"; font.pixelSize: 12
                }
            }

            // Selected Voice Analog Synthesizer Strip (+ 12-Pad Quick Audition Bar in Full).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: win.tier === "full" ? 92 : 76
                Layout.maximumHeight: win.tier === "full" ? 92 : 76
                color: "#151519"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    spacing: 12

                    // Selected voice identity & live trigger pad.
                    Rectangle {
                        Layout.fillWidth: false
                        Layout.preferredWidth: win.tier === "full" ? 190 : 168
                        Layout.preferredHeight: win.tier === "full" ? 68 : 54
                        radius: theme.radius
                        color: "#1d1d24"
                        border.width: 2
                        border.color: backend.voiceColor(backend.selectedVoice)

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 8; spacing: 8

                            Rectangle {
                                width: 38; height: 38; radius: Math.min(4, theme.radius)
                                color: backend.voiceColor(backend.selectedVoice)
                                ColumnLayout {
                                    anchors.centerIn: parent; spacing: 0
                                    Text { Layout.alignment: Qt.AlignHCenter; text: backend.voiceCode(backend.selectedVoice); color: backend.voiceTextColor(backend.selectedVoice); font.pixelSize: 14; font.weight: Font.Black }
                                    Text { Layout.alignment: Qt.AlignHCenter; text: "[" + backend.voiceShortcut(backend.selectedVoice) + "]"; color: backend.voiceTextColor(backend.selectedVoice); font.pixelSize: 9; opacity: 0.8 }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 2
                                Text { Layout.fillWidth: true; text: (translator.language, backend.voiceName(backend.selectedVoice)); color: "#f4f4f8"; font.pixelSize: 13; font.weight: Font.Bold; elide: Text.ElideRight }
                                Text { text: qsTr("Click to trigger"); color: "#8e8e9e"; font.pixelSize: 10 }
                            }
                        }

                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.triggerVoice(backend.selectedVoice) }
                    }

                    // Four Per-Voice Analog Synthesis Knobs.
                    RowLayout {
                        Layout.fillWidth: false
                        spacing: 4

                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 68 : 58
                            implicitHeight: win.tier === "full" ? 74 : 62
                            label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 0))
                            value: (backend.revision, backend.voiceLevel(backend.selectedVoice))
                            defaultValue: 0.8; capColor: "#E53935"
                            valueText: (translator.language, Number(backend.voiceLevel(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setVoiceLevel(backend.selectedVoice, v) }
                        }
                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 68 : 58
                            implicitHeight: win.tier === "full" ? 74 : 62
                            label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 1))
                            value: (backend.revision, backend.voiceTune(backend.selectedVoice))
                            defaultValue: 0.5; capColor: "#FB8C00"
                            valueText: (translator.language, Number(backend.voiceTune(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setVoiceTune(backend.selectedVoice, v) }
                        }
                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 68 : 58
                            implicitHeight: win.tier === "full" ? 74 : 62
                            label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 2))
                            value: (backend.revision, backend.voiceDecay(backend.selectedVoice))
                            defaultValue: 0.5; capColor: "#FDD835"
                            valueText: (translator.language, Number(backend.voiceDecay(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setVoiceDecay(backend.selectedVoice, v) }
                        }
                        RotaryKnob {
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 68 : 58
                            implicitHeight: win.tier === "full" ? 74 : 62
                            label: (translator.language, backend.voiceKnobLabel(backend.selectedVoice, 3))
                            value: (backend.revision, backend.voiceTone(backend.selectedVoice))
                            defaultValue: 0.5; capColor: "#F5F5F5"
                            valueText: (translator.language, Number(backend.voiceTone(backend.selectedVoice) * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setVoiceTone(backend.selectedVoice, v) }
                        }
                    }

                    Rectangle { visible: win.tier === "full"; Layout.preferredWidth: 1; Layout.preferredHeight: 62; color: "#2a2a35" }

                    // 12-Pad Live Drum Trigger Strip (full tier).
                    GridLayout {
                        visible: win.tier === "full"
                        Layout.fillWidth: true
                        columns: 6
                        rowSpacing: 6; columnSpacing: 6

                        Repeater {
                            model: backend.voiceCount
                            Rectangle {
                                required property int index
                                Layout.fillWidth: true; Layout.preferredHeight: 31
                                radius: Math.min(4, theme.radius)
                                readonly property bool isSel: backend.selectedVoice === index
                                color: isSel ? "#282834" : "#1b1b22"
                                border.width: isSel ? 2 : 1
                                border.color: isSel ? backend.voiceColor(index) : "#2e2e3a"

                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                                    Rectangle { width: 8; height: 16; radius: 2; color: backend.voiceColor(index) }
                                    Text { Layout.fillWidth: true; text: backend.voiceCode(index); color: "#f0f0f6"; font.pixelSize: 13; font.weight: Font.Black }
                                    Rectangle {
                                        width: 20; height: 18; radius: Math.min(3, theme.radius); color: "#252530"
                                        Text { anchors.centerIn: parent; text: backend.voiceShortcut(index); color: "#9898a8"; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Bold }
                                    }
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.triggerVoice(index) }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true; visible: win.tier !== "full" }

                    // Compact peak meter in medium tier.
                    Rectangle {
                        visible: win.tier === "medium"
                        Layout.preferredWidth: 68; Layout.preferredHeight: 10; radius: 2
                        color: "#111116"; border.width: 1; border.color: "#2e2e3a"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: (parent.width - 2) * backend.peakLevel
                            color: backend.peakLevel > 0.85 ? "#E53935" : theme.accent
                        }
                    }
                }
            }

            // Main 16-Step Sequencer Grid (Accent row + 12 Drum Voice rows).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#141418"
                radius: theme.radius
                border.width: 1
                border.color: "#282832"

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: win.tier === "full" ? 10 : 6
                    spacing: win.tier === "full" ? 3 : 2

                    // Accent Row (AC) + Step Number Headers 1..16.
                    RowLayout {
                        id: accentRow
                        Layout.fillWidth: true
                        Layout.preferredHeight: win.tier === "full" ? 28 : 22
                        Layout.minimumHeight: win.tier === "full" ? 28 : 22
                        Layout.maximumHeight: win.tier === "full" ? 28 : 22
                        Layout.fillHeight: false
                        spacing: win.tier === "full" ? 4 : 2

                        Rectangle {
                            Layout.preferredWidth: win.rowHeaderWidth
                            Layout.minimumWidth: win.rowHeaderWidth
                            Layout.maximumWidth: win.rowHeaderWidth
                            Layout.fillHeight: true
                            radius: Math.min(4, theme.radius)
                            color: "#1c1c24"; border.width: 1; border.color: "#2e2e3a"

                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 5
                                Rectangle {
                                    width: 26; height: 16; radius: Math.min(3, theme.radius); color: "#E53935"
                                    Text { anchors.centerIn: parent; text: "AC"; color: "#ffffff"; font.pixelSize: 9; font.weight: Font.Black }
                                }
                                Text {
                                    Layout.fillWidth: true; visible: win.rowHeaderWidth >= 140
                                    text: qsTr("Step Accent"); color: "#d0d0dc"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                                }
                                Text { text: "[A]"; color: "#7c7c8c"; font.pixelSize: 10; font.family: "monospace" }
                            }
                        }

                        Repeater {
                            model: 16
                            Rectangle {
                                id: accCell
                                required property int index
                                Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                                radius: Math.min(4, theme.radius)
                                readonly property bool accOn: (backend.revision, backend.accentAt(index))
                                readonly property bool isPlayhead: backend.playing && backend.currentStep === index
                                color: accOn ? "#E53935" : (isPlayhead ? "#2c2224" : "#1c1c24")
                                border.width: backend.cursorStep === index ? 2 : 1
                                border.color: backend.cursorStep === index ? theme.accent : (accOn ? "#ff6961" : "#2c2c38")

                                Text {
                                    anchors.centerIn: parent
                                    text: (translator.language, Number(index + 1).toLocaleString(Qt.locale(), 'f', 0))
                                    color: parent.accOn ? "#ffffff" : win.stepGroupColor(index)
                                    font.pixelSize: win.tier === "full" ? 11 : 10; font.weight: Font.Black
                                }

                                HoverHandler {
                                    onHoveredChanged: {
                                        if (hovered) { win.hoveredVoice = -1; win.hoveredStep = index }
                                        else if (win.hoveredStep === index && win.hoveredVoice === -1) win.hoveredStep = -1
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor; preventStealing: true
                                    property bool dragged: false; property bool wasActiveOnPress: false; property int lastStep: -1
                                    onPressed: {
                                        backend.setCursorStep(accCell.index)
                                        dragged = false; lastStep = accCell.index
                                        wasActiveOnPress = backend.accentAt(accCell.index)
                                        backend.beginGesture()
                                        if (!wasActiveOnPress) backend.setAccent(accCell.index, true)
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (!pressed) return
                                        var rowPt = accCell.mapToItem(accentRow, mouse.x, mouse.y)
                                        var targetStep = win.stepIndexFromRowX(accentRow, rowPt.x, win.rowHeaderWidth + accentRow.spacing)
                                        if (targetStep !== lastStep) {
                                            dragged = true
                                            for (var s = Math.min(lastStep, targetStep); s <= Math.max(lastStep, targetStep); ++s)
                                                backend.setAccent(s, true)
                                            lastStep = targetStep; backend.setCursorStep(targetStep)
                                        }
                                    }
                                    onReleased: { if (!dragged && wasActiveOnPress) backend.setAccent(accCell.index, false); backend.endGesture() }
                                    onCanceled: backend.endGesture()
                                }
                            }
                        }
                    }

                    // 12 Drum Voice Sequencer Rows.
                    Repeater {
                        model: backend.voiceCount

                        RowLayout {
                            id: voiceRow
                            required property int index
                            readonly property int vIdx: index
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredHeight: 1
                            spacing: win.tier === "full" ? 4 : 2

                            Rectangle {
                                Layout.preferredWidth: win.rowHeaderWidth
                                Layout.minimumWidth: win.rowHeaderWidth
                                Layout.maximumWidth: win.rowHeaderWidth
                                Layout.fillHeight: true
                                radius: Math.min(4, theme.radius)
                                readonly property bool isSelected: backend.selectedVoice === voiceRow.vIdx
                                color: isSelected ? "#24242f" : "#1a1a21"
                                border.width: isSelected ? 2 : 1
                                border.color: isSelected ? theme.accent : "#2a2a35"

                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 5; anchors.rightMargin: 5; spacing: 5

                                    Rectangle {
                                        width: 30; height: 18; radius: Math.min(3, theme.radius)
                                        color: backend.voiceColor(voiceRow.vIdx)
                                        Text { anchors.centerIn: parent; text: backend.voiceCode(voiceRow.vIdx); color: backend.voiceTextColor(voiceRow.vIdx); font.pixelSize: 10; font.weight: Font.Black }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.triggerVoice(voiceRow.vIdx) }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: win.rowHeaderWidth >= 140
                                        text: (translator.language, backend.voiceName(voiceRow.vIdx))
                                        color: (backend.revision, backend.voiceMuted(voiceRow.vIdx)) ? "#686878" : "#ededf4"
                                        font.pixelSize: 11
                                        font.weight: backend.selectedVoice === voiceRow.vIdx ? Font.Bold : Font.Medium
                                        elide: Text.ElideRight
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.selectVoice(voiceRow.vIdx) }
                                    }

                                    Item { Layout.fillWidth: true; visible: win.rowHeaderWidth < 140 }

                                    Rectangle {
                                        width: 19; height: 17; radius: Math.min(3, theme.radius)
                                        readonly property bool muted: (backend.revision, backend.voiceMuted(voiceRow.vIdx))
                                        color: muted ? "#E53935" : "#252530"
                                        Text { anchors.centerIn: parent; text: "M"; color: parent.muted ? "#ffffff" : "#8e8e9e"; font.pixelSize: 9; font.weight: Font.Bold }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleVoiceMute(voiceRow.vIdx) }
                                    }

                                    Rectangle {
                                        width: 19; height: 17; radius: Math.min(3, theme.radius)
                                        readonly property bool soloed: (backend.revision, backend.voiceSolo(voiceRow.vIdx))
                                        color: soloed ? "#FDD835" : "#252530"
                                        Text { anchors.centerIn: parent; text: "S"; color: parent.soloed ? "#111114" : "#8e8e9e"; font.pixelSize: 9; font.weight: Font.Bold }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleVoiceSolo(voiceRow.vIdx) }
                                    }
                                }
                            }

                            Repeater {
                                model: 16
                                Rectangle {
                                    id: stepCell
                                    required property int index
                                    readonly property int sIdx: index
                                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                                    radius: Math.min(4, theme.radius)

                                    readonly property bool active: (backend.revision, backend.stepAt(voiceRow.vIdx, sIdx))
                                    readonly property bool isPlayhead: backend.playing && backend.currentStep === sIdx
                                    readonly property bool isCursor: backend.selectedVoice === voiceRow.vIdx && backend.cursorStep === sIdx
                                    readonly property bool isHovered: win.hoveredVoice === voiceRow.vIdx && win.hoveredStep === sIdx
                                    readonly property color grpColor: win.stepGroupColor(sIdx)

                                    color: active ? grpColor : (isPlayhead ? "#262632" : (sIdx % 4 === 0 ? "#1f1f28" : "#191921"))
                                    border.width: isCursor ? 2 : 1
                                    border.color: isCursor ? theme.accent : (isHovered ? grpColor : (active ? Qt.lighter(grpColor, 1.2) : "#2a2a36"))

                                    Rectangle {
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 2
                                        height: 3; radius: 1; visible: !stepCell.active; color: stepCell.grpColor; opacity: 0.45
                                    }

                                    Rectangle {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.top: parent.top; anchors.topMargin: 3
                                        width: win.tier === "full" ? 7 : 5
                                        height: win.tier === "full" ? 7 : 5
                                        radius: 4
                                        color: stepCell.active ? (stepCell.isPlayhead ? "#ffffff" : "#b71c1c") : (stepCell.isPlayhead ? "#ff3b30" : "#2c2c36")
                                    }

                                    HoverHandler {
                                        onHoveredChanged: {
                                            if (hovered) { win.hoveredVoice = voiceRow.vIdx; win.hoveredStep = stepCell.sIdx }
                                            else if (win.hoveredVoice === voiceRow.vIdx && win.hoveredStep === stepCell.sIdx) {
                                                win.hoveredVoice = -1; win.hoveredStep = -1
                                            }
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor; preventStealing: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        property bool dragged: false; property bool wasActiveOnPress: false; property int lastStep: -1
                                        onPressed: function(mouse) {
                                            backend.selectVoice(voiceRow.vIdx); backend.setCursorStep(stepCell.sIdx)
                                            if (mouse.button === Qt.RightButton) { backend.toggleAccent(stepCell.sIdx); return }
                                            dragged = false; lastStep = stepCell.sIdx
                                            wasActiveOnPress = backend.stepAt(voiceRow.vIdx, stepCell.sIdx)
                                            backend.beginGesture()
                                            if (!wasActiveOnPress) backend.setStep(voiceRow.vIdx, stepCell.sIdx, true)
                                        }
                                        onPositionChanged: function(mouse) {
                                            if (!(pressedButtons & Qt.LeftButton)) return
                                            var rowPt = stepCell.mapToItem(voiceRow, mouse.x, mouse.y)
                                            var targetStep = win.stepIndexFromRowX(voiceRow, rowPt.x, win.rowHeaderWidth + voiceRow.spacing)
                                            if (targetStep !== lastStep) {
                                                dragged = true
                                                for (var s = Math.min(lastStep, targetStep); s <= Math.max(lastStep, targetStep); ++s)
                                                    backend.setStep(voiceRow.vIdx, s, true)
                                                lastStep = targetStep; backend.setCursorStep(targetStep)
                                            }
                                        }
                                        onReleased: function(mouse) {
                                            if (mouse.button === Qt.LeftButton) {
                                                if (!dragged && wasActiveOnPress) backend.setStep(voiceRow.vIdx, stepCell.sIdx, false)
                                                backend.endGesture()
                                            }
                                        }
                                        onCanceled: backend.endGesture()
                                    }
                                }
                            }
                        }
                    }

                    // Classic Hardware TR-808 16-Step Switch Bar (full tier only).
                    RowLayout {
                        id: hwSwitchRow
                        visible: win.tier === "full"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46; Layout.minimumHeight: 46; Layout.maximumHeight: 46
                        Layout.fillHeight: false; Layout.topMargin: 3; spacing: 4

                        Rectangle {
                            Layout.preferredWidth: win.rowHeaderWidth; Layout.minimumWidth: win.rowHeaderWidth; Layout.maximumWidth: win.rowHeaderWidth
                            Layout.fillHeight: true; radius: Math.min(4, theme.radius)
                            color: "#1c1c24"; border.width: 1; border.color: backend.voiceColor(backend.selectedVoice)

                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 6
                                Rectangle { width: 8; height: 8; radius: 4; color: "#ff3b30" }
                                Text {
                                    Layout.fillWidth: true
                                    text: (translator.language, qsTr("808 Keys: %1").arg(backend.voiceCode(backend.selectedVoice)))
                                    color: "#f0f0f6"; font.pixelSize: 12; font.weight: Font.Bold; elide: Text.ElideRight
                                }
                            }
                        }

                        Repeater {
                            model: 16
                            Rectangle {
                                id: hwSwitch
                                required property int index
                                Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                                radius: Math.min(4, theme.radius)
                                readonly property bool stepOn: (backend.revision, backend.stepAt(backend.selectedVoice, index))
                                readonly property bool isPlayhead: backend.playing && backend.currentStep === index
                                color: win.stepGroupColor(index)
                                opacity: stepOn ? 1.0 : 0.72
                                border.width: (backend.cursorStep === index || isPlayhead) ? 2 : 1
                                border.color: isPlayhead ? "#ffffff" : (backend.cursorStep === index ? theme.accent : "#111115")

                                ColumnLayout {
                                    anchors.centerIn: parent; spacing: 3
                                    Rectangle {
                                        Layout.alignment: Qt.AlignHCenter; width: 9; height: 9; radius: 5
                                        color: hwSwitch.stepOn ? "#ff1744" : (hwSwitch.isPlayhead ? "#ff9100" : "#301818")
                                        border.width: 1; border.color: "#111111"
                                    }
                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: (translator.language, Number(hwSwitch.index + 1).toLocaleString(Qt.locale(), 'f', 0))
                                        color: win.stepGroupTextColor(hwSwitch.index); font.pixelSize: 11; font.weight: Font.Black
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor; preventStealing: true
                                    property bool dragged: false; property bool wasActiveOnPress: false; property int lastStep: -1
                                    onPressed: {
                                        backend.setCursorStep(hwSwitch.index)
                                        dragged = false; lastStep = hwSwitch.index
                                        wasActiveOnPress = backend.stepAt(backend.selectedVoice, hwSwitch.index)
                                        backend.beginGesture()
                                        if (!wasActiveOnPress) backend.setStep(backend.selectedVoice, hwSwitch.index, true)
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (!pressed) return
                                        var rowPt = hwSwitch.mapToItem(hwSwitchRow, mouse.x, mouse.y)
                                        var targetStep = win.stepIndexFromRowX(hwSwitchRow, rowPt.x, win.rowHeaderWidth + hwSwitchRow.spacing)
                                        if (targetStep !== lastStep) {
                                            dragged = true
                                            for (var s = Math.min(lastStep, targetStep); s <= Math.max(lastStep, targetStep); ++s)
                                                backend.setStep(backend.selectedVoice, s, true)
                                            lastStep = targetStep; backend.setCursorStep(targetStep)
                                        }
                                    }
                                    onReleased: { if (!dragged && wasActiveOnPress) backend.setStep(backend.selectedVoice, hwSwitch.index, false); backend.endGesture() }
                                    onCanceled: backend.endGesture()
                                }
                            }
                        }
                    }
                }
            }

            // Bottom status bar (full tier only).
            RowLayout {
                visible: win.tier === "full"
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 24
                spacing: 12

                Text {
                    text: qsTr("Space Play/Stop · 1–= Trigger Voices · Arrows Navigate · X/Enter Toggle Step · A Accent · ? Shortcuts")
                    color: "#888898"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true
                }

                Text {
                    visible: backend.statusMessage.length > 0
                    text: backend.statusMessage; color: theme.accent; font.pixelSize: 11; font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: false; spacing: 8
                    Rectangle {
                        height: 22; width: Math.min(220, outDeviceLabel.implicitWidth + 18)
                        radius: Math.min(4, theme.radius); color: "#1c1c24"; border.width: 1; border.color: "#32323e"
                        Text {
                            id: outDeviceLabel
                            anchors.centerIn: parent; width: parent.width - 14; horizontalAlignment: Text.AlignHCenter
                            text: backend.audioOutputName.length > 0
                                  ? (backend.audioOutputCount > 1 ? backend.audioOutputName + " ▸" : backend.audioOutputName)
                                  : qsTr("OUT")
                            color: "#d0d0dc"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleAudioOutput() }
                    }

                    Rectangle {
                        width: 90; height: 8; radius: 2; color: "#1c1c24"; border.width: 1; border.color: "#2e2e3a"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: Math.max(0, Math.min(parent.width - 2, (parent.width - 2) * backend.peakLevel))
                            radius: 1
                            color: backend.peakLevel > 0.85 ? "#E53935" : (backend.peakLevel > 0.6 ? "#FDD835" : theme.accent)
                        }
                    }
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
                width: Math.min(parent.width - 28, 560)
                height: Math.min(parent.height - 28, 500)
                radius: theme.radius
                color: "#16161c"; border.width: 2; border.color: theme.accent

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 20; spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: qsTr("Keyboard Shortcuts"); color: "#ffffff"; font.pixelSize: 17; font.weight: Font.Black }
                        Text { text: "Esc / ?"; color: theme.accent; font.pixelSize: 12; font.family: "monospace" }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c38" }
                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        columns: width > 420 ? 2 : 1
                        columnSpacing: 16; rowSpacing: 6
                        Repeater {
                            model: [
                                { k: "Space", d: qsTr("Start / Stop sequencer") },
                                { k: "1–9, 0, -, =", d: qsTr("Trigger drum voices 1–12 live") },
                                { k: "Up / Down", d: qsTr("Select drum voice") },
                                { k: "Left / Right", d: qsTr("Move step cursor (1–16)") },
                                { k: "X / Enter", d: qsTr("Toggle step under pointer or cursor") },
                                { k: "A", d: qsTr("Toggle accent on step") },
                                { k: "M / S", d: qsTr("Mute / Solo selected voice") },
                                { k: "Ctrl+L", d: qsTr("Toggle rack clock sync") },
                                { k: "O", d: qsTr("Switch audio output device") },
                                { k: "Tab", d: qsTr("Cycle Pattern A / B / A+B") },
                                { k: "B / C", d: qsTr("Copy A→B / Clear current pattern") },
                                { k: "[ / ]", d: qsTr("Adjust tempo (−1 / +1 BPM)") },
                                { k: "Ctrl+R", d: qsTr("Load next preset pattern") },
                                { k: "Ctrl+O / Ctrl+S", d: qsTr("Open / Save .808 pattern") },
                                { k: "Ctrl+E", d: qsTr("Export stereo WAV loop") },
                                { k: "Ctrl+Z / Shift+Z", d: qsTr("Undo / Redo") },
                                { k: "Q", d: qsTr("Quit application") }
                            ]
                            RowLayout {
                                id: shortcutRow
                                required property var modelData
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 124; Layout.preferredHeight: 22
                                    radius: Math.min(4, theme.radius); color: "#23232e"; border.width: 1; border.color: "#383846"
                                    Text { anchors.centerIn: parent; text: shortcutRow.modelData.k; color: theme.accent; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Bold }
                                }
                                Text { Layout.fillWidth: true; text: shortcutRow.modelData.d; color: "#d8d8e4"; font.pixelSize: 11; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
        }

        // Unsaved changes confirmation dialog.
        Rectangle {
            anchors.fill: parent
            visible: win.pendingConfirmAction !== ""
            color: "#cc08080a"

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 28, 420)
                height: 175
                radius: theme.radius; color: "#181820"; border.width: 2; border.color: theme.accent

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 20; spacing: 12
                    Text { Layout.fillWidth: true; text: qsTr("Unsaved pattern changes"); color: "#ffffff"; font.pixelSize: 16; font.weight: Font.Bold }
                    Text { Layout.fillWidth: true; text: qsTr("Save changes to your 808 pattern before continuing?"); color: "#b8b8c8"; font.pixelSize: 13; wrapMode: Text.WordWrap }
                    Item { Layout.fillHeight: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            width: 80; height: 30; radius: theme.radius; color: "#24242e"; border.width: 1; border.color: "#3a3a48"
                            Text { anchors.centerIn: parent; text: qsTr("Cancel"); color: "#e0e0ec"; font.pixelSize: 12; font.weight: Font.DemiBold }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.pendingConfirmAction = "" }
                        }
                        Rectangle {
                            width: 88; height: 30; radius: theme.radius; color: "#381c1c"; border.width: 1; border.color: "#E53935"
                            Text { anchors.centerIn: parent; text: qsTr("Discard"); color: "#ff9f9a"; font.pixelSize: 12; font.weight: Font.Bold }
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    var act = win.pendingConfirmAction
                                    win.pendingConfirmAction = ""
                                    if (act === "quit") { win.pendingConfirmAction = "force_quit"; Qt.quit() }
                                    else if (act === "new") backend.newProject()
                                }
                            }
                        }
                        Rectangle {
                            width: 80; height: 30; radius: theme.radius; color: theme.accent
                            Text { anchors.centerIn: parent; text: qsTr("Save"); color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Bold }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { win.pendingConfirmAction = ""; backend.saveProjectDialog() } }
                        }
                    }
                }
            }
        }
    }
}
