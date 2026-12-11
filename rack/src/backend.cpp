#include "backend.h"
#include "portalfilepicker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

bool readStereo16Wav(const QString &path, QVector<float> &outSamples, int &sampleRateOut) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray bytes = f.readAll();
    if (bytes.size() < 44 || bytes.mid(0, 4) != "RIFF" || bytes.mid(8, 4) != "WAVE")
        return false;

    auto rd16 = [&](int off) -> uint16_t {
        return static_cast<uint16_t>(static_cast<uint8_t>(bytes[off]) |
                                     (static_cast<uint8_t>(bytes[off + 1]) << 8));
    };
    auto rd32 = [&](int off) -> uint32_t {
        return static_cast<uint32_t>(static_cast<uint8_t>(bytes[off])) |
               (static_cast<uint32_t>(static_cast<uint8_t>(bytes[off + 1])) << 8) |
               (static_cast<uint32_t>(static_cast<uint8_t>(bytes[off + 2])) << 16) |
               (static_cast<uint32_t>(static_cast<uint8_t>(bytes[off + 3])) << 24);
    };

    int channels = 2;
    int bitsPerSample = 16;
    sampleRateOut = 44100;
    int pos = 12;
    QByteArray pcmData;

    while (pos + 8 <= bytes.size()) {
        const QByteArray id = bytes.mid(pos, 4);
        const uint32_t sz = rd32(pos + 4);
        pos += 8;
        if (pos + static_cast<int>(sz) > bytes.size())
            break;
        if (id == "fmt " && sz >= 16) {
            channels = rd16(pos + 2);
            sampleRateOut = static_cast<int>(rd32(pos + 4));
            bitsPerSample = rd16(pos + 14);
        } else if (id == "data") {
            pcmData = bytes.mid(pos, static_cast<int>(sz));
        }
        pos += static_cast<int>(sz) + (sz & 1u);
    }

    if (pcmData.isEmpty() || bitsPerSample != 16 || (channels != 1 && channels != 2))
        return false;

    const int numFrames = pcmData.size() / (channels * 2);
    outSamples.resize(numFrames * 2);
    const auto *src = reinterpret_cast<const qint16 *>(pcmData.constData());
    if (channels == 2) {
        for (int i = 0; i < numFrames * 2; ++i)
            outSamples[i] = static_cast<float>(src[i]) / 32768.0f;
    } else {
        for (int i = 0; i < numFrames; ++i) {
            const float s = static_cast<float>(src[i]) / 32768.0f;
            outSamples[i * 2] = s;
            outSamples[i * 2 + 1] = s;
        }
    }
    return true;
}

bool writeStereo16WavAtomic(const QString &path, const QVector<float> &stereoSamples, int sampleRate,
                            QString *errorOut) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }

    const uint32_t dataBytes = static_cast<uint32_t>(stereoSamples.size() * sizeof(int16_t));
    const uint32_t riffSize = 36u + dataBytes;
    const uint16_t audioFormat = 1;
    const uint16_t numChannels = 2;
    const uint32_t sr = static_cast<uint32_t>(sampleRate);
    const uint16_t bitsPerSample = 16;
    const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
    const uint32_t byteRate = sr * blockAlign;

    auto writeU16 = [&](uint16_t v) {
        char b[2] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF)};
        file.write(b, 2);
    };
    auto writeU32 = [&](uint32_t v) {
        char b[4] = {
            static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
            static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF)
        };
        file.write(b, 4);
    };

    file.write("RIFF", 4);
    writeU32(riffSize);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    writeU32(16);
    writeU16(audioFormat);
    writeU16(numChannels);
    writeU32(sr);
    writeU32(byteRate);
    writeU16(blockAlign);
    writeU16(bitsPerSample);
    file.write("data", 4);
    writeU32(dataBytes);

    QVector<int16_t> pcm(stereoSamples.size());
    for (int i = 0; i < stereoSamples.size(); ++i) {
        const float clamped = std::clamp(stereoSamples[i], -1.0f, 1.0f);
        pcm[i] = static_cast<int16_t>(std::lrint(clamped * 32767.0f));
    }
    file.write(reinterpret_cast<const char *>(pcm.constData()), dataBytes);

    if (!file.commit()) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    return true;
}

QString findInstrumentExecutable(const QString &appId) {
    const QString localBin = QDir::homePath() + "/.local/bin/" + appId;
    if (QFileInfo::exists(localBin) && QFileInfo(localBin).isExecutable())
        return localBin;
    const QString workBuild = QDir::homePath() + "/Work/" + appId + "/build/" + appId;
    if (QFileInfo::exists(workBuild) && QFileInfo(workBuild).isExecutable())
        return workBuild;
    return QStandardPaths::findExecutable(appId);
}

QString routeLabelFor(int mode) {
    switch (mode) {
    case RackAudioBus::RouteTape:   return QStringLiteral("TAPE");
    case RackAudioBus::RouteChorus: return QStringLiteral("CHOR");
    case RackAudioBus::RouteBoth:   return QStringLiteral("BOTH");
    default:                        return QStringLiteral("MAIN");
    }
}

} // namespace

bool RackUndoSnapshot::operator==(const RackUndoSnapshot &other) const {
    return std::abs(bpm - other.bpm) < 1e-4 &&
           std::abs(swing - other.swing) < 1e-4 &&
           rootNote == other.rootNote &&
           scale == other.scale &&
           activeBank == other.activeBank &&
           chainAB == other.chainAB &&
           std::abs(masterVolume - other.masterVolume) < 1e-4 &&
           sessionName == other.sessionName &&
           tape.syncDivision == other.tape.syncDivision &&
           std::abs(tape.timeMs - other.tape.timeMs) < 1e-3f &&
           std::abs(tape.feedback - other.tape.feedback) < 1e-4f &&
           std::abs(tape.wow - other.tape.wow) < 1e-4f &&
           std::abs(tape.tone - other.tape.tone) < 1e-4f &&
           std::abs(tape.drive - other.tape.drive) < 1e-4f &&
           std::abs(tape.spread - other.tape.spread) < 1e-4f &&
           std::abs(tape.sendToChorus - other.tape.sendToChorus) < 1e-4f &&
           std::abs(tape.returnLevel - other.tape.returnLevel) < 1e-4f &&
           tape.muted == other.tape.muted &&
           tape.solo == other.tape.solo &&
           chorus.mode == other.chorus.mode &&
           std::abs(chorus.rate - other.chorus.rate) < 1e-4f &&
           std::abs(chorus.depth - other.chorus.depth) < 1e-4f &&
           std::abs(chorus.width - other.chorus.width) < 1e-4f &&
           std::abs(chorus.tone - other.chorus.tone) < 1e-4f &&
           std::abs(chorus.returnLevel - other.chorus.returnLevel) < 1e-4f &&
           chorus.muted == other.chorus.muted &&
           chorus.solo == other.chorus.solo;
}

Backend::Backend(FilePicker *picker, bool enableDBus, const QString &hyprctlPath, QObject *parent)
    : QObject(parent),
      m_picker(picker ? picker : new PortalFilePicker(this)),
      m_hub(new RackHub(enableDBus, this)),
      m_hyprland(new HyprlandBridge(hyprctlPath, this)),
      m_enableAudio(enableDBus) {
    const QString musicDir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    m_lastFolder = !musicDir.isEmpty() && QFileInfo::exists(musicDir) ? musicDir : QDir::homePath();

    m_clock.anchorMonoUs = RackProtocol::monotonicNowUs();
    m_clock.anchorStep = 0.0;
    m_clock.epoch = 1;

    m_tapeDelay.setBpm(m_clock.bpm);
    m_tapeDelay.setParams(m_tapeParams);
    m_chorus.setParams(m_chorusParams);

    if (m_enableAudio) {
        m_audioBus.open();
        initFxAudio();
    }

    connect(m_hub, &RackHub::instrumentRegistered, this, &Backend::onInstrumentRegistered);
    connect(m_hub, &RackHub::instrumentUnregistered, this, &Backend::onInstrumentUnregistered);
    connect(m_hub, &RackHub::telemetryReceived, this, &Backend::onTelemetryReceived);
    connect(m_hub, &RackHub::transportRequested, this, &Backend::onTransportRequested);
    connect(m_hyprland, &HyprlandBridge::windowsUpdated, this, &Backend::onHyprWindowsUpdated);

    refreshLaunchers();

    m_clockTick.setInterval(16);
    connect(&m_clockTick, &QTimer::timeout, this, &Backend::tickVisualClock);
    m_clockTick.start();

    broadcastClockNow();
}

