// PortalFilePicker follows Omacut (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QUrl>

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {}

static QByteArray nullTerminatedFilePath(const QString &path) {
    QByteArray bytes = QFile::encodeName(path);
    bytes.append('\0');
    return bytes;
}

void PortalFilePicker::openFile(const QString &title, const QString &currentFolder, const QString &filterName,
                                const QString &globPattern, Callback onChosen) {
    QVariantMap options;
    if (!currentFolder.isEmpty())
        options.insert("current_folder", nullTerminatedFilePath(currentFolder));
    Q_UNUSED(filterName)
    Q_UNUSED(globPattern)
    callPortal("OpenFile", title, options, std::move(onChosen));
}

void PortalFilePicker::saveFile(const QString &title, const QString &currentFolder, const QString &currentName,
                                const QString &filterName, const QString &globPattern, Callback onChosen) {
    QVariantMap options;
    if (!currentFolder.isEmpty())
        options.insert("current_folder", nullTerminatedFilePath(currentFolder));
    if (!currentName.isEmpty())
        options.insert("current_name", currentName);
    Q_UNUSED(filterName)
    Q_UNUSED(globPattern)
    callPortal("SaveFile", title, options, std::move(onChosen));
}

void PortalFilePicker::callPortal(const QString &method, const QString &title, QVariantMap options, Callback onChosen) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (onChosen)
            onChosen(QString());
        return;
    }

    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath, "org.freedesktop.portal.Request",
                       "Response", this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    const QString token = QString("omarchy_808_%1").arg(++m_tokenCounter);
    options.insert("handle_token", token);
    options.insert("modal", true);

    QString sender = bus.baseService();
    sender.remove(0, 1);
    sender.replace('.', '_');
    m_activeRequestPath = QString("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    m_callback = std::move(onChosen);

    bus.connect("org.freedesktop.portal.Desktop", m_activeRequestPath, "org.freedesktop.portal.Request", "Response",
                this, SLOT(onPortalResponse(uint,QVariantMap)));

    QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
                                                      "/org/freedesktop/portal/desktop",
                                                      "org.freedesktop.portal.FileChooser", method);
    msg << QString() << title << options;
    auto pending = bus.asyncCall(msg);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            auto cb = std::move(m_callback);
            m_activeRequestPath.clear();
            if (cb)
                cb(QString());
        }
    });
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath, "org.freedesktop.portal.Request",
                       "Response", this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    auto cb = std::move(m_callback);
    if (!cb)
        return;

    if (response == 0) {
        const QStringList uris = results.value("uris").toStringList();
        if (!uris.isEmpty()) {
            const QUrl url(uris.first());
            cb(url.isLocalFile() ? url.toLocalFile() : uris.first());
            return;
        }
    }
    cb(QString());
}
