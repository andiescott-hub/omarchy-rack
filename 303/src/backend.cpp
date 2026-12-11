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

struct StepSpec {
    bool on;
    int note;   // MIDI note (base in A minor around A1=33)
    bool acc;
    bool slide;
};

void fillBank(PatternBank303 &bank, const std::array<StepSpec, 16> &specs) {
    for (int i = 0; i < 16; ++i) {
        bank.steps[i].active = specs[i].on;
        bank.steps[i].note = specs[i].note;
        bank.steps[i].accent = specs[i].acc;
        bank.steps[i].slide = specs[i].slide;
        bank.steps[i].gate = 0.58f;
    }
}

} // namespace

bool Project303Snapshot::operator==(const Project303Snapshot &other) const {
    return std::abs(bpm - other.bpm) < 1e-4 &&
           std::abs(swing - other.swing) < 1e-4 &&
           rootNote == other.rootNote &&
           scale == other.scale &&
           scaleLock == other.scaleLock &&
           activeBank == other.activeBank &&
           chainAB == other.chainAB &&
           presetName == other.presetName &&
           synth.waveform == other.synth.waveform &&
           std::abs(synth.tuning - other.synth.tuning) < 1e-4f &&
           std::abs(synth.cutoff - other.synth.cutoff) < 1e-4f &&
           std::abs(synth.resonance - other.synth.resonance) < 1e-4f &&
           std::abs(synth.envMod - other.synth.envMod) < 1e-4f &&
           std::abs(synth.decay - other.synth.decay) < 1e-4f &&
           std::abs(synth.accent - other.synth.accent) < 1e-4f &&
           std::abs(synth.subOsc - other.synth.subOsc) < 1e-4f &&
           std::abs(synth.drive - other.synth.drive) < 1e-4f &&
           std::abs(synth.volume - other.synth.volume) < 1e-4f &&
           banks == other.banks;
}

