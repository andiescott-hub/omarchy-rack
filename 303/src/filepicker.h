// FilePicker abstraction follows Omacut (MIT, David Heinemeier Hansson).
#pragma once

#include <QObject>
#include <QString>
#include <functional>

class FilePicker : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(const QString &path)>;

    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openFile(const QString &title, const QString &currentFolder, const QString &filterName,
                          const QString &globPattern, Callback onChosen) = 0;
    virtual void saveFile(const QString &title, const QString &currentFolder, const QString &currentName,
                          const QString &filterName, const QString &globPattern, Callback onChosen) = 0;
};