Backend::~Backend() {
    m_clockTick.stop();
    m_audioRoutePoll.stop();
    if (m_availabilityProcess.state() != QProcess::NotRunning) {
        m_availabilityProcess.kill();
        m_availabilityProcess.waitForFinished(500);
    }
    if (m_pulseOutput) {
        m_pulseOutput->close();
        m_pulseOutput.reset();
    }
    m_audioBus.close();
}

void Backend::initFxAudio() {
    m_pulseOutput = std::make_unique<PulseAudioOutput>(
        QStringLiteral("rack"), QStringLiteral("rack FX Busses (Tape Delay & Chorus)"),
        TapeDelayDsp::SampleRate,
        [this](char *data, qint64 maxBytes) { return generateFxAudioBytes(data, maxBytes); });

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
    if (devices.isEmpty()) return QMediaDevices::defaultAudioOutput();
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
    if (allOutputs.isEmpty()) return;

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
                break;
            }
        }
        if (targetDevice.isNull() && !filteredIds.contains(QString::fromUtf8(m_currentAudioDeviceId)))
            targetDevice = pickPreferredOutput(filtered);
        if (targetDevice.isNull() && sysDefaultId != m_lastSystemDefaultId &&
            filteredIds.contains(QString::fromUtf8(sysDefaultId)))
            targetDevice = pickPreferredOutput(filtered, sysDefaultId);
        if (targetDevice.isNull())
            targetDevice = pickPreferredOutput(filtered, m_currentAudioDeviceId);
    }

    m_availableOutputs = filtered;
    m_availableOutputIds = filteredIds;
    m_lastSystemDefaultId = sysDefaultId;

    const bool sinkBroken = !m_pulseOutput || !m_pulseOutput->isStreaming();
    if (!targetDevice.isNull() && (targetDevice.id() != m_currentAudioDeviceId || sinkBroken)) {
        openAudioSinkForDevice(targetDevice);
    }
}

bool Backend::openAudioSinkForDevice(const QAudioDevice &device) {
    if (device.isNull() || !m_pulseOutput) return false;
    const QString sinkName = QString::fromUtf8(device.id());
    if (!m_pulseOutput->openDevice(sinkName))
        return false;
    m_currentAudioDeviceId = device.id();
    return true;
}

qint64 Backend::generateFxAudioBytes(char *data, qint64 maxBytes) {
    const int bytesPerFrame = 4;
    const int totalFrames = static_cast<int>(maxBytes / bytesPerFrame);
    if (totalFrames <= 0)
        return 0;

    QVector<float> tapeIn(totalFrames * 2, 0.0f);
    QVector<float> chorusIn(totalFrames * 2, 0.0f);
    QVector<float> tapeOut(totalFrames * 2, 0.0f);
    QVector<float> chorusOut(totalFrames * 2, 0.0f);

    // Lock-free sum of every connected instrument's Tape & Chorus bus feeds.
    m_audioBus.consumeAndSum(tapeIn.data(), chorusIn.data(), totalFrames);

    double targetTapeGain = 0.0;
    double targetChorusGain = 0.0;
    float tapePk = 0.0f;
    float chorusPk = 0.0f;

    {
        QMutexLocker locker(&m_fxMutex);
        const TapeDelayParams tp = m_tapeParams;
        const ChorusParams cp = m_chorusParams;
        const double masterVol = m_clock.masterVolume;

        m_tapeDelay.setBpm(m_clock.bpm);
        m_tapeDelay.setParams(tp);
        tapePk = m_tapeDelay.process(tapeIn.data(), tapeOut.data(), totalFrames);

        // Bus A -> Bus B cascade (send Tape Delay echoes into analog BBD Chorus!).
        const float t2c = std::clamp(tp.sendToChorus, 0.0f, 1.0f);
        if (t2c > 1e-4f) {
            for (int i = 0; i < totalFrames * 2; ++i)
                chorusIn[i] += tapeOut[i] * t2c;
        }

        m_chorus.setParams(cp);
        chorusPk = m_chorus.process(chorusIn.data(), chorusOut.data(), totalFrames);

        const bool anyBusSolo = tp.solo || cp.solo;
        const bool tapeAud = !tp.muted && (!anyBusSolo || tp.solo);
        const bool chorAud = !cp.muted && (!anyBusSolo || cp.solo);
        targetTapeGain = tapeAud ? (tp.returnLevel * masterVol) : 0.0;
        targetChorusGain = chorAud ? (cp.returnLevel * masterVol) : 0.0;
    }

    auto *outPcm = reinterpret_cast<qint16 *>(data);
    for (int f = 0; f < totalFrames; ++f) {
        m_tapeGainCurrent += (targetTapeGain - m_tapeGainCurrent) * 0.0045;
        m_chorusGainCurrent += (targetChorusGain - m_chorusGainCurrent) * 0.0045;
        const float tg = static_cast<float>(m_tapeGainCurrent);
        const float cg = static_cast<float>(m_chorusGainCurrent);

        float l = tapeOut[f * 2] * tg + chorusOut[f * 2] * cg;
        float r = tapeOut[f * 2 + 1] * tg + chorusOut[f * 2 + 1] * cg;
        if (std::abs(l) > 0.88f) l = std::tanh(l);
        if (std::abs(r) > 0.88f) r = std::tanh(r);

        outPcm[f * 2] = static_cast<qint16>(std::lrint(std::clamp(l, -1.0f, 1.0f) * 32767.0f));
        outPcm[f * 2 + 1] = static_cast<qint16>(std::lrint(std::clamp(r, -1.0f, 1.0f) * 32767.0f));
    }

    const float prevTp = m_tapePeakAtomic.load(std::memory_order_relaxed);
    m_tapePeakAtomic.store(std::max(prevTp, tapePk * static_cast<float>(targetTapeGain)), std::memory_order_relaxed);
    const float prevCp = m_chorusPeakAtomic.load(std::memory_order_relaxed);
    m_chorusPeakAtomic.store(std::max(prevCp, chorusPk * static_cast<float>(targetChorusGain)), std::memory_order_relaxed);

    return static_cast<qint64>(totalFrames * bytesPerFrame);
}

void Backend::refreshLaunchers() {
    QVector<LauncherEntry> next;
    struct KnownSpec { const char *appId; const char *displayName; const char *kind; const char *accentColor; };
    static const KnownSpec kKnown[] = {
        {"808", "808 Drums", "drums", "#FB8C00"},
        {"303", "303 Bass", "bass", "#00E5FF"}
    };

    for (const auto &spec : kKnown) {
        LauncherEntry e;
        e.appId = QString::fromLatin1(spec.appId);
        e.displayName = QString::fromLatin1(spec.displayName);
        e.kind = QString::fromLatin1(spec.kind);
        e.accentColor = QString::fromLatin1(spec.accentColor);
        e.executable = findInstrumentExecutable(e.appId);
        next.append(e);
    }
    m_launchers = next;
    emit launchersChanged();
}

QVariantList Backend::availableLaunchersVariant() const {
    QVariantList list;
    for (const auto &e : m_launchers) {
        QVariantMap m;
        m["appId"] = e.appId;
        m["displayName"] = e.displayName;
        m["kind"] = e.kind;
        m["accentColor"] = e.accentColor;
        m["installed"] = !e.executable.isEmpty();
        list.append(m);
    }
    return list;
}

