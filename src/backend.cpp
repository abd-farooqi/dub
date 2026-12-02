#include "backend.h"
#include "filepicker.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

bool isVideoSuffix(const QString &suffix) {
    static const QStringList exts{"mp4", "mov", "mkv", "webm", "m4v", "avi"};
    return exts.contains(suffix.toLower());
}

QString findToolExecutable(const QString &name) {
    const QString inPath = QStandardPaths::findExecutable(name);
    if (!inPath.isEmpty())
        return inPath;
    // uv tool install places binaries in ~/.local/bin even if a GUI session's PATH omits it.
    const QString localBin = QDir::homePath() + "/.local/bin/" + name;
    const QFileInfo fi(localBin);
    if (fi.exists() && fi.isExecutable())
        return fi.absoluteFilePath();
    return {};
}

} // namespace

Backend::Backend(FilePicker *picker, const QString &downloadsDir, QObject *parent)
    : QObject(parent),
      m_picker(picker),
      m_downloadsDir(downloadsDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : downloadsDir),
      m_ffmpegBin(findToolExecutable("ffmpeg")),
      m_ffprobeBin(findToolExecutable("ffprobe")),
      m_ytDlpBin(findToolExecutable("yt-dlp")) {
    if (m_downloadsDir.isEmpty())
        m_downloadsDir = QDir::homePath() + "/Downloads";

    m_lastVideoDir = m_downloadsDir;
    m_lastAudioDir = m_downloadsDir;
    m_toolsAvailable = !m_ffmpegBin.isEmpty() && !m_ffprobeBin.isEmpty();
    detectVocalSeparator();

    if (!m_toolsAvailable) {
        m_errorText = tr("ffmpeg and ffprobe are required. Install ffmpeg to swap audio.");
    }

    // Export process handles both direct FFmpeg swaps and the multi-stage AI vocal pipeline.
    connect(&m_exportProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_exporting)
            return;

        if (m_exportStage == ExportStage::ExtractingOriginalAudio) {
            if (code != 0 || status != QProcess::NormalExit || !m_exportWorkDir ||
                !QFileInfo::exists(m_exportWorkDir->filePath("orig.wav"))) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Failed to extract original audio (exit code %1).").arg(code)
                    : tr("Failed to extract original audio: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startVocalSeparationStage();
            return;
        }

        if (m_exportStage == ExportStage::IsolatingVocals) {
            const QString stemsDir = m_exportWorkDir ? m_exportWorkDir->filePath("stems") : QString();
            const QString vocalsWav = (code == 0 && status == QProcess::NormalExit)
                ? findIsolatedVocalsWav(stemsDir)
                : QString();
            if (vocalsWav.isEmpty()) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Vocal separation with %1 failed (exit code %2).").arg(m_vocalSeparatorTool).arg(code)
                    : tr("Vocal separation failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startFinalMuxStage(vocalsWav);
            return;
        }

        // ExportStage::MuxingFinal
        const QString tempPath = m_pendingTempPath;
        const QString destPath = m_pendingDestPath;
        m_exporting = false;
        m_exportStage = ExportStage::Idle;
        m_pendingTempPath.clear();
        m_pendingDestPath.clear();
        m_exportWorkDir.reset();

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
        finishExportFailure(m_exportStage == ExportStage::IsolatingVocals
            ? tr("Failed to launch %1.").arg(m_vocalSeparatorTool)
            : tr("Failed to launch ffmpeg."));
    });

    // Async audio waveform peak extraction.
    connect(&m_waveformProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_waveformLoading = false;
        if (code == 0 && status == QProcess::NormalExit) {
            const QByteArray raw = m_waveformProcess.readAllStandardOutput();
            m_audioPeaks = computePeaksFromPcm(raw, 160);
        } else {
            m_audioPeaks.clear();
        }
        emit waveformChanged();
    });

    connect(&m_waveformProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_waveformLoading = false;
        m_audioPeaks.clear();
        emit waveformChanged();
    });

    // Async yt-dlp URL download.
    connect(&m_downloadProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString target = m_downloadTarget;
        m_downloading = false;
        m_downloadTarget.clear();

        const QString stdoutText = QString::fromUtf8(m_downloadProcess.readAllStandardOutput()).trimmed();
        const QString stderrText = QString::fromUtf8(m_downloadProcess.readAllStandardError()).trimmed();

        QString downloadedPath;
        const QStringList lines = stdoutText.split('\n', Qt::SkipEmptyParts);
        for (int i = lines.size() - 1; i >= 0; --i) {
            const QString candidate = lines.at(i).trimmed();
            if (QFileInfo::exists(candidate)) {
                downloadedPath = candidate;
                break;
            }
        }

        if (code != 0 || status != QProcess::NormalExit || downloadedPath.isEmpty()) {
            m_errorText = stderrText.isEmpty()
                ? tr("URL download failed (exit code %1).").arg(code)
                : tr("URL download failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit stateChanged();
            emit downloadFinished(false, target, {});
            return;
        }

        const bool loaded = (target == "video") ? setVideoPath(downloadedPath) : setAudioPath(downloadedPath);
        if (loaded) {
            m_statusText = tr("Downloaded %1").arg(QFileInfo(downloadedPath).fileName());
            m_errorText.clear();
            emit stateChanged();
        }
        emit downloadFinished(loaded, target, downloadedPath);
    });

    connect(&m_downloadProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_downloading)
            return;
        const QString target = m_downloadTarget;
        m_downloading = false;
        m_downloadTarget.clear();
        m_errorText = tr("Failed to launch yt-dlp.");
        m_statusText.clear();
        emit stateChanged();
        emit downloadFinished(false, target, {});
    });
}

