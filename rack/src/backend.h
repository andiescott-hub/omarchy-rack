#pragma once

#include "filepicker.h"
#include "hyprland.h"
#include "rackhub.h"
#include "rackprotocol.h"

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>

struct RackUndoSnapshot {
    double bpm = 124.0;
    double swing = 0.0;
    int rootNote = 9;
    QString scale = QStringLiteral("minor");
    int activeBank = 0;
    bool chainAB = false;
    double masterVolume = 0.85;
    QString sessionName;

    bool operator==(const RackUndoSnapshot &other) const;
    bool operator!=(const RackUndoSnapshot &other) const { return !(*this == other); }
};

struct PendingRestore {
    QString appId;
    double volume = 0.85;
    bool muted = false;
    bool solo = false;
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

    // Per-instrument mixer & Hyprland window controls.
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

    // Sums multiple 16-bit stereo 44.1 kHz WAV files with soft limiting into a single WAV file.
    static bool mixWavFiles(const QStringList &stemPaths, const QString &outputPath,
                            double masterGain, QString *errorOut = nullptr);

    // Testing & offscreen screenshot helper.
    void injectMockInstrument(const ConnectedInstrument &inst);

signals:
    void transportChanged();
    void stepChanged();
    void stateChanged();
    void metersChanged();
    void mixChanged();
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

    void onInstrumentRegistered(const ConnectedInstrument &inst);
    void onInstrumentUnregistered(const QString &busName);
    void onTelemetryReceived(const QString &busName, double peakLevel, const QString &preset,
                             int activeBank, bool chainAB);
    void onTransportRequested(const QJsonObject &action);
    void onHyprWindowsUpdated();

    int indexOfBusName(const QString &busName) const;
    void recomputeInstanceLabels();
    void syncHyprInfoIntoInstruments();
    void broadcastClockNow();
    void pushAllMixStates();
    void tickVisualClock();
    RackUndoSnapshot captureUndo() const;
    void applyUndoSnapshot(const RackUndoSnapshot &snap);
    void pushUndo();
    void setStatus(const QString &message);
    void setDirty(bool dirty);
    static QString tileBadgeForSize(int width, int height, bool fullscreen);

    FilePicker *m_picker = nullptr;
    RackHub *m_hub = nullptr;
    HyprlandBridge *m_hyprland = nullptr;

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
    int m_meterTick = 0;
    int m_mixTick = 0;

    QVector<ConnectedInstrument> m_instruments;
    int m_selectedInstrument = -1;
    QVector<LauncherEntry> m_launchers;
    QVector<PendingRestore> m_pendingRestores;

    QVector<RackUndoSnapshot> m_undoStack;
    QVector<RackUndoSnapshot> m_redoStack;
    bool m_inGesture = false;
    bool m_gesturePushedUndo = false;

    QTimer m_clockTick;
};
