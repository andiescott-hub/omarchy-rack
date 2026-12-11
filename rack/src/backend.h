#pragma once

#include "audiobus.h"
#include "filepicker.h"
#include "fxdsp.h"
#include "hyprland.h"
#include "pulseoutput.h"
#include "rackhub.h"
#include "rackprotocol.h"

#include <QAudioDevice>
#include <QHash>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMutex>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <atomic>
#include <memory>

struct RackUndoSnapshot {
    double bpm = 124.0;
    double swing = 0.0;
    int rootNote = 9;
    QString scale = QStringLiteral("minor");
    int activeBank = 0;
    bool chainAB = false;
    double masterVolume = 0.85;
    QString sessionName;
    TapeDelayParams tape;
    ChorusParams chorus;

    bool operator==(const RackUndoSnapshot &other) const;
    bool operator!=(const RackUndoSnapshot &other) const { return !(*this == other); }
};

struct PendingRestore {
    QString appId;
    double volume = 0.85;
    bool muted = false;
    bool solo = false;
    int routeMode = RackAudioBus::RouteMain;
    double sendTape = 0.0;
    double sendChorus = 0.0;
    QString stateJson;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY transportChanged)
    Q_PROPERTY(int currentStep READ currentStep NOTIFY stepChanged)
    Q_PROPERTY(int currentBar READ currentBar NOTIFY stepChanged)
    Q_PROPERTY(int playingBank READ playingBank NOTIFY stepChanged)
    Q_PROPERTY(double bpm READ bpm WRITE setBpm NOTIFY stateChanged)
    Q_PROPERTY(double swing READ swing WRITE setSwing NOTIFY stateChanged)
    Q_PROPERTY(int rootNote READ rootNote WRITE setRootNote NOTIFY stateChanged)
    Q_PROPERTY(QString rootNoteName READ rootNoteName NOTIFY stateChanged)
    Q_PROPERTY(QString scale READ scale WRITE setScale NOTIFY stateChanged)
    Q_PROPERTY(QString scaleLabel READ scaleLabel NOTIFY stateChanged)
    Q_PROPERTY(QString keySignature READ keySignature NOTIFY stateChanged)
    Q_PROPERTY(int activeBank READ activeBank WRITE setPatternBank NOTIFY stateChanged)
    Q_PROPERTY(bool chainAB READ chainAB WRITE setChainAB NOTIFY stateChanged)
    Q_PROPERTY(double masterVolume READ masterVolume WRITE setMasterVolume NOTIFY stateChanged)
    Q_PROPERTY(double masterPeak READ masterPeak NOTIFY metersChanged)
    Q_PROPERTY(int meterTick READ meterTick NOTIFY metersChanged)
    Q_PROPERTY(int mixTick READ mixTick NOTIFY mixChanged)
    Q_PROPERTY(int metaTick READ metaTick NOTIFY metaChanged)
    Q_PROPERTY(QString sessionName READ sessionName NOTIFY stateChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY fileChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStackChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoStackChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString hubError READ hubError NOTIFY hubErrorChanged)
    Q_PROPERTY(bool dbusActive READ dbusActive CONSTANT)
    Q_PROPERTY(bool hyprlandAvailable READ hyprlandAvailable CONSTANT)
    Q_PROPERTY(QVariantList instruments READ instrumentsVariant NOTIFY instrumentsChanged)
    Q_PROPERTY(int instrumentCount READ instrumentCount NOTIFY instrumentsChanged)
    Q_PROPERTY(int selectedInstrument READ selectedInstrument WRITE selectInstrument NOTIFY selectedInstrumentChanged)
    Q_PROPERTY(QVariantList availableLaunchers READ availableLaunchersVariant NOTIFY launchersChanged)
    Q_PROPERTY(int revision READ revision NOTIFY stateChanged)

    // Bus A — Tape Delay FX properties.
    Q_PROPERTY(int tapeSyncDivision READ tapeSyncDivision WRITE setTapeSyncDivision NOTIFY fxChanged)
    Q_PROPERTY(QString tapeSyncLabel READ tapeSyncLabel NOTIFY fxChanged)
    Q_PROPERTY(double tapeTimeMs READ tapeTimeMs WRITE setTapeTimeMs NOTIFY fxChanged)
    Q_PROPERTY(double tapeFeedback READ tapeFeedback WRITE setTapeFeedback NOTIFY fxChanged)
    Q_PROPERTY(double tapeWow READ tapeWow WRITE setTapeWow NOTIFY fxChanged)
    Q_PROPERTY(double tapeTone READ tapeTone WRITE setTapeTone NOTIFY fxChanged)
    Q_PROPERTY(double tapeDrive READ tapeDrive WRITE setTapeDrive NOTIFY fxChanged)
    Q_PROPERTY(double tapeSpread READ tapeSpread WRITE setTapeSpread NOTIFY fxChanged)
    Q_PROPERTY(double tapeSendToChorus READ tapeSendToChorus WRITE setTapeSendToChorus NOTIFY fxChanged)
    Q_PROPERTY(double tapeReturnLevel READ tapeReturnLevel WRITE setTapeReturnLevel NOTIFY fxChanged)
    Q_PROPERTY(bool tapeMuted READ tapeMuted NOTIFY fxChanged)
    Q_PROPERTY(bool tapeSolo READ tapeSolo NOTIFY fxChanged)
    Q_PROPERTY(bool tapeAudible READ isTapeBusAudible NOTIFY fxChanged)
    Q_PROPERTY(double tapePeak READ tapePeak NOTIFY metersChanged)

    // Bus B — Analog BBD Chorus FX properties.
    Q_PROPERTY(int chorusMode READ chorusMode WRITE setChorusMode NOTIFY fxChanged)
    Q_PROPERTY(QString chorusModeLabel READ chorusModeLabel NOTIFY fxChanged)
    Q_PROPERTY(double chorusRate READ chorusRate WRITE setChorusRate NOTIFY fxChanged)
    Q_PROPERTY(double chorusDepth READ chorusDepth WRITE setChorusDepth NOTIFY fxChanged)
    Q_PROPERTY(double chorusWidth READ chorusWidth WRITE setChorusWidth NOTIFY fxChanged)
    Q_PROPERTY(double chorusTone READ chorusTone WRITE setChorusTone NOTIFY fxChanged)
    Q_PROPERTY(double chorusReturnLevel READ chorusReturnLevel WRITE setChorusReturnLevel NOTIFY fxChanged)
    Q_PROPERTY(bool chorusMuted READ chorusMuted NOTIFY fxChanged)
    Q_PROPERTY(bool chorusSolo READ chorusSolo NOTIFY fxChanged)
    Q_PROPERTY(bool chorusAudible READ isChorusBusAudible NOTIFY fxChanged)
    Q_PROPERTY(double chorusPeak READ chorusPeak NOTIFY metersChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, bool enableDBus = true,
                     const QString &hyprctlPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    bool playing() const { return m_clock.playing; }
    int currentStep() const { return m_currentStep; }
    int currentBar() const { return m_currentBar; }
    int playingBank() const { return m_playingBank; }
    double bpm() const { return m_clock.bpm; }
    double swing() const { return m_clock.swing; }
    int rootNote() const { return m_clock.rootNote; }
    QString rootNoteName() const { return RackProtocol::noteName(m_clock.rootNote); }
    QString scale() const { return m_clock.scale; }
    QString scaleLabel() const { return RackProtocol::scaleDisplayName(m_clock.scale); }
    QString keySignature() const { return rootNoteName() + " " + scaleLabel(); }
    int activeBank() const { return m_clock.activeBank; }
    bool chainAB() const { return m_clock.chainAB; }
    double masterVolume() const { return m_clock.masterVolume; }
    double masterPeak() const { return m_masterPeak; }
    int meterTick() const { return m_meterTick; }
    int mixTick() const { return m_mixTick; }
    int metaTick() const { return m_metaTick; }
    QString sessionName() const { return m_sessionName; }
    QString filePath() const { return m_filePath; }
    bool dirty() const { return m_dirty; }
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    QString statusMessage() const { return m_statusMessage; }
    QString hubError() const { return m_hub->dbusError(); }
    bool dbusActive() const { return m_hub->dbusActive(); }
    bool hyprlandAvailable() const { return m_hyprland->available(); }
    QVariantList instrumentsVariant() const;
    int instrumentCount() const { return m_instruments.size(); }
    int selectedInstrument() const { return m_selectedInstrument; }
    QVariantList availableLaunchersVariant() const;
    int revision() const { return m_revision; }

    // Bus A — Tape Delay getters.
    int tapeSyncDivision() const { return m_tapeParams.syncDivision; }
    QString tapeSyncLabel() const;
    double tapeTimeMs() const { return m_tapeParams.timeMs; }
    double tapeFeedback() const { return m_tapeParams.feedback; }
    double tapeWow() const { return m_tapeParams.wow; }
    double tapeTone() const { return m_tapeParams.tone; }
    double tapeDrive() const { return m_tapeParams.drive; }
    double tapeSpread() const { return m_tapeParams.spread; }
    double tapeSendToChorus() const { return m_tapeParams.sendToChorus; }
    double tapeReturnLevel() const { return m_tapeParams.returnLevel; }
    bool tapeMuted() const { return m_tapeParams.muted; }
    bool tapeSolo() const { return m_tapeParams.solo; }
    bool isTapeBusAudible() const;
    double tapePeak() const { return m_tapePeak; }

    // Bus B — Chorus getters.
    int chorusMode() const { return m_chorusParams.mode; }
    QString chorusModeLabel() const;
    double chorusRate() const { return m_chorusParams.rate; }
    double chorusDepth() const { return m_chorusParams.depth; }
    double chorusWidth() const { return m_chorusParams.width; }
    double chorusTone() const { return m_chorusParams.tone; }
    double chorusReturnLevel() const { return m_chorusParams.returnLevel; }
    bool chorusMuted() const { return m_chorusParams.muted; }
    bool chorusSolo() const { return m_chorusParams.solo; }
    bool isChorusBusAudible() const;
    double chorusPeak() const { return m_chorusPeak; }

    const RackProtocol::ClockState &clockState() const { return m_clock; }
    RackHub *hub() const { return m_hub; }

    // Primary transport & master controls.
    Q_INVOKABLE void primaryAction();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setBpm(double bpm);
    Q_INVOKABLE void adjustBpm(double delta);
    Q_INVOKABLE void setSwing(double swing);
    Q_INVOKABLE void setRootNote(int rootNote);
    Q_INVOKABLE void cycleRootNote(int delta = 1);
    Q_INVOKABLE void setScale(const QString &scale);
    Q_INVOKABLE void cycleScale(int delta = 1);
    Q_INVOKABLE void setPatternBank(int bank);
    Q_INVOKABLE void setChainAB(bool chain);
    Q_INVOKABLE void cyclePatternMode();
    Q_INVOKABLE void setMasterVolume(double volume);

    Q_INVOKABLE void beginGesture();
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Per-instrument mixer, FX bus sends, direct routing, and Hyprland controls.
    Q_INVOKABLE void selectInstrument(int index);
    Q_INVOKABLE void moveInstrumentSelection(int delta);
    Q_INVOKABLE void setInstrumentVolume(int index, double volume);
    Q_INVOKABLE void toggleInstrumentMute(int index);
    Q_INVOKABLE void toggleInstrumentSolo(int index);
    Q_INVOKABLE void focusInstrument(int index);
    Q_INVOKABLE void zoomInstrument(int index);
    Q_INVOKABLE bool isInstrumentAudible(int index) const;
    Q_INVOKABLE double instrumentPeak(int index) const;
    Q_INVOKABLE double instrumentVolume(int index) const;
    Q_INVOKABLE bool instrumentMuted(int index) const;
    Q_INVOKABLE bool instrumentSolo(int index) const;
    Q_INVOKABLE QString instrumentPreset(int index) const;
    Q_INVOKABLE bool instrumentFocused(int index) const;
    Q_INVOKABLE bool instrumentFullscreen(int index) const;
    Q_INVOKABLE QString instrumentTileBadge(int index) const;
    Q_INVOKABLE int instrumentRouteMode(int index) const;
    Q_INVOKABLE QString instrumentRouteLabel(int index) const;
    Q_INVOKABLE void setInstrumentRouteMode(int index, int mode);
    Q_INVOKABLE void cycleInstrumentRouteMode(int index);
    Q_INVOKABLE double instrumentSendTape(int index) const;
    Q_INVOKABLE void setInstrumentSendTape(int index, double amount);
    Q_INVOKABLE double instrumentSendChorus(int index) const;
    Q_INVOKABLE void setInstrumentSendChorus(int index, double amount);

    // Bus A — Tape Delay controls.
    Q_INVOKABLE void setTapeSyncDivision(int div);
    Q_INVOKABLE void cycleTapeSyncDivision(int delta = 1);
    Q_INVOKABLE void setTapeTimeMs(double ms);
    Q_INVOKABLE void setTapeFeedback(double v);
    Q_INVOKABLE void setTapeWow(double v);
    Q_INVOKABLE void setTapeTone(double v);
    Q_INVOKABLE void setTapeDrive(double v);
    Q_INVOKABLE void setTapeSpread(double v);
    Q_INVOKABLE void setTapeSendToChorus(double v);
    Q_INVOKABLE void setTapeReturnLevel(double v);
    Q_INVOKABLE void toggleTapeMute();
    Q_INVOKABLE void toggleTapeSolo();

    // Bus B — Chorus controls.
    Q_INVOKABLE void setChorusMode(int mode);
    Q_INVOKABLE void cycleChorusMode();
    Q_INVOKABLE void setChorusRate(double v);
    Q_INVOKABLE void setChorusDepth(double v);
    Q_INVOKABLE void setChorusWidth(double v);
    Q_INVOKABLE void setChorusTone(double v);
    Q_INVOKABLE void setChorusReturnLevel(double v);
    Q_INVOKABLE void toggleChorusMute();
    Q_INVOKABLE void toggleChorusSolo();

    // Launching modular Omarchy instruments into Hyprland tiles.
    Q_INVOKABLE bool launchInstrument(const QString &appId);
    Q_INVOKABLE void launchJamPair();
    Q_INVOKABLE void refreshLaunchers();

    // Session & mixdown file workflows.
    Q_INVOKABLE void newSession();
    Q_INVOKABLE void openSessionDialog();
    Q_INVOKABLE void saveSessionDialog();
    Q_INVOKABLE void saveSessionAsDialog();
    Q_INVOKABLE void exportMixdownDialog();

    Q_INVOKABLE bool loadSessionFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool saveSessionFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool exportMixdownWav(const QString &path, int bars = 2, QString *errorOut = nullptr);

    QJsonObject toSessionJson() const;
    bool fromSessionJson(const QJsonObject &obj, QString *errorOut = nullptr, bool autoLaunchMissing = true);

    static bool mixWavFiles(const QStringList &stemPaths, const QString &outputPath,
                            double masterGain, QString *errorOut = nullptr);

    // Testing & offscreen screenshot helpers.
    void injectMockInstrument(const ConnectedInstrument &inst);
    void setDemoBusPeaks(double tapePeak, double chorusPeak);
    qint64 generateFxAudioBytes(char *data, qint64 maxBytes);

signals:
    void transportChanged();
    void stepChanged();
    void stateChanged();
    void fxChanged();
    void metersChanged();
    void mixChanged();
    void metaChanged();
    void fileChanged();
    void dirtyChanged();
    void undoStackChanged();
    void statusChanged();
    void hubErrorChanged();
    void instrumentsChanged();
    void selectedInstrumentChanged();
    void launchersChanged();

private:
    struct LauncherEntry {
        QString appId;
        QString displayName;
        QString kind;
        QString accentColor;
        QString executable;
    };

    void initFxAudio();
    void refreshAudioOutputs();
    void updateAudioDevicesFromAvailability(const QHash<QString, bool> &availMap);
    bool openAudioSinkForDevice(const QAudioDevice &device);
    QAudioDevice pickPreferredOutput(const QList<QAudioDevice> &devices, const QByteArray &preferredId = {}) const;

    void onInstrumentRegistered(const ConnectedInstrument &inst);
    void onInstrumentUnregistered(const QString &busName);
    void onTelemetryReceived(const QString &busName, double peakLevel, const QString &preset,
                             int activeBank, bool chainAB);
    void onTransportRequested(const QJsonObject &action);
    void onHyprWindowsUpdated();

    int indexOfBusName(const QString &busName) const;
    void recomputeInstanceLabels();
    bool syncHyprInfoIntoInstruments();
    void broadcastClockNow();
    void pushAllMixStates();
    void tickVisualClock();
    bool isInstrumentSendAudible(int index) const;
    RackUndoSnapshot captureUndo() const;
    void applyUndoSnapshot(const RackUndoSnapshot &snap);
    void pushUndo();
    void setStatus(const QString &message);
    void setDirty(bool dirty);
    static QString tileBadgeForSize(int width, int height, bool fullscreen);

    FilePicker *m_picker = nullptr;
    RackHub *m_hub = nullptr;
    HyprlandBridge *m_hyprland = nullptr;
    bool m_enableAudio = false;

    RackProtocol::ClockState m_clock;
    QString m_sessionName = QStringLiteral("Live Session");
    QString m_filePath;
    QString m_lastFolder;
    bool m_dirty = false;
    QString m_statusMessage;
    int m_revision = 0;

    int m_currentStep = -1;
    int m_currentBar = 1;
    int m_playingBank = 0;
    double m_masterPeak = 0.0;
    double m_tapePeak = 0.0;
    double m_chorusPeak = 0.0;
    int m_meterTick = 0;
    int m_mixTick = 0;
    int m_metaTick = 0;

    QVector<ConnectedInstrument> m_instruments;
    int m_selectedInstrument = -1;
    QVector<LauncherEntry> m_launchers;
    QVector<PendingRestore> m_pendingRestores;

    // Live FX Bus DSP & shared-memory host.
    mutable QMutex m_fxMutex;
    RackAudioBus::Host m_audioBus;
    TapeDelayParams m_tapeParams;
    ChorusParams m_chorusParams;
    TapeDelayDsp m_tapeDelay;
    AnalogChorusDsp m_chorus;
    double m_tapeGainCurrent = 0.0;
    double m_chorusGainCurrent = 0.0;
    std::atomic<float> m_tapePeakAtomic{0.0f};
    std::atomic<float> m_chorusPeakAtomic{0.0f};

    std::unique_ptr<PulseAudioOutput> m_pulseOutput;
    QMediaDevices *m_mediaDevices = nullptr;
    QProcess m_availabilityProcess;
    QTimer m_audioRoutePoll;
    QList<QAudioDevice> m_availableOutputs;
    QStringList m_availableOutputIds;
    QByteArray m_currentAudioDeviceId;
    QByteArray m_lastSystemDefaultId;
    QString m_availabilityCmd;
    bool m_hasInitialAvailability = false;

    QVector<RackUndoSnapshot> m_undoStack;
    QVector<RackUndoSnapshot> m_redoStack;
    bool m_inGesture = false;
    bool m_gesturePushedUndo = false;

    QTimer m_clockTick;
};
