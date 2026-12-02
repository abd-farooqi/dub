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
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

int runCliSwap(int argc, char *argv[]) {
    QString videoArg, audioArg, outArg, startArg;
    bool fade = false;
    bool json = false;
    QStringList pos;

    for (int i = 2; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if ((a == "-s" || a == "--start") && i + 1 < argc) {
            startArg = QString::fromLocal8Bit(argv[++i]);
        } else if ((a == "-o" || a == "--out") && i + 1 < argc) {
            outArg = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--fade") {
            fade = true;
        } else if (a == "--json") {
            json = true;
        } else if (a == "-h" || a == "--help") {
            std::fprintf(stdout,
                "Usage: dub swap <video|latest> <audio-source> [--start TIME] [--out FILE] [--fade] [--json]\n");
            return 0;
        } else {
            pos << a;
        }
    }

    if (pos.size() < 2) {
        std::fprintf(stderr, "Usage: dub swap <video|latest> <audio-source> [--start TIME] [--out FILE] [--fade] [--json]\n");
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
    backend.setFadeOut(fade);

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
        obj.insert("duration", backend.videoDuration());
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
    app.setApplicationVersion("0.1.0");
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
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
