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
    bool isImage = false;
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

struct EffectLayer {
    QString id;
    QString effect = "blur"; // "blur", "pixel", "glitch", "vhs", "bw", "warm", "cyberpunk", "sepia", "negative", "sketch", "vivid", "brighten", "darken", "grain", "chroma", "bloom"
    double intensity = 0.7;  // 0.1..1.0
    bool hasRegion = false;  // false = full frame, true = exact pixel box (x, y, w, h)
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool hasTimeRange = false; // false = full clip, true = [start, end] seconds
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
    bool isImage = false;
    QUrl thumbUrl;
};

struct SfxHit {
    QString id;
    QString type = "whoosh"; // "whoosh", "bass_drop", "flash_pop", "shutter", "riser", "custom"
    double timestamp = 0.0;
    double volume = 0.8;
    QString customPath;
};

struct EditSnapshot {
    QList<ClipItem> clips;
    QString clipTransition = "cut";
    double transitionDuration = 0.30;
    QString photoMotion = "none";
    double defaultPhotoDuration = 1.5;
    bool hookEnabled = false;
    double beatDropSec = 2.5;
    QString transitionSfx = "none";
    QString transitionSfxPath;
    double sfxVolume = 0.75;
    QList<SfxHit> sfxHits;

    QList<MaskBox> masks;
    QList<EffectLayer> effectLayers;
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
    double colorGamma = 0.0;
    double sharpenAmount = 0.0;
    QString lutPath;
    bool vignette = false;

    // Creative visual FX, overlays & camera motion
    QString videoEffect = "none";
    double filmGrain = 0.0;
    double chromaShift = 0.0;
    double bloomAmount = 0.0;
    double blurAmount = 0.0;
    bool cinemaBars = false;
    QString frameStyle = "none";
    double zoomLevel = 1.0;
    QString cameraMotion = "none";

    QString playbackMode = "normal";
    double freezeStartSec = 0.0;
    double freezeEndSec = 0.0;
    bool stabilizeVideo = false;
    bool enhanceVideo = false;

    QString overlayText;
    QString overlayPosition = "bottom";
    QString overlayStyle = "pill";
    QString overlaySize = "medium";
    QString overlayTiming = "full";
    QString hookImagePath;
    double hookImageScale = 0.28;
    double hookImageY = 0.66;
    QString emblemPath;
    double emblemOpacity = 0.78;
    double emblemScale = 0.34;
    QString emblemTiming = "drop";
    QString subtitlePath;

    double originalVolume = 0.0;
    double newAudioVolume = 1.0;
    bool fadeIn = false;
    bool fadeOut = false;
    bool normalizeLoudness = false;
    bool isolateVocals = false;
    bool cleanSpeech = false;
    bool autoDuck = false;
    QString audioEffect = "none";
    int audioPitch = 0;
    double audioBass = 0.0;
    double audioTreble = 0.0;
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
    QList<bool> clipIsImage;
    QString clipTransition = "cut"; // "cut", "crossfade", "flash", "fadeblack", "zoom", "whip_left", "whip_right", "glitch"
    double transitionDuration = 0.30;
    QString photoMotion = "none";   // "none", "ken_burns", "zoom_punch", "alternating_pan"
    bool hookEnabled = false;
    double beatDropSec = 2.5;
    QString transitionSfx = "none"; // "none", "whoosh", "bass_drop", "flash_pop", "shutter", "riser", "custom"
    QString transitionSfxPath;
    double sfxVolume = 0.75;
    QList<SfxHit> sfxHits;
    QList<double> beatTimestamps;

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
    QString audioEffect = "none"; // "none", "reverb", "hall", "slowed_reverb", "lofi", "telephone", "bass_boost", "wide", "underwater", "robot"
    int audioPitch = 0;           // -6..+6 semitones
    double audioBass = 0.0;       // -10..+10 dB
    double audioTreble = 0.0;     // -10..+10 dB
    bool removeSilence = false;
    QList<TimeRange> keptSegments;
    bool enhanceVideo = false;
    QList<MaskBox> masks;
    QList<EffectLayer> effectLayers;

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
    QString colorPreset = "none";     // "none", "warm", "moody", "vivid", "crisp", "bw", "teal_orange", "vintage", "cyberpunk", "noir", "sepia", "pastel", "golden"
    double colorBrightness = 0.0;     // -0.5..0.5
    double colorContrast = 0.0;       // -0.5..0.5
    double colorSaturation = 0.0;     // -1.0..1.0
    double colorWarmth = 0.0;         // -1.0..1.0
    double colorGamma = 0.0;          // -0.5..0.5
    double sharpenAmount = 0.0;       // -1.0..1.0
    QString lutPath;
    bool vignette = false;

