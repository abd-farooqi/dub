#pragma once

#include <QObject>
#include <QVariantList>

class FilePicker;

// Persists saved audio bookmarks (file + favorite start timestamp) and a pinned
// media folder for quick one-click reuse across sessions.
class AudioLibrary : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY changed)
    Q_PROPERTY(QString pinnedFolder READ pinnedFolder NOTIFY changed)
    Q_PROPERTY(QVariantList folderItems READ folderItems NOTIFY changed)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY changed)

public:
    explicit AudioLibrary(FilePicker *picker = nullptr, const QString &storagePath = {}, QObject *parent = nullptr);

    QVariantList bookmarks() const { return m_bookmarks; }
    QString pinnedFolder() const { return m_pinnedFolder; }
    QVariantList folderItems() const;
    QString filterText() const { return m_filterText; }
    void setFilterText(const QString &text);

    Q_INVOKABLE void addBookmark(const QString &label, const QString &path, double startSeconds, double durationSeconds);
    Q_INVOKABLE void removeBookmark(const QString &id);
    Q_INVOKABLE void pickPinnedFolder();
    Q_INVOKABLE void setPinnedFolder(const QString &dirPath);
    Q_INVOKABLE void refreshFolder();

signals:
    void changed();

private:
    void load();
    void save() const;

    FilePicker *m_picker = nullptr;
    QString m_storagePath;
    QVariantList m_bookmarks;
    QString m_pinnedFolder;
    QVariantList m_allFolderItems;
    QString m_filterText;
};
