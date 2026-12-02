#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <cstring>

#include "backend.h"
#include "filepicker.h"
#include "library.h"
#include "recipes.h"
#include "theme.h"
#include "translator.h"

class FakeFilePicker : public FilePicker {
public:
    QString nextOpenPath;
    QString nextFolderPath;
    QString nextSavePath;

    void openFile(const QString &, const QString &, const QStringList &, const QString &, Callback cb) override {
        cb(nextOpenPath, {});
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
            // 3 built-in starter recipes present by default
            QCOMPARE(recipes.recipes().size(), 3);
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
            QCOMPARE(recipes.recipes().size(), 4);
            QVERIFY(QFileInfo::exists(jsonPath));
        }

        // Reload from disk and verify custom recipe persisted and applies cleanly
        EditRecipes reloaded(jsonPath);
        QCOMPARE(reloaded.userRecipeCount(), 1);
        QCOMPARE(reloaded.recipes().size(), 4);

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
        QCOMPARE(reloaded.recipes().size(), 3);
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

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(DubTests)
#include "dub_tests.moc"