QString Backend::tileBadgeForSize(int width, int height, bool fullscreen) {
    if (width <= 0 || height <= 0) return {};
    if (fullscreen || (width >= 920 && height >= 580)) return QStringLiteral("FULL");
    if (width >= 580 && height >= 360) return QStringLiteral("HALF");
    if (width >= 350 && height >= 220) return QStringLiteral("MINI");
    return QStringLiteral("BAR");
}

QVariantList Backend::instrumentsVariant() const {
    QVariantList list;
    for (int i = 0; i < m_instruments.size(); ++i) {
        const auto &inst = m_instruments[i];
        QVariantMap m;
        m["index"] = i;
        m["busName"] = inst.busName;
        m["appId"] = inst.appId;
        m["displayName"] = inst.displayName;
        m["instanceLabel"] = inst.instanceLabel.isEmpty() ? inst.displayName : inst.instanceLabel;
        m["kind"] = inst.kind;
        m["accentColor"] = inst.accentColor;
        m["pid"] = inst.pid;
        m["preset"] = inst.preset;
        m["volume"] = inst.volume;
        m["muted"] = inst.muted;
        m["solo"] = inst.solo;
        m["audible"] = isInstrumentAudible(i);
        m["routeMode"] = inst.routeMode;
        m["routeLabel"] = routeLabelFor(inst.routeMode);
        m["sendTape"] = inst.sendTape;
        m["sendChorus"] = inst.sendChorus;
        m["activeBank"] = inst.activeBank;
        m["chainAB"] = inst.chainAB;
        m["peakLevel"] = inst.peakLevel;
        m["windowFocused"] = inst.windowFocused;
        m["windowFullscreen"] = inst.windowFullscreen;
        m["workspaceId"] = inst.workspaceId;
        m["tileWidth"] = inst.tileWidth;
        m["tileHeight"] = inst.tileHeight;
        m["tileBadge"] = tileBadgeForSize(inst.tileWidth, inst.tileHeight, inst.windowFullscreen);
        list.append(m);
    }
    return list;
}

int Backend::indexOfBusName(const QString &busName) const {
    for (int i = 0; i < m_instruments.size(); ++i)
        if (m_instruments[i].busName == busName) return i;
    return -1;
}

void Backend::recomputeInstanceLabels() {
    QHash<QString, int> totals;
    for (const auto &inst : m_instruments)
        totals[inst.displayName] += 1;

    QHash<QString, int> seen;
    for (auto &inst : m_instruments) {
        if (totals.value(inst.displayName) > 1)
            inst.instanceLabel = QString("%1 #%2").arg(inst.displayName).arg(++seen[inst.displayName]);
        else
            inst.instanceLabel = inst.displayName;
    }
}

bool Backend::isTapeBusAudible() const {
    if (m_tapeParams.muted) return false;
    const bool anyBusSolo = m_tapeParams.solo || m_chorusParams.solo;
    return anyBusSolo ? m_tapeParams.solo : true;
}

bool Backend::isChorusBusAudible() const {
    if (m_chorusParams.muted) return false;
    const bool anyBusSolo = m_tapeParams.solo || m_chorusParams.solo;
    return anyBusSolo ? m_chorusParams.solo : true;
}

bool Backend::isInstrumentSendAudible(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return false;
    bool anyInstSolo = false;
    for (const auto &inst : m_instruments) {
        if (inst.solo) { anyInstSolo = true; break; }
    }
    const auto &target = m_instruments[index];
    if (target.muted) return false;
    return anyInstSolo ? target.solo : true;
}

bool Backend::isInstrumentAudible(int index) const {
    if (!isInstrumentSendAudible(index))
        return false;
    // Soloing an FX bus mutes dry Main paths so you can audition the pure wet bus return!
    const bool anyBusSolo = m_tapeParams.solo || m_chorusParams.solo;
    return !anyBusSolo;
}

void Backend::broadcastClockNow() {
    m_hub->broadcastClock(m_clock);
}

void Backend::pushAllMixStates() {
    for (int i = 0; i < m_instruments.size(); ++i) {
        const double dryRackGain = isInstrumentAudible(i) ? m_clock.masterVolume : 0.0;
        const double sendRackGain = isInstrumentSendAudible(i) ? 1.0 : 0.0;
        m_hub->sendMixToInstrument(m_instruments[i], dryRackGain);
        m_hub->sendBusRoutingToInstrument(m_instruments[i], sendRackGain);
    }
}

void Backend::onInstrumentRegistered(const ConnectedInstrument &incoming) {
    ConnectedInstrument inst = incoming;
    const int existing = indexOfBusName(inst.busName);
    bool isNew = false;

    if (existing >= 0) {
        // Preserve existing SHM slot, route mode, and send levels on re-register.
        inst.shmSlot = m_instruments[existing].shmSlot;
        inst.routeMode = m_instruments[existing].routeMode;
        inst.sendTape = m_instruments[existing].sendTape;
        inst.sendChorus = m_instruments[existing].sendChorus;
        m_instruments[existing] = inst;
    } else {
        inst.shmSlot = m_audioBus.isOpen() ? m_audioBus.allocateSlot() : -1;
        // Give melodic synths a light tasteful default send? Start clean at 0% so user controls sends explicitly!
        m_instruments.append(inst);
        isNew = true;
        if (m_selectedInstrument < 0)
            m_selectedInstrument = 0;
    }

    for (int p = 0; p < m_pendingRestores.size(); ++p) {
        if (m_pendingRestores[p].appId == inst.appId) {
            const PendingRestore pr = m_pendingRestores.takeAt(p);
            const int idx = indexOfBusName(inst.busName);
            if (idx >= 0) {
                m_instruments[idx].volume = pr.volume;
                m_instruments[idx].muted = pr.muted;
                m_instruments[idx].solo = pr.solo;
                m_instruments[idx].routeMode = pr.routeMode;
                m_instruments[idx].sendTape = pr.sendTape;
                m_instruments[idx].sendChorus = pr.sendChorus;
                if (!pr.stateJson.isEmpty())
                    m_hub->pushInstrumentState(m_instruments[idx], pr.stateJson);
            }
            break;
        }
    }

    recomputeInstanceLabels();
    syncHyprInfoIntoInstruments();
    pushAllMixStates();
    broadcastClockNow();
    m_hyprland->refreshNow();

    if (isNew) {
        const int idx = indexOfBusName(inst.busName);
        const QString label = idx >= 0 ? m_instruments[idx].instanceLabel : inst.displayName;
        setStatus(tr("Connected %1").arg(label));
    }
    emit instrumentsChanged();
    emit selectedInstrumentChanged();
}

void Backend::onInstrumentUnregistered(const QString &busName) {
    const int idx = indexOfBusName(busName);
    if (idx < 0) return;
    const QString label = m_instruments[idx].instanceLabel;
    if (m_instruments[idx].shmSlot >= 0)
        m_audioBus.releaseSlot(m_instruments[idx].shmSlot);
    m_instruments.removeAt(idx);
    if (m_instruments.isEmpty()) m_selectedInstrument = -1;
    else if (m_selectedInstrument >= m_instruments.size()) m_selectedInstrument = m_instruments.size() - 1;

    recomputeInstanceLabels();
    pushAllMixStates();
    setStatus(tr("Disconnected %1").arg(label));
    emit instrumentsChanged();
    emit selectedInstrumentChanged();
}

void Backend::onTelemetryReceived(const QString &busName, double peakLevel, const QString &preset,
                                  int activeBank, bool chainAB) {
    const int idx = indexOfBusName(busName);
    if (idx < 0) return;
    auto &inst = m_instruments[idx];
    const bool changed = (inst.preset != preset || inst.activeBank != activeBank || inst.chainAB != chainAB);
    inst.peakLevel = std::max(peakLevel, inst.peakLevel * 0.55);
    inst.preset = preset;
    inst.activeBank = activeBank;
    inst.chainAB = chainAB;
    if (changed) {
        ++m_metaTick;
        emit metaChanged();
    }
}

