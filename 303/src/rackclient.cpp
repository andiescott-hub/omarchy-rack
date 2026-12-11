#include "rackclient.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

RackClient::RackClient(const RackInstrumentIdentity &identity, bool enableDBus, QObject *parent)
    : QObject(parent), m_identity(identity), m_enableDBus(enableDBus) {
    if (!m_enableDBus)
        return;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    m_busName = bus.baseService();
    if (!bus.registerObject(QString::fromLatin1(RackProtocol::kInstrumentPath), this,
                            QDBusConnection::ExportAllSlots)) {
        return;
    }

    bus.connect(QString::fromLatin1(RackProtocol::kService),
                QString::fromLatin1(RackProtocol::kHubPath),
                QString::fromLatin1(RackProtocol::kHubInterface),
                QStringLiteral("clockChanged"),
                this, SLOT(onHubClockChanged(QString)));

    m_watcher = new QDBusServiceWatcher(QString::fromLatin1(RackProtocol::kService),
                                        bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, &RackClient::onHubAppeared);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &RackClient::onHubDisappeared);

    m_dbusReady = true;

    if (bus.interface() && bus.interface()->isServiceRegistered(QString::fromLatin1(RackProtocol::kService)))
        tryRegisterWithHub();
}

RackClient::~RackClient() {
    unregisterFromHub();
    if (m_dbusReady) {
        QDBusConnection::sessionBus().unregisterObject(QString::fromLatin1(RackProtocol::kInstrumentPath));
    }
}

void RackClient::setSyncEnabled(bool enabled) {
    if (m_syncEnabled == enabled)
        return;
    m_syncEnabled = enabled;
    emit syncEnabledChanged(m_syncEnabled);
    if (!m_syncEnabled) {
        unregisterFromHub();
    } else if (m_dbusReady) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.interface() && bus.interface()->isServiceRegistered(QString::fromLatin1(RackProtocol::kService)))
            tryRegisterWithHub();
    }
}

void RackClient::setStateCallbacks(StateGetter getter, StateApplier applier,
                                   PresetLoader presetLoader, StemRenderer stemRenderer) {
    m_stateGetter = std::move(getter);
    m_stateApplier = std::move(applier);
    m_presetLoader = std::move(presetLoader);
    m_stemRenderer = std::move(stemRenderer);
}

void RackClient::onHubAppeared() {
    if (m_syncEnabled)
        tryRegisterWithHub();
}

void RackClient::onHubDisappeared() {
    if (!m_linked)
        return;
    m_linked = false;
    emit mixReceived(m_identity.initialVolume, false, false, 1.0);
    emit busRoutingReceived(-1, 0, 0.0, 0.0, 1.0);
    emit linkStateChanged(false);
}

void RackClient::tryRegisterWithHub() {
    if (!m_dbusReady || !m_syncEnabled)
        return;

    QJsonObject info;
    info["busName"] = m_busName;
    info["objectPath"] = QString::fromLatin1(RackProtocol::kInstrumentPath);
    info["appId"] = m_identity.appId;
    info["displayName"] = m_identity.displayName;
    info["kind"] = m_identity.kind;
    info["accentColor"] = m_identity.accentColor;
    info["pid"] = static_cast<double>(QCoreApplication::applicationPid());
    info["preset"] = m_lastPreset.isEmpty() ? m_identity.initialPreset : m_lastPreset;
    info["volume"] = m_identity.initialVolume;
    info["muted"] = false;
    info["solo"] = false;
    info["activeBank"] = m_lastBank >= 0 ? m_lastBank : m_identity.initialBank;
    info["chainAB"] = m_lastChainAB;
    info["supportsRender"] = m_identity.supportsRender;

    QDBusInterface hub(QString::fromLatin1(RackProtocol::kService),
                       QString::fromLatin1(RackProtocol::kHubPath),
                       QString::fromLatin1(RackProtocol::kHubInterface),
                       QDBusConnection::sessionBus());
    if (!hub.isValid())
        return;

    const QString payload = QString::fromUtf8(QJsonDocument(info).toJson(QJsonDocument::Compact));
    QDBusReply<QString> reply = hub.call(QStringLiteral("registerInstrument"), payload);
    if (!reply.isValid())
        return;

    if (!m_linked) {
        m_linked = true;
        emit linkStateChanged(true);
    }

    RackProtocol::ClockState clock;
    if (RackProtocol::ClockState::fromJsonString(reply.value(), clock))
        emit clockReceived(clock);
}

