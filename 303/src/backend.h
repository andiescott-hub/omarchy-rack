#pragma once

#include "audiobus.h"
#include "filepicker.h"
#include "pulseoutput.h"
#include "rackclient.h"
#include "rackprotocol.h"
#include "synth303.h"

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
#include <array>
#include <atomic>
#include <memory>

struct Step303 {
    bool active = false;
    int note = 33; // A1 (MIDI 24..60)
    bool accent = false;
    bool slide = false;
    float gate = 0.58f; // 0.10 .. 1.00 fraction of step duration

    bool operator==(const Step303 &o) const {
        return active == o.active && note == o.note && accent == o.accent && slide == o.slide &&
               std::abs(gate - o.gate) < 1e-4f;
    }
};

struct PatternBank303 {
    std::array<Step303, 16> steps{};
    bool operator==(const PatternBank303 &o) const { return steps == o.steps; }
};

struct Project303Snapshot {
    double bpm = 128.0;
    double swing = 0.08;
    int rootNote = 9; // A
    QString scale = QStringLiteral("minor");
    bool scaleLock = true;
    int activeBank = 0;
    bool chainAB = false;
    QString presetName;
    Synth303Params synth;
    std::array<PatternBank303, 2> banks;

    bool operator==(const Project303Snapshot &other) const;
    bool operator!=(const Project303Snapshot &other) const { return !(*this == other); }
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(int currentStep READ currentStep NOTIFY currentStepChanged)
    Q_PROPERTY(int cursorStep READ cursorStep WRITE setCursorStep NOTIFY cursorStepChanged)
    Q_PROPERTY(double bpm READ bpm WRITE setBpm NOTIFY stateChanged)
    Q_PROPERTY(double swing READ swing WRITE setSwing NOTIFY stateChanged)
    Q_PROPERTY(int rootNote READ rootNote WRITE setRootNote NOTIFY stateChanged)
    Q_PROPERTY(QString scale READ scale WRITE setScale NOTIFY stateChanged)
    Q_PROPERTY(QString keySignature READ keySignature NOTIFY stateChanged)
    Q_PROPERTY(bool scaleLock READ scaleLock WRITE setScaleLock NOTIFY stateChanged)
    Q_PROPERTY(int waveform READ waveform WRITE setWaveform NOTIFY stateChanged)
    Q_PROPERTY(double tuning READ tuning WRITE setTuning NOTIFY stateChanged)
    Q_PROPERTY(double cutoff READ cutoff WRITE setCutoff NOTIFY stateChanged)
    Q_PROPERTY(double resonance READ resonance WRITE setResonance NOTIFY stateChanged)
    Q_PROPERTY(double envMod READ envMod WRITE setEnvMod NOTIFY stateChanged)
    Q_PROPERTY(double decay READ decay WRITE setDecay NOTIFY stateChanged)
    Q_PROPERTY(double accent READ accent WRITE setAccent NOTIFY stateChanged)
    Q_PROPERTY(double subOsc READ subOsc WRITE setSubOsc NOTIFY stateChanged)
    Q_PROPERTY(double drive READ drive WRITE setDrive NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY stateChanged)
    Q_PROPERTY(int activeBank READ activeBank WRITE setPatternBank NOTIFY stateChanged)
    Q_PROPERTY(int playingBank READ playingBank NOTIFY currentStepChanged)
    Q_PROPERTY(bool chainAB READ chainAB WRITE setChainAB NOTIFY stateChanged)
    Q_PROPERTY(QString currentPreset READ currentPreset NOTIFY stateChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY fileChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStackChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoStackChanged)
    Q_PROPERTY(int activeStepsCount READ activeStepsCount NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString audioError READ audioError NOTIFY audioErrorChanged)
    Q_PROPERTY(QString audioOutputName READ audioOutputName NOTIFY audioOutputChanged)
    Q_PROPERTY(int audioOutputCount READ audioOutputCount NOTIFY audioOutputChanged)
    Q_PROPERTY(double peakLevel READ peakLevel NOTIFY peakLevelChanged)
    Q_PROPERTY(QVariantList scopeSamples READ scopeSamples NOTIFY peakLevelChanged)
    Q_PROPERTY(int lastPlayedNote READ lastPlayedNote NOTIFY currentStepChanged)
    Q_PROPERTY(int revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(bool rackLinked READ rackLinked NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackSyncEnabled READ rackSyncEnabled WRITE setRackSyncEnabled NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackMuted READ rackMuted NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackSolo READ rackSolo NOTIFY rackSyncChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, bool enableAudio = true, QObject *parent = nullptr);
    ~Backend() override;

    bool playing() const { return m_playing; }
    int currentStep() const { return m_currentStep; }
    int cursorStep() const { return m_cursorStep; }
    double bpm() const { return m_state.bpm; }
    double swing() const { return m_state.swing; }
    int rootNote() const { return m_state.rootNote; }
    QString scale() const { return m_state.scale; }
    QString keySignature() const {
        return RackProtocol::noteName(m_state.rootNote) + " " +
               RackProtocol::scaleDisplayName(m_state.scale);
    }
    bool scaleLock() const { return m_state.scaleLock; }
    int waveform() const { return m_state.synth.waveform; }
    double tuning() const { return m_state.synth.tuning; }
    double cutoff() const { return m_state.synth.cutoff; }
    double resonance() const { return m_state.synth.resonance; }
    double envMod() const { return m_state.synth.envMod; }
    double decay() const { return m_state.synth.decay; }
    double accent() const { return m_state.synth.accent; }
    double subOsc() const { return m_state.synth.subOsc; }
    double drive() const { return m_state.synth.drive; }
    double volume() const { return m_state.synth.volume; }
    int activeBank() const { return m_state.activeBank; }
    int playingBank() const { return m_playingBank; }
    bool chainAB() const { return m_state.chainAB; }
    QString currentPreset() const { return m_state.presetName; }
    QString filePath() const { return m_filePath; }
    bool dirty() const { return m_dirty; }
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    int activeStepsCount() const;
    QString statusMessage() const { return m_statusMessage; }
    QString audioError() const { return m_audioError; }
    QString audioOutputName() const { return m_audioOutputName; }
    int audioOutputCount() const { return m_availableOutputs.size(); }
    double peakLevel() const { return m_peakLevel; }
    QVariantList scopeSamples() const;
    int lastPlayedNote() const { return m_lastPlayedNote; }
    int revision() const { return m_revision; }
    bool rackLinked() const { return m_rackLinked; }
    bool rackSyncEnabled() const { return m_rackSyncEnabled; }
    bool rackMuted() const { return m_rackMuted; }
    bool rackSolo() const { return m_rackSolo; }

    // Transport & Master.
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
    Q_INVOKABLE void setScaleLock(bool locked);
    Q_INVOKABLE void toggleScaleLock();

    // Synth parameters.
    Q_INVOKABLE void setWaveform(int wf);
    Q_INVOKABLE void toggleWaveform();
    Q_INVOKABLE void setTuning(double v);
    Q_INVOKABLE void setCutoff(double v);
    Q_INVOKABLE void setResonance(double v);
    Q_INVOKABLE void setEnvMod(double v);
    Q_INVOKABLE void setDecay(double v);
    Q_INVOKABLE void setAccent(double v);
    Q_INVOKABLE void setSubOsc(double v);
    Q_INVOKABLE void setDrive(double v);
    Q_INVOKABLE void setVolume(double v);

    // Step sequencer inspection & editing.
    Q_INVOKABLE bool stepActive(int step) const;
    Q_INVOKABLE int stepNote(int step) const;
    Q_INVOKABLE QString stepNoteName(int step) const;
    Q_INVOKABLE bool stepAccent(int step) const;
    Q_INVOKABLE bool stepSlide(int step) const;
    Q_INVOKABLE double stepGate(int step) const;
    Q_INVOKABLE void setStepActive(int step, bool active);
    Q_INVOKABLE void toggleStepActive(int step);
    Q_INVOKABLE void setStepGate(int step, double gate);
    Q_INVOKABLE void adjustStepGate(int step, double delta);
    Q_INVOKABLE void setStepNote(int step, int midiNote);
    Q_INVOKABLE void shiftStepNote(int step, int delta);
    Q_INVOKABLE void shiftCursorNote(int delta);
    Q_INVOKABLE void cycleStepOctave(int step);
    Q_INVOKABLE void toggleStepAccent(int step);
    Q_INVOKABLE void toggleStepSlide(int step);
    Q_INVOKABLE void setCursorStep(int step);
    Q_INVOKABLE void moveCursorStep(int delta);
    Q_INVOKABLE void auditionNote(int midiNote);
    Q_INVOKABLE void enterNoteAtCursor(int midiNote);
    Q_INVOKABLE bool isMidiInScale(int midiNote) const;
    Q_INVOKABLE QString midiNoteName(int midiNote) const;

    Q_INVOKABLE void beginGesture();
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Banks, Presets, Acid Pattern Generator.
    Q_INVOKABLE void setPatternBank(int bank);
    Q_INVOKABLE void setChainAB(bool chain);
    Q_INVOKABLE void cyclePatternMode();
    Q_INVOKABLE void copyBankAToB();
    Q_INVOKABLE void clearPattern();
    Q_INVOKABLE void generateAcidPattern();
    Q_INVOKABLE void newProject();

    Q_INVOKABLE QStringList presetNames() const;
    Q_INVOKABLE bool loadPreset(const QString &name);
    Q_INVOKABLE void nextPreset();

    // RackLink sync controls.
    Q_INVOKABLE void setRackSyncEnabled(bool enabled);
    Q_INVOKABLE void toggleRackSync();
    void applyExternalClock(const RackProtocol::ClockState &clock, bool forceLink = false);
    void applyExternalMix(double channelVolume, bool muted, bool solo, double rackGain);
    void applyExternalBusRouting(int shmSlot, int routeMode, double sendTape, double sendChorus,
                                 double sendRackGain);

    // Audio output selection.
    Q_INVOKABLE void cycleAudioOutput();

    // File & WAV export dialogs.
    Q_INVOKABLE void openProjectDialog();
    Q_INVOKABLE void saveProjectDialog();
    Q_INVOKABLE void saveProjectAsDialog();
    Q_INVOKABLE void exportWavDialog();

    Q_INVOKABLE bool loadFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool saveFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool exportWav(const QString &path, int bars = 2, QString *errorOut = nullptr);
    bool renderSyncedWav(const QString &path, int bars, double bpm, double swing,
                         int activeBank, bool chainAB, double gain, QString *errorOut = nullptr) const;

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &obj, QString *errorOut = nullptr);
    QVector<float> renderOfflinePattern(int bars = 2) const;
    qint64 generateAudioBytes(char *data, qint64 maxBytes);

signals:
    void playingChanged();
    void currentStepChanged();
    void cursorStepChanged();
    void stateChanged();
    void fileChanged();
    void dirtyChanged();
    void undoStackChanged();
    void statusChanged();
    void audioErrorChanged();
    void audioOutputChanged();
    void peakLevelChanged();
    void rackSyncChanged();

private:
    void initAudio();
    void refreshAudioOutputs();
    void updateAudioDevicesFromAvailability(const QHash<QString, bool> &availMap);
    bool openAudioSinkForDevice(const QAudioDevice &device);
    QAudioDevice pickPreferredOutput(const QList<QAudioDevice> &devices, const QByteArray &preferredId = {}) const;
    void pushUndo();
    void applyStateToSynth();
    void triggerStepLocked(int bankIndex, int step, int stepFrames);
    void transposeForKeyChangeLocked(int oldRoot, int newRoot, const QString &newScale);
    void setStatus(const QString &message);
    void setDirty(bool dirty);