    // 5b. Creative Visual FX, Overlays & Camera Motion
    QString videoEffect = "none";     // "none", "vhs", "glitch", "dreamy", "pixel", "sketch", "trails", "mirror", "negative"
    double filmGrain = 0.0;           // 0..1
    double chromaShift = 0.0;         // 0..1
    double bloomAmount = 0.0;         // 0..1
    double blurAmount = 0.0;          // 0..1
    bool cinemaBars = false;
    QString frameStyle = "none";      // "none", "thin", "polaroid", "film"
    double zoomLevel = 1.0;           // 1.0..2.0
    QString cameraMotion = "none";    // "none", "zoom_in", "zoom_out", "pan_left", "pan_right", "shake", "pulse"

    // 6. Reverse / boomerang
    QString playbackMode = "normal";  // "normal", "reverse", "boomerang"

    // 7. Freeze frame hold (hook / end card)
    double freezeStartSec = 0.0;      // 0..3
    double freezeEndSec = 0.0;        // 0..3

    // 8. 2-pass video stabilization
    bool stabilizeVideo = false;

    // 9. Quick text overlay, PNG hook/emblem overlays & subtitle burn-in
    QString overlayText;
    QString overlayPosition = "bottom"; // "top", "center", "bottom"
    QString overlayStyle = "pill";      // "pill", "bold", "neon", "minimal", "cinema"
    QString overlaySize = "medium";     // "small", "medium", "large"
    QString overlayTiming = "full";     // "full", "hook", "drop"
    QString hookImagePath;
    double hookImageScale = 0.28;       // 0.10..0.60 of canvas width
    double hookImageY = 0.66;           // 0.10..0.90 normalized center Y
    QString emblemPath;
    double emblemOpacity = 0.78;        // 0.10..1.0
    double emblemScale = 0.34;          // 0.10..0.75 of canvas width
    QString emblemTiming = "drop";      // "drop", "full", "hook"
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

