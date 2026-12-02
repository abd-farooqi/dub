// dub — instant-feedback quick video editor and audio swapper.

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
    app.setApplicationVersion("0.6.0");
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

    // Allow launching with `dub [open] video.mp4 [audio.mp4]`
    const QStringList args = app.arguments();
    int fileIdx = (args.size() >= 2 && args[1] == "open") ? 2 : 1;
    if (args.size() > fileIdx && QFileInfo::exists(args[fileIdx]))
        backend.setVideoPath(args[fileIdx]);
    if (args.size() > fileIdx + 1 && QFileInfo::exists(args[fileIdx + 1]))
        backend.setAudioPath(args[fileIdx + 1]);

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
