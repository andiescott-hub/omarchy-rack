#pragma once

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

struct HyprWindowInfo {
    QString address;
    qint64 pid = 0;
    int workspaceId = -1;
    bool focused = false;
    bool fullscreen = false;
    int width = 0;
    int height = 0;
};

// Queries Hyprland via `hyprctl` asynchronously so `rack` knows which tiled
// instrument windows are focused, their live dimensions, and can focus/zoom
// tiles on click without blocking the UI thread.
class HyprlandBridge : public QObject {
    Q_OBJECT

public:
    explicit HyprlandBridge(const QString &hyprctlPath = {}, QObject *parent = nullptr);
    ~HyprlandBridge() override;

    bool available() const { return !m_hyprctl.isEmpty(); }
    QHash<qint64, HyprWindowInfo> windowsByPid() const { return m_windowsByPid; }

    void focusByPid(qint64 pid);
    void toggleFullscreenByPid(qint64 pid);
    void refreshNow();

signals:
    void windowsUpdated();

private:
    QString m_hyprctl;
    QProcess m_pollProcess;
    QTimer m_pollTimer;
    QTimer m_pollTimeout;
    QHash<qint64, HyprWindowInfo> m_windowsByPid;
};