void Backend::onTransportRequested(const QJsonObject &action) {
    const QString op = action.value("op").toString();
    if (op == "play") start();
    else if (op == "stop") stop();
    else if (op == "toggle") primaryAction();
    else if (op == "setBpm") setBpm(action.value("bpm").toDouble(m_clock.bpm));
    else if (op == "setSwing") setSwing(action.value("swing").toDouble(m_clock.swing));
    else if (op == "setKey") {
        if (action.contains("rootNote")) setRootNote(action.value("rootNote").toInt(m_clock.rootNote));
        if (action.contains("scale")) setScale(action.value("scale").toString(m_clock.scale));
    } else if (op == "setBank") {
        if (action.value("chainAB").toBool(false)) setChainAB(true);
        else setPatternBank(action.value("bank").toInt(m_clock.activeBank));
    } else if (op == "setChannelVolume") {
        const int idx = indexOfBusName(action.value("busName").toString());
        if (idx >= 0) setInstrumentVolume(idx, action.value("volume").toDouble(m_instruments[idx].volume));
    } else if (op == "setChannelMute") {
        const int idx = indexOfBusName(action.value("busName").toString());
        if (idx >= 0 && m_instruments[idx].muted != action.value("muted").toBool())
            toggleInstrumentMute(idx);
    } else if (op == "setChannelSolo") {
        const int idx = indexOfBusName(action.value("busName").toString());
        if (idx >= 0 && m_instruments[idx].solo != action.value("solo").toBool())
            toggleInstrumentSolo(idx);
    }
}

bool Backend::syncHyprInfoIntoInstruments() {
    const auto map = m_hyprland->windowsByPid();
    bool changed = false;
    for (auto &inst : m_instruments) {
        if (inst.pid > 0 && map.contains(inst.pid)) {
            const auto &w = map.value(inst.pid);
            if (inst.hyprAddress != w.address || inst.workspaceId != w.workspaceId ||
                inst.windowFocused != w.focused || inst.windowFullscreen != w.fullscreen ||
                inst.tileWidth != w.width || inst.tileHeight != w.height) {
                changed = true;
            }
            inst.hyprAddress = w.address;
            inst.workspaceId = w.workspaceId;
            inst.windowFocused = w.focused;
            inst.windowFullscreen = w.fullscreen;
            inst.tileWidth = w.width;
            inst.tileHeight = w.height;
        } else {
            if (inst.windowFocused || inst.windowFullscreen)
                changed = true;
            inst.windowFocused = false;
            inst.windowFullscreen = false;
        }
    }
    return changed;
}

void Backend::onHyprWindowsUpdated() {
    if (syncHyprInfoIntoInstruments()) {
        ++m_metaTick;
        emit metaChanged();
    }
}

void Backend::tickVisualClock() {
    bool stepDirty = false;
    if (m_clock.playing) {
        const qint64 nowUs = RackProtocol::monotonicNowUs();
        const qint64 absStep = m_clock.activeStepAt(nowUs);
        const int step = absStep >= 0 ? static_cast<int>(absStep % 16) : 0;
        const int bar = absStep >= 0 ? static_cast<int>(absStep / 16) + 1 : 1;
        const int bank = m_clock.chainAB ? static_cast<int>((absStep / 16) % 2) : m_clock.activeBank;
        if (step != m_currentStep || bar != m_currentBar || bank != m_playingBank) {
            m_currentStep = step;
            m_currentBar = bar;
            m_playingBank = bank;
            stepDirty = true;
        }
    } else if (m_currentStep != -1) {
        m_currentStep = -1;
        m_currentBar = 1;
        m_playingBank = m_clock.activeBank;
        stepDirty = true;
    }

    if (stepDirty)
        emit stepChanged();

    double sumEnergy = 0.0;
    bool meterChanged = false;
    for (int i = 0; i < m_instruments.size(); ++i) {
        auto &inst = m_instruments[i];
        const double prev = inst.peakLevel;
        if (isInstrumentAudible(i) && inst.routeMode == RackAudioBus::RouteMain)
            sumEnergy += inst.peakLevel * inst.volume * m_clock.masterVolume;
        inst.peakLevel = inst.peakLevel > 0.005 ? inst.peakLevel * 0.90 : 0.0;
        if (std::abs(inst.peakLevel - prev) > 0.015)
            meterChanged = true;
    }

    // Consume live FX bus peaks from native audio thread.
    const float rawTp = m_tapePeakAtomic.exchange(0.0f, std::memory_order_relaxed);
    const double nextTp = std::max(static_cast<double>(rawTp), m_tapePeak * 0.88);
    const double clampedTp = nextTp < 0.005 ? 0.0 : std::min(1.0, nextTp);
    if (std::abs(clampedTp - m_tapePeak) > 0.01) {
        m_tapePeak = clampedTp;
        meterChanged = true;
    }

    const float rawCp = m_chorusPeakAtomic.exchange(0.0f, std::memory_order_relaxed);
    const double nextCp = std::max(static_cast<double>(rawCp), m_chorusPeak * 0.88);
    const double clampedCp = nextCp < 0.005 ? 0.0 : std::min(1.0, nextCp);
    if (std::abs(clampedCp - m_chorusPeak) > 0.01) {
        m_chorusPeak = clampedCp;
        meterChanged = true;
    }

    sumEnergy += m_tapePeak + m_chorusPeak;

    const double nextMaster = std::clamp(std::tanh(sumEnergy * 1.15), 0.0, 1.0);
    const double smoothedMaster = std::max(nextMaster, m_masterPeak * 0.86);
    if (std::abs(smoothedMaster - m_masterPeak) > 0.01) {
        m_masterPeak = smoothedMaster < 0.005 ? 0.0 : smoothedMaster;
        meterChanged = true;
    }

    if (meterChanged) {
        ++m_meterTick;
        emit metersChanged();
    }
}

RackUndoSnapshot Backend::captureUndo() const {
    RackUndoSnapshot s;
    s.bpm = m_clock.bpm;
    s.swing = m_clock.swing;
    s.rootNote = m_clock.rootNote;
    s.scale = m_clock.scale;
    s.activeBank = m_clock.activeBank;
    s.chainAB = m_clock.chainAB;
    s.masterVolume = m_clock.masterVolume;
    s.sessionName = m_sessionName;
    s.tape = m_tapeParams;
    s.chorus = m_chorusParams;
    return s;
}

void Backend::applyUndoSnapshot(const RackUndoSnapshot &snap) {
    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }
    {
        QMutexLocker locker(&m_fxMutex);
        m_clock.bpm = snap.bpm;
        m_clock.swing = snap.swing;
        m_clock.rootNote = snap.rootNote;
        m_clock.scale = snap.scale;
        m_clock.activeBank = snap.activeBank;
        m_clock.chainAB = snap.chainAB;
        m_clock.masterVolume = snap.masterVolume;
        m_tapeParams = snap.tape;
        m_chorusParams = snap.chorus;
    }
    m_sessionName = snap.sessionName;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
    emit fxChanged();
}

