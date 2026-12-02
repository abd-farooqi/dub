#include "backend.h"
#include "filepicker.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {

bool isVideoSuffix(const QString &suffix) {
    static const QStringList exts{"mp4", "mov", "mkv", "webm", "m4v", "avi"};
    return exts.contains(suffix.toLower());
}

} // namespace

Backend::Backend(FilePicker *picker, const QString &downloadsDir, QObject *parent)
    : QObject(parent),
      m_picker(picker),
      m_downloadsDir(downloadsDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : downloadsDir),
      m_ffmpegBin(QStandardPaths::findExecutable("ffmpeg")),
      m_ffprobeBin(QStandardPaths::findExecutable("ffprobe")) {
    if (m_downloadsDir.isEmpty())
        m_downloadsDir = QDir::homePath() + "/Downloads";

    m_lastVideoDir = m_downloadsDir;
    m_lastAudioDir = m_downloadsDir;
    m_toolsAvailable = !m_ffmpegBin.isEmpty() && !m_ffprobeBin.isEmpty();

    if (!m_toolsAvailable) {
        m_errorText = tr("ffmpeg and ffprobe are required. Install ffmpeg to swap audio.");
    }

    connect(&m_exportProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_exporting = false;
        const QString tempPath = m_pendingTempPath;
        const QString destPath = m_pendingDestPath;
        m_pendingTempPath.clear();
        m_pendingDestPath.clear();

        if (code != 0 || status != QProcess::NormalExit || !QFileInfo::exists(tempPath)) {
            QFile::remove(tempPath);
            const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
            m_errorText = stderrText.isEmpty()
                ? tr("Audio swap failed (exit code %1).").arg(code)
                : tr("Audio swap failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit stateChanged();
            emit exportFinished(false, {});
            return;
        }

        // Atomic swap: remove old destination only after the new file is complete.
        if (QFileInfo::exists(destPath))
            QFile::remove(destPath);
        if (!QFile::rename(tempPath, destPath)) {
            QFile::remove(tempPath);
            m_errorText = tr("Could not save output to %1.").arg(destPath);
            m_statusText.clear();
            emit stateChanged();
            emit exportFinished(false, {});
            return;
        }

        m_outputPath = destPath;
        m_errorText.clear();
        m_statusText = tr("Saved %1").arg(QFileInfo(destPath).fileName());
        emit stateChanged();
        emit exportFinished(true, destPath);
    });

    connect(&m_exportProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_exporting)
            return;
        m_exporting = false;
        QFile::remove(m_pendingTempPath);
        m_pendingTempPath.clear();
        m_pendingDestPath.clear();
        m_errorText = tr("Failed to launch ffmpeg.");
        m_statusText.clear();
        emit stateChanged();
        emit exportFinished(false, {});
    });
}

Backend::~Backend() {
    if (m_exportProcess.state() != QProcess::NotRunning) {
        m_exportProcess.kill();
        m_exportProcess.waitForFinished(2000);
    }
    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
}

QString Backend::videoName() const {
    return m_videoPath.isEmpty() ? QString() : QFileInfo(m_videoPath).fileName();
}

QString Backend::audioName() const {
    return m_audioPath.isEmpty() ? QString() : QFileInfo(m_audioPath).fileName();
}

QString Backend::outputName() const {
    return m_outputPath.isEmpty() ? QString() : QFileInfo(m_outputPath).fileName();
}

void Backend::setAudioStart(double seconds) {
    const double maxStart = std::max(0.0, m_audioDuration - 0.5);
    const double clamped = std::clamp(seconds, 0.0, maxStart);
    if (std::abs(clamped - m_audioStart) < 0.01)
        return;
    m_audioStart = clamped;
    emit audioStartChanged();
}

void Backend::setFadeOut(bool enabled) {
    if (m_fadeOut == enabled)
        return;
    m_fadeOut = enabled;
    emit stateChanged();
}

QString Backend::normalizePath(const QString &pathOrUrl) const {
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith("file://"))
        return QUrl(trimmed).toLocalFile();
    return trimmed;
}

void Backend::pickVideo() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Target Video"),
        tr("Video files"),
        {"*.mp4", "*.mov", "*.mkv", "*.webm", "*.m4v", "*.avi"},
        m_lastVideoDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setVideoPath(path);
        });
}

