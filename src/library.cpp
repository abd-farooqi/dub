#include "library.h"
#include "filepicker.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {

bool isSupportedAudioSource(const QString &suffix) {
    static const QStringList exts{
        "mp3", "m4a", "wav", "flac", "ogg", "opus", "aac",
        "mp4", "mov", "mkv", "webm", "m4v"
    };
    return exts.contains(suffix.toLower());
}

QString normalizeLocalPath(const QString &pathOrUrl) {
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith("file://"))
        return QUrl(trimmed).toLocalFile();
    return trimmed;
}

} // namespace

AudioLibrary::AudioLibrary(FilePicker *picker, const QString &storagePath, QObject *parent)
    : QObject(parent),
      m_picker(picker),
      m_storagePath(storagePath) {
    if (m_storagePath.isEmpty()) {
        QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
        if (configDir.isEmpty())
            configDir = QDir::homePath() + "/.config";
        m_storagePath = configDir + "/dub/library.json";
    }
    load();
    if (!m_pinnedFolder.isEmpty())
        refreshFolder();
}

QVariantList AudioLibrary::folderItems() const {
    const QString query = m_filterText.trimmed();
    if (query.isEmpty())
        return m_allFolderItems;

    QVariantList filtered;
    for (const QVariant &itemVar : m_allFolderItems) {
        const QVariantMap item = itemVar.toMap();
        const QString name = item.value("name").toString();
        const QString relPath = item.value("relPath").toString();
        if (name.contains(query, Qt::CaseInsensitive) || relPath.contains(query, Qt::CaseInsensitive))
            filtered.append(item);
    }
    return filtered;
}

void AudioLibrary::setFilterText(const QString &text) {
    if (m_filterText == text)
        return;
    m_filterText = text;
    emit changed();
}

void AudioLibrary::addBookmark(const QString &label, const QString &path, double startSeconds, double durationSeconds) {
    const QString normalized = normalizeLocalPath(path);
    if (normalized.isEmpty())
        return;

    const QFileInfo fi(normalized);
    const QString absPath = fi.absoluteFilePath();
    const double safeStart = std::max(0.0, startSeconds);
    const double safeDur = std::max(0.0, durationSeconds);
    const QString cleanLabel = label.trimmed().isEmpty() ? fi.completeBaseName() : label.trimmed();

    // Update existing bookmark if it points to the same file and virtually the same timestamp.
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        QVariantMap existing = m_bookmarks.at(i).toMap();
        if (existing.value("path").toString() == absPath &&
            std::abs(existing.value("startSeconds").toDouble() - safeStart) < 0.25) {
            existing.insert("label", cleanLabel);
            existing.insert("startSeconds", safeStart);
            existing.insert("durationSeconds", safeDur);
            existing.insert("fileName", fi.fileName());
            existing.insert("exists", fi.exists());
            m_bookmarks.removeAt(i);
            m_bookmarks.prepend(existing);
            save();
            emit changed();
            return;
        }
    }

    QVariantMap entry;
    entry.insert("id", QUuid::createUuid().toString(QUuid::Id128).left(12));
    entry.insert("label", cleanLabel);
    entry.insert("path", absPath);
    entry.insert("fileName", fi.fileName());
    entry.insert("startSeconds", safeStart);
    entry.insert("durationSeconds", safeDur);
    entry.insert("exists", fi.exists());

    m_bookmarks.prepend(entry);
    save();
    emit changed();
}

void AudioLibrary::removeBookmark(const QString &id) {
    if (id.isEmpty())
        return;
    for (int i = 0; i < m_bookmarks.size(); ++i) {
        if (m_bookmarks.at(i).toMap().value("id").toString() == id) {
            m_bookmarks.removeAt(i);
            save();
            emit changed();
            return;
        }
    }
}

void AudioLibrary::pickPinnedFolder() {
    if (!m_picker)
        return;

    QString startDir = m_pinnedFolder;
    if (startDir.isEmpty() || !QFileInfo::exists(startDir))
        startDir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (startDir.isEmpty() || !QFileInfo::exists(startDir))
        startDir = QDir::homePath();

    m_picker->openFolder(
        tr("Choose Audio Library Folder"),
        startDir,
        [this](const QString &dirPath, const QString &error) {
            if (!error.isEmpty() || dirPath.isEmpty())
                return;
            setPinnedFolder(dirPath);
        });
}