    // Multi-clip & Photo Montage sequence
    Q_PROPERTY(QVariantList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(QStringList clipPaths READ clipPaths NOTIFY clipsChanged)
    Q_PROPERTY(int clipCount READ clipCount NOTIFY clipsChanged)
    Q_PROPERTY(bool hasPhotos READ hasPhotos NOTIFY clipsChanged)
    Q_PROPERTY(bool firstClipIsImage READ firstClipIsImage NOTIFY clipsChanged)
    Q_PROPERTY(int photoCount READ photoCount NOTIFY clipsChanged)
    Q_PROPERTY(double defaultPhotoDuration READ defaultPhotoDuration WRITE setDefaultPhotoDuration NOTIFY stateChanged)
    Q_PROPERTY(QString clipTransition READ clipTransition WRITE setClipTransition NOTIFY stateChanged)
    Q_PROPERTY(double transitionDuration READ transitionDuration WRITE setTransitionDuration NOTIFY stateChanged)
    Q_PROPERTY(QString photoMotion READ photoMotion WRITE setPhotoMotion NOTIFY stateChanged)
    Q_PROPERTY(bool hookEnabled READ hookEnabled WRITE setHookEnabled NOTIFY stateChanged)
    Q_PROPERTY(double beatDropSec READ beatDropSec WRITE setBeatDropSec NOTIFY stateChanged)
    Q_PROPERTY(QString transitionSfx READ transitionSfx WRITE setTransitionSfx NOTIFY stateChanged)
    Q_PROPERTY(QString transitionSfxPath READ transitionSfxPath WRITE setTransitionSfxPath NOTIFY stateChanged)
    Q_PROPERTY(QString transitionSfxName READ transitionSfxName NOTIFY stateChanged)
    Q_PROPERTY(double sfxVolume READ sfxVolume WRITE setSfxVolume NOTIFY stateChanged)
    Q_PROPERTY(QVariantList sfxHits READ sfxHits NOTIFY sfxHitsChanged)
    Q_PROPERTY(QVariantList beatTimestamps READ beatTimestamps NOTIFY beatsChanged)
    Q_PROPERTY(int estimatedBpm READ estimatedBpm NOTIFY beatsChanged)
    Q_PROPERTY(double detectedDropSec READ detectedDropSec NOTIFY beatsChanged)
    Q_PROPERTY(int beatsPerCut READ beatsPerCut WRITE setBeatsPerCut NOTIFY stateChanged)
    Q_PROPERTY(double beatMultiplier READ beatMultiplier WRITE setBeatMultiplier NOTIFY stateChanged)
    Q_PROPERTY(bool detectingBeats READ detectingBeats NOTIFY beatsChanged)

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
    Q_PROPERTY(QString audioEffect READ audioEffect WRITE setAudioEffect NOTIFY stateChanged)
    Q_PROPERTY(int audioPitch READ audioPitch WRITE setAudioPitch NOTIFY stateChanged)
    Q_PROPERTY(double audioBass READ audioBass WRITE setAudioBass NOTIFY stateChanged)
    Q_PROPERTY(double audioTreble READ audioTreble WRITE setAudioTreble NOTIFY stateChanged)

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
    Q_PROPERTY(QVariantList effectLayers READ effectLayers NOTIFY effectLayersChanged)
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
    Q_PROPERTY(double colorGamma READ colorGamma WRITE setColorGamma NOTIFY stateChanged)
    Q_PROPERTY(double sharpenAmount READ sharpenAmount WRITE setSharpenAmount NOTIFY stateChanged)
    Q_PROPERTY(QString lutPath READ lutPath WRITE setLutPath NOTIFY stateChanged)
    Q_PROPERTY(QString lutName READ lutName NOTIFY stateChanged)
    Q_PROPERTY(bool vignette READ vignette WRITE setVignette NOTIFY stateChanged)

    // Creative Visual FX, Overlays & Camera Motion
    Q_PROPERTY(QString videoEffect READ videoEffect WRITE setVideoEffect NOTIFY stateChanged)
    Q_PROPERTY(double filmGrain READ filmGrain WRITE setFilmGrain NOTIFY stateChanged)
    Q_PROPERTY(double chromaShift READ chromaShift WRITE setChromaShift NOTIFY stateChanged)
    Q_PROPERTY(double bloomAmount READ bloomAmount WRITE setBloomAmount NOTIFY stateChanged)
    Q_PROPERTY(double blurAmount READ blurAmount WRITE setBlurAmount NOTIFY stateChanged)
    Q_PROPERTY(bool cinemaBars READ cinemaBars WRITE setCinemaBars NOTIFY stateChanged)
    Q_PROPERTY(QString frameStyle READ frameStyle WRITE setFrameStyle NOTIFY stateChanged)
    Q_PROPERTY(double zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY stateChanged)
    Q_PROPERTY(QString cameraMotion READ cameraMotion WRITE setCameraMotion NOTIFY stateChanged)

    Q_PROPERTY(QString playbackMode READ playbackMode WRITE setPlaybackMode NOTIFY stateChanged)

    Q_PROPERTY(double freezeStartSec READ freezeStartSec WRITE setFreezeStartSec NOTIFY stateChanged)
    Q_PROPERTY(double freezeEndSec READ freezeEndSec WRITE setFreezeEndSec NOTIFY stateChanged)

    Q_PROPERTY(bool vidstabAvailable READ vidstabAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool stabilizeVideo READ stabilizeVideo WRITE setStabilizeVideo NOTIFY stateChanged)

    Q_PROPERTY(QString overlayText READ overlayText WRITE setOverlayText NOTIFY stateChanged)
    Q_PROPERTY(QString overlayPosition READ overlayPosition WRITE setOverlayPosition NOTIFY stateChanged)
    Q_PROPERTY(QString overlayStyle READ overlayStyle WRITE setOverlayStyle NOTIFY stateChanged)
    Q_PROPERTY(QString overlaySize READ overlaySize WRITE setOverlaySize NOTIFY stateChanged)
    Q_PROPERTY(QString overlayTiming READ overlayTiming WRITE setOverlayTiming NOTIFY stateChanged)
    Q_PROPERTY(QString hookImagePath READ hookImagePath WRITE setHookImagePath NOTIFY stateChanged)
    Q_PROPERTY(QUrl hookImageUrl READ hookImageUrl NOTIFY stateChanged)
    Q_PROPERTY(QString hookImageName READ hookImageName NOTIFY stateChanged)
    Q_PROPERTY(double hookImageScale READ hookImageScale WRITE setHookImageScale NOTIFY stateChanged)
    Q_PROPERTY(double hookImageY READ hookImageY WRITE setHookImageY NOTIFY stateChanged)
    Q_PROPERTY(QString emblemPath READ emblemPath WRITE setEmblemPath NOTIFY stateChanged)
    Q_PROPERTY(QUrl emblemUrl READ emblemUrl NOTIFY stateChanged)
    Q_PROPERTY(QString emblemName READ emblemName NOTIFY stateChanged)
    Q_PROPERTY(double emblemOpacity READ emblemOpacity WRITE setEmblemOpacity NOTIFY stateChanged)
    Q_PROPERTY(double emblemScale READ emblemScale WRITE setEmblemScale NOTIFY stateChanged)
    Q_PROPERTY(QString emblemTiming READ emblemTiming WRITE setEmblemTiming NOTIFY stateChanged)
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

    // Multi-clip & Photo Montage sequence
    QVariantList clips() const;
    QStringList clipPaths() const;
    int clipCount() const { return m_clips.size(); }
    bool hasPhotos() const;
    bool firstClipIsImage() const { return !m_clips.isEmpty() && m_clips.first().isImage; }
    int photoCount() const;
    double defaultPhotoDuration() const { return m_defaultPhotoDuration; }
    void setDefaultPhotoDuration(double seconds);
    QString clipTransition() const { return m_clipTransition; }
    void setClipTransition(const QString &transition);
    double transitionDuration() const { return m_transitionDuration; }
    void setTransitionDuration(double seconds);
    QString photoMotion() const { return m_photoMotion; }
    void setPhotoMotion(const QString &motion);
    bool hookEnabled() const { return m_hookEnabled; }
    void setHookEnabled(bool enabled);
    double beatDropSec() const { return m_beatDropSec; }
    void setBeatDropSec(double seconds);
    Q_INVOKABLE void setBeatDropAtPlayhead(double playheadSec);
    Q_INVOKABLE void pickHookEditPhotos();
    QString transitionSfx() const { return m_transitionSfx; }
    void setTransitionSfx(const QString &sfx);
    QString transitionSfxPath() const { return m_transitionSfxPath; }
    void setTransitionSfxPath(const QString &pathOrUrl);
    QString transitionSfxName() const;
    double sfxVolume() const { return m_sfxVolume; }
    void setSfxVolume(double volume);
    QVariantList sfxHits() const;
    QVariantList beatTimestamps() const;
    int estimatedBpm() const { return m_estimatedBpm; }
    double detectedDropSec() const { return m_detectedDropSec; }
    int beatsPerCut() const { return m_beatsPerCut; }
    void setBeatsPerCut(int beats);
    double beatMultiplier() const { return m_beatMultiplier; }
    void setBeatMultiplier(double mult);
    bool detectingBeats() const { return m_detectingBeats; }

    Q_INVOKABLE void pickPhotos();
    Q_INVOKABLE void pickAdditionalClip();
    Q_INVOKABLE bool setMediaPaths(const QStringList &pathsOrUrls);
    Q_INVOKABLE bool addClips(const QStringList &pathsOrUrls);
    Q_INVOKABLE bool addClip(const QString &pathOrUrl);
    Q_INVOKABLE void setClipDuration(int index, double seconds);
    Q_INVOKABLE void setClipEndAtTime(int index, double endSeconds);
    Q_INVOKABLE void rollClipBoundary(int leftIndex, double deltaSeconds);
    Q_INVOKABLE void applyUniformPhotoDuration(double seconds);
    Q_INVOKABLE void removeClip(int index);
    Q_INVOKABLE void moveClip(int fromIndex, int toIndex);
    Q_INVOKABLE void pickTransitionSfx();
    Q_INVOKABLE void clearTransitionSfx();
    Q_INVOKABLE QString addSfxHit(const QString &type, double timestampSec, double volume = 0.8,
                                  const QString &customPath = {});
    Q_INVOKABLE void removeSfxHit(const QString &id);
    Q_INVOKABLE void clearSfxHits();
    Q_INVOKABLE void syncClipsToBeats();
    Q_INVOKABLE void fillClipsToAudio();
    bool syncClipsToBeatsSync(QString *errorOut = nullptr);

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
    QString audioEffect() const { return m_audioEffect; }
    void setAudioEffect(const QString &effect);
    int audioPitch() const { return m_audioPitch; }
    void setAudioPitch(int semitones);
    double audioBass() const { return m_audioBass; }
    void setAudioBass(double db);
    double audioTreble() const { return m_audioTreble; }
    void setAudioTreble(double db);
    Q_INVOKABLE void resetAudioEffects();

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
    QVariantList effectLayers() const;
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
    double colorGamma() const { return m_colorGamma; }
    void setColorGamma(double value);
    double sharpenAmount() const { return m_sharpenAmount; }
    void setSharpenAmount(double value);
    QString lutPath() const { return m_lutPath; }
    void setLutPath(const QString &pathOrUrl);
    QString lutName() const;
    Q_INVOKABLE void pickLut();
    Q_INVOKABLE void clearLut();
    Q_INVOKABLE void resetColorAdjustments();
    bool vignette() const { return m_vignette; }
    void setVignette(bool enabled);

    // Creative Visual FX, Overlays & Camera Motion
    QString videoEffect() const { return m_videoEffect; }
    void setVideoEffect(const QString &effect);
    double filmGrain() const { return m_filmGrain; }
    void setFilmGrain(double value);
    double chromaShift() const { return m_chromaShift; }
    void setChromaShift(double value);
    double bloomAmount() const { return m_bloomAmount; }
    void setBloomAmount(double value);
    double blurAmount() const { return m_blurAmount; }
    void setBlurAmount(double value);
    bool cinemaBars() const { return m_cinemaBars; }
    void setCinemaBars(bool enabled);
    QString frameStyle() const { return m_frameStyle; }
    void setFrameStyle(const QString &style);
    double zoomLevel() const { return m_zoomLevel; }
    void setZoomLevel(double value);
    QString cameraMotion() const { return m_cameraMotion; }
    void setCameraMotion(const QString &motion);
    Q_INVOKABLE void resetVisualEffects();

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
    QString overlayStyle() const { return m_overlayStyle; }
    void setOverlayStyle(const QString &style);
    QString overlaySize() const { return m_overlaySize; }
    void setOverlaySize(const QString &size);
    QString overlayTiming() const { return m_overlayTiming; }
    void setOverlayTiming(const QString &timing);

    QString hookImagePath() const { return m_hookImagePath; }
    void setHookImagePath(const QString &pathOrUrl);
    QUrl hookImageUrl() const { return m_hookImagePath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_hookImagePath); }
    QString hookImageName() const;
    double hookImageScale() const { return m_hookImageScale; }
    void setHookImageScale(double scale);
    double hookImageY() const { return m_hookImageY; }
    void setHookImageY(double yNorm);
    Q_INVOKABLE void pickHookImage();
    Q_INVOKABLE void clearHookImage();

