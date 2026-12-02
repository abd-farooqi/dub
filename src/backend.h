#pragma once

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>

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

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString videoPath READ videoPath NOTIFY stateChanged)
    Q_PROPERTY(QString videoName READ videoName NOTIFY stateChanged)
    Q_PROPERTY(double videoDuration READ videoDuration NOTIFY stateChanged)
    Q_PROPERTY(QString videoResolution READ videoResolution NOTIFY stateChanged)
    Q_PROPERTY(QUrl videoThumbUrl READ videoThumbUrl NOTIFY stateChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY stateChanged)

    Q_PROPERTY(QString audioPath READ audioPath NOTIFY stateChanged)
    Q_PROPERTY(QString audioName READ audioName NOTIFY stateChanged)
    Q_PROPERTY(double audioDuration READ audioDuration NOTIFY stateChanged)
    Q_PROPERTY(QString audioInfo READ audioInfo NOTIFY stateChanged)
    Q_PROPERTY(QUrl audioUrl READ audioUrl NOTIFY stateChanged)
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY stateChanged)

    Q_PROPERTY(double audioStart READ audioStart WRITE setAudioStart NOTIFY audioStartChanged)
    Q_PROPERTY(bool fadeOut READ fadeOut WRITE setFadeOut NOTIFY stateChanged)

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
    QString videoResolution() const { return m_videoResolution; }
    QUrl videoThumbUrl() const { return m_videoThumbUrl; }
    bool hasVideo() const { return !m_videoPath.isEmpty(); }

    QString audioPath() const { return m_audioPath; }
    QString audioName() const;
    double audioDuration() const { return m_audioDuration; }
    QString audioInfo() const { return m_audioInfo; }
    QUrl audioUrl() const { return m_audioPath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_audioPath); }
    bool hasAudio() const { return !m_audioPath.isEmpty(); }

    double audioStart() const { return m_audioStart; }
    void setAudioStart(double seconds);

    bool fadeOut() const { return m_fadeOut; }
    void setFadeOut(bool enabled);

    bool exporting() const { return m_exporting; }
    bool canExport() const { return hasVideo() && hasAudio() && !m_exporting && m_toolsAvailable; }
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
    Q_INVOKABLE void nudgeAudioStart(double deltaSeconds);
    Q_INVOKABLE bool setAudioStartFromText(const QString &text);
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
    static QStringList buildFfmpegArgs(const QString &videoPath, const QString &audioPath,
                                       const QString &tempOutputPath, double audioStart,
                                       double videoDuration, bool fadeOut);

    // Synchronous export used by CLI mode and unit tests.
    bool exportToSync(const QString &destinationPath, QString *errorOut = nullptr);

signals:
    void stateChanged();
    void audioStartChanged();
    void exportFinished(bool ok, const QString &outputPath);

private:
    QString normalizePath(const QString &pathOrUrl) const;
    void generateThumbnail(const QString &videoPath);
    void startExport(const QString &destinationPath);

    FilePicker *m_picker = nullptr;
    QString m_downloadsDir;
    QString m_ffmpegBin;
    QString m_ffprobeBin;
    bool m_toolsAvailable = false;

    QString m_lastVideoDir;
    QString m_lastAudioDir;

    QString m_videoPath;
    double m_videoDuration = 0.0;
    QString m_videoResolution;
    QUrl m_videoThumbUrl;
    int m_thumbCounter = 0;

    QString m_audioPath;
    double m_audioDuration = 0.0;
    QString m_audioInfo;
    double m_audioStart = 0.0;
    bool m_fadeOut = false;

    bool m_exporting = false;
    QString m_pendingDestPath;
    QString m_pendingTempPath;
    QString m_outputPath;
    QString m_statusText;
    QString m_errorText;

    QProcess m_exportProcess;
    QTemporaryDir m_thumbDir;
};
