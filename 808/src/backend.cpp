#include "backend.h"
#include "portalfilepicker.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMediaDevices>
#include <QMetaObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

void setMask(PatternBank &bank, int voice, uint16_t mask) {
    for (int s = 0; s < 16; ++s)
        bank.steps[voice][s] = ((mask >> (15 - s)) & 1u) != 0;
}

void setAccentMask(PatternBank &bank, uint16_t mask) {
    for (int s = 0; s < 16; ++s)
        bank.accents[s] = ((mask >> (15 - s)) & 1u) != 0;
}

} // namespace

bool ProjectSnapshot::operator==(const ProjectSnapshot &other) const {
    if (std::abs(bpm - other.bpm) > 1e-4 || std::abs(swing - other.swing) > 1e-4 ||
        std::abs(accentLevel - other.accentLevel) > 1e-4 || std::abs(masterDrive - other.masterDrive) > 1e-4 ||
        std::abs(masterVolume - other.masterVolume) > 1e-4 || activeBank != other.activeBank ||
        chainAB != other.chainAB || presetName != other.presetName)
        return false;
    for (int v = 0; v < Synth808::VoiceCount; ++v) {
        const auto &a = voices[v];
        const auto &b = other.voices[v];
        if (std::abs(a.level - b.level) > 1e-4 || std::abs(a.tune - b.tune) > 1e-4 ||
            std::abs(a.decay - b.decay) > 1e-4 || std::abs(a.tone - b.tone) > 1e-4 ||
            a.muted != b.muted || a.solo != b.solo)
            return false;
    }
    for (int b = 0; b < 2; ++b) {
        if (banks[b].accents != other.banks[b].accents || banks[b].steps != other.banks[b].steps)
            return false;
    }
    return true;
}

Backend::Backend(FilePicker *picker, bool enableAudio, QObject *parent)
    : QObject(parent),
      m_picker(picker ? picker : new PortalFilePicker(this)),
      m_enableAudio(enableAudio) {
    const QString musicDir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    m_lastFolder = !musicDir.isEmpty() && QFileInfo::exists(musicDir) ? musicDir : QDir::homePath();

    newProject();

    if (m_enableAudio)
        initAudio();

    // Auto-connect to `rack` over session D-Bus when running interactively.
    if (m_enableAudio) {
        RackInstrumentIdentity id;
        id.appId = QStringLiteral("808");
        id.displayName = QStringLiteral("808");
        id.kind = QStringLiteral("drums");
        id.accentColor = QStringLiteral("#FB8C00");
        id.initialVolume = m_state.masterVolume;
        id.initialPreset = m_state.presetName;
        id.initialBank = m_state.activeBank;
        id.initialChainAB = m_state.chainAB;
        id.supportsRender = true;

        m_rackClient = new RackClient(id, true, this);
        m_rackClient->setStateCallbacks(
            [this]() {
                return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
            },
            [this](const QString &jsonStr) {
                const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
                return doc.isObject() && fromJson(doc.object());
            },
            [this](const QString &preset) {
                loadPreset(preset);
            },
            [this](const QString &wavPath, int bars, double bpm, double swing,
                   int activeBank, bool chainAB, double gain) {
                return renderSyncedWav(wavPath, bars, bpm, swing, activeBank, chainAB, gain);
            });

        connect(m_rackClient, &RackClient::linkStateChanged, this, [this](bool linked) {
            {
                QMutexLocker locker(&m_audioMutex);
                m_rackLinked = linked;
                if (!linked) {
                    m_rackGainTarget = 1.0;
                    m_rackSendGainTarget = 1.0;
                    m_rackMuted = false;
                    m_rackSolo = false;
                    m_shmSlot = -1;
                    m_routeMode = RackAudioBus::RouteMain;
                    m_sendTape = 0.0;
                    m_sendChorus = 0.0;
                    m_syncClockLocked = false;
                }
            }
            if (!linked) {
                QMutexLocker busLock(&m_busMutex);
                m_busProducer.detach();
            }
            setStatus(linked ? tr("Linked to rack") : tr("Standalone mode"));
            emit rackSyncChanged();
        });
        connect(m_rackClient, &RackClient::clockReceived, this,
                [this](const RackProtocol::ClockState &clock) { applyExternalClock(clock, false); });
        connect(m_rackClient, &RackClient::mixReceived, this, &Backend::applyExternalMix);
        connect(m_rackClient, &RackClient::busRoutingReceived, this, &Backend::applyExternalBusRouting);

        if (m_rackClient->linked()) {
            m_rackLinked = true;
            emit rackSyncChanged();
        }
    }

    // Fallback clock keeps step playback and level decay ticking only when no live PulseAudio thread is streaming.
    m_fallbackClock.setInterval(20);
    connect(&m_fallbackClock, &QTimer::timeout, this, [this] {
        if (m_pulseOutput && m_pulseOutput->isStreaming())
            return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastAudioPullMs.load(std::memory_order_relaxed) > 80) {
            char scratch[882 * 4]; // ~20ms of stereo 16-bit @ 44.1 kHz
            generateAudioBytes(scratch, sizeof(scratch));
        }
    });
    m_fallbackClock.start();
}

Backend::~Backend() {
    m_fallbackClock.stop();
    m_audioRoutePoll.stop();
    if (m_availabilityProcess.state() != QProcess::NotRunning) {
        m_availabilityProcess.kill();
        m_availabilityProcess.waitForFinished(500);
    }
    // Stop dedicated native PulseAudio thread before members are destroyed.
    if (m_pulseOutput) {
        m_pulseOutput->close();
        m_pulseOutput.reset();
    }
    {
        QMutexLocker busLock(&m_busMutex);
        m_busProducer.detach();
    }
}

void Backend::initAudio() {
    m_pulseOutput = std::make_unique<PulseAudioOutput>(
        QStringLiteral("808"), QStringLiteral("808 Rhythm Composer"), Synth808::SampleRate,
        [this](char *data, qint64 maxBytes) { return generateAudioBytes(data, maxBytes); });
    m_mediaDevices = new QMediaDevices(this);
    m_availabilityCmd = QStandardPaths::findExecutable("omarchy-audio-sink-availability");

    connect(&m_availabilityProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        QHash<QString, bool> availMap;
        if (code == 0 && status == QProcess::NormalExit) {
            const QString output = QString::fromUtf8(m_availabilityProcess.readAllStandardOutput());
            const QStringList lines = output.split('\n', Qt::SkipEmptyParts);
            for (const QString &line : lines) {
                const QStringList parts = line.split('\t');
                if (parts.size() >= 2)
                    availMap.insert(parts[0].trimmed(), parts[1].trimmed() == "1");
            }
        }
        updateAudioDevicesFromAvailability(availMap);
    });

    connect(m_mediaDevices, &QMediaDevices::audioOutputsChanged, this, &Backend::refreshAudioOutputs);

    m_audioRoutePoll.setInterval(1000);
    connect(&m_audioRoutePoll, &QTimer::timeout, this, &Backend::refreshAudioOutputs);
    m_audioRoutePoll.start();

    // Open initial audio output immediately, then refine as soon as availability probe finishes.
    updateAudioDevicesFromAvailability({});
    refreshAudioOutputs();
}

void Backend::refreshAudioOutputs() {
    if (!m_enableAudio)
        return;
    if (m_availabilityCmd.isEmpty()) {
        updateAudioDevicesFromAvailability({});
        return;
    }
    if (m_availabilityProcess.state() != QProcess::NotRunning)
        return;
    m_availabilityProcess.start(m_availabilityCmd, {});
}

