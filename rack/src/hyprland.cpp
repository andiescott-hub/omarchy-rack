#include "hyprland.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

HyprlandBridge::HyprlandBridge(const QString &hyprctlPath, QObject *parent)
    : QObject(parent) {
    if (!hyprctlPath.isEmpty()) {
        m_hyprctl = hyprctlPath;
    } else if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        m_hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    }

    m_pollTimeout.setSingleShot(true);
    m_pollTimeout.setInterval(500);
    connect(&m_pollTimeout, &QTimer::timeout, &m_pollProcess, &QProcess::kill);
    connect(&m_pollProcess, &QProcess::errorOccurred, this, [this] { m_pollTimeout.stop(); });
    connect(&m_pollProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_pollTimeout.stop();
        if (code != 0 || status != QProcess::NormalExit)
            return;

        const QJsonDocument doc = QJsonDocument::fromJson(m_pollProcess.readAllStandardOutput());
        if (!doc.isArray())
            return;

        QHash<qint64, HyprWindowInfo> next;
        const QJsonArray clients = doc.array();
        for (const QJsonValue &val : clients) {
            const QJsonObject c = val.toObject();
            const qint64 pid = static_cast<qint64>(c.value("pid").toDouble(0));
            if (pid <= 0)
                continue;
            HyprWindowInfo info;
            info.address = c.value("address").toString();
            info.pid = pid;
            info.workspaceId = c.value("workspace").toObject().value("id").toInt(-1);
            info.focused = c.value("focusHistoryID").toInt(99) == 0;
            info.fullscreen = c.value("fullscreen").toInt(0) > 0;
            const QJsonArray sizeArr = c.value("size").toArray();
            if (sizeArr.size() >= 2) {
                info.width = sizeArr[0].toInt(0);
                info.height = sizeArr[1].toInt(0);
            }
            next.insert(pid, info);
        }

        m_windowsByPid = next;
        emit windowsUpdated();
    });

    m_pollTimer.setInterval(650);
    connect(&m_pollTimer, &QTimer::timeout, this, &HyprlandBridge::refreshNow);

    if (!m_hyprctl.isEmpty()) {
        m_pollTimer.start();
        refreshNow();
    }
}

HyprlandBridge::~HyprlandBridge() {
    m_pollTimer.stop();
    if (m_pollProcess.state() != QProcess::NotRunning) {
        m_pollProcess.kill();
        m_pollProcess.waitForFinished(500);
    }
}

void HyprlandBridge::refreshNow() {
    if (m_hyprctl.isEmpty() || m_pollProcess.state() != QProcess::NotRunning)
        return;
    m_pollProcess.start(m_hyprctl, {"-j", "clients"});
    m_pollTimeout.start();
}

void HyprlandBridge::focusByPid(qint64 pid) {
    if (m_hyprctl.isEmpty() || pid <= 0)
        return;
    QProcess::startDetached(m_hyprctl, {"dispatch", "focuswindow", QString("pid:%1").arg(pid)});
}

void HyprlandBridge::toggleFullscreenByPid(qint64 pid) {
    if (m_hyprctl.isEmpty() || pid <= 0)
        return;
    // Hyprland `fullscreen 1` maximizes the window while preserving the top bar and gaps.
    QProcess::startDetached(m_hyprctl, {
        "--batch",
        QString("dispatch focuswindow pid:%1 ; dispatch fullscreen 1").arg(pid)
    });
}