void Backend::pushUndo() {
    if (m_inGesture && m_gesturePushedUndo) {
        setDirty(true);
        return;
    }
    const RackUndoSnapshot snap = captureUndo();
    if (m_undoStack.isEmpty() || m_undoStack.last() != snap) {
        m_undoStack.push_back(snap);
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
    m_redoStack.push_back(captureUndo());
    applyUndoSnapshot(m_undoStack.takeLast());
    emit undoStackChanged();
}

void Backend::redo() {
    if (m_redoStack.isEmpty()) return;
    m_undoStack.push_back(captureUndo());
    applyUndoSnapshot(m_redoStack.takeLast());
    emit undoStackChanged();
}

void Backend::primaryAction() {
    if (m_clock.playing) stop();
    else start();
}

void Backend::start() {
    if (m_clock.playing) return;
    m_clock.playing = true;
    m_clock.anchorMonoUs = RackProtocol::monotonicNowUs();
    m_clock.anchorStep = 0.0;
    ++m_clock.epoch;
    m_currentStep = 0;
    m_currentBar = 1;
    m_playingBank = m_clock.activeBank;
    broadcastClockNow();
    emit transportChanged();
    emit stepChanged();
}

void Backend::stop() {
    if (!m_clock.playing) return;
    m_clock.playing = false;
    m_clock.anchorMonoUs = RackProtocol::monotonicNowUs();
    m_clock.anchorStep = 0.0;
    ++m_clock.epoch;
    m_currentStep = -1;
    m_currentBar = 1;
    m_playingBank = m_clock.activeBank;
    broadcastClockNow();
    emit transportChanged();
    emit stepChanged();
}

void Backend::setBpm(double bpm) {
    const double clamped = std::clamp(std::round(bpm * 2.0) / 2.0, 40.0, 240.0);
    if (std::abs(clamped - m_clock.bpm) < 1e-4) return;
    pushUndo();
    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }
    {
        QMutexLocker locker(&m_fxMutex);
        m_clock.bpm = clamped;
    }
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
    emit fxChanged();
}

void Backend::adjustBpm(double delta) { setBpm(m_clock.bpm + delta); }

void Backend::setSwing(double swing) {
    const double clamped = std::clamp(swing, 0.0, 0.75);
    if (std::abs(clamped - m_clock.swing) < 1e-4) return;
    pushUndo();
    m_clock.swing = clamped;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::setRootNote(int rootNote) {
    const int norm = ((rootNote % 12) + 12) % 12;
    if (norm == m_clock.rootNote) return;
    pushUndo();
    m_clock.rootNote = norm;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::cycleRootNote(int delta) { setRootNote(m_clock.rootNote + delta); }

void Backend::setScale(const QString &scale) {
    const QStringList allowed = RackProtocol::scaleNames();
    const QString chosen = allowed.contains(scale) ? scale : QStringLiteral("minor");
    if (chosen == m_clock.scale) return;
    pushUndo();
    m_clock.scale = chosen;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::cycleScale(int delta) {
    const QStringList scales = RackProtocol::scaleNames();
    const int idx = static_cast<int>(std::max<qsizetype>(0, scales.indexOf(m_clock.scale)));
    setScale(scales[(idx + delta + scales.size()) % scales.size()]);
}

void Backend::setPatternBank(int bank) {
    const int clamped = std::clamp(bank, 0, 1);
    if (clamped == m_clock.activeBank && !m_clock.chainAB) return;
    pushUndo();
    m_clock.activeBank = clamped;
    m_clock.chainAB = false;
    m_playingBank = clamped;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
    emit stepChanged();
}

void Backend::setChainAB(bool chain) {
    if (m_clock.chainAB == chain) return;
    pushUndo();
    m_clock.chainAB = chain;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::cyclePatternMode() {
    if (!m_clock.chainAB && m_clock.activeBank == 0) setPatternBank(1);
    else if (!m_clock.chainAB && m_clock.activeBank == 1) setChainAB(true);
    else setPatternBank(0);
}

void Backend::setMasterVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_clock.masterVolume) < 1e-4) return;
    pushUndo();
    {
        QMutexLocker locker(&m_fxMutex);
        m_clock.masterVolume = clamped;
    }
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
}

void Backend::selectInstrument(int index) {
    if (m_instruments.isEmpty()) {
        if (m_selectedInstrument != -1) { m_selectedInstrument = -1; emit selectedInstrumentChanged(); }
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(m_instruments.size()) - 1);
    if (clamped == m_selectedInstrument) return;
    m_selectedInstrument = clamped;
    emit selectedInstrumentChanged();
}

void Backend::moveInstrumentSelection(int delta) {
    if (m_instruments.isEmpty()) return;
    const int base = m_selectedInstrument < 0 ? 0 : m_selectedInstrument;
    selectInstrument((base + delta + m_instruments.size()) % m_instruments.size());
}

void Backend::setInstrumentVolume(int index, double volume) {
    if (index < 0 || index >= m_instruments.size()) return;
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(m_instruments[index].volume - clamped) < 1e-4) return;
    m_instruments[index].volume = clamped;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

void Backend::toggleInstrumentMute(int index) {
    if (index < 0 || index >= m_instruments.size()) return;
    m_instruments[index].muted = !m_instruments[index].muted;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

void Backend::toggleInstrumentSolo(int index) {
    if (index < 0 || index >= m_instruments.size()) return;
    m_instruments[index].solo = !m_instruments[index].solo;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

int Backend::instrumentRouteMode(int index) const {
    if (index < 0 || index >= m_instruments.size()) return RackAudioBus::RouteMain;
    return m_instruments[index].routeMode;
}

QString Backend::instrumentRouteLabel(int index) const {
    return routeLabelFor(instrumentRouteMode(index));
}

void Backend::setInstrumentRouteMode(int index, int mode) {
    if (index < 0 || index >= m_instruments.size()) return;
    const int clamped = std::clamp(mode, 0, 3);
    if (m_instruments[index].routeMode == clamped) return;
    m_instruments[index].routeMode = clamped;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
    setStatus(tr("%1 routed to %2").arg(m_instruments[index].instanceLabel, routeLabelFor(clamped)));
}

void Backend::cycleInstrumentRouteMode(int index) {
    if (index < 0 || index >= m_instruments.size()) return;
    setInstrumentRouteMode(index, (m_instruments[index].routeMode + 1) % 4);
}

double Backend::instrumentSendTape(int index) const {
    if (index < 0 || index >= m_instruments.size()) return 0.0;
    return m_instruments[index].sendTape;
}

void Backend::setInstrumentSendTape(int index, double amount) {
    if (index < 0 || index >= m_instruments.size()) return;
    const double clamped = std::clamp(amount, 0.0, 1.0);
    if (std::abs(m_instruments[index].sendTape - clamped) < 1e-4) return;
    m_instruments[index].sendTape = clamped;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

double Backend::instrumentSendChorus(int index) const {
    if (index < 0 || index >= m_instruments.size()) return 0.0;
    return m_instruments[index].sendChorus;
}

void Backend::setInstrumentSendChorus(int index, double amount) {
    if (index < 0 || index >= m_instruments.size()) return;
    const double clamped = std::clamp(amount, 0.0, 1.0);
    if (std::abs(m_instruments[index].sendChorus - clamped) < 1e-4) return;
    m_instruments[index].sendChorus = clamped;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

double Backend::instrumentPeak(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].peakLevel : 0.0;
}

double Backend::instrumentVolume(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].volume : 0.0;
}

bool Backend::instrumentMuted(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].muted : false;
}

bool Backend::instrumentSolo(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].solo : false;
}

QString Backend::instrumentPreset(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].preset : QString();
}

bool Backend::instrumentFocused(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].windowFocused : false;
}

bool Backend::instrumentFullscreen(int index) const {
    return (index >= 0 && index < m_instruments.size()) ? m_instruments[index].windowFullscreen : false;
}

QString Backend::instrumentTileBadge(int index) const {
    if (index < 0 || index >= m_instruments.size()) return {};
    const auto &inst = m_instruments[index];
    const QString badge = tileBadgeForSize(inst.tileWidth, inst.tileHeight, inst.windowFullscreen);
    if (badge.isEmpty()) return {};
    return inst.workspaceId > 0 ? (QStringLiteral("W%1·%2").arg(inst.workspaceId).arg(badge)) : badge;
}

// ============================================================================
// FX Bus Controls (Bus A: Tape Delay, Bus B: Analog BBD Chorus)
// ============================================================================

QString Backend::tapeSyncLabel() const {
    const QStringList labels = TapeDelayDsp::divisionLabels();
    const int d = std::clamp(m_tapeParams.syncDivision, 0, static_cast<int>(labels.size()) - 1);
    if (d == 0)
        return QString("%1ms").arg(static_cast<int>(std::lround(m_tapeParams.timeMs)));
    return labels[d];
}

