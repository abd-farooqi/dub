#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QStringList>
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

struct TimeRange {
    double start = 0.0;
    double end = 0.0;
};

struct ClipItem {
    QString path;
    double duration = 0.0;
    int width = 0;
    int height = 0;
    bool hasAudio = false;
};

struct EditSnapshot {
    QList<MaskBox> masks;
    double videoTrimStart = 0.0;
    double videoTrimEnd = 0.0;

    double playbackSpeed = 1.0;
    QString smoothSlowMo = "off";
    bool speedRampEnabled = false;
    double rampStart = 0.0;
    double rampEnd = 0.0;
    double rampSpeed = 0.5;

    QString aspectRatio = "original";
    QString reframeMode = "crop";
    double reframeOffset = 0.0;

    bool flipHorizontal = false;
    int rotateDegrees = 0;

    bool videoFadeIn = false;
    bool videoFadeOut = false;

    QString colorPreset = "none";
    double colorBrightness = 0.0;
    double colorContrast = 0.0;
    double colorSaturation = 0.0;
    double colorWarmth = 0.0;
    QString lutPath;
    bool vignette = false;

    QString playbackMode = "normal";
    double freezeStartSec = 0.0;
    double freezeEndSec = 0.0;
    bool stabilizeVideo = false;
    bool enhanceVideo = false;

    QString overlayText;
    QString overlayPosition = "bottom";
    QString subtitlePath;

    double originalVolume = 0.0;
    double newAudioVolume = 1.0;
    bool fadeIn = false;
    bool fadeOut = false;
    bool normalizeLoudness = false;
    bool isolateVocals = false;
    bool cleanSpeech = false;
    bool autoDuck = false;
    bool removeSilence = false;

    bool useHardwareEncode = false;
    QString exportFormat = "mp4";
    int targetSizeMb = 0;
};

struct ExportOptions {
    QString videoPath;
    QStringList clipPaths;
    QList<double> clipDurations;
    QList<bool> clipHasAudio;
    QString clipTransition = "cut"; // "cut", "crossfade"

    QString audioPath;
    QString tempOutputPath;
    QString isolatedVocalsPath;
    QString vidstabTrfPath;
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
    bool cleanSpeech = false;
    bool autoDuck = false;
    bool removeSilence = false;
    QList<TimeRange> keptSegments;
    bool enhanceVideo = false;
    QList<MaskBox> masks;

    // 1. Speed & smooth slow-mo + 1-segment speed ramp
    double playbackSpeed = 1.0;
    QString smoothSlowMo = "off"; // "off", "blend", "optical"
    bool speedRampEnabled = false;
    double rampStart = 0.0;       // seconds relative to trimmed clip
    double rampEnd = 0.0;
    double rampSpeed = 0.5;       // 0.25..0.75

    // 2. Aspect ratio / reframe
    QString aspectRatio = "original"; // "original", "9:16", "4:5", "1:1", "16:9"
    QString reframeMode = "crop";     // "crop", "blur"
    double reframeOffset = 0.0;       // -1.0..+1.0

    // 3. Mirror & rotate
    bool flipHorizontal = false;
    int rotateDegrees = 0;            // 0, 90, 180, 270

    // 4. Video fade in / out
    bool videoFadeIn = false;
    bool videoFadeOut = false;

    // 5. Color / mood preset + custom sliders + 3D LUT + vignette
    QString colorPreset = "none";     // "none", "warm", "moody", "vivid", "crisp", "bw"
    double colorBrightness = 0.0;     // -0.5..0.5
    double colorContrast = 0.0;       // -0.5..0.5
    double colorSaturation = 0.0;     // -1.0..1.0
    double colorWarmth = 0.0;         // -1.0..1.0
    QString lutPath;
    bool vignette = false;

    // 6. Reverse / boomerang
    QString playbackMode = "normal";  // "normal", "reverse", "boomerang"

    // 7. Freeze frame hold (hook / end card)
    double freezeStartSec = 0.0;      // 0..3
    double freezeEndSec = 0.0;        // 0..3