QAudioDevice Backend::pickPreferredOutput(const QList<QAudioDevice> &devices, const QByteArray &preferredId) const {
    if (devices.isEmpty())
        return QMediaDevices::defaultAudioOutput();

    if (!preferredId.isEmpty()) {
        for (const QAudioDevice &d : devices) {
            if (d.id() == preferredId)
                return d;
        }
    }

    // Prefer connected USB audio interfaces first, then plugged-in wired Headphones,
    // then the active system default output if available, then the first available output.
    for (const QAudioDevice &d : devices) {
        const QString id = QString::fromUtf8(d.id());
        if (id.contains("usb-", Qt::CaseInsensitive) || id.contains("usb_", Qt::CaseInsensitive))
            return d;
    }
    for (const QAudioDevice &d : devices) {
        const QString id = QString::fromUtf8(d.id());
        if (id.contains("Headphones", Qt::CaseInsensitive))
            return d;
    }

    const QByteArray sysDefaultId = QMediaDevices::defaultAudioOutput().id();
    for (const QAudioDevice &d : devices) {
        if (d.id() == sysDefaultId)
            return d;
    }

    return devices.first();
}

void Backend::updateAudioDevicesFromAvailability(const QHash<QString, bool> &availMap) {
    const QList<QAudioDevice> allOutputs = QMediaDevices::audioOutputs();
    if (allOutputs.isEmpty()) {
        if (m_audioError.isEmpty()) {
            m_audioError = tr("No audio output device found. Sequencer and WAV export remain active.");
            emit audioErrorChanged();
        }
        return;
    }

    QList<QAudioDevice> filtered;
    QStringList filteredIds;
    for (const QAudioDevice &dev : allOutputs) {
        const QString id = QString::fromUtf8(dev.id());
        if (id.contains("RawSpeakers", Qt::CaseInsensitive))
            continue;
        if (!availMap.isEmpty() && availMap.contains(id) && !availMap.value(id))
            continue;
        filtered.append(dev);
        filteredIds.append(id);
    }

    if (filtered.isEmpty()) {
        for (const QAudioDevice &dev : allOutputs) {
            const QString id = QString::fromUtf8(dev.id());
            if (!id.contains("RawSpeakers", Qt::CaseInsensitive)) {
                filtered.append(dev);
                filteredIds.append(id);
            }
        }
    }

    const QByteArray sysDefaultId = QMediaDevices::defaultAudioOutput().id();
    QAudioDevice targetDevice;

    if (!m_hasInitialAvailability) {
        // First pass: if availability map arrived, mark initial state and pick best plugged-in output.
        if (!availMap.isEmpty() || m_availabilityCmd.isEmpty())
            m_hasInitialAvailability = true;
        targetDevice = pickPreferredOutput(filtered);
    } else {
        // Check if a new output device was just plugged in (e.g. Headphones or USB-C audio).
        for (const QAudioDevice &dev : filtered) {
            const QString id = QString::fromUtf8(dev.id());
            if (!m_availableOutputIds.contains(id)) {
                targetDevice = dev;
                setStatus(tr("Audio output: %1").arg(dev.description()));
                break;
            }
        }

        // If the current device was unplugged, fall back to the best remaining available device.
        if (targetDevice.isNull() && !filteredIds.contains(QString::fromUtf8(m_currentAudioDeviceId))) {
            targetDevice = pickPreferredOutput(filtered);
            if (!targetDevice.isNull())
                setStatus(tr("Audio output: %1").arg(targetDevice.description()));
        }

        // If the user switched the system default output outside the app, follow it if available.
        if (targetDevice.isNull() && sysDefaultId != m_lastSystemDefaultId &&
            filteredIds.contains(QString::fromUtf8(sysDefaultId))) {
            targetDevice = pickPreferredOutput(filtered, sysDefaultId);
        }

        // Otherwise stay on the current device.
        if (targetDevice.isNull())
            targetDevice = pickPreferredOutput(filtered, m_currentAudioDeviceId);
    }

    const bool listChanged = (filteredIds != m_availableOutputIds);
    m_availableOutputs = filtered;
    m_availableOutputIds = filteredIds;
    m_lastSystemDefaultId = sysDefaultId;

    const bool sinkBroken = !m_pulseOutput || !m_pulseOutput->isStreaming();
    if (!targetDevice.isNull() && (targetDevice.id() != m_currentAudioDeviceId || sinkBroken)) {
        openAudioSinkForDevice(targetDevice);
    } else if (listChanged) {
        emit audioOutputChanged();
    }
}

bool Backend::openAudioSinkForDevice(const QAudioDevice &device) {
    if (device.isNull() || !m_pulseOutput)
        return false;

    const QString sinkName = QString::fromUtf8(device.id());
    QString err;
    if (!m_pulseOutput->openDevice(sinkName, &err)) {
        m_audioError = tr("Could not open audio device %1: %2").arg(device.description(), err);
        emit audioErrorChanged();
        return false;
    }

    m_currentAudioDeviceId = device.id();
    m_audioOutputName = device.description();
    if (!m_audioError.isEmpty()) {
        m_audioError.clear();
        emit audioErrorChanged();
    }
    emit audioOutputChanged();
    return true;
}

void Backend::cycleAudioOutput() {
    if (m_availableOutputs.isEmpty())
        return;
    int currentIdx = -1;
    for (int i = 0; i < m_availableOutputs.size(); ++i) {
        if (m_availableOutputs[i].id() == m_currentAudioDeviceId) {
            currentIdx = i;
            break;
        }
    }
    const int nextIdx = (currentIdx + 1) % m_availableOutputs.size();
    selectAudioOutputByIndex(nextIdx);
}

QStringList Backend::audioOutputNames() const {
    QStringList names;
    for (const QAudioDevice &d : m_availableOutputs)
        names.append(d.description());
    return names;
}

void Backend::selectAudioOutputByIndex(int index) {
    if (index < 0 || index >= m_availableOutputs.size())
        return;
    const QAudioDevice &dev = m_availableOutputs[index];
    if (openAudioSinkForDevice(dev))
        setStatus(tr("Audio output: %1").arg(dev.description()));
}

int Backend::activeStepsCount() const {
    int count = 0;
    const auto &bank = m_state.banks[m_state.activeBank];
    for (int v = 0; v < Synth808::VoiceCount; ++v) {
        for (int s = 0; s < 16; ++s) {
            if (bank.steps[v][s])
                ++count;
        }
    }
    return count;
}

void Backend::pushUndo() {
    if (m_inGesture && m_gesturePushedUndo) {
        setDirty(true);
        return;
    }
    if (m_undoStack.isEmpty() || m_undoStack.last() != m_state) {
        m_undoStack.push_back(m_state);
        if (m_undoStack.size() > 64)
            m_undoStack.removeFirst();
    }
    if (m_inGesture)
        m_gesturePushedUndo = true;
    m_redoStack.clear();
    setDirty(true);
    emit undoStackChanged();
}

void Backend::beginGesture() {
    m_inGesture = true;
    m_gesturePushedUndo = false;
}

void Backend::endGesture() {
    m_inGesture = false;
    m_gesturePushedUndo = false;
}

void Backend::applyStateToSynth() {
    QMutexLocker locker(&m_audioMutex);
    m_synth.setMasterDrive(static_cast<float>(m_state.masterDrive));
    m_synth.setMasterVolume(static_cast<float>(m_state.masterVolume));
    for (int i = 0; i < Synth808::VoiceCount; ++i)
        m_synth.setVoiceParams(i, m_state.voices[i]);
}

