#include "rackhub.h"

#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

RackHub::RackHub(bool enableDBus, QObject *parent)
    : QObject(parent), m_enableDBus(enableDBus) {
    if (!m_enableDBus)
        return;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_dbusError = tr("Session D-Bus is unavailable. Auto-connect sync is disabled.");
        return;
    }

    if (!bus.registerService(QString::fromLatin1(RackProtocol::kService))) {
        m_dbusError = tr("Another rack instance is already owning %1.")
                          .arg(QString::fromLatin1(RackProtocol::kService));
        return;
    }

    if (!bus.registerObject(QString::fromLatin1(RackProtocol::kHubPath), this,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)) {
        m_dbusError = tr("Could not register D-Bus object at %1.")
                          .arg(QString::fromLatin1(RackProtocol::kHubPath));
        bus.unregisterService(QString::fromLatin1(RackProtocol::kService));
        return;
    }

    m_watcher = new QDBusServiceWatcher(this);
    m_watcher->setConnection(bus);
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
        m_watcher->removeWatchedService(service);
        emit instrumentUnregistered(service);
    });

    m_dbusActive = true;
}

RackHub::~RackHub() {
    if (m_dbusActive) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(QString::fromLatin1(RackProtocol::kHubPath));
        bus.unregisterService(QString::fromLatin1(RackProtocol::kService));
    }
}

void RackHub::broadcastClock(const RackProtocol::ClockState &state) {
    m_lastClock = state;
    if (!m_dbusActive)
        return;
    emit clockChanged(state.toJsonString());
}

void RackHub::sendMixToInstrument(const ConnectedInstrument &inst, double rackGain) {
    if (!m_dbusActive || inst.busName.isEmpty() || inst.busName.startsWith("mock:"))
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        inst.busName, inst.objectPath, QString::fromLatin1(RackProtocol::kInstrumentInterface),
        QStringLiteral("applyMix"));
    msg << inst.volume << inst.muted << inst.solo << rackGain;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void RackHub::sendBusRoutingToInstrument(const ConnectedInstrument &inst, double sendRackGain) {
    if (!m_dbusActive || inst.busName.isEmpty() || inst.busName.startsWith("mock:"))
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        inst.busName, inst.objectPath, QString::fromLatin1(RackProtocol::kInstrumentInterface),
        QStringLiteral("applyBusRouting"));
    msg << inst.shmSlot << inst.routeMode << inst.sendTape << inst.sendChorus << sendRackGain;
    QDBusConnection::sessionBus().asyncCall(msg);
}

QString RackHub::fetchInstrumentState(const ConnectedInstrument &inst) const {
    if (!m_dbusActive || inst.busName.isEmpty() || inst.busName.startsWith("mock:"))
        return {};
    QDBusInterface iface(inst.busName, inst.objectPath,
                         QString::fromLatin1(RackProtocol::kInstrumentInterface),
                         QDBusConnection::sessionBus());
    if (!iface.isValid())
        return {};
    QDBusReply<QString> reply = iface.call(QStringLiteral("getStateJson"));
    return reply.isValid() ? reply.value() : QString();
}

bool RackHub::pushInstrumentState(const ConnectedInstrument &inst, const QString &stateJson) const {
    if (!m_dbusActive || inst.busName.isEmpty() || inst.busName.startsWith("mock:"))
        return false;
    QDBusInterface iface(inst.busName, inst.objectPath,
                         QString::fromLatin1(RackProtocol::kInstrumentInterface),
                         QDBusConnection::sessionBus());
    if (!iface.isValid())
        return false;
    QDBusReply<bool> reply = iface.call(QStringLiteral("applyStateJson"), stateJson);
    return reply.isValid() && reply.value();
}

bool RackHub::renderInstrumentWav(const ConnectedInstrument &inst, const QString &wavPath, int bars,
                                  const RackProtocol::ClockState &clock, double effectiveGain) const {
    if (!m_dbusActive || inst.busName.isEmpty() || inst.busName.startsWith("mock:"))
        return false;
    QDBusInterface iface(inst.busName, inst.objectPath,
                         QString::fromLatin1(RackProtocol::kInstrumentInterface),
                         QDBusConnection::sessionBus());
    if (!iface.isValid())
        return false;
    iface.setTimeout(15000);
    QDBusReply<bool> reply = iface.call(QStringLiteral("renderOfflineWav"), wavPath, bars,
                                        clock.bpm, clock.swing, clock.activeBank, clock.chainAB,
                                        effectiveGain);
    return reply.isValid() && reply.value();
}

QString RackHub::registerInstrument(const QString &infoJson) {
    const QJsonDocument doc = QJsonDocument::fromJson(infoJson.toUtf8());
    if (!doc.isObject())
        return m_lastClock.toJsonString();

    const QJsonObject obj = doc.object();
    ConnectedInstrument inst;
    inst.busName = obj.value("busName").toString();
    if (inst.busName.isEmpty() && calledFromDBus())
        inst.busName = message().service();
    if (inst.busName.isEmpty())
        return m_lastClock.toJsonString();

    inst.objectPath = obj.value("objectPath").toString(QString::fromLatin1(RackProtocol::kInstrumentPath));
    inst.appId = obj.value("appId").toString(QStringLiteral("instrument"));
    inst.displayName = obj.value("displayName").toString(inst.appId.toUpper());
    inst.kind = obj.value("kind").toString(QStringLiteral("synth"));
    inst.accentColor = obj.value("accentColor").toString(QStringLiteral("#FFD60A"));
    inst.pid = static_cast<qint64>(obj.value("pid").toDouble(0));
    inst.preset = obj.value("preset").toString();
    inst.volume = std::clamp(obj.value("volume").toDouble(0.85), 0.0, 1.0);
    inst.muted = obj.value("muted").toBool(false);
    inst.solo = obj.value("solo").toBool(false);
    inst.activeBank = std::clamp(obj.value("activeBank").toInt(0), 0, 1);
    inst.chainAB = obj.value("chainAB").toBool(false);
    inst.supportsRender = obj.value("supportsRender").toBool(true);
    inst.filePath = obj.value("filePath").toString();

    if (m_watcher && !inst.busName.startsWith("mock:"))
        m_watcher->addWatchedService(inst.busName);

    emit instrumentRegistered(inst);
    return m_lastClock.toJsonString();
}

void RackHub::unregisterInstrument(const QString &busName) {
    QString target = busName;
    if (target.isEmpty() && calledFromDBus())
        target = message().service();
    if (target.isEmpty())
        return;
    if (m_watcher)
        m_watcher->removeWatchedService(target);
    emit instrumentUnregistered(target);
}

void RackHub::reportTelemetry(const QString &busName, double peakLevel, const QString &preset,
                              int activeBank, bool chainAB) {
    QString target = busName;
    if (target.isEmpty() && calledFromDBus())
        target = message().service();
    if (target.isEmpty())
        return;
    emit telemetryReceived(target, std::clamp(peakLevel, 0.0, 1.0), preset, activeBank, chainAB);
}

void RackHub::requestTransport(const QString &actionJson) {
    const QJsonDocument doc = QJsonDocument::fromJson(actionJson.toUtf8());
    if (!doc.isObject())
        return;
    QJsonObject obj = doc.object();
    if (!obj.contains("busName") && calledFromDBus())
        obj["busName"] = message().service();
    emit transportRequested(obj);
}
