#include "cli.h"
#include "backend.h"
#include "recipes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <cstdio>

namespace DubCli {

namespace {

struct ParsedCliOptions {
    QString recipeName;
    QString recipesFile;
    QString outArg;
    QString outDir;
    QString startArg;
    QString trimStartArg;
    QString trimEndArg;
    QString smoothArg;
    bool smoothSet = false;
    QString rampStartArg;
    QString rampEndArg;
    QString aspectArg;
    bool aspectSet = false;
    QString reframeArg;
    bool reframeSet = false;
    QString colorArg;
    bool colorSet = false;
    QString playbackModeArg;
    bool playbackModeSet = false;
    QString overlayTextArg;
    QString overlayPosArg;
    bool overlayPosSet = false;
    QString overlayStyleArg;
    bool overlayStyleSet = false;
    QString overlaySizeArg;
    bool overlaySizeSet = false;
    QString overlayTimingArg;
    bool overlayTimingSet = false;
    QString hookImageArg;
    double hookImageScale = 0.28;
    bool hookImageScaleSet = false;
    double hookImageY = 0.66;
    bool hookImageYSet = false;
    QString emblemArg;
    double emblemOpacity = 0.78;
    bool emblemOpacitySet = false;
    double emblemScale = 0.34;
    bool emblemScaleSet = false;
    QString emblemTimingArg;
    bool emblemTimingSet = false;
    bool hookMode = false;
    double beatDropSec = 2.5;
    bool beatDropSet = false;
    QString subtitleArg;
    QString lutArg;
    QString fxArg;
    bool fxSet = false;
    QString frameStyleArg;
    bool frameStyleSet = false;
    QString motionArg;
    bool motionSet = false;
    QString audioFxArg;
    bool audioFxSet = false;
    QString formatArg;
    bool formatSet = false;
    QString transitionArg;
    bool transitionSet = false;
    double transitionDur = 0.30;
    bool transitionDurSet = false;
    double photoDur = 1.5;
    bool photoDurSet = false;
    QString photoMotionArg;
    bool photoMotionSet = false;
    QString cutSfxArg;
    bool cutSfxSet = false;
    double sfxVol = 0.75;
    bool sfxVolSet = false;
    bool beatSync = false;
    double beatMult = 1.0;
    bool beatMultSet = false;
    bool fillAudio = false;
    QStringList sfxHitSpecs;
    QString frameTimeArg;
    QStringList extraClips;
    QStringList fxLayerSpecs;

    double origVol = 0.0;
    bool origVolSet = false;
    double newVol = 1.0;
    bool newVolSet = false;
    double speed = 1.0;
    bool speedSet = false;
    double rampSpeed = 0.5;
    double reframeOffset = 0.0;
    bool reframeOffsetSet = false;
    double freezeStart = 0.0;
    bool freezeStartSet = false;
    double freezeEnd = 0.0;
    bool freezeEndSet = false;
    int rotateDeg = 0;
    bool rotateSet = false;
    int targetMb = 0;
    bool targetMbSet = false;

    double brightness = 0.0;
    bool brightnessSet = false;
    double contrast = 0.0;
    bool contrastSet = false;
    double saturation = 0.0;
    bool saturationSet = false;
    double warmth = 0.0;
    bool warmthSet = false;
    double gamma = 0.0;
    bool gammaSet = false;
    double sharpen = 0.0;
    bool sharpenSet = false;
    double filmGrain = 0.0;
    bool filmGrainSet = false;
    double chromaShift = 0.0;
    bool chromaShiftSet = false;
    double bloom = 0.0;
    bool bloomSet = false;
    double blur = 0.0;
    bool blurSet = false;
    double zoom = 1.0;
    bool zoomSet = false;
    int audioPitch = 0;
    bool audioPitchSet = false;
    double audioBass = 0.0;
    bool audioBassSet = false;
    double audioTreble = 0.0;
    bool audioTrebleSet = false;
    bool cinemaBars = false;

    bool fadeIn = false;
    bool fadeOut = false;
    bool normalize = false;
    bool cleanSpeech = false;
    bool autoDuck = false;
    bool removeSilence = false;
    bool enhance = false;
    bool isolateVocals = false;
    bool flipH = false;
    bool videoFadeIn = false;
    bool videoFadeOut = false;
    bool vignette = false;
    bool stabilize = false;
    bool hwEncode = false;
    bool json = false;
    bool help = false;