void Backend::pickAudio() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Audio or Video Source"),
        tr("Video & Audio files"),
        {"*.mp4", "*.mov", "*.mkv", "*.webm", "*.mp3", "*.m4a", "*.wav", "*.flac", "*.ogg", "*.opus", "*.aac"},
        m_lastAudioDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setAudioPath(path);
        });
}

QString Backend::findLatestVideo(const QString &directory) {
    QDir dir(directory);
    if (!dir.exists())
        return {};
    const auto entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Time);
    for (const QFileInfo &info : entries) {
        if (isVideoSuffix(info.suffix()))
            return info.absoluteFilePath();
    }
    return {};
}

void Backend::loadLatestDownload() {
    const QString latest = findLatestVideo(m_downloadsDir);
    if (latest.isEmpty()) {
        m_errorText = tr("No video files found in %1.").arg(m_downloadsDir);
        emit stateChanged();
        return;
    }
    setVideoPath(latest);
}

MediaProbe Backend::probeFile(const QString &ffprobeBin, const QString &path) {
    MediaProbe result;
    if (ffprobeBin.isEmpty()) {
        result.error = tr("ffprobe is not installed.");
        return result;
    }
    if (!QFileInfo::exists(path)) {
        result.error = tr("File not found: %1").arg(path);
        return result;
    }

    QProcess proc;
    proc.start(ffprobeBin, {"-v", "error", "-print_format", "json", "-show_format", "-show_streams", path});
    if (!proc.waitForFinished(10000) || proc.exitCode() != 0) {
        result.error = tr("Could not inspect %1.").arg(QFileInfo(path).fileName());
        return result;
    }

    const QJsonObject root = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    const QJsonObject fmt = root.value("format").toObject();
    result.duration = fmt.value("duration").toString().toDouble();

    const QJsonArray streams = root.value("streams").toArray();
    for (const QJsonValue &val : streams) {
        const QJsonObject s = val.toObject();
        const QString type = s.value("codec_type").toString();
        if (type == "video" && !result.hasVideo) {
            result.hasVideo = true;
            result.width = s.value("width").toInt();
            result.height = s.value("height").toInt();
            result.videoCodec = s.value("codec_name").toString();
            if (result.duration <= 0.0)
                result.duration = s.value("duration").toString().toDouble();
        } else if (type == "audio" && !result.hasAudio) {
            result.hasAudio = true;
            result.audioCodec = s.value("codec_name").toString();
            result.sampleRate = s.value("sample_rate").toString().toInt();
            if (result.duration <= 0.0)
                result.duration = s.value("duration").toString().toDouble();
        }
    }

    result.ok = result.hasVideo || result.hasAudio;
    if (!result.ok)
        result.error = tr("No supported video or audio streams found in %1.").arg(QFileInfo(path).fileName());
    return result;
}

void Backend::generateThumbnail(const QString &videoPath) {
    m_videoThumbUrl = QUrl();
    if (!m_thumbDir.isValid() || m_ffmpegBin.isEmpty())
        return;

    const QString outJpg = m_thumbDir.filePath(QString("thumb_%1.jpg").arg(++m_thumbCounter));
    const double seek = m_videoDuration > 1.0 ? 0.5 : 0.0;

    QProcess proc;
    proc.start(m_ffmpegBin, {
        "-v", "error", "-y",
        "-ss", QString::number(seek, 'f', 2),
        "-i", videoPath,
        "-vframes", "1",
        "-vf", "scale='min(480,iw)':-2",
        "-q:v", "4",
        outJpg
    });
    if (proc.waitForFinished(5000) && proc.exitCode() == 0 && QFileInfo::exists(outJpg))
        m_videoThumbUrl = QUrl::fromLocalFile(outJpg);
}

