#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <cstring>

#include "backend.h"
#include "cli.h"
#include "filepicker.h"
#include "library.h"
#include "recipes.h"
#include "theme.h"
#include "translator.h"

class FakeFilePicker : public FilePicker {
public:
    QString nextOpenPath;
    QStringList nextOpenPaths;
    QString nextFolderPath;
    QString nextSavePath;

    void openFile(const QString &, const QString &, const QStringList &, const QString &, Callback cb) override {
        cb(nextOpenPath, {});
    }
    void openFiles(const QString &, const QString &, const QStringList &, const QString &, MultiCallback cb) override {
        if (!nextOpenPaths.isEmpty())
            cb(nextOpenPaths, {});
        else
            cb(nextOpenPath.isEmpty() ? QStringList{} : QStringList{nextOpenPath}, {});
    }
    void openFolder(const QString &, const QString &, Callback cb) override {
        cb(nextFolderPath, {});
    }
    void saveFile(const QString &, const QString &, const QString &, Callback cb) override {
        cb(nextSavePath, {});
    }
};

class DubTests : public QObject {
    Q_OBJECT

private slots:
    void parseAndFormatTime() {
        bool ok = false;
        QCOMPARE(Backend::parseTime("1:06", &ok), 66.0);
        QVERIFY(ok);
        QCOMPARE(Backend::parseTime("65.5", &ok), 65.5);
        QVERIFY(ok);
        QCOMPARE(Backend::parseTime("01:02:03", &ok), 3723.0);
        QVERIFY(ok);
        QCOMPARE(Backend::parseTime("bad", &ok), 0.0);
        QVERIFY(!ok);

        Backend backend;
        QCOMPARE(backend.formatTime(66.0), QString("1:06"));
        QCOMPARE(backend.formatTime(3661.0), QString("1:01:01"));
    }

    void buildFfmpegArgsLosslessWithFadesAndLoudnorm() {
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/a.mkv";
        opts.tempOutputPath = "/tmp/.tmp.mp4";
        opts.videoDuration = 16.8;
        opts.audioStart = 65.8;
        opts.newAudioVolume = 1.25;
        opts.fadeIn = true;
        opts.fadeOut = true;
        opts.normalizeLoudness = true;

        const QStringList args = Backend::buildFfmpegArgs(opts);
        QVERIFY(args.contains("-stream_loop"));
        QVERIFY(args.contains("-ss"));
        QVERIFY(args.contains("65.800"));
        QVERIFY(args.contains("-c:v"));
        QVERIFY(args.contains("copy"));
        QVERIFY(args.contains("-shortest"));
        const int afIdx = args.indexOf("-af");
        QVERIFY(afIdx >= 0 && afIdx + 1 < args.size());
        const QString af = args.at(afIdx + 1);
        QVERIFY(af.contains("volume=1.250"));
        QVERIFY(af.contains("afade=t=in:st=0:d=0.400"));
        QVERIFY(af.contains("afade=t=out:"));
        QVERIFY(af.contains("loudnorm=I=-14:TP=-1.5:LRA=11"));
    }

    void buildFfmpegArgsMixAndIsolatedVocals() {
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/a.mp3";
        opts.isolatedVocalsPath = "/tmp/stems/vocals.wav";
        opts.tempOutputPath = "/tmp/.tmp.mp4";
        opts.videoDuration = 12.0;
        opts.videoHasAudio = true;
        opts.originalVolume = 0.7;
        opts.newAudioVolume = 0.5;
        opts.fadeOut = true;
        opts.normalizeLoudness = true;

        const QStringList args = Backend::buildFfmpegArgs(opts);
        QVERIFY(args.contains("/tmp/stems/vocals.wav"));
        const int fcIdx = args.indexOf("-filter_complex");
        QVERIFY(fcIdx >= 0 && fcIdx + 1 < args.size());
        const QString fc = args.at(fcIdx + 1);
        QVERIFY(fc.contains("[2:a:0]"));
        QVERIFY(fc.contains("amix=inputs=2:duration=first:dropout_transition=0:normalize=0"));
        QVERIFY(fc.contains("volume=0.700"));
        QVERIFY(fc.contains("volume=0.500"));
        QVERIFY(fc.contains("loudnorm=I=-14:TP=-1.5:LRA=11"));
        QVERIFY(args.contains("[aout]"));
        QVERIFY(args.contains("copy")); // Still lossless video when no trim/mask/enhance!
    }

    void clampMaskAndVideoFilterChain() {
        MaskBox edgeBox;
        edgeBox.x = 0;
        edgeBox.y = 0;
        edgeBox.w = 640;
        edgeBox.h = 360;
        const MaskBox clamped = Backend::clampMaskToVideo(edgeBox, 640, 360);
        QCOMPARE(clamped.x, 1);
        QCOMPARE(clamped.y, 1);
        QCOMPARE(clamped.w, 638);
        QCOMPARE(clamped.h, 358);

        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/a.mp3";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoWidth = 720;
        opts.videoHeight = 1280;
        opts.videoDuration = 10.0;
        opts.videoTrimStart = 2.0;
        opts.videoTrimEnd = 8.0;
        opts.enhanceVideo = true;

        MaskBox timed;
        timed.x = 50;
        timed.y = 100;
        timed.w = 200;
        timed.h = 60;
        timed.hasTimeRange = true;
        timed.start = 3.0;
        timed.end = 6.5;
        opts.masks.append(timed);

        const QString vf = Backend::buildVideoFilterChain(opts);
        QVERIFY(vf.contains("delogo=x=50:y=100:w=200:h=60:enable='between(t,1.000,4.500)'"));
        QVERIFY(vf.contains("hqdn3d=1.5:1.5:6:6"));
        QVERIFY(vf.contains("flags=lanczos"));
        QVERIFY(vf.contains("unsharp=5:5:0.7:5:5:0.0"));
        QVERIFY(vf.contains("eq=contrast=1.04:saturation=1.06:brightness=0.01"));
        QVERIFY(vf.indexOf("delogo=") < vf.indexOf("hqdn3d="));

        const QStringList args = Backend::buildFfmpegArgs(opts);
        QVERIFY(args.contains("-vf"));
        QVERIFY(args.contains("libx264"));
        QVERIFY(!args.contains("copy"));
    }

    void maskUndoRedoUpdatesLosslessState() {
        Backend backend;
        QVERIFY(backend.losslessVideo());
        QVERIFY(!backend.canUndoMask());
        QVERIFY(!backend.canRedoMask());

        const QString id1 = backend.addMask(10, 20, 100, 40);
        QVERIFY(!id1.isEmpty());
        QCOMPARE(backend.masks().size(), 1);
        QVERIFY(!backend.losslessVideo());
        QVERIFY(backend.canUndoMask());

        backend.updateMaskTime(id1, true, 1.0, 4.0);
        QVERIFY(backend.masks().first().toMap().value("hasTimeRange").toBool());

        backend.undoMask();
        QVERIFY(!backend.masks().first().toMap().value("hasTimeRange").toBool());
        QVERIFY(backend.canRedoMask());

        backend.undoMask();
        QCOMPARE(backend.masks().size(), 0);
        QVERIFY(backend.losslessVideo());

        backend.redoMask();
        QCOMPARE(backend.masks().size(), 1);
        QVERIFY(!backend.losslessVideo());

        backend.clearMasks();
        QCOMPARE(backend.masks().size(), 0);
        QVERIFY(backend.losslessVideo());
    }

    void computePeaksFromPcmNormalizesBuckets() {
        QByteArray pcm(200 * 2, '\0');
        // Put a strong peak in the second half and smaller peak in the first half.
        qint16 quiet = 8000;
        qint16 loud = -32000;
        std::memcpy(pcm.data() + 10 * 2, &quiet, sizeof(qint16));
        std::memcpy(pcm.data() + 150 * 2, &loud, sizeof(qint16));

        const QVariantList peaks = Backend::computePeaksFromPcm(pcm, 10);
        QCOMPARE(peaks.size(), 10);
        QVERIFY(peaks.at(0).toDouble() >= 0.2 && peaks.at(0).toDouble() <= 0.3);
        QCOMPARE(peaks.at(7).toDouble(), 1.0);
        QCOMPARE(peaks.at(3).toDouble(), 0.05); // silent bucket floor
    }

    void buildYtDlpArgsFormatsVideoAndAudio() {
        const QStringList vArgs = Backend::buildYtDlpArgs("https://example.com/v", "/tmp/dl", "video");
        QVERIFY(vArgs.contains("--no-playlist"));
        QVERIFY(vArgs.contains("--print"));
        QVERIFY(vArgs.contains("after_move:filepath"));
        QVERIFY(vArgs.contains("--merge-output-format"));
        QVERIFY(vArgs.contains("mp4"));

        const QStringList aArgs = Backend::buildYtDlpArgs("https://example.com/a", "/tmp/dl", "audio");
        QVERIFY(aArgs.contains("-x"));
        QVERIFY(aArgs.contains("--audio-format"));
        QVERIFY(aArgs.contains("m4a"));
    }

    void audioLibraryPersistsBookmarksAndFiltersFolder() {
        QTemporaryDir dir;
        const QString jsonPath = dir.filePath("library.json");
        const QString musicDir = dir.filePath("tracks");
        QDir().mkpath(musicDir + "/nasheeds");

        write(musicDir + "/alpha.mp3", "dummy");
        write(musicDir + "/nasheeds/golden_hour.m4a", "dummy");
        write(musicDir + "/readme.txt", "ignore");

        FakeFilePicker picker;
        picker.nextFolderPath = musicDir;

        {
            AudioLibrary lib(&picker, jsonPath);
            lib.addBookmark("Chorus Drop", musicDir + "/alpha.mp3", 66.5, 180.0);
            // Updating nearly identical timestamp deduplicates instead of creating a duplicate.
            lib.addBookmark("Chorus Drop v2", musicDir + "/alpha.mp3", 66.6, 180.0);
            QCOMPARE(lib.bookmarks().size(), 1);
            QCOMPARE(lib.bookmarks().first().toMap().value("label").toString(), QString("Chorus Drop v2"));

            lib.pickPinnedFolder();
            QCOMPARE(lib.pinnedFolder(), QFileInfo(musicDir).absoluteFilePath());
            QCOMPARE(lib.folderItems().size(), 2);

            lib.setFilterText("golden");
            QCOMPARE(lib.folderItems().size(), 1);
            QCOMPARE(lib.folderItems().first().toMap().value("name").toString(), QString("golden_hour.m4a"));
        }

        // Reload from disk to confirm atomic persistence.
        AudioLibrary reloaded(nullptr, jsonPath);
        QCOMPARE(reloaded.bookmarks().size(), 1);
        QCOMPARE(reloaded.bookmarks().first().toMap().value("label").toString(), QString("Chorus Drop v2"));
        QCOMPARE(reloaded.pinnedFolder(), QFileInfo(musicDir).absoluteFilePath());
        QCOMPARE(reloaded.folderItems().size(), 2);

        const QString id = reloaded.bookmarks().first().toMap().value("id").toString();
        reloaded.removeBookmark(id);
        QCOMPARE(reloaded.bookmarks().size(), 0);
    }

    void vocalIsolationReportsClearlyWhenToolMissing() {
        Backend backend;
        if (backend.vocalSeparatorAvailable())
            QSKIP("demucs or audio-separator is installed on this host");

        backend.setIsolateVocals(true);
        QVERIFY(!backend.isolateVocals());
        QVERIFY(backend.errorText().contains("uv tool install demucs"));
    }

    void endToEndSwapAndEnhancedTrimDelogoExport() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("clip.mp4");
        const QString aud = dir.filePath("music.mp4");
        const QString outLossless = dir.filePath("clip_dubbed.mp4");
        const QString outEdited = dir.filePath("clip_edited.mp4");

