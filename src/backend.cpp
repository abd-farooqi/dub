#include "backend.h"
#include "filepicker.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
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

struct SpeedSegment {
    double start = 0.0;
    double end = 0.0;
    double speed = 1.0;
};

QList<SpeedSegment> buildSpeedSegments(const ExportOptions &opts) {
    QList<SpeedSegment> segs;
    const double trimDur = Backend::computeTrimmedDuration(opts);
    if (!opts.speedRampEnabled || trimDur <= 0.2)
        return segs;

    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
    const double rSpeed = std::clamp(opts.rampSpeed, 0.25, 0.75);
    const double rStart = std::clamp(opts.rampStart, 0.0, trimDur);
    const double rEnd = std::clamp(opts.rampEnd, rStart, trimDur);
    if (rEnd - rStart <= 0.05)
        return segs;

    if (rStart > 0.05)
        segs.append({0.0, rStart, baseSpeed});
    segs.append({rStart, rEnd, rSpeed});
    if (trimDur - rEnd > 0.05)
        segs.append({rEnd, trimDur, baseSpeed});
    return segs;
}

bool parseAspectRatio(const QString &ratio, double *numOut, double *denOut) {
    if (ratio == "9:16") {
        *numOut = 9.0; *denOut = 16.0; return true;
    }
    if (ratio == "4:5") {
        *numOut = 4.0; *denOut = 5.0; return true;
    }
    if (ratio == "1:1") {
        *numOut = 1.0; *denOut = 1.0; return true;
    }
    if (ratio == "16:9") {
        *numOut = 16.0; *denOut = 9.0; return true;
    }
    return false;
}

int makeEven(int v, int minimum = 2) {
    int e = v - (v % 2);
    return std::max(minimum, e);
}

QString colorPresetFilter(const QString &preset) {
    if (preset == "warm")
        return "colorbalance=rs=0.06:gs=0.02:bs=-0.06:rm=0.04:bm=-0.04,eq=saturation=1.10:contrast=1.03";
    if (preset == "moody")
        return "colorbalance=rs=-0.04:gs=-0.02:bs=0.06:rm=-0.03:bm=0.05,eq=contrast=1.12:brightness=-0.04:saturation=0.82";
    if (preset == "vivid")
        return "eq=saturation=1.32:contrast=1.08:brightness=0.02";
    if (preset == "crisp")
        return "eq=contrast=1.10:saturation=1.05:gamma=0.96,unsharp=3:3:0.5:3:3:0.0";
    if (preset == "bw")
        return "hue=s=0,eq=contrast=1.14";
    return {};
}

struct CachedCapabilities {
    bool vidstab = false;
    QString hwEncoder;
    QString vaapiDevice;
};

QHash<QString, CachedCapabilities> &capabilityCache() {
    static QHash<QString, CachedCapabilities> cache;
    return cache;
}

QString findVaapiRenderDevice() {
    if (QFileInfo::exists("/dev/dri/renderD128"))
        return "/dev/dri/renderD128";
    QDir dri("/dev/dri");
    if (!dri.exists())
        return {};
    const QStringList entries = dri.entryList({"renderD*"}, QDir::System | QDir::Readable, QDir::Name);
    if (!entries.isEmpty())
        return "/dev/dri/" + entries.first();
    return {};
}