void Backend::setTapeSyncDivision(int div) {
    const int c = std::clamp(div, 0, static_cast<int>(TapeDelayDsp::divisionLabels().size()) - 1);
    if (m_tapeParams.syncDivision == c) return;
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_tapeParams.syncDivision = c; }
    ++m_revision;
    emit fxChanged();
}

void Backend::cycleTapeSyncDivision(int delta) {
    const int count = static_cast<int>(TapeDelayDsp::divisionLabels().size());
    setTapeSyncDivision((m_tapeParams.syncDivision + delta + count) % count);
}

void Backend::setTapeTimeMs(double ms) {
    const float c = std::clamp(static_cast<float>(ms), 40.0f, 1200.0f);
    if (std::abs(m_tapeParams.timeMs - c) < 0.5f && m_tapeParams.syncDivision == 0) return;
    pushUndo();
    {
        QMutexLocker locker(&m_fxMutex);
        m_tapeParams.syncDivision = 0; // Switch to Free ms when turning the Time knob directly.
        m_tapeParams.timeMs = c;
    }
    ++m_revision;
    emit fxChanged();
}

#define DEFINE_TAPE_SETTER(Name, Field, Lo, Hi) \
void Backend::setTape##Name(double v) { \
    const float c = std::clamp(static_cast<float>(v), Lo, Hi); \
    if (std::abs(m_tapeParams.Field - c) < 1e-4f) return; \
    pushUndo(); \
    { QMutexLocker locker(&m_fxMutex); m_tapeParams.Field = c; } \
    ++m_revision; \
    emit fxChanged(); \
}

DEFINE_TAPE_SETTER(Feedback, feedback, 0.0f, 1.15f)
DEFINE_TAPE_SETTER(Wow, wow, 0.0f, 1.0f)
DEFINE_TAPE_SETTER(Tone, tone, 0.0f, 1.0f)
DEFINE_TAPE_SETTER(Drive, drive, 0.0f, 1.0f)
DEFINE_TAPE_SETTER(Spread, spread, 0.0f, 1.0f)
DEFINE_TAPE_SETTER(SendToChorus, sendToChorus, 0.0f, 1.0f)
DEFINE_TAPE_SETTER(ReturnLevel, returnLevel, 0.0f, 1.0f)
#undef DEFINE_TAPE_SETTER

void Backend::toggleTapeMute() {
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_tapeParams.muted = !m_tapeParams.muted; }
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
    emit fxChanged();
}

void Backend::toggleTapeSolo() {
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_tapeParams.solo = !m_tapeParams.solo; }
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
    emit fxChanged();
}

QString Backend::chorusModeLabel() const {
    const QStringList labels = AnalogChorusDsp::modeLabels();
    return labels[std::clamp(m_chorusParams.mode, 0, static_cast<int>(labels.size()) - 1)];
}

void Backend::setChorusMode(int mode) {
    const int c = std::clamp(mode, 0, 2);
    if (m_chorusParams.mode == c) return;
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_chorusParams.mode = c; }
    ++m_revision;
    emit fxChanged();
}

void Backend::cycleChorusMode() { setChorusMode((m_chorusParams.mode + 1) % 3); }

#define DEFINE_CHORUS_SETTER(Name, Field) \
void Backend::setChorus##Name(double v) { \
    const float c = std::clamp(static_cast<float>(v), 0.0f, 1.0f); \
    if (std::abs(m_chorusParams.Field - c) < 1e-4f) return; \
    pushUndo(); \
    { QMutexLocker locker(&m_fxMutex); m_chorusParams.Field = c; } \
    ++m_revision; \
    emit fxChanged(); \
}

DEFINE_CHORUS_SETTER(Rate, rate)
DEFINE_CHORUS_SETTER(Depth, depth)
DEFINE_CHORUS_SETTER(Width, width)
DEFINE_CHORUS_SETTER(Tone, tone)
DEFINE_CHORUS_SETTER(ReturnLevel, returnLevel)
#undef DEFINE_CHORUS_SETTER

void Backend::toggleChorusMute() {
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_chorusParams.muted = !m_chorusParams.muted; }
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
    emit fxChanged();
}

void Backend::toggleChorusSolo() {
    pushUndo();
    { QMutexLocker locker(&m_fxMutex); m_chorusParams.solo = !m_chorusParams.solo; }
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
    emit fxChanged();
}

void Backend::focusInstrument(int index) {
    if (index < 0 || index >= m_instruments.size()) return;
    selectInstrument(index);
    const qint64 pid = m_instruments[index].pid;
    if (pid > 0 && m_hyprland->available()) {
        m_hyprland->focusByPid(pid);
        setStatus(tr("Focused %1").arg(m_instruments[index].instanceLabel));
    }
}

void Backend::zoomInstrument(int index) {
    if (index < 0 || index >= m_instruments.size()) return;
    selectInstrument(index);
    const qint64 pid = m_instruments[index].pid;
    if (pid > 0 && m_hyprland->available()) {
        m_hyprland->toggleFullscreenByPid(pid);
        setStatus(tr("Toggled fullscreen for %1").arg(m_instruments[index].instanceLabel));
    }
}

bool Backend::launchInstrument(const QString &appId) {
    const QString exe = findInstrumentExecutable(appId);
    if (exe.isEmpty()) {
        setStatus(tr("Instrument '%1' is not installed yet").arg(appId));
        return false;
    }
    if (!QProcess::startDetached(exe, {})) {
        setStatus(tr("Could not launch %1").arg(appId));
        return false;
    }
    setStatus(tr("Launching %1…").arg(appId.toUpper()));
    return true;
}

void Backend::launchJamPair() {
    bool any = false;
    if (launchInstrument(QStringLiteral("808"))) any = true;
    if (launchInstrument(QStringLiteral("303"))) any = true;
    if (any) setStatus(tr("Launching 808 + 303 into tiles…"));
}

void Backend::newSession() {
    {
        QMutexLocker locker(&m_fxMutex);
        m_clock.bpm = 124.0;
        m_clock.swing = 0.0;
        m_clock.rootNote = 9;
        m_clock.scale = QStringLiteral("minor");
        m_clock.activeBank = 0;
        m_clock.chainAB = false;
        m_clock.masterVolume = 0.85;
        m_tapeParams = TapeDelayParams{};
        m_chorusParams = ChorusParams{};
        m_tapeDelay.reset();
        m_chorus.reset();
    }
    for (auto &inst : m_instruments) {
        inst.routeMode = RackAudioBus::RouteMain;
        inst.sendTape = 0.0;
        inst.sendChorus = 0.0;
    }
    ++m_clock.epoch;
    m_sessionName = tr("Live Session");
    m_filePath.clear();
    m_pendingRestores.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    setDirty(false);
    ++m_revision;
    ++m_mixTick;
    broadcastClockNow();
    pushAllMixStates();
    emit fileChanged();
    emit undoStackChanged();
    emit stateChanged();
    emit fxChanged();
    emit mixChanged();
}

void Backend::openSessionDialog() {
    m_picker->openFile(tr("Open Rack Session"), m_lastFolder, tr("Rack Session (*.rack)"), "*.rack",
                       [this](const QString &path) {
                           if (path.isEmpty()) return;
                           QString err;
                           if (!loadSessionFile(path, &err))
                               setStatus(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), err));
                       });
}

void Backend::saveSessionDialog() {
    if (!m_filePath.isEmpty()) {
        QString err;
        if (!saveSessionFile(m_filePath, &err))
            setStatus(tr("Could not save %1: %2").arg(QFileInfo(m_filePath).fileName(), err));
        return;
    }
    saveSessionAsDialog();
}

