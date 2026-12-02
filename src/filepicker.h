#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

// Abstract file picker behind xdg-desktop-portal so tests can inject a fake.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    using Callback = std::function<void(const QString &path, const QString &error)>;

    virtual void openFile(const QString &title, const QString &filterName,
                          const QStringList &patterns, const QString &startDir,
                          Callback callback) = 0;

    virtual void openFolder(const QString &title, const QString &startDir,
                            Callback callback) = 0;

    virtual void saveFile(const QString &title, const QString &suggestedName,
                          const QString &startDir, Callback callback) = 0;
};