void Backend::primaryAction() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient) {
        m_rackClient->requestTogglePlay();
        return;
    }
    if (m_playing)
        stop();
    else
        start();
}

void Backend::start() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestPlay();
        return;
    }
    if (m_playing)
        return;
    {
        QMutexLocker locker(&m_audioMutex);
        m_playing = true;
        m_currentStep = 0;
        m_playingBank = m_state.activeBank;
        m_stepPhaseSamples = 0.0;
        triggerStepVoicesLocked(m_playingBank, 0);
    }
    emit playingChanged();
    emit currentStepChanged();
}

void Backend::stop() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestStop();
        return;
    }
    if (!m_playing)
        return;
    {
        QMutexLocker locker(&m_audioMutex);
        m_playing = false;
        m_currentStep = -1;
        m_syncClockLocked = false;
        m_lastTriggeredAbsStep = -1;
    }
    emit playingChanged();
    emit currentStepChanged();
}

void Backend::setRackSyncEnabled(bool enabled) {
    if (m_rackSyncEnabled == enabled)
        return;
    m_rackSyncEnabled = enabled;
    if (!m_rackSyncEnabled) {
        QMutexLocker locker(&m_audioMutex);
        m_syncClockLocked = false;
        m_rackGainTarget = 1.0;
        m_rackMuted = false;
        m_rackSolo = false;
    }
    if (m_rackClient)
        m_rackClient->setSyncEnabled(enabled);
    emit rackSyncChanged();
}

void Backend::toggleRackSync() {
    setRackSyncEnabled(!m_rackSyncEnabled);
}

void Backend::toggleRackMute() {
    if (m_rackLinked && m_rackClient)
        m_rackClient->requestSetChannelMute(!m_rackMuted);
}

void Backend::toggleRackSolo() {
    if (m_rackLinked && m_rackClient)
        m_rackClient->requestSetChannelSolo(!m_rackSolo);
}

void Backend::applyExternalClock(const RackProtocol::ClockState &clock, bool forceLink) {
    if (!m_rackSyncEnabled && !forceLink)
        return;

    bool playingChangedFlag = false;
    bool stateChangedFlag = false;
    m_applyingRackUpdate = true;
    {
        QMutexLocker locker(&m_audioMutex);
        if (forceLink)
            m_rackLinked = true;
        const bool wasPlaying = m_playing;
        m_rackClock = clock;

        if (std::abs(m_state.bpm - clock.bpm) > 1e-4 ||
            std::abs(m_state.swing - clock.swing) > 1e-4 ||
            m_state.activeBank != clock.activeBank ||
            m_state.chainAB != clock.chainAB) {
            m_state.bpm = clock.bpm;
            m_state.swing = clock.swing;
            m_state.activeBank = clock.activeBank;
            m_state.chainAB = clock.chainAB;
            stateChangedFlag = true;
        }

        m_playing = clock.playing;
        if (!m_playing) {
            m_currentStep = -1;
            m_playingBank = m_state.activeBank;
            m_syncClockLocked = false;
            m_lastTriggeredAbsStep = -1;
        } else if (!wasPlaying) {
            m_syncClockLocked = false;
            m_lastTriggeredAbsStep = -1;
        }
        playingChangedFlag = (wasPlaying != m_playing);
    }
    m_applyingRackUpdate = false;

    if (stateChangedFlag) {
        ++m_revision;
        emit stateChanged();
    }
    if (playingChangedFlag) {
        emit playingChanged();
        emit currentStepChanged();
    }
    emit rackSyncChanged();
}

void Backend::applyExternalMix(double channelVolume, bool muted, bool solo, double rackGain) {
    bool volChanged = false;
    m_applyingRackUpdate = true;
    {
        QMutexLocker locker(&m_audioMutex);
        m_rackMuted = muted;
        m_rackSolo = solo;
        m_rackGainTarget = std::clamp(rackGain, 0.0, 1.5);
        const double clampedVol = std::clamp(channelVolume, 0.0, 1.0);
        if (std::abs(m_state.masterVolume - clampedVol) > 1e-4) {
            m_state.masterVolume = clampedVol;
            m_synth.setMasterVolume(static_cast<float>(clampedVol));
            volChanged = true;
        }
    }
    m_applyingRackUpdate = false;

    if (volChanged) {
        ++m_revision;
        emit stateChanged();
    }
    emit rackSyncChanged();
}

void Backend::applyExternalBusRouting(int shmSlot, int routeMode, double sendTape, double sendChorus,
                                      double sendRackGain) {
    {
        QMutexLocker busLock(&m_busMutex);
        if (shmSlot >= 0) {
            if (!m_busProducer.isAttached() || !m_busProducer.isHubAlive())
                m_busProducer.attach();
        } else {
            m_busProducer.detach();
        }
    }
    {
        QMutexLocker locker(&m_audioMutex);
        m_shmSlot = shmSlot;
        m_routeMode = std::clamp(routeMode, static_cast<int>(RackAudioBus::RouteMain),
                                 static_cast<int>(RackAudioBus::RouteBoth));
        m_sendTape = std::clamp(sendTape, 0.0, 1.0);
        m_sendChorus = std::clamp(sendChorus, 0.0, 1.0);
        m_rackSendGainTarget = std::clamp(sendRackGain, 0.0, 1.5);
    }
}

void Backend::triggerStepVoicesLocked(int bankIndex, int step) {
    const auto &bank = m_state.banks[std::clamp(bankIndex, 0, 1)];
    const float accent = bank.accents[step] ? static_cast<float>(m_state.accentLevel) : 0.0f;
    for (int v = 0; v < Synth808::VoiceCount; ++v) {
        if (bank.steps[v][step])
            m_synth.trigger(v, accent);
    }
}