    FilePicker *m_picker = nullptr;
    bool m_enableAudio = true;

    mutable QMutex m_audioMutex;
    Synth303 m_synth;
    Project303Snapshot m_state;
    QVector<Project303Snapshot> m_undoStack;
    QVector<Project303Snapshot> m_redoStack;

    bool m_playing = false;
    int m_currentStep = -1;
    int m_playingBank = 0;
    int m_cursorStep = 0;
    int m_lastPlayedNote = 33;
    bool m_prevStepHadSlide = false;
    double m_stepPhaseSamples = 0.0;
    std::atomic<qint64> m_lastAudioPullMs{0};
    qint64 m_lastUiMeterPostMs = 0;
    uint32_t m_genSeed = 0x30303031u;

    QString m_filePath;
    QString m_lastFolder;
    bool m_dirty = false;
    QString m_statusMessage;
    QString m_audioError;
    double m_peakLevel = 0.0;
    std::array<float, Synth303::ScopeSize> m_scopeCopy{};
    int m_revision = 0;

    std::unique_ptr<PulseAudioOutput> m_pulseOutput;
    QMediaDevices *m_mediaDevices = nullptr;
    QProcess m_availabilityProcess;
    QTimer m_audioRoutePoll;
    QList<QAudioDevice> m_availableOutputs;
    QStringList m_availableOutputIds;
    QByteArray m_currentAudioDeviceId;
    QByteArray m_lastSystemDefaultId;
    QString m_audioOutputName;
    QString m_availabilityCmd;
    bool m_hasInitialAvailability = false;
    bool m_inGesture = false;
    bool m_gesturePushedUndo = false;
    QTimer m_fallbackClock;

    // RackLink master clock & mixer sync.
    RackClient *m_rackClient = nullptr;
    RackProtocol::ClockState m_rackClock;
    bool m_rackLinked = false;
    bool m_rackSyncEnabled = true;
    bool m_rackMuted = false;
    bool m_rackSolo = false;
    double m_rackGainTarget = 1.0;
    double m_rackGainCurrent = 1.0;
    double m_rackSendGainTarget = 1.0;
    int m_shmSlot = -1;
    int m_routeMode = RackAudioBus::RouteMain;
    double m_sendTape = 0.0;
    double m_sendChorus = 0.0;
    double m_tapeFeedCurrent = 0.0;
    double m_chorusFeedCurrent = 0.0;
    mutable QMutex m_busMutex;
    RackAudioBus::Producer m_busProducer;
    bool m_applyingRackUpdate = false;
    bool m_syncClockLocked = false;
    double m_syncedContinuousStep = 0.0;
    qint64 m_lastTriggeredAbsStep = -1;
};