void RackClient::unregisterFromHub() {
    if (!m_linked || !m_dbusReady)
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(RackProtocol::kService),
        QString::fromLatin1(RackProtocol::kHubPath),
        QString::fromLatin1(RackProtocol::kHubInterface),
        QStringLiteral("unregisterInstrument"));
    msg << m_busName;
    QDBusConnection::sessionBus().asyncCall(msg);

    m_linked = false;
    emit mixReceived(m_identity.initialVolume, false, false, 1.0);
    emit busRoutingReceived(-1, 0, 0.0, 0.0, 1.0);
    emit linkStateChanged(false);
}

void RackClient::reportTelemetry(double peakLevel, const QString &preset, int activeBank,
                                 bool chainAB, bool force) {
    const bool metaChanged = force || (preset != m_lastPreset) || (activeBank != m_lastBank) ||
                             (chainAB != m_lastChainAB);
    m_lastPreset = preset;
    m_lastBank = activeBank;
    m_lastChainAB = chainAB;

    if (!m_linked || !m_dbusReady)
        return;

    const qint64 nowUs = RackProtocol::monotonicNowUs();
    const bool peakActive = (peakLevel > 0.01 || m_lastPeak > 0.01);
    if (!metaChanged && (!peakActive || (nowUs - m_lastTelemetryUs) < 45000))
        return;

    m_lastTelemetryUs = nowUs;
    m_lastPeak = peakLevel;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(RackProtocol::kService),
        QString::fromLatin1(RackProtocol::kHubPath),
        QString::fromLatin1(RackProtocol::kHubInterface),
        QStringLiteral("reportTelemetry"));
    msg << m_busName << peakLevel << preset << activeBank << chainAB;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void RackClient::sendTransportAction(const QJsonObject &obj) {
    if (!m_linked || !m_dbusReady)
        return;
    QJsonObject payload = obj;
    payload["busName"] = m_busName;
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(RackProtocol::kService),
        QString::fromLatin1(RackProtocol::kHubPath),
        QString::fromLatin1(RackProtocol::kHubInterface),
        QStringLiteral("requestTransport"));
    msg << QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact));
    QDBusConnection::sessionBus().asyncCall(msg);
}

void RackClient::requestTogglePlay() { sendTransportAction({{"op", "toggle"}}); }
void RackClient::requestPlay() { sendTransportAction({{"op", "play"}}); }
void RackClient::requestStop() { sendTransportAction({{"op", "stop"}}); }
void RackClient::requestSetBpm(double bpm) { sendTransportAction({{"op", "setBpm"}, {"bpm", bpm}}); }
void RackClient::requestSetSwing(double swing) { sendTransportAction({{"op", "setSwing"}, {"swing", swing}}); }
void RackClient::requestSetBank(int bank, bool chainAB) {
    sendTransportAction({{"op", "setBank"}, {"bank", bank}, {"chainAB", chainAB}});
}
void RackClient::requestSetChannelVolume(double volume) {
    m_identity.initialVolume = volume;
    sendTransportAction({{"op", "setChannelVolume"}, {"volume", volume}});
}
void RackClient::requestSetChannelMute(bool muted) {
    sendTransportAction({{"op", "setChannelMute"}, {"muted", muted}});
}
void RackClient::requestSetChannelSolo(bool solo) {
    sendTransportAction({{"op", "setChannelSolo"}, {"solo", solo}});
}

void RackClient::onHubClockChanged(const QString &clockStateJson) {
    if (!m_syncEnabled)
        return;
    if (!m_linked) {
        tryRegisterWithHub();
        return;
    }
    RackProtocol::ClockState clock;
    if (RackProtocol::ClockState::fromJsonString(clockStateJson, clock))
        emit clockReceived(clock);
}

void RackClient::applyMix(double channelVolume, bool muted, bool solo, double rackGain) {
    m_identity.initialVolume = channelVolume;
    emit mixReceived(channelVolume, muted, solo, rackGain);
}

void RackClient::applyBusRouting(int shmSlot, int routeMode, double sendTape, double sendChorus,
                                 double sendRackGain) {
    emit busRoutingReceived(shmSlot, routeMode, sendTape, sendChorus, sendRackGain);
}

void RackClient::loadPresetByName(const QString &preset) {
    if (m_presetLoader)
        m_presetLoader(preset);
}

QString RackClient::getStateJson() {
    return m_stateGetter ? m_stateGetter() : QString();
}

bool RackClient::applyStateJson(const QString &stateJson) {
    return m_stateApplier ? m_stateApplier(stateJson) : false;
}

bool RackClient::renderOfflineWav(const QString &wavPath, int bars, double bpm, double swing,
                                  int activeBank, bool chainAB, double gain) {
    return m_stemRenderer ? m_stemRenderer(wavPath, bars, bpm, swing, activeBank, chainAB, gain) : false;
}