qint64 Backend::generateAudioBytes(char *data, qint64 maxBytes) {
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    m_lastAudioPullMs.store(nowMs, std::memory_order_relaxed);
    const int bytesPerFrame = 4; // 2 channels * sizeof(qint16)
    const int totalFrames = static_cast<int>(maxBytes / bytesPerFrame);
    if (totalFrames <= 0)
        return 0;

    QVector<float> floatBuf(totalFrames * 2);
    int stepChangedTo = -2;
    int bankChangedTo = -1;
    float peak = 0.0f;
    double targetDryGain = 1.0;
    double targetTapeFeed = 0.0;
    double targetChorusFeed = 0.0;
    int shmSlotSnapshot = -1;
    bool linkedSnapshot = false;

    {
        QMutexLocker locker(&m_audioMutex);
        targetDryGain = (m_routeMode == RackAudioBus::RouteMain) ? m_rackGainTarget : 0.0;
        const double tapeAmt = (m_routeMode == RackAudioBus::RouteTape || m_routeMode == RackAudioBus::RouteBoth)
                                   ? 1.0 : m_sendTape;
        const double chorusAmt = (m_routeMode == RackAudioBus::RouteChorus || m_routeMode == RackAudioBus::RouteBoth)
                                     ? 1.0 : m_sendChorus;
        targetTapeFeed = m_rackSendGainTarget * tapeAmt;
        targetChorusFeed = m_rackSendGainTarget * chorusAmt;
        shmSlotSnapshot = m_shmSlot;
        linkedSnapshot = m_rackLinked;
        int framesRemaining = totalFrames;
        int frameOffset = 0;

        while (framesRemaining > 0) {
            if (!m_playing) {
                const float p = m_synth.renderFrames(floatBuf.data() + frameOffset * 2, framesRemaining);
                peak = std::max(peak, p);
                break;
            }

            if (m_rackLinked && m_rackSyncEnabled) {
                const qint64 nowUs = RackProtocol::monotonicNowUs();
                double targetPos = m_rackClock.continuousStepAt(nowUs);
                const double baseStepPerSample = std::clamp(m_state.bpm, 40.0, 240.0) /
                                                 (15.0 * Synth808::SampleRate);

                if (!m_syncClockLocked || std::abs(targetPos - m_syncedContinuousStep) > 0.35) {
                    m_syncedContinuousStep = targetPos;
                    const qint64 curAbs = RackProtocol::activeStepAtPos(targetPos, m_state.swing);
                    if (!m_syncClockLocked && curAbs == 0 && targetPos < 0.12) {
                        m_lastTriggeredAbsStep = 0;
                        m_currentStep = 0;
                        m_playingBank = m_state.chainAB ? 0 : m_state.activeBank;
                        stepChangedTo = 0;
                        triggerStepVoicesLocked(m_playingBank, 0);
                    } else {
                        m_lastTriggeredAbsStep = curAbs;
                        m_currentStep = curAbs >= 0 ? static_cast<int>(curAbs % 16) : 0;
                        m_playingBank = m_state.chainAB
                                            ? static_cast<int>((std::max<qint64>(0, curAbs) / 16) % 2)
                                            : m_state.activeBank;
                        stepChangedTo = m_currentStep;
                    }
                    m_syncClockLocked = true;
                }

                while (framesRemaining > 0) {
                    const double err = targetPos - m_syncedContinuousStep;
                    const double rateMul = 1.0 + std::clamp(err * 0.12, -0.015, 0.015);
                    const double stepPerSample = baseStepPerSample * rateMul;
                    const qint64 nextAbs = m_lastTriggeredAbsStep + 1;
                    const double nextPos = RackProtocol::triggerPosForStep(nextAbs, m_state.swing);
                    const double stepsLeft = nextPos - m_syncedContinuousStep;
                    const int samplesToNext = stepsLeft <= 0.0
                                                  ? 0
                                                  : std::max(1, static_cast<int>(std::ceil(stepsLeft / stepPerSample)));

                    if (samplesToNext == 0) {
                        m_lastTriggeredAbsStep = nextAbs;
                        m_currentStep = static_cast<int>(nextAbs % 16);
                        m_playingBank = m_state.chainAB
                                            ? static_cast<int>((nextAbs / 16) % 2)
                                            : m_state.activeBank;
                        stepChangedTo = m_currentStep;
                        triggerStepVoicesLocked(m_playingBank, m_currentStep);
                        continue;
                    }

                    const int chunk = std::min(framesRemaining, samplesToNext);
                    const float p = m_synth.renderFrames(floatBuf.data() + frameOffset * 2, chunk);
                    peak = std::max(peak, p);

                    m_syncedContinuousStep += chunk * stepPerSample;
                    targetPos += chunk * baseStepPerSample;
                    frameOffset += chunk;
                    framesRemaining -= chunk;

                    if (m_syncedContinuousStep >= nextPos - 1e-6) {
                        m_lastTriggeredAbsStep = nextAbs;
                        m_currentStep = static_cast<int>(nextAbs % 16);
                        m_playingBank = m_state.chainAB
                                            ? static_cast<int>((nextAbs / 16) % 2)
                                            : m_state.activeBank;
                        stepChangedTo = m_currentStep;
                        triggerStepVoicesLocked(m_playingBank, m_currentStep);
                    }
                }
                break;
            }

            // Standalone internal sample clock.
            // 16th note base duration in samples = (60 / bpm / 4) * SampleRate
            const double baseStepSamples = (15.0 / std::clamp(m_state.bpm, 40.0, 240.0)) * Synth808::SampleRate;
            const double swingOffset = (m_currentStep % 2 == 0) ? (1.0 + 0.65 * m_state.swing)
                                                                : (1.0 - 0.65 * m_state.swing);
            const double currentStepDuration = std::max(256.0, baseStepSamples * swingOffset);
            const int samplesToNextStep = std::max(1, static_cast<int>(std::ceil(currentStepDuration - m_stepPhaseSamples)));
            const int chunk = std::min(framesRemaining, samplesToNextStep);

            const float p = m_synth.renderFrames(floatBuf.data() + frameOffset * 2, chunk);
            peak = std::max(peak, p);

            m_stepPhaseSamples += chunk;
            frameOffset += chunk;
            framesRemaining -= chunk;

            if (m_stepPhaseSamples >= currentStepDuration) {
                m_stepPhaseSamples -= currentStepDuration;
                m_currentStep = (m_currentStep + 1) % 16;
                if (m_currentStep == 0 && m_state.chainAB) {
                    m_playingBank = 1 - m_playingBank;
                    bankChangedTo = m_playingBank;
                }
                stepChangedTo = m_currentStep;
                triggerStepVoicesLocked(m_playingBank, m_currentStep);
            }
        }
    }

    auto *outPcm = reinterpret_cast<qint16 *>(data);
    const bool pushBus = (shmSlotSnapshot >= 0);
    QVector<float> tapeBuf;
    QVector<float> chorusBuf;
    if (pushBus) {
        tapeBuf.resize(totalFrames * 2);
        chorusBuf.resize(totalFrames * 2);
    }

    float postPeak = 0.0f;
    for (int f = 0; f < totalFrames; ++f) {
        m_rackGainCurrent += (targetDryGain - m_rackGainCurrent) * 0.0045;
        m_tapeFeedCurrent += (targetTapeFeed - m_tapeFeedCurrent) * 0.0045;
        m_chorusFeedCurrent += (targetChorusFeed - m_chorusFeedCurrent) * 0.0045;
        const float dryG = static_cast<float>(m_rackGainCurrent);
        const float tapeG = static_cast<float>(m_tapeFeedCurrent);
        const float chorG = static_cast<float>(m_chorusFeedCurrent);

        const float srcL = floatBuf[f * 2];
        const float srcR = floatBuf[f * 2 + 1];

        const float l = std::clamp(srcL * dryG, -1.0f, 1.0f);
        const float r = std::clamp(srcR * dryG, -1.0f, 1.0f);
        outPcm[f * 2] = static_cast<qint16>(std::lrint(l * 32767.0f));
        outPcm[f * 2 + 1] = static_cast<qint16>(std::lrint(r * 32767.0f));

        if (pushBus) {
            tapeBuf[f * 2] = srcL * tapeG;
            tapeBuf[f * 2 + 1] = srcR * tapeG;
            chorusBuf[f * 2] = srcL * chorG;
            chorusBuf[f * 2 + 1] = srcR * chorG;
        }

        const float meterG = std::max({dryG, tapeG, chorG});
        postPeak = std::max(postPeak, std::max(std::abs(srcL), std::abs(srcR)) * meterG);
    }
    peak = postPeak;

    if (pushBus) {
        QMutexLocker busLock(&m_busMutex);
        m_busProducer.pushFrames(shmSlotSnapshot, tapeBuf.constData(), chorusBuf.constData(), totalFrames);
    }

    // Post step changes immediately, and throttle meter/telemetry posts to ~30 Hz so
    // the GUI thread never accumulates a backlog while hidden on another workspace.
    const bool meterDue = (nowMs - m_lastUiMeterPostMs) >= 33;
    if (stepChangedTo >= -1 || (meterDue && (peak > 0.005f || m_peakLevel > 0.005 || linkedSnapshot))) {
        if (meterDue)
            m_lastUiMeterPostMs = nowMs;
        QMetaObject::invokeMethod(this, [this, stepChangedTo, bankChangedTo, peak] {
            Q_UNUSED(bankChangedTo)
            if (stepChangedTo >= -1)
                emit currentStepChanged();
            const double smoothed = std::max(static_cast<double>(peak), m_peakLevel * 0.80);
            const double clampedPeak = smoothed < 0.004 ? 0.0 : smoothed;
            if (std::abs(clampedPeak - m_peakLevel) > 0.01 || (clampedPeak == 0.0 && m_peakLevel > 0.0)) {
                m_peakLevel = clampedPeak;
                emit peakLevelChanged();
            }
            if (m_rackClient && m_rackLinked) {
                m_rackClient->reportTelemetry(m_peakLevel, m_state.presetName,
                                              m_state.activeBank, m_state.chainAB);
            }
        }, Qt::QueuedConnection);
    }

    return static_cast<qint64>(totalFrames * bytesPerFrame);
}