bool Backend::setVideoPath(const QString &pathOrUrl) {
    const QString path = normalizePath(pathOrUrl);
    if (path.isEmpty())
        return false;

    const MediaProbe info = probeFile(m_ffprobeBin, path);
    if (!info.ok || !info.hasVideo) {
        m_errorText = info.error.isEmpty()
            ? tr("%1 has no video stream.").arg(QFileInfo(path).fileName())
            : info.error;
        emit stateChanged();
        return false;
    }

    m_videoPath = QFileInfo(path).absoluteFilePath();
    m_lastVideoDir = QFileInfo(m_videoPath).absolutePath();
    m_videoDuration = info.duration;
    m_videoResolution = (info.width > 0 && info.height > 0)
        ? QString("%1×%2").arg(info.width).arg(info.height)
        : QString();
    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();

    generateThumbnail(m_videoPath);
    emit stateChanged();
    return true;
}

bool Backend::setAudioPath(const QString &pathOrUrl) {
    const QString path = normalizePath(pathOrUrl);
    if (path.isEmpty())
        return false;

    const MediaProbe info = probeFile(m_ffprobeBin, path);
    if (!info.ok || !info.hasAudio) {
        m_errorText = info.error.isEmpty()
            ? tr("%1 has no audio track.").arg(QFileInfo(path).fileName())
            : info.error;
        emit stateChanged();
        return false;
    }

    m_audioPath = QFileInfo(path).absoluteFilePath();
    m_lastAudioDir = QFileInfo(m_audioPath).absolutePath();
    m_audioDuration = info.duration;
    m_audioInfo = info.audioCodec.toUpper();
    if (info.sampleRate > 0)
        m_audioInfo += QString(" · %1 kHz").arg(info.sampleRate / 1000.0, 0, 'f', info.sampleRate % 1000 == 0 ? 0 : 1);

    m_audioStart = 0.0;
    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();
    emit audioStartChanged();
    emit stateChanged();
    return true;
}

void Backend::nudgeAudioStart(double deltaSeconds) {
    setAudioStart(m_audioStart + deltaSeconds);
}

double Backend::parseTime(const QString &text, bool *ok) {
    const QString s = text.trimmed();
    if (s.isEmpty()) {
        if (ok) *ok = false;
        return 0.0;
    }

    const QStringList parts = s.split(':');
    bool valid = false;
    double seconds = 0.0;

    if (parts.size() == 1) {
        seconds = parts[0].toDouble(&valid);
    } else if (parts.size() == 2) {
        bool okM = false, okS = false;
        const int mins = parts[0].toInt(&okM);
        const double secs = parts[1].toDouble(&okS);
        valid = okM && okS && mins >= 0 && secs >= 0.0;
        seconds = mins * 60.0 + secs;
    } else if (parts.size() == 3) {
        bool okH = false, okM = false, okS = false;
        const int hrs = parts[0].toInt(&okH);
        const int mins = parts[1].toInt(&okM);
        const double secs = parts[2].toDouble(&okS);
        valid = okH && okM && okS && hrs >= 0 && mins >= 0 && secs >= 0.0;
        seconds = hrs * 3600.0 + mins * 60.0 + secs;
    }

    if (ok) *ok = valid && seconds >= 0.0;
    return valid ? std::max(0.0, seconds) : 0.0;
}

bool Backend::setAudioStartFromText(const QString &text) {
    bool ok = false;
    const double secs = parseTime(text, &ok);
    if (!ok)
        return false;
    setAudioStart(secs);
    return true;
}

QString Backend::formatTime(double seconds) const {
    if (seconds < 0.0 || !std::isfinite(seconds))
        seconds = 0.0;
    const int totalSecs = static_cast<int>(std::floor(seconds));
    const int hrs = totalSecs / 3600;
    const int mins = (totalSecs % 3600) / 60;
    const int secs = totalSecs % 60;
    if (hrs > 0)
        return QString("%1:%2:%3").arg(hrs).arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'));
    return QString("%1:%2").arg(mins).arg(secs, 2, 10, QChar('0'));
}

QString Backend::defaultOutputPath(const QString &videoPath) {
    const QFileInfo fi(videoPath);
    return fi.absolutePath() + "/" + fi.completeBaseName() + "_dubbed.mp4";
}

