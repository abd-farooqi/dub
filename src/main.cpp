// dub — replace a video's audio track from another video or audio file.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <cstdio>

#include "backend.h"
#include "library.h"
#include "portalfilepicker.h"
#include "recipes.h"
#include "theme.h"
#include "translator.h"

namespace {

int runCli(int argc, char *argv[], bool editMode) {
    QString videoArg, audioArg, outArg, startArg, trimStartArg, trimEndArg;
    QString smoothArg = "off";
    QString rampStartArg, rampEndArg;
    QString aspectArg = "original";
    QString reframeArg = "crop";
    QString colorArg = "none";
    QString playbackModeArg = "normal";
    QString overlayTextArg;
    QString overlayPosArg = "bottom";
    QString subtitleArg;

    double origVol = 0.0;
    bool origVolSet = false;
    double newVol = 1.0;
    double speed = 1.0;
    double rampSpeed = 0.5;
    double reframeOffset = 0.0;
    double freezeStart = 0.0;
    double freezeEnd = 0.0;
    int rotateDeg = 0;

    bool fadeIn = false;
    bool fadeOut = false;
    bool normalize = false;
    bool enhance = false;
    bool isolateVocals = false;
    bool flipH = false;
    bool videoFadeIn = false;
    bool videoFadeOut = false;
    bool vignette = false;
    bool stabilize = false;
    bool hwEncode = false;
    bool json = false;
    QStringList pos;

    const auto printUsage = [](FILE *stream) {
        std::fprintf(stream,
            "Usage:\n"
            "  dub swap <video|latest> <audio-source> [OPTIONS]\n"
            "  dub edit <video|latest> [audio-source] [OPTIONS]\n"
            "  Audio:\n"
            "    --start TIME             Start offset in replacement audio\n"
            "    --orig-vol 0..1          Original video audio volume (default 0 for swap, 1 for edit)\n"
            "    --new-vol 0..1.5         Replacement audio volume (default 1)\n"
            "    --fade-in / --fade-out   Audio fade in / out (--fade alias for --fade-out)\n"
            "    --normalize              Loudness normalization (-14 LUFS)\n"
            "    --isolate-vocals         AI vocal isolation (demucs / audio-separator)\n"
            "  Video edits:\n"
            "    --trim-start TIME        Trim video start\n"
            "    --trim-end TIME          Trim video end\n"
            "    --enhance                Denoise, 1080p Lanczos upscale, sharpen\n"
            "    --speed 0.25..2.0        Playback speed (default 1.0)\n"
            "    --smooth off|blend|optical  Smooth slow-mo interpolation\n"
            "    --ramp-start TIME --ramp-end TIME [--ramp-speed 0.25..0.75]\n"
            "                             1-segment beat-drop slow-mo ramp\n"
            "    --aspect original|9:16|4:5|1:1|16:9\n"
            "    --reframe crop|blur [--reframe-offset -1..1]\n"
            "    --flip                   Mirror horizontally\n"
            "    --rotate 0|90|180|270    Rotate clockwise\n"
            "    --video-fade-in / --video-fade-out\n"
            "    --color none|warm|moody|vivid|crisp|bw\n"
            "    --vignette               Add subtle vignette\n"
            "    --reverse / --boomerang  Reverse or forward+reverse boomerang\n"
            "    --freeze-start 0..3 --freeze-end 0..3\n"
            "    --stabilize              2-pass camera stabilization (vidstab)\n"
            "    --text TEXT [--text-pos top|center|bottom]\n"
            "    --subtitles FILE         Burn .srt or .ass subtitles\n"
            "    --hw-encode              Use GPU H.264 encoder with libx264 fallback\n"
            "  Output:\n"
            "    -o, --out FILE           Destination file path\n"
            "    --json                   Print JSON summary to stdout\n");
    };

    for (int i = 2; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if ((a == "-s" || a == "--start") && i + 1 < argc) {
            startArg = QString::fromLocal8Bit(argv[++i]);
        } else if ((a == "-o" || a == "--out") && i + 1 < argc) {
            outArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--orig-vol" && i + 1 < argc) {
            origVol = QString::fromLocal8Bit(argv[++i]).toDouble();
            origVolSet = true;
        } else if (a == "--new-vol" && i + 1 < argc) {
            newVol = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--trim-start" && i + 1 < argc) {
            trimStartArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--trim-end" && i + 1 < argc) {
            trimEndArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--speed" && i + 1 < argc) {
            speed = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--smooth" && i + 1 < argc) {
            smoothArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ramp-start" && i + 1 < argc) {
            rampStartArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ramp-end" && i + 1 < argc) {
            rampEndArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ramp-speed" && i + 1 < argc) {
            rampSpeed = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--aspect" && i + 1 < argc) {
            aspectArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--reframe" && i + 1 < argc) {
            reframeArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--reframe-offset" && i + 1 < argc) {
            reframeOffset = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--flip") {
            flipH = true;
        } else if (a == "--rotate" && i + 1 < argc) {
            rotateDeg = QString::fromLocal8Bit(argv[++i]).toInt();
        } else if (a == "--video-fade-in") {
            videoFadeIn = true;
        } else if (a == "--video-fade-out") {
            videoFadeOut = true;
        } else if (a == "--color" && i + 1 < argc) {
            colorArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--vignette") {
            vignette = true;
        } else if (a == "--reverse") {
            playbackModeArg = "reverse";
        } else if (a == "--boomerang") {
            playbackModeArg = "boomerang";
        } else if (a == "--freeze-start" && i + 1 < argc) {
            freezeStart = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--freeze-end" && i + 1 < argc) {
            freezeEnd = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--stabilize") {
            stabilize = true;
        } else if (a == "--text" && i + 1 < argc) {
            overlayTextArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--text-pos" && i + 1 < argc) {
            overlayPosArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--subtitles" && i + 1 < argc) {
            subtitleArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--hw-encode") {
            hwEncode = true;
        } else if (a == "--fade-in") {
            fadeIn = true;
        } else if (a == "--fade" || a == "--fade-out") {
            fadeOut = true;
        } else if (a == "--normalize") {
            normalize = true;
        } else if (a == "--enhance") {
            enhance = true;
        } else if (a == "--isolate-vocals") {
            isolateVocals = true;
        } else if (a == "--json") {
            json = true;
        } else if (a == "-h" || a == "--help") {
            printUsage(stdout);
            return 0;
        } else {
            pos << a;
        }
    }

    if (pos.isEmpty() || (!editMode && pos.size() < 2)) {
        printUsage(stderr);
        return 1;
    }

    videoArg = pos[0];
    if (pos.size() >= 2)
        audioArg = pos[1];

    Backend backend;
    if (videoArg == "latest") {
        backend.loadLatestDownload();
        if (!backend.hasVideo()) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
    } else if (!backend.setVideoPath(videoArg)) {
        std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
        return 1;
    }

    if (!audioArg.isEmpty() && !backend.setAudioPath(audioArg)) {
        std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
        return 1;
    }

    if (!origVolSet && audioArg.isEmpty())
        origVol = 1.0;

    if (!startArg.isEmpty()) {
        if (!backend.setAudioStartFromText(startArg)) {
            std::fprintf(stderr, "Invalid start time: %s\n", startArg.toUtf8().constData());
            return 1;
        }
    }
    if (!trimStartArg.isEmpty() || !trimEndArg.isEmpty()) {
        bool okS = true, okE = true;
        const double ts = trimStartArg.isEmpty() ? 0.0 : Backend::parseTime(trimStartArg, &okS);
        const double te = trimEndArg.isEmpty() ? backend.videoDuration() : Backend::parseTime(trimEndArg, &okE);
        if (!okS || !okE) {
            std::fprintf(stderr, "Invalid trim range.\n");
            return 1;
        }
        backend.setVideoTrim(ts, te);
    }

    backend.setOriginalVolume(origVol);
    backend.setNewAudioVolume(newVol);
    backend.setFadeIn(fadeIn);
    backend.setFadeOut(fadeOut);
    backend.setNormalizeLoudness(normalize);
    backend.setEnhanceVideo(enhance);

    backend.setPlaybackSpeed(speed);
    backend.setSmoothSlowMo(smoothArg);
    if (!rampStartArg.isEmpty() && !rampEndArg.isEmpty()) {
        bool okRS = false, okRE = false;
        const double rs = Backend::parseTime(rampStartArg, &okRS);
        const double re = Backend::parseTime(rampEndArg, &okRE);
        if (!okRS || !okRE || re <= rs) {
            std::fprintf(stderr, "Invalid speed ramp range.\n");
            return 1;
        }
        backend.setSpeedRampEnabled(true);
        backend.setRampRange(rs, re);
        backend.setRampSpeed(rampSpeed);
    }
    backend.setAspectRatio(aspectArg);
    backend.setReframeMode(reframeArg);
    backend.setReframeOffset(reframeOffset);
    backend.setFlipHorizontal(flipH);
    backend.setRotateDegrees(rotateDeg);
    backend.setVideoFadeIn(videoFadeIn);
    backend.setVideoFadeOut(videoFadeOut);
    backend.setColorPreset(colorArg);
    backend.setVignette(vignette);
    backend.setPlaybackMode(playbackModeArg);
    backend.setFreezeStartSec(freezeStart);
    backend.setFreezeEndSec(freezeEnd);
    if (stabilize) {
        backend.setStabilizeVideo(true);
        if (!backend.stabilizeVideo()) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
    }
    if (!overlayTextArg.isEmpty()) {
        backend.setOverlayText(overlayTextArg);
        backend.setOverlayPosition(overlayPosArg);
    }
    if (!subtitleArg.isEmpty()) {
        backend.setSubtitlePath(subtitleArg);
        if (backend.subtitlePath().isEmpty()) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
    }
    if (hwEncode)
        backend.setUseHardwareEncode(true);

    if (isolateVocals) {
        backend.setIsolateVocals(true);
        if (!backend.isolateVocals()) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
    }

    const QString dest = outArg.isEmpty()
        ? Backend::defaultOutputPath(backend.videoPath(), backend.hasAudio())
        : outArg;
    QString err;
    if (!backend.exportToSync(dest, &err)) {
        std::fprintf(stderr, "%s\n", err.toUtf8().constData());
        return 1;
    }

    if (json) {
        QJsonObject obj;
        obj.insert("video", backend.videoPath());
        obj.insert("audio", backend.audioPath());
        obj.insert("audioStart", backend.audioStart());
        obj.insert("duration", backend.effectiveDuration());
        obj.insert("losslessVideo", backend.losslessVideo());
        obj.insert("hwEncoder", backend.useHardwareEncode() ? backend.hwEncoderName() : QString("libx264"));
        obj.insert("output", backend.outputPath());
        std::fprintf(stdout, "%s\n", QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
    } else {
        std::fprintf(stdout, "%s\n", backend.outputPath().toUtf8().constData());
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[]) {
    const QString subcmd = (argc >= 2) ? QString::fromLocal8Bit(argv[1]) : QString();
    const bool isCliSwap = (subcmd == "swap");
    const bool isCliEdit = (subcmd == "edit");
    if (isCliSwap || isCliEdit)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("dub");
    app.setApplicationVersion("0.4.0");
    app.setDesktopFileName("dub");
    app.setWindowIcon(QIcon::fromTheme("dub"));

    if (isCliSwap || isCliEdit)
        return runCli(argc, argv, isCliEdit);

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&picker);
    AudioLibrary library(&picker);
    EditRecipes recipes;

    // Allow launching with 1 or 2 files: `dub video.mp4 [audio.mp4]`
    const QStringList args = app.arguments();
    if (args.size() >= 2 && QFileInfo::exists(args[1]))
        backend.setVideoPath(args[1]);
    if (args.size() >= 3 && QFileInfo::exists(args[2]))
        backend.setAudioPath(args[2]);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("library", &library);
    engine.rootContext()->setContextProperty("recipes", &recipes);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
