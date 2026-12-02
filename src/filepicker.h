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
    using MultiCallback = std::function<void(const QStringList &paths, const QString &error)>;

    virtual void openFile(const QString &title, const QString &filterName,
                          const QStringList &patterns, const QString &startDir,
                          Callback callback) = 0;

    virtual void openFiles(const QString &title, const QString &filterName,
                           const QStringList &patterns, const QString &startDir,
                           MultiCallback callback) {
        openFile(title, filterName, patterns, startDir,
                 [cb = std::move(callback)](const QString &path, const QString &error) {
                     cb(path.isEmpty() ? QStringList{} : QStringList{path}, error);
                 });
    }

    virtual void openFolder(const QString &title, const QString &startDir,
                            Callback callback) = 0;

    virtual void saveFile(const QString &title, const QString &suggestedName,
                          const QString &startDir, Callback callback) = 0;
};