Backend::~Backend() {
    auto stopProc = [](QProcess &proc) {
        if (proc.state() != QProcess::NotRunning) {
            proc.blockSignals(true);
            proc.kill();
            proc.waitForFinished(1500);
            proc.blockSignals(false);
        }
    };
    stopProc(m_exportProcess);
    stopProc(m_waveformProcess);
    stopProc(m_downloadProcess);

    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_exportWorkDir.reset();
}

void Backend::detectVocalSeparator() {
    const QString demucs = findToolExecutable("demucs");
    if (!demucs.isEmpty()) {
        m_vocalSeparatorBin = demucs;
        m_vocalSeparatorTool = "demucs";
        return;
    }
    const QString audioSep = findToolExecutable("audio-separator");
    if (!audioSep.isEmpty()) {
        m_vocalSeparatorBin = audioSep;
        m_vocalSeparatorTool = "audio-separator";
        return;
    }
    m_vocalSeparatorBin.clear();
    m_vocalSeparatorTool.clear();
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

double Backend::effectiveDuration() const {
    if (m_videoDuration <= 0.0)
        return 0.0;
    const double end = m_videoTrimEnd > m_videoTrimStart ? m_videoTrimEnd : m_videoDuration;
    return std::max(0.0, end - m_videoTrimStart);
}

bool Backend::hasVideoTrim() const {
    if (m_videoDuration <= 0.1)
        return false;
    return m_videoTrimStart > 0.05 || (m_videoTrimEnd > 0.0 && m_videoTrimEnd < m_videoDuration - 0.05);
}

void Backend::setVideoTrimStart(double seconds) {
    setVideoTrim(seconds, m_videoTrimEnd > 0.0 ? m_videoTrimEnd : m_videoDuration);
}

void Backend::setVideoTrimEnd(double seconds) {
    setVideoTrim(m_videoTrimStart, seconds);
}

void Backend::setVideoTrim(double startSeconds, double endSeconds) {
    if (m_videoDuration <= 0.0)
        return;

    const double minSpan = std::min(0.5, m_videoDuration);
    double s = std::clamp(startSeconds, 0.0, std::max(0.0, m_videoDuration - minSpan));
    double e = std::clamp(endSeconds, minSpan, m_videoDuration);
    if (e - s < minSpan) {
        if (std::abs(s - m_videoTrimStart) > std::abs(e - m_videoTrimEnd))
            s = std::max(0.0, e - minSpan);
        else
            e = std::min(m_videoDuration, s + minSpan);
    }

    if (std::abs(s - m_videoTrimStart) < 0.01 && std::abs(e - m_videoTrimEnd) < 0.01)
        return;

    const bool wasTrimmed = hasVideoTrim();
    m_videoTrimStart = s;
    m_videoTrimEnd = e;
    emit trimChanged();
    if (wasTrimmed != hasVideoTrim())
        emit stateChanged();
}

void Backend::resetVideoTrim() {
    if (m_videoDuration <= 0.0)
        return;
    setVideoTrim(0.0, m_videoDuration);
}

void Backend::setAudioStart(double seconds) {
    const double maxStart = std::max(0.0, m_audioDuration - 0.5);
    const double clamped = std::clamp(seconds, 0.0, maxStart);
    if (std::abs(clamped - m_audioStart) < 0.01)
        return;
    m_audioStart = clamped;
    emit audioStartChanged();
}

void Backend::setOriginalVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_originalVolume) < 0.005)
        return;
    m_originalVolume = clamped;
    emit stateChanged();
}

