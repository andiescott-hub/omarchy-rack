#pragma once

#include "rackprotocol.h"

#include <QDBusServiceWatcher>
#include <QObject>
#include <QString>
#include <functional>

struct RackInstrumentIdentity {
    QString appId;
    QString displayName;
    QString kind;        // "drums", "bass", "synth"
    QString accentColor; // e.g. "#FB8C00"
    double initialVolume = 0.85;
    QString initialPreset;
    int initialBank = 0;
    bool initialChainAB = false;
    bool supportsRender = true;
};

// Reusable D-Bus client that automatically discovers `org.omarchy.Rack`,
// registers this instrument, receives monotonic clock & mixer updates, reports
// throttled telemetry, and handles session state & offline stem rendering.
class RackClient : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.omarchy.Rack.Instrument")

public:
    using StateGetter = std::function<QString()>;
    using StateApplier = std::function<bool(const QString &)>;
    using PresetLoader = std::function<void(const QString &)>;
    using StemRenderer = std::function<bool(const QString &wavPath, int bars, double bpm, double swing,
                                            int activeBank, bool chainAB, double gain)>;

    explicit RackClient(const RackInstrumentIdentity &identity, bool enableDBus = true,
                        QObject *parent = nullptr);
    ~RackClient() override;

    bool linked() const { return m_linked; }
    bool syncEnabled() const { return m_syncEnabled; }
    void setSyncEnabled(bool enabled);

    void setStateCallbacks(StateGetter getter, StateApplier applier, PresetLoader presetLoader,
                           StemRenderer stemRenderer);

    void reportTelemetry(double peakLevel, const QString &preset, int activeBank, bool chainAB,
                         bool force = false);

    // Forward local user actions up to the master rack hub when linked.
    void requestTogglePlay();
    void requestPlay();
    void requestStop();
    void requestSetBpm(double bpm);
    void requestSetSwing(double swing);
    void requestSetBank(int bank, bool chainAB);
    void requestSetChannelVolume(double volume);
    void requestSetChannelMute(bool muted);
    void requestSetChannelSolo(bool solo);

public slots:
    // D-Bus methods invoked by `rack` on this instrument.
    void applyMix(double channelVolume, bool muted, bool solo, double rackGain);
    void applyBusRouting(int shmSlot, int routeMode, double sendTape, double sendChorus, double sendRackGain);
    void loadPresetByName(const QString &preset);
    QString getStateJson();
    bool applyStateJson(const QString &stateJson);
    bool renderOfflineWav(const QString &wavPath, int bars, double bpm, double swing,
                          int activeBank, bool chainAB, double gain);

private slots:
    void onHubClockChanged(const QString &clockStateJson);
    void onHubAppeared();
    void onHubDisappeared();

signals:
    void linkStateChanged(bool linked);
    void syncEnabledChanged(bool enabled);
    void clockReceived(const RackProtocol::ClockState &clock);
    void mixReceived(double channelVolume, bool muted, bool solo, double rackGain);
    void busRoutingReceived(int shmSlot, int routeMode, double sendTape, double sendChorus, double sendRackGain);

private:
    void tryRegisterWithHub();
    void unregisterFromHub();
    void sendTransportAction(const QJsonObject &obj);

    RackInstrumentIdentity m_identity;
    bool m_enableDBus = true;
    bool m_dbusReady = false;
    bool m_linked = false;
    bool m_syncEnabled = true;
    QString m_busName;
    QDBusServiceWatcher *m_watcher = nullptr;

    qint64 m_lastTelemetryUs = 0;
    QString m_lastPreset;
    int m_lastBank = -1;
    bool m_lastChainAB = false;
    double m_lastPeak = 0.0;

    StateGetter m_stateGetter;
    StateApplier m_stateApplier;
    PresetLoader m_presetLoader;
    StemRenderer m_stemRenderer;
};