QStringList Backend::buildFfmpegArgs(const QString &videoPath, const QString &audioPath,
                                     const QString &tempOutputPath, double audioStart,
                                     double videoDuration, bool fadeOut) {
    QStringList args{"-v", "error", "-y", "-i", videoPath};

    args << "-stream_loop" << "-1";
    if (audioStart > 0.01)
        args << "-ss" << QString::number(audioStart, 'f', 3);
    args << "-i" << audioPath;

    args << "-map" << "0:v:0" << "-map" << "1:a:0";
    args << "-c:v" << "copy";

    if (fadeOut && videoDuration > 0.8) {
        const double fadeDur = std::min(0.5, videoDuration * 0.15);
        const double fadeStart = std::max(0.0, videoDuration - fadeDur);
        args << "-af" << QString("afade=t=out:st=%1:d=%2")
                             .arg(fadeStart, 0, 'f', 3)
                             .arg(fadeDur, 0, 'f', 3);
    }

    args << "-c:a" << "aac" << "-b:a" << "192k";
    args << "-shortest" << "-movflags" << "+faststart";
    args << tempOutputPath;
    return args;
}

void Backend::startExport(const QString &destinationPath) {
    if (!canExport())
        return;

    const QFileInfo destInfo(destinationPath);
    // Protect the user's originals: never overwrite either input file directly.
    const QString absDest = destInfo.absoluteFilePath();
    if (absDest == m_videoPath || absDest == m_audioPath) {
        m_errorText = tr("Choose a different output filename so the original file stays safe.");
        emit stateChanged();
        return;
    }

    const QString suffix = destInfo.suffix().isEmpty() ? QString("mp4") : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    m_pendingDestPath = absDest;
    m_pendingTempPath = tempPath;
    m_exporting = true;
    m_errorText.clear();
    m_statusText = tr("Swapping audio…");
    emit stateChanged();

    const QStringList args = buildFfmpegArgs(m_videoPath, m_audioPath, tempPath,
                                             m_audioStart, m_videoDuration, m_fadeOut);
    m_exportProcess.start(m_ffmpegBin, args);
}

void Backend::exportDefault() {
    if (!canExport())
        return;
    startExport(defaultOutputPath(m_videoPath));
}

void Backend::exportAs() {
    if (!canExport() || !m_picker)
        return;
    const QFileInfo suggested(defaultOutputPath(m_videoPath));
    m_picker->saveFile(
        tr("Export Swapped Video"),
        suggested.fileName(),
        suggested.absolutePath(),
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                startExport(path);
        });
}

bool Backend::exportToSync(const QString &destinationPath, QString *errorOut) {
    if (!canExport()) {
        if (errorOut) *errorOut = m_errorText.isEmpty() ? tr("Video and audio sources are required.") : m_errorText;
        return false;
    }

    const QFileInfo destInfo(destinationPath);
    const QString absDest = destInfo.absoluteFilePath();
    if (absDest == m_videoPath || absDest == m_audioPath) {
        if (errorOut) *errorOut = tr("Output path cannot overwrite an input file.");
        return false;
    }

    const QString suffix = destInfo.suffix().isEmpty() ? QString("mp4") : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    QProcess proc;
    proc.start(m_ffmpegBin, buildFfmpegArgs(m_videoPath, m_audioPath, tempPath,
                                            m_audioStart, m_videoDuration, m_fadeOut));
    if (!proc.waitForFinished(120000) || proc.exitCode() != 0 || !QFileInfo::exists(tempPath)) {
        QFile::remove(tempPath);
        if (errorOut)
            *errorOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return false;
    }

    if (QFileInfo::exists(absDest))
        QFile::remove(absDest);
    if (!QFile::rename(tempPath, absDest)) {
        QFile::remove(tempPath);
        if (errorOut) *errorOut = tr("Could not move output into place.");
        return false;
    }

    m_outputPath = absDest;
    return true;
}

void Backend::openOutputFile() {
    if (!m_outputPath.isEmpty() && QFileInfo::exists(m_outputPath))
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_outputPath));
}

void Backend::openOutputFolder() {
    if (!m_outputPath.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_outputPath).absolutePath()));
}

void Backend::clearAll() {
    if (m_exporting)
        return;
    m_videoPath.clear();
    m_videoDuration = 0.0;
    m_videoResolution.clear();
    m_videoThumbUrl = QUrl();
    m_audioPath.clear();
    m_audioDuration = 0.0;
    m_audioInfo.clear();
    m_audioStart = 0.0;
    m_outputPath.clear();
    m_statusText.clear();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit audioStartChanged();
    emit stateChanged();
}