void Backend::setNewAudioVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.5);
    if (std::abs(clamped - m_newAudioVolume) < 0.005)
        return;
    m_newAudioVolume = clamped;
    emit stateChanged();
}

void Backend::setFadeIn(bool enabled) {
    if (m_fadeIn == enabled)
        return;
    m_fadeIn = enabled;
    emit stateChanged();
}

void Backend::setFadeOut(bool enabled) {
    if (m_fadeOut == enabled)
        return;
    m_fadeOut = enabled;
    emit stateChanged();
}

void Backend::setNormalizeLoudness(bool enabled) {
    if (m_normalizeLoudness == enabled)
        return;
    m_normalizeLoudness = enabled;
    emit stateChanged();
}

void Backend::setIsolateVocals(bool enabled) {
    if (enabled && !vocalSeparatorAvailable()) {
        m_isolateVocals = false;
        m_errorText = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        emit stateChanged();
        return;
    }
    if (m_isolateVocals == enabled)
        return;
    m_isolateVocals = enabled;
    // Automatically raise original voice level if it was muted so isolated speech is audible.
    if (m_isolateVocals && m_originalVolume < 0.05)
        m_originalVolume = 0.85;
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::setEnhanceVideo(bool enabled) {
    if (m_enhanceVideo == enabled)
        return;
    m_enhanceVideo = enabled;
    emit stateChanged();
}

QVariantList Backend::masks() const {
    QVariantList out;
    out.reserve(m_masks.size());
    for (const MaskBox &b : m_masks) {
        QVariantMap m;
        m.insert("id", b.id);
        m.insert("x", b.x);
        m.insert("y", b.y);
        m.insert("w", b.w);
        m.insert("h", b.h);
        m.insert("hasTimeRange", b.hasTimeRange);
        m.insert("start", b.start);
        m.insert("end", b.end);
        out.append(m);
    }
    return out;
}

void Backend::pushMaskUndoState() {
    m_maskUndoStack.append(m_masks);
    if (m_maskUndoStack.size() > 50)
        m_maskUndoStack.removeFirst();
    m_maskRedoStack.clear();
}

MaskBox Backend::clampMaskToVideo(const MaskBox &box, int videoWidth, int videoHeight) {
    MaskBox out = box;
    if (videoWidth < 4 || videoHeight < 4) {
        out.x = std::max(1, out.x);
        out.y = std::max(1, out.y);
        out.w = std::max(2, out.w);
        out.h = std::max(2, out.h);
        return out;
    }
    // FFmpeg delogo interpolates from a 1px border outside [x, x+w) x [y, y+h),
    // so keep at least a 1px margin on all four edges of the source frame.
    out.x = std::clamp(out.x, 1, videoWidth - 3);
    out.y = std::clamp(out.y, 1, videoHeight - 3);
    out.w = std::clamp(out.w, 2, videoWidth - 1 - out.x);
    out.h = std::clamp(out.h, 2, videoHeight - 1 - out.y);
    return out;
}

QString Backend::addMask(int x, int y, int w, int h, bool hasTimeRange, double start, double end) {
    if (w < 4 || h < 4)
        return {};

    MaskBox box;
    box.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    box.x = x;
    box.y = y;
    box.w = w;
    box.h = h;
    box = clampMaskToVideo(box, m_videoWidth, m_videoHeight);
    box.hasTimeRange = hasTimeRange && (end > start);
    if (box.hasTimeRange) {
        box.start = std::clamp(start, 0.0, std::max(0.0, m_videoDuration));
        box.end = std::clamp(end, box.start + 0.1, std::max(box.start + 0.1, m_videoDuration));
    }

    const bool wasEmpty = m_masks.isEmpty();
    pushMaskUndoState();
    m_masks.append(box);
    emit masksChanged();
    if (wasEmpty)
        emit stateChanged();
    return box.id;
}

void Backend::updateMaskTime(const QString &id, bool hasTimeRange, double start, double end) {
    for (int i = 0; i < m_masks.size(); ++i) {
        if (m_masks[i].id == id) {
            pushMaskUndoState();
            m_masks[i].hasTimeRange = hasTimeRange && (end > start);
            if (m_masks[i].hasTimeRange) {
                m_masks[i].start = std::clamp(start, 0.0, std::max(0.0, m_videoDuration));
                m_masks[i].end = std::clamp(end, m_masks[i].start + 0.1, std::max(m_masks[i].start + 0.1, m_videoDuration));
            } else {
                m_masks[i].start = 0.0;
                m_masks[i].end = 0.0;
            }
            emit masksChanged();
            return;
        }
    }
}

void Backend::removeMask(const QString &id) {
    for (int i = 0; i < m_masks.size(); ++i) {
        if (m_masks[i].id == id) {
            pushMaskUndoState();
            m_masks.removeAt(i);
            emit masksChanged();
            if (m_masks.isEmpty())
                emit stateChanged();
            return;
        }
    }
}

void Backend::clearMasks() {
    if (m_masks.isEmpty())
        return;
    pushMaskUndoState();
    m_masks.clear();
    emit masksChanged();
    emit stateChanged();
}

void Backend::undoMask() {
    if (m_maskUndoStack.isEmpty())
        return;
    const bool wasEmpty = m_masks.isEmpty();
    m_maskRedoStack.append(m_masks);
    m_masks = m_maskUndoStack.takeLast();
    emit masksChanged();
    if (wasEmpty != m_masks.isEmpty())
        emit stateChanged();
}

void Backend::redoMask() {
    if (m_maskRedoStack.isEmpty())
        return;
    const bool wasEmpty = m_masks.isEmpty();
    m_maskUndoStack.append(m_masks);
    m_masks = m_maskRedoStack.takeLast();
    emit masksChanged();
    if (wasEmpty != m_masks.isEmpty())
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

QVariantList Backend::computePeaksFromPcm(const QByteArray &pcm16, int bucketCount) {
    QVariantList result;
    const int totalSamples = pcm16.size() / 2;
    if (totalSamples <= 0 || bucketCount <= 0)
        return result;

    const int buckets = std::min(bucketCount, totalSamples);
    QVector<int> rawPeaks(buckets, 0);
    const char *data = pcm16.constData();
    int globalMax = 0;

    for (int b = 0; b < buckets; ++b) {
        const qint64 startIdx = (static_cast<qint64>(b) * totalSamples) / buckets;
        const qint64 endIdx = std::max(startIdx + 1, (static_cast<qint64>(b + 1) * totalSamples) / buckets);
        int localMax = 0;
        for (qint64 i = startIdx; i < endIdx && i < totalSamples; ++i) {
            qint16 sample = 0;
            std::memcpy(&sample, data + (i * 2), sizeof(qint16));
            const int mag = std::abs(static_cast<int>(sample));
            if (mag > localMax)
                localMax = mag;
        }
        rawPeaks[b] = localMax;
        if (localMax > globalMax)
            globalMax = localMax;
    }

    result.reserve(buckets);
    const double denom = globalMax > 0 ? static_cast<double>(globalMax) : 32768.0;
    for (int b = 0; b < buckets; ++b) {
        const double normalized = static_cast<double>(rawPeaks[b]) / denom;
        result.append(std::clamp(normalized, 0.05, 1.0));
    }
    return result;
}

void Backend::startWaveformExtraction(const QString &audioPath) {
    if (m_waveformProcess.state() != QProcess::NotRunning) {
        m_waveformProcess.blockSignals(true);
        m_waveformProcess.kill();
        m_waveformProcess.waitForFinished(1000);
        m_waveformProcess.blockSignals(false);
    }

    m_audioPeaks.clear();
    if (audioPath.isEmpty() || m_ffmpegBin.isEmpty()) {
        m_waveformLoading = false;
        emit waveformChanged();
        return;
    }

    m_waveformLoading = true;
    emit waveformChanged();

    // Downsample to 2 kHz mono s16le so peak extraction finishes in milliseconds.
    m_waveformProcess.start(m_ffmpegBin, {
        "-v", "error",
        "-i", audioPath,
        "-vn",
        "-ac", "1",
        "-ar", "2000",
        "-f", "s16le",
        "-"
    });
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
    m_videoWidth = info.width;
    m_videoHeight = info.height;
    m_videoHasAudio = info.hasAudio;
    m_videoResolution = (info.width > 0 && info.height > 0)
        ? QString("%1×%2").arg(info.width).arg(info.height)
        : QString();

    m_videoTrimStart = 0.0;
    m_videoTrimEnd = m_videoDuration;
    m_masks.clear();
    m_maskUndoStack.clear();
    m_maskRedoStack.clear();

    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();

    generateThumbnail(m_videoPath);
    emit trimChanged();
    emit masksChanged();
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

    startWaveformExtraction(m_audioPath);
    emit audioStartChanged();
    emit stateChanged();
    return true;
}

bool Backend::loadAudioBookmark(const QString &pathOrUrl, double startSeconds) {
    if (!setAudioPath(pathOrUrl))
        return false;
    setAudioStart(startSeconds);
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

QString Backend::buildVideoFilterChain(const ExportOptions &opts) {
    QStringList filters;

    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;

    // Apply delogo masks at original resolution before any upscaling so coordinates stay exact.
    for (const MaskBox &raw : opts.masks) {
        const MaskBox box = clampMaskToVideo(raw, opts.videoWidth, opts.videoHeight);
        QString filter = QString("delogo=x=%1:y=%2:w=%3:h=%4").arg(box.x).arg(box.y).arg(box.w).arg(box.h);
        if (box.hasTimeRange && box.end > box.start) {
            const double relStart = std::max(0.0, box.start - trimStart);
            const double relEnd = box.end - trimStart;
            if (relEnd <= 0.05)
                continue;
            filter += QString(":enable='between(t,%1,%2)'")
                          .arg(relStart, 0, 'f', 3)
                          .arg(std::max(relStart + 0.05, relEnd), 0, 'f', 3);
        }
        filters << filter;
    }

    if (opts.enhanceVideo) {
        filters << "hqdn3d=1.5:1.5:6:6";
        // Scale short edge up to at least 1080p with Lanczos while keeping even dimensions.
        filters << "scale=w='if(gt(ih,iw),max(iw,1080),-2)':h='if(gt(ih,iw),-2,max(ih,1080))':flags=lanczos";
        filters << "unsharp=5:5:0.7:5:5:0.0";
        filters << "eq=contrast=1.04:saturation=1.06:brightness=0.01";
    }

    return filters.join(',');
}

QStringList Backend::buildFfmpegArgs(const ExportOptions &opts) {
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimEnd = (trimmed && opts.videoTrimEnd > trimStart)
        ? std::min(opts.videoDuration, opts.videoTrimEnd)
        : opts.videoDuration;
    const double outDuration = std::max(0.0, trimEnd - trimStart);

    QStringList args{"-v", "error", "-y"};

    // Input 0: target video (optionally trimmed).
    if (trimmed) {
        if (trimStart > 0.01)
            args << "-ss" << QString::number(trimStart, 'f', 3);
        if (outDuration > 0.05)
            args << "-t" << QString::number(outDuration, 'f', 3);
    }
    args << "-i" << opts.videoPath;

    // Input 1: replacement audio (looped seamlessly if shorter than video).
    args << "-stream_loop" << "-1";
    if (opts.audioStart > 0.01)
        args << "-ss" << QString::number(opts.audioStart, 'f', 3);
    args << "-i" << opts.audioPath;

    // Optional Input 2: AI-isolated vocals WAV from the target video.
    if (!opts.isolatedVocalsPath.isEmpty())
        args << "-i" << opts.isolatedVocalsPath;

    const QString vf = buildVideoFilterChain(opts);
    const bool needVideoEncode = trimmed || !vf.isEmpty();

    const bool mixOriginal = opts.originalVolume > 0.001 &&
                             (opts.videoHasAudio || !opts.isolatedVocalsPath.isEmpty());

    QStringList postAudioFilters;
    if (opts.fadeIn && outDuration > 0.5) {
        const double fadeDur = std::min(0.4, outDuration * 0.25);
        postAudioFilters << QString("afade=t=in:st=0:d=%1").arg(fadeDur, 0, 'f', 3);
    }
    if (opts.fadeOut && outDuration > 0.8) {
        const double fadeDur = std::min(0.5, outDuration * 0.15);
        const double fadeStart = std::max(0.0, outDuration - fadeDur);
        postAudioFilters << QString("afade=t=out:st=%1:d=%2")
                                .arg(fadeStart, 0, 'f', 3)
                                .arg(fadeDur, 0, 'f', 3);
    }
    if (opts.normalizeLoudness)
        postAudioFilters << "loudnorm=I=-14:TP=-1.5:LRA=11";

    if (mixOriginal) {
        const QString origRef = opts.isolatedVocalsPath.isEmpty() ? QString("0:a:0") : QString("2:a:0");
        QString fc = QString("[%1]aresample=async=1:first_pts=0,volume=%2[orig];"
                             "[1:a:0]volume=%3[newa];"
                             "[orig][newa]amix=inputs=2:duration=first:dropout_transition=0:normalize=0")
                         .arg(origRef)
                         .arg(opts.originalVolume, 0, 'f', 3)
                         .arg(opts.newAudioVolume, 0, 'f', 3);
        if (!postAudioFilters.isEmpty())
            fc += "," + postAudioFilters.join(',');
        fc += "[aout]";

        args << "-filter_complex" << fc;
        args << "-map" << "0:v:0" << "-map" << "[aout]";
    } else {
        args << "-map" << "0:v:0" << "-map" << "1:a:0";
        QStringList af;
        if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
            af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
        af << postAudioFilters;
        if (!af.isEmpty())
            args << "-af" << af.join(',');
    }

    if (!vf.isEmpty())
        args << "-vf" << vf;

    if (needVideoEncode)
        args << "-c:v" << "libx264" << "-preset" << "medium" << "-crf" << "18" << "-pix_fmt" << "yuv420p";
    else
        args << "-c:v" << "copy";

    args << "-c:a" << "aac" << "-b:a" << "192k";
    if (trimmed && outDuration > 0.05)
        args << "-t" << QString::number(outDuration, 'f', 3);
    args << "-shortest" << "-movflags" << "+faststart";
    args << opts.tempOutputPath;
    return args;
}

QStringList Backend::buildYtDlpArgs(const QString &url, const QString &downloadsDir, const QString &target) {
    QStringList args{
        "--no-playlist",
        "--restrict-filenames",
        "-P", downloadsDir,
        "-o", "%(title).80s [%(id)s].%(ext)s",
        "--print", "after_move:filepath"
    };
    if (target == "audio") {
        args << "-x" << "--audio-format" << "m4a" << "--audio-quality" << "0";
    } else {
        args << "-f" << "bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/bv*+ba/b"
             << "--merge-output-format" << "mp4";
    }
    args << "--" << url.trimmed();
    return args;
}

void Backend::downloadFromUrl(const QString &url, const QString &target) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty() || (!trimmed.startsWith("http://") && !trimmed.startsWith("https://"))) {
        m_errorText = tr("Enter a valid http:// or https:// URL.");
        emit stateChanged();
        return;
    }
    if (!ytDlpAvailable()) {
        m_errorText = tr("yt-dlp is required to download URLs. Install yt-dlp first.");
        emit stateChanged();
        return;
    }
    if (m_downloading || m_exporting)
        return;

    QDir().mkpath(m_downloadsDir);
    const QString normTarget = (target == "audio") ? QString("audio") : QString("video");
    m_downloading = true;
    m_downloadTarget = normTarget;
    m_errorText.clear();
    m_statusText = (normTarget == "audio")
        ? tr("Downloading audio from URL…")
        : tr("Downloading video from URL…");
    emit stateChanged();

    m_downloadProcess.start(m_ytDlpBin, buildYtDlpArgs(trimmed, m_downloadsDir, normTarget));
}

void Backend::cancelDownload() {
    if (!m_downloading)
        return;
    m_downloadProcess.blockSignals(true);
    m_downloadProcess.kill();
    m_downloadProcess.waitForFinished(1500);
    m_downloadProcess.blockSignals(false);
    m_downloading = false;
    m_downloadTarget.clear();
    m_statusText = tr("Download cancelled.");
    emit stateChanged();
}

ExportOptions Backend::currentExportOptions(const QString &tempOutputPath, const QString &isolatedVocalsPath) const {
    ExportOptions opts;
    opts.videoPath = m_videoPath;
    opts.audioPath = m_audioPath;
    opts.tempOutputPath = tempOutputPath;
    opts.isolatedVocalsPath = isolatedVocalsPath;
    opts.videoWidth = m_videoWidth;
    opts.videoHeight = m_videoHeight;
    opts.videoDuration = m_videoDuration;
    opts.videoHasAudio = m_videoHasAudio;
    opts.videoTrimStart = m_videoTrimStart;
    opts.videoTrimEnd = m_videoTrimEnd;
    opts.audioStart = m_audioStart;
    opts.originalVolume = m_originalVolume;
    opts.newAudioVolume = m_newAudioVolume;
    opts.fadeIn = m_fadeIn;
    opts.fadeOut = m_fadeOut;
    opts.normalizeLoudness = m_normalizeLoudness;
    opts.enhanceVideo = m_enhanceVideo;
    opts.masks = m_masks;
    return opts;
}

QString Backend::findIsolatedVocalsWav(const QString &stemsDir) {
    if (stemsDir.isEmpty() || !QFileInfo::exists(stemsDir))
        return {};
    QString vocalMatch;
    QString fallbackWav;
    QDirIterator it(stemsDir, {"*.wav"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        const QString name = QFileInfo(p).fileName().toLower();
        if (name == "vocals.wav")
            return p;
        if (name.contains("vocal") && vocalMatch.isEmpty())
            vocalMatch = p;
        if (fallbackWav.isEmpty())
            fallbackWav = p;
    }
    return vocalMatch.isEmpty() ? fallbackWav : vocalMatch;
}

void Backend::finishExportFailure(const QString &message) {
    m_exporting = false;
    m_exportStage = ExportStage::Idle;
    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_pendingTempPath.clear();
    m_pendingDestPath.clear();
    m_exportWorkDir.reset();
    m_errorText = message;
    m_statusText.clear();
    emit stateChanged();
    emit exportFinished(false, {});
}

void Backend::startVocalSeparationStage() {
    if (!m_exportWorkDir) {
        finishExportFailure(tr("Temporary workspace unavailable for vocal isolation."));
        return;
    }
    const QString origWav = m_exportWorkDir->filePath("orig.wav");
    const QString stemsDir = m_exportWorkDir->filePath("stems");
    QDir().mkpath(stemsDir);

    m_exportStage = ExportStage::IsolatingVocals;
    m_statusText = tr("Removing background music with %1…").arg(m_vocalSeparatorTool);
    emit stateChanged();

    QStringList args;
    if (m_vocalSeparatorTool == "demucs") {
        args << "--two-stems=vocals" << "-o" << stemsDir << origWav;
    } else {
        args << "--single_stem" << "Vocals" << "--output_format" << "WAV"
             << "--output_dir" << stemsDir << origWav;
    }
    m_exportProcess.start(m_vocalSeparatorBin, args);
}

void Backend::startFinalMuxStage(const QString &isolatedVocalsPath) {
    m_exportStage = ExportStage::MuxingFinal;
    m_statusText = !isolatedVocalsPath.isEmpty()
        ? tr("Mixing isolated speech with new audio…")
        : (losslessVideo() ? tr("Swapping audio…") : tr("Rendering video & audio…"));
    emit stateChanged();

    const ExportOptions opts = currentExportOptions(m_pendingTempPath, isolatedVocalsPath);
    m_exportProcess.start(m_ffmpegBin, buildFfmpegArgs(opts));
}

void Backend::startExport(const QString &destinationPath) {
    if (!canExport())
        return;

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        m_errorText = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        emit stateChanged();
        return;
    }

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

    const bool runAiVocals = m_isolateVocals && m_videoHasAudio && m_originalVolume > 0.001;
    if (runAiVocals) {
        m_exportWorkDir = std::make_unique<QTemporaryDir>();
        if (!m_exportWorkDir->isValid()) {
            finishExportFailure(tr("Could not create temporary directory for vocal isolation."));
            return;
        }
        m_exportStage = ExportStage::ExtractingOriginalAudio;
        m_statusText = tr("Extracting original audio…");
        emit stateChanged();

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (effectiveDuration() > 0.05)
                extractArgs << "-t" << QString::number(effectiveDuration(), 'f', 3);
        }
        extractArgs << "-i" << m_videoPath
                    << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "44100" << "-ac" << "2"
                    << m_exportWorkDir->filePath("orig.wav");
        m_exportProcess.start(m_ffmpegBin, extractArgs);
        return;
    }

    startFinalMuxStage({});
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

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        if (errorOut) *errorOut = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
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

    QTemporaryDir workDir;
    QString isolatedVocalsPath;
    if (m_isolateVocals && m_videoHasAudio && m_originalVolume > 0.001) {
        const QString origWav = workDir.filePath("orig.wav");
        const QString stemsDir = workDir.filePath("stems");
        QDir().mkpath(stemsDir);

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (effectiveDuration() > 0.05)
                extractArgs << "-t" << QString::number(effectiveDuration(), 'f', 3);
        }
        extractArgs << "-i" << m_videoPath
                    << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "44100" << "-ac" << "2"
                    << origWav;

        QProcess pExtract;
        pExtract.start(m_ffmpegBin, extractArgs);
        if (!pExtract.waitForFinished(120000) || pExtract.exitCode() != 0 || !QFileInfo::exists(origWav)) {
            if (errorOut) *errorOut = QString::fromUtf8(pExtract.readAllStandardError()).trimmed();
            return false;
        }

        QStringList sepArgs;
        if (m_vocalSeparatorTool == "demucs")
            sepArgs << "--two-stems=vocals" << "-o" << stemsDir << origWav;
        else
            sepArgs << "--single_stem" << "Vocals" << "--output_format" << "WAV" << "--output_dir" << stemsDir << origWav;

        QProcess pSep;
        pSep.start(m_vocalSeparatorBin, sepArgs);
        if (!pSep.waitForFinished(300000) || pSep.exitCode() != 0) {
            if (errorOut) *errorOut = QString::fromUtf8(pSep.readAllStandardError()).trimmed();
            return false;
        }

        isolatedVocalsPath = findIsolatedVocalsWav(stemsDir);
        if (isolatedVocalsPath.isEmpty()) {
            if (errorOut) *errorOut = tr("Could not locate isolated vocals stem.");
            return false;
        }
    }

    QProcess proc;
    proc.start(m_ffmpegBin, buildFfmpegArgs(currentExportOptions(tempPath, isolatedVocalsPath)));
    if (!proc.waitForFinished(240000) || proc.exitCode() != 0 || !QFileInfo::exists(tempPath)) {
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
    if (m_exporting || m_downloading)
        return;

    if (m_waveformProcess.state() != QProcess::NotRunning) {
        m_waveformProcess.blockSignals(true);
        m_waveformProcess.kill();
        m_waveformProcess.waitForFinished(1000);
        m_waveformProcess.blockSignals(false);
    }

    m_videoPath.clear();
    m_videoDuration = 0.0;
    m_videoWidth = 0;
    m_videoHeight = 0;
    m_videoHasAudio = false;
    m_videoResolution.clear();
    m_videoThumbUrl = QUrl();
    m_videoTrimStart = 0.0;
    m_videoTrimEnd = 0.0;

    m_audioPath.clear();
    m_audioDuration = 0.0;
    m_audioInfo.clear();
    m_audioStart = 0.0;
    m_audioPeaks.clear();
    m_waveformLoading = false;

    m_originalVolume = 0.0;
    m_newAudioVolume = 1.0;
    m_fadeIn = false;
    m_fadeOut = false;
    m_normalizeLoudness = false;
    m_isolateVocals = false;
    m_enhanceVideo = false;
    m_masks.clear();
    m_maskUndoStack.clear();
    m_maskRedoStack.clear();

    m_outputPath.clear();
    m_statusText.clear();
    if (m_toolsAvailable)
        m_errorText.clear();

    emit trimChanged();
    emit waveformChanged();
    emit masksChanged();
    emit audioStartChanged();
    emit stateChanged();
}
