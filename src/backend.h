#pragma once

#include <QList>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantList>
#include <memory>

class FilePicker;

struct MediaProbe {
    bool ok = false;
    bool hasVideo = false;
    bool hasAudio = false;
    double duration = 0.0;
    int width = 0;
    int height = 0;
    QString videoCodec;
    QString audioCodec;
    int sampleRate = 0;
    QString error;
};

struct MaskBox {
    QString id;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool hasTimeRange = false;
    double start = 0.0;
    double end = 0.0;
};

struct ExportOptions {
    QString videoPath;
    QString audioPath;
    QString tempOutputPath;
    QString isolatedVocalsPath;
    int videoWidth = 0;
    int videoHeight = 0;
    double videoDuration = 0.0;
    bool videoHasAudio = false;
    double videoTrimStart = 0.0;
    double videoTrimEnd = 0.0;
    double audioStart = 0.0;
    double originalVolume = 0.0;
    double newAudioVolume = 1.0;
    bool fadeIn = false;
    bool fadeOut = false;
    bool normalizeLoudness = false;
    bool enhanceVideo = false;
    QList<MaskBox> masks;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString videoPath READ videoPath NOTIFY stateChanged)
    Q_PROPERTY(QString videoName READ videoName NOTIFY stateChanged)
    Q_PROPERTY(double videoDuration READ videoDuration NOTIFY stateChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY stateChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY stateChanged)
    Q_PROPERTY(bool videoHasAudio READ videoHasAudio NOTIFY stateChanged)
    Q_PROPERTY(QString videoResolution READ videoResolution NOTIFY stateChanged)
    Q_PROPERTY(QUrl videoUrl READ videoUrl NOTIFY stateChanged)
    Q_PROPERTY(QUrl videoThumbUrl READ videoThumbUrl NOTIFY stateChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY stateChanged)

    Q_PROPERTY(double videoTrimStart READ videoTrimStart WRITE setVideoTrimStart NOTIFY trimChanged)
    Q_PROPERTY(double videoTrimEnd READ videoTrimEnd WRITE setVideoTrimEnd NOTIFY trimChanged)
    Q_PROPERTY(double effectiveDuration READ effectiveDuration NOTIFY trimChanged)
    Q_PROPERTY(bool hasVideoTrim READ hasVideoTrim NOTIFY trimChanged)

    Q_PROPERTY(QString audioPath READ audioPath NOTIFY stateChanged)
    Q_PROPERTY(QString audioName READ audioName NOTIFY stateChanged)
    Q_PROPERTY(double audioDuration READ audioDuration NOTIFY stateChanged)
    Q_PROPERTY(QString audioInfo READ audioInfo NOTIFY stateChanged)
    Q_PROPERTY(QUrl audioUrl READ audioUrl NOTIFY stateChanged)
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY stateChanged)
    Q_PROPERTY(QVariantList audioPeaks READ audioPeaks NOTIFY waveformChanged)
    Q_PROPERTY(bool waveformLoading READ waveformLoading NOTIFY waveformChanged)

    Q_PROPERTY(double audioStart READ audioStart WRITE setAudioStart NOTIFY audioStartChanged)
    Q_PROPERTY(double originalVolume READ originalVolume WRITE setOriginalVolume NOTIFY stateChanged)
    Q_PROPERTY(double newAudioVolume READ newAudioVolume WRITE setNewAudioVolume NOTIFY stateChanged)
    Q_PROPERTY(bool fadeIn READ fadeIn WRITE setFadeIn NOTIFY stateChanged)
    Q_PROPERTY(bool fadeOut READ fadeOut WRITE setFadeOut NOTIFY stateChanged)
    Q_PROPERTY(bool normalizeLoudness READ normalizeLoudness WRITE setNormalizeLoudness NOTIFY stateChanged)

    Q_PROPERTY(bool vocalSeparatorAvailable READ vocalSeparatorAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString vocalSeparatorTool READ vocalSeparatorTool NOTIFY stateChanged)
    Q_PROPERTY(bool isolateVocals READ isolateVocals WRITE setIsolateVocals NOTIFY stateChanged)

    Q_PROPERTY(bool enhanceVideo READ enhanceVideo WRITE setEnhanceVideo NOTIFY stateChanged)
    Q_PROPERTY(QVariantList masks READ masks NOTIFY masksChanged)
    Q_PROPERTY(bool canUndoMask READ canUndoMask NOTIFY masksChanged)
    Q_PROPERTY(bool canRedoMask READ canRedoMask NOTIFY masksChanged)
    Q_PROPERTY(bool losslessVideo READ losslessVideo NOTIFY stateChanged)

    Q_PROPERTY(bool ytDlpAvailable READ ytDlpAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY stateChanged)
    Q_PROPERTY(QString downloadTarget READ downloadTarget NOTIFY stateChanged)

    Q_PROPERTY(bool exporting READ exporting NOTIFY stateChanged)
    Q_PROPERTY(bool canExport READ canExport NOTIFY stateChanged)
    Q_PROPERTY(bool toolsAvailable READ toolsAvailable NOTIFY stateChanged)

    Q_PROPERTY(QString outputPath READ outputPath NOTIFY stateChanged)
    Q_PROPERTY(QString outputName READ outputName NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, const QString &downloadsDir = {}, QObject *parent = nullptr);
    ~Backend() override;

    QString videoPath() const { return m_videoPath; }
    QString videoName() const;
    double videoDuration() const { return m_videoDuration; }
    int videoWidth() const { return m_videoWidth; }
    int videoHeight() const { return m_videoHeight; }
    bool videoHasAudio() const { return m_videoHasAudio; }
    QString videoResolution() const { return m_videoResolution; }
    QUrl videoUrl() const { return m_videoPath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_videoPath); }
    QUrl videoThumbUrl() const { return m_videoThumbUrl; }
    bool hasVideo() const { return !m_videoPath.isEmpty(); }

    double videoTrimStart() const { return m_videoTrimStart; }
    void setVideoTrimStart(double seconds);
    double videoTrimEnd() const { return m_videoTrimEnd; }
    void setVideoTrimEnd(double seconds);
    double effectiveDuration() const;
    bool hasVideoTrim() const;

    QString audioPath() const { return m_audioPath; }
    QString audioName() const;
    double audioDuration() const { return m_audioDuration; }
    QString audioInfo() const { return m_audioInfo; }
    QUrl audioUrl() const { return m_audioPath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_audioPath); }
    bool hasAudio() const { return !m_audioPath.isEmpty(); }
    QVariantList audioPeaks() const { return m_audioPeaks; }
    bool waveformLoading() const { return m_waveformLoading; }

    double audioStart() const { return m_audioStart; }
    void setAudioStart(double seconds);

    double originalVolume() const { return m_originalVolume; }
    void setOriginalVolume(double volume);
    double newAudioVolume() const { return m_newAudioVolume; }
    void setNewAudioVolume(double volume);
    bool fadeIn() const { return m_fadeIn; }
    void setFadeIn(bool enabled);
    bool fadeOut() const { return m_fadeOut; }
    void setFadeOut(bool enabled);
    bool normalizeLoudness() const { return m_normalizeLoudness; }
    void setNormalizeLoudness(bool enabled);

    bool vocalSeparatorAvailable() const { return !m_vocalSeparatorBin.isEmpty(); }
    QString vocalSeparatorTool() const { return m_vocalSeparatorTool; }
    bool isolateVocals() const { return m_isolateVocals; }
    void setIsolateVocals(bool enabled);

    bool enhanceVideo() const { return m_enhanceVideo; }
    void setEnhanceVideo(bool enabled);
    QVariantList masks() const;
    bool canUndoMask() const { return !m_maskUndoStack.isEmpty(); }
    bool canRedoMask() const { return !m_maskRedoStack.isEmpty(); }
    bool losslessVideo() const { return !hasVideoTrim() && !m_enhanceVideo && m_masks.isEmpty(); }

    bool ytDlpAvailable() const { return !m_ytDlpBin.isEmpty(); }
    bool downloading() const { return m_downloading; }
    QString downloadTarget() const { return m_downloadTarget; }

    bool exporting() const { return m_exporting; }
    bool canExport() const { return hasVideo() && hasAudio() && !m_exporting && !m_downloading && m_toolsAvailable; }
    bool toolsAvailable() const { return m_toolsAvailable; }

    QString outputPath() const { return m_outputPath; }
    QString outputName() const;
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

    Q_INVOKABLE void pickVideo();
    Q_INVOKABLE void pickAudio();
    Q_INVOKABLE void loadLatestDownload();
    Q_INVOKABLE bool setVideoPath(const QString &pathOrUrl);
    Q_INVOKABLE bool setAudioPath(const QString &pathOrUrl);
    Q_INVOKABLE bool loadAudioBookmark(const QString &pathOrUrl, double startSeconds);
    Q_INVOKABLE void setVideoTrim(double startSeconds, double endSeconds);
    Q_INVOKABLE void resetVideoTrim();
    Q_INVOKABLE void nudgeAudioStart(double deltaSeconds);
    Q_INVOKABLE bool setAudioStartFromText(const QString &text);

    Q_INVOKABLE QString addMask(int x, int y, int w, int h, bool hasTimeRange = false,
                                double start = 0.0, double end = 0.0);
    Q_INVOKABLE void updateMaskTime(const QString &id, bool hasTimeRange, double start, double end);
    Q_INVOKABLE void removeMask(const QString &id);
    Q_INVOKABLE void clearMasks();
    Q_INVOKABLE void undoMask();
    Q_INVOKABLE void redoMask();

    Q_INVOKABLE void downloadFromUrl(const QString &url, const QString &target);
    Q_INVOKABLE void cancelDownload();

    Q_INVOKABLE void exportDefault();
    Q_INVOKABLE void exportAs();
    Q_INVOKABLE void openOutputFile();
    Q_INVOKABLE void openOutputFolder();
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE QString formatTime(double seconds) const;

    static double parseTime(const QString &text, bool *ok = nullptr);
    static QString defaultOutputPath(const QString &videoPath);
    static QString findLatestVideo(const QString &directory);
    static MediaProbe probeFile(const QString &ffprobeBin, const QString &path);
    static MaskBox clampMaskToVideo(const MaskBox &box, int videoWidth, int videoHeight);
    static QString buildVideoFilterChain(const ExportOptions &opts);
    static QStringList buildFfmpegArgs(const ExportOptions &opts);
    static QStringList buildYtDlpArgs(const QString &url, const QString &downloadsDir, const QString &target);
    static QVariantList computePeaksFromPcm(const QByteArray &pcm16, int bucketCount = 160);

    // Synchronous export used by CLI mode and unit tests.
    bool exportToSync(const QString &destinationPath, QString *errorOut = nullptr);