void Backend::saveSessionAsDialog() {
    const QString suggested = m_sessionName.toLower().replace(' ', '-') + QStringLiteral(".rack");
    m_picker->saveFile(tr("Save Rack Session"), m_lastFolder, suggested, tr("Rack Session (*.rack)"),
                       "*.rack", [this](const QString &path) {
                           if (path.isEmpty()) return;
                           QString target = path;
                           if (!target.endsWith(".rack", Qt::CaseInsensitive)) target += ".rack";
                           QString err;
                           if (!saveSessionFile(target, &err))
                               setStatus(tr("Could not save %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

void Backend::exportMixdownDialog() {
    const QString base = !m_filePath.isEmpty() ? QFileInfo(m_filePath).completeBaseName()
                                               : m_sessionName.toLower().replace(' ', '-');
    m_picker->saveFile(tr("Export Mixdown WAV"), m_lastFolder, base + QStringLiteral(".wav"),
                       tr("WAV Audio (*.wav)"), "*.wav", [this](const QString &path) {
                           if (path.isEmpty()) return;
                           QString target = path;
                           if (!target.endsWith(".wav", Qt::CaseInsensitive)) target += ".wav";
                           QString err;
                           if (!exportMixdownWav(target, 2, &err))
                               setStatus(tr("Could not export %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

QJsonObject Backend::toSessionJson() const {
    QJsonObject root;
    root["format"] = "omarchy-rack";
    root["version"] = 2;
    root["name"] = m_sessionName;
    root["bpm"] = m_clock.bpm;
    root["swing"] = m_clock.swing;
    root["rootNote"] = m_clock.rootNote;
    root["scale"] = m_clock.scale;
    root["activeBank"] = m_clock.activeBank;
    root["chainAB"] = m_clock.chainAB;
    root["masterVolume"] = m_clock.masterVolume;

    QJsonObject td;
    td["syncDivision"] = m_tapeParams.syncDivision;
    td["timeMs"] = m_tapeParams.timeMs;
    td["feedback"] = m_tapeParams.feedback;
    td["wow"] = m_tapeParams.wow;
    td["tone"] = m_tapeParams.tone;
    td["drive"] = m_tapeParams.drive;
    td["spread"] = m_tapeParams.spread;
    td["sendToChorus"] = m_tapeParams.sendToChorus;
    td["returnLevel"] = m_tapeParams.returnLevel;
    td["muted"] = m_tapeParams.muted;
    td["solo"] = m_tapeParams.solo;
    root["tapeDelay"] = td;

    QJsonObject ch;
    ch["mode"] = m_chorusParams.mode;
    ch["rate"] = m_chorusParams.rate;
    ch["depth"] = m_chorusParams.depth;
    ch["width"] = m_chorusParams.width;
    ch["tone"] = m_chorusParams.tone;
    ch["returnLevel"] = m_chorusParams.returnLevel;
    ch["muted"] = m_chorusParams.muted;
    ch["solo"] = m_chorusParams.solo;
    root["chorus"] = ch;

    QJsonArray arr;
    for (const auto &inst : m_instruments) {
        QJsonObject io;
        io["appId"] = inst.appId;
        io["displayName"] = inst.displayName;
        io["kind"] = inst.kind;
        io["accentColor"] = inst.accentColor;
        io["volume"] = inst.volume;
        io["muted"] = inst.muted;
        io["solo"] = inst.solo;
        io["routeMode"] = inst.routeMode;
        io["sendTape"] = inst.sendTape;
        io["sendChorus"] = inst.sendChorus;
        io["preset"] = inst.preset;
        const QString stateStr = m_hub->fetchInstrumentState(inst);
        if (!stateStr.isEmpty()) {
            const QJsonDocument stateDoc = QJsonDocument::fromJson(stateStr.toUtf8());
            if (stateDoc.isObject())
                io["state"] = stateDoc.object();
        }
        arr.append(io);
    }
    root["instruments"] = arr;
    return root;
}

bool Backend::fromSessionJson(const QJsonObject &obj, QString *errorOut, bool autoLaunchMissing) {
    if (obj.value("format").toString() != "omarchy-rack") {
        if (errorOut) *errorOut = tr("Not a valid rack session file");
        return false;
    }
    const double bpmVal = obj.value("bpm").toDouble(-1.0);
    if (bpmVal < 40.0 || bpmVal > 240.0) {
        if (errorOut) *errorOut = tr("BPM must be between 40 and 240");
        return false;
    }

    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }

    {
        QMutexLocker locker(&m_fxMutex);
        m_sessionName = obj.value("name").toString(tr("Live Session"));
        m_clock.bpm = bpmVal;
        m_clock.swing = std::clamp(obj.value("swing").toDouble(0.0), 0.0, 0.75);
        m_clock.rootNote = ((obj.value("rootNote").toInt(9) % 12) + 12) % 12;
        const QString sc = obj.value("scale").toString(QStringLiteral("minor"));
        m_clock.scale = RackProtocol::scaleNames().contains(sc) ? sc : QStringLiteral("minor");
        m_clock.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
        m_clock.chainAB = obj.value("chainAB").toBool(false);
        m_clock.masterVolume = std::clamp(obj.value("masterVolume").toDouble(0.85), 0.0, 1.0);

        const QJsonObject td = obj.value("tapeDelay").toObject();
        if (!td.isEmpty()) {
            m_tapeParams.syncDivision = std::clamp(td.value("syncDivision").toInt(4), 0, 7);
            m_tapeParams.timeMs = std::clamp(static_cast<float>(td.value("timeMs").toDouble(350.0)), 40.0f, 1200.0f);
            m_tapeParams.feedback = std::clamp(static_cast<float>(td.value("feedback").toDouble(0.52)), 0.0f, 1.15f);
            m_tapeParams.wow = std::clamp(static_cast<float>(td.value("wow").toDouble(0.28)), 0.0f, 1.0f);
            m_tapeParams.tone = std::clamp(static_cast<float>(td.value("tone").toDouble(0.58)), 0.0f, 1.0f);
            m_tapeParams.drive = std::clamp(static_cast<float>(td.value("drive").toDouble(0.35)), 0.0f, 1.0f);
            m_tapeParams.spread = std::clamp(static_cast<float>(td.value("spread").toDouble(0.65)), 0.0f, 1.0f);
            m_tapeParams.sendToChorus = std::clamp(static_cast<float>(td.value("sendToChorus").toDouble(0.20)), 0.0f, 1.0f);
            m_tapeParams.returnLevel = std::clamp(static_cast<float>(td.value("returnLevel").toDouble(0.80)), 0.0f, 1.0f);
            m_tapeParams.muted = td.value("muted").toBool(false);
            m_tapeParams.solo = td.value("solo").toBool(false);
        }

        const QJsonObject ch = obj.value("chorus").toObject();
        if (!ch.isEmpty()) {
            m_chorusParams.mode = std::clamp(ch.value("mode").toInt(1), 0, 2);
            m_chorusParams.rate = std::clamp(static_cast<float>(ch.value("rate").toDouble(0.36)), 0.0f, 1.0f);
            m_chorusParams.depth = std::clamp(static_cast<float>(ch.value("depth").toDouble(0.58)), 0.0f, 1.0f);
            m_chorusParams.width = std::clamp(static_cast<float>(ch.value("width").toDouble(0.85)), 0.0f, 1.0f);
            m_chorusParams.tone = std::clamp(static_cast<float>(ch.value("tone").toDouble(0.72)), 0.0f, 1.0f);
            m_chorusParams.returnLevel = std::clamp(static_cast<float>(ch.value("returnLevel").toDouble(0.80)), 0.0f, 1.0f);
            m_chorusParams.muted = ch.value("muted").toBool(false);
            m_chorusParams.solo = ch.value("solo").toBool(false);
        }
    }
    ++m_clock.epoch;

    m_pendingRestores.clear();
    QVector<bool> matched(m_instruments.size(), false);
    const QJsonArray arr = obj.value("instruments").toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject io = val.toObject();
        const QString appId = io.value("appId").toString();
        if (appId.isEmpty()) continue;
        const double vol = std::clamp(io.value("volume").toDouble(0.85), 0.0, 1.0);
        const bool muted = io.value("muted").toBool(false);
        const bool solo = io.value("solo").toBool(false);
        const int routeMode = std::clamp(io.value("routeMode").toInt(0), 0, 3);
        const double sendTape = std::clamp(io.value("sendTape").toDouble(0.0), 0.0, 1.0);
        const double sendChorus = std::clamp(io.value("sendChorus").toDouble(0.0), 0.0, 1.0);
        QString stateJson;
        if (io.value("state").isObject())
            stateJson = QString::fromUtf8(QJsonDocument(io.value("state").toObject()).toJson(QJsonDocument::Compact));

        int matchIdx = -1;
        for (int i = 0; i < m_instruments.size(); ++i) {
            if (!matched[i] && m_instruments[i].appId == appId) {
                matchIdx = i;
                matched[i] = true;
                break;
            }
        }

        if (matchIdx >= 0) {
            m_instruments[matchIdx].volume = vol;
            m_instruments[matchIdx].muted = muted;
            m_instruments[matchIdx].solo = solo;
            m_instruments[matchIdx].routeMode = routeMode;
            m_instruments[matchIdx].sendTape = sendTape;
            m_instruments[matchIdx].sendChorus = sendChorus;
            if (!stateJson.isEmpty())
                m_hub->pushInstrumentState(m_instruments[matchIdx], stateJson);
        } else if (autoLaunchMissing) {
            m_pendingRestores.append({appId, vol, muted, solo, routeMode, sendTape, sendChorus, stateJson});
            launchInstrument(appId);
        }
    }

    ++m_revision;
    ++m_mixTick;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
    emit fxChanged();
    emit mixChanged();
    emit instrumentsChanged();
    return true;
}

bool Backend::loadSessionFile(const QString &path, QString *errorOut) {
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
    if (!fromSessionJson(doc.object(), errorOut, m_hub->dbusActive()))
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

bool Backend::saveSessionFile(const QString &path, QString *errorOut) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(toSessionJson()).toJson(QJsonDocument::Indented);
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

bool Backend::mixWavFiles(const QStringList &stemPaths, const QString &outputPath,
                          double masterGain, QString *errorOut) {
    if (stemPaths.isEmpty()) {
        if (errorOut) *errorOut = tr("No rendered stems to mix");
        return false;
    }

    QVector<float> mix;
    int targetSampleRate = 44100;
    for (const QString &stem : stemPaths) {
        QVector<float> samples;
        int sr = 44100;
        if (!readStereo16Wav(stem, samples, sr)) {
            if (errorOut) *errorOut = tr("Could not read rendered stem %1").arg(QFileInfo(stem).fileName());
            return false;
        }
        targetSampleRate = sr;
        if (samples.size() > mix.size())
            mix.resize(samples.size(), 0.0f);
        for (int i = 0; i < samples.size(); ++i)
            mix[i] += samples[i];
    }

    const float gain = static_cast<float>(std::clamp(masterGain, 0.0, 2.0));
    for (int i = 0; i < mix.size(); ++i) {
        const float v = mix[i] * gain;
        mix[i] = std::abs(v) > 0.85f ? std::tanh(v) : v;
    }
    return writeStereo16WavAtomic(outputPath, mix, targetSampleRate, errorOut);
}

bool Backend::exportMixdownWav(const QString &path, int bars, QString *errorOut) {
    if (m_instruments.isEmpty()) {
        if (errorOut) *errorOut = tr("Connect at least one instrument to export a mixdown WAV");
        return false;
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        if (errorOut) *errorOut = tr("Could not create temporary directory for stems");
        return false;
    }

    const int numBars = std::clamp(bars, 1, 16);
    QVector<float> dryMix;
    QVector<float> tapeIn;
    QVector<float> chorusIn;
    int renderedCount = 0;
    int sr = 44100;

    for (int i = 0; i < m_instruments.size(); ++i) {
        if (!isInstrumentSendAudible(i) || !m_instruments[i].supportsRender)
            continue;
        const QString stemPath = tempDir.filePath(QString("stem_%1.wav").arg(i));
        if (!m_hub->renderInstrumentWav(m_instruments[i], stemPath, numBars, m_clock, m_instruments[i].volume))
            continue;

        QVector<float> samples;
        if (!readStereo16Wav(stemPath, samples, sr))
            continue;
        ++renderedCount;

        if (samples.size() > dryMix.size()) {
            dryMix.resize(samples.size(), 0.0f);
            tapeIn.resize(samples.size(), 0.0f);
            chorusIn.resize(samples.size(), 0.0f);
        }

        const auto &inst = m_instruments[i];
        const bool dryAud = isInstrumentAudible(i) && (inst.routeMode == RackAudioBus::RouteMain);
        const float dryG = dryAud ? 1.0f : 0.0f;
        const float tapeG = (inst.routeMode == RackAudioBus::RouteTape || inst.routeMode == RackAudioBus::RouteBoth)
                                ? 1.0f : static_cast<float>(inst.sendTape);
        const float chorG = (inst.routeMode == RackAudioBus::RouteChorus || inst.routeMode == RackAudioBus::RouteBoth)
                                ? 1.0f : static_cast<float>(inst.sendChorus);

        for (int s = 0; s < samples.size(); ++s) {
            dryMix[s] += samples[s] * dryG;
            tapeIn[s] += samples[s] * tapeG;
            chorusIn[s] += samples[s] * chorG;
        }
    }

    if (renderedCount == 0) {
        if (errorOut) *errorOut = tr("No audible connected instruments could render audio");
        return false;
    }

    const int frames = dryMix.size() / 2;
    QVector<float> tapeOut(frames * 2, 0.0f);
    QVector<float> chorusOut(frames * 2, 0.0f);

    // Offline Tape Delay with 1-loop warm-up pass so echoes wrap seamlessly across loop boundaries.
    TapeDelayDsp offlineTape;
    offlineTape.setBpm(m_clock.bpm);
    offlineTape.setParams(m_tapeParams);
    offlineTape.process(tapeIn.data(), tapeOut.data(), frames);
    offlineTape.process(tapeIn.data(), tapeOut.data(), frames);

    const float t2c = std::clamp(m_tapeParams.sendToChorus, 0.0f, 1.0f);
    if (t2c > 1e-4f) {
        for (int s = 0; s < frames * 2; ++s)
            chorusIn[s] += tapeOut[s] * t2c;
    }

    AnalogChorusDsp offlineChorus;
    offlineChorus.setParams(m_chorusParams);
    offlineChorus.process(chorusIn.data(), chorusOut.data(), frames);
    offlineChorus.process(chorusIn.data(), chorusOut.data(), frames);

    const float tRet = isTapeBusAudible() ? m_tapeParams.returnLevel : 0.0f;
    const float cRet = isChorusBusAudible() ? m_chorusParams.returnLevel : 0.0f;
    const float mVol = static_cast<float>(std::clamp(m_clock.masterVolume, 0.0, 1.0));

    QVector<float> finalMix(frames * 2, 0.0f);
    for (int s = 0; s < frames * 2; ++s) {
        const float v = (dryMix[s] + tapeOut[s] * tRet + chorusOut[s] * cRet) * mVol;
        finalMix[s] = std::abs(v) > 0.85f ? std::tanh(v) : v;
    }

    if (!writeStereo16WavAtomic(path, finalMix, sr, errorOut))
        return false;

    m_lastFolder = QFileInfo(path).absolutePath();
    setStatus(tr("Exported mixdown %1").arg(QFileInfo(path).fileName()));
    return true;
}

void Backend::injectMockInstrument(const ConnectedInstrument &inst) {
    onInstrumentRegistered(inst);
}

void Backend::setDemoBusPeaks(double tp, double cp) {
    m_tapePeak = std::clamp(tp, 0.0, 1.0);
    m_chorusPeak = std::clamp(cp, 0.0, 1.0);
    ++m_meterTick;
    emit metersChanged();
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
