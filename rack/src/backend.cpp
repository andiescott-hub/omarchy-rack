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
        if (errorOut)
            *errorOut = file.errorString();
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
        if (errorOut)
            *errorOut = file.errorString();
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

} // namespace

bool RackUndoSnapshot::operator==(const RackUndoSnapshot &other) const {
    return std::abs(bpm - other.bpm) < 1e-4 &&
           std::abs(swing - other.swing) < 1e-4 &&
           rootNote == other.rootNote &&
           scale == other.scale &&
           activeBank == other.activeBank &&
           chainAB == other.chainAB &&
           std::abs(masterVolume - other.masterVolume) < 1e-4 &&
           sessionName == other.sessionName;
}

Backend::Backend(FilePicker *picker, bool enableDBus, const QString &hyprctlPath, QObject *parent)
    : QObject(parent),
      m_picker(picker ? picker : new PortalFilePicker(this)),
      m_hub(new RackHub(enableDBus, this)),
      m_hyprland(new HyprlandBridge(hyprctlPath, this)) {
    const QString musicDir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    m_lastFolder = !musicDir.isEmpty() && QFileInfo::exists(musicDir) ? musicDir : QDir::homePath();

    m_clock.anchorMonoUs = RackProtocol::monotonicNowUs();
    m_clock.anchorStep = 0.0;
    m_clock.epoch = 1;

    connect(m_hub, &RackHub::instrumentRegistered, this, &Backend::onInstrumentRegistered);
    connect(m_hub, &RackHub::instrumentUnregistered, this, &Backend::onInstrumentUnregistered);
    connect(m_hub, &RackHub::telemetryReceived, this, &Backend::onTelemetryReceived);
    connect(m_hub, &RackHub::transportRequested, this, &Backend::onTransportRequested);
    connect(m_hyprland, &HyprlandBridge::windowsUpdated, this, &Backend::onHyprWindowsUpdated);

    refreshLaunchers();

    // Smooth visual step & VU meter decay loop (~60 Hz while playing/metering).
    m_clockTick.setInterval(16);
    connect(&m_clockTick, &QTimer::timeout, this, &Backend::tickVisualClock);
    m_clockTick.start();

    broadcastClockNow();
}

Backend::~Backend() {
    m_clockTick.stop();
}

void Backend::refreshLaunchers() {
    QVector<LauncherEntry> next;
    struct KnownSpec {
        const char *appId;
        const char *displayName;
        const char *kind;
        const char *accentColor;
    };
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
    if (width <= 0 || height <= 0)
        return {};
    if (fullscreen || (width >= 920 && height >= 580))
        return QStringLiteral("FULL");
    if (width >= 580 && height >= 360)
        return QStringLiteral("HALF");
    if (width >= 350 && height >= 220)
        return QStringLiteral("MINI");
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
    for (int i = 0; i < m_instruments.size(); ++i) {
        if (m_instruments[i].busName == busName)
            return i;
    }
    return -1;
}

void Backend::recomputeInstanceLabels() {
    QHash<QString, int> totals;
    for (const auto &inst : m_instruments)
        totals[inst.displayName] += 1;

    QHash<QString, int> seen;
    for (auto &inst : m_instruments) {
        if (totals.value(inst.displayName) > 1) {
            const int n = ++seen[inst.displayName];
            inst.instanceLabel = QString("%1 #%2").arg(inst.displayName).arg(n);
        } else {
            inst.instanceLabel = inst.displayName;
        }
    }
}

bool Backend::isInstrumentAudible(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return false;
    bool anySolo = false;
    for (const auto &inst : m_instruments) {
        if (inst.solo) {
            anySolo = true;
            break;
        }
    }
    const auto &target = m_instruments[index];
    if (target.muted)
        return false;
    return anySolo ? target.solo : true;
}

void Backend::broadcastClockNow() {
    m_hub->broadcastClock(m_clock);
}

void Backend::pushAllMixStates() {
    for (int i = 0; i < m_instruments.size(); ++i) {
        const double rackGain = isInstrumentAudible(i) ? m_clock.masterVolume : 0.0;
        m_hub->sendMixToInstrument(m_instruments[i], rackGain);
    }
}

