import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 260
    minimumHeight: 165
    visible: true
    title: backend.dirty ? qsTr("303 — %1 *").arg(backend.currentPreset) : qsTr("303 — %1").arg(backend.currentPreset)
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property string pendingConfirmAction: "" // "" | "quit" | "new"

    // Responsive tile density tiers for Hyprland tiling.
    readonly property string tier: {
        if (win.width >= 920 && win.height >= 580) return "full"
        if (win.width >= 580 && win.height >= 380) return "medium"
        if (win.width >= 350 && win.height >= 230) return "compact"
        return "micro"
    }

    function stepGroupColor(step) {
        if (step < 4) return "#00E5FF"  // Acid Cyan
        if (step < 8) return "#39FF14"  // Acid Lime
        if (step < 12) return "#FDD835" // Gold
        return "#FF5252"                // Crimson
    }

    function isBlackKey(semitone) {
        var m = ((semitone % 12) + 12) % 12
        return m === 1 || m === 3 || m === 6 || m === 8 || m === 10
    }

    function requestQuit() {
        if (backend.dirty) win.pendingConfirmAction = "quit"
        else Qt.quit()
    }

    function requestNewProject() {
        if (backend.dirty) win.pendingConfirmAction = "new"
        else backend.newProject()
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
    Shortcut { sequence: "Ctrl+N"; context: Qt.ApplicationShortcut; onActivated: win.requestNewProject() }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: backend.openProjectDialog() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveProjectDialog() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveProjectAsDialog() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: backend.exportWavDialog() }
    Shortcut { sequence: "Ctrl+R"; context: Qt.ApplicationShortcut; onActivated: backend.nextPreset() }
    Shortcut { sequence: "Ctrl+L"; context: Qt.ApplicationShortcut; onActivated: backend.toggleRackSync() }

    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: backend.moveCursorStep(-1) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: backend.moveCursorStep(1) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; onActivated: backend.shiftCursorNote(1) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; onActivated: backend.shiftCursorNote(-1) }
    Shortcut { sequence: "Shift+Up"; context: Qt.ApplicationShortcut; onActivated: backend.setTuning(Math.min(1.0, backend.tuning + 0.5)) }
    Shortcut { sequence: "Shift+Down"; context: Qt.ApplicationShortcut; onActivated: backend.setTuning(Math.max(0.0, backend.tuning - 0.5)) }
    Shortcut { sequence: "0"; context: Qt.ApplicationShortcut; onActivated: backend.setTuning(0.5) }
    Shortcut { sequence: ","; context: Qt.ApplicationShortcut; onActivated: backend.adjustStepGate(backend.cursorStep, -0.10) }
    Shortcut { sequence: "."; context: Qt.ApplicationShortcut; onActivated: backend.adjustStepGate(backend.cursorStep, 0.10) }
    Shortcut { sequence: "Return"; context: Qt.ApplicationShortcut; onActivated: backend.toggleStepActive(backend.cursorStep) }
    Shortcut { sequence: "Enter"; context: Qt.ApplicationShortcut; onActivated: backend.toggleStepActive(backend.cursorStep) }
    Shortcut { sequence: "X"; context: Qt.ApplicationShortcut; onActivated: backend.toggleStepActive(backend.cursorStep) }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: backend.toggleStepAccent(backend.cursorStep) }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: backend.toggleStepSlide(backend.cursorStep) }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; onActivated: backend.cycleStepOctave(backend.cursorStep) }
    Shortcut { sequence: "W"; context: Qt.ApplicationShortcut; onActivated: backend.toggleWaveform() }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; onActivated: backend.generateAcidPattern() }
    Shortcut { sequence: "K"; context: Qt.ApplicationShortcut; onActivated: backend.cycleRootNote(1) }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: backend.cycleScale(1) }
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; onActivated: backend.cycleAudioOutput() }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; onActivated: backend.copyBankAToB() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: backend.clearPattern() }
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; onActivated: backend.cyclePatternMode() }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-1.0) }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(1.0) }
    Shortcut { sequence: "{"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(-5.0) }
    Shortcut { sequence: "}"; context: Qt.ApplicationShortcut; onActivated: backend.adjustBpm(5.0) }

    // Live acid keyboard entry (number keys 1..8 enter scale notes or chromatic C2..C3).
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote) }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 2) }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 3) }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 5) }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 7) }
    Shortcut { sequence: "6"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 8) }
    Shortcut { sequence: "7"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 10) }
    Shortcut { sequence: "8"; context: Qt.ApplicationShortcut; onActivated: backend.enterNoteAtCursor(24 + backend.rootNote + 12) }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // =====================================================================
        // TIER: MICRO (Ultra-compact corner tile: < 350 wide or < 230 tall)
        // Prioritizes: Sync/Play, SAW/SQR, Gen, Hero Cutoff/Resonance/Drive, 16-step LED bar.
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6
            visible: win.tier === "micro"

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 38
                Layout.maximumHeight: 38
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6; anchors.rightMargin: 6
                    spacing: 5

                    Rectangle {
                        width: 34; height: 22; radius: Math.min(4, theme.radius)
                        color: "#00E5FF"
                        Text { anchors.centerIn: parent; text: "303"; color: "#111114"; font.pixelSize: 11; font.weight: Font.Black }
                    }

                    Rectangle {
                        width: 22; height: 22; radius: Math.min(4, theme.radius)
                        color: backend.rackLinked ? "#152b15" : "#1d1d24"
                        border.width: 1; border.color: backend.rackLinked ? "#39FF14" : "#343440"
                        Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: backend.rackLinked ? "#39FF14" : "#6c6c7e" }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleRackSync() }
                    }

                    Rectangle {
                        width: 48; height: 24; radius: Math.min(4, theme.radius)
                        color: backend.playing ? "#2a1818" : "#1f1f27"
                        border.width: 1.5; border.color: backend.playing ? "#E53935" : "#00E5FF"
                        Text { anchors.centerIn: parent; text: backend.playing ? qsTr("STOP") : qsTr("PLAY"); color: "#fff"; font.pixelSize: 10; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                    }

                    Rectangle {
                        width: 38; height: 24; radius: Math.min(4, theme.radius)
                        color: "#1d1d26"; border.width: 1; border.color: "#00E5FF"
                        Text { anchors.centerIn: parent; text: (backend.revision, backend.waveform === 0 ? "SAW" : "SQR"); color: "#00E5FF"; font.pixelSize: 10; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleWaveform() }
                    }

                    Rectangle {
                        Layout.fillWidth: true; height: 24; radius: Math.min(4, theme.radius)
                        color: "#1f2a1f"; border.width: 1; border.color: "#39FF14"
                        Text { anchors.centerIn: parent; text: qsTr("GEN"); color: "#39FF14"; font.pixelSize: 10; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.generateAcidPattern() }
                    }
                }
            }

            // Big Hero Acid Filter Controls (Cutoff, Resonance, Drive).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4

                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 44; implicitWidth: 66; implicitHeight: 78
                        label: qsTr("Cutoff")
                        value: (backend.revision, backend.cutoff)
                        defaultValue: 0.38; capColor: "#00E5FF"
                        valueText: (translator.language, Number(backend.cutoff * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setCutoff(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 44; implicitWidth: 66; implicitHeight: 78
                        label: qsTr("Reso")
                        value: (backend.revision, backend.resonance)
                        defaultValue: 0.62; capColor: "#39FF14"
                        valueText: (translator.language, Number(backend.resonance * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setResonance(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 44; implicitWidth: 66; implicitHeight: 78
                        label: qsTr("Drive")
                        value: (backend.revision, backend.drive)
                        defaultValue: 0.30; capColor: "#FF5252"
                        valueText: (translator.language, Number(backend.drive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setDrive(v) }
                    }
                }
            }

            // Live 16-step sequence strip.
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
                        Layout.fillWidth: true; Layout.fillHeight: true
                        radius: Math.min(3, theme.radius)
                        readonly property bool on: (backend.revision, backend.stepActive(index))
                        readonly property bool acc: (backend.revision, backend.stepAccent(index))
                        readonly property bool playhead: backend.playing && backend.currentStep === index
                        color: on ? (acc ? "#FF5252" : "#00E5FF") : (playhead ? "#303042" : "#1c1c24")
                        border.width: playhead ? 1.5 : 1
                        border.color: playhead ? "#ffffff" : "#2c2c38"
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleStepActive(parent.index) }
                    }
                }
            }
        }

        // =====================================================================
        // TIER: COMPACT (Quarter-tile live acid jam mode: 350..579 or 230..379)
        // Prioritizes: Sync+Key, SAW/SQR, Gen, Hero 6 Acid Knobs, interactive 16-step pitch bar.
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            visible: win.tier === "compact"

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 48
                Layout.maximumHeight: 48
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2; height: 2
                    Rectangle { width: parent.width * 0.34; height: 2; color: "#00E5FF" }
                    Rectangle { width: parent.width * 0.33; height: 2; color: "#39FF14" }
                    Rectangle { width: parent.width * 0.33; height: 2; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8; anchors.rightMargin: 8; anchors.bottomMargin: 2
                    spacing: 6

                    Rectangle {
                        width: 38; height: 24; radius: Math.min(4, theme.radius)
                        color: "#00E5FF"
                        Text { anchors.centerIn: parent; text: "303"; color: "#111114"; font.pixelSize: 12; font.weight: Font.Black }
                    }

                    Rectangle {
                        width: cSyncText.implicitWidth + 16; height: 24; radius: Math.min(4, theme.radius)
                        color: backend.rackLinked ? "#152b15" : "#1d1d24"
                        border.width: 1; border.color: backend.rackLinked ? "#39FF14" : "#343440"
                        Row {
                            anchors.centerIn: parent; spacing: 4
                            Rectangle { width: 6; height: 6; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: backend.rackLinked ? "#39FF14" : "#6c6c7e" }
                            Text {
                                id: cSyncText
                                text: backend.rackLinked ? ("LINK · " + backend.keySignature) : backend.keySignature
                                color: backend.rackLinked ? "#39FF14" : "#00E5FF"
                                font.pixelSize: 10; font.weight: Font.Black
                            }
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleRackSync() }
                    }

                    Rectangle {
                        width: 56; height: 28; radius: theme.radius
                        color: backend.playing ? "#2a1818" : "#1f1f27"
                        border.width: 1.5; border.color: backend.playing ? "#E53935" : "#00E5FF"
                        Text { anchors.centerIn: parent; text: backend.playing ? qsTr("STOP") : qsTr("PLAY"); color: "#fff"; font.pixelSize: 11; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                    }

                    Rectangle {
                        Layout.fillWidth: true; height: 28; radius: Math.min(4, theme.radius)
                        color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                        Text {
                            anchors.fill: parent; anchors.leftMargin: 7; anchors.rightMargin: 7
                            verticalAlignment: Text.AlignVCenter
                            text: (backend.revision, backend.currentPreset) + " ▸"
                            color: "#ededf4"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.nextPreset() }
                    }

                    Rectangle {
                        width: 42; height: 28; radius: Math.min(4, theme.radius)
                        color: "#1d1d26"; border.width: 1; border.color: "#00E5FF"
                        Text { anchors.centerIn: parent; text: (backend.revision, backend.waveform === 0 ? "SAW" : "SQR"); color: "#00E5FF"; font.pixelSize: 10; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleWaveform() }
                    }

                    Rectangle {
                        width: 44; height: 28; radius: Math.min(4, theme.radius)
                        color: "#19291a"; border.width: 1; border.color: "#39FF14"
                        Text { anchors.centerIn: parent; text: qsTr("GEN"); color: "#39FF14"; font.pixelSize: 10; font.weight: Font.Black }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.generateAcidPattern() }
                    }
                }
            }

            // Big Hero Acid Synthesizer Knobs Panel (Cutoff, Reso, EnvMod, Decay, Drive, Level).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                GridLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    columns: win.width >= 450 ? 6 : 3
                    rowSpacing: 4
                    columnSpacing: 4

                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Cutoff"); value: (backend.revision, backend.cutoff); defaultValue: 0.38; capColor: "#00E5FF"
                        valueText: (translator.language, Number(backend.cutoff * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setCutoff(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Reso"); value: (backend.revision, backend.resonance); defaultValue: 0.62; capColor: "#39FF14"
                        valueText: (translator.language, Number(backend.resonance * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setResonance(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Env Mod"); value: (backend.revision, backend.envMod); defaultValue: 0.65; capColor: "#FDD835"
                        valueText: (translator.language, Number(backend.envMod * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setEnvMod(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Decay"); value: (backend.revision, backend.decay); defaultValue: 0.42; capColor: "#FB8C00"
                        valueText: (translator.language, Number(backend.decay * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setDecay(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Drive"); value: (backend.revision, backend.drive); defaultValue: 0.30; capColor: "#FF5252"
                        valueText: (translator.language, Number(backend.drive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setDrive(v) }
                    }
                    RotaryKnob {
                        Layout.fillWidth: true; knobSize: 42; implicitWidth: 62; implicitHeight: 74
                        label: qsTr("Level"); value: (backend.revision, backend.volume); defaultValue: 0.82; capColor: theme.accent
                        valueText: (translator.language, Number(backend.volume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                        onMoved: function(v) { backend.setVolume(v) }
                    }
                }
            }

            // Interactive 16-Step Live Sequence Pitch Strip.
            RowLayout {
                id: compactStepRow
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 54
                Layout.maximumHeight: 54
                spacing: 3

                function stepFromX(xPos) {
                    var idx = Math.floor((xPos / Math.max(1.0, width)) * 16.0)
                    return Math.max(0, Math.min(15, idx))
                }

                Repeater {
                    model: 16
                    Rectangle {
                        id: cStep303
                        required property int index
                        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                        radius: Math.min(4, theme.radius)
                        readonly property bool on: (backend.revision, backend.stepActive(index))
                        readonly property bool acc: (backend.revision, backend.stepAccent(index))
                        readonly property bool sld: (backend.revision, backend.stepSlide(index))
                        readonly property real gateVal: (backend.revision, backend.stepGate(index))
                        readonly property int note: (backend.revision, backend.stepNote(index))
                        readonly property bool playhead: backend.playing && backend.currentStep === index
                        readonly property real pitchNorm: Math.max(0.08, Math.min(1.0, (note - 24) / 36.0))
                        color: playhead ? "#272738" : "#181820"
                        border.width: playhead ? 2 : 1
                        border.color: playhead ? "#ffffff" : (on ? "#00E5FF" : "#2a2a36")

                        // Pitch height & gate width bar.
                        Rectangle {
                            anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.leftMargin: 2; anchors.bottomMargin: 2
                            width: Math.max(4, (parent.width - 4) * (cStep303.sld ? 1.0 : cStep303.gateVal))
                            height: Math.max(4, (parent.height - 16) * cStep303.pitchNorm)
                            visible: cStep303.on
                            radius: 2
                            color: cStep303.acc ? "#FF5252" : "#00E5FF"
                            opacity: 0.72
                        }

                        // Slide dot at top right.
                        Rectangle {
                            anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 3
                            width: 5; height: 5; radius: 3
                            visible: cStep303.on && cStep303.sld
                            color: "#39FF14"
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 3
                            text: cStep303.on ? (backend.revision, backend.stepNoteName(cStep303.index)) : (cStep303.index + 1)
                            color: cStep303.on ? "#ffffff" : "#5e5e70"
                            font.pixelSize: 8; font.weight: Font.Black
                        }

                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor; preventStealing: true
                            property bool paintTarget: true
                            property int lastStep: -1
                            onPressed: {
                                lastStep = cStep303.index
                                paintTarget = !backend.stepActive(cStep303.index)
                                backend.setCursorStep(cStep303.index)
                                backend.beginGesture()
                                backend.setStepActive(cStep303.index, paintTarget)
                            }
                            onPositionChanged: function(m) {
                                if (!pressed) return
                                var pt = cStep303.mapToItem(compactStepRow, m.x, m.y)
                                var targetStep = compactStepRow.stepFromX(pt.x)
                                if (targetStep !== lastStep) {
                                    for (var s = Math.min(lastStep, targetStep); s <= Math.max(lastStep, targetStep); ++s)
                                        backend.setStepActive(s, paintTarget)
                                    lastStep = targetStep
                                    backend.setCursorStep(targetStep)
                                }
                            }
                            onReleased: backend.endGesture()
                            onCanceled: backend.endGesture()
                            onWheel: function(w) {
                                if (w.modifiers & Qt.ShiftModifier) {
                                    backend.adjustStepGate(cStep303.index, w.angleDelta.y > 0 ? 0.06 : -0.06)
                                } else {
                                    backend.shiftStepNote(cStep303.index, w.angleDelta.y > 0 ? 1 : -1)
                                }
                                w.accepted = true
                            }
                        }
                    }
                }
            }
        }

        // =====================================================================
        // TIERS: FULL & MEDIUM (Full Acid Workstation & Half-Tile Sequencer)
        // =====================================================================
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.tier === "full" ? 14 : 8
            spacing: win.tier === "full" ? 10 : 6
            visible: win.tier === "full" || win.tier === "medium"

            // Top Faceplate Header & Transport Bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: win.tier === "full" ? 90 : 70
                Layout.maximumHeight: win.tier === "full" ? 90 : 70
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                Row {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: 2; anchors.rightMargin: 2; height: 3
                    Rectangle { width: parent.width * 0.34; height: 3; color: "#00E5FF" }
                    Rectangle { width: parent.width * 0.33; height: 3; color: "#39FF14" }
                    Rectangle { width: parent.width * 0.33; height: 3; color: theme.accent }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    anchors.topMargin: 6; anchors.bottomMargin: 9
                    spacing: win.tier === "full" ? 10 : 6

                    // Brand, RackLink badge & Preset selector.
                    ColumnLayout {
                        Layout.fillWidth: false
                        Layout.preferredWidth: win.tier === "full" ? 236 : 162
                        spacing: 4

                        RowLayout {
                            spacing: 6
                            Rectangle {
                                width: 42; height: 22; radius: Math.min(4, theme.radius)
                                color: "#00E5FF"
                                Text { anchors.centerIn: parent; text: "303"; color: "#111114"; font.pixelSize: 13; font.weight: Font.Black }
                            }
                            Text {
                                visible: win.tier === "full"
                                Layout.fillWidth: true
                                text: qsTr("Acid Bassline")
                                color: "#00E5FF"; font.pixelSize: 14; font.weight: Font.Bold; elide: Text.ElideRight
                            }
                            Rectangle {
                                Layout.preferredWidth: hdrLinkLbl.implicitWidth + 16; Layout.preferredHeight: 20
                                radius: Math.min(4, theme.radius)
                                color: backend.rackLinked ? "#152b15" : "#1d1d24"
                                border.width: 1; border.color: backend.rackLinked ? "#39FF14" : "#343440"
                                Row {
                                    anchors.centerIn: parent; spacing: 4
                                    Rectangle { width: 6; height: 6; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: backend.rackLinked ? "#39FF14" : "#6c6c7e" }
                                    Text {
                                        id: hdrLinkLbl
                                        text: backend.rackLinked ? qsTr("LINK") : qsTr("SOLO")
                                        color: backend.rackLinked ? "#39FF14" : "#9090a4"
                                        font.pixelSize: 9; font.weight: Font.Black
                                    }
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleRackSync() }
                            }
                        }

                        RowLayout {
                            spacing: 5
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 24
                                radius: Math.min(4, theme.radius); color: "#1d1d24"; border.width: 1; border.color: "#32323e"
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 4
                                    Text {
                                        Layout.fillWidth: true
                                        text: (backend.revision, backend.currentPreset) + (backend.dirty ? " *" : "")
                                        color: "#f0f0f6"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                                    }
                                    Text { text: "▸"; color: "#00E5FF"; font.pixelSize: 11 }
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.nextPreset() }
                            }
                            Rectangle {
                                Layout.preferredWidth: 48; Layout.preferredHeight: 24
                                radius: Math.min(4, theme.radius); color: "#182818"; border.width: 1; border.color: "#39FF14"
                                Text { anchors.centerIn: parent; text: qsTr("Gen"); color: "#39FF14"; font.pixelSize: 11; font.weight: Font.Black }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.generateAcidPattern() }
                            }
                        }
                    }

                    // Start/Stop + LED BPM Display.
                    RowLayout {
                        Layout.fillWidth: false
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 88 : 68
                            Layout.preferredHeight: win.tier === "full" ? 56 : 46
                            radius: theme.radius
                            color: backend.playing ? "#2a1818" : "#1f1f27"
                            border.width: 2; border.color: backend.playing ? "#E53935" : "#00E5FF"
                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 2
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter; spacing: 5
                                    Rectangle { width: 8; height: 8; radius: 4; color: backend.playing ? "#ff3b30" : "#442222" }
                                    Text { text: backend.playing ? qsTr("STOP") : qsTr("START"); color: "#fff"; font.pixelSize: 12; font.weight: Font.Black }
                                }
                                Text { visible: win.tier === "full"; Layout.alignment: Qt.AlignHCenter; text: "Space"; color: "#8a8a98"; font.pixelSize: 10 }
                            }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.primaryAction() }
                        }

                        Rectangle {
                            Layout.preferredWidth: win.tier === "full" ? 96 : 76
                            Layout.preferredHeight: win.tier === "full" ? 56 : 46
                            radius: theme.radius; color: "#09090b"; border.width: 1; border.color: "#2c2c36"
                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 1
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: (translator.language, backend.revision, Number(backend.bpm).toLocaleString(Qt.locale(), 'f', 1))
                                    color: "#00E5FF"; font.pixelSize: win.tier === "full" ? 19 : 15; font.family: "monospace"; font.weight: Font.Black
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

                    // Key / Scale / Lock column.
                    ColumnLayout {
                        Layout.fillWidth: false
                        spacing: 4
                        RowLayout {
                            spacing: 4
                            Rectangle {
                                Layout.preferredWidth: Math.max(82, keySigLbl.implicitWidth + 14)
                                Layout.preferredHeight: 24
                                radius: Math.min(4, theme.radius); color: "#1d1d24"; border.width: 1; border.color: "#00E5FF"
                                Text {
                                    id: keySigLbl; anchors.centerIn: parent
                                    text: (translator.language, backend.revision, backend.keySignature)
                                    color: "#00E5FF"; font.pixelSize: 11; font.weight: Font.Bold
                                }
                                MouseArea {
                                    anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; cursorShape: Qt.PointingHandCursor
                                    onClicked: function(m) {
                                        if (m.button === Qt.RightButton) backend.cycleScale(1)
                                        else backend.cycleRootNote(1)
                                    }
                                }
                            }
                            Rectangle {
                                Layout.preferredWidth: 44; Layout.preferredHeight: 24
                                radius: Math.min(4, theme.radius)
                                color: (backend.revision, backend.scaleLock) ? "#192a2e" : "#1d1d24"
                                border.width: 1; border.color: (backend.revision, backend.scaleLock) ? "#00E5FF" : "#343440"
                                Text {
                                    anchors.centerIn: parent; text: qsTr("LOCK")
                                    color: (backend.revision, backend.scaleLock) ? "#00E5FF" : "#7e7e92"
                                    font.pixelSize: 9; font.weight: Font.Black
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.toggleScaleLock() }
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
                                    width: modelData.chain ? 42 : 28; height: 22; radius: Math.min(4, theme.radius)
                                    readonly property bool active: (backend.revision, modelData.chain ? backend.chainAB : (!backend.chainAB && backend.activeBank === modelData.bank))
                                    color: active ? "#00E5FF" : "#202028"
                                    border.width: 1; border.color: active ? "#00E5FF" : "#343440"
                                    Text {
                                        anchors.centerIn: parent; text: parent.modelData.label
                                        color: parent.active ? "#111114" : "#d0d0dc"; font.pixelSize: 10; font.weight: Font.Black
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
                            Rectangle {
                                visible: win.tier === "full"
                                width: 42; height: 22; radius: Math.min(4, theme.radius)
                                color: "#202028"; border.width: 1; border.color: "#343440"
                                Text { anchors.centerIn: parent; text: qsTr("Clear"); color: "#c8c8d4"; font.pixelSize: 10; font.weight: Font.DemiBold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.clearPattern() }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // File & Export buttons (full tier only).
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
                                id: top303Btn
                                required property var modelData
                                Layout.preferredHeight: 34
                                Layout.preferredWidth: modelData.action === "help" ? 32 : Math.max(54, top303Lbl.implicitWidth + 20)
                                radius: theme.radius
                                color: modelData.accent ? theme.accent : "#202028"
                                border.width: 1; border.color: modelData.accent ? theme.accent : "#343442"
                                Text {
                                    id: top303Lbl; anchors.centerIn: parent; text: top303Btn.modelData.text
                                    color: top303Btn.modelData.accent ? theme.accentForeground : "#e4e4ee"
                                    font.pixelSize: 12; font.weight: Font.Bold
                                }
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var act = top303Btn.modelData.action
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

            // Explicit audio error banner if needed.
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 30
                visible: backend.audioError.length > 0
                radius: theme.radius; color: "#331c1c"; border.width: 1; border.color: "#E53935"
                Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 12; text: backend.audioError; color: "#ff9f9a"; font.pixelSize: 12 }
            }

            // Analog Acid Synthesizer Controls Strip (Waveform + 8 Knobs + Live Oscilloscope).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: win.tier === "full" ? 104 : 84
                Layout.maximumHeight: win.tier === "full" ? 104 : 84
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    spacing: win.tier === "full" ? 10 : 4

                    // Waveform Selector (SAW / SQR).
                    ColumnLayout {
                        Layout.fillWidth: false
                        Layout.preferredWidth: 56
                        spacing: 5
                        Repeater {
                            model: [{ label: "SAW", id: 0 }, { label: "SQR", id: 1 }]
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true; Layout.preferredHeight: 28
                                radius: Math.min(4, theme.radius)
                                readonly property bool active: (backend.revision, backend.waveform === modelData.id)
                                color: active ? "#00E5FF" : "#1e1e28"
                                border.width: 1; border.color: active ? "#00E5FF" : "#343442"
                                Text {
                                    anchors.centerIn: parent; text: parent.modelData.label
                                    color: parent.active ? "#111114" : "#b8b8ca"; font.pixelSize: 11; font.weight: Font.Black
                                }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.setWaveform(parent.modelData.id) }
                            }
                        }
                    }

                    // All 8 iconic TB-303 + Sub + Drive knobs.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: win.tier === "full" ? 4 : 2

                        RotaryKnob {
                            visible: win.tier === "full" || win.width >= 620
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 62 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Tuning"); value: (backend.revision, backend.tuning); defaultValue: 0.5; capColor: "#9898b0"
                            valueText: {
                                var _l = translator.language
                                var st = (backend.tuning - 0.5) * 24.0
                                var prefix = st > 0.05 ? "+" : ""
                                return prefix + Number(st).toLocaleString(Qt.locale(), 'f', 1) + "st"
                            }
                            onMoved: function(v) { backend.setTuning(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 44 : 34
                            implicitWidth: win.tier === "full" ? 68 : 50; implicitHeight: win.tier === "full" ? 78 : 62
                            label: qsTr("Cutoff"); value: (backend.revision, backend.cutoff); defaultValue: 0.38; capColor: "#00E5FF"
                            valueText: (translator.language, Number(backend.cutoff * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setCutoff(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 44 : 34
                            implicitWidth: win.tier === "full" ? 68 : 50; implicitHeight: win.tier === "full" ? 78 : 62
                            label: qsTr("Reso"); value: (backend.revision, backend.resonance); defaultValue: 0.62; capColor: "#39FF14"
                            valueText: (translator.language, Number(backend.resonance * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setResonance(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 64 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Env Mod"); value: (backend.revision, backend.envMod); defaultValue: 0.65; capColor: "#FDD835"
                            valueText: (translator.language, Number(backend.envMod * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setEnvMod(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 64 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Decay"); value: (backend.revision, backend.decay); defaultValue: 0.42; capColor: "#FB8C00"
                            valueText: (translator.language, Number(backend.decay * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setDecay(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 64 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Accent"); value: (backend.revision, backend.accent); defaultValue: 0.72; capColor: "#E53935"
                            valueText: (translator.language, Number(backend.accent * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setAccent(v) }
                        }
                        RotaryKnob {
                            visible: win.tier === "full" || win.width >= 680
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 62 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Sub"); value: (backend.revision, backend.subOsc); defaultValue: 0.25; capColor: "#B388FF"
                            valueText: (translator.language, Number(backend.subOsc * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setSubOsc(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 64 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Drive"); value: (backend.revision, backend.drive); defaultValue: 0.30; capColor: "#FF5252"
                            valueText: (translator.language, Number(backend.drive * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setDrive(v) }
                        }
                        RotaryKnob {
                            Layout.fillWidth: true
                            knobSize: win.tier === "full" ? 40 : 34
                            implicitWidth: win.tier === "full" ? 64 : 50; implicitHeight: win.tier === "full" ? 74 : 62
                            label: qsTr("Level"); value: (backend.revision, backend.volume); defaultValue: 0.82; capColor: theme.accent
                            valueText: (translator.language, Number(backend.volume * 100).toLocaleString(Qt.locale(), 'f', 0) + "%")
                            onMoved: function(v) { backend.setVolume(v) }
                        }
                    }

                    // Live Acid Oscilloscope Display (full tier).
                    Rectangle {
                        visible: win.tier === "full"
                        Layout.fillWidth: false
                        Layout.preferredWidth: 164
                        Layout.preferredHeight: 74
                        radius: theme.radius
                        color: "#090a0e"
                        border.width: 1; border.color: "#282c38"

                        Canvas {
                            id: scopeCanvas
                            anchors.fill: parent
                            anchors.margins: 4

                            Connections {
                                target: backend
                                function onPeakLevelChanged() {
                                    if (win.tier === "full" && scopeCanvas.visible)
                                        scopeCanvas.requestPaint()
                                }
                                function onStateChanged() {
                                    if (win.tier === "full" && scopeCanvas.visible)
                                        scopeCanvas.requestPaint()
                                }
                            }

                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)

                                // Subtle center grid line.
                                ctx.strokeStyle = "#1c222e"
                                ctx.lineWidth = 1
                                ctx.beginPath()
                                ctx.moveTo(0, height * 0.5)
                                ctx.lineTo(width, height * 0.5)
                                ctx.stroke()

                                var samples = backend.scopeSamples
                                var hasSignal = backend.peakLevel > 0.015
                                ctx.strokeStyle = "#00E5FF"
                                ctx.lineWidth = 2
                                ctx.beginPath()
                                var count = 64
                                for (var i = 0; i < count; ++i) {
                                    var x = (i / (count - 1)) * width
                                    var yNorm = 0.0
                                    if (hasSignal && samples && i < samples.length) {
                                        yNorm = samples[i]
                                    } else {
                                        // Stylized preview of current waveform & cutoff filter slope when idle.
                                        var ph = (i / count) * 2.0
                                        ph = ph - Math.floor(ph)
                                        var raw = backend.waveform === 0 ? (2.0 * ph - 1.0) : (ph < 0.44 ? 0.8 : -0.8)
                                        var smooth = 0.25 + backend.cutoff * 0.75
                                        yNorm = raw * 0.55 * smooth + Math.sin(i * 0.65) * backend.resonance * 0.25
                                    }
                                    var y = height * 0.5 - Math.max(-0.92, Math.min(0.92, yNorm)) * (height * 0.44)
                                    if (i === 0) ctx.moveTo(x, y)
                                    else ctx.lineTo(x, y)
                                }
                                ctx.stroke()
                            }
                        }

                        Text {
                            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
                            text: backend.midiNoteName(backend.lastPlayedNote)
                            color: "#00E5FF"; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Black
                            opacity: 0.85
                        }
                    }
                }
            }

            // Main 16-Step Acid Sequencer Matrix (Pitch Columns + Gate + Octave + Accent + Slide).
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "#141418"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                RowLayout {
                    id: stepMatrixRow
                    anchors.fill: parent
                    anchors.margins: win.tier === "full" ? 10 : 6
                    spacing: win.tier === "full" ? 5 : 3

                    function stepFromX(xPos) {
                        var idx = Math.floor((xPos / Math.max(1.0, width)) * 16.0)
                        return Math.max(0, Math.min(15, idx))
                    }

                    Repeater {
                        model: 16

                        Rectangle {
                            id: stepCol
                            required property int index
                            readonly property int sIdx: index
                            readonly property bool on: (backend.revision, backend.stepActive(sIdx))
                            readonly property int note: (backend.revision, backend.stepNote(sIdx))
                            readonly property bool acc: (backend.revision, backend.stepAccent(sIdx))
                            readonly property bool sld: (backend.revision, backend.stepSlide(sIdx))
                            readonly property real gateVal: (backend.revision, backend.stepGate(sIdx))
                            readonly property bool isPlayhead: backend.playing && backend.currentStep === sIdx
                            readonly property bool isCursor: backend.cursorStep === sIdx
                            readonly property real pitchNorm: Math.max(0.05, Math.min(1.0, (note - 24) / 36.0))
                            property bool editingGate: false

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.fillHeight: true
                            radius: Math.min(4, theme.radius)
                            color: isPlayhead ? "#222434" : (sIdx % 4 === 0 ? "#1b1b24" : "#17171f")
                            border.width: isCursor ? 2 : 1
                            border.color: isCursor ? theme.accent : (isPlayhead ? "#00E5FF" : "#292935")

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: win.tier === "full" ? 5 : 3
                                spacing: 4

                                // Step header & playhead LED.
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: false
                                    Layout.preferredHeight: 16
                                    spacing: 3
                                    Rectangle {
                                        width: 6; height: 6; radius: 3
                                        color: stepCol.isPlayhead ? "#39FF14" : (stepCol.on ? "#00E5FF" : "#2c2c38")
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignRight
                                        text: stepCol.sIdx + 1
                                        color: stepCol.isPlayhead ? "#ffffff" : win.stepGroupColor(stepCol.sIdx)
                                        font.pixelSize: 10; font.weight: Font.Black
                                    }
                                }

                                // Interactive vertical pitch & horizontal gate bar (drag up/down = pitch, drag left/right = gate).
                                Item {
                                    id: pitchArea
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Math.min(3, theme.radius)
                                        color: "#0e0e14"
                                        border.width: 1
                                        border.color: stepCol.editingGate ? "#FDD835" : "#242432"

                                        // Octave reference lines.
                                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; y: parent.height * 0.33; height: 1; color: "#1d1d29" }
                                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; y: parent.height * 0.66; height: 1; color: "#1d1d29" }

                                        // Ghost full-width pitch silhouette so pitch height stays unmistakable even on short gates.
                                        Rectangle {
                                            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 2
                                            height: Math.max(8, (parent.height - 4) * stepCol.pitchNorm)
                                            radius: 2
                                            color: stepCol.on ? (stepCol.acc ? "#FF5252" : "#00E5FF") : "#2a2a38"
                                            opacity: stepCol.on ? 0.14 : 0.08
                                        }

                                        // Filled pitch + gate bar (height = pitch, width = gate length!).
                                        Rectangle {
                                            anchors.left: parent.left; anchors.bottom: parent.bottom
                                            anchors.leftMargin: 2; anchors.bottomMargin: 2
                                            width: Math.max(6, (parent.width - 4) * (stepCol.sld ? 1.0 : stepCol.gateVal))
                                            height: Math.max(8, (parent.height - 4) * stepCol.pitchNorm)
                                            radius: 2
                                            color: stepCol.on ? (stepCol.acc ? "#FF5252" : "#00E5FF") : "#2a2a38"
                                            opacity: stepCol.on ? (stepCol.isPlayhead ? 1.0 : 0.80) : 0.35

                                            // Right-edge gate handle indicator.
                                            Rectangle {
                                                visible: stepCol.on
                                                anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
                                                width: 2; radius: 1
                                                color: stepCol.sld ? "#39FF14" : (stepCol.editingGate ? "#FDD835" : "#ffffff")
                                                opacity: stepCol.editingGate ? 1.0 : 0.65
                                            }
                                        }

                                        // Crisp note badge + live gate readout while editing gate.
                                        Column {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            anchors.top: parent.top; anchors.topMargin: 4
                                            spacing: 1
                                            Text {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                text: (backend.revision, backend.stepNoteName(stepCol.sIdx))
                                                color: stepCol.on ? "#ffffff" : "#626274"
                                                font.pixelSize: win.tier === "full" ? 11 : 9
                                                font.family: "monospace"
                                                font.weight: Font.Black
                                            }
                                            Text {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                visible: stepCol.editingGate || (stepCol.on && !stepCol.sld && Math.abs(stepCol.gateVal - 0.58) > 0.025)
                                                text: stepCol.sld ? qsTr("TIE") : (Math.round(stepCol.gateVal * 100) + "%")
                                                color: stepCol.editingGate ? "#FDD835" : "#a6a6be"
                                                font.pixelSize: 8
                                                font.family: "monospace"
                                                font.weight: Font.Bold
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: pitchMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: dragAxis === "gate" ? Qt.SizeHorCursor : Qt.SizeVerCursor
                                        preventStealing: true

                                        property real pressX: 0
                                        property real pressY: 0
                                        property real startGate: 0.58
                                        property string dragAxis: "" // "" | "pitch" | "gate"

                                        function noteFromY(my) {
                                            var norm = 1.0 - Math.max(0.0, Math.min(1.0, my / Math.max(1.0, pitchArea.height)))
                                            return Math.round(24 + norm * 36)
                                        }
                                        onPressed: function(m) {
                                            pressX = m.x
                                            pressY = m.y
                                            startGate = stepCol.gateVal
                                            dragAxis = ""
                                            backend.setCursorStep(stepCol.sIdx)
                                            backend.beginGesture()
                                        }
                                        onPositionChanged: function(m) {
                                            if (!pressed) return
                                            var dx = m.x - pressX
                                            var dy = m.y - pressY
                                            if (dragAxis === "" && (Math.abs(dx) >= 4 || Math.abs(dy) >= 4)) {
                                                dragAxis = Math.abs(dx) > Math.abs(dy) ? "gate" : "pitch"
                                                if (dragAxis === "gate")
                                                    stepCol.editingGate = true
                                            }
                                            if (dragAxis === "gate") {
                                                var span = Math.max(46.0, pitchArea.width * 1.15)
                                                var nextGate = Math.max(0.10, Math.min(1.00, startGate + dx / span))
                                                backend.setStepGate(stepCol.sIdx, nextGate)
                                            } else if (dragAxis === "pitch") {
                                                backend.setStepNote(stepCol.sIdx, noteFromY(m.y))
                                            }
                                        }
                                        onReleased: function(m) {
                                            if (dragAxis === "")
                                                backend.setStepNote(stepCol.sIdx, noteFromY(m.y))
                                            stepCol.editingGate = false
                                            dragAxis = ""
                                            backend.endGesture()
                                        }
                                        onCanceled: {
                                            stepCol.editingGate = false
                                            dragAxis = ""
                                            backend.endGesture()
                                        }
                                        onWheel: function(w) {
                                            backend.setCursorStep(stepCol.sIdx)
                                            if (w.modifiers & Qt.ShiftModifier) {
                                                var d = w.pixelDelta.y !== 0 ? (-w.pixelDelta.y / 320.0) : (-w.angleDelta.y / 2400.0)
                                                d = Math.max(-0.08, Math.min(0.08, d))
                                                backend.adjustStepGate(stepCol.sIdx, d)
                                            } else {
                                                backend.shiftStepNote(stepCol.sIdx, w.angleDelta.y > 0 ? 1 : -1)
                                            }
                                            w.accepted = true
                                        }
                                    }
                                }

                                // Direct Per-Step Gate Length Bar (drag left/right, hover+scroll, double-click resets).
                                Item {
                                    id: gateStrip
                                    Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 13
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 2
                                        color: "#0e0e14"
                                        border.width: 1
                                        border.color: (gateMouse.pressed || gateMouse.containsMouse) ? "#FDD835" : "#252534"
                                        Rectangle {
                                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                                            width: Math.max(3, (parent.width - 2) * (stepCol.sld ? 1.0 : stepCol.gateVal))
                                            radius: 1
                                            color: stepCol.sld ? "#39FF14"
                                                 : ((gateMouse.pressed || gateMouse.containsMouse) ? "#FDD835"
                                                 : (stepCol.on ? (stepCol.acc ? "#FF5252" : "#00E5FF") : "#323244"))
                                            opacity: stepCol.on ? 0.85 : 0.35
                                        }
                                        Text {
                                            anchors.centerIn: parent
                                            visible: gateMouse.pressed || gateMouse.containsMouse
                                            text: stepCol.sld ? qsTr("TIE") : (Math.round(stepCol.gateVal * 100) + "%")
                                            color: "#ffffff"
                                            font.pixelSize: 8; font.family: "monospace"; font.weight: Font.Black
                                        }
                                    }
                                    MouseArea {
                                        id: gateMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.SizeHorCursor
                                        preventStealing: true
                                        function setFromX(mx) {
                                            var norm = Math.max(0.10, Math.min(1.00, mx / Math.max(1.0, gateStrip.width)))
                                            backend.setStepGate(stepCol.sIdx, norm)
                                        }
                                        onPressed: function(m) {
                                            stepCol.editingGate = true
                                            backend.setCursorStep(stepCol.sIdx)
                                            backend.beginGesture()
                                            setFromX(m.x)
                                        }
                                        onPositionChanged: function(m) {
                                            if (pressed) setFromX(m.x)
                                        }
                                        onReleased: { stepCol.editingGate = false; backend.endGesture() }
                                        onCanceled: { stepCol.editingGate = false; backend.endGesture() }
                                        onDoubleClicked: backend.setStepGate(stepCol.sIdx, 0.58)
                                        onWheel: function(w) {
                                            backend.setCursorStep(stepCol.sIdx)
                                            var d = 0.0
                                            if (w.pixelDelta.y !== 0) d = -w.pixelDelta.y / 320.0
                                            else if (w.angleDelta.y !== 0) d = -w.angleDelta.y / 2400.0
                                            d = Math.max(-0.08, Math.min(0.08, d))
                                            backend.adjustStepGate(stepCol.sIdx, d)
                                            w.accepted = true
                                        }
                                    }
                                }

                                // Gate ON/OFF button with 808-style click & drag painting across steps!
                                Rectangle {
                                    id: onBtn
                                    Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 22
                                    radius: Math.min(3, theme.radius)
                                    color: stepCol.on ? "#00E5FF" : "#22222c"
                                    border.width: 1; border.color: stepCol.on ? "#80f2ff" : "#343444"
                                    Text {
                                        anchors.centerIn: parent
                                        text: stepCol.on ? qsTr("ON") : "—"
                                        color: stepCol.on ? "#111114" : "#7a7a8e"
                                        font.pixelSize: 9; font.weight: Font.Black
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        preventStealing: true
                                        property bool paintTarget: true
                                        property int lastStep: -1
                                        onPressed: {
                                            lastStep = stepCol.sIdx
                                            paintTarget = !backend.stepActive(stepCol.sIdx)
                                            backend.setCursorStep(stepCol.sIdx)
                                            backend.beginGesture()
                                            backend.setStepActive(stepCol.sIdx, paintTarget)
                                        }
                                        onPositionChanged: function(m) {
                                            if (!pressed) return
                                            var pt = onBtn.mapToItem(stepMatrixRow, m.x, m.y)
                                            var targetStep = stepMatrixRow.stepFromX(pt.x)
                                            if (targetStep !== lastStep) {
                                                for (var s = Math.min(lastStep, targetStep); s <= Math.max(lastStep, targetStep); ++s)
                                                    backend.setStepActive(s, paintTarget)
                                                lastStep = targetStep
                                                backend.setCursorStep(targetStep)
                                            }
                                        }
                                        onReleased: backend.endGesture()
                                        onCanceled: backend.endGesture()
                                    }
                                }

                                // Octave jump button (full tier).
                                Rectangle {
                                    visible: win.tier === "full"
                                    Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 20
                                    radius: Math.min(3, theme.radius)
                                    color: "#1e1e28"; border.width: 1; border.color: "#323240"
                                    Text {
                                        anchors.centerIn: parent
                                        text: stepCol.note >= 48 ? "+OCT" : (stepCol.note >= 36 ? "MID" : "LOW")
                                        color: stepCol.note >= 48 ? "#FDD835" : "#9c9cb0"
                                        font.pixelSize: 8; font.weight: Font.Bold
                                    }
                                    MouseArea {
                                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                        onClicked: { backend.setCursorStep(stepCol.sIdx); backend.cycleStepOctave(stepCol.sIdx) }
                                    }
                                }

                                // Accent (AC) & Slide (SL) toggles.
                                RowLayout {
                                    Layout.fillWidth: true; Layout.fillHeight: false; Layout.preferredHeight: 20
                                    spacing: 3
                                    Rectangle {
                                        Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(3, theme.radius)
                                        color: stepCol.acc ? "#E53935" : "#22222c"
                                        Text { anchors.centerIn: parent; text: "A"; color: stepCol.acc ? "#ffffff" : "#88889c"; font.pixelSize: 9; font.weight: Font.Black }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { backend.setCursorStep(stepCol.sIdx); backend.toggleStepAccent(stepCol.sIdx) } }
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true; Layout.fillHeight: true; radius: Math.min(3, theme.radius)
                                        color: stepCol.sld ? "#39FF14" : "#22222c"
                                        Text { anchors.centerIn: parent; text: "S"; color: stepCol.sld ? "#111114" : "#88889c"; font.pixelSize: 9; font.weight: Font.Black }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { backend.setCursorStep(stepCol.sIdx); backend.toggleStepSlide(stepCol.sIdx) } }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 2-Octave Interactive Bass Mini Keyboard (full tier only).
            Rectangle {
                visible: win.tier === "full"
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.preferredHeight: 54
                Layout.maximumHeight: 54
                color: "#151519"
                radius: theme.radius
                border.width: 1; border.color: "#282832"

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 2

                    Repeater {
                        model: 25 // C1 (24) .. C3 (48)
                        Rectangle {
                            id: kbdKey
                            required property int index
                            readonly property int midi: 24 + index
                            readonly property bool black: win.isBlackKey(midi)
                            readonly property bool inScale: (backend.revision, backend.isMidiInScale(midi))
                            readonly property bool activeNote: backend.lastPlayedNote === midi && (backend.playing || backend.peakLevel > 0.04)
                            readonly property bool cursorNote: (backend.revision, backend.stepNote(backend.cursorStep) === midi)

                            Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.fillHeight: true
                            radius: Math.min(3, theme.radius)
                            color: activeNote ? "#00E5FF"
                                 : (cursorNote ? "#25444e"
                                 : (black ? (inScale ? "#1d222c" : "#121218")
                                          : (inScale ? "#2c2e3a" : "#1c1c24")))
                            border.width: cursorNote ? 2 : 1
                            border.color: activeNote ? "#ffffff" : (cursorNote ? theme.accent : (inScale ? "#3a4554" : "#24242e"))

                            // Scale degree indicator dot.
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.top: parent.top; anchors.topMargin: 4
                                width: 5; height: 5; radius: 3
                                visible: kbdKey.inScale
                                color: (kbdKey.midi % 12 === backend.rootNote) ? "#39FF14" : "#00E5FF"
                                opacity: kbdKey.activeNote ? 1.0 : 0.7
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.bottom: parent.bottom; anchors.bottomMargin: 4
                                text: backend.midiNoteName(kbdKey.midi)
                                color: kbdKey.activeNote ? "#111114" : (kbdKey.inScale ? "#d4d4e4" : "#5e5e70")
                                font.pixelSize: 9; font.family: "monospace"; font.weight: Font.Bold
                            }

                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                onClicked: backend.enterNoteAtCursor(kbdKey.midi)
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
                spacing: 10

                Text {
                    text: qsTr("Space Play/Stop · Arrows Step/Pitch · X Gate · A Accent · S Slide · G Generate · W Saw/Sqr · ? Shortcuts")
                    color: "#888898"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true
                }

                Text {
                    visible: backend.statusMessage.length > 0
                    text: backend.statusMessage; color: "#00E5FF"; font.pixelSize: 11; font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: false; spacing: 8
                    Rectangle {
                        height: 22; width: Math.min(200, out303Lbl.implicitWidth + 18)
                        radius: Math.min(4, theme.radius); color: "#1c1c24"; border.width: 1; border.color: "#32323e"
                        Text {
                            id: out303Lbl; anchors.centerIn: parent; width: parent.width - 14; horizontalAlignment: Text.AlignHCenter
                            text: backend.audioOutputName.length > 0 ? backend.audioOutputName : qsTr("OUT")
                            color: "#d0d0dc"; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: backend.cycleAudioOutput() }
                    }
                    Rectangle {
                        width: 84; height: 8; radius: 2; color: "#1c1c24"; border.width: 1; border.color: "#2e2e3a"
                        Rectangle {
                            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1
                            width: Math.max(0, Math.min(parent.width - 2, (parent.width - 2) * backend.peakLevel))
                            color: backend.peakLevel > 0.85 ? "#E53935" : "#00E5FF"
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
                width: Math.min(parent.width - 28, 540)
                height: Math.min(parent.height - 28, 460)
                radius: theme.radius; color: "#16161c"; border.width: 2; border.color: "#00E5FF"

                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 20; spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: qsTr("Keyboard Shortcuts"); color: "#ffffff"; font.pixelSize: 17; font.weight: Font.Black }
                        Text { text: "Esc / ?"; color: "#00E5FF"; font.pixelSize: 12; font.family: "monospace" }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c38" }
                    GridLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        columns: width > 420 ? 2 : 1
                        columnSpacing: 14; rowSpacing: 6
                        Repeater {
                            model: [
                                { k: "Space", d: qsTr("Start / Stop sequencer") },
                                { k: "Left / Right", d: qsTr("Move step cursor (1–16)") },
                                { k: "Up / Down", d: qsTr("Shift step pitch up / down") },
                                { k: "Shift+Up/Dn", d: qsTr("Tune synth −1 / +1 octave (0 resets)") },
                                { k: "1–8", d: qsTr("Enter scale notes at cursor") },
                                { k: "X / Enter", d: qsTr("Toggle step gate") },
                                { k: ", / .", d: qsTr("Shorten / lengthen step gate") },
                                { k: "A / S", d: qsTr("Toggle Accent / Slide on step") },
                                { k: "U", d: qsTr("Cycle step octave") },
                                { k: "W", d: qsTr("Toggle Saw / Square waveform") },
                                { k: "G", d: qsTr("Generate acid bassline in key") },
                                { k: "K / L", d: qsTr("Cycle root key / scale") },
                                { k: "Ctrl+L", d: qsTr("Toggle rack clock sync") },
                                { k: "Tab", d: qsTr("Cycle Pattern A / B / A+B") },
                                { k: "Ctrl+R", d: qsTr("Load next built-in preset") },
                                { k: "Ctrl+O / Ctrl+S", d: qsTr("Open / Save .303 pattern") },
                                { k: "Ctrl+E", d: qsTr("Export stereo WAV loop") },
                                { k: "Q", d: qsTr("Quit application") }
                            ]
                            RowLayout {
                                id: s303Row
                                required property var modelData
                                Layout.fillWidth: true; spacing: 8
                                Rectangle {
                                    Layout.preferredWidth: 118; Layout.preferredHeight: 22
                                    radius: Math.min(4, theme.radius); color: "#23232e"; border.width: 1; border.color: "#383846"
                                    Text { anchors.centerIn: parent; text: s303Row.modelData.k; color: "#00E5FF"; font.pixelSize: 10; font.family: "monospace"; font.weight: Font.Bold }
                                }
                                Text { Layout.fillWidth: true; text: s303Row.modelData.d; color: "#d8d8e4"; font.pixelSize: 11; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
        }

        // Unsaved changes dialog.
        Rectangle {
            anchors.fill: parent
            visible: win.pendingConfirmAction !== ""
            color: "#cc08080a"

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 28, 400)
                height: 170
                radius: theme.radius; color: "#181820"; border.width: 2; border.color: "#00E5FF"
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 18; spacing: 12
                    Text { Layout.fillWidth: true; text: qsTr("Unsaved bassline changes"); color: "#fff"; font.pixelSize: 15; font.weight: Font.Bold }
                    Text { Layout.fillWidth: true; text: qsTr("Save changes to your 303 pattern before continuing?"); color: "#b8b8c8"; font.pixelSize: 12; wrapMode: Text.WordWrap }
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
                                    else if (act === "new") backend.newProject()
                                }
                            }
                        }
                        Rectangle {
                            width: 78; height: 30; radius: theme.radius; color: theme.accent
                            Text { anchors.centerIn: parent; text: qsTr("Save"); color: theme.accentForeground; font.pixelSize: 12; font.weight: Font.Bold }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { win.pendingConfirmAction = ""; backend.saveProjectDialog() } }
                        }
                    }
                }
            }
        }
    }
}