void Backend::setBpm(double bpm) {
    const double clamped = std::clamp(std::round(bpm * 2.0) / 2.0, 40.0, 240.0);
    if (std::abs(clamped - m_state.bpm) < 1e-4)
        return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBpm(clamped);
        return;
    }
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.bpm = clamped;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::adjustBpm(double delta) {
    setBpm(m_state.bpm + delta);
}

void Backend::setSwing(double swing) {
    const double clamped = std::clamp(swing, 0.0, 0.75);
    if (std::abs(clamped - m_state.swing) < 1e-4)
        return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetSwing(clamped);
        return;
    }
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.swing = clamped;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::setAccentLevel(double level) {
    const double clamped = std::clamp(level, 0.0, 1.0);
    if (std::abs(clamped - m_state.accentLevel) < 1e-4)
        return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.accentLevel = clamped;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::setMasterDrive(double drive) {
    const double clamped = std::clamp(drive, 0.0, 1.0);
    if (std::abs(clamped - m_state.masterDrive) < 1e-4)
        return;
    pushUndo();
    m_state.masterDrive = clamped;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

void Backend::setMasterVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_state.masterVolume) < 1e-4)
        return;
    m_state.masterVolume = clamped;
    applyStateToSynth();
    if (m_rackLinked && m_rackClient && !m_applyingRackUpdate)
        m_rackClient->requestSetChannelVolume(clamped);
    ++m_revision;
    emit stateChanged();
}

bool Backend::stepAt(int voice, int step) const {
    if (voice < 0 || voice >= Synth808::VoiceCount || step < 0 || step >= 16)
        return false;
    return m_state.banks[m_state.activeBank].steps[voice][step];
}

void Backend::setStep(int voice, int step, bool enabled) {
    if (voice < 0 || voice >= Synth808::VoiceCount || step < 0 || step >= 16)
        return;
    if (m_state.banks[m_state.activeBank].steps[voice][step] == enabled)
        return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[m_state.activeBank].steps[voice][step] = enabled;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleStep(int voice, int step) {
    if (voice < 0 || voice >= Synth808::VoiceCount || step < 0 || step >= 16)
        return;
    setStep(voice, step, !stepAt(voice, step));
}

void Backend::toggleStepAtCursor() {
    toggleStep(m_selectedVoice, m_cursorStep);
}

bool Backend::accentAt(int step) const {
    if (step < 0 || step >= 16)
        return false;
    return m_state.banks[m_state.activeBank].accents[step];
}

void Backend::setAccent(int step, bool enabled) {
    if (step < 0 || step >= 16)
        return;
    if (m_state.banks[m_state.activeBank].accents[step] == enabled)
        return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[m_state.activeBank].accents[step] = enabled;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleAccent(int step) {
    if (step < 0 || step >= 16)
        return;
    setAccent(step, !accentAt(step));
}

void Backend::toggleAccentAtCursor() {
    toggleAccent(m_cursorStep);
}

void Backend::triggerVoice(int voice) {
    if (voice < 0 || voice >= Synth808::VoiceCount)
        return;
    selectVoice(voice);
    {
        QMutexLocker locker(&m_audioMutex);
        m_synth.trigger(voice, static_cast<float>(m_state.accentLevel * 0.5));
    }
    emit voiceTriggered(voice);
}

QString Backend::voiceCode(int voice) const {
    return QString::fromLatin1(Synth808::metadata(voice).code);
}

QString Backend::voiceName(int voice) const {
    switch (std::clamp(voice, 0, Synth808::VoiceCount - 1)) {
    case Synth808::BD: return tr("Bass Drum");
    case Synth808::SD: return tr("Snare Drum");
    case Synth808::LT: return tr("Low Tom");
    case Synth808::MT: return tr("Mid Tom");
    case Synth808::HT: return tr("High Tom");
    case Synth808::RS: return tr("Rim Shot");
    case Synth808::CP: return tr("Hand Clap");
    case Synth808::CB: return tr("Cowbell");
    case Synth808::MA: return tr("Maracas");
    case Synth808::CY: return tr("Cymbal");
    case Synth808::OH: return tr("Open Hi-Hat");
    case Synth808::CH: return tr("Closed Hi-Hat");
    }
    return {};
}

QString Backend::voiceColor(int voice) const {
    return QString::fromLatin1(Synth808::metadata(voice).badgeColor);
}

QString Backend::voiceTextColor(int voice) const {
    return QString::fromLatin1(Synth808::metadata(voice).textColor);
}

QString Backend::voiceShortcut(int voice) const {
    return QString::fromLatin1(Synth808::metadata(voice).shortcutKey);
}

QString Backend::voiceKnobLabel(int voice, int knobIndex) const {
    const auto &meta = Synth808::metadata(voice);
    switch (knobIndex) {
    case 0: return tr("Level");
    case 1: return tr(meta.knob2Label);
    case 2: return tr(meta.knob3Label);
    case 3: return tr(meta.knob4Label);
    default: return {};
    }
}

double Backend::voiceLevel(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return 0.0;
    return m_state.voices[voice].level;
}

void Backend::setVoiceLevel(int voice, double value) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    const float clamped = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    if (std::abs(m_state.voices[voice].level - clamped) < 1e-4f) return;
    pushUndo();
    m_state.voices[voice].level = clamped;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

double Backend::voiceTune(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return 0.0;
    return m_state.voices[voice].tune;
}

void Backend::setVoiceTune(int voice, double value) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    const float clamped = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    if (std::abs(m_state.voices[voice].tune - clamped) < 1e-4f) return;
    pushUndo();
    m_state.voices[voice].tune = clamped;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

double Backend::voiceDecay(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return 0.0;
    return m_state.voices[voice].decay;
}

void Backend::setVoiceDecay(int voice, double value) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    const float clamped = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    if (std::abs(m_state.voices[voice].decay - clamped) < 1e-4f) return;
    pushUndo();
    m_state.voices[voice].decay = clamped;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

double Backend::voiceTone(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return 0.0;
    return m_state.voices[voice].tone;
}

void Backend::setVoiceTone(int voice, double value) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    const float clamped = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    if (std::abs(m_state.voices[voice].tone - clamped) < 1e-4f) return;
    pushUndo();
    m_state.voices[voice].tone = clamped;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

bool Backend::voiceMuted(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return false;
    return m_state.voices[voice].muted;
}

void Backend::toggleVoiceMute(int voice) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    pushUndo();
    m_state.voices[voice].muted = !m_state.voices[voice].muted;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

bool Backend::voiceSolo(int voice) const {
    if (voice < 0 || voice >= Synth808::VoiceCount) return false;
    return m_state.voices[voice].solo;
}

void Backend::toggleVoiceSolo(int voice) {
    if (voice < 0 || voice >= Synth808::VoiceCount) return;
    pushUndo();
    m_state.voices[voice].solo = !m_state.voices[voice].solo;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

void Backend::selectVoice(int voice) {
    const int clamped = std::clamp(voice, 0, Synth808::VoiceCount - 1);
    if (clamped == m_selectedVoice)
        return;
    m_selectedVoice = clamped;
    emit selectedVoiceChanged();
}

void Backend::moveVoiceSelection(int delta) {
    const int next = (m_selectedVoice + delta + Synth808::VoiceCount) % Synth808::VoiceCount;
    selectVoice(next);
}

void Backend::setCursorStep(int step) {
    const int clamped = std::clamp(step, 0, 15);
    if (clamped == m_cursorStep)
        return;
    m_cursorStep = clamped;
    emit cursorStepChanged();
}

void Backend::moveCursorStep(int delta) {
    const int next = (m_cursorStep + delta + 16) % 16;
    setCursorStep(next);
}

void Backend::setPatternBank(int bank) {
    const int clamped = std::clamp(bank, 0, 1);
    if (m_state.activeBank == clamped && !m_state.chainAB)
        return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBank(clamped, false);
        return;
    }
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.activeBank = clamped;
        m_state.chainAB = false;
        m_playingBank = clamped;
    }
    ++m_revision;
    emit stateChanged();
    emit currentStepChanged();
}

void Backend::setChainAB(bool chain) {
    if (m_state.chainAB == chain)
        return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBank(m_state.activeBank, chain);
        return;
    }
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.chainAB = chain;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::cyclePatternMode() {
    if (!m_state.chainAB && m_state.activeBank == 0) {
        setPatternBank(1);
    } else if (!m_state.chainAB && m_state.activeBank == 1) {
        setPatternBank(0);
        setChainAB(true);
    } else {
        setChainAB(false);
        setPatternBank(0);
    }
}

void Backend::copyBankAToB() {
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[1] = m_state.banks[0];
    }
    setStatus(tr("Copied Pattern A to Pattern B"));
    ++m_revision;
    emit stateChanged();
}