    QStringList positionals;
};

void printUsage(FILE *stream) {
    std::fprintf(stream,
        "Usage:\n"
        "  dub swap <video|latest> <audio-source> [OPTIONS]\n"
        "  dub edit <video|latest> [audio-source] [OPTIONS]\n"
        "  dub batch <video1> [video2 ...] --recipe <name> [--out-dir DIR] [OPTIONS]\n"
        "  dub skill install [--dir DIR] [--json]\n"
        "  dub open [video] [audio]\n"
        "\n"
        "  Recipes:\n"
        "    --recipe NAME            Apply built-in or saved recipe before flags\n"
        "    --recipes-file PATH      Custom recipes.json path\n"
        "  Audio:\n"
        "    --start TIME             Start offset in replacement audio\n"
        "    --orig-vol 0..1          Original video audio volume (default 0 for swap, 1 for edit)\n"
        "    --new-vol 0..1.5         Replacement audio volume (default 1)\n"
        "    --fade-in / --fade-out   Audio fade in / out (--fade alias for --fade-out)\n"
        "    --normalize              Loudness normalization (-14 LUFS)\n"
        "    --clean-speech           One-click voice cleanup (highpass + afftdn + speechnorm)\n"
        "    --auto-duck              Sidechain auto-duck music under speech\n"
        "    --audio-fx none|reverb|hall|slowed_reverb|lofi|telephone|bass_boost|wide|underwater|robot\n"
        "    --pitch -6..6            Pitch shift in semitones\n"
        "    --bass -10..10           Bass EQ gain in dB\n"
        "    --treble -10..10         Treble EQ gain in dB\n"
        "    --isolate-vocals         AI vocal isolation (demucs / audio-separator)\n"
        "  Video edits & Photo Montages:\n"
        "    --clip FILE              Append extra clip or photo to stitch (repeatable)\n"
        "    --photo-dur 0.08..15     Duration per photo in seconds (default 1.5)\n"
        "    --hook [--beat-drop SEC] Hold photo #1 as Hook intro until beat drop, then cut on beats\n"
        "    --beat-sync              Auto-detect BPM & bass drop and sync cuts to beats\n"
        "    --beat-mult 0.2|0.25|0.5|1|2|4  Beat multiplier (0.2 = rapid ~0.10s strobe)\n"
        "    --fill-audio             Loop drop photos to fill the full audio track\n"
        "    --transition cut|crossfade|flash|fadeblack|zoom|whip_left|whip_right|glitch\n"
        "    --transition-dur 0.15..0.6  Transition duration in seconds (default 0.3)\n"
        "    --photo-motion none|ken_burns|zoom_punch|alternating_pan\n"
        "    --cut-sfx none|whoosh|bass_drop|flash_pop|shutter|riser|FILE\n"
        "                             Sound effect mixed on every clip/photo transition\n"
        "    --sfx-vol 0..1           SFX volume (default 0.75)\n"
        "    --sfx-hit SPEC           Timed SFX hit (repeatable), e.g. type=bass_drop:at=1.5:vol=0.9 or whoosh@1.5\n"
        "    --trim-start TIME        Trim video start\n"
        "    --trim-end TIME          Trim video end\n"
        "    --remove-silence         Detect & jump-cut silent pauses\n"
        "    --enhance                Denoise, 1080p Lanczos upscale, sharpen\n"
        "    --speed 0.25..2.0        Playback speed (default 1.0)\n"
        "    --smooth off|blend|optical  Smooth slow-mo interpolation\n"
        "    --ramp-start TIME --ramp-end TIME [--ramp-speed 0.25..0.75]\n"
        "                             1-segment beat-drop slow-mo ramp\n"
        "    --aspect original|9:16|3:4|4:5|1:1|16:9\n"
        "    --reframe crop|blur [--reframe-offset -1..1]\n"
        "    --flip                   Mirror horizontally\n"
        "    --rotate 0|90|180|270    Rotate clockwise\n"
        "    --video-fade-in / --video-fade-out\n"
        "    --color none|phonk|warm|moody|vivid|crisp|bw|teal_orange|vintage|cyberpunk|noir|sepia|pastel|golden\n"
        "    --brightness -0.5..0.5   Custom brightness adjustment\n"
        "    --contrast -0.5..0.5     Custom contrast adjustment\n"
        "    --saturation -1..1       Custom saturation adjustment\n"
        "    --warmth -1..1           Custom warmth/coolness adjustment\n"
        "    --gamma -0.5..0.5        Exposure / gamma adjustment\n"
        "    --sharpen -1..1          Sharpen (+) or soft focus (-)\n"
        "    --lut FILE               Apply .cube 3D LUT\n"
        "    --vignette               Add subtle vignette\n"
        "    --fx none|vhs|glitch|dreamy|pixel|sketch|trails|mirror|negative\n"
        "    --fx-layer SPEC          Targeted per-pixel / per-second effect layer (repeatable)\n"
        "                             e.g. type=pixel:x=40:y=30:w=120:h=80:start=1.0:end=3.5:intensity=0.8\n"
        "    --grain 0..1 --chroma 0..1 --bloom 0..1 --blur 0..1\n"
        "    --cinema-bars            Add 2.35:1 cinema letterbox bars\n"
        "    --frame-style none|thin|polaroid|film\n"
        "    --zoom 1.0..2.0          Static zoom punch-in\n"
        "    --motion none|zoom_in|zoom_out|pan_left|pan_right|shake|pulse\n"
        "    --reverse / --boomerang  Reverse or forward+reverse boomerang\n"
        "    --freeze-start 0..3 --freeze-end 0..3\n"
        "    --stabilize              2-pass camera stabilization (vidstab)\n"
        "    --text TEXT [--text-pos top|center|bottom] [--text-style pill|bold|neon|minimal|cinema] [--text-size small|medium|large] [--text-timing full|hook|drop]\n"
        "    --hook-image FILE        Transparent PNG flag/sticker shown during Hook\n"
        "    --emblem FILE [--emblem-opacity 0.1..1] [--emblem-scale 0.1..0.75] [--emblem-timing drop|full|hook]\n"
        "                             Centered PNG emblem/watermark shown during Drop\n"
        "    --subtitles FILE         Burn .srt or .ass subtitles\n"
        "    --hw-encode              Use GPU H.264 encoder with libx264 fallback\n"
        "  Output:\n"
        "    --format mp4|target10|target16|target25|gif|audio\n"
        "    --target-mb N            2-pass target file size in MB\n"
        "    --gif                    Shortcut for --format gif\n"
        "    --audio-only             Shortcut for --format audio\n"
        "    --frame TIME             Capture single frame PNG at timestamp\n"
        "    -o, --out FILE           Destination file path\n"
        "    --out-dir DIR            Destination folder (for dub batch)\n"
        "    --json                   Print JSON summary to stdout\n");
}

ParsedCliOptions parseOptions(const QStringList &args, int startIndex) {
    ParsedCliOptions o;
    for (int i = startIndex; i < args.size(); ++i) {
        const QString a = args.at(i);
        const auto nextVal = [&]() -> QString {
            return (i + 1 < args.size()) ? args.at(++i) : QString();
        };

        if (a == "--recipe") { o.recipeName = nextVal(); }
        else if (a == "--recipes-file") { o.recipesFile = nextVal(); }
        else if (a == "-s" || a == "--start") { o.startArg = nextVal(); }
        else if (a == "-o" || a == "--out") { o.outArg = nextVal(); }
        else if (a == "--out-dir") { o.outDir = nextVal(); }
        else if (a == "--orig-vol") { o.origVol = nextVal().toDouble(); o.origVolSet = true; }
        else if (a == "--new-vol") { o.newVol = nextVal().toDouble(); o.newVolSet = true; }
        else if (a == "--trim-start") { o.trimStartArg = nextVal(); }
        else if (a == "--trim-end") { o.trimEndArg = nextVal(); }
        else if (a == "--clip") { o.extraClips << nextVal(); }
        else if (a == "--photo-dur") { o.photoDur = nextVal().toDouble(); o.photoDurSet = true; }
        else if (a == "--hook") { o.hookMode = true; }
        else if (a == "--beat-drop") { o.beatDropSec = nextVal().toDouble(); o.beatDropSet = true; o.hookMode = true; }
        else if (a == "--beat-sync") { o.beatSync = true; }
        else if (a == "--beat-mult") { o.beatMult = nextVal().toDouble(); o.beatMultSet = true; }
        else if (a == "--fill-audio") { o.fillAudio = true; }
        else if (a == "--transition") { o.transitionArg = nextVal(); o.transitionSet = true; }
        else if (a == "--transition-dur") { o.transitionDur = nextVal().toDouble(); o.transitionDurSet = true; }
        else if (a == "--photo-motion") { o.photoMotionArg = nextVal(); o.photoMotionSet = true; }
        else if (a == "--cut-sfx") { o.cutSfxArg = nextVal(); o.cutSfxSet = true; }
        else if (a == "--sfx-vol") { o.sfxVol = nextVal().toDouble(); o.sfxVolSet = true; }
        else if (a == "--sfx-hit") { o.sfxHitSpecs << nextVal(); }
        else if (a == "--speed") { o.speed = nextVal().toDouble(); o.speedSet = true; }
        else if (a == "--smooth") { o.smoothArg = nextVal(); o.smoothSet = true; }
        else if (a == "--ramp-start") { o.rampStartArg = nextVal(); }
        else if (a == "--ramp-end") { o.rampEndArg = nextVal(); }
        else if (a == "--ramp-speed") { o.rampSpeed = nextVal().toDouble(); }
        else if (a == "--aspect") { o.aspectArg = nextVal(); o.aspectSet = true; }
        else if (a == "--reframe") { o.reframeArg = nextVal(); o.reframeSet = true; }
        else if (a == "--reframe-offset") { o.reframeOffset = nextVal().toDouble(); o.reframeOffsetSet = true; }
        else if (a == "--flip") { o.flipH = true; }
        else if (a == "--rotate") { o.rotateDeg = nextVal().toInt(); o.rotateSet = true; }
        else if (a == "--video-fade-in") { o.videoFadeIn = true; }
        else if (a == "--video-fade-out") { o.videoFadeOut = true; }
        else if (a == "--color") { o.colorArg = nextVal(); o.colorSet = true; }
        else if (a == "--brightness") { o.brightness = nextVal().toDouble(); o.brightnessSet = true; }
        else if (a == "--contrast") { o.contrast = nextVal().toDouble(); o.contrastSet = true; }
        else if (a == "--saturation") { o.saturation = nextVal().toDouble(); o.saturationSet = true; }
        else if (a == "--warmth") { o.warmth = nextVal().toDouble(); o.warmthSet = true; }
        else if (a == "--gamma") { o.gamma = nextVal().toDouble(); o.gammaSet = true; }
        else if (a == "--sharpen") { o.sharpen = nextVal().toDouble(); o.sharpenSet = true; }
        else if (a == "--lut") { o.lutArg = nextVal(); }
        else if (a == "--vignette") { o.vignette = true; }
        else if (a == "--fx") { o.fxArg = nextVal(); o.fxSet = true; }
        else if (a == "--fx-layer") { o.fxLayerSpecs << nextVal(); }
        else if (a == "--grain") { o.filmGrain = nextVal().toDouble(); o.filmGrainSet = true; }
        else if (a == "--chroma") { o.chromaShift = nextVal().toDouble(); o.chromaShiftSet = true; }
        else if (a == "--bloom") { o.bloom = nextVal().toDouble(); o.bloomSet = true; }
        else if (a == "--blur") { o.blur = nextVal().toDouble(); o.blurSet = true; }
        else if (a == "--cinema-bars") { o.cinemaBars = true; }
        else if (a == "--frame-style") { o.frameStyleArg = nextVal(); o.frameStyleSet = true; }
        else if (a == "--zoom") { o.zoom = nextVal().toDouble(); o.zoomSet = true; }
        else if (a == "--motion") { o.motionArg = nextVal(); o.motionSet = true; }
        else if (a == "--audio-fx") { o.audioFxArg = nextVal(); o.audioFxSet = true; }
        else if (a == "--pitch") { o.audioPitch = nextVal().toInt(); o.audioPitchSet = true; }
        else if (a == "--bass") { o.audioBass = nextVal().toDouble(); o.audioBassSet = true; }
        else if (a == "--treble") { o.audioTreble = nextVal().toDouble(); o.audioTrebleSet = true; }
        else if (a == "--reverse") { o.playbackModeArg = "reverse"; o.playbackModeSet = true; }
        else if (a == "--boomerang") { o.playbackModeArg = "boomerang"; o.playbackModeSet = true; }
        else if (a == "--freeze-start") { o.freezeStart = nextVal().toDouble(); o.freezeStartSet = true; }
        else if (a == "--freeze-end") { o.freezeEnd = nextVal().toDouble(); o.freezeEndSet = true; }
        else if (a == "--stabilize") { o.stabilize = true; }
        else if (a == "--text") { o.overlayTextArg = nextVal(); }
        else if (a == "--text-pos") { o.overlayPosArg = nextVal(); o.overlayPosSet = true; }
        else if (a == "--text-style") { o.overlayStyleArg = nextVal(); o.overlayStyleSet = true; }
        else if (a == "--text-size") { o.overlaySizeArg = nextVal(); o.overlaySizeSet = true; }
        else if (a == "--text-timing") { o.overlayTimingArg = nextVal(); o.overlayTimingSet = true; }
        else if (a == "--hook-image") { o.hookImageArg = nextVal(); }
        else if (a == "--hook-image-scale") { o.hookImageScale = nextVal().toDouble(); o.hookImageScaleSet = true; }
        else if (a == "--hook-image-y") { o.hookImageY = nextVal().toDouble(); o.hookImageYSet = true; }
        else if (a == "--emblem") { o.emblemArg = nextVal(); }
        else if (a == "--emblem-opacity") { o.emblemOpacity = nextVal().toDouble(); o.emblemOpacitySet = true; }
        else if (a == "--emblem-scale") { o.emblemScale = nextVal().toDouble(); o.emblemScaleSet = true; }
        else if (a == "--emblem-timing") { o.emblemTimingArg = nextVal(); o.emblemTimingSet = true; }
        else if (a == "--subtitles") { o.subtitleArg = nextVal(); }
        else if (a == "--hw-encode") { o.hwEncode = true; }
        else if (a == "--fade-in") { o.fadeIn = true; }
        else if (a == "--fade" || a == "--fade-out") { o.fadeOut = true; }
        else if (a == "--normalize") { o.normalize = true; }
        else if (a == "--clean-speech") { o.cleanSpeech = true; }
        else if (a == "--auto-duck") { o.autoDuck = true; }
        else if (a == "--remove-silence") { o.removeSilence = true; }
        else if (a == "--enhance") { o.enhance = true; }
        else if (a == "--isolate-vocals") { o.isolateVocals = true; }
        else if (a == "--format") { o.formatArg = nextVal(); o.formatSet = true; }
        else if (a == "--target-mb") { o.targetMb = nextVal().toInt(); o.targetMbSet = true; }
        else if (a == "--gif") { o.formatArg = "gif"; o.formatSet = true; }
        else if (a == "--audio-only") { o.formatArg = "audio"; o.formatSet = true; }
        else if (a == "--frame") { o.frameTimeArg = nextVal(); }
        else if (a == "--json") { o.json = true; }
        else if (a == "-h" || a == "--help") { o.help = true; }
        else { o.positionals << a; }
    }
    return o;
}

bool applyParsedOptionsToBackend(const ParsedCliOptions &o, const QString &videoArg,
                                 const QString &audioArg, Backend &backend,
                                 const EditRecipes &recipes, QString *errorOut) {
    if (o.photoDurSet)
        backend.setDefaultPhotoDuration(o.photoDur);

    if (videoArg == "latest") {
        backend.loadLatestDownload();
        if (!backend.hasVideo()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    } else if (!backend.setVideoPath(videoArg)) {
        if (errorOut) *errorOut = backend.errorText();
        return false;
    }

    for (const QString &extra : o.extraClips) {
        if (!backend.addClip(extra)) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }

    if (!audioArg.isEmpty() && !backend.setAudioPath(audioArg)) {
        if (errorOut) *errorOut = backend.errorText();
        return false;
    }

    // Apply named recipe FIRST so any explicit CLI flags override it cleanly.
    if (!o.recipeName.isEmpty()) {
        if (!recipes.applyByName(o.recipeName, &backend)) {
            if (errorOut) *errorOut = QString("Recipe not found: %1").arg(o.recipeName);
            return false;
        }
    }

    if (o.hookMode)
        backend.setHookEnabled(true);
    if (o.beatDropSet)
        backend.setBeatDropSec(o.beatDropSec);
    if (o.photoDurSet)
        backend.applyUniformPhotoDuration(o.photoDur);
    if (o.transitionSet)
        backend.setClipTransition(o.transitionArg);
    if (o.transitionDurSet)
        backend.setTransitionDuration(o.transitionDur);
    if (o.photoMotionSet)
        backend.setPhotoMotion(o.photoMotionArg);
    if (o.sfxVolSet)
        backend.setSfxVolume(o.sfxVol);
    if (o.cutSfxSet) {
        const QString sfxVal = o.cutSfxArg.trimmed();
        if (Backend::isValidSfxType(sfxVal) && sfxVal != "custom") {
            backend.setTransitionSfx(sfxVal);
        } else if (QFileInfo::exists(sfxVal)) {
            backend.setTransitionSfxPath(sfxVal);
        } else {
            if (errorOut) *errorOut = QString("Invalid --cut-sfx value or missing file: %1").arg(sfxVal);
            return false;
        }
    }

    if (o.origVolSet)
        backend.setOriginalVolume(o.origVol);
    else if (audioArg.isEmpty())
        backend.setOriginalVolume(1.0);
    if (o.newVolSet)
        backend.setNewAudioVolume(o.newVol);

    if (!o.startArg.isEmpty()) {
        if (!backend.setAudioStartFromText(o.startArg)) {
            if (errorOut) *errorOut = QString("Invalid start time: %1").arg(o.startArg);
            return false;
        }
    }

    if (o.beatMultSet)
        backend.setBeatMultiplier(o.beatMult);
    if (o.beatSync) {
        QString beatErr;
        if (!backend.syncClipsToBeatsSync(&beatErr)) {
            if (errorOut) *errorOut = beatErr.isEmpty() ? QString("Beat sync failed.") : beatErr;
            return false;
        }
    }
    if (o.fillAudio)
        backend.fillClipsToAudio();

    for (const QString &spec : o.sfxHitSpecs) {
        QString type = "whoosh";
        double atSec = 0.0;
        double vol = backend.sfxVolume();
        QString customFile;
        bool okAt = false;

        if (spec.contains('@') && !spec.contains('=')) {
            const int atIdx = spec.indexOf('@');
            type = spec.left(atIdx).trimmed().toLower();
            atSec = Backend::parseTime(spec.mid(atIdx + 1).trimmed(), &okAt);
        } else {
            const QStringList tokens = spec.split(QChar(':'), Qt::SkipEmptyParts);
            for (const QString &tok : tokens) {
                const int eq = tok.indexOf('=');
                if (eq <= 0)
                    continue;
                const QString k = tok.left(eq).trimmed().toLower();
                const QString v = tok.mid(eq + 1).trimmed();
                if (k == "type" || k == "sfx") {
                    type = v.toLower();
                } else if (k == "at" || k == "t" || k == "time") {
                    atSec = Backend::parseTime(v, &okAt);
                } else if (k == "vol" || k == "volume") {
                    vol = v.toDouble();
                } else if (k == "file" || k == "path") {
                    customFile = v;
                    type = "custom";
                }
            }
        }

        if (!okAt) {
            if (errorOut) *errorOut = QString("Invalid --sfx-hit timestamp: %1").arg(spec);
            return false;
        }
        if (!Backend::isValidSfxType(type) || type == "none") {
            if (errorOut) *errorOut = QString("Invalid --sfx-hit type: %1").arg(type);
            return false;
        }
        if (backend.addSfxHit(type, atSec, vol, customFile).isEmpty()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }
    if (!o.trimStartArg.isEmpty() || !o.trimEndArg.isEmpty()) {
        bool okS = true, okE = true;
        const double ts = o.trimStartArg.isEmpty() ? 0.0 : Backend::parseTime(o.trimStartArg, &okS);
        const double te = o.trimEndArg.isEmpty() ? backend.videoDuration() : Backend::parseTime(o.trimEndArg, &okE);
        if (!okS || !okE) {
            if (errorOut) *errorOut = "Invalid trim range.";
            return false;
        }
        backend.setVideoTrim(ts, te);
    }

    if (o.fadeIn) backend.setFadeIn(true);
    if (o.fadeOut) backend.setFadeOut(true);
    if (o.normalize) backend.setNormalizeLoudness(true);
    if (o.cleanSpeech) backend.setCleanSpeech(true);
    if (o.autoDuck) backend.setAutoDuck(true);
    if (o.removeSilence) backend.setRemoveSilence(true);
    if (o.enhance) backend.setEnhanceVideo(true);

    if (o.speedSet) backend.setPlaybackSpeed(o.speed);
    if (o.smoothSet) backend.setSmoothSlowMo(o.smoothArg);
    if (!o.rampStartArg.isEmpty() && !o.rampEndArg.isEmpty()) {
        bool okRS = false, okRE = false;
        const double rs = Backend::parseTime(o.rampStartArg, &okRS);
        const double re = Backend::parseTime(o.rampEndArg, &okRE);
        if (!okRS || !okRE || re <= rs) {
            if (errorOut) *errorOut = "Invalid speed ramp range.";
            return false;
        }
        backend.setSpeedRampEnabled(true);
        backend.setRampRange(rs, re);
        backend.setRampSpeed(o.rampSpeed);
    }
    if (o.aspectSet) backend.setAspectRatio(o.aspectArg);
    if (o.reframeSet) backend.setReframeMode(o.reframeArg);
    if (o.reframeOffsetSet) backend.setReframeOffset(o.reframeOffset);
    if (o.flipH) backend.setFlipHorizontal(true);
    if (o.rotateSet) backend.setRotateDegrees(o.rotateDeg);
    if (o.videoFadeIn) backend.setVideoFadeIn(true);
    if (o.videoFadeOut) backend.setVideoFadeOut(true);
    if (o.colorSet) backend.setColorPreset(o.colorArg);
    if (o.brightnessSet) backend.setColorBrightness(o.brightness);
    if (o.contrastSet) backend.setColorContrast(o.contrast);
    if (o.saturationSet) backend.setColorSaturation(o.saturation);
    if (o.warmthSet) backend.setColorWarmth(o.warmth);
    if (o.gammaSet) backend.setColorGamma(o.gamma);
    if (o.sharpenSet) backend.setSharpenAmount(o.sharpen);
    if (!o.lutArg.isEmpty()) {
        backend.setLutPath(o.lutArg);
        if (backend.lutPath().isEmpty()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }
    if (o.vignette) backend.setVignette(true);
    if (o.fxSet) backend.setVideoEffect(o.fxArg);
    for (const QString &spec : o.fxLayerSpecs) {
        QString type = "blur";
        double intensity = 0.7;
        bool hasX = false, hasY = false, hasW = false, hasH = false;
        int x = 0, y = 0, w = 0, h = 0;
        bool hasStart = false, hasEnd = false;
        double start = 0.0, end = 0.0;

        const QStringList tokens = spec.split(QChar(':'), Qt::SkipEmptyParts);
        for (const QString &tok : tokens) {
            const int eq = tok.indexOf('=');
            if (eq <= 0)
                continue;
            const QString k = tok.left(eq).trimmed().toLower();
            const QString v = tok.mid(eq + 1).trimmed();
            if (k == "type" || k == "effect" || k == "fx") {
                type = v.toLower();
            } else if (k == "intensity" || k == "strength" || k == "amt") {
                intensity = v.toDouble();
            } else if (k == "x") {
                x = v.toInt(&hasX);
            } else if (k == "y") {
                y = v.toInt(&hasY);
            } else if (k == "w") {
                w = v.toInt(&hasW);
            } else if (k == "h") {
                h = v.toInt(&hasH);
            } else if (k == "start" || k == "s") {
                start = Backend::parseTime(v, &hasStart);
            } else if (k == "end" || k == "e") {
                end = Backend::parseTime(v, &hasEnd);
            }
        }
        if (!Backend::isValidLayerEffect(type)) {
            if (errorOut) *errorOut = QString("Invalid --fx-layer effect type: %1").arg(type);
            return false;
        }
        const bool hasRegion = hasW && hasH && w >= 1 && h >= 1;
        const bool hasTime = (hasStart || hasEnd) && (end > start);
        backend.addEffectLayer(type, intensity, hasRegion, hasX ? x : 0, hasY ? y : 0, w, h, hasTime, start, end);
    }
    if (o.filmGrainSet) backend.setFilmGrain(o.filmGrain);
    if (o.chromaShiftSet) backend.setChromaShift(o.chromaShift);
    if (o.bloomSet) backend.setBloomAmount(o.bloom);
    if (o.blurSet) backend.setBlurAmount(o.blur);
    if (o.cinemaBars) backend.setCinemaBars(true);
    if (o.frameStyleSet) backend.setFrameStyle(o.frameStyleArg);
    if (o.zoomSet) backend.setZoomLevel(o.zoom);
    if (o.motionSet) backend.setCameraMotion(o.motionArg);
    if (o.audioFxSet) backend.setAudioEffect(o.audioFxArg);
    if (o.audioPitchSet) backend.setAudioPitch(o.audioPitch);
    if (o.audioBassSet) backend.setAudioBass(o.audioBass);
    if (o.audioTrebleSet) backend.setAudioTreble(o.audioTreble);
    if (o.playbackModeSet) backend.setPlaybackMode(o.playbackModeArg);
    if (o.freezeStartSet) backend.setFreezeStartSec(o.freezeStart);
    if (o.freezeEndSet) backend.setFreezeEndSec(o.freezeEnd);
    if (o.stabilize) {
        backend.setStabilizeVideo(true);
        if (!backend.stabilizeVideo()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }
    if (!o.overlayTextArg.isEmpty()) {
        backend.setOverlayText(o.overlayTextArg);
        if (o.overlayPosSet)
            backend.setOverlayPosition(o.overlayPosArg);
        if (o.overlayStyleSet)
            backend.setOverlayStyle(o.overlayStyleArg);
        if (o.overlaySizeSet)
            backend.setOverlaySize(o.overlaySizeArg);
        if (o.overlayTimingSet)
            backend.setOverlayTiming(o.overlayTimingArg);
    }
    if (!o.hookImageArg.isEmpty()) {
        backend.setHookImagePath(o.hookImageArg);
        if (backend.hookImagePath().isEmpty()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
        if (o.hookImageScaleSet)
            backend.setHookImageScale(o.hookImageScale);
        if (o.hookImageYSet)
            backend.setHookImageY(o.hookImageY);
    }
    if (!o.emblemArg.isEmpty()) {
        backend.setEmblemPath(o.emblemArg);
        if (backend.emblemPath().isEmpty()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
        if (o.emblemOpacitySet)
            backend.setEmblemOpacity(o.emblemOpacity);
        if (o.emblemScaleSet)
            backend.setEmblemScale(o.emblemScale);
        if (o.emblemTimingSet)
            backend.setEmblemTiming(o.emblemTimingArg);
    }
    if (!o.subtitleArg.isEmpty()) {
        backend.setSubtitlePath(o.subtitleArg);
        if (backend.subtitlePath().isEmpty()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }
    if (o.hwEncode) backend.setUseHardwareEncode(true);
    if (o.formatSet) backend.setExportFormat(o.formatArg);
    if (o.targetMbSet) backend.setTargetSizeMb(o.targetMb);

    if (o.isolateVocals) {
        backend.setIsolateVocals(true);
        if (!backend.isolateVocals()) {
            if (errorOut) *errorOut = backend.errorText();
            return false;
        }
    }
    return true;
}

int runSkillCmd(const QStringList &args) {
    if (args.size() < 3 || args.at(2) != "install") {
        std::fprintf(stderr, "Usage: dub skill install [--dir DIR] [--json]\n");
        return 1;
    }
    QString customDir;
    bool json = false;
    for (int i = 3; i < args.size(); ++i) {
        if (args.at(i) == "--dir" && i + 1 < args.size())
            customDir = args.at(++i);
        else if (args.at(i) == "--json")
            json = true;
    }

    QString installedPath;
    QString err;
    if (!installBundledSkill(customDir, &installedPath, &err)) {
        std::fprintf(stderr, "%s\n", err.toUtf8().constData());
        return 1;
    }

    if (json) {
        QJsonObject obj;
        obj.insert("skill", "dub");
        obj.insert("path", installedPath);
        std::fprintf(stdout, "%s\n", QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
    } else {
        std::fprintf(stdout, "Installed Dub skill to %s\n", installedPath.toUtf8().constData());
    }
    return 0;
}

int runBatchCmd(const QStringList &args) {
    const ParsedCliOptions o = parseOptions(args, 2);
    if (o.help) {
        printUsage(stdout);
        return 0;
    }
    if (o.positionals.isEmpty()) {
        std::fprintf(stderr, "Usage: dub batch <video1> [video2 ...] --recipe <name> [--out-dir DIR] [--json]\n");
        return 1;
    }

    EditRecipes recipes(o.recipesFile);
    if (!o.recipeName.isEmpty() && recipes.findRecipeId(o.recipeName).isEmpty()) {
        std::fprintf(stderr, "Recipe not found: %s\n", o.recipeName.toUtf8().constData());
        return 1;
    }

    if (!o.outDir.isEmpty())
        QDir().mkpath(o.outDir);

    QJsonArray results;
    bool allOk = true;
    for (const QString &file : o.positionals) {
        Backend backend;
        QString err;
        if (!applyParsedOptionsToBackend(o, file, {}, backend, recipes, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.toUtf8().constData(), err.toUtf8().constData());
            allOk = false;
            continue;
        }

        QString dest = Backend::defaultOutputPath(backend.videoPath(), backend.hasAudio(),
                                                  backend.exportFormat(), backend.targetSizeMb());
        if (!o.outDir.isEmpty())
            dest = QDir(o.outDir).filePath(QFileInfo(dest).fileName());

        if (!backend.exportToSync(dest, &err)) {
            std::fprintf(stderr, "%s: %s\n", file.toUtf8().constData(), err.toUtf8().constData());
            allOk = false;
            continue;
        }

        QJsonObject item;
        item.insert("video", backend.videoPath());
        item.insert("output", backend.outputPath());
        item.insert("duration", backend.effectiveDuration());
        results.append(item);
        if (!o.json)
            std::fprintf(stdout, "%s\n", backend.outputPath().toUtf8().constData());
    }

    if (o.json) {
        QJsonObject root;
        root.insert("recipe", o.recipeName);
        root.insert("count", results.size());
        root.insert("ok", allOk);
        root.insert("outputs", results);
        std::fprintf(stdout, "%s\n", QJsonDocument(root).toJson(QJsonDocument::Compact).constData());
    }
    return allOk ? 0 : 1;
}

int runSingleCmd(const QStringList &args, bool editMode) {
    const ParsedCliOptions o = parseOptions(args, 2);
    if (o.help) {
        printUsage(stdout);
        return 0;
    }
    if (o.positionals.isEmpty() || (!editMode && o.positionals.size() < 2)) {
        printUsage(stderr);
        return 1;
    }

    const QString videoArg = o.positionals.at(0);
    const QString audioArg = (o.positionals.size() >= 2) ? o.positionals.at(1) : QString();

    Backend backend;
    EditRecipes recipes(o.recipesFile);
    QString err;
    if (!applyParsedOptionsToBackend(o, videoArg, audioArg, backend, recipes, &err)) {
        std::fprintf(stderr, "%s\n", err.toUtf8().constData());
        return 1;
    }

    // Frame PNG capture mode
    if (!o.frameTimeArg.isEmpty()) {
        bool okT = false;
        const double ts = Backend::parseTime(o.frameTimeArg, &okT);
        if (!okT) {
            std::fprintf(stderr, "Invalid frame timestamp: %s\n", o.frameTimeArg.toUtf8().constData());
            return 1;
        }
        if (!backend.saveCurrentFrame(ts, o.outArg)) {
            std::fprintf(stderr, "%s\n", backend.errorText().toUtf8().constData());
            return 1;
        }
        if (o.json) {
            QJsonObject obj;
            obj.insert("video", backend.videoPath());
            obj.insert("timestamp", ts);
            obj.insert("output", backend.outputPath());
            std::fprintf(stdout, "%s\n", QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
        } else {
            std::fprintf(stdout, "%s\n", backend.outputPath().toUtf8().constData());
        }
        return 0;
    }

    const QString dest = o.outArg.isEmpty()
        ? Backend::defaultOutputPath(backend.videoPath(), backend.hasAudio(),
                                     backend.exportFormat(), backend.targetSizeMb())
        : o.outArg;

    if (!backend.exportToSync(dest, &err)) {
        std::fprintf(stderr, "%s\n", err.toUtf8().constData());
        return 1;
    }

    if (o.json) {
        QJsonObject obj;
        obj.insert("video", backend.videoPath());
        obj.insert("audio", backend.audioPath());
        obj.insert("audioStart", backend.audioStart());
        obj.insert("duration", backend.effectiveDuration());
        obj.insert("format", backend.exportFormat());
        obj.insert("losslessVideo", backend.losslessVideo());
        obj.insert("hwEncoder", backend.useHardwareEncode() ? backend.hwEncoderName() : QString("libx264"));
        obj.insert("output", backend.outputPath());
        if (!o.recipeName.isEmpty())
            obj.insert("recipe", o.recipeName);
        std::fprintf(stdout, "%s\n", QJsonDocument(obj).toJson(QJsonDocument::Compact).constData());
    } else {
        std::fprintf(stdout, "%s\n", backend.outputPath().toUtf8().constData());
    }
    return 0;
}

} // namespace

bool installBundledSkill(const QString &targetBaseDir, QString *installedPathOut, QString *errorOut) {
    QFile res(":/skill/SKILL.md");
    if (!res.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = "Bundled skill resource (:/skill/SKILL.md) not found.";
        return false;
    }
    const QByteArray data = res.readAll();

    const QString base = targetBaseDir.isEmpty()
        ? (QDir::homePath() + "/.agents/skills")
        : targetBaseDir;
    const QString skillDir = QDir(base).filePath("dub");
    if (!QDir().mkpath(skillDir)) {
        if (errorOut) *errorOut = QString("Could not create skill directory: %1").arg(skillDir);
        return false;
    }

    const QString destPath = QDir(skillDir).filePath("SKILL.md");
    QSaveFile out(destPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QString("Could not write skill file: %1").arg(destPath);
        return false;
    }
    out.write(data);
    if (!out.commit()) {
        if (errorOut) *errorOut = QString("Could not commit skill file: %1").arg(destPath);
        return false;
    }
    if (installedPathOut)
        *installedPathOut = destPath;
    return true;
}

int run(const QStringList &arguments) {
    if (arguments.size() < 2) {
        printUsage(stderr);
        return 1;
    }
    const QString subcmd = arguments.at(1);
    if (subcmd == "swap")
        return runSingleCmd(arguments, false);
    if (subcmd == "edit")
        return runSingleCmd(arguments, true);
    if (subcmd == "batch")
        return runBatchCmd(arguments);
    if (subcmd == "skill")
        return runSkillCmd(arguments);
    if (subcmd == "-h" || subcmd == "--help" || subcmd == "help") {
        printUsage(stdout);
        return 0;
    }
    printUsage(stderr);
    return 1;
}

} // namespace DubCli
