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
#include "theme.h"
#include "translator.h"

namespace {

int runCliSwap(int argc, char *argv[]) {
    QString videoArg, audioArg, outArg, startArg, trimStartArg, trimEndArg;
    double origVol = 0.0;
    double newVol = 1.0;
    bool fadeIn = false;
    bool fadeOut = false;
    bool normalize = false;
    bool enhance = false;
    bool isolateVocals = false;
    bool json = false;
    QStringList pos;

    const auto printUsage = [](FILE *stream) {
        std::fprintf(stream,
            "Usage: dub swap <video|latest> <audio-source> [--start TIME] [--out FILE]\n"
            "       [--orig-vol 0..1] [--new-vol 0..1.5] [--fade-in] [--fade|--fade-out]\n"
            "       [--normalize] [--enhance] [--isolate-vocals]\n"
            "       [--trim-start TIME] [--trim-end TIME] [--json]\n");
    };

    for (int i = 2; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if ((a == "-s" || a == "--start") && i + 1 < argc) {
            startArg = QString::fromLocal8Bit(argv[++i]);
        } else if ((a == "-o" || a == "--out") && i + 1 < argc) {
            outArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--orig-vol" && i + 1 < argc) {
            origVol = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--new-vol" && i + 1 < argc) {
            newVol = QString::fromLocal8Bit(argv[++i]).toDouble();
        } else if (a == "--trim-start" && i + 1 < argc) {
            trimStartArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--trim-end" && i + 1 < argc) {
            trimEndArg = QString::fromLocal8Bit(argv[++i]);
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

    if (pos.size() < 2) {
        printUsage(stderr);
        return 1;
    }

    videoArg = pos[0];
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

    if (!backend.setAudioPath(audioArg)) {
        std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
        return 1;
    }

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
    if (isolateVocals) {
        backend.setIsolateVocals(true);
        if (!backend.isolateVocals()) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
    }

    const QString dest = outArg.isEmpty() ? Backend::defaultOutputPath(backend.videoPath()) : outArg;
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
        obj.insert("output", backend.outputPath());
        std::fprintf(stdout, "%s\n", QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
    } else {
        std::fprintf(stdout, "%s\n", backend.outputPath().toUtf8().constData());
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[]) {
    const bool isCliSwap = (argc >= 2 && QString::fromLocal8Bit(argv[1]) == "swap");
    if (isCliSwap)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("dub");
    app.setApplicationVersion("0.2.0");
    app.setDesktopFileName("dub");
    app.setWindowIcon(QIcon::fromTheme("dub"));

    if (isCliSwap)
        return runCliSwap(argc, argv);

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&picker);
    AudioLibrary library(&picker);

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
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