void Backend::clearPattern() {
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[m_state.activeBank] = PatternBank{};
    }
    setStatus(tr("Cleared current pattern"));
    ++m_revision;
    emit stateChanged();
}

void Backend::newProject() {
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[0] = PatternBank{};
        m_state.banks[1] = PatternBank{};
        m_state.bpm = 120.0;
        m_state.swing = 0.0;
        m_state.accentLevel = 0.78;
        m_state.masterDrive = 0.25;
        m_state.activeBank = 0;
        m_state.chainAB = false;
        m_state.presetName = tr("Init Pattern");
        for (int i = 0; i < Synth808::VoiceCount; ++i) {
            const auto &m = Synth808::metadata(i);
            m_state.voices[i] = {m.defaultLevel, m.defaultTune, m.defaultDecay, m.defaultTone, false, false};
        }
    }
    applyStateToSynth();
    m_undoStack.clear();
    m_redoStack.clear();
    m_filePath.clear();
    setDirty(false);
    ++m_revision;
    emit undoStackChanged();
    emit fileChanged();
    emit stateChanged();
}

QStringList Backend::presetNames() const {
    return {
        "Planet Electro",
        "Marvin Soul",
        "Miami Bass",
        "Egyptian 808",
        "Boom Bap 88",
        "Acid Warehouse",
        "Sub Trap"
    };
}

bool Backend::loadPreset(const QString &name) {
    if (!presetNames().contains(name))
        return false;

    pushUndo();
    ProjectSnapshot next;
    next.presetName = name;
    for (int i = 0; i < Synth808::VoiceCount; ++i) {
        const auto &m = Synth808::metadata(i);
        next.voices[i] = {m.defaultLevel, m.defaultTune, m.defaultDecay, m.defaultTone, false, false};
    }

    auto &A = next.banks[0];
    auto &B = next.banks[1];

    if (name == "Planet Electro") {
        next.bpm = 124.0;
        next.swing = 0.06;
        next.voices[Synth808::BD].decay = 0.72f;
        setAccentMask(A, 0b1000100010001010);
        setMask(A, Synth808::BD, 0b1000001000100000);
        setMask(A, Synth808::SD, 0b0000100000001000);
        setMask(A, Synth808::CP, 0b0000100000001010);
        setMask(A, Synth808::CB, 0b1001001010010100);
        setMask(A, Synth808::RS, 0b0010010001000010);
        setMask(A, Synth808::OH, 0b0010000000100000);
        setMask(A, Synth808::CH, 0b1101111111011111);
        B = A;
        setMask(B, Synth808::HT, 0b0000000000010000);
        setMask(B, Synth808::MT, 0b0000000000001100);
        setMask(B, Synth808::LT, 0b0000000000000011);
    } else if (name == "Marvin Soul") {
        next.bpm = 95.0;
        next.swing = 0.14;
        next.voices[Synth808::BD].decay = 0.45f;
        next.voices[Synth808::RS].tone = 0.78f; // Claves character
        setAccentMask(A, 0b1000001010000000);
        setMask(A, Synth808::BD, 0b1000001100000100);
        setMask(A, Synth808::SD, 0b0000100000001000);
        setMask(A, Synth808::RS, 0b0010010000100010);
        setMask(A, Synth808::MA, 0b1111111111111111);
        setMask(A, Synth808::OH, 0b0000000100000010);
        setMask(A, Synth808::CH, 0b1010101010101001);
        setMask(A, Synth808::LT, 0b0000000001000010);
        B = A;
        setMask(B, Synth808::CP, 0b0000100000001001);
        setMask(B, Synth808::MT, 0b0000000010100000);
    } else if (name == "Miami Bass") {
        next.bpm = 130.0;
        next.swing = 0.0;
        next.voices[Synth808::BD].decay = 0.92f;
        next.voices[Synth808::BD].tune = 0.30f;
        setAccentMask(A, 0b1001001000101000);
        setMask(A, Synth808::BD, 0b1001001000100010);
        setMask(A, Synth808::SD, 0b0000100000001000);
        setMask(A, Synth808::CP, 0b0000100000001000);
        setMask(A, Synth808::CB, 0b1010100101001010);
        setMask(A, Synth808::OH, 0b0010001000100010);
        setMask(A, Synth808::CH, 0b1101110111011101);
        B = A;
        setMask(B, Synth808::HT, 0b0000000011000000);
        setMask(B, Synth808::MT, 0b0000000000110000);
        setMask(B, Synth808::LT, 0b0000000000001110);
    } else if (name == "Egyptian 808") {
        next.bpm = 118.0;
        next.swing = 0.05;
        setAccentMask(A, 0b1000100010101000);
        setMask(A, Synth808::BD, 0b1010000010110000);
        setMask(A, Synth808::SD, 0b0000100000001001);
        setMask(A, Synth808::CP, 0b0000100100001000);
        setMask(A, Synth808::CB, 0b0100101001001010);
        setMask(A, Synth808::CY, 0b1000000000000000);
        setMask(A, Synth808::OH, 0b0010001000100010);
        setMask(A, Synth808::CH, 0b1001100110011001);
        B = A;
        setMask(B, Synth808::SD, 0b0000100000001111);
    } else if (name == "Boom Bap 88") {
        next.bpm = 90.0;
        next.swing = 0.24;
        next.voices[Synth808::BD].decay = 0.58f;
        next.voices[Synth808::SD].tone = 0.78f;
        setAccentMask(A, 0b1000100001001000);
        setMask(A, Synth808::BD, 0b1001000100100000);
        setMask(A, Synth808::SD, 0b0000100000001000);
        setMask(A, Synth808::RS, 0b0000000001000010);
        setMask(A, Synth808::OH, 0b0001000000010000);
        setMask(A, Synth808::CH, 0b1010101010101010);
        B = A;
        setMask(B, Synth808::BD, 0b1001000101100010);
    } else if (name == "Acid Warehouse") {
        next.bpm = 128.0;
        next.swing = 0.08;
        setAccentMask(A, 0b1010101010101010);
        setMask(A, Synth808::BD, 0b1000100010001000);
        setMask(A, Synth808::CP, 0b0000100000001000);
        setMask(A, Synth808::OH, 0b0010001000100010);
        setMask(A, Synth808::CH, 0b1101110111011101);
        setMask(A, Synth808::LT, 0b0001001001000010);
        setMask(A, Synth808::MT, 0b0100010000010100);
        setMask(A, Synth808::RS, 0b0010000100100001);
        B = A;
        setMask(B, Synth808::SD, 0b0000100000101011);
    } else if (name == "Sub Trap") {
        next.bpm = 140.0;
        next.swing = 0.0;
        next.voices[Synth808::BD].decay = 0.95f;
        next.voices[Synth808::BD].tune = 0.25f;
        setAccentMask(A, 0b1000000010000010);
        setMask(A, Synth808::BD, 0b1000001000010000);
        setMask(A, Synth808::SD, 0b0000000010000000);
        setMask(A, Synth808::CP, 0b0000000010000000);
        setMask(A, Synth808::OH, 0b0000100000001000);
        setMask(A, Synth808::CH, 0b1111011111110111);
        setMask(A, Synth808::RS, 0b0001000000100010);
        B = A;
        setMask(B, Synth808::BD, 0b1001001000010010);
    }

    {
        QMutexLocker locker(&m_audioMutex);
        m_state = next;
        m_playingBank = m_state.activeBank;
    }
    applyStateToSynth();
    setDirty(false);
    ++m_revision;
    if (m_rackClient && m_rackLinked) {
        m_rackClient->reportTelemetry(m_peakLevel, m_state.presetName,
                                      m_state.activeBank, m_state.chainAB, true);
    }
    emit stateChanged();
    emit currentStepChanged();
    return true;
}