        // Synthesize a 3s video with 220Hz tone and a 4s 880Hz audio video.
        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=3",
                          "-f", "lavfi", "-i", "sine=frequency=220:duration=3",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p1.waitForFinished(15000));
        QCOMPARE(p1.exitCode(), 0);

        QProcess p2;
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=red:s=320x240:d=4",
                          "-f", "lavfi", "-i", "sine=frequency=880:duration=4",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", aud});
        QVERIFY(p2.waitForFinished(15000));
        QCOMPARE(p2.exitCode(), 0);

        FakeFilePicker picker;
        Backend backend(&picker, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        QVERIFY(backend.setAudioPath(aud));
        QVERIFY(backend.canExport());
        QVERIFY(backend.losslessVideo());
        QCOMPARE(backend.videoWidth(), 320);
        QCOMPARE(backend.videoHeight(), 240);
        QVERIFY(backend.videoHasAudio());

        // Wait briefly for async waveform extraction to populate audioPeaks.
        QTRY_VERIFY_WITH_TIMEOUT(!backend.audioPeaks().isEmpty(), 5000);

        QVERIFY(backend.setAudioStartFromText("0:01"));
        QCOMPARE(backend.audioStart(), 1.0);

        // 1. Lossless swap
        QString err;
        QVERIFY2(backend.exportToSync(outLossless, &err), qPrintable(err));
        const MediaProbe pLossless = Backend::probeFile(ffprobe, outLossless);
        QVERIFY(pLossless.ok && pLossless.hasVideo && pLossless.hasAudio);
        QCOMPARE(pLossless.width, 320);
        QCOMPARE(pLossless.height, 240);

        // 2. Mixed audio + trim + edge mask + fade in/out + loudnorm + 1080p enhance
        backend.setVideoTrim(0.5, 2.0);
        backend.setOriginalVolume(0.35);
        backend.setNewAudioVolume(1.1);
        backend.setFadeIn(true);
        backend.setFadeOut(true);
        backend.setNormalizeLoudness(true);
        backend.addMask(0, 0, 80, 40, true, 0.7, 1.8);
        backend.setEnhanceVideo(true);
        QVERIFY(!backend.losslessVideo());

        QVERIFY2(backend.exportToSync(outEdited, &err), qPrintable(err));
        const MediaProbe pEdited = Backend::probeFile(ffprobe, outEdited);
        QVERIFY(pEdited.ok && pEdited.hasVideo && pEdited.hasAudio);
        QCOMPARE(pEdited.height, 1080); // 4:3 320x240 upscaled to 1440x1080
        QCOMPARE(pEdited.width, 1440);
        QVERIFY2(pEdited.duration >= 1.2 && pEdited.duration <= 1.9,
                 qPrintable(QString("Unexpected trimmed duration: %1").arg(pEdited.duration)));
    }

    void effectiveDurationMathAcrossAllTimeEdits() {
        ExportOptions opts;
        opts.videoDuration = 10.0;
        opts.videoTrimStart = 2.0;
        opts.videoTrimEnd = 8.0; // trimmed = 6.0s
        QCOMPARE(Backend::computeTrimmedDuration(opts), 6.0);
        QCOMPARE(Backend::computeEffectiveDuration(opts), 6.0);

        // 0.5x uniform speed -> 12.0s
        opts.playbackSpeed = 0.5;
        QCOMPARE(Backend::computeEffectiveDuration(opts), 12.0);

        // 1-segment speed ramp: [1..3] (2s) at 0.5x (=4s), remaining 4s at 1.0x (=4s) -> 8.0s
        opts.playbackSpeed = 1.0;
        opts.speedRampEnabled = true;
        opts.rampStart = 1.0;
        opts.rampEnd = 3.0;
        opts.rampSpeed = 0.5;
        QCOMPARE(Backend::computeEffectiveDuration(opts), 8.0);

        // Boomerang doubles post-speed duration -> 16.0s
        opts.playbackMode = "boomerang";
        QCOMPARE(Backend::computeEffectiveDuration(opts), 16.0);

        // Freeze start (1.5s) + freeze end (2.0s) -> 19.5s
        opts.freezeStartSec = 1.5;
        opts.freezeEndSec = 2.0;
        QCOMPARE(Backend::computeEffectiveDuration(opts), 19.5);
    }

    void filterChainOrderAndEscapingAndAtempo() {
        QCOMPARE(Backend::buildAtempoChain(1.0), QString());
        QCOMPARE(Backend::buildAtempoChain(0.5), QString("atempo=0.5000"));
        QCOMPARE(Backend::buildAtempoChain(0.25), QString("atempo=0.5,atempo=0.5000"));
        QCOMPARE(Backend::buildAtempoChain(1.5), QString("atempo=1.5000"));

        QVERIFY(Backend::escapeDrawtextText("100% It's: Ready").contains("\\%"));
        QVERIFY(Backend::escapeDrawtextText("100% It's: Ready").contains("\\:"));
        QVERIFY(Backend::escapeFilterValue("/tmp/a:b[1]/sub.srt").contains("\\:"));
        QVERIFY(Backend::escapeFilterValue("/tmp/a:b[1]/sub.srt").contains("\\["));

        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/a.mp3";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoWidth = 1920;
        opts.videoHeight = 1080;
        opts.videoDuration = 6.0;
        opts.stabilizeVideo = true;
        opts.vidstabTrfPath = "/tmp/transforms.trf";
        MaskBox m;
        m.x = 20; m.y = 20; m.w = 100; m.h = 40;
        opts.masks.append(m);
        opts.flipHorizontal = true;
        opts.rotateDegrees = 90;
        opts.aspectRatio = "9:16";
        opts.reframeMode = "crop";
        opts.reframeOffset = 0.5;
        opts.enhanceVideo = true;
        opts.playbackSpeed = 0.5;
        opts.smoothSlowMo = "optical";
        opts.playbackMode = "reverse";
        opts.freezeStartSec = 0.5;
        opts.freezeEndSec = 1.0;
        opts.colorPreset = "moody";
        opts.vignette = true;
        opts.videoFadeIn = true;
        opts.videoFadeOut = true;
        opts.overlayText = "Watch this";
        opts.overlayPosition = "top";
        opts.subtitlePath = "/tmp/caps.srt";

        const QString vf = Backend::buildVideoFilterChain(opts);
        const int iStab = vf.indexOf("vidstabtransform=");
        const int iDelogo = vf.indexOf("delogo=");
        const int iFlip = vf.indexOf("hflip");
        const int iRot = vf.indexOf("transpose=1");
        const int iCrop = vf.indexOf("crop=w=");
        const int iEnh = vf.indexOf("hqdn3d=");
        const int iSpd = vf.indexOf("setpts=PTS/0.5000");
        const int iInterp = vf.indexOf("minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:vsbmc=1");
        const int iRev = vf.indexOf("reverse");
        const int iTpad = vf.indexOf("tpad=start_duration=0.500:start_mode=clone:stop_duration=1.000:stop_mode=clone");
        const int iColor = vf.indexOf("colorbalance=");
        const int iVig = vf.indexOf("vignette=PI/4");
        const int iFadeIn = vf.indexOf("fade=t=in:");
        const int iFadeOut = vf.indexOf("fade=t=out:");
        const int iText = vf.indexOf("drawtext=");
        const int iSub = vf.indexOf("subtitles=");

        QVERIFY(iStab >= 0);
        QVERIFY(iStab < iDelogo);
        QVERIFY(iDelogo < iFlip);
        QVERIFY(iFlip < iRot);
        QVERIFY(iRot < iCrop);
        QVERIFY(iCrop < iEnh);
        QVERIFY(iEnh < iSpd);
        QVERIFY(iSpd < iInterp);
        QVERIFY(iInterp < iRev);
        QVERIFY(iRev < iTpad);
        QVERIFY(iTpad < iColor);
        QVERIFY(iColor < iVig);
        QVERIFY(iVig < iFadeIn);
        QVERIFY(iFadeIn < iFadeOut);
        QVERIFY(iFadeOut < iText);
        QVERIFY(iText < iSub);
    }

    void hardwareEncodeArgsAndLosslessPreservation() {
        Backend backend;
        QVERIFY(backend.losslessVideo());
        // Hardware encode toggle alone must NOT break lossless -c:v copy when no video edits are active.
        if (backend.hwEncoderAvailable()) {
            backend.setUseHardwareEncode(true);
            QVERIFY(backend.losslessVideo());
        }

        // Verify VAAPI / NVENC / QSV CLI arg generation when a video edit IS active.
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/a.mp3";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoDuration = 5.0;
        opts.flipHorizontal = true;
        opts.useHardwareEncode = true;
        opts.hwEncoder = "h264_vaapi";
        opts.vaapiDevice = "/dev/dri/renderD128";

        const QStringList vaapiArgs = Backend::buildFfmpegArgs(opts);
        QVERIFY(vaapiArgs.contains("-vaapi_device"));
        QVERIFY(vaapiArgs.contains("/dev/dri/renderD128"));
        QVERIFY(vaapiArgs.contains("h264_vaapi"));
        const int vfIdx = vaapiArgs.indexOf("-vf");
        QVERIFY(vfIdx >= 0 && vaapiArgs.at(vfIdx + 1).endsWith("format=nv12,hwupload"));

        opts.hwEncoder = "h264_nvenc";
        const QStringList nvencArgs = Backend::buildFfmpegArgs(opts);
        QVERIFY(nvencArgs.contains("h264_nvenc"));
        QVERIFY(!nvencArgs.contains("-vaapi_device"));

        // Verify lossless copy stays intact when no video edits are set even with hwEncoder configured.
        ExportOptions losslessOpts;
        losslessOpts.videoPath = "/tmp/v.mp4";
        losslessOpts.audioPath = "/tmp/a.mp3";
        losslessOpts.tempOutputPath = "/tmp/.out.mp4";
        losslessOpts.videoDuration = 5.0;
        losslessOpts.useHardwareEncode = true;
        losslessOpts.hwEncoder = "h264_vaapi";
        const QStringList copyArgs = Backend::buildFfmpegArgs(losslessOpts);
        QVERIFY(copyArgs.contains("copy"));
        QVERIFY(!copyArgs.contains("h264_vaapi"));
        QVERIFY(!copyArgs.contains("-vaapi_device"));
    }

    void probeCapabilitiesAndHardwareDetection() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        if (ffmpeg.isEmpty())
            QSKIP("ffmpeg not installed");

        QVERIFY(Backend::probeFilterAvailable(ffmpeg, "tpad"));
        QVERIFY(Backend::probeFilterAvailable(ffmpeg, "drawtext"));
        QVERIFY(!Backend::probeFilterAvailable(ffmpeg, "nonexistent_filter_xyz_123"));

        QString vaapiDev;
        const QString hw = Backend::detectHardwareEncoder(ffmpeg, &vaapiDev);
        if (!hw.isEmpty()) {
            QVERIFY(hw == "h264_vaapi" || hw == "h264_nvenc" || hw == "h264_qsv");
            if (hw == "h264_vaapi")
                QVERIFY(vaapiDev.startsWith("/dev/dri/renderD"));
        }
    }

    void endToEndAllTenVideoEditingFeatures() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("src.mp4");
        const QString aud = dir.filePath("track.m4a");
        const QString srt = dir.filePath("captions.srt");

        // 2s 320x240 video with tone + 6s replacement audio + sample .srt
        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=2",
                          "-f", "lavfi", "-i", "sine=frequency=220:duration=2",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p1.waitForFinished(15000));
        QCOMPARE(p1.exitCode(), 0);

        QProcess p2;
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "sine=frequency=660:duration=6",
                          "-c:a", "aac", aud});
        QVERIFY(p2.waitForFinished(15000));
        QCOMPARE(p2.exitCode(), 0);

        write(srt, "1\n00:00:00,000 --> 00:00:03,000\nHello Dub v0.3\n");

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        QVERIFY(backend.setAudioPath(aud));

        // Scenario A: 0.5x smooth blend + 9:16 crop + focal offset + flip + rotate 90 + moody + vignette + video fades + text + srt
        backend.setPlaybackSpeed(0.5);
        backend.setSmoothSlowMo("blend");
        backend.setAspectRatio("9:16");
        backend.setReframeMode("crop");
        backend.setReframeOffset(-0.4);
        backend.setFlipHorizontal(true);
        backend.setRotateDegrees(90);
        backend.setColorPreset("moody");
        backend.setVignette(true);
        backend.setVideoFadeIn(true);
        backend.setVideoFadeOut(true);
        backend.setOverlayText("Hook: Watch this!");
        backend.setOverlayPosition("top");
        backend.setSubtitlePath(srt);
        backend.setOriginalVolume(0.3);
        QVERIFY(!backend.losslessVideo());
        QVERIFY(backend.activeEditCount() >= 8);

        QString err;
        const QString outA = dir.filePath("out_a.mp4");
        QVERIFY2(backend.exportToSync(outA, &err), qPrintable(err));
        const MediaProbe prA = Backend::probeFile(ffprobe, outA);
        QVERIFY(prA.ok && prA.hasVideo && prA.hasAudio);
        QVERIFY2(prA.height > prA.width, qPrintable(QString("Expected 9:16 portrait, got %1x%2").arg(prA.width).arg(prA.height)));
        QVERIFY2(prA.duration >= 3.6 && prA.duration <= 4.5,
                 qPrintable(QString("Expected ~4.0s at 0.5x, got %1").arg(prA.duration)));

        // Scenario B: Speed ramp + 1:1 blur background + boomerang + freeze start/end + original audio mix
        backend.resetVideoEdits();
        QVERIFY(backend.losslessVideo());
        backend.setSpeedRampEnabled(true);
        backend.setRampRange(0.5, 1.5); // 0.5s@1x + 1.0s@0.5x (2s) + 0.5s@1x = 3.0s
        backend.setRampSpeed(0.5);
        backend.setAspectRatio("1:1");
        backend.setReframeMode("blur");
        backend.setPlaybackMode("boomerang"); // 3.0s * 2 = 6.0s
        backend.setFreezeStartSec(0.5);
        backend.setFreezeEndSec(0.5); // total = 7.0s
        backend.setOriginalVolume(0.25);
        QVERIFY2(std::abs(backend.effectiveDuration() - 7.0) < 0.05,
                 qPrintable(QString("Expected effectiveDuration 7.0, got %1").arg(backend.effectiveDuration())));

        const QString outB = dir.filePath("out_b.mp4");
        QVERIFY2(backend.exportToSync(outB, &err), qPrintable(err));
        const MediaProbe prB = Backend::probeFile(ffprobe, outB);
        QVERIFY(prB.ok && prB.hasVideo && prB.hasAudio);
        QCOMPARE(prB.width, prB.height);
        QVERIFY2(prB.duration >= 6.4 && prB.duration <= 7.6,
                 qPrintable(QString("Expected ~7.0s ramp+boomerang+freeze, got %1").arg(prB.duration)));

        // Scenario C: Reverse + 2-pass vidstab stabilization + Hardware encode (if available on host)
        backend.resetVideoEdits();
        backend.setPlaybackMode("reverse");
        backend.setColorPreset("bw");
        if (backend.vidstabAvailable())
            backend.setStabilizeVideo(true);
        if (backend.hwEncoderAvailable())
            backend.setUseHardwareEncode(true);

        const QString outC = dir.filePath("out_c.mp4");
        QVERIFY2(backend.exportToSync(outC, &err), qPrintable(err));
        const MediaProbe prC = Backend::probeFile(ffprobe, outC);
        QVERIFY(prC.ok && prC.hasVideo && prC.hasAudio);
        QVERIFY2(prC.duration >= 1.7 && prC.duration <= 2.4,
                 qPrintable(QString("Expected ~2.0s reverse+stab, got %1").arg(prC.duration)));
    }

    void canExportTransitionsAndDefaultOutputPath() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QCOMPARE(Backend::defaultOutputPath("/tmp/demo.mp4", true), QString("/tmp/demo_dubbed.mp4"));
        QCOMPARE(Backend::defaultOutputPath("/tmp/demo.mp4", false), QString("/tmp/demo_edited.mp4"));

        QTemporaryDir dir;
        const QString vid = dir.filePath("clip.mp4");
        const QString aud = dir.filePath("song.m4a");
        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=1.5",
                          "-f", "lavfi", "-i", "sine=frequency=330:duration=1.5",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);

        QProcess p2;
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "sine=frequency=550:duration=2",
                          "-c:a", "aac", aud});
        QVERIFY(p2.waitForFinished(15000) && p2.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(!backend.canExport());

        // Video loaded with no edits and no replacement audio -> cannot export yet.
        QVERIFY(backend.setVideoPath(vid));
        QVERIFY(!backend.canExport());
        QCOMPARE(backend.defaultOutputName(), QString("clip_edited.mp4"));

        // Applying a lightweight edit enables video-only export immediately.
        backend.setColorPreset("moody");
        QVERIFY(backend.hasActiveVideoEdits());
        QVERIFY(backend.canExport());
        QCOMPARE(backend.defaultOutputName(), QString("clip_edited.mp4"));

        // Resetting edits disables video-only export again.
        backend.resetVideoEdits();
        QVERIFY(!backend.hasActiveVideoEdits());
        QVERIFY(!backend.canExport());

        // Adding a replacement audio enables lossless swap export with _dubbed.mp4 name.
        QVERIFY(backend.setAudioPath(aud));
        QVERIFY(backend.losslessVideo());
        QVERIFY(backend.canExport());
        QCOMPARE(backend.defaultOutputName(), QString("clip_dubbed.mp4"));
    }

    void videoOnlyFfmpegArgsWithAndWithoutAudio() {
        // 1. Video-only with original audio + speed + reverse + fades + loudnorm + color
        ExportOptions opts;
        opts.videoPath = "/tmp/clip.mp4";
        opts.audioPath.clear();
        opts.tempOutputPath = "/tmp/.edited.mp4";
        opts.videoDuration = 8.0;
        opts.videoTrimStart = 1.0;
        opts.videoTrimEnd = 6.0;
        opts.videoHasAudio = true;
        opts.playbackSpeed = 0.5;
        opts.playbackMode = "reverse";
        opts.colorPreset = "warm";
        opts.fadeIn = true;
        opts.fadeOut = true;
        opts.normalizeLoudness = true;

        const QStringList args = Backend::buildFfmpegArgs(opts);
        QVERIFY(!args.contains("-stream_loop"));
        QCOMPARE(args.count("-i"), 1);
        QVERIFY(args.contains("-c:a"));
        QVERIFY(args.contains("aac"));
        const int afIdx = args.indexOf("-af");
        QVERIFY(afIdx >= 0 && afIdx + 1 < args.size());
        const QString af = args.at(afIdx + 1);
        QVERIFY(af.contains("atempo=0.5000"));
        QVERIFY(af.contains("areverse"));
        QVERIFY(af.contains("afade=t=in:"));
        QVERIFY(af.contains("afade=t=out:"));
        QVERIFY(af.contains("loudnorm=I=-14:TP=-1.5:LRA=11"));
        QVERIFY(args.contains("libx264"));

        // 2. Silent video-only (no audio stream)
        ExportOptions silent;
        silent.videoPath = "/tmp/silent.mp4";
        silent.tempOutputPath = "/tmp/.silent_out.mp4";
        silent.videoDuration = 5.0;
        silent.videoHasAudio = false;
        silent.flipHorizontal = true;
        const QStringList silentArgs = Backend::buildFfmpegArgs(silent);
        QVERIFY(!silentArgs.contains("-stream_loop"));
        QCOMPARE(silentArgs.count("-i"), 1);
        QVERIFY(silentArgs.contains("-an"));
        QVERIFY(!silentArgs.contains("-c:a"));
        QVERIFY(!silentArgs.contains("-shortest"));
        QVERIFY(silentArgs.contains("-vf"));

        // 3. Lossless video-only copy preserved when no video edits are set
        ExportOptions lossless;
        lossless.videoPath = "/tmp/raw.mp4";
        lossless.tempOutputPath = "/tmp/.copy.mp4";
        lossless.videoDuration = 5.0;
        lossless.videoHasAudio = true;
        const QStringList copyArgs = Backend::buildFfmpegArgs(lossless);
        QVERIFY(copyArgs.contains("-c:v"));
        QVERIFY(copyArgs.contains("copy"));
    }

    void endToEndVideoOnlyExport() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vidWithAudio = dir.filePath("talk.mp4");
        const QString vidSilent = dir.filePath("silent.mp4");

        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=2",
                          "-f", "lavfi", "-i", "sine=frequency=440:duration=2",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vidWithAudio});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);

        QProcess p2;
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=1.5",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-an", vidSilent});
        QVERIFY(p2.waitForFinished(15000) && p2.exitCode() == 0);

        // Video-only with audio: 0.5x + 9:16 crop + Moody + fade out + text overlay
        Backend b1(nullptr, dir.path());
        QVERIFY(b1.setVideoPath(vidWithAudio));
        b1.setPlaybackSpeed(0.5);
        b1.setAspectRatio("9:16");
        b1.setColorPreset("moody");
        b1.setFadeOut(true);
        b1.setOverlayText("Quick Edit");
        QVERIFY(b1.canExport());

        QString err;
        const QString outAudio = dir.filePath("talk_edited.mp4");
        QVERIFY2(b1.exportToSync(outAudio, &err), qPrintable(err));
        const MediaProbe pr1 = Backend::probeFile(ffprobe, outAudio);
        QVERIFY(pr1.ok && pr1.hasVideo && pr1.hasAudio);
        QVERIFY(pr1.height > pr1.width);
        QVERIFY2(pr1.duration >= 3.5 && pr1.duration <= 4.5,
                 qPrintable(QString("Expected ~4.0s video-only slow-mo, got %1").arg(pr1.duration)));

        // Silent video-only: flip + vignette
        Backend b2(nullptr, dir.path());
        QVERIFY(b2.setVideoPath(vidSilent));
        QVERIFY(!b2.videoHasAudio());
        b2.setFlipHorizontal(true);
        b2.setVignette(true);
        QVERIFY(b2.canExport());

        const QString outSilent = dir.filePath("silent_edited.mp4");
        QVERIFY2(b2.exportToSync(outSilent, &err), qPrintable(err));
        const MediaProbe pr2 = Backend::probeFile(ffprobe, outSilent);
        QVERIFY(pr2.ok && pr2.hasVideo && !pr2.hasAudio);
    }

    void editRecipesPersistenceStartersApplyAndDelete() {
        QTemporaryDir dir;
        const QString jsonPath = dir.filePath("recipes.json");

        {
            EditRecipes recipes(jsonPath);
            // 8 built-in starter recipes present by default (including Hook + Beat Drop 3:4)
            QCOMPARE(recipes.recipes().size(), 8);
            QCOMPARE(recipes.userRecipeCount(), 0);
            QVERIFY(recipes.recipes().at(0).toMap().value("builtIn").toBool());
            // Built-in recipes are read-only and cannot be deleted
            QVERIFY(!recipes.deleteRecipe("builtin-clean-reel"));

            // Apply built-in Moody Slow-Mo starter recipe to Backend
            Backend backend;
            QVERIFY(recipes.applyToBackend("builtin-moody-slowmo", &backend));
            QCOMPARE(backend.playbackSpeed(), 0.5);
            QCOMPARE(backend.smoothSlowMo(), QString("blend"));
            QCOMPARE(backend.colorPreset(), QString("moody"));
            QVERIFY(backend.vignette());
            QVERIFY(backend.videoFadeIn());
            QVERIFY(backend.videoFadeOut());
            QVERIFY(backend.fadeIn());
            QVERIFY(backend.fadeOut());

            // Configure custom recipe and persist atomically
            backend.setPlaybackSpeed(1.25);
            backend.setSmoothSlowMo("off");
            backend.setAspectRatio("4:5");
            backend.setReframeMode("blur");
            backend.setReframeOffset(0.35);
            backend.setFlipHorizontal(true);
            backend.setRotateDegrees(90);
            backend.setColorPreset("warm");
            backend.setVignette(false);
            backend.setEnhanceVideo(true);
            backend.setNormalizeLoudness(true);
            backend.setFreezeStartSec(0.5);
            backend.setFreezeEndSec(1.0);

            const QString savedId = recipes.saveFromBackend("Warm Portrait", &backend);
            QVERIFY(!savedId.isEmpty());
            QCOMPARE(recipes.userRecipeCount(), 1);
            QCOMPARE(recipes.recipes().size(), 9);
            QVERIFY(QFileInfo::exists(jsonPath));
        }

        // Reload from disk and verify custom recipe persisted and applies cleanly
        EditRecipes reloaded(jsonPath);
        QCOMPARE(reloaded.userRecipeCount(), 1);
        QCOMPARE(reloaded.recipes().size(), 9);

        QString customId;
        for (const QVariant &v : reloaded.recipes()) {
            const QVariantMap m = v.toMap();
            if (!m.value("builtIn").toBool()) {
                QCOMPARE(m.value("name").toString(), QString("Warm Portrait"));
                customId = m.value("id").toString();
            }
        }
        QVERIFY(!customId.isEmpty());

        Backend fresh;
        QVERIFY(reloaded.applyToBackend(customId, &fresh));
        QCOMPARE(fresh.playbackSpeed(), 1.25);
        QCOMPARE(fresh.aspectRatio(), QString("4:5"));
        QCOMPARE(fresh.reframeMode(), QString("blur"));
        QVERIFY(std::abs(fresh.reframeOffset() - 0.35) < 0.01);
        QVERIFY(fresh.flipHorizontal());
        QCOMPARE(fresh.rotateDegrees(), 90);
        QCOMPARE(fresh.colorPreset(), QString("warm"));
        QVERIFY(!fresh.vignette());
        QVERIFY(fresh.enhanceVideo());
        QVERIFY(fresh.normalizeLoudness());
        QCOMPARE(fresh.freezeStartSec(), 0.5);
        QCOMPARE(fresh.freezeEndSec(), 1.0);

        QVERIFY(reloaded.deleteRecipe(customId));
        QCOMPARE(reloaded.userRecipeCount(), 0);
        QCOMPARE(reloaded.recipes().size(), 8);
    }

    void previewCacheRenderAndInvalidation() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/should_be_ignored.mp3";
        opts.tempOutputPath = "/tmp/preview_1.mp4";
        opts.videoWidth = 1920;
        opts.videoHeight = 1080;
        opts.videoDuration = 3.0;
        opts.videoHasAudio = true;
        opts.colorPreset = "moody";
        const QStringList pArgs = Backend::buildPreviewRenderArgs(opts);
        QVERIFY(pArgs.contains("ultrafast"));
        QVERIFY(pArgs.contains("24"));
        QVERIFY(!pArgs.contains("/tmp/should_be_ignored.mp3"));
        QVERIFY(pArgs.join(' ').contains("min(1280,iw)"));

        QTemporaryDir dir;
        const QString vid = dir.filePath("heavy.mp4");
        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=640x360:d=1.5",
                          "-f", "lavfi", "-i", "sine=frequency=440:duration=1.5",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        QVERIFY(!backend.hasHeavyEffects());

        // Lightweight edits do not trigger heavy-effect flag
        backend.setColorPreset("moody");
        backend.setFlipHorizontal(true);
        QVERIFY(!backend.hasHeavyEffects());

        // Adding a delogo mask marks heavy effects active
        backend.addMask(20, 20, 100, 40);
        QVERIFY(backend.hasHeavyEffects());
        QVERIFY(!backend.previewCacheReady());

        // Render fast 720p preview asynchronously
        backend.renderPreview();
        QVERIFY(backend.renderingPreview());
        QTRY_VERIFY_WITH_TIMEOUT(backend.previewCacheReady(), 15000);
        QVERIFY(!backend.renderingPreview());
        const QString cachedFile = backend.previewCacheUrl().toLocalFile();
        QVERIFY(QFileInfo::exists(cachedFile));
        const MediaProbe pr = Backend::probeFile(ffprobe, cachedFile);
        QVERIFY(pr.ok && pr.hasVideo && pr.height <= 720);

        // Changing any edit immediately auto-invalidates and deletes the cached preview
        backend.setColorPreset("warm");
        QVERIFY(!backend.previewCacheReady());
        QVERIFY(backend.previewCacheUrl().isEmpty());
        QVERIFY(!QFileInfo::exists(cachedFile));
    }

    void latestVideoFindsNewestInDirectory() {
        QTemporaryDir dir;
        write(dir.filePath("notes.txt"), "hello");
        write(dir.filePath("older.mp4"), "x");
        QTest::qWait(20);
        write(dir.filePath("newer.mov"), "y");

        QCOMPARE(QFileInfo(Backend::findLatestVideo(dir.path())).fileName(), QString("newer.mov"));
    }

    void themeFallsBackAndReadsAccent() {
        QTemporaryDir dir;
        Theme fallback(dir.path());
        QCOMPARE(fallback.accent(), QString("#FFD60A"));
        QCOMPARE(fallback.accentForeground(), QString("black"));

        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");
        Theme loaded(dir.path());
        QCOMPARE(loaded.accent(), QString("#112233"));
        QCOMPARE(loaded.accentForeground(), QString("white"));
    }

    void translatorFollowsLanguageFile() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "da\n");
        write(dir.path() + "/da.json", R"({"Swap Audio": "Udskift lyd"})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("da"));
        QCOMPARE(translator.translate("Main", "Swap Audio"), QString("Udskift lyd"));
        QVERIFY(translator.translate("Main", "Missing").isNull());
    }

    // --- v0.5.0 Tests ---

    void progressParserEtaAndAsyncCancel() {
        qint64 us = -1;
        bool ended = false;
        QVERIFY(Backend::parseFfmpegProgressLine("out_time_us=2500000\n", &us, &ended));
        QCOMPARE(us, 2500000LL);
        QVERIFY(!ended);
        QVERIFY(std::abs(Backend::computeProgress(us, 10.0) - 0.25) < 0.001);

        QVERIFY(Backend::parseFfmpegProgressLine("out_time=00:00:05.000000", &us, &ended));
        QCOMPARE(us, 5000000LL);

        QVERIFY(Backend::parseFfmpegProgressLine("progress=end", &us, &ended));
        QVERIFY(ended);

        QCOMPARE(Backend::formatEta(0.5, 4.0), QString("~4s"));
        QCOMPARE(Backend::formatEta(0.1, 10.0), QString("~1m 30s"));
        QCOMPARE(Backend::formatEta(0.01, 0.2), QString());

        // Verify -progress pipe:1 -nostats are emitted in export and preview args.
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoDuration = 5.0;
        opts.flipHorizontal = true;
        const QStringList expArgs = Backend::buildFfmpegArgs(opts);
        QVERIFY(expArgs.contains("-progress"));
        QVERIFY(expArgs.contains("pipe:1"));
        QVERIFY(expArgs.contains("-nostats"));
        const QStringList prevArgs = Backend::buildPreviewRenderArgs(opts);
        QVERIFY(prevArgs.contains("-progress"));
        QVERIFY(prevArgs.contains("pipe:1"));

        // Verify async export + cancelExport cleans up state & temp files.
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("long.mp4");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=4",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-an", vid});
        QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        backend.setEnhanceVideo(true);
        backend.setPlaybackSpeed(0.5);
        backend.setSmoothSlowMo("optical"); // CPU-heavy so it stays running while we cancel
        QVERIFY(backend.canExport());

        backend.exportDefault();
        QVERIFY(backend.exporting());
        QTest::qWait(80);
        backend.cancelExport();
        QVERIFY(!backend.exporting());
        QCOMPARE(backend.exportProgress(), 0.0);
        QVERIFY(backend.statusText().contains("cancelled", Qt::CaseInsensitive));
        // Ensure no stray .dub-* temp files remain in dir.
        const QStringList stray = QDir(dir.path()).entryList({".dub-*"}, QDir::Files | QDir::Hidden);
        QCOMPARE(stray.size(), 0);
    }

    void autoDuckAndCleanSpeechFilterGraphsAndEndToEnd() {
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.audioPath = "/tmp/music.m4a";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoDuration = 6.0;
        opts.videoHasAudio = true;
        opts.originalVolume = 0.85;
        opts.newAudioVolume = 0.7;
        opts.cleanSpeech = true;
        opts.autoDuck = true;

        const QStringList args = Backend::buildFfmpegArgs(opts);
        const int fcIdx = args.indexOf("-filter_complex");
        QVERIFY(fcIdx >= 0 && fcIdx + 1 < args.size());
        const QString fc = args.at(fcIdx + 1);
        QVERIFY(fc.contains("highpass=f=80,afftdn,speechnorm"));
        QVERIFY(fc.contains("sidechaincompress="));
        QVERIFY(fc.contains("amix=inputs=2:duration=first:dropout_transition=0:normalize=0"));

        // Video-only cleanSpeech graph
        ExportOptions voOpts;
        voOpts.videoPath = "/tmp/v.mp4";
        voOpts.tempOutputPath = "/tmp/.out.mp4";
        voOpts.videoDuration = 5.0;
        voOpts.videoHasAudio = true;
        voOpts.cleanSpeech = true;
        const QStringList voArgs = Backend::buildFfmpegArgs(voOpts);
        const int afIdx = voArgs.indexOf("-af");
        QVERIFY(afIdx >= 0 && afIdx + 1 < voArgs.size());
        QVERIFY(voArgs.at(afIdx + 1).contains("highpass=f=80,afftdn,speechnorm"));

        // End-to-end FFmpeg execution with both cleanSpeech and autoDuck
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("speech.mp4");
        const QString bgm = dir.filePath("bgm.m4a");
        QProcess p1, p2;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=navy:s=320x240:d=2",
                          "-f", "lavfi", "-i", "sine=frequency=440:duration=2",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "sine=frequency=220:duration=3",
                          "-c:a", "aac", bgm});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);
        QVERIFY(p2.waitForFinished(15000) && p2.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        QVERIFY(backend.setAudioPath(bgm));
        backend.setCleanSpeech(true);
        backend.setAutoDuck(true);
        QVERIFY(backend.originalVolume() >= 0.8);

        QString err;
        const QString out = dir.filePath("ducked.mp4");
        QVERIFY2(backend.exportToSync(out, &err), qPrintable(err));
        const MediaProbe pr = Backend::probeFile(ffprobe, out);
        QVERIFY(pr.ok && pr.hasVideo && pr.hasAudio);
    }

    void silenceDetectionParsingJumpCutAndAutoInvalidation() {
        const QString sampleLog =
            "[silencedetect @ 0x1] silence_start: 1.000\n"
            "[silencedetect @ 0x1] silence_end: 2.500 | silence_duration: 1.500\n"
            "[silencedetect @ 0x1] silence_start: 4.000\n"
            "[silencedetect @ 0x1] silence_end: 5.200 | silence_duration: 1.200\n";
        int pauses = 0;
        const QList<TimeRange> kept = Backend::parseSilenceDetectOutput(sampleLog, 6.0, 0.08, 0.15, &pauses);
        QCOMPARE(pauses, 2);
        QCOMPARE(kept.size(), 3);
        QVERIFY(kept.at(0).end < 1.2);
        QVERIFY(kept.at(1).start > 2.3 && kept.at(1).end < 4.2);
        QVERIFY(kept.at(2).start > 5.0);

        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        // Synthesize 3.5s clip: 1s tone + 1.5s silence + 1s tone
        QTemporaryDir dir;
        const QString vid = dir.filePath("paused.mp4");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-y",
                         "-f", "lavfi", "-i", "testsrc2=s=320x240:d=3.5",
                         "-f", "lavfi", "-i", "sine=frequency=440:duration=1.0",
                         "-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo:d=1.5",
                         "-f", "lavfi", "-i", "sine=frequency=520:duration=1.0",
                         "-filter_complex", "[1:a][2:a][3:a]concat=n=3:v=0:a=1[aout]",
                         "-map", "0:v", "-map", "[aout]",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", vid});
        QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        QString err;
        QVERIFY2(backend.detectSilenceSync(&err), qPrintable(err));
        QVERIFY(backend.silenceAnalyzed());
        QVERIFY(backend.silencePauseCount() >= 1);
        QVERIFY(backend.silenceSavedSec() >= 0.8);

        backend.setRemoveSilence(true);
        QVERIFY(backend.effectiveDuration() < 2.7);

        const QString out = dir.filePath("jumpcut.mp4");
        QVERIFY2(backend.exportToSync(out, &err), qPrintable(err));
        const MediaProbe pr = Backend::probeFile(ffprobe, out);
        QVERIFY(pr.ok && pr.hasVideo && pr.hasAudio);
        QVERIFY2(pr.duration >= 1.6 && pr.duration <= 2.7,
                 qPrintable(QString("Expected jump-cut duration ~2.1s, got %1").arg(pr.duration)));

        // Auto-invalidation when trim changes
        backend.setVideoTrim(0.2, 3.0);
        QVERIFY(!backend.silenceAnalyzed());
        QCOMPARE(backend.silencePauseCount(), 0);
    }

    void multiFormatExportsTargetMbGifAudioOnlyAndFramePng() {
        int aKbps = 0;
        const int vKbps = Backend::computeTargetVideoBitrateKbps(10, 60.0, true, &aKbps);
        QVERIFY(vKbps > 1000 && vKbps < 1500);
        QCOMPARE(aKbps, 128);

        QCOMPARE(Backend::defaultOutputPath("/tmp/clip.mp4", false, "gif"), QString("/tmp/clip.gif"));
        QCOMPARE(Backend::defaultOutputPath("/tmp/clip.mp4", false, "audio"), QString("/tmp/clip_audio.m4a"));
        QCOMPARE(Backend::defaultOutputPath("/tmp/clip.mp4", false, "target10"), QString("/tmp/clip_10mb.mp4"));

        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("sample.mp4");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=640x360:d=1.5",
                         "-f", "lavfi", "-i", "sine=frequency=440:duration=1.5",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        backend.setColorPreset("vivid");
        QString err;

        // 1. Target Size 10 MB (2-pass libx264)
        backend.setExportFormat("target10");
        const QString outMb = dir.filePath("sample_10mb.mp4");
        QVERIFY2(backend.exportToSync(outMb, &err), qPrintable(err));
        const MediaProbe prMb = Backend::probeFile(ffprobe, outMb);
        QVERIFY(prMb.ok && prMb.hasVideo && prMb.hasAudio);
        QVERIFY(QFileInfo(outMb).size() < 10LL * 1024 * 1024);

        // 2. GIF export (capped at 480px width)
        backend.setExportFormat("gif");
        const QString outGif = dir.filePath("sample.gif");
        QVERIFY2(backend.exportToSync(outGif, &err), qPrintable(err));
        const MediaProbe prGif = Backend::probeFile(ffprobe, outGif);
        QVERIFY(prGif.ok && prGif.hasVideo && !prGif.hasAudio);
        QVERIFY(prGif.width <= 480);

        // 3. Audio-only export (.m4a)
        backend.setExportFormat("audio");
        backend.setCleanSpeech(true);
        const QString outAud = dir.filePath("sample_audio.m4a");
        QVERIFY2(backend.exportToSync(outAud, &err), qPrintable(err));
        const MediaProbe prAud = Backend::probeFile(ffprobe, outAud);
        QVERIFY(prAud.ok && !prAud.hasVideo && prAud.hasAudio);

        // 4. Save Current Frame as PNG with active visual edits
        backend.setExportFormat("mp4");
        backend.setFlipHorizontal(true);
        backend.setOverlayText("Snapshot");
        const QString outPng = dir.filePath("sample_frame.png");
        QVERIFY(backend.saveCurrentFrame(0.5, outPng));
        QVERIFY(QFileInfo::exists(outPng));
        QImage img(outPng);
        QVERIFY(!img.isNull());
        QCOMPARE(img.width(), 640);
        QCOMPARE(img.height(), 360);
    }

    void customColorSlidersLutAndBackwardsCompatibleRecipes() {
        QTemporaryDir dir;
        // Write a minimal valid 2x2x2 identity .cube 3D LUT
        const QString lutFile = dir.filePath("identity.cube");
        write(lutFile,
              "TITLE \"Identity\"\n"
              "LUT_3D_SIZE 2\n"
              "0.0 0.0 0.0\n1.0 0.0 0.0\n0.0 1.0 0.0\n1.0 1.0 0.0\n"
              "0.0 0.0 1.0\n1.0 0.0 1.0\n0.0 1.0 1.0\n1.0 1.0 1.0\n");

        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.tempOutputPath = "/tmp/.out.mp4";
        opts.videoDuration = 2.0;
        opts.colorPreset = "warm";
        opts.colorBrightness = 0.12;
        opts.colorContrast = 0.20;
        opts.colorSaturation = -0.30;
        opts.colorWarmth = 0.50;
        opts.lutPath = lutFile;

        const QString vf = Backend::buildVideoFilterChain(opts);
        QVERIFY(vf.contains("eq=brightness=0.120:contrast=1.200:saturation=0.700"));
        QVERIFY(vf.contains("colorbalance=rs=0.090:gs=0.020:bs=-0.090:rm=0.070:bm=-0.070"));
        QVERIFY(vf.contains("lut3d=file="));

        // Backwards compatibility: load a legacy v0.4 recipes.json lacking v0.5 keys
        const QString legacyPath = dir.filePath("legacy_recipes.json");
        write(legacyPath, R"({
            "version": 1,
            "recipes": [{
                "id": "user-legacy1",
                "name": "Old v0.4 Look",
                "settings": {
                    "playbackSpeed": 0.75,
                    "colorPreset": "moody",
                    "vignette": true
                }
            }]
        })");
        EditRecipes legacy(legacyPath);
        Backend bLegacy;
        QVERIFY(legacy.applyByName("Old v0.4 Look", &bLegacy));
        QCOMPARE(bLegacy.playbackSpeed(), 0.75);
        QCOMPARE(bLegacy.colorPreset(), QString("moody"));
        QVERIFY(bLegacy.vignette());
        QCOMPARE(bLegacy.colorBrightness(), 0.0);
        QCOMPARE(bLegacy.colorWarmth(), 0.0);
        QVERIFY(!bLegacy.cleanSpeech());
        QVERIFY(!bLegacy.autoDuck());
        QVERIFY(!bLegacy.removeSilence());

        // Save and reload v0.5 recipe with all new fields
        bLegacy.setColorBrightness(0.15);
        bLegacy.setColorContrast(-0.10);
        bLegacy.setColorSaturation(0.40);
        bLegacy.setColorWarmth(-0.25);
        bLegacy.setCleanSpeech(true);
        bLegacy.setAutoDuck(true);
        bLegacy.setRemoveSilence(true);
        bLegacy.setLutPath(lutFile);
        QVERIFY(bLegacy.hasHeavyEffects());

        const QString savedId = legacy.saveFromBackend("Creator Talk v0.5", &bLegacy);
        QVERIFY(!savedId.isEmpty());

        EditRecipes reloaded(legacyPath);
        Backend bFresh;
        QVERIFY(reloaded.applyByName("Creator Talk v0.5", &bFresh));
        QVERIFY(std::abs(bFresh.colorBrightness() - 0.15) < 0.01);
        QVERIFY(std::abs(bFresh.colorContrast() + 0.10) < 0.01);
        QVERIFY(std::abs(bFresh.colorSaturation() - 0.40) < 0.01);
        QVERIFY(std::abs(bFresh.colorWarmth() + 0.25) < 0.01);
        QVERIFY(bFresh.cleanSpeech());
        QVERIFY(bFresh.autoDuck());
        QVERIFY(bFresh.removeSilence());

        // End-to-end FFmpeg render with custom color sliders + .cube LUT
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (!ffmpeg.isEmpty() && !ffprobe.isEmpty()) {
            const QString vid = dir.filePath("color.mp4");
            QProcess p;
            p.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=1",
                             "-c:v", "libx264", "-pix_fmt", "yuv420p", "-an", vid});
            QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

            Backend bLut(nullptr, dir.path());
            QVERIFY(bLut.setVideoPath(vid));
            bLut.setColorBrightness(0.1);
            bLut.setColorWarmth(0.3);
            bLut.setLutPath(lutFile);
            QString err;
            const QString out = dir.filePath("lut_out.mp4");
            QVERIFY2(bLut.exportToSync(out, &err), qPrintable(err));
            QVERIFY(Backend::probeFile(ffprobe, out).ok);
        }
    }

    void globalUndoRedoHistoryAcrossAllEdits() {
        Backend backend;
        QVERIFY(!backend.canUndo());
        QVERIFY(!backend.canRedo());

        backend.setColorPreset("moody");
        backend.setFlipHorizontal(true);
        backend.setCleanSpeech(true);
        backend.setOverlayText("Hello");
        QVERIFY(backend.canUndo());

        backend.undo();
        QCOMPARE(backend.overlayText(), QString());
        QVERIFY(backend.cleanSpeech());
        QVERIFY(backend.canRedo());

        backend.undo();
        QVERIFY(!backend.cleanSpeech());
        QVERIFY(backend.flipHorizontal());

        backend.redo();
        QVERIFY(backend.cleanSpeech());

        // Recipe apply is grouped as a single undoable step
        EditRecipes recipes;
        QVERIFY(recipes.applyByName("Moody Slow-Mo", &backend));
        QCOMPARE(backend.playbackSpeed(), 0.5);
        QVERIFY(backend.vignette());

        backend.undo();
        QCOMPARE(backend.playbackSpeed(), 1.0);
        QVERIFY(!backend.vignette());
    }

    void multiClipConcatAndCrossfadeEndToEnd() {
        ExportOptions cutOpts;
        cutOpts.videoPath = "/tmp/c1.mp4";
        cutOpts.clipPaths = {"/tmp/c1.mp4", "/tmp/c2.mp4"};
        cutOpts.clipDurations = {2.0, 2.0};
        cutOpts.clipHasAudio = {true, true};
        cutOpts.videoWidth = 320;
        cutOpts.videoHeight = 240;
        cutOpts.videoDuration = 4.0;
        cutOpts.videoHasAudio = true;
        cutOpts.clipTransition = "cut";
        cutOpts.tempOutputPath = "/tmp/.joined.mp4";

        const QStringList cutArgs = Backend::buildFfmpegArgs(cutOpts);
        QCOMPARE(cutArgs.count("-i"), 2);
        QVERIFY(cutArgs.join(' ').contains("concat=n=2:v=1:a=0[vjoined]"));

        cutOpts.clipTransition = "crossfade";
        const QStringList xfadeArgs = Backend::buildFfmpegArgs(cutOpts);
        QVERIFY(xfadeArgs.join(' ').contains("xfade=transition=fade:"));
        QVERIFY(xfadeArgs.join(' ').contains("acrossfade="));

        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString c1 = dir.filePath("clip1.mp4");
        const QString c2 = dir.filePath("clip2.mp4");
        QProcess p1, p2;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=1.5",
                          "-f", "lavfi", "-i", "sine=frequency=330:duration=1.5",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", c1});
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=green:s=320x240:d=1.5",
                          "-f", "lavfi", "-i", "sine=frequency=660:duration=1.5",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", c2});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);
        QVERIFY(p2.waitForFinished(15000) && p2.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(c1));
        QCOMPARE(backend.clipCount(), 1);
        QVERIFY(backend.addClip(c2));
        QCOMPARE(backend.clipCount(), 2);
        QVERIFY(backend.canExport());
        QVERIFY(!backend.losslessVideo());

        // Move & verify reorder
        backend.moveClip(1, 0);
        QCOMPARE(backend.videoPath(), QFileInfo(c2).absoluteFilePath());
        backend.moveClip(0, 1);
        QCOMPARE(backend.videoPath(), QFileInfo(c1).absoluteFilePath());

        // Cut join export (~3.0s)
        QString err;
        const QString outCut = dir.filePath("joined_cut.mp4");
        QVERIFY2(backend.exportToSync(outCut, &err), qPrintable(err));
        const MediaProbe prCut = Backend::probeFile(ffprobe, outCut);
        QVERIFY(prCut.ok && prCut.hasVideo && prCut.hasAudio);
        QVERIFY2(prCut.duration >= 2.6 && prCut.duration <= 3.4,
                 qPrintable(QString("Expected ~3.0s cut join, got %1").arg(prCut.duration)));

        // Crossfade join export (~2.5s)
        backend.setClipTransition("crossfade");
        const QString outXf = dir.filePath("joined_xfade.mp4");
        QVERIFY2(backend.exportToSync(outXf, &err), qPrintable(err));
        const MediaProbe prXf = Backend::probeFile(ffprobe, outXf);
        QVERIFY(prXf.ok && prXf.hasVideo && prXf.hasAudio);
        QVERIFY2(prXf.duration >= 2.1 && prXf.duration <= 2.9,
                 qPrintable(QString("Expected ~2.5s xfade join, got %1").arg(prXf.duration)));

        // Remove second clip restores single-clip lossless workflow
        backend.removeClip(1);
        QCOMPARE(backend.clipCount(), 1);
        QVERIFY(backend.losslessVideo());
    }

    void cliRecipeBatchAndSkillInstallAndWhisperArgs() {
        // 1. Test bundled skill install
        QTemporaryDir dir;
        QString installedPath;
        QString err;
        QVERIFY2(DubCli::installBundledSkill(dir.path(), &installedPath, &err), qPrintable(err));
        QVERIFY(QFileInfo::exists(installedPath));
        QFile skillFile(installedPath);
        QVERIFY(skillFile.open(QIODevice::ReadOnly));
        const QString skillText = QString::fromUtf8(skillFile.readAll());
        QVERIFY(skillText.contains("name: dub"));
        QVERIFY(skillText.contains("dub batch"));

        // Also test via DubCli::run("skill", "install")
        const QString cliSkillDir = dir.filePath("cli_skills");
        QCOMPARE(DubCli::run({"dub", "skill", "install", "--dir", cliSkillDir, "--json"}), 0);
        QVERIFY(QFileInfo::exists(cliSkillDir + "/dub/SKILL.md"));

        // 2. Test whisper args builder
        const QStringList wCli = Backend::buildWhisperArgs("whisper-cli", "/tmp/s.wav", "/tmp/out", "/tmp/m.bin");
        QVERIFY(wCli.contains("-osrt") && wCli.contains("-m") && wCli.contains("/tmp/m.bin"));
        const QStringList wPy = Backend::buildWhisperArgs("whisper", "/tmp/s.wav", "/tmp/out");
        QVERIFY(wPy.contains("--output_format") && wPy.contains("srt"));

        // 3. Test --recipe CLI and dub batch end-to-end
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        const QString v1 = dir.filePath("a.mp4");
        const QString v2 = dir.filePath("b.mp4");
        QProcess p1, p2;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=red:s=320x240:d=1",
                          "-f", "lavfi", "-i", "sine=frequency=440:duration=1",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", v1});
        p2.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=1",
                          "-f", "lavfi", "-i", "sine=frequency=520:duration=1",
                          "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", v2});
        QVERIFY(p1.waitForFinished(15000) && p1.exitCode() == 0);
        QVERIFY(p2.waitForFinished(15000) && p2.exitCode() == 0);

        const QString outOne = dir.filePath("recipe_out.mp4");
        QCOMPARE(DubCli::run({"dub", "edit", v1, "--recipe", "Clean Reel (9:16)", "-o", outOne, "--json"}), 0);
        const MediaProbe prOne = Backend::probeFile(ffprobe, outOne);
        QVERIFY(prOne.ok && prOne.hasVideo && prOne.height > prOne.width);

        const QString batchDir = dir.filePath("batch_out");
        QCOMPARE(DubCli::run({"dub", "batch", v1, v2, "--recipe", "Crisp 1080p Polish", "--out-dir", batchDir, "--json"}), 0);
        QVERIFY(QFileInfo::exists(batchDir + "/a_edited.mp4"));
        QVERIFY(QFileInfo::exists(batchDir + "/b_edited.mp4"));
    }

    void creativeVisualMotionAudioAndTextEffectsEndToEnd() {
        // Verify filter graph generation across new looks, visual FX, overlays, motion, audio FX & text styles
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.tempOutputPath = "/tmp/.fx.mp4";
        opts.videoWidth = 640;
        opts.videoHeight = 360;
        opts.videoDuration = 2.0;
        opts.videoHasAudio = true;
        opts.colorPreset = "teal_orange";
        opts.colorGamma = 0.15;
        opts.sharpenAmount = 0.5;
        opts.videoEffect = "vhs";
        opts.filmGrain = 0.4;
        opts.chromaShift = 0.3;
        opts.bloomAmount = 0.35;
        opts.cinemaBars = true;
        opts.frameStyle = "thin";
        opts.zoomLevel = 1.25;
        opts.cameraMotion = "zoom_in";
        opts.audioEffect = "slowed_reverb";
        opts.audioPitch = -2;
        opts.audioBass = 4.0;
        opts.audioTreble = 2.0;
        opts.overlayText = "Midnight Drive";
        opts.overlayStyle = "neon";
        opts.overlaySize = "large";

        const QStringList args = Backend::buildFfmpegArgs(opts);
        const QString joined = args.join(' ');
        QVERIFY(joined.contains("chromashift="));
        QVERIFY(joined.contains("rgbashift="));
        QVERIFY(joined.contains("blend=all_mode=screen"));
        QVERIFY(joined.contains("noise=alls="));
        QVERIFY(joined.contains("drawbox="));
        QVERIFY(joined.contains("eval=frame"));
        QVERIFY(joined.contains("rubberband=pitch="));
        QVERIFY(joined.contains("bass=g=4.0"));
        QVERIFY(joined.contains("treble=g=2.0"));
        QVERIFY(joined.contains("aecho="));
        QVERIFY(joined.contains("fontcolor=#FFD60A"));

        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("fx_src.mp4");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=1.5",
                         "-f", "lavfi", "-i", "sine=frequency=440:duration=1.5",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

        // Scenario 1: VHS Retro Aesthetic built-in recipe + handheld shake + neon text + pitch shift
        Backend b1(nullptr, dir.path());
        EditRecipes recipes(dir.filePath("fx_recipes.json"));
        QVERIFY(b1.setVideoPath(vid));
        QVERIFY(recipes.applyByName("VHS Retro Aesthetic", &b1));
        QCOMPARE(b1.videoEffect(), QString("vhs"));
        QCOMPARE(b1.audioEffect(), QString("lofi"));
        b1.setCameraMotion("shake");
        b1.setCinemaBars(true);
        b1.setAudioPitch(-2);
        b1.setOverlayText("RETRO 1998");
        b1.setOverlayStyle("neon");
        b1.setOverlaySize("large");
        QString err;
        const QString out1 = dir.filePath("fx_vhs.mp4");
        QVERIFY2(b1.exportToSync(out1, &err), qPrintable(err));
        const MediaProbe pr1 = Backend::probeFile(ffprobe, out1);
        QVERIFY(pr1.ok && pr1.hasVideo && pr1.hasAudio);

        // Scenario 2: Slowed + Reverb Vibe + Mirror Split + Polaroid Frame + Zoom In
        Backend b2(nullptr, dir.path());
        QVERIFY(b2.setVideoPath(vid));
        QVERIFY(recipes.applyByName("Slowed + Reverb Vibe", &b2));
        QCOMPARE(b2.audioEffect(), QString("slowed_reverb"));
        b2.setVideoEffect("mirror");
        b2.setFrameStyle("polaroid");
        b2.setCameraMotion("zoom_in");
        b2.setAudioBass(5.0);
        const QString out2 = dir.filePath("fx_mirror.mp4");
        QVERIFY2(b2.exportToSync(out2, &err), qPrintable(err));
        const MediaProbe pr2 = Backend::probeFile(ffprobe, out2);
        QVERIFY(pr2.ok && pr2.hasVideo && pr2.hasAudio);

        // Scenario 3: Pixel Art + Cyberpunk + Beat Pulse + Synth Flanger via CLI
        const QString out3 = dir.filePath("fx_cli.mp4");
        QCOMPARE(DubCli::run({
            "dub", "edit", vid,
            "--color", "cyberpunk",
            "--fx", "pixel",
            "--motion", "pulse",
            "--audio-fx", "robot",
            "--text", "CYBER", "--text-style", "bold", "--text-size", "small",
            "-o", out3, "--json"
        }), 0);
        const MediaProbe pr3 = Backend::probeFile(ffprobe, out3);
        QVERIFY(pr3.ok && pr3.hasVideo && pr3.hasAudio);
    }

    void perPixelAndPerSecondEffectLayersEndToEnd() {
        // 1. Clamping (including exact 1x1 pixel and out-of-bounds)
        EffectLayer tiny;
        tiny.effect = "negative";
        tiny.hasRegion = true;
        tiny.x = 5;
        tiny.y = 7;
        tiny.w = 1;
        tiny.h = 1;
        const EffectLayer cTiny = Backend::clampEffectLayerToVideo(tiny, 320, 240);
        QCOMPARE(cTiny.x, 5);
        QCOMPARE(cTiny.y, 7);
        QCOMPARE(cTiny.w, 1);
        QCOMPARE(cTiny.h, 1);

        EffectLayer oob;
        oob.effect = "pixel";
        oob.hasRegion = true;
        oob.x = 300;
        oob.y = 220;
        oob.w = 100;
        oob.h = 100;
        const EffectLayer cOob = Backend::clampEffectLayerToVideo(oob, 320, 240);
        QCOMPARE(cOob.x, 300);
        QCOMPARE(cOob.y, 220);
        QCOMPARE(cOob.w, 20);
        QCOMPARE(cOob.h, 20);

        // 2. FFmpeg filter graph assertions (trim-relative timestamps + exact pixel crop/overlay)
        ExportOptions opts;
        opts.videoPath = "/tmp/v.mp4";
        opts.tempOutputPath = "/tmp/out.mp4";
        opts.videoWidth = 320;
        opts.videoHeight = 240;
        opts.videoDuration = 5.0;
        opts.videoTrimStart = 1.0;
        opts.videoTrimEnd = 4.0;
        opts.videoHasAudio = true;

        EffectLayer l1;
        l1.id = "a";
        l1.effect = "pixel";
        l1.intensity = 0.8;
        l1.hasRegion = true;
        l1.x = 40; l1.y = 30; l1.w = 120; l1.h = 80;
        l1.hasTimeRange = true;
        l1.start = 1.5; l1.end = 3.0; // relative to trimStart=1.0 -> 0.5..2.0
        opts.effectLayers.append(l1);

        EffectLayer l2;
        l2.id = "b";
        l2.effect = "glitch";
        l2.intensity = 0.6;
        l2.hasRegion = false;
        l2.hasTimeRange = true;
        l2.start = 2.0; l2.end = 3.5; // relative -> 1.0..2.5
        opts.effectLayers.append(l2);

        bool complex = false;
        const QString graph = Backend::buildVideoFilterGraph(opts, "[0:v:0]", "[vout]", &complex);
        QVERIFY(complex);
        QVERIFY(graph.contains("format=rgba,crop=w=120:h=80:x=40:y=30,pixelize="));
        QVERIFY(graph.contains("overlay=x=40:y=30:enable='between(t,0.500,2.000)'"));
        QVERIFY(graph.contains("overlay=x=0:y=0:enable='between(t,1.000,2.500)'"));

        // Frame export only includes layers active at that exact timestamp
        const QStringList frameEarly = Backend::buildFrameExportArgs(opts, 0.2, "/tmp/early.png");
        QVERIFY(!frameEarly.join(' ').contains("pixelize="));
        const QStringList frameMid = Backend::buildFrameExportArgs(opts, 1.8, "/tmp/mid.png");
        QVERIFY(frameMid.join(' ').contains("pixelize="));
        QVERIFY(!frameMid.join(' ').contains("rgbashift="));

        // 3. Real FFmpeg end-to-end render + Undo/Redo + CLI --fx-layer
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("layers_src.mp4");
        QProcess p;
        p.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=2.0",
                         "-f", "lavfi", "-i", "sine=frequency=440:duration=2.0",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid});
        QVERIFY(p.waitForFinished(15000) && p.exitCode() == 0);

        Backend backend(nullptr, dir.path());
        QVERIFY(backend.setVideoPath(vid));
        const QString id1 = backend.addEffectLayer("blur", 0.8, true, 12, 16, 90, 60, true, 0.2, 1.4);
        const QString id2 = backend.addEffectLayer("negative", 1.0, true, 5, 5, 1, 1, false, 0.0, 0.0);
        const QString id3 = backend.addEffectLayer("cyberpunk", 0.7, false, 0, 0, 0, 0, true, 0.8, 1.8);
        QVERIFY(!id1.isEmpty() && !id2.isEmpty() && !id3.isEmpty());
        QCOMPARE(backend.effectLayers().size(), 3);
        QVERIFY(backend.hasHeavyEffects());
        QVERIFY(backend.activeEditCount() >= 3);

        // Undo & Redo preserve effect layers
        backend.undo();
        QCOMPARE(backend.effectLayers().size(), 2);
        backend.redo();
        QCOMPARE(backend.effectLayers().size(), 3);

        // Update existing layer
        backend.updateEffectLayer(id1, "pixel", 0.9, true, 20, 20, 100, 70, true, 0.3, 1.5);
        QCOMPARE(backend.effectLayers().at(0).toMap().value("effect").toString(), QString("pixel"));

        QString err;
        const QString out1 = dir.filePath("layers_out.mp4");
        QVERIFY2(backend.exportToSync(out1, &err), qPrintable(err));
        const MediaProbe pr1 = Backend::probeFile(ffprobe, out1);
        QVERIFY(pr1.ok && pr1.hasVideo && pr1.hasAudio);

        // CLI repeatable --fx-layer
        const QString outCli = dir.filePath("layers_cli.mp4");
        QCOMPARE(DubCli::run({
            "dub", "edit", vid,
            "--fx-layer", "type=pixel:x=30:y=20:w=80:h=60:start=0.2:end=1.4:intensity=0.8",
            "--fx-layer", "type=glitch:start=0.6:end=1.6:intensity=0.7",
            "-o", outCli, "--json"
        }), 0);
        const MediaProbe prCli = Backend::probeFile(ffprobe, outCli);
        QVERIFY(prCli.ok && prCli.hasVideo && prCli.hasAudio);
    }

    void photoMontageBeatSyncTransitionsMotionAndSfxEndToEnd() {
        // 1. Canvas size auto-clamping & even dimensions
        int w = 0, h = 0;
        Backend::computePhotoCanvasSize(2160, 3840, &w, &h);
        QCOMPARE(w, 1080);
        QCOMPARE(h, 1920);
        Backend::computePhotoCanvasSize(3840, 2160, &w, &h);
        QCOMPARE(w, 1920);
        QCOMPARE(h, 1080);
        Backend::computePhotoCanvasSize(3000, 3000, &w, &h);
        QCOMPARE(w, 1080);
        QCOMPARE(h, 1080);
        Backend::computePhotoCanvasSize(321, 241, &w, &h);
        QCOMPARE(w, 320);
        QCOMPARE(h, 240);

        // 2. All viral transitions map cleanly to FFmpeg xfade names
        QCOMPARE(Backend::xfadeNameForTransition("cut"), QString());
        QCOMPARE(Backend::xfadeNameForTransition("crossfade"), QString("fade"));
        QCOMPARE(Backend::xfadeNameForTransition("flash"), QString("fadewhite"));
        QCOMPARE(Backend::xfadeNameForTransition("fadeblack"), QString("fadeblack"));
        QCOMPARE(Backend::xfadeNameForTransition("zoom"), QString("zoomin"));
        QCOMPARE(Backend::xfadeNameForTransition("whip_left"), QString("slideleft"));
        QCOMPARE(Backend::xfadeNameForTransition("whip_right"), QString("slideright"));
        QCOMPARE(Backend::xfadeNameForTransition("glitch"), QString("pixelize"));

        // 3. Synthetic PCM beat detection (4000 Hz mono with drum hits every 0.50s)
        const int sr = 4000;
        const int totalSamples = sr * 3;
        QByteArray pcm(totalSamples * 2, 0);
        auto addKick = [&](double sec) {
            const int startSample = static_cast<int>(sec * sr);
            for (int k = 0; k < 240 && startSample + k < totalSamples; ++k) {
                const double env = std::exp(-static_cast<double>(k) / 60.0);
                const qint16 val = static_cast<qint16>(26000.0 * env * std::sin(2.0 * M_PI * 100.0 * k / sr));
                std::memcpy(pcm.data() + (startSample + k) * 2, &val, sizeof(qint16));
            }
        };
        addKick(0.50);
        addKick(1.00);
        addKick(1.50);
        addKick(2.00);
        addKick(2.50);

        const QList<double> beats = Backend::detectBeatsFromPcm(pcm, sr, 0.28, 10.0);
        QVERIFY2(beats.size() >= 4, qPrintable(QString("Expected >= 4 beats, got %1").arg(beats.size())));
        QVERIFY(std::abs(beats.first() - 0.50) < 0.08);
        QVERIFY(std::abs(beats.at(1) - 1.00) < 0.08);

        // 4. Safe xfade clamping on ultra-fast 0.3s beat cuts with large requested transitionDuration
        ExportOptions fastOpts;
        fastOpts.videoPath = "/tmp/p1.jpg";
        fastOpts.clipPaths = {"/tmp/p1.jpg", "/tmp/p2.jpg", "/tmp/p3.jpg"};
        fastOpts.clipDurations = {0.30, 0.30, 0.30};
        fastOpts.clipIsImage = {true, true, true};
        fastOpts.clipHasAudio = {false, false, false};
        fastOpts.videoWidth = 320;
        fastOpts.videoHeight = 240;
        fastOpts.videoDuration = 0.70;
        fastOpts.clipTransition = "flash";
        fastOpts.transitionDuration = 0.60; // larger than 0.30s clips -> must clamp to 0.135s!
        fastOpts.photoMotion = "zoom_punch";
        fastOpts.transitionSfx = "whoosh";
        fastOpts.sfxVolume = 0.8;
        fastOpts.tempOutputPath = "/tmp/.fast.mp4";
        const QString fastCmd = Backend::buildFfmpegArgs(fastOpts).join(' ');
        QVERIFY(fastCmd.contains("xfade=transition=fadewhite:duration=0.135:"));
        QVERIFY(fastCmd.contains("zoompan="));
        QVERIFY(fastCmd.contains("anoisesrc=c=pink"));

        // 5. Real FFmpeg end-to-end tests: mixed-size photos + video, beat sync, all transitions,
        //    photo motions, synthesized & custom SFX, timed SFX hits, undo/redo, recipe, and CLI!
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString p1 = dir.filePath("photo1.jpg");
        const QString p2 = dir.filePath("photo2.png");
        const QString p3 = dir.filePath("photo3.webp");
        const QString vClip = dir.filePath("clip4.mp4");
        const QString beatAudio = dir.filePath("beats.wav");
        const QString customSfx = dir.filePath("pop.wav");

        auto runFf = [&](const QStringList &a) {
            QProcess p;
            p.start(ffmpeg, a);
            return p.waitForFinished(15000) && p.exitCode() == 0;
        };
        // Mixed resolutions & formats (portrait, landscape, square)
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#e63946:s=360x640:d=0.1", "-vframes", "1", p1}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#457b9d:s=640x360:d=0.1", "-vframes", "1", p2}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#2a9d8f:s=400x400:d=0.1", "-vframes", "1", p3}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=320x240:d=0.8",
                       "-f", "lavfi", "-i", "sine=frequency=440:duration=0.8",
                       "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vClip}));
        // Rhythmic 2 Hz beat track (pulses every 0.5s)
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi",
                       "-i", "aevalsrc='0.85*sin(2*PI*90*t)*exp(-mod(t,0.5)*18)':s=44100:d=4.0",
                       beatAudio}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi",
                       "-i", "aevalsrc='0.7*sin(2*PI*880*t)*exp(-t*20)':s=44100:d=0.25",
                       customSfx}));

        // Multi-file picker + photo montage state + undo/redo
        FakeFilePicker picker;
        picker.nextOpenPaths = {p1, p2, p3};
        Backend backend(&picker, dir.path());
        backend.pickVideo();
        QCOMPARE(backend.clipCount(), 3);
        QVERIFY(backend.hasPhotos());
        QCOMPARE(backend.photoCount(), 3);
        QVERIFY(backend.canExport());
        QVERIFY(backend.hasHeavyEffects());
        QVERIFY(!backend.losslessVideo());

        // Tempo preset + per-clip duration + undo/redo
        backend.applyUniformPhotoDuration(0.5);
        QCOMPARE(backend.defaultPhotoDuration(), 0.5);
        QCOMPARE(backend.clips().at(0).toMap().value("duration").toDouble(), 0.5);

        backend.setClipDuration(1, 0.75);
        QCOMPARE(backend.clips().at(1).toMap().value("duration").toDouble(), 0.75);
        backend.undo();
        QCOMPARE(backend.clips().at(1).toMap().value("duration").toDouble(), 0.5);
        backend.redo();
        QCOMPARE(backend.clips().at(1).toMap().value("duration").toDouble(), 0.75);

        // Silent photo montage with Flash transition + Ken Burns + Shutter cut SFX -> outputs valid video + audio!
        backend.setClipTransition("flash");
        backend.setTransitionDuration(0.20);
        backend.setPhotoMotion("ken_burns");
        backend.setTransitionSfx("shutter");
        backend.setSfxVolume(0.8);
        QString err;
        const QString outSilentSfx = dir.filePath("montage_shutter.mp4");
        QVERIFY2(backend.exportToSync(outSilentSfx, &err), qPrintable(err));
        const MediaProbe prSilent = Backend::probeFile(ffprobe, outSilentSfx);
        QVERIFY(prSilent.ok && prSilent.hasVideo && prSilent.hasAudio);
        QCOMPARE(prSilent.width, 360);
        QCOMPARE(prSilent.height, 640);

        // Beat-sync + mixed photo+video + Whip Left + Alternating Pan + custom SFX + timed SFX hit
        QVERIFY(backend.addClip(vClip));
        QCOMPARE(backend.clipCount(), 4);
        QVERIFY(backend.setAudioPath(beatAudio));
        QVERIFY2(backend.syncClipsToBeatsSync(&err), qPrintable(err));
        QVERIFY(!backend.beatTimestamps().isEmpty());

        backend.setClipTransition("whip_left");
        backend.setPhotoMotion("alternating_pan");
        backend.setTransitionSfxPath(customSfx);
        QCOMPARE(backend.transitionSfx(), QString("custom"));
        const QString hitId = backend.addSfxHit("bass_drop", 0.4, 0.9);
        QVERIFY(!hitId.isEmpty());
        QCOMPARE(backend.sfxHits().size(), 1);
        backend.addSfxHit("flash_pop", 0.9, 0.7);
        QCOMPARE(backend.sfxHits().size(), 2);

        const QString outMixed = dir.filePath("montage_mixed.mp4");
        QVERIFY2(backend.exportToSync(outMixed, &err), qPrintable(err));
        const MediaProbe prMixed = Backend::probeFile(ffprobe, outMixed);
        QVERIFY(prMixed.ok && prMixed.hasVideo && prMixed.hasAudio);

        // Built-in "Beat-Sync Photo Edit" recipe + CLI montage flags E2E
        EditRecipes recipes(dir.filePath("montage_recipes.json"));
        QVERIFY(!recipes.findRecipeId("Beat-Sync Photo Edit").isEmpty());
        const QString outCli = dir.filePath("montage_cli.mp4");
        QCOMPARE(DubCli::run({
            "dub", "edit", p1, beatAudio,
            "--clip", p2,
            "--clip", p3,
            "--recipe", "Beat-Sync Photo Edit",
            "--photo-dur", "0.45",
            "--transition", "glitch",
            "--transition-dur", "0.2",
            "--photo-motion", "zoom_punch",
            "--cut-sfx", "riser",
            "--sfx-vol", "0.75",
            "--sfx-hit", "whoosh@0.3",
            "--sfx-hit", "type=bass_drop:at=0.7:vol=0.85",
            "-o", outCli, "--json"
        }), 0);
        const MediaProbe prCliMontage = Backend::probeFile(ffprobe, outCli);
        QVERIFY(prCliMontage.ok && prCliMontage.hasVideo && prCliMontage.hasAudio);
    }

    void bpmEstimationBeatGroupingAndBeatLockedMotion() {
        // Synthesize 120 BPM click track (1 beat every 0.50s for 4 seconds) at 4000 Hz.
        const int sr = 4000;
        const int totalSamples = sr * 4;
        QByteArray pcm(totalSamples * 2, 0);
        auto *samples = reinterpret_cast<qint16 *>(pcm.data());
        for (int b = 0; b < 8; ++b) {
            const int start = static_cast<int>(b * 0.5 * sr);
            for (int k = 0; k < 120 && start + k < totalSamples; ++k)
                samples[start + k] = static_cast<qint16>(24000 * std::sin(k * 0.6));
        }

        const int bpm = Backend::estimateBpmFromPcm(pcm, sr, 10.0);
        QVERIFY2(bpm >= 114 && bpm <= 126, qPrintable(QString("Expected ~120 BPM, got %1").arg(bpm)));

        // Verify beat-locked pulse & shake filter graphs reference detected beat timestamps.
        ExportOptions opts;
        opts.videoPath = "/tmp/fake.mp4";
        opts.videoWidth = 1280;
        opts.videoHeight = 720;
        opts.videoDuration = 4.0;
        opts.cameraMotion = "pulse";
        opts.beatTimestamps = {0.5, 1.0, 1.5, 2.0};
        const QString pulseGraph = Backend::buildVideoFilterGraph(opts, "[0:v]", "[vout]");
        QVERIFY(pulseGraph.contains("abs(t-0.500)/0.14"));
        QVERIFY(pulseGraph.contains("abs(t-1.500)/0.14"));

        opts.cameraMotion = "shake";
        const QString shakeGraph = Backend::buildVideoFilterGraph(opts, "[0:v]", "[vout]");
        QVERIFY(shakeGraph.contains("abs(t-0.500)/0.14"));

        // Verify smoothstep cubic easing in Ken Burns photo motion args.
        ExportOptions photoOpts;
        photoOpts.videoPath = "/tmp/p1.jpg";
        photoOpts.clipPaths = {"/tmp/p1.jpg", "/tmp/p2.jpg"};
        photoOpts.clipDurations = {1.0, 1.0};
        photoOpts.clipHasAudio = {false, false};
        photoOpts.clipIsImage = {true, true};
        photoOpts.videoWidth = 720;
        photoOpts.videoHeight = 1280;
        photoOpts.videoDuration = 2.0;
        photoOpts.photoMotion = "ken_burns";
        photoOpts.tempOutputPath = "/tmp/out.mp4";
        const QStringList args = Backend::buildFfmpegArgs(photoOpts);
        const QString joined = args.join(" ");
        QVERIFY(joined.contains("(3-2*min(on/"));

        // Verify beatsPerCut clamping (1, 2, 4) and clip startSec calculation.
        Backend backend;
        QCOMPARE(backend.beatsPerCut(), 1);
        backend.setBeatsPerCut(2);
        QCOMPARE(backend.beatsPerCut(), 2);
        backend.setBeatsPerCut(4);
        QCOMPARE(backend.beatsPerCut(), 4);
        backend.setBeatsPerCut(99);
        QCOMPARE(backend.beatsPerCut(), 4);
        backend.setBeatsPerCut(0);
        QCOMPARE(backend.beatsPerCut(), 1);

        // Verify built-in interactive Hook + Beat-Drop demo project loads offline with 6 photos + audio + PNG overlays.
        QVERIFY(backend.loadDemoProject());
        QCOMPARE(backend.clipCount(), 6);
        QVERIFY(backend.hasPhotos());
        QVERIFY(backend.hasAudio());
        QVERIFY(backend.canExport());
        QVERIFY(backend.hookEnabled());
        QCOMPARE(backend.aspectRatio(), QString("3:4"));
        QCOMPARE(backend.colorPreset(), QString("phonk"));
        QCOMPARE(backend.overlayTiming(), QString("hook"));
        QVERIFY(!backend.hookImagePath().isEmpty());
        QVERIFY(!backend.emblemPath().isEmpty());
        QCOMPARE(backend.clipTransition(), QString("flash"));
        QCOMPARE(backend.photoMotion(), QString("zoom_punch"));

        // Verify uniform drop pacing preserves Hook Clip #0 duration when hookEnabled is true.
        const double hookBefore = backend.clips().first().toMap().value("duration").toDouble();
        backend.applyUniformPhotoDuration(0.45);
        QCOMPARE(backend.clips().first().toMap().value("duration").toDouble(), hookBefore);
        QCOMPARE(backend.clips().at(1).toMap().value("duration").toDouble(), 0.45);

        // Verify direct rolling boundary edit and End-at-Playhead snap.
        const double c1Before = backend.clips().at(1).toMap().value("duration").toDouble();
        const double c2Before = backend.clips().at(2).toMap().value("duration").toDouble();
        backend.rollClipBoundary(1, 0.15);
        QVERIFY(std::abs(backend.clips().at(1).toMap().value("duration").toDouble() - (c1Before + 0.15)) < 0.01);
        QVERIFY(std::abs(backend.clips().at(2).toMap().value("duration").toDouble() - (c2Before - 0.15)) < 0.01);
        backend.setClipEndAtTime(0, 3.10);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 3.10) < 0.01);
        QVERIFY(std::abs(backend.beatDropSec() - 3.10) < 0.01);
    }

    void hookBeatDropFilterGraphAndRealExport() {
        ExportOptions opts;
        opts.videoPath = "/tmp/p1.jpg";
        opts.clipPaths = {"/tmp/p1.jpg", "/tmp/p2.jpg", "/tmp/p3.jpg"};
        opts.clipDurations = {2.77, 0.62, 0.62};
        opts.clipIsImage = {true, true, true};
        opts.clipHasAudio = {false, false, false};
        opts.videoWidth = 720;
        opts.videoHeight = 960;
        opts.videoDuration = 4.01;
        opts.hookEnabled = true;
        opts.beatDropSec = 2.77;
        opts.aspectRatio = "3:4";
        opts.colorPreset = "phonk";
        opts.vignette = true;
        opts.photoMotion = "zoom_punch";
        opts.clipTransition = "flash";
        opts.overlayText = "ECHOES OF TIME";
        opts.overlayPosition = "center";
        opts.overlayStyle = "bold";
        opts.overlayTiming = "hook";
        opts.hookImagePath = "/tmp/flag.png";
        opts.emblemPath = "/tmp/crest.png";
        opts.emblemOpacity = 0.75;
        opts.emblemTiming = "drop";
        opts.tempOutputPath = "/tmp/out.mp4";

        const QStringList args = Backend::buildFfmpegArgs(opts);
        QVERIFY(args.contains("/tmp/flag.png"));
        QVERIFY(args.contains("/tmp/crest.png"));
        const int fcIdx = args.indexOf("-filter_complex");
        QVERIFY(fcIdx >= 0 && fcIdx + 1 < args.size());
        const QString fc = args.at(fcIdx + 1);
        QVERIFY(fc.contains("unsharp=7:7:1.35"));
        QVERIFY(fc.contains("enable='lt(t,2.770)'"));
        QVERIFY(fc.contains("enable='gte(t,2.770)'"));
        QVERIFY(fc.contains("colorchannelmixer=aa=0.750"));
        QVERIFY(fc.contains("[vhookimg]"));
        QVERIFY(fc.contains("[vembimg]"));

        // Verify real FFmpeg end-to-end render of the Hook + Beat-Drop demo project.
        Backend backend;
        QVERIFY(backend.loadDemoProject());
        QTemporaryDir outDir;
        QVERIFY(outDir.isValid());
        const QString outMp4 = outDir.filePath("hook_drop_test.mp4");
        QString err;
        QVERIFY2(backend.exportToSync(outMp4, &err), qPrintable(err));
        QVERIFY(QFileInfo::exists(outMp4));
        QVERIFY(QFileInfo(outMp4).size() > 10000);
        const MediaProbe probed = Backend::probeFile(QStandardPaths::findExecutable("ffprobe"), outMp4);
        QVERIFY(probed.ok);
        QCOMPARE(probed.width, 720);
        QCOMPARE(probed.height, 960);
        QVERIFY(probed.hasAudio);
    }

    void beatDropDetectionStrobeMultiplierAndFillAudio() {
        // 1. Synthesize realistic vocal-only intro (0..3.0s, 650Hz) + heavy 120 BPM bass drop (3.0..9.5s, 85Hz kicks every 0.50s).
        const int sr = 4000;
        const int totalSamples = sr * 10;
        QByteArray pcm(totalSamples * 2, 0);
        auto *samples = reinterpret_cast<qint16 *>(pcm.data());

        // Vocal syllables during 0.0..2.8s (high-frequency only, no bass)
        for (int i = 0; i < static_cast<int>(2.8 * sr); ++i) {
            const double t = static_cast<double>(i) / sr;
            const double env = 0.28 * (0.5 + 0.5 * std::sin(2.0 * M_PI * 3.5 * t));
            samples[i] = static_cast<qint16>(16000.0 * env * std::sin(2.0 * M_PI * 650.0 * t));
        }
        // 120 BPM bass kicks starting cleanly at 3.00s (period = 0.50s)
        for (double bt = 3.0; bt <= 9.5; bt += 0.5) {
            const int start = static_cast<int>(std::lround(bt * sr));
            for (int k = 0; k < 480 && start + k < totalSamples; ++k) {
                const double env = std::exp(-static_cast<double>(k) / 140.0);
                const double kick = 27000.0 * env * std::sin(2.0 * M_PI * 85.0 * k / sr);
                const int mixed = std::clamp(static_cast<int>(samples[start + k]) + static_cast<int>(kick), -32767, 32767);
                samples[start + k] = static_cast<qint16>(mixed);
            }
        }

        const double dropSec = Backend::detectBeatDropFromPcm(pcm, sr, 15.0);
        QVERIFY2(std::abs(dropSec - 3.0) < 0.12,
                 qPrintable(QString("Expected bass drop ~3.0s, got %1s").arg(dropSec)));

        const int bpm = Backend::estimateBpmFromPcm(pcm, sr, 15.0);
        QVERIFY2(bpm >= 116 && bpm <= 124,
                 qPrintable(QString("Expected ~120 BPM (not 60 BPM), got %1").arg(bpm)));

        const QList<double> beats = Backend::detectBeatsFromPcm(pcm, sr, 0.28, 15.0);
        QVERIFY2(beats.size() >= 10, qPrintable(QString("Expected >= 10 post-drop beats, got %1").arg(beats.size())));
        QVERIFY2(std::abs(beats.first() - 3.0) < 0.12,
                 qPrintable(QString("Expected first beat ~3.0s, got %1s").arg(beats.first())));
        QVERIFY2(std::abs((beats.at(1) - beats.at(0)) - 0.50) < 0.04,
                 qPrintable(QString("Expected 0.50s beat grid, got %1s").arg(beats.at(1) - beats.at(0))));

        // 2. Real FFmpeg end-to-end: auto Hook+Drop, Strobe 0.2x (0.10s), Fill Song, crisp 4:5 single-pass crop!
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString p1 = dir.filePath("hook.png");
        const QString p2 = dir.filePath("drop1.jpg");
        const QString p3 = dir.filePath("drop2.jpg");
        const QString dropWav = dir.filePath("drop_120bpm.wav");

        auto runFf = [&](const QStringList &a) {
            QProcess p;
            p.start(ffmpeg, a);
            return p.waitForFinished(15000) && p.exitCode() == 0;
        };
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#111111:s=1024x1024:d=0.1", "-vframes", "1", p1}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#2a9d8f:s=1200x675:d=0.1", "-vframes", "1", p2}));
        QVERIFY(runFf({"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=#e76f51:s=600x900:d=0.1", "-vframes", "1", p3}));
        // Convert our synthetic PCM into a real WAV file for Backend::syncClipsToBeatsSync
        {
            QFile rawFile(dir.filePath("raw.s16"));
            QVERIFY(rawFile.open(QIODevice::WriteOnly));
            rawFile.write(pcm);
            rawFile.close();
            QVERIFY(runFf({"-v", "error", "-y", "-f", "s16le", "-ar", "4000", "-ac", "1",
                           "-i", rawFile.fileName(), "-ar", "44100", "-ac", "2", dropWav}));
        }

        Backend backend;
        QVERIFY(backend.setMediaPaths({p1, p2, p3}));
        QVERIFY(backend.setAudioPath(dropWav));
        backend.setAspectRatio("4:5");
        backend.setBeatMultiplier(0.2); // Strobe (~0.10s)
        QCOMPARE(backend.beatMultiplier(), 0.2);

        QString err;
        QVERIFY2(backend.syncClipsToBeatsSync(&err), qPrintable(err));
        QVERIFY2(backend.hookEnabled(), "Sync Beats should auto-enable Hook mode when a clear bass drop is found");
        QVERIFY(std::abs(backend.beatDropSec() - 3.0) < 0.15);
        QVERIFY(backend.estimatedBpm() >= 116 && backend.estimatedBpm() <= 124);
        QVERIFY(std::abs(backend.clips().at(1).toMap().value("duration").toDouble() - 0.10) < 0.02);

        // Fill Song should loop drop photos to cover the full 10s track while keeping Hook #0 locked!
        backend.fillClipsToAudio();
        QVERIFY2(backend.clipCount() > 50, qPrintable(QString("Expected >50 strobe clips, got %1").arg(backend.clipCount())));
        QVERIFY(std::abs(backend.effectiveDuration() - 10.0) < 0.25);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - backend.beatDropSec()) < 0.02);

        // Verify ExportOptions generates direct 4:5 canvas (1024x1280 from 1024x1024) without redundant crop or slow strobe zoompan!
        const QString outStrobe = dir.filePath("strobe_4x5.mp4");
        backend.setPhotoMotion("zoom_punch");
        QVERIFY2(backend.exportToSync(outStrobe, &err), qPrintable(err));
        const MediaProbe pr = Backend::probeFile(ffprobe, outStrobe);
        QVERIFY(pr.ok && pr.hasVideo && pr.hasAudio);
        QCOMPARE(pr.width, 1024);
        QCOMPARE(pr.height, 1280);
    }

    void hookClipResizingXfadeAlignmentAndRollEdgeCases() {
        Backend backend;
        QVERIFY(backend.loadDemoProject());
        QVERIFY(backend.hookEnabled());
        QCOMPARE(backend.clipTransition(), QString("flash"));
        QVERIFY(backend.clipCount() >= 4);

        // 1. Verify xfade visual alignment: non-overlapping contiguous visual slots,
        //    Clip #0 (HOOK) ends exactly at beatDropSec, and last clip ends at videoDuration.
        auto verifyContiguousSlots = [&](const char *ctx) {
            const QVariantList list = backend.clips();
            QVERIFY2(!list.isEmpty(), ctx);
            const QVariantMap first = list.first().toMap();
            QVERIFY2(std::abs(first.value("visualStartSec").toDouble()) < 0.001, ctx);
            QVERIFY2(std::abs(first.value("endSec").toDouble() - first.value("duration").toDouble()) < 0.005, ctx);
            if (backend.hookEnabled()) {
                QVERIFY2(std::abs(first.value("endSec").toDouble() - backend.beatDropSec()) < 0.005, ctx);
            }
            for (int i = 1; i < list.size(); ++i) {
                const double prevEnd = list.at(i - 1).toMap().value("endSec").toDouble();
                const double curVisStart = list.at(i).toMap().value("visualStartSec").toDouble();
                const double curEnd = list.at(i).toMap().value("endSec").toDouble();
                QVERIFY2(std::abs(curVisStart - prevEnd) < 0.005, ctx);
                QVERIFY2(curEnd > curVisStart, ctx);
            }
            const double lastEnd = list.last().toMap().value("endSec").toDouble();
            QVERIFY2(std::abs(lastEnd - backend.videoDuration()) < 0.01, ctx);
        };

        verifyContiguousSlots("initial demo xfade alignment");

        // 2. Verify setClipTransition & setTransitionDuration emit clipsChanged() and keep alignment.
        QSignalSpy clipsSpy(&backend, &Backend::clipsChanged);
        backend.setTransitionDuration(0.30);
        QVERIFY(clipsSpy.count() >= 1);
        verifyContiguousSlots("after transitionDuration=0.30");

        clipsSpy.clear();
        backend.setClipTransition("cut");
        QVERIFY(clipsSpy.count() >= 1);
        verifyContiguousSlots("after transition=cut");

        clipsSpy.clear();
        backend.setClipTransition("flash");
        QVERIFY(clipsSpy.count() >= 1);
        verifyContiguousSlots("after transition=flash");

        // 3. Shortening Clip #0 (HOOK) below 0.5s via setClipDuration(0, ...) and setBeatDropSec(...)
        //    must NOT snap back to 0.5s or desync beatDropSec from Clip #0 duration.
        backend.setClipDuration(0, 0.25);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 0.25) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - 0.25) < 0.005);
        verifyContiguousSlots("after setClipDuration(0, 0.25)");

        backend.setBeatDropSec(0.15);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 0.15) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - 0.15) < 0.005);
        verifyContiguousSlots("after setBeatDropSec(0.15)");

        // Lengthening Hook past old 15s cap (up to 30s) stays synced too.
        backend.setClipDuration(0, 18.0);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 18.0) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - 18.0) < 0.005);
        verifyContiguousSlots("after setClipDuration(0, 18.0)");

        // 4. rollClipBoundary edge cases on Clip #0 (HOOK) and inner boundaries.
        backend.setClipDuration(0, 1.00);
        backend.setClipDuration(1, 0.60);
        const double sumBefore = backend.clips().at(0).toMap().value("duration").toDouble() +
                                 backend.clips().at(1).toMap().value("duration").toDouble();

        // Roll Hook shorter below 0.5s while growing Clip #1 by exact same delta.
        backend.rollClipBoundary(0, -0.70);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 0.30) < 0.005);
        QVERIFY(std::abs(backend.clips().at(1).toMap().value("duration").toDouble() - 1.30) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - 0.30) < 0.005);
        QVERIFY(std::abs((backend.clips().at(0).toMap().value("duration").toDouble() +
                          backend.clips().at(1).toMap().value("duration").toDouble()) - sumBefore) < 0.005);
        verifyContiguousSlots("after rollClipBoundary(0, -0.70)");

        // Clamping when delta exceeds available left duration (min clip dur = 0.08s).
        backend.rollClipBoundary(0, -5.0);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - 0.08) < 0.005);
        QVERIFY(std::abs(backend.clips().at(1).toMap().value("duration").toDouble() - (sumBefore - 0.08)) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - 0.08) < 0.005);
        verifyContiguousSlots("after clamped negative rollClipBoundary(0, -5.0)");

        // Clamping when delta exceeds available right duration (min right dur = 0.08s).
        backend.rollClipBoundary(0, +5.0);
        QVERIFY(std::abs(backend.clips().at(0).toMap().value("duration").toDouble() - (sumBefore - 0.08)) < 0.005);
        QVERIFY(std::abs(backend.clips().at(1).toMap().value("duration").toDouble() - 0.08) < 0.005);
        QVERIFY(std::abs(backend.beatDropSec() - (sumBefore - 0.08)) < 0.005);
        verifyContiguousSlots("after clamped positive rollClipBoundary(0, +5.0)");

        // Out-of-range leftIndex and tiny delta must safely no-op without emitting clipsChanged().
        clipsSpy.clear();
        backend.rollClipBoundary(-1, 0.2);
        backend.rollClipBoundary(backend.clipCount() - 1, 0.2);
        backend.rollClipBoundary(backend.clipCount() + 3, 0.2);
        backend.rollClipBoundary(0, 0.001);
        QCOMPARE(clipsSpy.count(), 0);
    }

    void timelineDockQmlDragNeverDropsGrabAndResizesHook() {
        QQuickStyle::setStyle("Material");
        Translator translator;
        Theme theme;
        Backend backend;
        QVERIFY(backend.loadDemoProject());
        QVERIFY(backend.hookEnabled());
        QCOMPARE(backend.clipTransition(), QString("flash"));

        QQuickView view;
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.rootContext()->setContextProperty("translator", &translator);
        view.rootContext()->setContextProperty("theme", &theme);
        view.rootContext()->setContextProperty("backend", &backend);
        view.setSource(QUrl("qrc:/TimelineDock.qml"));
        QVERIFY2(view.status() == QQuickView::Ready, qPrintable(view.errors().isEmpty() ? QString("Not ready") : view.errors().first().toString()));
        QVERIFY(view.errors().isEmpty());

        QQuickItem *dock = view.rootObject();
        QVERIFY(dock != nullptr);
        dock->setProperty("totalDuration", backend.videoDuration());
        dock->setProperty("playheadSec", 0.5);
        view.resize(1100, 180);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QCoreApplication::processEvents();

        auto *clipsArea = dock->findChild<QQuickItem *>("clipsInteractionArea");
        auto *dropHandle = dock->findChild<QQuickItem *>("dropHandle");
        QVERIFY(clipsArea != nullptr);
        QVERIFY(dropHandle != nullptr);
        QVERIFY(clipsArea->width() > 200.0);

        auto toWindowPoint = [](QQuickItem *item, qreal lx, qreal ly) {
            return item->mapToScene(QPointF(lx, ly)).toPoint();
        };

        // 1. Drag Clip #0 (HOOK) right cut-edge handle left across 10 steps (shortening below 0.5s):
        //    must keep grab alive, emit ZERO clipsChanged() mid-drag, update live preview, and commit ONCE on release.
        const double totalDur0 = backend.videoDuration();
        const double hookEnd0 = backend.clips().at(0).toMap().value("endSec").toDouble();
        const qreal edge0X = (hookEnd0 / totalDur0) * clipsArea->width();
        const qreal target0X = (0.35 / totalDur0) * clipsArea->width();
        const qreal midY = clipsArea->height() * 0.5;

        QSignalSpy clipsSpy(&backend, &Backend::clipsChanged);
        QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, toWindowPoint(clipsArea, edge0X, midY));
        QCoreApplication::processEvents();
        QVERIFY2(dock->property("edgeDragging").toBool(), "Pressing Hook right edge must start edgeDragging");
        QCOMPARE(dock->property("dragClipIndex").toInt(), 0);

        for (int step = 1; step <= 10; ++step) {
            const qreal curX = edge0X + (target0X - edge0X) * (static_cast<qreal>(step) / 10.0);
            QTest::mouseMove(&view, toWindowPoint(clipsArea, curX, midY));
            QCoreApplication::processEvents();
            QVERIFY2(dock->property("edgeDragging").toBool(), "Mouse grab must never drop mid-drag");
            QCOMPARE(clipsSpy.count(), 0);
        }
        QVERIFY(dock->property("dragPreviewDur").toDouble() < 0.5);

        QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, toWindowPoint(clipsArea, target0X, midY));
        QCoreApplication::processEvents();
        QVERIFY(!dock->property("edgeDragging").toBool());
        QCOMPARE(clipsSpy.count(), 1);
        QVERIFY2(backend.clips().at(0).toMap().value("duration").toDouble() < 0.5,
                 qPrintable(QString("Expected Hook shortened < 0.5s, got %1").arg(backend.clips().at(0).toMap().value("duration").toDouble())));
        QVERIFY(std::abs(backend.beatDropSec() - backend.clips().at(0).toMap().value("duration").toDouble()) < 0.005);

        // 2. Drag ▼ DROP badge right back to ~1.80s: ZERO clipsChanged mid-drag, ONE commit on release.
        dock->setProperty("totalDuration", backend.videoDuration());
        QCoreApplication::processEvents();
        const double totalDur1 = backend.videoDuration();
        const qreal pxPerSec1 = (clipsArea->width()) / totalDur1;
        const QPoint dropStartPt = toWindowPoint(dropHandle, dropHandle->width() * 0.5, dropHandle->height() * 0.5);
        const int deltaPx = qRound(1.40 * pxPerSec1);

        clipsSpy.clear();
        QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, dropStartPt);
        QCoreApplication::processEvents();
        QVERIFY2(dock->property("dropDragging").toBool(), "Pressing DROP handle must start dropDragging");

        for (int step = 1; step <= 8; ++step) {
            const QPoint curPt(dropStartPt.x() + (deltaPx * step) / 8, dropStartPt.y());
            QTest::mouseMove(&view, curPt);
            QCoreApplication::processEvents();
            QVERIFY2(dock->property("dropDragging").toBool(), "DROP drag must stay active across all moves");
            QCOMPARE(clipsSpy.count(), 0);
        }
        QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, QPoint(dropStartPt.x() + deltaPx, dropStartPt.y()));
        QCoreApplication::processEvents();
        QVERIFY(!dock->property("dropDragging").toBool());
        QCOMPARE(clipsSpy.count(), 1);
        QVERIFY2(backend.beatDropSec() > 1.3,
                 qPrintable(QString("Expected DROP extended > 1.3s, got %1").arg(backend.beatDropSec())));
        QVERIFY(std::abs(backend.beatDropSec() - backend.clips().at(0).toMap().value("duration").toDouble()) < 0.005);

        // 3. Drag Clip #1 (#2)'s right cut-edge handle longer: works even with active xfade!
        dock->setProperty("totalDuration", backend.videoDuration());
        QCoreApplication::processEvents();
        const double totalDur2 = backend.videoDuration();
        const double c1End = backend.clips().at(1).toMap().value("endSec").toDouble();
        const double c1DurBefore = backend.clips().at(1).toMap().value("duration").toDouble();
        const qreal edge1X = (c1End / totalDur2) * clipsArea->width();
        const qreal target1X = edge1X + (0.40 / totalDur2) * clipsArea->width();

        clipsSpy.clear();
        QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, toWindowPoint(clipsArea, edge1X, midY));
        QCoreApplication::processEvents();
        QVERIFY(dock->property("edgeDragging").toBool());
        QCOMPARE(dock->property("dragClipIndex").toInt(), 1);
        for (int step = 1; step <= 6; ++step) {
            const qreal curX = edge1X + (target1X - edge1X) * (static_cast<qreal>(step) / 6.0);
            QTest::mouseMove(&view, toWindowPoint(clipsArea, curX, midY));
            QCoreApplication::processEvents();
            QVERIFY(dock->property("edgeDragging").toBool());
            QCOMPARE(clipsSpy.count(), 0);
        }
        QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, toWindowPoint(clipsArea, target1X, midY));
        QCoreApplication::processEvents();
        QVERIFY(!dock->property("edgeDragging").toBool());
        QCOMPARE(clipsSpy.count(), 1);
        QVERIFY(backend.clips().at(1).toMap().value("duration").toDouble() > c1DurBefore + 0.20);
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(DubTests)
#include "dub_tests.moc"
