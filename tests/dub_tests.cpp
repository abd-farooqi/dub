#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

class FakeFilePicker : public FilePicker {
public:
    QString nextOpenPath;
    QString nextSavePath;

    void openFile(const QString &, const QString &, const QStringList &, const QString &, Callback cb) override {
        cb(nextOpenPath, {});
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

    void buildFfmpegArgsIncludesStartAndFade() {
        const QStringList args = Backend::buildFfmpegArgs("/tmp/v.mp4", "/tmp/a.mkv", "/tmp/.tmp.mp4",
                                                          65.8, 16.8, true);
        QVERIFY(args.contains("-stream_loop"));
        QVERIFY(args.contains("-ss"));
        QVERIFY(args.contains("65.800"));
        QVERIFY(args.contains("-c:v"));
        QVERIFY(args.contains("copy"));
        QVERIFY(args.contains("-shortest"));
        QVERIFY(args.contains("-af"));
    }

    void endToEndSwapCreatesValidVideo() {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        const QString ffprobe = QStandardPaths::findExecutable("ffprobe");
        if (ffmpeg.isEmpty() || ffprobe.isEmpty())
            QSKIP("ffmpeg/ffprobe not installed");

        QTemporaryDir dir;
        const QString vid = dir.filePath("clip.mp4");
        const QString aud = dir.filePath("music.mp4");
        const QString out = dir.filePath("clip_dubbed.mp4");

        // Synthesize a 2s silent-tone video and a 4s 440Hz audio video.
        QProcess p1;
        p1.start(ffmpeg, {"-v", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=2",
                          "-f", "lavfi", "-i", "sine=frequency=220:duration=2",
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
        QVERIFY(backend.setAudioStartFromText("0:01"));
        QCOMPARE(backend.audioStart(), 1.0);

        QString err;
        QVERIFY2(backend.exportToSync(out, &err), qPrintable(err));
        QVERIFY(QFileInfo::exists(out));

        const MediaProbe probed = Backend::probeFile(ffprobe, out);
        QVERIFY(probed.ok);
        QVERIFY(probed.hasVideo);
        QVERIFY(probed.hasAudio);
        QCOMPARE(probed.width, 320);
        QCOMPARE(probed.height, 240);
        QVERIFY(probed.duration >= 1.8 && probed.duration <= 2.3);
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
