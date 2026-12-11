#pragma once

#include "rackprotocol.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QString>
#include <QVector>

struct ConnectedInstrument {
    QString busName;
    QString objectPath = QString::fromLatin1(RackProtocol::kInstrumentPath);
    QString appId;
    QString displayName;
    QString instanceLabel;
    QString kind;        // "drums", "bass", "synth", "keys", "fx"
    QString accentColor; // e.g. "#FB8C00"
    qint64 pid = 0;
    QString preset;
    double volume = 0.85;
    bool muted = false;
    bool solo = false;
    int activeBank = 0;
    bool chainAB = false;
    double peakLevel = 0.0;
    bool supportsRender = true;
    QString filePath;

    // Shared-memory FX bus routing (Bus A = Tape Delay, Bus B = Chorus).
    int shmSlot = -1;
    int routeMode = 0; // 0=MAIN, 1=TAPE, 2=CHORUS, 3=BOTH
    double sendTape = 0.0;
    double sendChorus = 0.0;

    // Populated by HyprlandBridge when running under Hyprland.
    QString hyprAddress;
    int workspaceId = -1;
    bool windowFocused = false;
    bool windowFullscreen = false;
    int tileWidth = 0;
    int tileHeight = 0;
};

class RackHub : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.omarchy.Rack.Hub")

public:
    explicit RackHub(bool enableDBus = true, QObject *parent = nullptr);
    ~RackHub() override;

    bool dbusActive() const { return m_dbusActive; }
    QString dbusError() const { return m_dbusError; }

    void broadcastClock(const RackProtocol::ClockState &state);
    void sendMixToInstrument(const ConnectedInstrument &inst, double rackGain);
    void sendBusRoutingToInstrument(const ConnectedInstrument &inst, double sendRackGain);
    QString fetchInstrumentState(const ConnectedInstrument &inst) const;
    bool pushInstrumentState(const ConnectedInstrument &inst, const QString &stateJson) const;
    bool renderInstrumentWav(const ConnectedInstrument &inst, const QString &wavPath, int bars,
                             const RackProtocol::ClockState &clock, double effectiveGain) const;

public slots:
    // D-Bus methods called by instruments.
    QString registerInstrument(const QString &infoJson);
    void unregisterInstrument(const QString &busName);
    void reportTelemetry(const QString &busName, double peakLevel, const QString &preset,
                         int activeBank, bool chainAB);
    void requestTransport(const QString &actionJson);

signals:
    // D-Bus broadcast signals received by all instruments.
    void clockChanged(const QString &clockStateJson);
    void mixChanged(const QString &mixStateJson);

    // Internal C++ signals forwarded to Backend.
    void instrumentRegistered(const ConnectedInstrument &inst);
    void instrumentUnregistered(const QString &busName);
    void telemetryReceived(const QString &busName, double peakLevel, const QString &preset,
                           int activeBank, bool chainAB);
    void transportRequested(const QJsonObject &action);

private:
    bool m_enableDBus = true;
    bool m_dbusActive = false;
    QString m_dbusError;
    RackProtocol::ClockState m_lastClock;
    QDBusServiceWatcher *m_watcher = nullptr;
};