signals:
    void stateChanged();
    void audioStartChanged();
    void trimChanged();
    void waveformChanged();
    void masksChanged();
    void exportFinished(bool ok, const QString &outputPath);
    void downloadFinished(bool ok, const QString &target, const QString &filePath);

private:
    enum class ExportStage {
        Idle,
        ExtractingOriginalAudio,
        IsolatingVocals,
        MuxingFinal
    };

    QString normalizePath(const QString &pathOrUrl) const;
    void detectVocalSeparator();
    void generateThumbnail(const QString &videoPath);
    void startWaveformExtraction(const QString &audioPath);
    ExportOptions currentExportOptions(const QString &tempOutputPath, const QString &isolatedVocalsPath = {}) const;
    void startExport(const QString &destinationPath);
    void finishExportFailure(const QString &message);
    void startVocalSeparationStage();
    void startFinalMuxStage(const QString &isolatedVocalsPath);
    void pushMaskUndoState();
    static QString findIsolatedVocalsWav(const QString &stemsDir);

    FilePicker *m_picker = nullptr;
    QString m_downloadsDir;
    QString m_ffmpegBin;
    QString m_ffprobeBin;
    QString m_ytDlpBin;
    QString m_vocalSeparatorBin;
    QString m_vocalSeparatorTool;
    bool m_toolsAvailable = false;

    QString m_lastVideoDir;
    QString m_lastAudioDir;

    QString m_videoPath;
    double m_videoDuration = 0.0;
    int m_videoWidth = 0;
    int m_videoHeight = 0;
    bool m_videoHasAudio = false;
    QString m_videoResolution;
    QUrl m_videoThumbUrl;
    int m_thumbCounter = 0;

    double m_videoTrimStart = 0.0;
    double m_videoTrimEnd = 0.0;

    QString m_audioPath;
    double m_audioDuration = 0.0;
    QString m_audioInfo;
    double m_audioStart = 0.0;
    QVariantList m_audioPeaks;
    bool m_waveformLoading = false;

    double m_originalVolume = 0.0;
    double m_newAudioVolume = 1.0;
    bool m_fadeIn = false;
    bool m_fadeOut = false;
    bool m_normalizeLoudness = false;
    bool m_isolateVocals = false;
    bool m_enhanceVideo = false;

    QList<MaskBox> m_masks;
    QList<QList<MaskBox>> m_maskUndoStack;
    QList<QList<MaskBox>> m_maskRedoStack;

    bool m_downloading = false;
    QString m_downloadTarget;

    bool m_exporting = false;
    ExportStage m_exportStage = ExportStage::Idle;
    QString m_pendingDestPath;
    QString m_pendingTempPath;
    std::unique_ptr<QTemporaryDir> m_exportWorkDir;
    QString m_outputPath;
    QString m_statusText;
    QString m_errorText;

    QProcess m_exportProcess;
    QProcess m_waveformProcess;
    QProcess m_downloadProcess;
    QTemporaryDir m_thumbDir;
};