bool testEncoderLaunch(const QString &ffmpegBin, const QStringList &extraArgs) {
    QProcess proc;
    QStringList args{"-hide_banner", "-v", "error", "-y"};
    args << extraArgs;
    args << "-f" << "null" << "-";
    proc.start(ffmpegBin, args);
    return proc.waitForFinished(4000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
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
    m_lastSubtitleDir = m_downloadsDir;
    m_toolsAvailable = !m_ffmpegBin.isEmpty() && !m_ffprobeBin.isEmpty();
    detectVocalSeparator();
    detectFfmpegCapabilities();

    if (!m_toolsAvailable) {
        m_errorText = tr("ffmpeg and ffprobe are required. Install ffmpeg to swap audio.");
    }

    // Export process handles vidstab pass 1, AI vocal isolation, and final mux with GPU fallback.
    connect(&m_exportProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_exporting)
            return;

        if (m_exportStage == ExportStage::StabilizingPass1) {
            if (code != 0 || status != QProcess::NormalExit || m_pendingTrfPath.isEmpty() ||
                !QFileInfo::exists(m_pendingTrfPath)) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Video stabilization analysis failed (exit code %1).").arg(code)
                    : tr("Video stabilization failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startAudioPrepOrFinalMux();
            return;
        }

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
            m_pendingVocalsPath = vocalsWav;
            startFinalMuxStage(vocalsWav, true);
            return;
        }

        // ExportStage::MuxingFinal — retry once with software libx264 if GPU encoding fails.
        if ((code != 0 || status != QProcess::NormalExit || !QFileInfo::exists(m_pendingTempPath)) &&
            m_tryingHardwareEncode) {
            QFile::remove(m_pendingTempPath);
            m_tryingHardwareEncode = false;
            m_statusText = tr("Hardware encode failed — retrying with libx264…");
            emit stateChanged();
            startFinalMuxStage(m_pendingVocalsPath, false);
            return;
        }

        const QString tempPath = m_pendingTempPath;
        const QString destPath = m_pendingDestPath;
        m_exporting = false;
        m_exportStage = ExportStage::Idle;
        m_tryingHardwareEncode = false;
        m_pendingTempPath.clear();
        m_pendingDestPath.clear();
        m_pendingTrfPath.clear();
        m_pendingVocalsPath.clear();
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

    // Async 720p preview render cache for heavy FFmpeg-only effects.
    connect(&m_previewProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_renderingPreview)
            return;

        if (m_previewStage == PreviewStage::StabilizingPass1) {
            if (code != 0 || status != QProcess::NormalExit || m_previewPendingTrfPath.isEmpty() ||
                !QFileInfo::exists(m_previewPendingTrfPath)) {
                const QString stderrText = QString::fromUtf8(m_previewProcess.readAllStandardError()).trimmed();
                finishPreviewFailure(stderrText.isEmpty()
                    ? tr("Preview render failed (exit code %1).").arg(code)
                    : tr("Preview render failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startPreviewFinalPass();
            return;
        }

        const QString outPath = m_previewPendingPath;
        m_renderingPreview = false;
        m_previewStage = PreviewStage::Idle;
        m_previewPendingPath.clear();
        m_previewPendingTrfPath.clear();

        if (code != 0 || status != QProcess::NormalExit || outPath.isEmpty() || !QFileInfo::exists(outPath)) {
            if (!outPath.isEmpty())
                QFile::remove(outPath);
            const QString stderrText = QString::fromUtf8(m_previewProcess.readAllStandardError()).trimmed();
            m_errorText = stderrText.isEmpty()
                ? tr("Preview render failed (exit code %1).").arg(code)
                : tr("Preview render failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit previewCacheChanged();
            emit stateChanged();
            emit previewRenderFinished(false, {});
            return;
        }

        if (!m_previewCachePath.isEmpty() && m_previewCachePath != outPath)
            QFile::remove(m_previewCachePath);
        m_previewCachePath = outPath;
        m_previewCacheUrl = QUrl::fromLocalFile(outPath);
        generatePreviewThumbnail(outPath);
        m_errorText.clear();
        m_statusText = tr("Rendered 720p preview ready");
        emit previewCacheChanged();
        emit stateChanged();
        emit previewRenderFinished(true, m_previewCacheUrl);
    });

    connect(&m_previewProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_renderingPreview)
            return;
        finishPreviewFailure(tr("Failed to launch ffmpeg."));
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
    stopProc(m_previewProcess);
    stopProc(m_waveformProcess);
    stopProc(m_downloadProcess);

    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_exportWorkDir.reset();
    m_previewCacheDir.reset();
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

bool Backend::probeFilterAvailable(const QString &ffmpegBin, const QString &filterName) {
    if (ffmpegBin.isEmpty() || filterName.isEmpty())
        return false;
    QProcess proc;
    proc.start(ffmpegBin, {"-hide_banner", "-filters"});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
        return false;
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    const QRegularExpression re(QString("\\b%1\\b").arg(QRegularExpression::escape(filterName)));
    return re.match(out).hasMatch();
}

QString Backend::detectHardwareEncoder(const QString &ffmpegBin, QString *vaapiDeviceOut) {
    if (vaapiDeviceOut)
        vaapiDeviceOut->clear();
    if (ffmpegBin.isEmpty())
        return {};

    QProcess proc;
    proc.start(ffmpegBin, {"-hide_banner", "-encoders"});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
        return {};
    const QString encoders = QString::fromUtf8(proc.readAllStandardOutput());

    // 1. NVIDIA NVENC (verify actual driver/GPU presence and launch).
    if (encoders.contains("h264_nvenc") && QFileInfo::exists("/dev/nvidiactl")) {
        if (testEncoderLaunch(ffmpegBin, {
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-c:v", "h264_nvenc"
            })) {
            return "h264_nvenc";
        }
    }

    // 2. VAAPI (Intel / AMD GPU via /dev/dri/renderD*).
    if (encoders.contains("h264_vaapi")) {
        const QString dev = findVaapiRenderDevice();
        if (!dev.isEmpty() && testEncoderLaunch(ffmpegBin, {
                "-vaapi_device", dev,
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-vf", "format=nv12,hwupload",
                "-c:v", "h264_vaapi"
            })) {
            if (vaapiDeviceOut)
                *vaapiDeviceOut = dev;
            return "h264_vaapi";
        }
    }

    // 3. Intel Quick Sync Video.
    if (encoders.contains("h264_qsv")) {
        if (testEncoderLaunch(ffmpegBin, {
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-c:v", "h264_qsv"
            })) {
            return "h264_qsv";
        }
    }

    return {};
}

void Backend::detectFfmpegCapabilities() {
    m_vidstabAvailable = false;
    m_hwEncoderName.clear();
    m_vaapiDevice.clear();
    if (m_ffmpegBin.isEmpty())
        return;

    auto &cache = capabilityCache();
    auto it = cache.constFind(m_ffmpegBin);
    if (it != cache.constEnd()) {
        m_vidstabAvailable = it->vidstab;
        m_hwEncoderName = it->hwEncoder;
        m_vaapiDevice = it->vaapiDevice;
        return;
    }

    CachedCapabilities caps;
    // Query filters once to detect both vidstabdetect and vidstabtransform.
    QProcess fProc;
    fProc.start(m_ffmpegBin, {"-hide_banner", "-filters"});
    if (fProc.waitForFinished(5000) && fProc.exitCode() == 0) {
        const QString out = QString::fromUtf8(fProc.readAllStandardOutput());
        caps.vidstab = out.contains("vidstabdetect") && out.contains("vidstabtransform");
    }

    caps.hwEncoder = detectHardwareEncoder(m_ffmpegBin, &caps.vaapiDevice);
    cache.insert(m_ffmpegBin, caps);

    m_vidstabAvailable = caps.vidstab;
    m_hwEncoderName = caps.hwEncoder;
    m_vaapiDevice = caps.vaapiDevice;
}

QString Backend::videoName() const {
    return m_videoPath.isEmpty() ? QString() : QFileInfo(m_videoPath).fileName();
}

QString Backend::audioName() const {
    return m_audioPath.isEmpty() ? QString() : QFileInfo(m_audioPath).fileName();
}

QString Backend::subtitleName() const {
    return m_subtitlePath.isEmpty() ? QString() : QFileInfo(m_subtitlePath).fileName();
}

QString Backend::outputName() const {
    return m_outputPath.isEmpty() ? QString() : QFileInfo(m_outputPath).fileName();
}

QString Backend::defaultOutputName() const {
    if (m_videoPath.isEmpty())
        return {};
    return QFileInfo(defaultOutputPath(m_videoPath, hasAudio())).fileName();
}

double Backend::computeTrimmedDuration(const ExportOptions &opts) {
    if (opts.videoDuration <= 0.0)
        return 0.0;
    const double start = std::clamp(opts.videoTrimStart, 0.0, opts.videoDuration);
    const double end = (opts.videoTrimEnd > start)
        ? std::min(opts.videoDuration, opts.videoTrimEnd)
        : opts.videoDuration;
    return std::max(0.0, end - start);
}

double Backend::computeEffectiveDuration(const ExportOptions &opts) {
    const double trimDur = computeTrimmedDuration(opts);
    if (trimDur <= 0.0)
        return 0.0;

    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
    double spedDur = trimDur / baseSpeed;

    const QList<SpeedSegment> segs = buildSpeedSegments(opts);
    if (!segs.isEmpty()) {
        spedDur = 0.0;
        for (const SpeedSegment &seg : segs)
            spedDur += std::max(0.0, seg.end - seg.start) / seg.speed;
    }

    if (opts.playbackMode == "boomerang")
        spedDur *= 2.0;

    const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
    const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
    return spedDur + fStart + fEnd;
}

bool Backend::hasVideoEdits(const ExportOptions &opts) {
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    if (trimmed || !opts.masks.isEmpty() || opts.enhanceVideo)
        return true;
    if (std::abs(opts.playbackSpeed - 1.0) > 0.005)
        return true;
    if (opts.speedRampEnabled && !buildSpeedSegments(opts).isEmpty())
        return true;
    if (opts.aspectRatio != "original" && !opts.aspectRatio.isEmpty())
        return true;
    if (opts.flipHorizontal || (opts.rotateDegrees % 360) != 0)
        return true;
    if (opts.videoFadeIn || opts.videoFadeOut)
        return true;
    if (opts.colorPreset != "none" && !opts.colorPreset.isEmpty())
        return true;
    if (opts.vignette)
        return true;
    if (opts.playbackMode == "reverse" || opts.playbackMode == "boomerang")
        return true;
    if (opts.freezeStartSec > 0.01 || opts.freezeEndSec > 0.01)
        return true;
    if (opts.stabilizeVideo)
        return true;
    if (!opts.overlayText.trimmed().isEmpty() || !opts.subtitlePath.trimmed().isEmpty())
        return true;
    return false;
}

bool Backend::losslessVideo() const {
    return !hasVideoEdits(currentExportOptions({}));
}

int Backend::activeEditCount() const {
    int count = 0;
    if (std::abs(m_playbackSpeed - 1.0) > 0.005) ++count;
    if (m_speedRampEnabled) ++count;
    if (m_aspectRatio != "original") ++count;
    if (m_flipHorizontal) ++count;
    if (m_rotateDegrees != 0) ++count;
    if (m_videoFadeIn || m_videoFadeOut) ++count;
    if (m_colorPreset != "none") ++count;
    if (m_vignette) ++count;
    if (m_playbackMode != "normal") ++count;
    if (m_freezeStartSec > 0.01 || m_freezeEndSec > 0.01) ++count;
    if (m_stabilizeVideo) ++count;
    if (!m_overlayText.trimmed().isEmpty()) ++count;
    if (!m_subtitlePath.trimmed().isEmpty()) ++count;
    if (m_useHardwareEncode && hwEncoderAvailable()) ++count;
    return count;
}

bool Backend::hasHeavyEffects() const {
    if (!m_masks.isEmpty())
        return true;
    if (m_smoothSlowMo == "optical" && (m_playbackSpeed < 0.99 || m_speedRampEnabled))
        return true;
    if (m_stabilizeVideo)
        return true;
    if (m_playbackMode == "reverse" || m_playbackMode == "boomerang")
        return true;
    if (!m_subtitlePath.trimmed().isEmpty())
        return true;
    return false;
}

double Backend::trimmedDuration() const {
    if (m_videoDuration <= 0.0)
        return 0.0;
    const double end = m_videoTrimEnd > m_videoTrimStart ? m_videoTrimEnd : m_videoDuration;
    return std::max(0.0, end - m_videoTrimStart);
}

double Backend::effectiveDuration() const {
    return computeEffectiveDuration(currentExportOptions({}));
}

bool Backend::hasVideoTrim() const {
    if (m_videoDuration <= 0.1)
        return false;
    return m_videoTrimStart > 0.05 || (m_videoTrimEnd > 0.0 && m_videoTrimEnd < m_videoDuration - 0.05);
}

void Backend::clampRampToTrim() {
    const double dur = trimmedDuration();
    if (dur <= 0.2) {
        m_rampStart = 0.0;
        m_rampEnd = 0.0;
        return;
    }
    const double minSpan = std::min(0.25, dur);
    if (m_rampEnd <= m_rampStart + 0.05 || m_rampEnd > dur) {
        if (m_rampStart <= 0.01 && m_rampEnd <= 0.01) {
            // Initialize to a sensible middle third when enabling speed ramp for the first time.
            m_rampStart = dur * 0.30;
            m_rampEnd = std::max(m_rampStart + minSpan, dur * 0.65);
        }
        m_rampStart = std::clamp(m_rampStart, 0.0, std::max(0.0, dur - minSpan));
        m_rampEnd = std::clamp(m_rampEnd, m_rampStart + minSpan, dur);
    }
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

    const bool wasLossless = losslessVideo();
    m_videoTrimStart = s;
    m_videoTrimEnd = e;
    clampRampToTrim();
    invalidatePreviewCache();
    emit trimChanged();
    emit effectiveDurationChanged();
    if (wasLossless != losslessVideo() || m_speedRampEnabled)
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
    invalidatePreviewCache();
    emit stateChanged();
}

// --- 10 quick video editing setters ---

void Backend::setPlaybackSpeed(double speed) {
    const double clamped = std::clamp(speed, 0.25, 2.0);
    if (std::abs(clamped - m_playbackSpeed) < 0.005)
        return;
    m_playbackSpeed = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setSmoothSlowMo(const QString &mode) {
    const QString norm = (mode == "blend" || mode == "optical") ? mode : QString("off");
    if (m_smoothSlowMo == norm)
        return;
    m_smoothSlowMo = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSpeedRampEnabled(bool enabled) {
    if (m_speedRampEnabled == enabled)
        return;
    m_speedRampEnabled = enabled;
    if (m_speedRampEnabled)
        clampRampToTrim();
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setRampStart(double seconds) {
    setRampRange(seconds, m_rampEnd);
}

void Backend::setRampEnd(double seconds) {
    setRampRange(m_rampStart, seconds);
}

void Backend::setRampRange(double startSeconds, double endSeconds) {
    const double dur = trimmedDuration();
    if (dur <= 0.2)
        return;
    const double minSpan = std::min(0.25, dur);
    double s = std::clamp(startSeconds, 0.0, std::max(0.0, dur - minSpan));
    double e = std::clamp(endSeconds, minSpan, dur);
    if (e - s < minSpan) {
        if (std::abs(s - m_rampStart) > std::abs(e - m_rampEnd))
            s = std::max(0.0, e - minSpan);
        else
            e = std::min(dur, s + minSpan);
    }
    if (std::abs(s - m_rampStart) < 0.01 && std::abs(e - m_rampEnd) < 0.01)
        return;
    m_rampStart = s;
    m_rampEnd = e;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setRampSpeed(double speed) {
    const double clamped = std::clamp(speed, 0.25, 0.75);
    if (std::abs(clamped - m_rampSpeed) < 0.005)
        return;
    m_rampSpeed = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setAspectRatio(const QString &ratio) {
    static const QStringList valid{"original", "9:16", "4:5", "1:1", "16:9"};
    const QString norm = valid.contains(ratio) ? ratio : QString("original");
    if (m_aspectRatio == norm)
        return;
    m_aspectRatio = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setReframeMode(const QString &mode) {
    const QString norm = (mode == "blur") ? QString("blur") : QString("crop");
    if (m_reframeMode == norm)
        return;
    m_reframeMode = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setReframeOffset(double offset) {
    const double clamped = std::clamp(offset, -1.0, 1.0);
    if (std::abs(clamped - m_reframeOffset) < 0.005)
        return;
    m_reframeOffset = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setFlipHorizontal(bool enabled) {
    if (m_flipHorizontal == enabled)
        return;
    m_flipHorizontal = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setRotateDegrees(int degrees) {
    int norm = ((degrees % 360) + 360) % 360;
    if (norm != 0 && norm != 90 && norm != 180 && norm != 270)
        norm = 0;
    if (m_rotateDegrees == norm)
        return;
    m_rotateDegrees = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::rotateClockwise() {
    setRotateDegrees((m_rotateDegrees + 90) % 360);
}

void Backend::setVideoFadeIn(bool enabled) {
    if (m_videoFadeIn == enabled)
        return;
    m_videoFadeIn = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setVideoFadeOut(bool enabled) {
    if (m_videoFadeOut == enabled)
        return;
    m_videoFadeOut = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorPreset(const QString &preset) {
    static const QStringList valid{"none", "warm", "moody", "vivid", "crisp", "bw"};
    const QString norm = valid.contains(preset) ? preset : QString("none");
    if (m_colorPreset == norm)
        return;
    m_colorPreset = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setVignette(bool enabled) {
    if (m_vignette == enabled)
        return;
    m_vignette = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setPlaybackMode(const QString &mode) {
    const QString norm = (mode == "reverse" || mode == "boomerang") ? mode : QString("normal");
    if (m_playbackMode == norm)
        return;
    m_playbackMode = norm;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setFreezeStartSec(double seconds) {
    const double clamped = std::clamp(seconds, 0.0, 3.0);
    if (std::abs(clamped - m_freezeStartSec) < 0.01)
        return;
    m_freezeStartSec = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setFreezeEndSec(double seconds) {
    const double clamped = std::clamp(seconds, 0.0, 3.0);
    if (std::abs(clamped - m_freezeEndSec) < 0.01)
        return;
    m_freezeEndSec = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setStabilizeVideo(bool enabled) {
    if (enabled && !m_vidstabAvailable) {
        m_stabilizeVideo = false;
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }
    if (m_stabilizeVideo == enabled)
        return;
    m_stabilizeVideo = enabled;
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::setOverlayText(const QString &text) {
    if (m_overlayText == text)
        return;
    m_overlayText = text;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setOverlayPosition(const QString &position) {
    const QString norm = (position == "top" || position == "center") ? position : QString("bottom");
    if (m_overlayPosition == norm)
        return;
    m_overlayPosition = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSubtitlePath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearSubtitle();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("Subtitle file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    if (m_subtitlePath == absPath)
        return;
    m_subtitlePath = absPath;
    m_lastSubtitleDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::pickSubtitle() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Subtitle File"),
        tr("Subtitle files"),
        {"*.srt", "*.ass", "*.ssa"},
        m_lastSubtitleDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setSubtitlePath(path);
        });
}

void Backend::clearSubtitle() {
    if (m_subtitlePath.isEmpty())
        return;
    m_subtitlePath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setUseHardwareEncode(bool enabled) {
    if (enabled && !hwEncoderAvailable()) {
        m_useHardwareEncode = false;
        emit stateChanged();
        return;
    }
    if (m_useHardwareEncode == enabled)
        return;
    m_useHardwareEncode = enabled;
    emit stateChanged();
}

void Backend::resetVideoEdits() {
    m_playbackSpeed = 1.0;
    m_smoothSlowMo = "off";
    m_speedRampEnabled = false;
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    m_rampSpeed = 0.5;
    m_aspectRatio = "original";
    m_reframeMode = "crop";
    m_reframeOffset = 0.0;
    m_flipHorizontal = false;
    m_rotateDegrees = 0;
    m_videoFadeIn = false;
    m_videoFadeOut = false;
    m_colorPreset = "none";
    m_vignette = false;
    m_playbackMode = "normal";
    m_freezeStartSec = 0.0;
    m_freezeEndSec = 0.0;
    m_stabilizeVideo = false;
    m_overlayText.clear();
    m_overlayPosition = "bottom";
    m_subtitlePath.clear();
    m_useHardwareEncode = false;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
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
    invalidatePreviewCache();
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
            invalidatePreviewCache();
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
            invalidatePreviewCache();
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
    invalidatePreviewCache();
    emit masksChanged();
    emit stateChanged();
}

void Backend::undoMask() {
    if (m_maskUndoStack.isEmpty())
        return;
    const bool wasEmpty = m_masks.isEmpty();
    m_maskRedoStack.append(m_masks);
    m_masks = m_maskUndoStack.takeLast();
    invalidatePreviewCache();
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
    invalidatePreviewCache();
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
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    if (m_speedRampEnabled)
        clampRampToTrim();
    m_masks.clear();
    m_maskUndoStack.clear();
    m_maskRedoStack.clear();

    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();

    invalidatePreviewCache();
    generateThumbnail(m_videoPath);
    emit trimChanged();
    emit effectiveDurationChanged();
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

QString Backend::defaultOutputPath(const QString &videoPath, bool hasReplacementAudio) {
    const QFileInfo fi(videoPath);
    const QString suffix = hasReplacementAudio ? QString("_dubbed.mp4") : QString("_edited.mp4");
    return fi.absolutePath() + "/" + fi.completeBaseName() + suffix;
}

QString Backend::escapeFilterValue(const QString &value) {
    // Escapes a file path or value placed inside single quotes in FFmpeg filter options
    // (subtitles='...', vidstabtransform=input='...').
    QString out;
    out.reserve(value.size() + 16);
    for (const QChar c : value) {
        if (c == '\\')
            out += "\\\\\\\\";
        else if (c == '\'')
            out += "'\\\\\\''";
        else if (c == ':')
            out += "\\:";
        else if (c == '[')
            out += "\\[";
        else if (c == ']')
            out += "\\]";
        else
            out += c;
    }
    return out;
}

QString Backend::escapeDrawtextText(const QString &text) {
    // Escapes text placed inside drawtext=text='...' (colon, backslash, apostrophe, percent).
    QString out;
    out.reserve(text.size() + 16);
    for (const QChar c : text) {
        if (c == '\\')
            out += "\\\\\\\\";
        else if (c == '\'')
            out += "'\\\\\\''";
        else if (c == ':')
            out += "\\:";
        else if (c == '%')
            out += "\\%";
        else if (c == '\n')
            out += "\\n";
        else
            out += c;
    }
    return out;
}

QString Backend::buildAtempoChain(double speed) {
    const double clamped = std::clamp(speed, 0.25, 2.0);
    if (std::abs(clamped - 1.0) < 0.005)
        return {};
    QStringList filters;
    double rem = clamped;
    while (rem < 0.5 - 1e-6) {
        filters << "atempo=0.5";
        rem /= 0.5;
    }
    while (rem > 2.0 + 1e-6) {
        filters << "atempo=2.0";
        rem /= 2.0;
    }
    filters << QString("atempo=%1").arg(rem, 0, 'f', 4);
    return filters.join(',');
}

QString Backend::buildVideoFilterGraph(const ExportOptions &opts, const QString &inLabel,
                                       const QString &outLabel, bool *isComplexOut,
                                       bool includeVaapiUpload) {
    QStringList graphSegments;
    QStringList linear;
    QString cur = inLabel;
    bool isComplex = false;

    const auto flushLinear = [&](const QString &nextLabel) {
        if (!linear.isEmpty()) {
            graphSegments << QString("%1%2%3").arg(cur, linear.join(','), nextLabel);
            linear.clear();
            cur = nextLabel;
        }
    };

    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;

    // 1. Stabilization pass 2 (after trim, before delogo/geometry).
    if (opts.stabilizeVideo && !opts.vidstabTrfPath.isEmpty()) {
        linear << QString("vidstabtransform=input='%1':smoothing=10:zoom=2")
                      .arg(escapeFilterValue(opts.vidstabTrfPath));
    }

    // 2. Delogo masks at original coordinates before any transform or upscale.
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
        linear << filter;
    }

    // 3. Flip / Rotate.
    if (opts.flipHorizontal)
        linear << "hflip";
    const int rot = ((opts.rotateDegrees % 360) + 360) % 360;
    if (rot == 90)
        linear << "transpose=1";
    else if (rot == 180)
        linear << "hflip,vflip";
    else if (rot == 270)
        linear << "transpose=2";

    // 4. Aspect ratio / Reframe (Crop & Fill or Blur Background).
    double arNum = 0.0, arDen = 0.0;
    if (parseAspectRatio(opts.aspectRatio, &arNum, &arDen)) {
        const double targetAR = arNum / arDen;
        const int effW = (rot == 90 || rot == 270) ? opts.videoHeight : opts.videoWidth;
        const int effH = (rot == 90 || rot == 270) ? opts.videoWidth : opts.videoHeight;

        if (opts.reframeMode == "blur") {
            isComplex = true;
            flushLinear("[vpre_ar]");

            int outW = 1080, outH = 1920;
            if (effW > 0 && effH > 0) {
                const double srcAR = static_cast<double>(effW) / static_cast<double>(effH);
                if (srcAR > targetAR) {
                    outW = makeEven(effW);
                    outH = makeEven(static_cast<int>(std::lround(outW / targetAR)));
                } else {
                    outH = makeEven(effH);
                    outW = makeEven(static_cast<int>(std::lround(outH * targetAR)));
                }
            } else {
                if (opts.aspectRatio == "9:16") { outW = 1080; outH = 1920; }
                else if (opts.aspectRatio == "4:5") { outW = 1080; outH = 1350; }
                else if (opts.aspectRatio == "1:1") { outW = 1080; outH = 1080; }
                else { outW = 1920; outH = 1080; }
            }

            graphSegments << QString("%1split=2[vbg0][vfg0]").arg(cur);
            graphSegments << QString("[vbg0]scale=%1:%2:force_original_aspect_ratio=increase,"
                                     "crop=%1:%2,gblur=sigma=24,setsar=1[vbg]")
                                 .arg(outW).arg(outH);
            graphSegments << QString("[vfg0]scale=%1:%2:force_original_aspect_ratio=decrease,"
                                     "setsar=1[vfg]")
                                 .arg(outW).arg(outH);
            graphSegments << "[vbg][vfg]overlay=(W-w)/2:(H-h)/2[var]";
            cur = "[var]";
        } else {
            const double offset = std::clamp(opts.reframeOffset, -1.0, 1.0);
            if (effW > 0 && effH > 0) {
                const double srcAR = static_cast<double>(effW) / static_cast<double>(effH);
                int cropW = effW, cropH = effH, cropX = 0, cropY = 0;
                if (srcAR > targetAR) {
                    cropH = makeEven(effH);
                    cropW = std::min(effW, makeEven(static_cast<int>(std::lround(cropH * targetAR))));
                    const int maxX = std::max(0, effW - cropW);
                    cropX = std::clamp(static_cast<int>(std::lround(maxX * (offset + 1.0) * 0.5)), 0, maxX);
                    cropY = std::max(0, (effH - cropH) / 2);
                } else {
                    cropW = makeEven(effW);
                    cropH = std::min(effH, makeEven(static_cast<int>(std::lround(cropW / targetAR))));
                    const int maxY = std::max(0, effH - cropH);
                    cropX = std::max(0, (effW - cropW) / 2);
                    cropY = std::clamp(static_cast<int>(std::lround(maxY * (offset + 1.0) * 0.5)), 0, maxY);
                }
                linear << QString("crop=w=%1:h=%2:x=%3:y=%4,setsar=1")
                              .arg(cropW).arg(cropH).arg(cropX).arg(cropY);
            } else {
                // Expression fallback when video dimensions aren't supplied.
                const double factor = (offset + 1.0) * 0.5;
                linear << QString("crop=w='if(gt(iw/ih,%1/%2),trunc(ih*%1/%2/2)*2,trunc(iw/2)*2)':"
                                  "h='if(gt(iw/ih,%1/%2),trunc(ih/2)*2,trunc(iw*%2/%1/2)*2)':"
                                  "x='(iw-ow)*%3':y='(ih-oh)*%3',setsar=1")
                              .arg(arNum, 0, 'f', 0)
                              .arg(arDen, 0, 'f', 0)
                              .arg(factor, 0, 'f', 3);
            }
        }
    }

    // 5. Enhance / 1080p.
    if (opts.enhanceVideo) {
        linear << "hqdn3d=1.5:1.5:6:6";
        linear << "scale=w='if(gt(ih,iw),max(iw,1080),-2)':h='if(gt(ih,iw),-2,max(ih,1080))':flags=lanczos";
        linear << "unsharp=5:5:0.7:5:5:0.0";
        linear << "eq=contrast=1.04:saturation=1.06:brightness=0.01";
    }

    // 6. Speed / Slow-Mo / Smooth-Interp / 1-Segment Speed Ramp.
    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
    const QList<SpeedSegment> rampSegs = buildSpeedSegments(opts);
    const bool useBlend = (opts.smoothSlowMo == "blend");
    const bool useOptical = (opts.smoothSlowMo == "optical");

    if (rampSegs.size() >= 2) {
        isComplex = true;
        flushLinear("[vpre_spd]");

        QStringList splitLabels;
        for (int i = 0; i < rampSegs.size(); ++i)
            splitLabels << QString("[vs%1]").arg(i);
        graphSegments << QString("%1split=%2%3").arg(cur).arg(rampSegs.size()).arg(splitLabels.join(""));

        const bool anySmooth = useBlend || useOptical;
        QStringList concatInputs;
        for (int i = 0; i < rampSegs.size(); ++i) {
            const SpeedSegment &seg = rampSegs.at(i);
            QStringList segFilters;
            segFilters << QString("trim=start=%1:end=%2")
                              .arg(seg.start, 0, 'f', 3)
                              .arg(seg.end, 0, 'f', 3);
            if (std::abs(seg.speed - 1.0) > 0.005)
                segFilters << QString("setpts=(PTS-STARTPTS)/%1").arg(seg.speed, 0, 'f', 4);
            else
                segFilters << "setpts=PTS-STARTPTS";

            if (anySmooth) {
                if (seg.speed < 0.99) {
                    if (useOptical)
                        segFilters << "minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:vsbmc=1" << "fps=60";
                    else
                        segFilters << "framerate=fps=60" << "fps=60";
                } else {
                    segFilters << "fps=60";
                }
            }
            const QString outSeg = QString("[vr%1]").arg(i);
            graphSegments << QString("%1%2%3").arg(splitLabels.at(i), segFilters.join(','), outSeg);
            concatInputs << outSeg;
        }
        graphSegments << QString("%1concat=n=%2:v=1:a=0[vspd]")
                             .arg(concatInputs.join("")).arg(rampSegs.size());
        cur = "[vspd]";
    } else {
        const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : baseSpeed;
        if (std::abs(spd - 1.0) > 0.005) {
            linear << QString("setpts=PTS/%1").arg(spd, 0, 'f', 4);
            if (spd < 0.99) {
                // Normalize frame rate with fps=60 right after interpolation so downstream tpad/concat keep exact duration.
                if (useOptical)
                    linear << "minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:vsbmc=1" << "fps=60";
                else if (useBlend)
                    linear << "framerate=fps=60" << "fps=60";
            }
        }
    }

    // 7. Reverse / Boomerang.
    if (opts.playbackMode == "reverse") {
        linear << "reverse";
    } else if (opts.playbackMode == "boomerang") {
        isComplex = true;
        flushLinear("[vpre_bm]");
        graphSegments << QString("%1split=2[vbmf][vbmr0]").arg(cur);
        graphSegments << "[vbmr0]reverse[vbmr]";
        graphSegments << "[vbmf][vbmr]concat=n=2:v=1:a=0[vbm]";
        cur = "[vbm]";
    }

    // 8. Freeze Frame Hold (tpad).
    const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
    const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
    if (fStart > 0.01 || fEnd > 0.01) {
        QStringList tpadParts;
        if (fStart > 0.01)
            tpadParts << QString("start_duration=%1:start_mode=clone").arg(fStart, 0, 'f', 3);
        if (fEnd > 0.01)
            tpadParts << QString("stop_duration=%1:stop_mode=clone").arg(fEnd, 0, 'f', 3);
        linear << ("tpad=" + tpadParts.join(':'));
    }

    // 9. Color Preset / Vignette.
    const QString colorF = colorPresetFilter(opts.colorPreset);
    if (!colorF.isEmpty())
        linear << colorF;
    if (opts.vignette)
        linear << "vignette=PI/4";

    // 10. Video Fade In / Out (using final post-speed/boomerang/freeze duration).
    const double finalDur = computeEffectiveDuration(opts);
    if (opts.videoFadeIn && finalDur > 0.5) {
        const double fadeDur = std::min(0.4, finalDur * 0.25);
        linear << QString("fade=t=in:st=0:d=%1").arg(fadeDur, 0, 'f', 3);
    }
    if (opts.videoFadeOut && finalDur > 0.8) {
        const double fadeDur = std::min(0.5, finalDur * 0.15);
        const double fadeStart = std::max(0.0, finalDur - fadeDur);
        linear << QString("fade=t=out:st=%1:d=%2")
                      .arg(fadeStart, 0, 'f', 3)
                      .arg(fadeDur, 0, 'f', 3);
    }

    // 11. Quick Text Overlay & Subtitle Burn-In.
    const QString textTrimmed = opts.overlayText.trimmed();
    if (!textTrimmed.isEmpty()) {
        QString yExpr = "h-text_h-h*0.08";
        if (opts.overlayPosition == "top")
            yExpr = "h*0.08";
        else if (opts.overlayPosition == "center")
            yExpr = "(h-text_h)/2";
        linear << QString("drawtext=text='%1':font='Sans Bold':fontsize=max(24\\,h/22):"
                          "fontcolor=white:borderw=2:bordercolor=black@0.85:"
                          "box=1:boxcolor=black@0.45:boxborderw=10:x=(w-text_w)/2:y=%2")
                      .arg(escapeDrawtextText(textTrimmed), yExpr);
    }
    if (!opts.subtitlePath.trimmed().isEmpty()) {
        linear << QString("subtitles='%1'").arg(escapeFilterValue(opts.subtitlePath.trimmed()));
    }

    // 12. VAAPI surface upload when hardware VAAPI encoding is active.
    if (includeVaapiUpload)
        linear << "format=nv12" << "hwupload";

    if (isComplexOut)
        *isComplexOut = isComplex;

    if (!isComplex)
        return linear.join(',');

    if (!linear.isEmpty()) {
        flushLinear(outLabel);
    } else if (cur != outLabel) {
        graphSegments << QString("%1null%2").arg(cur, outLabel);
    }
    return graphSegments.join(';');
}

QString Backend::buildVideoFilterChain(const ExportOptions &opts) {
    bool isComplex = false;
    return buildVideoFilterGraph(opts, "[0:v:0]", "[vout]", &isComplex, false);
}

QStringList Backend::buildVidstabPass1Args(const ExportOptions &opts, const QString &trfPath) {
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);

    QStringList args{"-v", "error", "-y"};
    if (trimmed) {
        if (trimStart > 0.01)
            args << "-ss" << QString::number(trimStart, 'f', 3);
        if (trimDur > 0.05)
            args << "-t" << QString::number(trimDur, 'f', 3);
    }
    args << "-i" << opts.videoPath
         << "-vf" << QString("vidstabdetect=shakiness=5:accuracy=15:result='%1'").arg(escapeFilterValue(trfPath))
         << "-f" << "null" << "-";
    return args;
}

QStringList Backend::buildFfmpegArgs(const ExportOptions &opts) {
    const bool hasNewAudio = !opts.audioPath.trimmed().isEmpty();
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);
    const double finalDur = computeEffectiveDuration(opts);

    const bool needVideoEncode = hasVideoEdits(opts);
    const bool useHw = needVideoEncode && opts.useHardwareEncode && !opts.hwEncoder.isEmpty();
    const bool useVaapi = useHw && (opts.hwEncoder == "h264_vaapi");

    QStringList args{"-v", "error", "-y"};
    if (useVaapi) {
        const QString dev = opts.vaapiDevice.isEmpty() ? QString("/dev/dri/renderD128") : opts.vaapiDevice;
        args << "-vaapi_device" << dev;
    }

    // Input 0: target video (optionally trimmed at source timestamps).
    if (trimmed) {
        if (trimStart > 0.01)
            args << "-ss" << QString::number(trimStart, 'f', 3);
        if (trimDur > 0.05)
            args << "-t" << QString::number(trimDur, 'f', 3);
    }
    args << "-i" << opts.videoPath;

    // Input 1 (optional): replacement audio (looped seamlessly if shorter than video).
    if (hasNewAudio) {
        args << "-stream_loop" << "-1";
        if (opts.audioStart > 0.01)
            args << "-ss" << QString::number(opts.audioStart, 'f', 3);
        args << "-i" << opts.audioPath;
    }

    // Optional AI-isolated vocals WAV from the target video (Input 2 when audioPath set, else Input 1).
    const int vocalsInputIdx = hasNewAudio ? 2 : 1;
    if (!opts.isolatedVocalsPath.isEmpty())
        args << "-i" << opts.isolatedVocalsPath;

    bool isComplexVideo = false;
    const QString videoGraph = buildVideoFilterGraph(opts, "[0:v:0]", "[vout]", &isComplexVideo, useVaapi);

    // Build post-mix / audio filters using post-edit finalDur so fades match the true ending.
    QStringList postAudioFilters;
    if (opts.fadeIn && finalDur > 0.5) {
        const double fadeDur = std::min(0.4, finalDur * 0.25);
        postAudioFilters << QString("afade=t=in:st=0:d=%1").arg(fadeDur, 0, 'f', 3);
    }
    if (opts.fadeOut && finalDur > 0.8) {
        const double fadeDur = std::min(0.5, finalDur * 0.15);
        const double fadeStart = std::max(0.0, finalDur - fadeDur);
        postAudioFilters << QString("afade=t=out:st=%1:d=%2")
                                .arg(fadeStart, 0, 'f', 3)
                                .arg(fadeDur, 0, 'f', 3);
    }
    if (opts.normalizeLoudness)
        postAudioFilters << "loudnorm=I=-14:TP=-1.5:LRA=11";

    // Build original audio filtergraph fragment (syncing speed, ramp, reverse, boomerang, freeze).
    const auto buildOrigAudioGraph = [&](const QString &origInLabel, const QString &outLabel,
                                         double vol, const QStringList &extraTail,
                                         bool *isComplexOut = nullptr) -> QStringList {
        QStringList segs;
        QStringList aLinear;
        QString aCur = origInLabel;
        bool complexA = false;
        aLinear << "aresample=async=1:first_pts=0";

        const auto flushA = [&](const QString &nextLbl) {
            if (!aLinear.isEmpty()) {
                segs << QString("%1%2%3").arg(aCur, aLinear.join(','), nextLbl);
                aLinear.clear();
                aCur = nextLbl;
            }
        };

        const QList<SpeedSegment> rampSegs = buildSpeedSegments(opts);
        const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);

        if (rampSegs.size() >= 2) {
            complexA = true;
            flushA("[apre_spd]");
            QStringList splitLbls;
            for (int i = 0; i < rampSegs.size(); ++i)
                splitLbls << QString("[as%1]").arg(i);
            segs << QString("%1asplit=%2%3").arg(aCur).arg(rampSegs.size()).arg(splitLbls.join(""));

            QStringList concatIns;
            for (int i = 0; i < rampSegs.size(); ++i) {
                const SpeedSegment &seg = rampSegs.at(i);
                QStringList sf;
                sf << QString("atrim=start=%1:end=%2")
                          .arg(seg.start, 0, 'f', 3)
                          .arg(seg.end, 0, 'f', 3);
                sf << "asetpts=PTS-STARTPTS";
                const QString tempo = buildAtempoChain(seg.speed);
                if (!tempo.isEmpty())
                    sf << tempo << "asetpts=PTS-STARTPTS";
                sf << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
                const QString outLbl = QString("[ar%1]").arg(i);
                segs << QString("%1%2%3").arg(splitLbls.at(i), sf.join(','), outLbl);
                concatIns << outLbl;
            }
            segs << QString("%1concat=n=%2:v=0:a=1,aresample=44100[aspd]").arg(concatIns.join("")).arg(rampSegs.size());
            aCur = "[aspd]";
        } else {
            const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : baseSpeed;
            const QString tempo = buildAtempoChain(spd);
            if (!tempo.isEmpty())
                aLinear << tempo;
        }

        if (opts.playbackMode == "reverse") {
            aLinear << "areverse";
        } else if (opts.playbackMode == "boomerang") {
            complexA = true;
            flushA("[apre_bm]");
            segs << QString("%1asplit=2[abmf][abmr0]").arg(aCur);
            segs << "[abmr0]areverse[abmr]";
            segs << "[abmf][abmr]concat=n=2:v=0:a=1[abm]";
            aCur = "[abm]";
        }

        const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
        const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
        if (fStart > 0.01) {
            const int delayMs = static_cast<int>(std::lround(fStart * 1000.0));
            aLinear << QString("adelay=%1:all=1").arg(delayMs);
        }
        if (fEnd > 0.01)
            aLinear << QString("apad=pad_dur=%1").arg(fEnd, 0, 'f', 3);

        if (hasNewAudio || std::abs(vol - 1.0) > 0.005)
            aLinear << QString("volume=%1").arg(vol, 0, 'f', 3);
        aLinear << extraTail;

        if (isComplexOut)
            *isComplexOut = complexA;
        if (!complexA && outLabel.isEmpty())
            return aLinear;

        flushA(outLabel);
        return segs;
    };

    bool hasOutputAudio = false;

    if (!hasNewAudio) {
        // Video-only export: keep & transform original audio if present, or produce silent video.
        const bool keepOrigAudio = opts.videoHasAudio || !opts.isolatedVocalsPath.isEmpty();
        hasOutputAudio = keepOrigAudio;
        const double effOrigVol = opts.originalVolume > 0.001 ? opts.originalVolume : 1.0;

        if (!keepOrigAudio) {
            if (isComplexVideo) {
                args << "-filter_complex" << videoGraph;
                args << "-map" << "[vout]";
            } else {
                args << "-map" << "0:v:0";
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            }
            args << "-an";
        } else {
            const QString origRef = opts.isolatedVocalsPath.isEmpty()
                ? QString("[0:a:0]")
                : QString("[%1:a:0]").arg(vocalsInputIdx);
            const QString origMap = opts.isolatedVocalsPath.isEmpty()
                ? QString("0:a:0")
                : QString("%1:a:0").arg(vocalsInputIdx);

            bool isComplexAudio = false;
            const QStringList audioCheck = buildOrigAudioGraph(origRef, "[aout]", effOrigVol, postAudioFilters, &isComplexAudio);

            if (isComplexVideo) {
                QStringList fcParts;
                fcParts << videoGraph;
                fcParts << audioCheck;
                args << "-filter_complex" << fcParts.join(';');
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else if (isComplexAudio) {
                args << "-filter_complex" << audioCheck.join(';');
                args << "-map" << "0:v:0" << "-map" << "[aout]";
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            } else {
                args << "-map" << "0:v:0" << "-map" << origMap;
                const QStringList linearAf = buildOrigAudioGraph(origRef, {}, effOrigVol, postAudioFilters);
                // Omit bare aresample when no actual audio transforms are active.
                if (linearAf.size() > 1)
                    args << "-af" << linearAf.join(',');
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            }
        }
    } else {
        hasOutputAudio = true;
        const bool mixOriginal = opts.originalVolume > 0.001 &&
                                 (opts.videoHasAudio || !opts.isolatedVocalsPath.isEmpty());
        const QString origRef = opts.isolatedVocalsPath.isEmpty()
            ? QString("[0:a:0]")
            : QString("[%1:a:0]").arg(vocalsInputIdx);

        if (isComplexVideo) {
            QStringList fcParts;
            fcParts << videoGraph;

            if (mixOriginal) {
                fcParts << buildOrigAudioGraph(origRef, "[orig]", opts.originalVolume, {});
                fcParts << QString("[1:a:0]volume=%1[newa]").arg(opts.newAudioVolume, 0, 'f', 3);
                QString mixExpr = "[orig][newa]amix=inputs=2:duration=first:dropout_transition=0:normalize=0";
                if (!postAudioFilters.isEmpty())
                    mixExpr += "," + postAudioFilters.join(',');
                mixExpr += "[aout]";
                fcParts << mixExpr;
                args << "-filter_complex" << fcParts.join(';');
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else {
                QStringList af;
                if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
                    af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
                af << postAudioFilters;
                if (!af.isEmpty()) {
                    fcParts << QString("[1:a:0]%1[aout]").arg(af.join(','));
                    args << "-filter_complex" << fcParts.join(';');
                    args << "-map" << "[vout]" << "-map" << "[aout]";
                } else {
                    args << "-filter_complex" << fcParts.join(';');
                    args << "-map" << "[vout]" << "-map" << "1:a:0";
                }
            }
        } else if (mixOriginal) {
            QStringList fcParts = buildOrigAudioGraph(origRef, "[orig]", opts.originalVolume, {});
            fcParts << QString("[1:a:0]volume=%1[newa]").arg(opts.newAudioVolume, 0, 'f', 3);
            QString mixExpr = "[orig][newa]amix=inputs=2:duration=first:dropout_transition=0:normalize=0";
            if (!postAudioFilters.isEmpty())
                mixExpr += "," + postAudioFilters.join(',');
            mixExpr += "[aout]";
            fcParts << mixExpr;

            args << "-filter_complex" << fcParts.join(';');
            args << "-map" << "0:v:0" << "-map" << "[aout]";
            if (!videoGraph.isEmpty())
                args << "-vf" << videoGraph;
        } else {
            args << "-map" << "0:v:0" << "-map" << "1:a:0";
            QStringList af;
            if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
                af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
            af << postAudioFilters;
            if (!af.isEmpty())
                args << "-af" << af.join(',');
            if (!videoGraph.isEmpty())
                args << "-vf" << videoGraph;
        }
    }

    if (needVideoEncode) {
        if (useVaapi) {
            args << "-c:v" << "h264_vaapi" << "-qp" << "20";
        } else if (useHw && opts.hwEncoder == "h264_nvenc") {
            args << "-c:v" << "h264_nvenc" << "-preset" << "p4" << "-cq" << "20" << "-pix_fmt" << "yuv420p";
        } else if (useHw && opts.hwEncoder == "h264_qsv") {
            args << "-c:v" << "h264_qsv" << "-preset" << "medium" << "-global_quality" << "20" << "-pix_fmt" << "nv12";
        } else {
            args << "-c:v" << "libx264" << "-preset" << "medium" << "-crf" << "18" << "-pix_fmt" << "yuv420p";
        }
    } else {
        args << "-c:v" << "copy";
    }

    if (hasOutputAudio) {
        args << "-c:a" << "aac" << "-b:a" << "192k";
        args << "-shortest";
    }
    args << "-movflags" << "+faststart";
    args << opts.tempOutputPath;
    return args;
}

QStringList Backend::buildPreviewRenderArgs(const ExportOptions &opts) {
    ExportOptions p = opts;
    // Preview cache renders the video (+ transformed original audio) so replacement audio
    // continues to scrub & play in sync without invalidating the video cache.
    p.audioPath.clear();
    p.isolatedVocalsPath.clear();
    p.useHardwareEncode = false;
    p.hwEncoder.clear();
    p.vaapiDevice.clear();

    const bool trimmed = p.videoDuration > 0.1 &&
        (p.videoTrimStart > 0.05 || (p.videoTrimEnd > 0.0 && p.videoTrimEnd < p.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, p.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(p);

    QStringList args{"-v", "error", "-y"};
    if (trimmed) {
        if (trimStart > 0.01)
            args << "-ss" << QString::number(trimStart, 'f', 3);
        if (trimDur > 0.05)
            args << "-t" << QString::number(trimDur, 'f', 3);
    }
    args << "-i" << p.videoPath;

    const QString cap720 = "scale=w='min(1280,iw)':h='min(720,ih)':force_original_aspect_ratio=decrease:force_divisible_by=2";
    bool isComplexVideo = false;
    QString videoGraph = buildVideoFilterGraph(p, "[0:v:0]", "[vpre720]", &isComplexVideo, false);
    if (isComplexVideo) {
        videoGraph += QString(";[vpre720]%1[vout]").arg(cap720);
    } else if (!videoGraph.isEmpty()) {
        videoGraph += "," + cap720;
    } else {
        videoGraph = cap720;
    }

    const QList<SpeedSegment> rampSegs = buildSpeedSegments(p);
    const bool complexAudio = p.videoHasAudio && (rampSegs.size() >= 2 || p.playbackMode == "boomerang");

    if (!p.videoHasAudio) {
        if (isComplexVideo) {
            args << "-filter_complex" << videoGraph << "-map" << "[vout]" << "-an";
        } else {
            args << "-map" << "0:v:0" << "-vf" << videoGraph << "-an";
        }
    } else if (isComplexVideo || complexAudio) {
        QStringList fcParts;
        if (isComplexVideo)
            fcParts << videoGraph;

        // Build matching original audio transform for preview playback.
        QStringList aLinear{"aresample=async=1:first_pts=0"};
        QString aCur = "[0:a:0]";
        const auto flushA = [&](const QString &nextLbl) {
            if (!aLinear.isEmpty()) {
                fcParts << QString("%1%2%3").arg(aCur, aLinear.join(','), nextLbl);
                aLinear.clear();
                aCur = nextLbl;
            }
        };

        const double baseSpeed = std::clamp(p.playbackSpeed, 0.25, 2.0);
        if (rampSegs.size() >= 2) {
            flushA("[apre_spd]");
            QStringList splitLbls;
            for (int i = 0; i < rampSegs.size(); ++i)
                splitLbls << QString("[as%1]").arg(i);
            fcParts << QString("%1asplit=%2%3").arg(aCur).arg(rampSegs.size()).arg(splitLbls.join(""));
            QStringList concatIns;
            for (int i = 0; i < rampSegs.size(); ++i) {
                const SpeedSegment &seg = rampSegs.at(i);
                QStringList sf;
                sf << QString("atrim=start=%1:end=%2").arg(seg.start, 0, 'f', 3).arg(seg.end, 0, 'f', 3)
                   << "asetpts=PTS-STARTPTS";
                const QString tempo = buildAtempoChain(seg.speed);
                if (!tempo.isEmpty())
                    sf << tempo << "asetpts=PTS-STARTPTS";
                sf << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
                const QString outLbl = QString("[ar%1]").arg(i);
                fcParts << QString("%1%2%3").arg(splitLbls.at(i), sf.join(','), outLbl);
                concatIns << outLbl;
            }
            fcParts << QString("%1concat=n=%2:v=0:a=1,aresample=44100[aspd]").arg(concatIns.join("")).arg(rampSegs.size());
            aCur = "[aspd]";
        } else {
            const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : baseSpeed;
            const QString tempo = buildAtempoChain(spd);
            if (!tempo.isEmpty())
                aLinear << tempo;
        }
        if (p.playbackMode == "reverse") {
            aLinear << "areverse";
        } else if (p.playbackMode == "boomerang") {
            flushA("[apre_bm]");
            fcParts << QString("%1asplit=2[abmf][abmr0]").arg(aCur);
            fcParts << "[abmr0]areverse[abmr]";
            fcParts << "[abmf][abmr]concat=n=2:v=0:a=1[abm]";
            aCur = "[abm]";
        }
        const double fStart = std::clamp(p.freezeStartSec, 0.0, 3.0);
        const double fEnd = std::clamp(p.freezeEndSec, 0.0, 3.0);
        if (fStart > 0.01)
            aLinear << QString("adelay=%1:all=1").arg(static_cast<int>(std::lround(fStart * 1000.0)));
        if (fEnd > 0.01)
            aLinear << QString("apad=pad_dur=%1").arg(fEnd, 0, 'f', 3);
        flushA("[aout]");

        args << "-filter_complex" << fcParts.join(';');
        if (isComplexVideo) {
            args << "-map" << "[vout]" << "-map" << "[aout]";
        } else {
            args << "-map" << "0:v:0" << "-map" << "[aout]" << "-vf" << videoGraph;
        }
    } else {
        args << "-map" << "0:v:0" << "-map" << "0:a:0" << "-vf" << videoGraph;
        QStringList af;
        const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : std::clamp(p.playbackSpeed, 0.25, 2.0);
        const QString tempo = buildAtempoChain(spd);
        if (!tempo.isEmpty())
            af << tempo;
        if (p.playbackMode == "reverse")
            af << "areverse";
        const double fStart = std::clamp(p.freezeStartSec, 0.0, 3.0);
        const double fEnd = std::clamp(p.freezeEndSec, 0.0, 3.0);
        if (fStart > 0.01)
            af << QString("adelay=%1:all=1").arg(static_cast<int>(std::lround(fStart * 1000.0)));
        if (fEnd > 0.01)
            af << QString("apad=pad_dur=%1").arg(fEnd, 0, 'f', 3);
        if (!af.isEmpty())
            args << "-af" << af.join(',');
    }

    args << "-c:v" << "libx264" << "-preset" << "ultrafast" << "-crf" << "24" << "-pix_fmt" << "yuv420p";
    if (p.videoHasAudio)
        args << "-c:a" << "aac" << "-b:a" << "128k" << "-shortest";
    args << "-movflags" << "+faststart" << p.tempOutputPath;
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

ExportOptions Backend::currentExportOptions(const QString &tempOutputPath,
                                            const QString &isolatedVocalsPath,
                                            const QString &vidstabTrfPath,
                                            bool allowHardwareEncode) const {
    ExportOptions opts;
    opts.videoPath = m_videoPath;
    opts.audioPath = m_audioPath;
    opts.tempOutputPath = tempOutputPath;
    opts.isolatedVocalsPath = isolatedVocalsPath;
    opts.vidstabTrfPath = vidstabTrfPath;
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

    opts.playbackSpeed = m_playbackSpeed;
    opts.smoothSlowMo = m_smoothSlowMo;
    opts.speedRampEnabled = m_speedRampEnabled;
    opts.rampStart = m_rampStart;
    opts.rampEnd = m_rampEnd;
    opts.rampSpeed = m_rampSpeed;

    opts.aspectRatio = m_aspectRatio;
    opts.reframeMode = m_reframeMode;
    opts.reframeOffset = m_reframeOffset;

    opts.flipHorizontal = m_flipHorizontal;
    opts.rotateDegrees = m_rotateDegrees;

    opts.videoFadeIn = m_videoFadeIn;
    opts.videoFadeOut = m_videoFadeOut;

    opts.colorPreset = m_colorPreset;
    opts.vignette = m_vignette;

    opts.playbackMode = m_playbackMode;

    opts.freezeStartSec = m_freezeStartSec;
    opts.freezeEndSec = m_freezeEndSec;

    opts.stabilizeVideo = m_stabilizeVideo;

    opts.overlayText = m_overlayText;
    opts.overlayPosition = m_overlayPosition;
    opts.subtitlePath = m_subtitlePath;

    opts.useHardwareEncode = allowHardwareEncode && m_useHardwareEncode && !m_hwEncoderName.isEmpty();
    opts.hwEncoder = opts.useHardwareEncode ? m_hwEncoderName : QString();
    opts.vaapiDevice = opts.useHardwareEncode ? m_vaapiDevice : QString();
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
    m_tryingHardwareEncode = false;
    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_pendingTempPath.clear();
    m_pendingDestPath.clear();
    m_pendingTrfPath.clear();
    m_pendingVocalsPath.clear();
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

void Backend::startFinalMuxStage(const QString &isolatedVocalsPath, bool allowHardwareEncode) {
    m_exportStage = ExportStage::MuxingFinal;
    const ExportOptions opts = currentExportOptions(m_pendingTempPath, isolatedVocalsPath,
                                                    m_pendingTrfPath, allowHardwareEncode);
    m_tryingHardwareEncode = opts.useHardwareEncode && hasVideoEdits(opts);

    if (!isolatedVocalsPath.isEmpty())
        m_statusText = tr("Mixing isolated speech with new audio…");
    else if (m_stabilizeVideo)
        m_statusText = tr("Stabilizing and rendering video (pass 2/2)…");
    else if (losslessVideo())
        m_statusText = tr("Swapping audio…");
    else if (m_tryingHardwareEncode)
        m_statusText = tr("Rendering video with GPU (%1)…").arg(opts.hwEncoder);
    else if (!hasAudio())
        m_statusText = tr("Exporting edited video…");
    else
        m_statusText = tr("Rendering video & audio…");
    emit stateChanged();

    m_exportProcess.start(m_ffmpegBin, buildFfmpegArgs(opts));
}

void Backend::startAudioPrepOrFinalMux() {
    const bool runAiVocals = m_isolateVocals && m_videoHasAudio && (!hasAudio() || m_originalVolume > 0.001);
    if (runAiVocals) {
        if (!m_exportWorkDir) {
            m_exportWorkDir = std::make_unique<QTemporaryDir>();
            if (!m_exportWorkDir->isValid()) {
                finishExportFailure(tr("Could not create temporary directory for vocal isolation."));
                return;
            }
        }
        m_exportStage = ExportStage::ExtractingOriginalAudio;
        m_statusText = tr("Extracting original audio…");
        emit stateChanged();

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (trimmedDuration() > 0.05)
                extractArgs << "-t" << QString::number(trimmedDuration(), 'f', 3);
        }
        extractArgs << "-i" << m_videoPath
                    << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "44100" << "-ac" << "2"
                    << m_exportWorkDir->filePath("orig.wav");
        m_exportProcess.start(m_ffmpegBin, extractArgs);
        return;
    }

    startFinalMuxStage({}, true);
}

void Backend::startExport(const QString &destinationPath) {
    if (!canExport())
        return;

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        m_errorText = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        emit stateChanged();
        return;
    }

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }

    const QFileInfo destInfo(destinationPath);
    // Protect the user's originals: never overwrite either input file directly.
    const QString absDest = destInfo.absoluteFilePath();
    if (absDest == m_videoPath || (!m_audioPath.isEmpty() && absDest == m_audioPath)) {
        m_errorText = tr("Choose a different output filename so the original file stays safe.");
        emit stateChanged();
        return;
    }

    if (m_renderingPreview)
        cancelPreviewRender();

    const QString suffix = destInfo.suffix().isEmpty() ? QString("mp4") : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    m_pendingDestPath = absDest;
    m_pendingTempPath = tempPath;
    m_pendingTrfPath.clear();
    m_pendingVocalsPath.clear();
    m_tryingHardwareEncode = false;
    m_exporting = true;
    m_errorText.clear();

    if (m_stabilizeVideo) {
        m_exportWorkDir = std::make_unique<QTemporaryDir>();
        if (!m_exportWorkDir->isValid()) {
            finishExportFailure(tr("Could not create temporary directory for video stabilization."));
            return;
        }
        m_pendingTrfPath = m_exportWorkDir->filePath("transforms.trf");
        m_exportStage = ExportStage::StabilizingPass1;
        m_statusText = tr("Analyzing camera motion (pass 1/2)…");
        emit stateChanged();

        const ExportOptions pass1Opts = currentExportOptions(m_pendingTempPath);
        m_exportProcess.start(m_ffmpegBin, buildVidstabPass1Args(pass1Opts, m_pendingTrfPath));
        return;
    }

    startAudioPrepOrFinalMux();
}

void Backend::exportDefault() {
    if (!canExport())
        return;
    startExport(defaultOutputPath(m_videoPath, hasAudio()));
}

void Backend::exportAs() {
    if (!canExport() || !m_picker)
        return;
    const QFileInfo suggested(defaultOutputPath(m_videoPath, hasAudio()));
    m_picker->saveFile(
        hasAudio() ? tr("Export Swapped Video") : tr("Export Edited Video"),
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

void Backend::generatePreviewThumbnail(const QString &previewVideoPath) {
    m_previewThumbUrl = QUrl();
    if (!m_previewCacheDir || !m_previewCacheDir->isValid() || m_ffmpegBin.isEmpty())
        return;

    const QString outJpg = m_previewCacheDir->filePath(QString("preview_thumb_%1.jpg").arg(++m_previewCounter));
    const double seek = effectiveDuration() > 1.0 ? 0.5 : 0.0;

    QProcess proc;
    proc.start(m_ffmpegBin, {
        "-v", "error", "-y",
        "-ss", QString::number(seek, 'f', 2),
        "-i", previewVideoPath,
        "-vframes", "1",
        "-q:v", "4",
        outJpg
    });
    if (proc.waitForFinished(5000) && proc.exitCode() == 0 && QFileInfo::exists(outJpg))
        m_previewThumbUrl = QUrl::fromLocalFile(outJpg);
}

void Backend::finishPreviewFailure(const QString &message) {
    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_errorText = message;
    m_statusText.clear();
    emit previewCacheChanged();
    emit stateChanged();
    emit previewRenderFinished(false, {});
}

void Backend::startPreviewFinalPass() {
    m_previewStage = PreviewStage::Rendering;
    m_statusText = tr("Rendering quick 720p preview…");
    emit stateChanged();

    const ExportOptions opts = currentExportOptions(m_previewPendingPath, {}, m_previewPendingTrfPath, false);
    m_previewProcess.start(m_ffmpegBin, buildPreviewRenderArgs(opts));
}

void Backend::renderPreview() {
    if (!hasVideo() || m_exporting || m_downloading || m_renderingPreview || !m_toolsAvailable)
        return;

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }

    if (!m_previewCacheDir || !m_previewCacheDir->isValid()) {
        m_previewCacheDir = std::make_unique<QTemporaryDir>();
        if (!m_previewCacheDir->isValid()) {
            m_errorText = tr("Could not create temporary directory for preview cache.");
            emit stateChanged();
            return;
        }
    }

    m_previewPendingPath = m_previewCacheDir->filePath(QString("preview_%1.mp4").arg(++m_previewCounter));
    m_previewPendingTrfPath.clear();
    m_renderingPreview = true;
    m_errorText.clear();
    emit previewCacheChanged();

    if (m_stabilizeVideo) {
        m_previewPendingTrfPath = m_previewCacheDir->filePath(QString("preview_%1.trf").arg(m_previewCounter));
        m_previewStage = PreviewStage::StabilizingPass1;
        m_statusText = tr("Analyzing preview motion (pass 1/2)…");
        emit stateChanged();
        const ExportOptions pass1Opts = currentExportOptions(m_previewPendingPath);
        m_previewProcess.start(m_ffmpegBin, buildVidstabPass1Args(pass1Opts, m_previewPendingTrfPath));
        return;
    }

    startPreviewFinalPass();
}

void Backend::cancelPreviewRender() {
    if (!m_renderingPreview)
        return;
    if (m_previewProcess.state() != QProcess::NotRunning) {
        m_previewProcess.blockSignals(true);
        m_previewProcess.kill();
        m_previewProcess.waitForFinished(1500);
        m_previewProcess.blockSignals(false);
    }
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    m_statusText.clear();
    emit previewCacheChanged();
    emit stateChanged();
}

void Backend::invalidatePreviewCache() {
    const bool hadWork = m_renderingPreview || !m_previewCacheUrl.isEmpty() || !m_previewCachePath.isEmpty();
    if (!hadWork)
        return;

    if (m_previewProcess.state() != QProcess::NotRunning) {
        m_previewProcess.blockSignals(true);
        m_previewProcess.kill();
        m_previewProcess.waitForFinished(1500);
        m_previewProcess.blockSignals(false);
    }
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    if (!m_previewCachePath.isEmpty())
        QFile::remove(m_previewCachePath);
    if (!m_previewThumbUrl.isEmpty())
        QFile::remove(m_previewThumbUrl.toLocalFile());

    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_previewCachePath.clear();
    m_previewCacheUrl = QUrl();
    m_previewThumbUrl = QUrl();
    emit previewCacheChanged();
}

bool Backend::exportToSync(const QString &destinationPath, QString *errorOut) {
    if (!canExport()) {
        if (errorOut) *errorOut = m_errorText.isEmpty() ? tr("Load a video with an audio source or active video edits.") : m_errorText;
        return false;
    }

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        if (errorOut) *errorOut = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        return false;
    }

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        if (errorOut) *errorOut = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        return false;
    }

    const QFileInfo destInfo(destinationPath);
    const QString absDest = destInfo.absoluteFilePath();
    if (absDest == m_videoPath || (!m_audioPath.isEmpty() && absDest == m_audioPath)) {
        if (errorOut) *errorOut = tr("Output path cannot overwrite an input file.");
        return false;
    }

    const QString suffix = destInfo.suffix().isEmpty() ? QString("mp4") : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    QTemporaryDir workDir;
    QString vidstabTrfPath;
    if (m_stabilizeVideo) {
        if (!workDir.isValid()) {
            if (errorOut) *errorOut = tr("Could not create temporary directory for video stabilization.");
            return false;
        }
        vidstabTrfPath = workDir.filePath("transforms.trf");
        QProcess pStab;
        pStab.start(m_ffmpegBin, buildVidstabPass1Args(currentExportOptions(tempPath), vidstabTrfPath));
        if (!pStab.waitForFinished(240000) || pStab.exitCode() != 0 || !QFileInfo::exists(vidstabTrfPath)) {
            if (errorOut) *errorOut = QString::fromUtf8(pStab.readAllStandardError()).trimmed();
            return false;
        }
    }

    QString isolatedVocalsPath;
    if (m_isolateVocals && m_videoHasAudio && (!hasAudio() || m_originalVolume > 0.001)) {
        const QString origWav = workDir.filePath("orig.wav");
        const QString stemsDir = workDir.filePath("stems");
        QDir().mkpath(stemsDir);

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (trimmedDuration() > 0.05)
                extractArgs << "-t" << QString::number(trimmedDuration(), 'f', 3);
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

    const ExportOptions hwOpts = currentExportOptions(tempPath, isolatedVocalsPath, vidstabTrfPath, true);
    QProcess proc;
    proc.start(m_ffmpegBin, buildFfmpegArgs(hwOpts));
    bool ok = proc.waitForFinished(240000) && proc.exitCode() == 0 && QFileInfo::exists(tempPath);

    // Graceful fallback to libx264 if hardware encoding failed.
    if (!ok && hwOpts.useHardwareEncode && hasVideoEdits(hwOpts)) {
        QFile::remove(tempPath);
        const ExportOptions swOpts = currentExportOptions(tempPath, isolatedVocalsPath, vidstabTrfPath, false);
        QProcess swProc;
        swProc.start(m_ffmpegBin, buildFfmpegArgs(swOpts));
        ok = swProc.waitForFinished(240000) && swProc.exitCode() == 0 && QFileInfo::exists(tempPath);
        if (!ok) {
            QFile::remove(tempPath);
            if (errorOut)
                *errorOut = QString::fromUtf8(swProc.readAllStandardError()).trimmed();
            return false;
        }
    } else if (!ok) {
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

    invalidatePreviewCache();
    m_previewCacheDir.reset();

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

    m_playbackSpeed = 1.0;
    m_smoothSlowMo = "off";
    m_speedRampEnabled = false;
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    m_rampSpeed = 0.5;
    m_aspectRatio = "original";
    m_reframeMode = "crop";
    m_reframeOffset = 0.0;
    m_flipHorizontal = false;
    m_rotateDegrees = 0;
    m_videoFadeIn = false;
    m_videoFadeOut = false;
    m_colorPreset = "none";
    m_vignette = false;
    m_playbackMode = "normal";
    m_freezeStartSec = 0.0;
    m_freezeEndSec = 0.0;
    m_stabilizeVideo = false;
    m_overlayText.clear();
    m_overlayPosition = "bottom";
    m_subtitlePath.clear();
    m_useHardwareEncode = false;

    m_outputPath.clear();
    m_statusText.clear();
    if (m_toolsAvailable)
        m_errorText.clear();

    emit trimChanged();
    emit effectiveDurationChanged();
    emit waveformChanged();
    emit masksChanged();
    emit audioStartChanged();
    emit stateChanged();
}