    QString emblemPath() const { return m_emblemPath; }
    void setEmblemPath(const QString &pathOrUrl);
    QUrl emblemUrl() const { return m_emblemPath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_emblemPath); }
    QString emblemName() const;
    double emblemOpacity() const { return m_emblemOpacity; }
    void setEmblemOpacity(double opacity);
    double emblemScale() const { return m_emblemScale; }
    void setEmblemScale(double scale);
    QString emblemTiming() const { return m_emblemTiming; }
    void setEmblemTiming(const QString &timing);
    Q_INVOKABLE void pickEmblemImage();
    Q_INVOKABLE void clearEmblemImage();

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
    Q_INVOKABLE bool loadDemoProject();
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

    Q_INVOKABLE QString addEffectLayer(const QString &effect, double intensity = 0.7,
                                       bool hasRegion = false, int x = 0, int y = 0, int w = 0, int h = 0,
                                       bool hasTimeRange = false, double start = 0.0, double end = 0.0);
    Q_INVOKABLE void updateEffectLayer(const QString &id, const QString &effect, double intensity,
                                       bool hasRegion, int x, int y, int w, int h,
                                       bool hasTimeRange, double start, double end);
    Q_INVOKABLE void removeEffectLayer(const QString &id);
    Q_INVOKABLE void clearEffectLayers();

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
    static EffectLayer clampEffectLayerToVideo(const EffectLayer &layer, int videoWidth, int videoHeight);
    static bool isImagePath(const QString &path);
    static bool isValidTransition(const QString &transition);
    static bool isValidPhotoMotion(const QString &motion);
    static bool isValidSfxType(const QString &type);
    static QString xfadeNameForTransition(const QString &transition);
    static void computePhotoCanvasSize(int firstW, int firstH, int *outW, int *outH);
    static QList<double> detectBeatsFromPcm(const QByteArray &pcm16, int sampleRate,
                                            double minIntervalSec = 0.28, double maxDurationSec = 60.0);
    static int estimateBpmFromPcm(const QByteArray &pcm16, int sampleRate, double maxDurationSec = 60.0);
    static double detectBeatDropFromPcm(const QByteArray &pcm16, int sampleRate, double maxDurationSec = 60.0);
    static QList<double> computeTransitionTimestamps(const ExportOptions &opts);
    static bool isValidLayerEffect(const QString &effect);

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
                                         bool includeTemporalFilters = true,
                                         int hookImageInputIdx = -1,
                                         int emblemInputIdx = -1);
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
    void effectLayersChanged();
    void historyChanged();
    void clipsChanged();
    void sfxHitsChanged();
    void beatsChanged();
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
    void applyDetectedBeats(const QList<double> &beats, int estimatedBpm = 0, double detectedDropSec = -1.0);
    QStringList buildBeatDetectArgs() const;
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
    double m_transitionDuration = 0.30;
    QString m_photoMotion = "none";
    double m_defaultPhotoDuration = 1.5;
    bool m_hookEnabled = false;
    double m_beatDropSec = 2.5;
    QString m_transitionSfx = "none";
    QString m_transitionSfxPath;
    double m_sfxVolume = 0.75;
    QList<SfxHit> m_sfxHits;
    QList<double> m_beatTimestamps;
    int m_estimatedBpm = 0;
    double m_detectedDropSec = 0.0;
    int m_beatsPerCut = 1;
    double m_beatMultiplier = 1.0;
    bool m_detectingBeats = false;
    QProcess m_beatProcess;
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
    QString m_audioEffect = "none";
    int m_audioPitch = 0;
    double m_audioBass = 0.0;
    double m_audioTreble = 0.0;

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
    double m_colorGamma = 0.0;
    double m_sharpenAmount = 0.0;
    QString m_lutPath;
    bool m_vignette = false;

    QString m_videoEffect = "none";
    double m_filmGrain = 0.0;
    double m_chromaShift = 0.0;
    double m_bloomAmount = 0.0;
    double m_blurAmount = 0.0;
    bool m_cinemaBars = false;
    QString m_frameStyle = "none";
    double m_zoomLevel = 1.0;
    QString m_cameraMotion = "none";

    QString m_playbackMode = "normal";

    double m_freezeStartSec = 0.0;
    double m_freezeEndSec = 0.0;

    bool m_stabilizeVideo = false;

    QString m_overlayText;
    QString m_overlayPosition = "bottom";
    QString m_overlayStyle = "pill";
    QString m_overlaySize = "medium";
    QString m_overlayTiming = "full";
    QString m_hookImagePath;
    double m_hookImageScale = 0.28;
    double m_hookImageY = 0.66;
    QString m_emblemPath;
    double m_emblemOpacity = 0.78;
    double m_emblemScale = 0.34;
    QString m_emblemTiming = "drop";
    QString m_subtitlePath;

    bool m_useHardwareEncode = false;
    QString m_exportFormat = "mp4";
    int m_targetSizeMb = 0;

    QList<MaskBox> m_masks;
    QList<EffectLayer> m_effectLayers;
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
    std::unique_ptr<QTemporaryDir> m_demoDir;
    QString m_previewCachePath;
    QUrl m_previewCacheUrl;
    QUrl m_previewThumbUrl;
    QString m_previewPendingPath;
    QString m_previewPendingTrfPath;
    int m_previewCounter = 0;
};