void Backend::nextPreset() {
    const QStringList names = presetNames();
    const int idx = names.indexOf(m_state.presetName);
    loadPreset(names[(idx + 1) % names.size()]);
}

void Backend::undo() {
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.push_back(m_state);
    {
        QMutexLocker locker(&m_audioMutex);
        m_state = m_undoStack.takeLast();
    }
    applyStateToSynth();
    ++m_revision;
    emit undoStackChanged();
    emit stateChanged();
}

void Backend::redo() {
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.push_back(m_state);
    {
        QMutexLocker locker(&m_audioMutex);
        m_state = m_redoStack.takeLast();
    }
    applyStateToSynth();
    ++m_revision;
    emit undoStackChanged();
    emit stateChanged();
}

void Backend::openProjectDialog() {
    m_picker->openFile(tr("Open 808 Pattern"), m_lastFolder, tr("808 Pattern (*.808)"), "*.808",
                       [this](const QString &path) {
                           if (path.isEmpty())
                               return;
                           QString err;
                           if (!loadFile(path, &err))
                               setStatus(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), err));
                       });
}

void Backend::saveProjectDialog() {
    if (!m_filePath.isEmpty()) {
        QString err;
        if (!saveFile(m_filePath, &err))
            setStatus(tr("Could not save %1: %2").arg(QFileInfo(m_filePath).fileName(), err));
        return;
    }
    saveProjectAsDialog();
}