void Backend::onInstrumentRegistered(const ConnectedInstrument &incoming) {
    ConnectedInstrument inst = incoming;
    const int existing = indexOfBusName(inst.busName);
    bool isNew = false;

    if (existing >= 0) {
        m_instruments[existing] = inst;
    } else {
        m_instruments.append(inst);
        isNew = true;
        if (m_selectedInstrument < 0)
            m_selectedInstrument = 0;
    }

    // Apply any pending state from a loaded `.rack` session matching this appId.
    for (int p = 0; p < m_pendingRestores.size(); ++p) {
        if (m_pendingRestores[p].appId == inst.appId) {
            const PendingRestore pr = m_pendingRestores.takeAt(p);
            const int idx = indexOfBusName(inst.busName);
            if (idx >= 0) {
                m_instruments[idx].volume = pr.volume;
                m_instruments[idx].muted = pr.muted;
                m_instruments[idx].solo = pr.solo;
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
    if (idx < 0)
        return;
    const QString label = m_instruments[idx].instanceLabel;
    m_instruments.removeAt(idx);
    if (m_instruments.isEmpty())
        m_selectedInstrument = -1;
    else if (m_selectedInstrument >= m_instruments.size())
        m_selectedInstrument = m_instruments.size() - 1;

    recomputeInstanceLabels();
    pushAllMixStates();
    setStatus(tr("Disconnected %1").arg(label));
    emit instrumentsChanged();
    emit selectedInstrumentChanged();
}

void Backend::onTelemetryReceived(const QString &busName, double peakLevel, const QString &preset,
                                  int activeBank, bool chainAB) {
    const int idx = indexOfBusName(busName);
    if (idx < 0)
        return;
    auto &inst = m_instruments[idx];
    const bool metaChanged = (inst.preset != preset || inst.activeBank != activeBank || inst.chainAB != chainAB);
    inst.peakLevel = std::max(peakLevel, inst.peakLevel * 0.55);
    inst.preset = preset;
    inst.activeBank = activeBank;
    inst.chainAB = chainAB;

    if (metaChanged)
        emit instrumentsChanged();
}

void Backend::onTransportRequested(const QJsonObject &action) {
    const QString op = action.value("op").toString();
    if (op == "play") {
        start();
    } else if (op == "stop") {
        stop();
    } else if (op == "toggle") {
        primaryAction();
    } else if (op == "setBpm") {
        setBpm(action.value("bpm").toDouble(m_clock.bpm));
    } else if (op == "setSwing") {
        setSwing(action.value("swing").toDouble(m_clock.swing));
    } else if (op == "setKey") {
        if (action.contains("rootNote"))
            setRootNote(action.value("rootNote").toInt(m_clock.rootNote));
        if (action.contains("scale"))
            setScale(action.value("scale").toString(m_clock.scale));
    } else if (op == "setBank") {
        if (action.value("chainAB").toBool(false))
            setChainAB(true);
        else
            setPatternBank(action.value("bank").toInt(m_clock.activeBank));
    } else if (op == "setChannelVolume") {
        const int idx = indexOfBusName(action.value("busName").toString());
        if (idx >= 0)
            setInstrumentVolume(idx, action.value("volume").toDouble(m_instruments[idx].volume));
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

void Backend::syncHyprInfoIntoInstruments() {
    const auto map = m_hyprland->windowsByPid();
    for (auto &inst : m_instruments) {
        if (inst.pid > 0 && map.contains(inst.pid)) {
            const auto &w = map.value(inst.pid);
            inst.hyprAddress = w.address;
            inst.workspaceId = w.workspaceId;
            inst.windowFocused = w.focused;
            inst.windowFullscreen = w.fullscreen;
            inst.tileWidth = w.width;
            inst.tileHeight = w.height;
        } else {
            inst.windowFocused = false;
            inst.windowFullscreen = false;
        }
    }
}

void Backend::onHyprWindowsUpdated() {
    syncHyprInfoIntoInstruments();
    emit instrumentsChanged();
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

    // Smoothly decay channel & master peak meters.
    double sumEnergy = 0.0;
    bool meterChanged = false;
    for (int i = 0; i < m_instruments.size(); ++i) {
        auto &inst = m_instruments[i];
        const double prev = inst.peakLevel;
        if (isInstrumentAudible(i))
            sumEnergy += inst.peakLevel * inst.volume * m_clock.masterVolume;
        inst.peakLevel = inst.peakLevel > 0.005 ? inst.peakLevel * 0.90 : 0.0;
        if (std::abs(inst.peakLevel - prev) > 0.015)
            meterChanged = true;
    }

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
    return s;
}

void Backend::applyUndoSnapshot(const RackUndoSnapshot &snap) {
    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }
    m_clock.bpm = snap.bpm;
    m_clock.swing = snap.swing;
    m_clock.rootNote = snap.rootNote;
    m_clock.scale = snap.scale;
    m_clock.activeBank = snap.activeBank;
    m_clock.chainAB = snap.chainAB;
    m_clock.masterVolume = snap.masterVolume;
    m_sessionName = snap.sessionName;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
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

void Backend::beginGesture() {
    m_inGesture = true;
    m_gesturePushedUndo = false;
}

void Backend::endGesture() {
    m_inGesture = false;
    m_gesturePushedUndo = false;
}

void Backend::undo() {
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.push_back(captureUndo());
    const RackUndoSnapshot prev = m_undoStack.takeLast();
    applyUndoSnapshot(prev);
    emit undoStackChanged();
}

void Backend::redo() {
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.push_back(captureUndo());
    const RackUndoSnapshot next = m_redoStack.takeLast();
    applyUndoSnapshot(next);
    emit undoStackChanged();
}

void Backend::primaryAction() {
    if (m_clock.playing)
        stop();
    else
        start();
}

void Backend::start() {
    if (m_clock.playing)
        return;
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
    if (!m_clock.playing)
        return;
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
    if (std::abs(clamped - m_clock.bpm) < 1e-4)
        return;
    pushUndo();
    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        // Re-anchor seamlessly at current continuous step so instruments never glitch.
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }
    m_clock.bpm = clamped;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::adjustBpm(double delta) {
    setBpm(m_clock.bpm + delta);
}

void Backend::setSwing(double swing) {
    const double clamped = std::clamp(swing, 0.0, 0.75);
    if (std::abs(clamped - m_clock.swing) < 1e-4)
        return;
    pushUndo();
    m_clock.swing = clamped;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::setRootNote(int rootNote) {
    const int norm = ((rootNote % 12) + 12) % 12;
    if (norm == m_clock.rootNote)
        return;
    pushUndo();
    m_clock.rootNote = norm;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::cycleRootNote(int delta) {
    setRootNote(m_clock.rootNote + delta);
}

void Backend::setScale(const QString &scale) {
    const QStringList allowed = RackProtocol::scaleNames();
    const QString chosen = allowed.contains(scale) ? scale : QStringLiteral("minor");
    if (chosen == m_clock.scale)
        return;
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
    const int next = (idx + delta + scales.size()) % scales.size();
    setScale(scales[next]);
}

void Backend::setPatternBank(int bank) {
    const int clamped = std::clamp(bank, 0, 1);
    if (clamped == m_clock.activeBank && !m_clock.chainAB)
        return;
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
    if (m_clock.chainAB == chain)
        return;
    pushUndo();
    m_clock.chainAB = chain;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    emit stateChanged();
}

void Backend::cyclePatternMode() {
    if (!m_clock.chainAB && m_clock.activeBank == 0)
        setPatternBank(1);
    else if (!m_clock.chainAB && m_clock.activeBank == 1)
        setChainAB(true);
    else
        setPatternBank(0);
}

void Backend::setMasterVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_clock.masterVolume) < 1e-4)
        return;
    pushUndo();
    m_clock.masterVolume = clamped;
    ++m_clock.epoch;
    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
}

void Backend::selectInstrument(int index) {
    if (m_instruments.isEmpty()) {
        if (m_selectedInstrument != -1) {
            m_selectedInstrument = -1;
            emit selectedInstrumentChanged();
        }
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(m_instruments.size()) - 1);
    if (clamped == m_selectedInstrument)
        return;
    m_selectedInstrument = clamped;
    emit selectedInstrumentChanged();
}

void Backend::moveInstrumentSelection(int delta) {
    if (m_instruments.isEmpty())
        return;
    const int base = m_selectedInstrument < 0 ? 0 : m_selectedInstrument;
    const int next = (base + delta + m_instruments.size()) % m_instruments.size();
    selectInstrument(next);
}

void Backend::setInstrumentVolume(int index, double volume) {
    if (index < 0 || index >= m_instruments.size())
        return;
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(m_instruments[index].volume - clamped) < 1e-4)
        return;
    m_instruments[index].volume = clamped;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

void Backend::toggleInstrumentMute(int index) {
    if (index < 0 || index >= m_instruments.size())
        return;
    m_instruments[index].muted = !m_instruments[index].muted;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

void Backend::toggleInstrumentSolo(int index) {
    if (index < 0 || index >= m_instruments.size())
        return;
    m_instruments[index].solo = !m_instruments[index].solo;
    setDirty(true);
    pushAllMixStates();
    ++m_mixTick;
    emit mixChanged();
}

double Backend::instrumentPeak(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return 0.0;
    return m_instruments[index].peakLevel;
}

double Backend::instrumentVolume(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return 0.0;
    return m_instruments[index].volume;
}

bool Backend::instrumentMuted(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return false;
    return m_instruments[index].muted;
}

bool Backend::instrumentSolo(int index) const {
    if (index < 0 || index >= m_instruments.size())
        return false;
    return m_instruments[index].solo;
}

void Backend::focusInstrument(int index) {
    if (index < 0 || index >= m_instruments.size())
        return;
    selectInstrument(index);
    const qint64 pid = m_instruments[index].pid;
    if (pid > 0 && m_hyprland->available()) {
        m_hyprland->focusByPid(pid);
        setStatus(tr("Focused %1").arg(m_instruments[index].instanceLabel));
    }
}

void Backend::zoomInstrument(int index) {
    if (index < 0 || index >= m_instruments.size())
        return;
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
    if (launchInstrument(QStringLiteral("808")))
        any = true;
    if (launchInstrument(QStringLiteral("303")))
        any = true;
    if (any)
        setStatus(tr("Launching 808 + 303 into tiles…"));
}

void Backend::newSession() {
    m_clock.bpm = 124.0;
    m_clock.swing = 0.0;
    m_clock.rootNote = 9;
    m_clock.scale = QStringLiteral("minor");
    m_clock.activeBank = 0;
    m_clock.chainAB = false;
    m_clock.masterVolume = 0.85;
    ++m_clock.epoch;
    m_sessionName = tr("Live Session");
    m_filePath.clear();
    m_pendingRestores.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    setDirty(false);
    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit fileChanged();
    emit undoStackChanged();
    emit stateChanged();
}

void Backend::openSessionDialog() {
    m_picker->openFile(tr("Open Rack Session"), m_lastFolder, tr("Rack Session (*.rack)"), "*.rack",
                       [this](const QString &path) {
                           if (path.isEmpty())
                               return;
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
                           if (path.isEmpty())
                               return;
                           QString target = path;
                           if (!target.endsWith(".rack", Qt::CaseInsensitive))
                               target += ".rack";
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
                           if (path.isEmpty())
                               return;
                           QString target = path;
                           if (!target.endsWith(".wav", Qt::CaseInsensitive))
                               target += ".wav";
                           QString err;
                           if (!exportMixdownWav(target, 2, &err))
                               setStatus(tr("Could not export %1: %2").arg(QFileInfo(target).fileName(), err));
                       });
}

QJsonObject Backend::toSessionJson() const {
    QJsonObject root;
    root["format"] = "omarchy-rack";
    root["version"] = 1;
    root["name"] = m_sessionName;
    root["bpm"] = m_clock.bpm;
    root["swing"] = m_clock.swing;
    root["rootNote"] = m_clock.rootNote;
    root["scale"] = m_clock.scale;
    root["activeBank"] = m_clock.activeBank;
    root["chainAB"] = m_clock.chainAB;
    root["masterVolume"] = m_clock.masterVolume;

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
        if (errorOut)
            *errorOut = tr("Not a valid rack session file");
        return false;
    }
    const double bpmVal = obj.value("bpm").toDouble(-1.0);
    if (bpmVal < 40.0 || bpmVal > 240.0) {
        if (errorOut)
            *errorOut = tr("BPM must be between 40 and 240");
        return false;
    }

    const qint64 nowUs = RackProtocol::monotonicNowUs();
    if (m_clock.playing) {
        m_clock.anchorStep = m_clock.continuousStepAt(nowUs);
        m_clock.anchorMonoUs = nowUs;
    }
    m_sessionName = obj.value("name").toString(tr("Live Session"));
    m_clock.bpm = bpmVal;
    m_clock.swing = std::clamp(obj.value("swing").toDouble(0.0), 0.0, 0.75);
    m_clock.rootNote = ((obj.value("rootNote").toInt(9) % 12) + 12) % 12;
    const QString sc = obj.value("scale").toString(QStringLiteral("minor"));
    m_clock.scale = RackProtocol::scaleNames().contains(sc) ? sc : QStringLiteral("minor");
    m_clock.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
    m_clock.chainAB = obj.value("chainAB").toBool(false);
    m_clock.masterVolume = std::clamp(obj.value("masterVolume").toDouble(0.85), 0.0, 1.0);
    ++m_clock.epoch;

    m_pendingRestores.clear();
    QVector<bool> matched(m_instruments.size(), false);
    const QJsonArray arr = obj.value("instruments").toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject io = val.toObject();
        const QString appId = io.value("appId").toString();
        if (appId.isEmpty())
            continue;
        const double vol = std::clamp(io.value("volume").toDouble(0.85), 0.0, 1.0);
        const bool muted = io.value("muted").toBool(false);
        const bool solo = io.value("solo").toBool(false);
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
            if (!stateJson.isEmpty())
                m_hub->pushInstrumentState(m_instruments[matchIdx], stateJson);
        } else if (autoLaunchMissing) {
            PendingRestore pr;
            pr.appId = appId;
            pr.volume = vol;
            pr.muted = muted;
            pr.solo = solo;
            pr.stateJson = stateJson;
            m_pendingRestores.append(pr);
            launchInstrument(appId);
        }
    }

    ++m_revision;
    broadcastClockNow();
    pushAllMixStates();
    emit stateChanged();
    emit instrumentsChanged();
    return true;
}

bool Backend::loadSessionFile(const QString &path, QString *errorOut) {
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
        if (errorOut)
            *errorOut = file.errorString();
        return false;
    }

    const QByteArray bytes = QJsonDocument(toSessionJson()).toJson(QJsonDocument::Indented);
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

bool Backend::mixWavFiles(const QStringList &stemPaths, const QString &outputPath,
                          double masterGain, QString *errorOut) {
    if (stemPaths.isEmpty()) {
        if (errorOut)
            *errorOut = tr("No rendered stems to mix");
        return false;
    }

    QVector<float> mix;
    int targetSampleRate = 44100;

    for (const QString &stem : stemPaths) {
        QVector<float> samples;
        int sr = 44100;
        if (!readStereo16Wav(stem, samples, sr)) {
            if (errorOut)
                *errorOut = tr("Could not read rendered stem %1").arg(QFileInfo(stem).fileName());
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
        // Transparent soft-clipper preserves transients while preventing digital overs.
        mix[i] = std::abs(v) > 0.85f ? std::tanh(v) : v;
    }

    return writeStereo16WavAtomic(outputPath, mix, targetSampleRate, errorOut);
}

bool Backend::exportMixdownWav(const QString &path, int bars, QString *errorOut) {
    if (m_instruments.isEmpty()) {
        if (errorOut)
            *errorOut = tr("Connect at least one instrument to export a mixdown WAV");
        return false;
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        if (errorOut)
            *errorOut = tr("Could not create temporary directory for stems");
        return false;
    }

    QStringList stemPaths;
    const int numBars = std::clamp(bars, 1, 16);
    for (int i = 0; i < m_instruments.size(); ++i) {
        if (!isInstrumentAudible(i) || !m_instruments[i].supportsRender)
            continue;
        const QString stemPath = tempDir.filePath(QString("stem_%1.wav").arg(i));
        if (m_hub->renderInstrumentWav(m_instruments[i], stemPath, numBars, m_clock,
                                       m_instruments[i].volume)) {
            stemPaths.append(stemPath);
        }
    }

    if (stemPaths.isEmpty()) {
        if (errorOut)
            *errorOut = tr("No audible connected instruments could render audio");
        return false;
    }

    if (!mixWavFiles(stemPaths, path, m_clock.masterVolume, errorOut))
        return false;

    m_lastFolder = QFileInfo(path).absolutePath();
    setStatus(tr("Exported mixdown %1").arg(QFileInfo(path).fileName()));
    return true;
}

void Backend::injectMockInstrument(const ConnectedInstrument &inst) {
    onInstrumentRegistered(inst);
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