Backend::Backend(FilePicker *picker, bool enableAudio, QObject *parent)
    : QObject(parent),
      m_picker(picker ? picker : new PortalFilePicker(this)),
      m_enableAudio(enableAudio) {
    const QString musicDir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    m_lastFolder = !musicDir.isEmpty() && QFileInfo::exists(musicDir) ? musicDir : QDir::homePath();

    // Load a ready-to-jam acid line on launch so tiling `303` beside a playing `808` drops in immediately!
    loadPreset(QStringLiteral("Acid Warehouse"));

    if (m_enableAudio)
        initAudio();

    if (m_enableAudio) {
        RackInstrumentIdentity id;
        id.appId = QStringLiteral("303");
        id.displayName = QStringLiteral("303");
        id.kind = QStringLiteral("bass");
        id.accentColor = QStringLiteral("#00E5FF");
        id.initialVolume = m_state.synth.volume;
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
            [this](const QString &preset) { loadPreset(preset); },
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

    m_fallbackClock.setInterval(20);
    connect(&m_fallbackClock, &QTimer::timeout, this, [this] {
        if (m_pulseOutput && m_pulseOutput->isStreaming())
            return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastAudioPullMs.load(std::memory_order_relaxed) > 80) {
            char scratch[882 * 4];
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
    // Stop dedicated native PulseAudio thread cleanly before destroying synth state.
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
        QStringLiteral("303"), QStringLiteral("303 Acid Bassline"), Synth303::SampleRate,
        [this](char *data, qint64 maxBytes) { return generateAudioBytes(data, maxBytes); });
    m_mediaDevices = new QMediaDevices(this);
    m_availabilityCmd = QStandardPaths::findExecutable("omarchy-audio-sink-availability");

    connect(&m_availabilityProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        QHash<QString, bool> availMap;
        if (code == 0 && status == QProcess::NormalExit) {
            const QString output = QString::fromUtf8(m_availabilityProcess.readAllStandardOutput());
            for (const QString &line : output.split('\n', Qt::SkipEmptyParts)) {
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

    updateAudioDevicesFromAvailability({});
    refreshAudioOutputs();
}

void Backend::refreshAudioOutputs() {
    if (!m_enableAudio) return;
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
        for (const QAudioDevice &d : devices)
            if (d.id() == preferredId) return d;
    }
    for (const QAudioDevice &d : devices) {
        const QString id = QString::fromUtf8(d.id());
        if (id.contains("usb-", Qt::CaseInsensitive) || id.contains("usb_", Qt::CaseInsensitive))
            return d;
    }
    for (const QAudioDevice &d : devices) {
        if (QString::fromUtf8(d.id()).contains("Headphones", Qt::CaseInsensitive))
            return d;
    }
    const QByteArray sysDefaultId = QMediaDevices::defaultAudioOutput().id();
    for (const QAudioDevice &d : devices)
        if (d.id() == sysDefaultId) return d;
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
        if (id.contains("RawSpeakers", Qt::CaseInsensitive)) continue;
        if (!availMap.isEmpty() && availMap.contains(id) && !availMap.value(id)) continue;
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
        if (!availMap.isEmpty() || m_availabilityCmd.isEmpty())
            m_hasInitialAvailability = true;
        targetDevice = pickPreferredOutput(filtered);
    } else {
        for (const QAudioDevice &dev : filtered) {
            if (!m_availableOutputIds.contains(QString::fromUtf8(dev.id()))) {
                targetDevice = dev;
                setStatus(tr("Audio output: %1").arg(dev.description()));
                break;
            }
        }
        if (targetDevice.isNull() && !filteredIds.contains(QString::fromUtf8(m_currentAudioDeviceId))) {
            targetDevice = pickPreferredOutput(filtered);
            if (!targetDevice.isNull())
                setStatus(tr("Audio output: %1").arg(targetDevice.description()));
        }
        if (targetDevice.isNull() && sysDefaultId != m_lastSystemDefaultId &&
            filteredIds.contains(QString::fromUtf8(sysDefaultId))) {
            targetDevice = pickPreferredOutput(filtered, sysDefaultId);
        }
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
    if (device.isNull() || !m_pulseOutput) return false;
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
    if (m_availableOutputs.isEmpty()) return;
    int cur = -1;
    for (int i = 0; i < m_availableOutputs.size(); ++i)
        if (m_availableOutputs[i].id() == m_currentAudioDeviceId) { cur = i; break; }
    const int next = (cur + 1) % m_availableOutputs.size();
    if (openAudioSinkForDevice(m_availableOutputs[next]))
        setStatus(tr("Audio output: %1").arg(m_availableOutputs[next].description()));
}

int Backend::activeStepsCount() const {
    int n = 0;
    const auto &bank = m_state.banks[m_state.activeBank];
    for (int s = 0; s < 16; ++s)
        if (bank.steps[s].active) ++n;
    return n;
}

QVariantList Backend::scopeSamples() const {
    std::array<float, Synth303::ScopeSize> snap;
    {
        QMutexLocker locker(&m_audioMutex);
        snap = m_scopeCopy;
    }
    QVariantList out;
    out.reserve(Synth303::ScopeSize);
    for (float v : snap)
        out.append(static_cast<double>(v));
    return out;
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

void Backend::beginGesture() { m_inGesture = true; m_gesturePushedUndo = false; }
void Backend::endGesture() { m_inGesture = false; m_gesturePushedUndo = false; }

void Backend::undo() {
    if (m_undoStack.isEmpty()) return;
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
    if (m_redoStack.isEmpty()) return;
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

void Backend::applyStateToSynth() {
    QMutexLocker locker(&m_audioMutex);
    m_synth.setParams(m_state.synth);
}

void Backend::primaryAction() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient) {
        m_rackClient->requestTogglePlay();
        return;
    }
    if (m_playing) stop();
    else start();
}

void Backend::start() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestPlay();
        return;
    }
    if (m_playing) return;
    {
        QMutexLocker locker(&m_audioMutex);
        m_playing = true;
        m_currentStep = 0;
        m_playingBank = m_state.activeBank;
        m_stepPhaseSamples = 0.0;
        m_prevStepHadSlide = false;
        const int stepFrames = static_cast<int>((15.0 / std::clamp(m_state.bpm, 40.0, 240.0)) * Synth303::SampleRate);
        triggerStepLocked(m_playingBank, 0, stepFrames);
    }
    emit playingChanged();
    emit currentStepChanged();
}

void Backend::stop() {
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestStop();
        return;
    }
    if (!m_playing) return;
    {
        QMutexLocker locker(&m_audioMutex);
        m_playing = false;
        m_currentStep = -1;
        m_syncClockLocked = false;
        m_lastTriggeredAbsStep = -1;
        m_prevStepHadSlide = false;
        m_synth.releaseGate();
    }
    emit playingChanged();
    emit currentStepChanged();
}

void Backend::triggerStepLocked(int bankIndex, int step, int stepFrames) {
    const auto &st = m_state.banks[std::clamp(bankIndex, 0, 1)].steps[std::clamp(step, 0, 15)];
    if (st.active) {
        const float g = std::clamp(st.gate, 0.10f, 1.00f);
        const int gateLen = st.slide ? static_cast<int>(stepFrames * 1.18)
                                     : std::max(180, static_cast<int>(stepFrames * g));
        m_synth.triggerNote(st.note, st.accent, m_prevStepHadSlide, gateLen);
        m_lastPlayedNote = st.note;
        m_prevStepHadSlide = st.slide;
    } else {
        m_synth.releaseGate();
        m_prevStepHadSlide = false;
    }
}

qint64 Backend::generateAudioBytes(char *data, qint64 maxBytes) {
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    m_lastAudioPullMs.store(nowMs, std::memory_order_relaxed);
    const int bytesPerFrame = 4;
    const int totalFrames = static_cast<int>(maxBytes / bytesPerFrame);
    if (totalFrames <= 0) return 0;

    QVector<float> floatBuf(totalFrames * 2);
    int stepChangedTo = -2;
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
                                                 (15.0 * Synth303::SampleRate);
                const int approxStepFrames = static_cast<int>(1.0 / baseStepPerSample);

                if (!m_syncClockLocked || std::abs(targetPos - m_syncedContinuousStep) > 0.35) {
                    m_syncedContinuousStep = targetPos;
                    const qint64 curAbs = RackProtocol::activeStepAtPos(targetPos, m_state.swing);
                    m_prevStepHadSlide = false;
                    if (!m_syncClockLocked && curAbs == 0 && targetPos < 0.12) {
                        m_lastTriggeredAbsStep = 0;
                        m_currentStep = 0;
                        m_playingBank = m_state.chainAB ? 0 : m_state.activeBank;
                        stepChangedTo = 0;
                        triggerStepLocked(m_playingBank, 0, approxStepFrames);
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
                        m_playingBank = m_state.chainAB ? static_cast<int>((nextAbs / 16) % 2)
                                                        : m_state.activeBank;
                        stepChangedTo = m_currentStep;
                        triggerStepLocked(m_playingBank, m_currentStep, approxStepFrames);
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
                        m_playingBank = m_state.chainAB ? static_cast<int>((nextAbs / 16) % 2)
                                                        : m_state.activeBank;
                        stepChangedTo = m_currentStep;
                        triggerStepLocked(m_playingBank, m_currentStep, approxStepFrames);
                    }
                }
                break;
            }

            // Standalone internal sample clock.
            const double baseStepSamples = (15.0 / std::clamp(m_state.bpm, 40.0, 240.0)) * Synth303::SampleRate;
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
                if (m_currentStep == 0 && m_state.chainAB)
                    m_playingBank = 1 - m_playingBank;
                stepChangedTo = m_currentStep;
                triggerStepLocked(m_playingBank, m_currentStep, static_cast<int>(currentStepDuration));
            }
        }
        m_scopeCopy = m_synth.scopeSnapshot();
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

    const bool meterDue = (nowMs - m_lastUiMeterPostMs) >= 33;
    if (stepChangedTo >= -1 || (meterDue && (peak > 0.005f || m_peakLevel > 0.005 || linkedSnapshot))) {
        if (meterDue)
            m_lastUiMeterPostMs = nowMs;
        QMetaObject::invokeMethod(this, [this, stepChangedTo, peak] {
            if (stepChangedTo >= -1)
                emit currentStepChanged();
            const double smoothed = std::max(static_cast<double>(peak), m_peakLevel * 0.80);
            const double clampedPeak = smoothed < 0.004 ? 0.0 : smoothed;
            if (std::abs(clampedPeak - m_peakLevel) > 0.01 || (clampedPeak == 0.0 && m_peakLevel > 0.0) || m_playing) {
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

void Backend::setRackSyncEnabled(bool enabled) {
    if (m_rackSyncEnabled == enabled) return;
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

void Backend::toggleRackSync() { setRackSyncEnabled(!m_rackSyncEnabled); }

void Backend::transposeForKeyChangeLocked(int oldRoot, int newRoot, const QString &newScale) {
    int delta = ((newRoot - oldRoot) % 12 + 12) % 12;
    if (delta > 6) delta -= 12;
    if (delta == 0 && newScale == m_state.scale)
        return;

    for (int b = 0; b < 2; ++b) {
        for (int s = 0; s < 16; ++s) {
            int n = m_state.banks[b].steps[s].note + delta;
            while (n < 24) n += 12;
            while (n > 60) n -= 12;
            if (m_state.scaleLock)
                n = std::clamp(RackProtocol::quantizeToScale(n, newRoot, newScale), 24, 60);
            m_state.banks[b].steps[s].note = n;
        }
    }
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

        if (m_state.scaleLock && (clock.rootNote != m_state.rootNote || clock.scale != m_state.scale)) {
            transposeForKeyChangeLocked(m_state.rootNote, clock.rootNote, clock.scale);
            m_state.rootNote = clock.rootNote;
            m_state.scale = clock.scale;
            stateChangedFlag = true;
        }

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
            m_prevStepHadSlide = false;
            m_synth.releaseGate();
        } else if (!wasPlaying) {
            m_syncClockLocked = false;
            m_lastTriggeredAbsStep = -1;
            m_prevStepHadSlide = false;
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
        const float clampedVol = static_cast<float>(std::clamp(channelVolume, 0.0, 1.0));
        if (std::abs(m_state.synth.volume - clampedVol) > 1e-4f) {
            m_state.synth.volume = clampedVol;
            m_synth.setParams(m_state.synth);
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

void Backend::setBpm(double bpm) {
    const double clamped = std::clamp(std::round(bpm * 2.0) / 2.0, 40.0, 240.0);
    if (std::abs(clamped - m_state.bpm) < 1e-4) return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBpm(clamped);
        return;
    }
    pushUndo();
    { QMutexLocker locker(&m_audioMutex); m_state.bpm = clamped; }
    ++m_revision;
    emit stateChanged();
}

void Backend::adjustBpm(double delta) { setBpm(m_state.bpm + delta); }

void Backend::setSwing(double swing) {
    const double clamped = std::clamp(swing, 0.0, 0.75);
    if (std::abs(clamped - m_state.swing) < 1e-4) return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetSwing(clamped);
        return;
    }
    pushUndo();
    { QMutexLocker locker(&m_audioMutex); m_state.swing = clamped; }
    ++m_revision;
    emit stateChanged();
}

void Backend::setRootNote(int rootNote) {
    const int norm = ((rootNote % 12) + 12) % 12;
    if (norm == m_state.rootNote) return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        if (m_state.scaleLock)
            transposeForKeyChangeLocked(m_state.rootNote, norm, m_state.scale);
        m_state.rootNote = norm;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::cycleRootNote(int delta) { setRootNote(m_state.rootNote + delta); }

void Backend::setScale(const QString &scale) {
    const QStringList allowed = RackProtocol::scaleNames();
    const QString chosen = allowed.contains(scale) ? scale : QStringLiteral("minor");
    if (chosen == m_state.scale) return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        if (m_state.scaleLock)
            transposeForKeyChangeLocked(m_state.rootNote, m_state.rootNote, chosen);
        m_state.scale = chosen;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::cycleScale(int delta) {
    const QStringList scales = RackProtocol::scaleNames();
    const int idx = static_cast<int>(std::max<qsizetype>(0, scales.indexOf(m_state.scale)));
    setScale(scales[(idx + delta + scales.size()) % scales.size()]);
}

void Backend::setScaleLock(bool locked) {
    if (m_state.scaleLock == locked) return;
    pushUndo();
    m_state.scaleLock = locked;
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleScaleLock() { setScaleLock(!m_state.scaleLock); }

void Backend::setWaveform(int wf) {
    const int v = (wf != 0) ? 1 : 0;
    if (m_state.synth.waveform == v) return;
    pushUndo();
    m_state.synth.waveform = v;
    applyStateToSynth();
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleWaveform() { setWaveform(1 - m_state.synth.waveform); }

#define DEFINE_KNOB_SETTER(Name, Field) \
void Backend::set##Name(double v) { \
    const float c = std::clamp(static_cast<float>(v), 0.0f, 1.0f); \
    if (std::abs(m_state.synth.Field - c) < 1e-4f) return; \
    pushUndo(); \
    m_state.synth.Field = c; \
    applyStateToSynth(); \
    ++m_revision; \
    emit stateChanged(); \
}

DEFINE_KNOB_SETTER(Tuning, tuning)
DEFINE_KNOB_SETTER(Cutoff, cutoff)
DEFINE_KNOB_SETTER(Resonance, resonance)
DEFINE_KNOB_SETTER(EnvMod, envMod)
DEFINE_KNOB_SETTER(Decay, decay)
DEFINE_KNOB_SETTER(Accent, accent)
DEFINE_KNOB_SETTER(SubOsc, subOsc)
DEFINE_KNOB_SETTER(Drive, drive)

#undef DEFINE_KNOB_SETTER

void Backend::setVolume(double v) {
    const float c = std::clamp(static_cast<float>(v), 0.0f, 1.0f);
    if (std::abs(m_state.synth.volume - c) < 1e-4f) return;
    m_state.synth.volume = c;
    applyStateToSynth();
    if (m_rackLinked && m_rackClient && !m_applyingRackUpdate)
        m_rackClient->requestSetChannelVolume(c);
    ++m_revision;
    emit stateChanged();
}

bool Backend::stepActive(int step) const {
    if (step < 0 || step >= 16) return false;
    return m_state.banks[m_state.activeBank].steps[step].active;
}

int Backend::stepNote(int step) const {
    if (step < 0 || step >= 16) return 33;
    return m_state.banks[m_state.activeBank].steps[step].note;
}

QString Backend::midiNoteName(int midiNote) const {
    const int n = std::clamp(midiNote, 0, 127);
    const int oct = (n / 12) - 1;
    return RackProtocol::noteName(n % 12) + QString::number(oct);
}

QString Backend::stepNoteName(int step) const { return midiNoteName(stepNote(step)); }

bool Backend::stepAccent(int step) const {
    if (step < 0 || step >= 16) return false;
    return m_state.banks[m_state.activeBank].steps[step].accent;
}

bool Backend::stepSlide(int step) const {
    if (step < 0 || step >= 16) return false;
    return m_state.banks[m_state.activeBank].steps[step].slide;
}

double Backend::stepGate(int step) const {
    if (step < 0 || step >= 16) return 0.58;
    return m_state.banks[m_state.activeBank].steps[step].gate;
}

bool Backend::isMidiInScale(int midiNote) const {
    return RackProtocol::isInScale(midiNote, m_state.rootNote, m_state.scale);
}

void Backend::setStepActive(int step, bool active) {
    if (step < 0 || step >= 16) return;
    if (m_state.banks[m_state.activeBank].steps[step].active == active) return;
    pushUndo();
    { QMutexLocker locker(&m_audioMutex); m_state.banks[m_state.activeBank].steps[step].active = active; }
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleStepActive(int step) {
    if (step < 0 || step >= 16) return;
    setStepActive(step, !stepActive(step));
}

void Backend::setStepGate(int step, double gate) {
    if (step < 0 || step >= 16) return;
    const float clamped = std::clamp(static_cast<float>(gate), 0.10f, 1.00f);
    if (std::abs(m_state.banks[m_state.activeBank].steps[step].gate - clamped) < 1e-3f) return;
    pushUndo();
    { QMutexLocker locker(&m_audioMutex); m_state.banks[m_state.activeBank].steps[step].gate = clamped; }
    ++m_revision;
    emit stateChanged();
}

void Backend::adjustStepGate(int step, double delta) {
    if (step < 0 || step >= 16) return;
    setStepGate(step, stepGate(step) + delta);
}

void Backend::setStepNote(int step, int midiNote) {
    if (step < 0 || step >= 16) return;
    int target = std::clamp(midiNote, 24, 60);
    if (m_state.scaleLock)
        target = std::clamp(RackProtocol::quantizeToScale(target, m_state.rootNote, m_state.scale), 24, 60);
    const auto &curStep = m_state.banks[m_state.activeBank].steps[step];
    if (curStep.note == target && curStep.active) return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[m_state.activeBank].steps[step].note = target;
        m_state.banks[m_state.activeBank].steps[step].active = true;
    }
    if (!m_playing)
        auditionNote(target);
    ++m_revision;
    emit stateChanged();
}

void Backend::shiftStepNote(int step, int delta) {
    if (step < 0 || step >= 16 || delta == 0) return;
    int cur = stepNote(step);
    const int dir = delta > 0 ? 1 : -1;
    int steps = std::abs(delta);
    while (steps-- > 0) {
        int next = cur + dir;
        if (m_state.scaleLock) {
            while (next >= 24 && next <= 60 && !isMidiInScale(next))
                next += dir;
        }
        if (next < 24 || next > 60) break;
        cur = next;
    }
    setStepNote(step, cur);
}

void Backend::shiftCursorNote(int delta) { shiftStepNote(m_cursorStep, delta); }

void Backend::cycleStepOctave(int step) {
    if (step < 0 || step >= 16) return;
    const int cur = stepNote(step);
    int next = cur + 12;
    if (next > 60)
        next = ((cur - 24) % 12) + 24;
    setStepNote(step, next);
}

void Backend::toggleStepAccent(int step) {
    if (step < 0 || step >= 16) return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        auto &st = m_state.banks[m_state.activeBank].steps[step];
        st.accent = !st.accent;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::toggleStepSlide(int step) {
    if (step < 0 || step >= 16) return;
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        auto &st = m_state.banks[m_state.activeBank].steps[step];
        st.slide = !st.slide;
    }
    ++m_revision;
    emit stateChanged();
}

void Backend::setCursorStep(int step) {
    const int c = std::clamp(step, 0, 15);
    if (c == m_cursorStep) return;
    m_cursorStep = c;
    emit cursorStepChanged();
}

void Backend::moveCursorStep(int delta) { setCursorStep((m_cursorStep + delta + 16) % 16); }

void Backend::auditionNote(int midiNote) {
    const int n = std::clamp(midiNote, 24, 72);
    {
        QMutexLocker locker(&m_audioMutex);
        m_synth.triggerNote(n, false, false, Synth303::SampleRate / 5);
        m_lastPlayedNote = n;
    }
    emit currentStepChanged();
}

void Backend::enterNoteAtCursor(int midiNote) {
    setStepNote(m_cursorStep, midiNote);
    if (m_playing)
        auditionNote(midiNote);
    moveCursorStep(1);
}

void Backend::setPatternBank(int bank) {
    const int c = std::clamp(bank, 0, 1);
    if (m_state.activeBank == c && !m_state.chainAB) return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBank(c, false);
        return;
    }
    {
        QMutexLocker locker(&m_audioMutex);
        m_state.activeBank = c;
        m_state.chainAB = false;
        m_playingBank = c;
    }
    ++m_revision;
    emit stateChanged();
    emit currentStepChanged();
}

void Backend::setChainAB(bool chain) {
    if (m_state.chainAB == chain) return;
    if (m_rackLinked && m_rackSyncEnabled && m_rackClient && !m_applyingRackUpdate) {
        m_rackClient->requestSetBank(m_state.activeBank, chain);
        return;
    }
    { QMutexLocker locker(&m_audioMutex); m_state.chainAB = chain; }
    ++m_revision;
    emit stateChanged();
}

void Backend::cyclePatternMode() {
    if (!m_state.chainAB && m_state.activeBank == 0) setPatternBank(1);
    else if (!m_state.chainAB && m_state.activeBank == 1) setChainAB(true);
    else setPatternBank(0);
}

void Backend::copyBankAToB() {
    pushUndo();
    { QMutexLocker locker(&m_audioMutex); m_state.banks[1] = m_state.banks[0]; }
    setStatus(tr("Copied Pattern A to Pattern B"));
    ++m_revision;
    emit stateChanged();
}

void Backend::clearPattern() {
    pushUndo();
    {
        QMutexLocker locker(&m_audioMutex);
        auto &b = m_state.banks[m_state.activeBank];
        const int baseRoot = 24 + m_state.rootNote;
        for (int s = 0; s < 16; ++s) {
            b.steps[s] = {false, baseRoot, false, false};
        }
    }
    setStatus(tr("Cleared current pattern"));
    ++m_revision;
    emit stateChanged();
}

void Backend::generateAcidPattern() {
    pushUndo();
    auto nextRand = [&]() -> uint32_t {
        m_genSeed ^= m_genSeed << 13;
        m_genSeed ^= m_genSeed >> 17;
        m_genSeed ^= m_genSeed << 5;
        return m_genSeed;
    };

    const QVector<int> iv = RackProtocol::scaleIntervals(m_state.scale);
    const int baseRoot = 24 + m_state.rootNote; // Low octave root (e.g. A1 = 33)

    PatternBank303 generated;
    for (int s = 0; s < 16; ++s) {
        const bool downbeat = (s == 0 || s == 8);
        const bool offbeat = (s % 4 == 2 || s % 4 == 3);
        const uint32_t r = nextRand();
        const bool active = downbeat ? true : ((r % 100) < (offbeat ? 72u : 55u));
        int degree = 0;
        if (!downbeat) {
            const uint32_t pick = nextRand() % 10;
            if (pick < 4) degree = 0;
            else if (pick < 6 && iv.size() > 4) degree = 4; // 5th
            else if (pick < 8 && iv.size() > 2) degree = 2; // 3rd
            else degree = static_cast<int>(nextRand() % static_cast<uint32_t>(iv.size()));
        }
        const int octaveBump = (!downbeat && (nextRand() % 100) < 34u) ? 12 : 0;
        const int note = std::clamp(baseRoot + iv[degree] + octaveBump, 24, 60);
        const bool accent = active && ((s == 0 && (nextRand() % 2 == 0)) || (nextRand() % 100) < 26u);
        const bool slide = active && !downbeat && (nextRand() % 100) < 24u;
        const float gate = 0.36f + static_cast<float>(nextRand() % 45u) * 0.01f; // 0.36 .. 0.80
        generated.steps[s] = {active, note, accent, slide, gate};
    }

    {
        QMutexLocker locker(&m_audioMutex);
        m_state.banks[m_state.activeBank] = generated;
        m_state.presetName = tr("Generated %1").arg(keySignature());
    }
    setStatus(tr("Generated acid line in %1").arg(keySignature()));
    ++m_revision;
    if (m_rackClient && m_rackLinked)
        m_rackClient->reportTelemetry(m_peakLevel, m_state.presetName, m_state.activeBank, m_state.chainAB, true);
    emit stateChanged();
}

void Backend::newProject() {
    Project303Snapshot fresh;
    fresh.presetName = tr("Init Bassline");
    fresh.bpm = m_rackLinked ? m_rackClock.bpm : 128.0;
    fresh.swing = m_rackLinked ? m_rackClock.swing : 0.0;
    fresh.rootNote = m_rackLinked ? m_rackClock.rootNote : 9;
    fresh.scale = m_rackLinked ? m_rackClock.scale : QStringLiteral("minor");
    const int baseRoot = 24 + fresh.rootNote;
    for (int b = 0; b < 2; ++b)
        for (int s = 0; s < 16; ++s)
            fresh.banks[b].steps[s] = {false, baseRoot, false, false};

    {
        QMutexLocker locker(&m_audioMutex);
        m_state = fresh;
        m_playingBank = 0;
    }
    applyStateToSynth();
    m_filePath.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    setDirty(false);
    ++m_revision;
    emit fileChanged();
    emit undoStackChanged();
    emit stateChanged();
}

QStringList Backend::presetNames() const {
    return {
        QStringLiteral("Acid Warehouse"),
        QStringLiteral("Phuture Squelch"),
        QStringLiteral("Sub Pulse"),
        QStringLiteral("Electro Funk"),
        QStringLiteral("Hypnotic Roll"),
        QStringLiteral("Deep Dub")
    };
}

bool Backend::loadPreset(const QString &name) {
    if (!presetNames().contains(name))
        return false;

    Project303Snapshot next = m_state;
    next.presetName = name;
    next.activeBank = 0;
    next.chainAB = false;
    const int targetRoot = m_rackLinked ? m_rackClock.rootNote : m_state.rootNote;
    const QString targetScale = m_rackLinked ? m_rackClock.scale : m_state.scale;

    // Presets are authored in A minor (A1 = 33, C2 = 36, D2 = 38, E2 = 40, G2 = 43, A2 = 45).
    next.rootNote = 9;
    next.scale = QStringLiteral("minor");
    auto &A = next.banks[0];
    auto &B = next.banks[1];

    if (name == "Acid Warehouse") {
        if (!m_rackLinked) { next.bpm = 128.0; next.swing = 0.08; }
        next.synth = {0, 0.5f, 0.36f, 0.72f, 0.68f, 0.44f, 0.78f, 0.25f, 0.36f, 0.82f};
        fillBank(A, {{
            {true, 33, true,  false}, {false, 33, false, false}, {true, 33, false, true},  {true, 45, true,  false},
            {true, 33, false, false}, {false, 33, false, false}, {true, 40, false, true},  {true, 36, false, false},
            {true, 33, true,  false}, {true, 33, false, false},  {false, 33, false, false},{true, 43, true,  true},
            {true, 45, false, false}, {true, 33, false, false},  {true, 38, true,  true},  {true, 40, false, false}
        }});
        fillBank(B, {{
            {true, 33, true,  false}, {true, 45, false, true},   {true, 43, false, false}, {true, 33, true,  false},
            {false, 33, false, false},{true, 40, false, true},   {true, 45, true,  false}, {true, 36, false, false},
            {true, 33, true,  false}, {false, 33, false, false}, {true, 38, false, true},  {true, 45, true,  false},
            {true, 43, false, true},  {true, 40, false, false},  {true, 48, true,  false}, {true, 45, false, true}
        }});
    } else if (name == "Phuture Squelch") {
        if (!m_rackLinked) { next.bpm = 124.0; next.swing = 0.05; }
        next.synth = {0, 0.5f, 0.24f, 0.88f, 0.86f, 0.38f, 0.90f, 0.15f, 0.48f, 0.82f};
        fillBank(A, {{
            {true, 33, true,  true},  {true, 45, false, false},  {false, 33, false, false},{true, 33, false, true},
            {true, 48, true,  false}, {true, 36, false, false},  {true, 33, false, false}, {false, 33, false, false},
            {true, 40, true,  true},  {true, 43, false, false},  {true, 33, false, true},  {true, 45, true,  false},
            {false, 33, false, false},{true, 38, true,  true},   {true, 40, false, false}, {true, 33, false, false}
        }});
        B = A;
        B.steps[14] = {true, 52, true, true};
        B.steps[15] = {true, 45, true, false};
    } else if (name == "Sub Pulse") {
        if (!m_rackLinked) { next.bpm = 130.0; next.swing = 0.0; }
        next.synth = {1, 0.5f, 0.28f, 0.42f, 0.48f, 0.52f, 0.65f, 0.68f, 0.22f, 0.85f};
        fillBank(A, {{
            {true, 33, true,  false}, {false, 33, false, false}, {true, 33, false, false}, {false, 33, false, false},
            {false, 33, false, false},{true, 33, false, false},  {true, 36, true,  true},  {true, 38, false, false},
            {true, 33, true,  false}, {false, 33, false, false}, {true, 33, false, false}, {true, 40, false, false},
            {false, 33, false, false},{true, 36, false, true},   {true, 33, true,  false}, {false, 33, false, false}
        }});
        B = A;
        B.steps[11] = {true, 43, true, true};
        B.steps[12] = {true, 40, false, false};
    } else if (name == "Electro Funk") {
        if (!m_rackLinked) { next.bpm = 124.0; next.swing = 0.14; }
        next.synth = {1, 0.5f, 0.44f, 0.58f, 0.72f, 0.34f, 0.80f, 0.30f, 0.28f, 0.82f};
        fillBank(A, {{
            {true, 33, true,  false}, {false, 33, false, false}, {true, 45, false, false}, {true, 33, false, false},
            {false, 33, false, false},{false, 33, false, false}, {true, 36, true,  true},  {true, 38, false, false},
            {false, 33, false, false},{true, 40, true,  false},  {true, 33, false, false}, {false, 33, false, false},
            {true, 43, true,  false}, {false, 33, false, false}, {true, 40, false, true},  {true, 38, false, false}
        }});
        B = A;
        B.steps[12] = {true, 45, true, true};
        B.steps[13] = {true, 43, false, false};
    } else if (name == "Hypnotic Roll") {
        if (!m_rackLinked) { next.bpm = 136.0; next.swing = 0.0; }
        next.synth = {0, 0.5f, 0.30f, 0.66f, 0.60f, 0.30f, 0.72f, 0.35f, 0.42f, 0.82f};
        fillBank(A, {{
            {true, 33, true,  false}, {true, 33, false, false},  {true, 45, false, false}, {true, 33, false, false},
            {true, 33, true,  false}, {true, 36, false, false},  {true, 33, false, false}, {true, 40, false, true},
            {true, 33, true,  false}, {true, 33, false, false},  {true, 43, false, false}, {true, 33, false, false},
            {true, 38, true,  false}, {true, 33, false, false},  {true, 40, true,  false}, {true, 36, false, false}
        }});
        B = A;
        B.steps[14] = {true, 45, true, true};
    } else if (name == "Deep Dub") {
        if (!m_rackLinked) { next.bpm = 118.0; next.swing = 0.22; }
        next.synth = {1, 0.5f, 0.22f, 0.52f, 0.54f, 0.68f, 0.62f, 0.60f, 0.18f, 0.84f};
        fillBank(A, {{
            {true, 33, true,  false}, {false, 33, false, false}, {false, 33, false, false},{true, 33, false, true},
            {true, 36, false, false}, {false, 33, false, false}, {false, 33, false, false},{false, 33, false, false},
            {false, 33, false, false},{true, 40, true,  false},  {false, 33, false, false},{true, 38, false, true},
            {true, 33, false, false}, {false, 33, false, false}, {true, 43, false, false}, {false, 33, false, false}
        }});
        B = A;
        B.steps[14] = {true, 45, true, true};
    }

    {
        QMutexLocker locker(&m_audioMutex);
        m_state = next;
        if (m_state.scaleLock && (targetRoot != m_state.rootNote || targetScale != m_state.scale)) {
            transposeForKeyChangeLocked(m_state.rootNote, targetRoot, targetScale);
            m_state.rootNote = targetRoot;
            m_state.scale = targetScale;
        }
        m_playingBank = m_state.activeBank;
    }
    applyStateToSynth();
    setDirty(false);
    ++m_revision;
    if (m_rackClient && m_rackLinked)
        m_rackClient->reportTelemetry(m_peakLevel, m_state.presetName, m_state.activeBank, m_state.chainAB, true);
    emit stateChanged();
    emit currentStepChanged();
    return true;
}

void Backend::nextPreset() {
    const QStringList names = presetNames();
    const int idx = static_cast<int>(names.indexOf(m_state.presetName));
    loadPreset(names[(idx + 1) % names.size()]);
}

void Backend::openProjectDialog() {
    m_picker->openFile(tr("Open 303 Pattern"), m_lastFolder, tr("303 Pattern (*.303)"), "*.303",
                       [this](const QString &path) {
                           if (path.isEmpty()) return;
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
                                  ? QStringLiteral("acid.303")
                                  : m_state.presetName.toLower().replace(' ', '-') + QStringLiteral(".303");
    m_picker->saveFile(tr("Save 303 Pattern"), m_lastFolder, suggested, tr("303 Pattern (*.303)"), "*.303",
                       [this](const QString &path) {
                           if (path.isEmpty()) return;
                           QString target = path;
                           if (!target.endsWith(".303", Qt::CaseInsensitive)) target += ".303";
                           QString err;
                           if (!saveFile(target, &err))
                               setStatus(tr("Could not save %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

void Backend::exportWavDialog() {
    const QString base = !m_filePath.isEmpty() ? QFileInfo(m_filePath).completeBaseName()
                       : !m_state.presetName.isEmpty() ? m_state.presetName.toLower().replace(' ', '-')
                                                       : QStringLiteral("303-acid");
    m_picker->saveFile(tr("Export WAV Loop"), m_lastFolder, base + QStringLiteral(".wav"), tr("WAV Audio (*.wav)"),
                       "*.wav", [this](const QString &path) {
                           if (path.isEmpty()) return;
                           QString target = path;
                           if (!target.endsWith(".wav", Qt::CaseInsensitive)) target += ".wav";
                           QString err;
                           if (!exportWav(target, 2, &err))
                               setStatus(tr("Could not export %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

QJsonObject Backend::toJson() const {
    QJsonObject root;
    root["format"] = "omarchy-303";
    root["version"] = 1;
    root["name"] = m_state.presetName;
    root["bpm"] = m_state.bpm;
    root["swing"] = m_state.swing;
    root["rootNote"] = m_state.rootNote;
    root["scale"] = m_state.scale;
    root["scaleLock"] = m_state.scaleLock;
    root["activeBank"] = m_state.activeBank;
    root["chainAB"] = m_state.chainAB;

    QJsonObject sy;
    sy["waveform"] = m_state.synth.waveform;
    sy["tuning"] = m_state.synth.tuning;
    sy["cutoff"] = m_state.synth.cutoff;
    sy["resonance"] = m_state.synth.resonance;
    sy["envMod"] = m_state.synth.envMod;
    sy["decay"] = m_state.synth.decay;
    sy["accent"] = m_state.synth.accent;
    sy["subOsc"] = m_state.synth.subOsc;
    sy["drive"] = m_state.synth.drive;
    sy["volume"] = m_state.synth.volume;
    root["synth"] = sy;

    QJsonArray banksArr;
    for (int b = 0; b < 2; ++b) {
        QJsonArray stepsArr;
        for (int s = 0; s < 16; ++s) {
            const auto &st = m_state.banks[b].steps[s];
            QJsonObject so;
            so["active"] = st.active;
            so["note"] = st.note;
            so["accent"] = st.accent;
            so["slide"] = st.slide;
            so["gate"] = st.gate;
            stepsArr.append(so);
        }
        banksArr.append(stepsArr);
    }
    root["banks"] = banksArr;
    return root;
}

bool Backend::fromJson(const QJsonObject &obj, QString *errorOut) {
    if (obj.value("format").toString() != "omarchy-303") {
        if (errorOut) *errorOut = tr("Not a valid 303 pattern file");
        return false;
    }
    const double bpmVal = obj.value("bpm").toDouble(-1.0);
    if (bpmVal < 40.0 || bpmVal > 240.0) {
        if (errorOut) *errorOut = tr("BPM must be between 40 and 240");
        return false;
    }

    Project303Snapshot next = m_state;
    next.presetName = obj.value("name").toString(tr("Custom Bassline"));
    next.bpm = bpmVal;
    next.swing = std::clamp(obj.value("swing").toDouble(0.0), 0.0, 0.75);
    next.rootNote = ((obj.value("rootNote").toInt(9) % 12) + 12) % 12;
    const QString sc = obj.value("scale").toString(QStringLiteral("minor"));
    next.scale = RackProtocol::scaleNames().contains(sc) ? sc : QStringLiteral("minor");
    next.scaleLock = obj.value("scaleLock").toBool(true);
    next.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
    next.chainAB = obj.value("chainAB").toBool(false);

    const QJsonObject sy = obj.value("synth").toObject();
    if (!sy.isEmpty()) {
        next.synth.waveform = sy.value("waveform").toInt(0) != 0 ? 1 : 0;
        next.synth.tuning = std::clamp(static_cast<float>(sy.value("tuning").toDouble(0.5)), 0.0f, 1.0f);
        next.synth.cutoff = std::clamp(static_cast<float>(sy.value("cutoff").toDouble(0.38)), 0.0f, 1.0f);
        next.synth.resonance = std::clamp(static_cast<float>(sy.value("resonance").toDouble(0.62)), 0.0f, 1.0f);
        next.synth.envMod = std::clamp(static_cast<float>(sy.value("envMod").toDouble(0.65)), 0.0f, 1.0f);
        next.synth.decay = std::clamp(static_cast<float>(sy.value("decay").toDouble(0.42)), 0.0f, 1.0f);
        next.synth.accent = std::clamp(static_cast<float>(sy.value("accent").toDouble(0.72)), 0.0f, 1.0f);
        next.synth.subOsc = std::clamp(static_cast<float>(sy.value("subOsc").toDouble(0.25)), 0.0f, 1.0f);
        next.synth.drive = std::clamp(static_cast<float>(sy.value("drive").toDouble(0.30)), 0.0f, 1.0f);
        next.synth.volume = std::clamp(static_cast<float>(sy.value("volume").toDouble(0.82)), 0.0f, 1.0f);
    }

    const QJsonArray banksArr = obj.value("banks").toArray();
    for (int b = 0; b < std::min<int>(2, banksArr.size()); ++b) {
        const QJsonArray stepsArr = banksArr[b].toArray();
        for (int s = 0; s < std::min<int>(16, stepsArr.size()); ++s) {
            const QJsonObject so = stepsArr[s].toObject();
            next.banks[b].steps[s].active = so.value("active").toBool(false);
            next.banks[b].steps[s].note = std::clamp(so.value("note").toInt(33), 24, 60);
            next.banks[b].steps[s].accent = so.value("accent").toBool(false);
            next.banks[b].steps[s].slide = so.value("slide").toBool(false);
            next.banks[b].steps[s].gate = std::clamp(static_cast<float>(so.value("gate").toDouble(0.58)), 0.10f, 1.00f);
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
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = parseError.errorString();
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
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorOut) *errorOut = file.errorString();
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
    Synth303 offline;
    offline.setParams(m_state.synth);

    const double baseStepSamples = (15.0 / std::clamp(m_state.bpm, 40.0, 240.0)) * Synth303::SampleRate;
    QVector<float> allSamples;
    bool prevSlide = false;

    for (int bar = 0; bar < numBars; ++bar) {
        const int bankIdx = m_state.chainAB ? (bar % 2) : m_state.activeBank;
        const auto &bank = m_state.banks[bankIdx];
        for (int step = 0; step < 16; ++step) {
            const double swingOffset = (step % 2 == 0) ? (1.0 + 0.65 * m_state.swing)
                                                       : (1.0 - 0.65 * m_state.swing);
            const int stepFrames = std::max(256, static_cast<int>(std::lround(baseStepSamples * swingOffset)));
            const auto &st = bank.steps[step];
            if (st.active) {
                const float g = std::clamp(st.gate, 0.10f, 1.00f);
                const int gateLen = st.slide ? static_cast<int>(stepFrames * 1.18)
                                             : std::max(180, static_cast<int>(stepFrames * g));
                offline.triggerNote(st.note, st.accent, prevSlide, gateLen);
                prevSlide = st.slide;
            } else {
                offline.releaseGate();
                prevSlide = false;
            }
            const int prevSize = allSamples.size();
            allSamples.resize(prevSize + stepFrames * 2);
            offline.renderFrames(allSamples.data() + prevSize, stepFrames);
        }
    }
    return allSamples;
}

bool Backend::renderSyncedWav(const QString &path, int bars, double bpm, double swing,
                              int activeBank, bool chainAB, double gain, QString *errorOut) const {
    const int numBars = std::clamp(bars, 1, 16);
    Synth303 offline;
    Synth303Params p = m_state.synth;
    p.volume = static_cast<float>(std::clamp(gain, 0.0, 1.0));
    offline.setParams(p);

    const double clampedBpm = std::clamp(bpm, 40.0, 240.0);
    const double clampedSwing = std::clamp(swing, 0.0, 0.75);
    const double baseStepSamples = (15.0 / clampedBpm) * Synth303::SampleRate;
    QVector<float> allSamples;
    bool prevSlide = false;

    for (int bar = 0; bar < numBars; ++bar) {
        const int bankIdx = chainAB ? (bar % 2) : std::clamp(activeBank, 0, 1);
        const auto &bank = m_state.banks[bankIdx];
        for (int step = 0; step < 16; ++step) {
            const double swingOffset = (step % 2 == 0) ? (1.0 + 0.65 * clampedSwing)
                                                       : (1.0 - 0.65 * clampedSwing);
            const int stepFrames = std::max(256, static_cast<int>(std::lround(baseStepSamples * swingOffset)));
            const auto &st = bank.steps[step];
            if (st.active) {
                const float g = std::clamp(st.gate, 0.10f, 1.00f);
                const int gateLen = st.slide ? static_cast<int>(stepFrames * 1.18)
                                             : std::max(180, static_cast<int>(stepFrames * g));
                offline.triggerNote(st.note, st.accent, prevSlide, gateLen);
                prevSlide = st.slide;
            } else {
                offline.releaseGate();
                prevSlide = false;
            }
            const int prevSize = allSamples.size();
            allSamples.resize(prevSize + stepFrames * 2);
            offline.renderFrames(allSamples.data() + prevSize, stepFrames);
        }
    }
    return Synth303::writeWavFile(path, allSamples, Synth303::SampleRate, errorOut);
}

bool Backend::exportWav(const QString &path, int bars, QString *errorOut) {
    const QVector<float> samples = renderOfflinePattern(bars);
    if (!Synth303::writeWavFile(path, samples, Synth303::SampleRate, errorOut))
        return false;
    m_lastFolder = QFileInfo(path).absolutePath();
    setStatus(tr("Exported %1").arg(QFileInfo(path).fileName()));
    return true;
}

void Backend::setStatus(const QString &message) {
    if (m_statusMessage == message) return;
    m_statusMessage = message;
    emit statusChanged();
}

void Backend::setDirty(bool dirty) {
    if (m_dirty == dirty) return;
    m_dirty = dirty;
    emit dirtyChanged();
}
