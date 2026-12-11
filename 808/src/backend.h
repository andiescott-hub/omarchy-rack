#pragma once

#include "audiobus.h"
#include "filepicker.h"
#include "pulseoutput.h"
#include "rackclient.h"
#include "rackprotocol.h"
#include "synth.h"

#include <QAudioDevice>
#include <QHash>
#include <QJsonObject>
#include <QMediaDevices>
#include <QMutex>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <array>
#include <atomic>
#include <memory>

struct PatternBank {
    std::array<std::array<bool, 16>, Synth808::VoiceCount> steps{};
    std::array<bool, 16> accents{};
};

struct ProjectSnapshot {
    double bpm = 120.0;
    double swing = 0.0;
    double accentLevel = 0.78;
    double masterDrive = 0.25;
    double masterVolume = 0.85;
    int activeBank = 0;
    bool chainAB = false;
    QString presetName;
    std::array<VoiceParams, Synth808::VoiceCount> voices;
    std::array<PatternBank, 2> banks;

    bool operator==(const ProjectSnapshot &other) const;
    bool operator!=(const ProjectSnapshot &other) const { return !(*this == other); }
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(int currentStep READ currentStep NOTIFY currentStepChanged)
    Q_PROPERTY(int cursorStep READ cursorStep WRITE setCursorStep NOTIFY cursorStepChanged)
    Q_PROPERTY(int selectedVoice READ selectedVoice WRITE selectVoice NOTIFY selectedVoiceChanged)
    Q_PROPERTY(double bpm READ bpm WRITE setBpm NOTIFY stateChanged)
    Q_PROPERTY(double swing READ swing WRITE setSwing NOTIFY stateChanged)
    Q_PROPERTY(double accentLevel READ accentLevel WRITE setAccentLevel NOTIFY stateChanged)
    Q_PROPERTY(double masterDrive READ masterDrive WRITE setMasterDrive NOTIFY stateChanged)
    Q_PROPERTY(double masterVolume READ masterVolume WRITE setMasterVolume NOTIFY stateChanged)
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
    Q_PROPERTY(int revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(int voiceCount READ voiceCount CONSTANT)
    Q_PROPERTY(bool rackLinked READ rackLinked NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackSyncEnabled READ rackSyncEnabled WRITE setRackSyncEnabled NOTIFY rackSyncChanged)
    Q_PROPERTY(QString rackKeySignature READ rackKeySignature NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackMuted READ rackMuted NOTIFY rackSyncChanged)
    Q_PROPERTY(bool rackSolo READ rackSolo NOTIFY rackSyncChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, bool enableAudio = true, QObject *parent = nullptr);
    ~Backend() override;

    bool playing() const { return m_playing; }
    int currentStep() const { return m_currentStep; }
    int cursorStep() const { return m_cursorStep; }
    int selectedVoice() const { return m_selectedVoice; }
    double bpm() const { return m_state.bpm; }
    double swing() const { return m_state.swing; }
    double accentLevel() const { return m_state.accentLevel; }
    double masterDrive() const { return m_state.masterDrive; }
    double masterVolume() const { return m_state.masterVolume; }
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
    int revision() const { return m_revision; }
    int voiceCount() const { return Synth808::VoiceCount; }
    bool rackLinked() const { return m_rackLinked; }
    bool rackSyncEnabled() const { return m_rackSyncEnabled; }
    QString rackKeySignature() const {
        return RackProtocol::noteName(m_rackClock.rootNote) + " " +
               RackProtocol::scaleDisplayName(m_rackClock.scale);
    }
    bool rackMuted() const { return m_rackMuted; }
    bool rackSolo() const { return m_rackSolo; }

    Q_INVOKABLE void setRackSyncEnabled(bool enabled);
    Q_INVOKABLE void toggleRackSync();
    Q_INVOKABLE void toggleRackMute();
    Q_INVOKABLE void toggleRackSolo();
    void applyExternalClock(const RackProtocol::ClockState &clock, bool forceLink = false);
    void applyExternalMix(double channelVolume, bool muted, bool solo, double rackGain);
    void applyExternalBusRouting(int shmSlot, int routeMode, double sendTape, double sendChorus,
                                 double sendRackGain);
    bool renderSyncedWav(const QString &path, int bars, double bpm, double swing,
                         int activeBank, bool chainAB, double gain, QString *errorOut = nullptr) const;

    Q_INVOKABLE void primaryAction();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    Q_INVOKABLE void setBpm(double bpm);
    Q_INVOKABLE void adjustBpm(double delta);
    Q_INVOKABLE void setSwing(double swing);
    Q_INVOKABLE void setAccentLevel(double level);
    Q_INVOKABLE void setMasterDrive(double drive);
    Q_INVOKABLE void setMasterVolume(double volume);

    Q_INVOKABLE bool stepAt(int voice, int step) const;
    Q_INVOKABLE void setStep(int voice, int step, bool enabled);
    Q_INVOKABLE void toggleStep(int voice, int step);
    Q_INVOKABLE void toggleStepAtCursor();

    Q_INVOKABLE bool accentAt(int step) const;
    Q_INVOKABLE void setAccent(int step, bool enabled);
    Q_INVOKABLE void toggleAccent(int step);
    Q_INVOKABLE void toggleAccentAtCursor();

    Q_INVOKABLE void beginGesture();
    Q_INVOKABLE void endGesture();

    Q_INVOKABLE void triggerVoice(int voice);

    Q_INVOKABLE QString voiceCode(int voice) const;
    Q_INVOKABLE QString voiceName(int voice) const;
    Q_INVOKABLE QString voiceColor(int voice) const;
    Q_INVOKABLE QString voiceTextColor(int voice) const;
    Q_INVOKABLE QString voiceShortcut(int voice) const;
    Q_INVOKABLE QString voiceKnobLabel(int voice, int knobIndex) const;

    Q_INVOKABLE double voiceLevel(int voice) const;
    Q_INVOKABLE void setVoiceLevel(int voice, double value);
    Q_INVOKABLE double voiceTune(int voice) const;
    Q_INVOKABLE void setVoiceTune(int voice, double value);
    Q_INVOKABLE double voiceDecay(int voice) const;
    Q_INVOKABLE void setVoiceDecay(int voice, double value);
    Q_INVOKABLE double voiceTone(int voice) const;
    Q_INVOKABLE void setVoiceTone(int voice, double value);

    Q_INVOKABLE bool voiceMuted(int voice) const;
    Q_INVOKABLE void toggleVoiceMute(int voice);
    Q_INVOKABLE bool voiceSolo(int voice) const;
    Q_INVOKABLE void toggleVoiceSolo(int voice);

    Q_INVOKABLE void selectVoice(int voice);
    Q_INVOKABLE void moveVoiceSelection(int delta);
    Q_INVOKABLE void setCursorStep(int step);
    Q_INVOKABLE void moveCursorStep(int delta);

    Q_INVOKABLE void setPatternBank(int bank);
    Q_INVOKABLE void setChainAB(bool chain);
    Q_INVOKABLE void cyclePatternMode();
    Q_INVOKABLE void copyBankAToB();
    Q_INVOKABLE void clearPattern();
    Q_INVOKABLE void newProject();

    Q_INVOKABLE QStringList presetNames() const;
    Q_INVOKABLE bool loadPreset(const QString &name);
    Q_INVOKABLE void nextPreset();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    Q_INVOKABLE void cycleAudioOutput();
    Q_INVOKABLE QStringList audioOutputNames() const;
    Q_INVOKABLE void selectAudioOutputByIndex(int index);

    Q_INVOKABLE void openProjectDialog();
    Q_INVOKABLE void saveProjectDialog();
    Q_INVOKABLE void saveProjectAsDialog();
    Q_INVOKABLE void exportWavDialog();

    Q_INVOKABLE bool loadFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool saveFile(const QString &path, QString *errorOut = nullptr);
    Q_INVOKABLE bool exportWav(const QString &path, int bars = 2, QString *errorOut = nullptr);

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &obj, QString *errorOut = nullptr);

