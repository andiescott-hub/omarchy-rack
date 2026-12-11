// PortalFilePicker follows Omacut (MIT, David Heinemeier Hansson).
#pragma once

#include "filepicker.h"

#include <QVariantMap>

class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void openFile(const QString &title, const QString &currentFolder, const QString &filterName,
                  const QString &globPattern, Callback onChosen) override;
    void saveFile(const QString &title, const QString &currentFolder, const QString &currentName,
                  const QString &filterName, const QString &globPattern, Callback onChosen) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

private:
    void callPortal(const QString &method, const QString &title, QVariantMap options, Callback onChosen);

    QString m_activeRequestPath;
    Callback m_callback;
    uint m_tokenCounter = 0;
};
