// dub — native Omarchy video editor, photo montage maker, and audio swapper.

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "library.h"
#include "portalfilepicker.h"
#include "recipes.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    const QString subcmd = (argc >= 2) ? QString::fromLocal8Bit(argv[1]) : QString();
    const bool isCli = (subcmd == "swap" || subcmd == "edit" || subcmd == "batch" ||
                        subcmd == "skill" || subcmd == "--help" || subcmd == "-h" || subcmd == "help");
    if (isCli)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("dub");
    app.setApplicationVersion("0.9.0");
    app.setDesktopFileName("dub");
    app.setWindowIcon(QIcon::fromTheme("dub"));

    if (isCli)
        return DubCli::run(app.arguments());

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&picker);
    AudioLibrary library(&picker);
    EditRecipes recipes;

    // Allow launching with `dub [open] video.mp4 [audio.mp4]` or multiple photos/clips.
    const QStringList args = app.arguments();
    const int fileIdx = (args.size() >= 2 && args[1] == "open") ? 2 : 1;
    QStringList visualFiles;
    QString audioFile;
    static const QStringList audioOnlyExts{"mp3", "m4a", "wav", "flac", "ogg", "opus", "aac"};
    for (int i = fileIdx; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (!QFileInfo::exists(arg))
            continue;
        const QString ext = QFileInfo(arg).suffix().toLower();
        if (audioOnlyExts.contains(ext)) {
            if (audioFile.isEmpty())
                audioFile = arg;
        } else if (visualFiles.isEmpty()) {
            visualFiles << arg;
        } else if (Backend::isImagePath(arg) || Backend::isImagePath(visualFiles.first())) {
            visualFiles << arg;
        } else if (audioFile.isEmpty()) {
            // Preserve `dub open target_video.mp4 audio_source_video.mp4` behavior.
            audioFile = arg;
        } else {
            visualFiles << arg;
        }
    }
    if (visualFiles.size() == 1)
        backend.setVideoPath(visualFiles.first());
    else if (visualFiles.size() > 1)
        backend.setMediaPaths(visualFiles);
    if (!audioFile.isEmpty())
        backend.setAudioPath(audioFile);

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