    // 8. 2-pass video stabilization
    bool stabilizeVideo = false;

    // 9. Quick text overlay & subtitle burn-in
    QString overlayText;
    QString overlayPosition = "bottom"; // "top", "center", "bottom"
    QString subtitlePath;

    // 10. Hardware-accelerated encode & export format / 2-pass target MB
    bool useHardwareEncode = false;
    QString hwEncoder;                // "h264_vaapi", "h264_nvenc", "h264_qsv"
    QString vaapiDevice;              // e.g. "/dev/dri/renderD128"
    QString exportFormat = "mp4";     // "mp4", "target10", "target16", "target25", "gif", "audio"
    int targetSizeMb = 0;
    int targetVideoBitrateKbps = 0;
    int targetAudioBitrateKbps = 128;
    int twoPassNumber = 0;            // 0 = normal, 1 = pass 1, 2 = pass 2
    QString passLogFile;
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

    // Multi-clip joiner
    Q_PROPERTY(QVariantList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(QStringList clipPaths READ clipPaths NOTIFY clipsChanged)
    Q_PROPERTY(int clipCount READ clipCount NOTIFY clipsChanged)
    Q_PROPERTY(QString clipTransition READ clipTransition WRITE setClipTransition NOTIFY stateChanged)

    Q_PROPERTY(double videoTrimStart READ videoTrimStart WRITE setVideoTrimStart NOTIFY trimChanged)
    Q_PROPERTY(double videoTrimEnd READ videoTrimEnd WRITE setVideoTrimEnd NOTIFY trimChanged)
    Q_PROPERTY(double trimmedDuration READ trimmedDuration NOTIFY trimChanged)
    Q_PROPERTY(double effectiveDuration READ effectiveDuration NOTIFY effectiveDurationChanged)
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
    Q_PROPERTY(bool cleanSpeech READ cleanSpeech WRITE setCleanSpeech NOTIFY stateChanged)
    Q_PROPERTY(bool autoDuck READ autoDuck WRITE setAutoDuck NOTIFY stateChanged)

    // Silence / dead-air removal
    Q_PROPERTY(bool removeSilence READ removeSilence WRITE setRemoveSilence NOTIFY stateChanged)
    Q_PROPERTY(bool detectingSilence READ detectingSilence NOTIFY silenceChanged)
    Q_PROPERTY(bool silenceAnalyzed READ silenceAnalyzed NOTIFY silenceChanged)
    Q_PROPERTY(int silencePauseCount READ silencePauseCount NOTIFY silenceChanged)
    Q_PROPERTY(double silenceSavedSec READ silenceSavedSec NOTIFY silenceChanged)

    Q_PROPERTY(bool vocalSeparatorAvailable READ vocalSeparatorAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString vocalSeparatorTool READ vocalSeparatorTool NOTIFY stateChanged)
    Q_PROPERTY(bool isolateVocals READ isolateVocals WRITE setIsolateVocals NOTIFY stateChanged)

    // Local AI Auto-Captions (whisper)
    Q_PROPERTY(bool whisperAvailable READ whisperAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString whisperTool READ whisperTool NOTIFY stateChanged)
    Q_PROPERTY(bool transcribing READ transcribing NOTIFY stateChanged)

    Q_PROPERTY(bool enhanceVideo READ enhanceVideo WRITE setEnhanceVideo NOTIFY stateChanged)
    Q_PROPERTY(QVariantList masks READ masks NOTIFY masksChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool canUndoMask READ canUndoMask NOTIFY historyChanged)
    Q_PROPERTY(bool canRedoMask READ canRedoMask NOTIFY historyChanged)
    Q_PROPERTY(bool losslessVideo READ losslessVideo NOTIFY stateChanged)

    // Video editing properties
    Q_PROPERTY(double playbackSpeed READ playbackSpeed WRITE setPlaybackSpeed NOTIFY stateChanged)
    Q_PROPERTY(QString smoothSlowMo READ smoothSlowMo WRITE setSmoothSlowMo NOTIFY stateChanged)
    Q_PROPERTY(bool speedRampEnabled READ speedRampEnabled WRITE setSpeedRampEnabled NOTIFY stateChanged)
    Q_PROPERTY(double rampStart READ rampStart WRITE setRampStart NOTIFY stateChanged)
    Q_PROPERTY(double rampEnd READ rampEnd WRITE setRampEnd NOTIFY stateChanged)
    Q_PROPERTY(double rampSpeed READ rampSpeed WRITE setRampSpeed NOTIFY stateChanged)

    Q_PROPERTY(QString aspectRatio READ aspectRatio WRITE setAspectRatio NOTIFY stateChanged)
    Q_PROPERTY(QString reframeMode READ reframeMode WRITE setReframeMode NOTIFY stateChanged)
    Q_PROPERTY(double reframeOffset READ reframeOffset WRITE setReframeOffset NOTIFY stateChanged)

    Q_PROPERTY(bool flipHorizontal READ flipHorizontal WRITE setFlipHorizontal NOTIFY stateChanged)
    Q_PROPERTY(int rotateDegrees READ rotateDegrees WRITE setRotateDegrees NOTIFY stateChanged)

    Q_PROPERTY(bool videoFadeIn READ videoFadeIn WRITE setVideoFadeIn NOTIFY stateChanged)
    Q_PROPERTY(bool videoFadeOut READ videoFadeOut WRITE setVideoFadeOut NOTIFY stateChanged)

    Q_PROPERTY(QString colorPreset READ colorPreset WRITE setColorPreset NOTIFY stateChanged)
    Q_PROPERTY(double colorBrightness READ colorBrightness WRITE setColorBrightness NOTIFY stateChanged)
    Q_PROPERTY(double colorContrast READ colorContrast WRITE setColorContrast NOTIFY stateChanged)
    Q_PROPERTY(double colorSaturation READ colorSaturation WRITE setColorSaturation NOTIFY stateChanged)
    Q_PROPERTY(double colorWarmth READ colorWarmth WRITE setColorWarmth NOTIFY stateChanged)
    Q_PROPERTY(QString lutPath READ lutPath WRITE setLutPath NOTIFY stateChanged)
    Q_PROPERTY(QString lutName READ lutName NOTIFY stateChanged)
    Q_PROPERTY(bool vignette READ vignette WRITE setVignette NOTIFY stateChanged)

    Q_PROPERTY(QString playbackMode READ playbackMode WRITE setPlaybackMode NOTIFY stateChanged)

    Q_PROPERTY(double freezeStartSec READ freezeStartSec WRITE setFreezeStartSec NOTIFY stateChanged)
    Q_PROPERTY(double freezeEndSec READ freezeEndSec WRITE setFreezeEndSec NOTIFY stateChanged)

    Q_PROPERTY(bool vidstabAvailable READ vidstabAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool stabilizeVideo READ stabilizeVideo WRITE setStabilizeVideo NOTIFY stateChanged)

    Q_PROPERTY(QString overlayText READ overlayText WRITE setOverlayText NOTIFY stateChanged)
    Q_PROPERTY(QString overlayPosition READ overlayPosition WRITE setOverlayPosition NOTIFY stateChanged)
    Q_PROPERTY(QString subtitlePath READ subtitlePath WRITE setSubtitlePath NOTIFY stateChanged)
    Q_PROPERTY(QString subtitleName READ subtitleName NOTIFY stateChanged)

    Q_PROPERTY(bool hwEncoderAvailable READ hwEncoderAvailable NOTIFY stateChanged)
    Q_PROPERTY(QString hwEncoderName READ hwEncoderName NOTIFY stateChanged)
    Q_PROPERTY(bool useHardwareEncode READ useHardwareEncode WRITE setUseHardwareEncode NOTIFY stateChanged)

    // Export format & live progress
    Q_PROPERTY(QString exportFormat READ exportFormat WRITE setExportFormat NOTIFY stateChanged)
    Q_PROPERTY(int targetSizeMb READ targetSizeMb WRITE setTargetSizeMb NOTIFY stateChanged)
    Q_PROPERTY(double exportProgress READ exportProgress NOTIFY progressChanged)
    Q_PROPERTY(QString exportEta READ exportEta NOTIFY progressChanged)
    Q_PROPERTY(double previewProgress READ previewProgress NOTIFY progressChanged)

    Q_PROPERTY(int activeEditCount READ activeEditCount NOTIFY stateChanged)
    Q_PROPERTY(bool hasVideoEdits READ hasActiveVideoEdits NOTIFY stateChanged)
    Q_PROPERTY(bool hasHeavyEffects READ hasHeavyEffects NOTIFY stateChanged)

    Q_PROPERTY(bool renderingPreview READ renderingPreview NOTIFY previewCacheChanged)
    Q_PROPERTY(bool previewCacheReady READ previewCacheReady NOTIFY previewCacheChanged)
    Q_PROPERTY(QUrl previewCacheUrl READ previewCacheUrl NOTIFY previewCacheChanged)
    Q_PROPERTY(QUrl previewThumbUrl READ previewThumbUrl NOTIFY previewCacheChanged)

    Q_PROPERTY(bool ytDlpAvailable READ ytDlpAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY stateChanged)
    Q_PROPERTY(QString downloadTarget READ downloadTarget NOTIFY stateChanged)

    Q_PROPERTY(bool exporting READ exporting NOTIFY stateChanged)
    Q_PROPERTY(bool canExport READ canExport NOTIFY stateChanged)
    Q_PROPERTY(bool toolsAvailable READ toolsAvailable NOTIFY stateChanged)

    Q_PROPERTY(QString outputPath READ outputPath NOTIFY stateChanged)
    Q_PROPERTY(QString outputName READ outputName NOTIFY stateChanged)
    Q_PROPERTY(QString defaultOutputName READ defaultOutputName NOTIFY stateChanged)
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

    // Multi-clip joiner
    QVariantList clips() const;
    QStringList clipPaths() const;
    int clipCount() const { return m_clips.size(); }
    QString clipTransition() const { return m_clipTransition; }
    void setClipTransition(const QString &transition);
    Q_INVOKABLE void pickAdditionalClip();
    Q_INVOKABLE bool addClip(const QString &pathOrUrl);
    Q_INVOKABLE void removeClip(int index);
    Q_INVOKABLE void moveClip(int fromIndex, int toIndex);

    double videoTrimStart() const { return m_videoTrimStart; }
    void setVideoTrimStart(double seconds);
    double videoTrimEnd() const { return m_videoTrimEnd; }
    void setVideoTrimEnd(double seconds);
    double trimmedDuration() const;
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
    bool cleanSpeech() const { return m_cleanSpeech; }
    void setCleanSpeech(bool enabled);
    bool autoDuck() const { return m_autoDuck; }
    void setAutoDuck(bool enabled);

    // Silence removal
    bool removeSilence() const { return m_removeSilence; }
    void setRemoveSilence(bool enabled);
    bool detectingSilence() const { return m_detectingSilence; }
    bool silenceAnalyzed() const { return m_silenceAnalyzed; }
    int silencePauseCount() const { return m_silencePauseCount; }
    double silenceSavedSec() const { return m_silenceSavedSec; }
    QList<TimeRange> keptSegments() const { return m_keptSegments; }
    Q_INVOKABLE void detectSilence();
    bool detectSilenceSync(QString *errorOut = nullptr);

    bool vocalSeparatorAvailable() const { return !m_vocalSeparatorBin.isEmpty(); }
    QString vocalSeparatorTool() const { return m_vocalSeparatorTool; }
    bool isolateVocals() const { return m_isolateVocals; }
    void setIsolateVocals(bool enabled);

    // Local AI Auto-Captions
    bool whisperAvailable() const { return !m_whisperBin.isEmpty(); }
    QString whisperTool() const { return m_whisperTool; }
    bool transcribing() const { return m_transcribing; }
    Q_INVOKABLE void generateAutoCaptions();
    Q_INVOKABLE void cancelAutoCaptions();

    bool enhanceVideo() const { return m_enhanceVideo; }
    void setEnhanceVideo(bool enabled);
    QVariantList masks() const;
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    bool canUndoMask() const { return canUndo(); }
    bool canRedoMask() const { return canRedo(); }
    bool losslessVideo() const;

    // Video editing getters/setters
    double playbackSpeed() const { return m_playbackSpeed; }
    void setPlaybackSpeed(double speed);
    QString smoothSlowMo() const { return m_smoothSlowMo; }
    void setSmoothSlowMo(const QString &mode);
    bool speedRampEnabled() const { return m_speedRampEnabled; }
    void setSpeedRampEnabled(bool enabled);
    double rampStart() const { return m_rampStart; }
    void setRampStart(double seconds);
    double rampEnd() const { return m_rampEnd; }
    void setRampEnd(double seconds);
    double rampSpeed() const { return m_rampSpeed; }
    void setRampSpeed(double speed);
    Q_INVOKABLE void setRampRange(double startSeconds, double endSeconds);

    QString aspectRatio() const { return m_aspectRatio; }
    void setAspectRatio(const QString &ratio);
    QString reframeMode() const { return m_reframeMode; }
    void setReframeMode(const QString &mode);
    double reframeOffset() const { return m_reframeOffset; }
    void setReframeOffset(double offset);

    bool flipHorizontal() const { return m_flipHorizontal; }
    void setFlipHorizontal(bool enabled);
    int rotateDegrees() const { return m_rotateDegrees; }
    void setRotateDegrees(int degrees);
    Q_INVOKABLE void rotateClockwise();

    bool videoFadeIn() const { return m_videoFadeIn; }
    void setVideoFadeIn(bool enabled);
    bool videoFadeOut() const { return m_videoFadeOut; }
    void setVideoFadeOut(bool enabled);

    QString colorPreset() const { return m_colorPreset; }
    void setColorPreset(const QString &preset);
    double colorBrightness() const { return m_colorBrightness; }
    void setColorBrightness(double value);
    double colorContrast() const { return m_colorContrast; }
    void setColorContrast(double value);
    double colorSaturation() const { return m_colorSaturation; }
    void setColorSaturation(double value);
    double colorWarmth() const { return m_colorWarmth; }
    void setColorWarmth(double value);
    QString lutPath() const { return m_lutPath; }
    void setLutPath(const QString &pathOrUrl);
    QString lutName() const;
    Q_INVOKABLE void pickLut();
    Q_INVOKABLE void clearLut();
    Q_INVOKABLE void resetColorAdjustments();
    bool vignette() const { return m_vignette; }
    void setVignette(bool enabled);

    QString playbackMode() const { return m_playbackMode; }
    void setPlaybackMode(const QString &mode);

    double freezeStartSec() const { return m_freezeStartSec; }
    void setFreezeStartSec(double seconds);
    double freezeEndSec() const { return m_freezeEndSec; }
    void setFreezeEndSec(double seconds);

    bool vidstabAvailable() const { return m_vidstabAvailable; }
    bool stabilizeVideo() const { return m_stabilizeVideo; }
    void setStabilizeVideo(bool enabled);

    QString overlayText() const { return m_overlayText; }
    void setOverlayText(const QString &text);
    QString overlayPosition() const { return m_overlayPosition; }
    void setOverlayPosition(const QString &position);
    QString subtitlePath() const { return m_subtitlePath; }
    void setSubtitlePath(const QString &pathOrUrl);
    QString subtitleName() const;
    Q_INVOKABLE void pickSubtitle();
    Q_INVOKABLE void clearSubtitle();

    bool hwEncoderAvailable() const { return !m_hwEncoderName.isEmpty(); }
    QString hwEncoderName() const { return m_hwEncoderName; }
    bool useHardwareEncode() const { return m_useHardwareEncode; }
    void setUseHardwareEncode(bool enabled);

    QString exportFormat() const { return m_exportFormat; }
    void setExportFormat(const QString &format);
    int targetSizeMb() const { return m_targetSizeMb; }
    void setTargetSizeMb(int mb);
    double exportProgress() const { return m_exportProgress; }
    QString exportEta() const { return m_exportEta; }
    double previewProgress() const { return m_previewProgress; }

    int activeEditCount() const;
    bool hasActiveVideoEdits() const { return !losslessVideo(); }
    bool hasHeavyEffects() const;
    Q_INVOKABLE void resetVideoEdits();

    bool renderingPreview() const { return m_renderingPreview; }
    bool previewCacheReady() const { return !m_previewCacheUrl.isEmpty(); }
    QUrl previewCacheUrl() const { return m_previewCacheUrl; }
    QUrl previewThumbUrl() const { return m_previewThumbUrl; }
    Q_INVOKABLE void renderPreview();
    Q_INVOKABLE void cancelPreviewRender();
    Q_INVOKABLE void invalidatePreviewCache();

    bool ytDlpAvailable() const { return !m_ytDlpBin.isEmpty(); }
    bool downloading() const { return m_downloading; }
    QString downloadTarget() const { return m_downloadTarget; }

    bool exporting() const { return m_exporting; }
    bool canExport() const;
    bool toolsAvailable() const { return m_toolsAvailable; }

    QString outputPath() const { return m_outputPath; }
    QString outputName() const;
    QString defaultOutputName() const;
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

    // Global undo/redo (undoMask/redoMask retained as aliases for backwards compatibility).
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void undoMask() { undo(); }
    Q_INVOKABLE void redoMask() { redo(); }
    Q_INVOKABLE void beginEditGroup();
    Q_INVOKABLE void endEditGroup();

    Q_INVOKABLE void downloadFromUrl(const QString &url, const QString &target);
    Q_INVOKABLE void cancelDownload();

    Q_INVOKABLE void exportDefault();
    Q_INVOKABLE void exportAs();
    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE bool saveCurrentFrame(double timestampSeconds, const QString &destinationPath = {});
    Q_INVOKABLE void openOutputFile();
    Q_INVOKABLE void openOutputFolder();
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE QString formatTime(double seconds) const;

    static double parseTime(const QString &text, bool *ok = nullptr);
    static int targetMbForFormat(const QString &exportFormat, int customTargetMb = 0);
    static int computeTargetVideoBitrateKbps(int targetMb, double durationSec, bool hasAudio,
                                             int *audioBitrateKbpsOut = nullptr);
    static QString defaultOutputPath(const QString &videoPath, bool hasReplacementAudio = true,
                                     const QString &exportFormat = "mp4", int targetSizeMb = 0);
    static QString findLatestVideo(const QString &directory);
    static MediaProbe probeFile(const QString &ffprobeBin, const QString &path);
    static MaskBox clampMaskToVideo(const MaskBox &box, int videoWidth, int videoHeight);

    static bool parseFfmpegProgressLine(const QString &line, qint64 *outTimeUsOut, bool *endedOut = nullptr);
    static double computeProgress(qint64 outTimeUs, double expectedDurationSec);
    static QString formatEta(double progress, double elapsedSec);
    static QList<TimeRange> parseSilenceDetectOutput(const QString &stderrText, double clipDuration,
                                                     double padSec = 0.08, double minKeepSec = 0.15,
                                                     int *pauseCountOut = nullptr);
    static QStringList buildWhisperArgs(const QString &tool, const QString &wavPath,
                                        const QString &outDir, const QString &modelPath = {});
    static QString findWhisperModelPath();

    static double computeTrimmedDuration(const ExportOptions &opts);
    static double computeEffectiveDuration(const ExportOptions &opts);
    static bool hasVideoEdits(const ExportOptions &opts);
    static QString escapeFilterValue(const QString &value);
    static QString escapeDrawtextText(const QString &text);
    static QString buildAtempoChain(double speed);
    static QString buildVideoFilterChain(const ExportOptions &opts);
    static QString buildVideoFilterGraph(const ExportOptions &opts, const QString &inLabel,
                                         const QString &outLabel, bool *isComplexOut = nullptr,
                                         bool includeVaapiUpload = false,
                                         bool includeTemporalFilters = true);
    static QStringList buildVidstabPass1Args(const ExportOptions &opts, const QString &trfPath);
    static QStringList buildFfmpegArgs(const ExportOptions &opts);
    static QStringList buildGifArgs(const ExportOptions &opts);
    static QStringList buildAudioOnlyArgs(const ExportOptions &opts);
    static QStringList buildFrameExportArgs(const ExportOptions &opts, double timestampSeconds,
                                            const QString &outPngPath);
    static QStringList buildPreviewRenderArgs(const ExportOptions &opts);
    static QStringList buildYtDlpArgs(const QString &url, const QString &downloadsDir, const QString &target);
    static QVariantList computePeaksFromPcm(const QByteArray &pcm16, int bucketCount = 160);
    static bool probeFilterAvailable(const QString &ffmpegBin, const QString &filterName);
    static QString detectHardwareEncoder(const QString &ffmpegBin, QString *vaapiDeviceOut = nullptr);

    // Synchronous export used by CLI mode and unit tests.
    bool exportToSync(const QString &destinationPath, QString *errorOut = nullptr);

signals:
    void stateChanged();
    void audioStartChanged();
    void trimChanged();
    void effectiveDurationChanged();
    void waveformChanged();
    void masksChanged();
    void historyChanged();
    void clipsChanged();
    void silenceChanged();
    void progressChanged();
    void previewCacheChanged();
    void previewRenderFinished(bool ok, const QUrl &previewUrl);
    void exportFinished(bool ok, const QString &outputPath);
    void downloadFinished(bool ok, const QString &target, const QString &filePath);

private:
    enum class ExportStage {
        Idle,
        DetectingSilence,
        StabilizingPass1,
        ExtractingOriginalAudio,
        IsolatingVocals,
        TwoPassEncodePass1,
        MuxingFinal
    };

    enum class PreviewStage {
        Idle,
        StabilizingPass1,
        Rendering
    };

    enum class CaptionStage {
        Idle,
        ExtractingWav,
        Transcribing
    };

    QString normalizePath(const QString &pathOrUrl) const;
    void detectVocalSeparator();
    void detectWhisperTool();
    void detectFfmpegCapabilities();
    void generateThumbnail(const QString &videoPath);
    void startWaveformExtraction(const QString &audioPath);
    ExportOptions currentExportOptions(const QString &tempOutputPath,
                                       const QString &isolatedVocalsPath = {},
                                       const QString &vidstabTrfPath = {},
                                       bool allowHardwareEncode = true) const;
    void startExport(const QString &destinationPath);
    void finishExportFailure(const QString &message);
    void startPostSilenceExportStages();
    void startAudioPrepOrFinalMux();
    void startVocalSeparationStage();
    void startFinalMuxStage(const QString &isolatedVocalsPath, bool allowHardwareEncode = true);
    void handleExportProgressOutput();
    void handlePreviewProgressOutput();
    void invalidateSilenceAnalysis();
    void recalcClipsMetadata(bool resetTrim);
    EditSnapshot captureSnapshot() const;
    void restoreSnapshot(const EditSnapshot &snap);
    void recordUndoSnapshot(const QString &coalesceTag = {});
    void clampRampToTrim();
    void startPreviewFinalPass();
    void finishPreviewFailure(const QString &message);
    void generatePreviewThumbnail(const QString &previewVideoPath);
    QStringList buildSilenceDetectArgs() const;
    static QString findIsolatedVocalsWav(const QString &stemsDir);

    FilePicker *m_picker = nullptr;
    QString m_downloadsDir;
    QString m_ffmpegBin;
    QString m_ffprobeBin;
    QString m_ytDlpBin;
    QString m_vocalSeparatorBin;
    QString m_vocalSeparatorTool;
    QString m_whisperBin;
    QString m_whisperTool;
    bool m_toolsAvailable = false;
    bool m_vidstabAvailable = false;
    QString m_hwEncoderName;
    QString m_vaapiDevice;

    QString m_lastVideoDir;
    QString m_lastAudioDir;
    QString m_lastSubtitleDir;
    QString m_lastLutDir;

    QString m_videoPath;
    QList<ClipItem> m_clips;
    QString m_clipTransition = "cut";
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
    bool m_cleanSpeech = false;
    bool m_autoDuck = false;
    bool m_isolateVocals = false;
    bool m_enhanceVideo = false;

    // Silence detection / jump-cut
    bool m_removeSilence = false;
    bool m_detectingSilence = false;
    bool m_silenceAnalyzed = false;
    int m_silencePauseCount = 0;
    double m_silenceSavedSec = 0.0;
    QList<TimeRange> m_keptSegments;
    QProcess m_silenceProcess;

    // Auto-captions
    bool m_transcribing = false;
    CaptionStage m_captionStage = CaptionStage::Idle;
    std::unique_ptr<QTemporaryDir> m_captionsDir;
    QString m_captionWavPath;
    QProcess m_captionProcess;

    // Video editing fields
    double m_playbackSpeed = 1.0;
    QString m_smoothSlowMo = "off";
    bool m_speedRampEnabled = false;
    double m_rampStart = 0.0;
    double m_rampEnd = 0.0;
    double m_rampSpeed = 0.5;

    QString m_aspectRatio = "original";
    QString m_reframeMode = "crop";
    double m_reframeOffset = 0.0;

    bool m_flipHorizontal = false;
    int m_rotateDegrees = 0;

    bool m_videoFadeIn = false;
    bool m_videoFadeOut = false;

    QString m_colorPreset = "none";
    double m_colorBrightness = 0.0;
    double m_colorContrast = 0.0;
    double m_colorSaturation = 0.0;
    double m_colorWarmth = 0.0;
    QString m_lutPath;
    bool m_vignette = false;

    QString m_playbackMode = "normal";

    double m_freezeStartSec = 0.0;
    double m_freezeEndSec = 0.0;

    bool m_stabilizeVideo = false;

    QString m_overlayText;
    QString m_overlayPosition = "bottom";
    QString m_subtitlePath;

    bool m_useHardwareEncode = false;
    QString m_exportFormat = "mp4";
    int m_targetSizeMb = 0;

    QList<MaskBox> m_masks;
    QList<EditSnapshot> m_undoStack;
    QList<EditSnapshot> m_redoStack;
    int m_editGroupDepth = 0;
    bool m_editGroupRecorded = false;
    bool m_restoringSnapshot = false;
    QString m_lastUndoTag;
    QElapsedTimer m_lastUndoTimer;

    bool m_downloading = false;
    QString m_downloadTarget;

    bool m_exporting = false;
    ExportStage m_exportStage = ExportStage::Idle;
    QString m_pendingDestPath;
    QString m_pendingTempPath;
    QString m_pendingTrfPath;
    QString m_pendingVocalsPath;
    QString m_pendingPassLogPath;
    int m_pendingTargetVideoKbps = 0;
    int m_pendingTargetAudioKbps = 128;
    bool m_tryingHardwareEncode = false;
    double m_exportProgress = 0.0;
    QString m_exportEta;
    double m_exportStageBase = 0.0;
    double m_exportStageWeight = 1.0;
    double m_exportExpectedDuration = 0.0;
    QByteArray m_exportProgressBuf;
    QElapsedTimer m_exportTimer;
    std::unique_ptr<QTemporaryDir> m_exportWorkDir;
    QString m_outputPath;
    QString m_statusText;
    QString m_errorText;

    QProcess m_exportProcess;
    QProcess m_previewProcess;
    QProcess m_waveformProcess;
    QProcess m_downloadProcess;
    QTemporaryDir m_thumbDir;

    bool m_renderingPreview = false;
    PreviewStage m_previewStage = PreviewStage::Idle;
    double m_previewProgress = 0.0;
    QByteArray m_previewProgressBuf;
    std::unique_ptr<QTemporaryDir> m_previewCacheDir;
    QString m_previewCachePath;
    QUrl m_previewCacheUrl;
    QUrl m_previewThumbUrl;
    QString m_previewPendingPath;
    QString m_previewPendingTrfPath;
    int m_previewCounter = 0;
};