void Backend::saveProjectAsDialog() {
    const QString suggested = m_state.presetName.isEmpty()
                                  ? QStringLiteral("pattern.808")
                                  : m_state.presetName.toLower().replace(' ', '-') + QStringLiteral(".808");
    m_picker->saveFile(tr("Save 808 Pattern"), m_lastFolder, suggested, tr("808 Pattern (*.808)"), "*.808",
                       [this](const QString &path) {
                           if (path.isEmpty())
                               return;
                           QString target = path;
                           if (!target.endsWith(".808", Qt::CaseInsensitive))
                               target += ".808";
                           QString err;
                           if (!saveFile(target, &err))
                               setStatus(tr("Could not save %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

void Backend::exportWavDialog() {
    const QString base = !m_filePath.isEmpty() ? QFileInfo(m_filePath).completeBaseName()
                       : !m_state.presetName.isEmpty() ? m_state.presetName.toLower().replace(' ', '-')
                                                       : QStringLiteral("808-loop");
    m_picker->saveFile(tr("Export WAV Loop"), m_lastFolder, base + QStringLiteral(".wav"), tr("WAV Audio (*.wav)"),
                       "*.wav", [this](const QString &path) {
                           if (path.isEmpty())
                               return;
                           QString target = path;
                           if (!target.endsWith(".wav", Qt::CaseInsensitive))
                               target += ".wav";
                           QString err;
                           if (!exportWav(target, 2, &err))
                               setStatus(tr("Could not export %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

QJsonObject Backend::toJson() const {
    QJsonObject root;
    root["format"] = "omarchy-808";
    root["version"] = 1;
    root["name"] = m_state.presetName;
    root["bpm"] = m_state.bpm;
    root["swing"] = m_state.swing;
    root["accentLevel"] = m_state.accentLevel;
    root["masterDrive"] = m_state.masterDrive;
    root["masterVolume"] = m_state.masterVolume;
    root["activeBank"] = m_state.activeBank;
    root["chainAB"] = m_state.chainAB;

    QJsonObject voicesObj;
    for (int v = 0; v < Synth808::VoiceCount; ++v) {
        const auto &vp = m_state.voices[v];
        QJsonObject vo;
        vo["level"] = vp.level;
        vo["tune"] = vp.tune;
        vo["decay"] = vp.decay;
        vo["tone"] = vp.tone;
        vo["muted"] = vp.muted;
        vo["solo"] = vp.solo;
        voicesObj[voiceCode(v)] = vo;
    }
    root["voices"] = voicesObj;

    QJsonArray banksArr;
    for (int b = 0; b < 2; ++b) {
        QJsonObject bankObj;
        QJsonArray accArr;
        for (int s = 0; s < 16; ++s)
            accArr.append(m_state.banks[b].accents[s] ? 1 : 0);
        bankObj["accents"] = accArr;

        QJsonObject stepsObj;
        for (int v = 0; v < Synth808::VoiceCount; ++v) {
            QJsonArray row;
            for (int s = 0; s < 16; ++s)
                row.append(m_state.banks[b].steps[v][s] ? 1 : 0);
            stepsObj[voiceCode(v)] = row;
        }
        bankObj["steps"] = stepsObj;
        banksArr.append(bankObj);
    }
    root["banks"] = banksArr;
    return root;
}

bool Backend::fromJson(const QJsonObject &obj, QString *errorOut) {
    if (obj.value("format").toString() != "omarchy-808") {
        if (errorOut)
            *errorOut = tr("Not a valid 808 pattern file");
        return false;
    }

    const double bpmVal = obj.value("bpm").toDouble(-1.0);
    if (bpmVal < 40.0 || bpmVal > 240.0) {
        if (errorOut)
            *errorOut = tr("BPM must be between 40 and 240");
        return false;
    }

    ProjectSnapshot next = m_state;
    next.presetName = obj.value("name").toString(tr("Custom Pattern"));
    next.bpm = bpmVal;
    next.swing = std::clamp(obj.value("swing").toDouble(0.0), 0.0, 0.75);
    next.accentLevel = std::clamp(obj.value("accentLevel").toDouble(0.78), 0.0, 1.0);
    next.masterDrive = std::clamp(obj.value("masterDrive").toDouble(0.25), 0.0, 1.0);
    next.masterVolume = std::clamp(obj.value("masterVolume").toDouble(0.85), 0.0, 1.0);
    next.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
    next.chainAB = obj.value("chainAB").toBool(false);

    const QJsonObject voicesObj = obj.value("voices").toObject();
    for (int v = 0; v < Synth808::VoiceCount; ++v) {
        const QString code = voiceCode(v);
        if (!voicesObj.contains(code))
            continue;
        const QJsonObject vo = voicesObj.value(code).toObject();
        auto &vp = next.voices[v];
        vp.level = std::clamp(static_cast<float>(vo.value("level").toDouble(vp.level)), 0.0f, 1.0f);
        vp.tune = std::clamp(static_cast<float>(vo.value("tune").toDouble(vp.tune)), 0.0f, 1.0f);
        vp.decay = std::clamp(static_cast<float>(vo.value("decay").toDouble(vp.decay)), 0.0f, 1.0f);
        vp.tone = std::clamp(static_cast<float>(vo.value("tone").toDouble(vp.tone)), 0.0f, 1.0f);
        vp.muted = vo.value("muted").toBool(false);
        vp.solo = vo.value("solo").toBool(false);
    }

    const QJsonArray banksArr = obj.value("banks").toArray();
    for (int b = 0; b < std::min<int>(2, banksArr.size()); ++b) {
        const QJsonObject bankObj = banksArr[b].toObject();
        const QJsonArray accArr = bankObj.value("accents").toArray();
        for (int s = 0; s < 16; ++s)
            next.banks[b].accents[s] = (s < accArr.size()) && (accArr[s].toInt(0) != 0);

        const QJsonObject stepsObj = bankObj.value("steps").toObject();
        for (int v = 0; v < Synth808::VoiceCount; ++v) {
            const QJsonArray row = stepsObj.value(voiceCode(v)).toArray();
            for (int s = 0; s < 16; ++s)
                next.banks[b].steps[v][s] = (s < row.size()) && (row[s].toInt(0) != 0);
        }
    }

    {
        QMutexLocker locker(&m_audioMutex);
        m_state = next;
        m_playingBank = m_state.activeBank;
    }
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
    return true;
}

bool Backend::loadFile(const QString &path, QString *errorOut) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = parseError.errorString();
        return false;
    }

    if (!fromJson(doc.object(), errorOut))
        return false;

    m_filePath = QFileInfo(path).absoluteFilePath();
    m_lastFolder = QFileInfo(path).absolutePath();
    m_undoStack.clear();
    m_redoStack.clear();
    setDirty(false);
    setStatus(tr("Loaded %1").arg(QFileInfo(path).fileName()));
    emit fileChanged();
    emit undoStackChanged();
    return true;
}

bool Backend::saveFile(const QString &path, QString *errorOut) {
    // Save atomically via QSaveFile so originals are never corrupted on failure.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    m_filePath = QFileInfo(path).absoluteFilePath();
    m_lastFolder = QFileInfo(path).absolutePath();
    setDirty(false);
    setStatus(tr("Saved %1").arg(QFileInfo(path).fileName()));
    emit fileChanged();
    return true;
}

QVector<float> Backend::renderOfflinePattern(int bars) const {
    const int numBars = std::clamp(bars, 1, 16);
    Synth808 offlineSynth;
    offlineSynth.setMasterDrive(static_cast<float>(m_state.masterDrive));
    offlineSynth.setMasterVolume(static_cast<float>(m_state.masterVolume));
    for (int v = 0; v < Synth808::VoiceCount; ++v)
        offlineSynth.setVoiceParams(v, m_state.voices[v]);

    const double baseStepSamples = (15.0 / std::clamp(m_state.bpm, 40.0, 240.0)) * Synth808::SampleRate;
    QVector<float> allSamples;

    for (int bar = 0; bar < numBars; ++bar) {
        const int bankIdx = m_state.chainAB ? (bar % 2) : m_state.activeBank;
        const auto &bank = m_state.banks[bankIdx];
        for (int step = 0; step < 16; ++step) {
            const float accent = bank.accents[step] ? static_cast<float>(m_state.accentLevel) : 0.0f;
            for (int v = 0; v < Synth808::VoiceCount; ++v) {
                if (bank.steps[v][step])
                    offlineSynth.trigger(v, accent);
            }

            const double swingOffset = (step % 2 == 0) ? (1.0 + 0.65 * m_state.swing)
                                                       : (1.0 - 0.65 * m_state.swing);
            const int stepFrames = std::max(256, static_cast<int>(std::lround(baseStepSamples * swingOffset)));
            const int prevSize = allSamples.size();
            allSamples.resize(prevSize + stepFrames * 2);
            offlineSynth.renderFrames(allSamples.data() + prevSize, stepFrames);
        }
    }
    return allSamples;
}

bool Backend::renderSyncedWav(const QString &path, int bars, double bpm, double swing,
                              int activeBank, bool chainAB, double gain, QString *errorOut) const {
    const int numBars = std::clamp(bars, 1, 16);
    Synth808 offlineSynth;
    offlineSynth.setMasterDrive(static_cast<float>(m_state.masterDrive));
    offlineSynth.setMasterVolume(static_cast<float>(std::clamp(gain, 0.0, 1.0)));
    for (int v = 0; v < Synth808::VoiceCount; ++v)
        offlineSynth.setVoiceParams(v, m_state.voices[v]);

    const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
    const double clampedSwing = std::clamp(swing, 0.0, 0.75);
    const double baseStepSamples = (15.0 / clampedBpm) * Synth808::SampleRate;
    QVector<float> allSamples;

    for (int bar = 0; bar < numBars; ++bar) {
        const int bankIdx = chainAB ? (bar % 2) : std::clamp(activeBank, 0, 1);
        const auto &bank = m_state.banks[bankIdx];
        for (int step = 0; step < 16; ++step) {
            const float accent = bank.accents[step] ? static_cast<float>(m_state.accentLevel) : 0.0f;
            for (int v = 0; v < Synth808::VoiceCount; ++v) {
                if (bank.steps[v][step])
                    offlineSynth.trigger(v, accent);
            }
            const double swingOffset = (step % 2 == 0) ? (1.0 + 0.65 * clampedSwing)
                                                       : (1.0 - 0.65 * clampedSwing);
            const int stepFrames = std::max(256, static_cast<int>(std::lround(baseStepSamples * swingOffset)));
            const int prevSize = allSamples.size();
            allSamples.resize(prevSize + stepFrames * 2);
            offlineSynth.renderFrames(allSamples.data() + prevSize, stepFrames);
        }
    }
    return Synth808::writeWavFile(path, allSamples, Synth808::SampleRate, errorOut);
}

bool Backend::exportWav(const QString &path, int bars, QString *errorOut) {
    const QVector<float> samples = renderOfflinePattern(bars);
    if (!Synth808::writeWavFile(path, samples, Synth808::SampleRate, errorOut))
        return false;

    m_lastFolder = QFileInfo(path).absolutePath();
    setStatus(tr("Exported %1").arg(QFileInfo(path).fileName()));
    return true;
}

void Backend::setStatus(const QString &message) {
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusChanged();
}

void Backend::setDirty(bool dirty) {
    if (m_dirty == dirty)
        return;
    m_dirty = dirty;
    emit dirtyChanged();
}