    // Renders `bars` bars (each 16 steps) offline into interleaved stereo float samples at 44100 Hz.
    QVector<float> renderOfflinePattern(int bars = 2) const;

    // Called by the audio stream device to render live frames and advance the sequencer clock.
    qint64 generateAudioBytes(char *data, qint64 maxBytes);

signals:
    void playingChanged();
    void currentStepChanged();
    void cursorStepChanged();
    void selectedVoiceChanged();
    void stateChanged();
    void fileChanged();
    void dirtyChanged();
    void undoStackChanged();
    void statusChanged();
    void audioErrorChanged();
    void audioOutputChanged();
    void peakLevelChanged();
    void voiceTriggered(int voice);
    void rackSyncChanged();

private:
    void initAudio();
    void refreshAudioOutputs();
    void updateAudioDevicesFromAvailability(const QHash<QString, bool> &availMap);
    bool openAudioSinkForDevice(const QAudioDevice &device);
    QAudioDevice pickPreferredOutput(const QList<QAudioDevice> &devices, const QByteArray &preferredId = {}) const;
    void pushUndo();
    void applyStateToSynth();
    void triggerStepVoicesLocked(int bank, int step);
    void setStatus(const QString &message);
    void setDirty(bool dirty);

    FilePicker *m_picker = nullptr;
    bool m_enableAudio = true;

    mutable QMutex m_audioMutex;
    Synth808 m_synth;
    ProjectSnapshot m_state;
    QVector<ProjectSnapshot> m_undoStack;
    QVector<ProjectSnapshot> m_redoStack;

    bool m_playing = false;
    int m_currentStep = -1;
    int m_playingBank = 0;
    int m_cursorStep = 0;
    int m_selectedVoice = 0;
    double m_stepPhaseSamples = 0.0;
    std::atomic<qint64> m_lastAudioPullMs{0};
    qint64 m_lastUiMeterPostMs = 0;

    QString m_filePath;
    QString m_lastFolder;
    bool m_dirty = false;
    QString m_statusMessage;
    QString m_audioError;
    double m_peakLevel = 0.0;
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

    // RackLink master clock & mixer sync state.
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
