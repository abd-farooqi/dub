#pragma once

#include "filepicker.h"

#include <QDBusObjectPath>
#include <QVariantMap>

// Opens native file dialogs through org.freedesktop.portal.FileChooser over D-Bus.
// Pattern follows Omacut's portal file picker (MIT, David Heinemeier Hansson).
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void openFile(const QString &title, const QString &filterName,
                  const QStringList &patterns, const QString &startDir,
                  Callback callback) override;

    void openFiles(const QString &title, const QString &filterName,
                   const QStringList &patterns, const QString &startDir,
                   MultiCallback callback) override;

    void openFolder(const QString &title, const QString &startDir,
                    Callback callback) override;

    void saveFile(const QString &title, const QString &suggestedName,
                  const QString &startDir, Callback callback) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

private:
    void startRequest(const QString &method, const QString &title,
                      const QVariantMap &options, Callback callback,
                      MultiCallback multiCallback = nullptr);

    QString m_activeRequestPath;
    Callback m_pendingCallback;
    MultiCallback m_pendingMultiCallback;
    int m_tokenCounter = 0;
};