void AudioLibrary::setPinnedFolder(const QString &dirPath) {
    const QString normalized = normalizeLocalPath(dirPath);
    if (normalized.isEmpty()) {
        if (m_pinnedFolder.isEmpty())
            return;
        m_pinnedFolder.clear();
        m_allFolderItems.clear();
        save();
        emit changed();
        return;
    }

    const QFileInfo fi(normalized);
    if (!fi.exists() || !fi.isDir())
        return;

    const QString absDir = fi.absoluteFilePath();
    if (m_pinnedFolder == absDir && !m_allFolderItems.isEmpty())
        return;

    m_pinnedFolder = absDir;
    refreshFolder();
    save();
    emit changed();
}

void AudioLibrary::refreshFolder() {
    m_allFolderItems.clear();
    if (m_pinnedFolder.isEmpty()) {
        emit changed();
        return;
    }

    const QDir root(m_pinnedFolder);
    if (!root.exists()) {
        emit changed();
        return;
    }

    constexpr int kMaxItems = 500;
    QDirIterator it(m_pinnedFolder, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
    while (it.hasNext() && m_allFolderItems.size() < kMaxItems) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString relPath = root.relativeFilePath(fi.absoluteFilePath());
        // Skip dotfiles and hidden subdirectories.
        if (relPath.startsWith('.') || relPath.contains("/."))
            continue;
        if (!isSupportedAudioSource(fi.suffix()))
            continue;

        QVariantMap item;
        item.insert("name", fi.fileName());
        item.insert("baseName", fi.completeBaseName());
        item.insert("path", fi.absoluteFilePath());
        item.insert("relPath", relPath);
        item.insert("ext", fi.suffix().toUpper());
        m_allFolderItems.append(item);
    }

    std::sort(m_allFolderItems.begin(), m_allFolderItems.end(),
              [](const QVariant &a, const QVariant &b) {
                  return QString::compare(
                             a.toMap().value("relPath").toString(),
                             b.toMap().value("relPath").toString(),
                             Qt::CaseInsensitive) < 0;
              });

    emit changed();
}

void AudioLibrary::load() {
    m_bookmarks.clear();
    m_pinnedFolder.clear();

    QFile file(m_storagePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;

    const QJsonObject root = doc.object();
    const QString folder = root.value("pinnedFolder").toString().trimmed();
    if (!folder.isEmpty() && QFileInfo(folder).isDir())
        m_pinnedFolder = QFileInfo(folder).absoluteFilePath();

    const QJsonArray arr = root.value("bookmarks").toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();
        const QString path = obj.value("path").toString();
        if (path.isEmpty())
            continue;
        const QFileInfo fi(path);
        QVariantMap entry;
        QString id = obj.value("id").toString();
        if (id.isEmpty())
            id = QUuid::createUuid().toString(QUuid::Id128).left(12);
        entry.insert("id", id);
        entry.insert("label", obj.value("label").toString(fi.completeBaseName()));
        entry.insert("path", path);
        entry.insert("fileName", fi.fileName());
        entry.insert("startSeconds", std::max(0.0, obj.value("startSeconds").toDouble()));
        entry.insert("durationSeconds", std::max(0.0, obj.value("durationSeconds").toDouble()));
        entry.insert("exists", fi.exists());
        m_bookmarks.append(entry);
    }
}

void AudioLibrary::save() const {
    const QFileInfo targetInfo(m_storagePath);
    QDir().mkpath(targetInfo.absolutePath());

    QJsonArray arr;
    for (const QVariant &itemVar : m_bookmarks) {
        const QVariantMap item = itemVar.toMap();
        QJsonObject obj;
        obj.insert("id", item.value("id").toString());
        obj.insert("label", item.value("label").toString());
        obj.insert("path", item.value("path").toString());
        obj.insert("startSeconds", item.value("startSeconds").toDouble());
        obj.insert("durationSeconds", item.value("durationSeconds").toDouble());
        arr.append(obj);
    }

    QJsonObject root;
    root.insert("version", 1);
    root.insert("pinnedFolder", m_pinnedFolder);
    root.insert("bookmarks", arr);

    // Atomic save via QSaveFile: writes to a sibling temporary file, then renames.
    QSaveFile file(m_storagePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}
