#include "backend.h"
#include "filepicker.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

bool isVideoSuffix(const QString &suffix) {
    static const QStringList exts{"mp4", "mov", "mkv", "webm", "m4v", "avi"};
    return exts.contains(suffix.toLower());
}

bool isImageSuffix(const QString &suffix) {
    static const QStringList exts{"jpg", "jpeg", "png", "webp", "bmp", "tif", "tiff"};
    return exts.contains(suffix.toLower());
}

bool anyClipIsImage(const ExportOptions &opts) {
    for (bool img : opts.clipIsImage) {
        if (img)
            return true;
    }
    if (opts.clipIsImage.isEmpty()) {
        for (const QString &p : opts.clipPaths) {
            if (Backend::isImagePath(p))
                return true;
        }
        if (opts.clipPaths.isEmpty() && Backend::isImagePath(opts.videoPath))
            return true;
    }
    return false;
}

double pairFadeDuration(double durA, double durB, double requestedDur) {
    const double safeA = durA > 0.05 ? durA : 1.0;
    const double safeB = durB > 0.05 ? durB : 1.0;
    const double maxSafe = std::max(0.05, std::min(safeA, safeB) * 0.45);
    return std::min(std::clamp(requestedDur, 0.10, 0.60), maxSafe);
}

QString findToolExecutable(const QString &name) {
    const QString inPath = QStandardPaths::findExecutable(name);
    if (!inPath.isEmpty())
        return inPath;
    // uv tool install places binaries in ~/.local/bin even if a GUI session's PATH omits it.
    const QString localBin = QDir::homePath() + "/.local/bin/" + name;
    const QFileInfo fi(localBin);
    if (fi.exists() && fi.isExecutable())
        return fi.absoluteFilePath();
    return {};
}

struct SpeedSegment {
    double start = 0.0;
    double end = 0.0;
    double speed = 1.0;
};

double computePreSpeedDuration(const ExportOptions &opts) {
    const double trimDur = Backend::computeTrimmedDuration(opts);
    if (trimDur <= 0.0)
        return 0.0;
    if (opts.removeSilence && !opts.keptSegments.isEmpty()) {
        double kept = 0.0;
        for (const TimeRange &r : opts.keptSegments) {
            const double s = std::clamp(r.start, 0.0, trimDur);
            const double e = std::clamp(r.end, s, trimDur);
            kept += std::max(0.0, e - s);
        }
        if (kept > 0.05)
            return kept;
    }
    return trimDur;
}

QList<SpeedSegment> buildSpeedSegments(const ExportOptions &opts) {
    QList<SpeedSegment> segs;
    const double baseDur = computePreSpeedDuration(opts);
    if (!opts.speedRampEnabled || baseDur <= 0.2)
        return segs;

    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
    const double rSpeed = std::clamp(opts.rampSpeed, 0.25, 0.75);
    const double rStart = std::clamp(opts.rampStart, 0.0, baseDur);
    const double rEnd = std::clamp(opts.rampEnd, rStart, baseDur);
    if (rEnd - rStart <= 0.05)
        return segs;

    if (rStart > 0.05)
        segs.append({0.0, rStart, baseSpeed});
    segs.append({rStart, rEnd, rSpeed});
    if (baseDur - rEnd > 0.05)
        segs.append({rEnd, baseDur, baseSpeed});
    return segs;
}

bool parseAspectRatio(const QString &ratio, double *numOut, double *denOut) {
    if (ratio == "9:16") {
        *numOut = 9.0; *denOut = 16.0; return true;
    }
    if (ratio == "3:4") {
        *numOut = 3.0; *denOut = 4.0; return true;
    }
    if (ratio == "4:5") {
        *numOut = 4.0; *denOut = 5.0; return true;
    }
    if (ratio == "1:1") {
        *numOut = 1.0; *denOut = 1.0; return true;
    }
    if (ratio == "16:9") {
        *numOut = 16.0; *denOut = 9.0; return true;
    }
    return false;
}

int makeEven(int v, int minimum = 2) {
    int e = v - (v % 2);
    return std::max(minimum, e);
}

QString buildEffectLayerFilter(const QString &effect, double rawIntensity, int boxW, int boxH) {
    const double t = std::clamp(rawIntensity, 0.1, 1.0);
    const int minDim = (boxW > 0 && boxH > 0) ? std::min(boxW, boxH) : 1080;

    if (effect == "blur") {
        if (minDim < 2)
            return QString("eq=brightness=0.0");
        const double maxSigma = std::max(0.6, minDim * 0.45);
        const double sigma = std::clamp(1.2 + t * 18.0, 0.6, maxSigma);
        return QString("gblur=sigma=%1").arg(sigma, 0, 'f', 2);
    }
    if (effect == "pixel") {
        if (minDim < 2)
            return QString("eq=brightness=0.0");
        const int block = std::clamp(static_cast<int>(std::lround(4 + t * 24)), 2, std::max(2, minDim));
        return QString("pixelize=w=%1:h=%1").arg(block);
    }
    if (effect == "glitch") {
        const int px = std::max(2, static_cast<int>(std::lround(2 + t * 10)));
        const int strength = std::max(4, static_cast<int>(std::lround(4 + t * 16)));
        return QString("rgbashift=rh=%1:bh=-%1:rv=%2,noise=alls=%3:allf=t")
            .arg(px).arg(std::max(1, px / 3)).arg(strength);
    }
    if (effect == "vhs") {
        const int px = std::max(2, static_cast<int>(std::lround(1 + t * 5)));
        const int grain = std::max(6, static_cast<int>(std::lround(6 + t * 18)));
        return QString("rgbashift=rh=%1:bh=-%1,noise=alls=%2:allf=t+u,eq=saturation=%3:contrast=%4")
            .arg(px).arg(grain)
            .arg(1.0 - t * 0.25, 0, 'f', 2)
            .arg(1.0 + t * 0.12, 0, 'f', 2);
    }
    if (effect == "bw") {
        return QString("hue=s=%1,eq=contrast=%2")
            .arg(std::max(0.0, 1.0 - t), 0, 'f', 2)
            .arg(1.0 + t * 0.16, 0, 'f', 2);
    }
    if (effect == "warm") {
        return QString("colorbalance=rs=%1:gs=%2:bs=-%1,eq=saturation=%3")
            .arg(t * 0.18, 0, 'f', 3)
            .arg(t * 0.06, 0, 'f', 3)
            .arg(1.0 + t * 0.20, 0, 'f', 2);
    }
    if (effect == "cyberpunk") {
        return QString("colorbalance=rs=%1:gs=-%2:bs=%3,eq=contrast=%4:saturation=%5")
            .arg(t * 0.16, 0, 'f', 3)
            .arg(t * 0.08, 0, 'f', 3)
            .arg(t * 0.20, 0, 'f', 3)
            .arg(1.0 + t * 0.22, 0, 'f', 2)
            .arg(1.0 + t * 0.40, 0, 'f', 2);
    }
    if (effect == "sepia") {
        return QString("colorchannelmixer=%1:%2:%3:0:%4:%5:%6:0:%7:%8:%9:0")
            .arg(1.0 - t * 0.607, 0, 'f', 3).arg(t * 0.769, 0, 'f', 3).arg(t * 0.189, 0, 'f', 3)
            .arg(t * 0.349, 0, 'f', 3).arg(1.0 - t * 0.314, 0, 'f', 3).arg(t * 0.168, 0, 'f', 3)
            .arg(t * 0.272, 0, 'f', 3).arg(t * 0.534, 0, 'f', 3).arg(1.0 - t * 0.869, 0, 'f', 3);
    }
    if (effect == "negative") {
        return QString("negate");
    }
    if (effect == "sketch") {
        if (minDim < 5)
            return QString("negate");
        return QString("edgedetect=mode=colormix:high=%1:low=%2")
            .arg(std::clamp(0.28 - t * 0.14, 0.08, 0.30), 0, 'f', 2)
            .arg(std::clamp(0.12 - t * 0.06, 0.03, 0.14), 0, 'f', 2);
    }
    if (effect == "vivid") {
        return QString("eq=saturation=%1:contrast=%2")
            .arg(1.0 + t * 0.65, 0, 'f', 2)
            .arg(1.0 + t * 0.18, 0, 'f', 2);
    }
    if (effect == "brighten") {
        return QString("eq=brightness=%1:gamma=%2")
            .arg(t * 0.26, 0, 'f', 3)
            .arg(1.0 + t * 0.30, 0, 'f', 2);
    }
    if (effect == "darken") {
        return QString("eq=brightness=-%1:contrast=%2")
            .arg(t * 0.30, 0, 'f', 3)
            .arg(1.0 + t * 0.12, 0, 'f', 2);
    }
    if (effect == "grain") {
        const int strength = std::max(4, static_cast<int>(std::lround(t * 32.0)));
        return QString("noise=alls=%1:allf=t+u").arg(strength);
    }
    if (effect == "chroma") {
        const int px = std::max(2, static_cast<int>(std::lround(1 + t * 11)));
        return QString("rgbashift=rh=%1:bh=-%1").arg(px);
    }
    if (effect == "bloom") {
        if (minDim < 2)
            return QString("eq=brightness=%1").arg(t * 0.18, 0, 'f', 3);
        const double sigma = std::clamp(1.0 + t * 6.0, 0.6, std::max(0.6, minDim * 0.35));
        return QString("gblur=sigma=%1,eq=brightness=%2:saturation=%3")
            .arg(sigma, 0, 'f', 2)
            .arg(t * 0.12, 0, 'f', 3)
            .arg(1.0 + t * 0.15, 0, 'f', 2);
    }
    return QString("gblur=sigma=8");
}

QString colorPresetFilter(const QString &preset) {
    if (preset == "phonk")
        return "unsharp=7:7:1.35:5:5:0.0,eq=contrast=1.24:brightness=-0.03:saturation=0.92:gamma=0.92,colorbalance=rs=-0.03:gs=-0.01:bs=0.04:rh=0.04:gh=0.02:bh=-0.02";
    if (preset == "warm")
        return "colorbalance=rs=0.06:gs=0.02:bs=-0.06:rm=0.04:bm=-0.04,eq=saturation=1.10:contrast=1.03";
    if (preset == "moody")
        return "colorbalance=rs=-0.04:gs=-0.02:bs=0.06:rm=-0.03:bm=0.05,eq=contrast=1.12:brightness=-0.04:saturation=0.82";
    if (preset == "vivid")
        return "eq=saturation=1.32:contrast=1.08:brightness=0.02";
    if (preset == "crisp")
        return "eq=contrast=1.10:saturation=1.05:gamma=0.96,unsharp=3:3:0.5:3:3:0.0";
    if (preset == "bw")
        return "hue=s=0,eq=contrast=1.14";
    if (preset == "teal_orange")
        return "colorbalance=rs=-0.08:gs=0.02:bs=0.10:rh=0.12:gh=0.04:bh=-0.10,eq=contrast=1.10:saturation=1.14";
    if (preset == "vintage")
        return "curves=r='0/0.06 0.5/0.54 1/0.95':g='0/0.04 0.5/0.50 1/0.92':b='0/0.10 0.5/0.46 1/0.84',eq=saturation=0.78:contrast=0.96";
    if (preset == "cyberpunk")
        return "colorbalance=rs=0.12:gs=-0.06:bs=0.16:rh=0.08:gh=-0.04:bh=0.14,eq=contrast=1.20:saturation=1.35";
    if (preset == "noir")
        return "hue=s=0,curves=all='0/0 0.25/0.12 0.75/0.86 1/1',eq=contrast=1.22";
    if (preset == "sepia")
        return "colorchannelmixer=.393:.769:.189:0:.349:.686:.168:0:.272:.534:.131";
    if (preset == "pastel")
        return "curves=all='0/0.08 0.5/0.56 1/0.96',eq=saturation=0.82:contrast=0.92:brightness=0.03";
    if (preset == "golden")
        return "colorbalance=rs=0.14:gs=0.06:bs=-0.12:rm=0.10:gm=0.04:bm=-0.08,eq=saturation=1.18:contrast=1.06:brightness=0.02";
    return {};
}

QString customColorFilter(const ExportOptions &opts) {
    QStringList filters;
    const double b = std::clamp(opts.colorBrightness, -0.5, 0.5);
    const double c = std::clamp(opts.colorContrast, -0.5, 0.5);
    const double s = std::clamp(opts.colorSaturation, -1.0, 1.0);
    const double w = std::clamp(opts.colorWarmth, -1.0, 1.0);
    const double g = std::clamp(opts.colorGamma, -0.5, 0.5);
    const double sh = std::clamp(opts.sharpenAmount, -1.0, 1.0);

    if (std::abs(b) > 0.005 || std::abs(c) > 0.005 || std::abs(s) > 0.005 || std::abs(g) > 0.005) {
        QStringList eqParts;
        if (std::abs(b) > 0.005)
            eqParts << QString("brightness=%1").arg(b, 0, 'f', 3);
        if (std::abs(c) > 0.005)
            eqParts << QString("contrast=%1").arg(1.0 + c, 0, 'f', 3);
        if (std::abs(s) > 0.005)
            eqParts << QString("saturation=%1").arg(1.0 + s, 0, 'f', 3);
        if (std::abs(g) > 0.005)
            eqParts << QString("gamma=%1").arg(1.0 + g, 0, 'f', 3);
        filters << ("eq=" + eqParts.join(':'));
    }

    if (std::abs(w) > 0.005) {
        filters << QString("colorbalance=rs=%1:gs=%2:bs=%3:rm=%4:bm=%5")
                       .arg(w * 0.18, 0, 'f', 3)
                       .arg(w * 0.04, 0, 'f', 3)
                       .arg(-w * 0.18, 0, 'f', 3)
                       .arg(w * 0.14, 0, 'f', 3)
                       .arg(-w * 0.14, 0, 'f', 3);
    }

    if (sh > 0.01) {
        filters << QString("unsharp=5:5:%1:5:5:0.0").arg(sh * 1.5, 0, 'f', 2);
    } else if (sh < -0.01) {
        filters << QString("gblur=sigma=%1").arg(std::abs(sh) * 5.0, 0, 'f', 2);
    }

    return filters.join(',');
}

bool hasCustomColorAdjustments(const ExportOptions &opts) {
    return std::abs(opts.colorBrightness) > 0.005 ||
           std::abs(opts.colorContrast) > 0.005 ||
           std::abs(opts.colorSaturation) > 0.005 ||
           std::abs(opts.colorWarmth) > 0.005 ||
           std::abs(opts.colorGamma) > 0.005 ||
           std::abs(opts.sharpenAmount) > 0.01 ||
           !opts.lutPath.trimmed().isEmpty();
}

void resolvePhotoCanvasSize(const ExportOptions &opts, int *outW, int *outH) {
    int baseW = makeEven(opts.videoWidth > 0 ? opts.videoWidth : 1280);
    int baseH = makeEven(opts.videoHeight > 0 ? opts.videoHeight : 720);
    Backend::computePhotoCanvasSize(baseW, baseH, &baseW, &baseH);

    double arNum = 0.0, arDen = 0.0;
    if (opts.reframeMode != "blur" && parseAspectRatio(opts.aspectRatio, &arNum, &arDen)) {
        const double targetAR = arNum / arDen;
        const double curAR = static_cast<double>(baseW) / static_cast<double>(baseH);
        if (std::abs(curAR - targetAR) > 0.015) {
            const int maxSide = std::max(baseW, baseH);
            if (targetAR < 1.0) {
                int h = std::clamp(makeEven(std::max(maxSide, static_cast<int>(std::lround(baseW / targetAR)))), 720, 1920);
                int w = makeEven(static_cast<int>(std::lround(h * targetAR)));
                if (w > 1080) {
                    w = 1080;
                    h = makeEven(static_cast<int>(std::lround(1080.0 / targetAR)));
                }
                baseW = w;
                baseH = h;
            } else if (targetAR > 1.0) {
                int w = std::clamp(makeEven(std::max(maxSide, static_cast<int>(std::lround(baseH * targetAR)))), 1280, 1920);
                int h = makeEven(static_cast<int>(std::lround(w / targetAR)));
                if (h > 1080) {
                    h = 1080;
                    w = makeEven(static_cast<int>(std::lround(1080.0 * targetAR)));
                }
                baseW = w;
                baseH = h;
            } else {
                const int side = std::clamp(makeEven(maxSide), 720, 1080);
                baseW = side;
                baseH = side;
            }
        }
    }
    if (outW) *outW = makeEven(baseW);
    if (outH) *outH = makeEven(baseH);
}

void computeWorkingFrameSize(const ExportOptions &opts, int *outW, int *outH) {
    const int rot = ((opts.rotateDegrees % 360) + 360) % 360;
    int w = (rot == 90 || rot == 270) ? opts.videoHeight : opts.videoWidth;
    int h = (rot == 90 || rot == 270) ? opts.videoWidth : opts.videoHeight;
    if (w <= 0 || h <= 0) {
        w = 1280;
        h = 720;
    }

    double arNum = 0.0, arDen = 0.0;
    const bool photoDirectAspect = anyClipIsImage(opts) && opts.reframeMode != "blur" &&
                                   parseAspectRatio(opts.aspectRatio, &arNum, &arDen);
    if (photoDirectAspect) {
        resolvePhotoCanvasSize(opts, &w, &h);
        if (rot == 90 || rot == 270)
            std::swap(w, h);
    } else if (parseAspectRatio(opts.aspectRatio, &arNum, &arDen)) {
        const double targetAR = arNum / arDen;
        const double srcAR = static_cast<double>(w) / static_cast<double>(h);
        if (opts.reframeMode == "blur") {
            if (srcAR > targetAR) {
                w = makeEven(w);
                h = makeEven(static_cast<int>(std::lround(w / targetAR)));
            } else {
                h = makeEven(h);
                w = makeEven(static_cast<int>(std::lround(h * targetAR)));
            }
        } else {
            if (srcAR > targetAR) {
                h = makeEven(h);
                w = std::min(w, makeEven(static_cast<int>(std::lround(h * targetAR))));
            } else {
                w = makeEven(w);
                h = std::min(h, makeEven(static_cast<int>(std::lround(w / targetAR))));
            }
        }
    }

    if (opts.enhanceVideo) {
        if (h > w && w < 1080) {
            h = makeEven(static_cast<int>(std::lround(static_cast<double>(h) * 1080.0 / w)));
            w = 1080;
        } else if (w >= h && h < 1080) {
            w = makeEven(static_cast<int>(std::lround(static_cast<double>(w) * 1080.0 / h)));
            h = 1080;
        }
    }

    *outW = makeEven(w);
    *outH = makeEven(h);
}

QStringList buildAudioEffectFilters(const ExportOptions &opts) {
    QStringList af;
    if (opts.audioPitch != 0) {
        const int st = std::clamp(opts.audioPitch, -6, 6);
        const double ratio = std::pow(2.0, static_cast<double>(st) / 12.0);
        af << QString("rubberband=pitch=%1").arg(ratio, 0, 'f', 5);
    }
    if (std::abs(opts.audioBass) > 0.1)
        af << QString("bass=g=%1:f=100:w=0.6").arg(std::clamp(opts.audioBass, -10.0, 10.0), 0, 'f', 1);
    if (std::abs(opts.audioTreble) > 0.1)
        af << QString("treble=g=%1:f=3500:w=0.6").arg(std::clamp(opts.audioTreble, -10.0, 10.0), 0, 'f', 1);

    if (opts.audioEffect == "reverb")
        af << "aecho=0.8:0.88:45|90:0.28|0.18";
    else if (opts.audioEffect == "hall")
        af << "aecho=0.8:0.9:80|160|240:0.42|0.30|0.20";
    else if (opts.audioEffect == "slowed_reverb")
        af << "aecho=0.8:0.9:65|130:0.42|0.28" << "lowpass=f=6500" << "bass=g=3:f=100";
    else if (opts.audioEffect == "lofi")
        af << "highpass=f=220" << "lowpass=f=3800" << "acompressor=threshold=-16dB:ratio=4";
    else if (opts.audioEffect == "telephone")
        af << "highpass=f=450" << "lowpass=f=2800" << "acompressor=threshold=-18dB:ratio=6";
    else if (opts.audioEffect == "bass_boost")
        af << "bass=g=7:f=95:w=0.6";
    else if (opts.audioEffect == "wide")
        af << "extrastereo=m=1.8";
    else if (opts.audioEffect == "underwater")
        af << "lowpass=f=650" << "aecho=0.8:0.85:50:0.3";
    else if (opts.audioEffect == "robot")
        af << "flanger=delay=4:depth=3:regen=40:speed=1.5";

    return af;
}

struct CachedCapabilities {
    bool vidstab = false;
    QString hwEncoder;
    QString vaapiDevice;
};

QHash<QString, CachedCapabilities> &capabilityCache() {
    static QHash<QString, CachedCapabilities> cache;
    return cache;
}

QString findVaapiRenderDevice() {
    if (QFileInfo::exists("/dev/dri/renderD128"))
        return "/dev/dri/renderD128";
    QDir dri("/dev/dri");
    if (!dri.exists())
        return {};
    const QStringList entries = dri.entryList({"renderD*"}, QDir::System | QDir::Readable, QDir::Name);
    if (!entries.isEmpty())
        return "/dev/dri/" + entries.first();
    return {};
}

bool testEncoderLaunch(const QString &ffmpegBin, const QStringList &extraArgs) {
    QProcess proc;
    QStringList args{"-hide_banner", "-v", "error", "-y"};
    args << extraArgs;
    args << "-f" << "null" << "-";
    proc.start(ffmpegBin, args);
    return proc.waitForFinished(4000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

struct ResolvedSfxEvent {
    QString type;
    double timestamp = 0.0;
    double volume = 0.75;
    QString customPath;
};

QString buildSynthesizedSfxSource(const QString &type) {
    if (type == "whoosh") {
        return "anoisesrc=c=pink:r=44100:d=0.35,bandpass=f=900:w=1200,"
               "afade=t=in:st=0:d=0.14,afade=t=out:st=0.14:d=0.21,volume=1.4";
    }
    if (type == "bass_drop") {
        return "aevalsrc='0.9*sin(2*PI*(38*t+92*0.14*(1-exp(-t/0.14))))*exp(-t*6.5)':s=44100:d=0.45";
    }
    if (type == "flash_pop") {
        return "aevalsrc='0.7*sin(2*PI*(1200*t-3000*t*t))*exp(-t*28)+0.35*sin(2*PI*2400*t)*exp(-t*40)':s=44100:d=0.18";
    }
    if (type == "shutter") {
        return "anoisesrc=c=white:r=44100:d=0.12,highpass=f=1400,lowpass=f=6500,"
               "volume='if(lt(t,0.025),exp(-t*120),if(between(t,0.045,0.085),0.85*exp(-(t-0.045)*110),0))':eval=frame";
    }
    if (type == "riser") {
        return "anoisesrc=c=pink:r=44100:d=0.55,bandpass=f=1600:w=1800,"
               "afade=t=in:st=0:d=0.48:curve=exp,afade=t=out:st=0.48:d=0.07,volume=1.3";
    }
    return {};
}

QList<ResolvedSfxEvent> collectSfxEvents(const ExportOptions &opts, double finalDur) {
    QList<ResolvedSfxEvent> events;
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double maxDur = finalDur > 0.1 ? finalDur : std::max(1.0, opts.videoDuration);

    if (opts.transitionSfx != "none" && !opts.transitionSfx.isEmpty() &&
        opts.sfxVolume > 0.005 && opts.clipPaths.size() >= 2) {
        const bool customOk = (opts.transitionSfx != "custom") || !opts.transitionSfxPath.trimmed().isEmpty();
        if (customOk) {
            const QList<double> cuts = Backend::computeTransitionTimestamps(opts);
            const int cap = std::min(static_cast<int>(cuts.size()), 60);
            for (int i = 0; i < cap; ++i) {
                double relT = cuts.at(i) - trimStart;
                if (relT < -0.05 || relT > maxDur - 0.02)
                    continue;
                if (opts.transitionSfx == "riser")
                    relT = std::max(0.0, relT - 0.45);
                else if (opts.transitionSfx == "whoosh")
                    relT = std::max(0.0, relT - 0.12);
                else
                    relT = std::max(0.0, relT);
                events.append({opts.transitionSfx, relT, std::clamp(opts.sfxVolume, 0.0, 1.0),
                               opts.transitionSfxPath.trimmed()});
            }
        }
    }

    for (const SfxHit &hit : opts.sfxHits) {
        if (hit.volume <= 0.005 || hit.type == "none" || hit.type.isEmpty())
            continue;
        if (hit.type == "custom" && hit.customPath.trimmed().isEmpty())
            continue;
        const double relT = hit.timestamp - trimStart;
        if (relT < -0.05 || relT > maxDur - 0.02)
            continue;
        events.append({hit.type, std::max(0.0, relT), std::clamp(hit.volume, 0.0, 1.0),
                       hit.customPath.trimmed()});
    }
    return events;
}

QHash<QString, int> appendCustomSfxInputs(QStringList &args, const QList<ResolvedSfxEvent> &events,
                                          int *nextInputIdx) {
    QHash<QString, int> pathToIdx;
    for (const ResolvedSfxEvent &ev : events) {
        if (ev.type == "custom" && !ev.customPath.isEmpty() && !pathToIdx.contains(ev.customPath)) {
            args << "-i" << ev.customPath;
            pathToIdx.insert(ev.customPath, (*nextInputIdx)++);
        }
    }
    return pathToIdx;
}

void appendSfxMixGraph(QStringList &fcParts, const QList<ResolvedSfxEvent> &events,
                       const QHash<QString, int> &customInputMap,
                       const QString &baseAudioLabel, const QString &outLabel,
                       double finalDur) {
    if (events.isEmpty())
        return;

    // Count how many times each custom SFX input is referenced so we can asplit it cleanly.
    QHash<int, int> customUseCount;
    for (const ResolvedSfxEvent &ev : events) {
        if (ev.type == "custom" && customInputMap.contains(ev.customPath))
            customUseCount[customInputMap.value(ev.customPath)] += 1;
    }

    for (auto it = customUseCount.cbegin(); it != customUseCount.cend(); ++it) {
        if (it.value() > 1) {
            QStringList splitLabels;
            for (int k = 0; k < it.value(); ++k)
                splitLabels << QString("[csfx_%1_%2]").arg(it.key()).arg(k);
            fcParts << QString("[%1:a:0]asplit=%2%3").arg(it.key()).arg(it.value()).arg(splitLabels.join(""));
        }
    }

    QHash<int, int> customCursor;
    QStringList sfxLabels;
    for (int i = 0; i < events.size(); ++i) {
        const ResolvedSfxEvent &ev = events.at(i);
        const QString lbl = QString("[sfx_ev_%1]").arg(i);
        const int delayMs = std::max(0, static_cast<int>(std::lround(ev.timestamp * 1000.0)));
        QStringList tail;
        tail << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
        tail << QString("volume=%1").arg(ev.volume, 0, 'f', 3);
        if (delayMs > 0)
            tail << QString("adelay=%1:all=1").arg(delayMs);

        if (ev.type == "custom" && customInputMap.contains(ev.customPath)) {
            const int inIdx = customInputMap.value(ev.customPath);
            const QString srcLbl = (customUseCount.value(inIdx) > 1)
                ? QString("[csfx_%1_%2]").arg(inIdx).arg(customCursor[inIdx]++)
                : QString("[%1:a:0]").arg(inIdx);
            fcParts << QString("%1atrim=duration=2.0,asetpts=PTS-STARTPTS,%2%3")
                           .arg(srcLbl, tail.join(','), lbl);
            sfxLabels << lbl;
        } else {
            const QString synth = buildSynthesizedSfxSource(ev.type);
            if (!synth.isEmpty()) {
                fcParts << QString("%1,%2%3").arg(synth, tail.join(','), lbl);
                sfxLabels << lbl;
            }
        }
    }

    if (sfxLabels.isEmpty()) {
        if (!baseAudioLabel.isEmpty() && baseAudioLabel != outLabel)
            fcParts << QString("%1anull%2").arg(baseAudioLabel, outLabel);
        return;
    }

    QString baseLbl = baseAudioLabel;
    if (baseLbl.isEmpty()) {
        const double safeDur = std::max(0.2, finalDur);
        fcParts << QString("anullsrc=r=44100:cl=stereo,atrim=duration=%1,asetpts=PTS-STARTPTS[sfx_base]")
                       .arg(safeDur, 0, 'f', 3);
        baseLbl = "[sfx_base]";
    }

    fcParts << QString("%1%2amix=inputs=%3:duration=first:dropout_transition=0:normalize=0%4")
                   .arg(baseLbl, sfxLabels.join(""))
                   .arg(1 + sfxLabels.size())
                   .arg(outLabel);
}

bool photoClipUsesZoompan(const QString &photoMotion, double dur, bool isHookShot) {
    const QString mot = photoMotion.trimmed();
    if (mot.isEmpty() || mot == "none")
        return false;
    // Ultra-fast strobe/quarter-beat photos (<= 0.18s) stay crisp and fast without zoompan overhead.
    if (!isHookShot && dur <= 0.18)
        return false;
    return true;
}

QString buildPhotoClipFilter(int clipIndex, double dur, int targetW, int targetH,
                             const QString &photoMotion, const QString &outLabel,
                             bool isHookShot = false, double reframeOffset = 0.0) {
    const double off = std::clamp(reframeOffset, -1.0, 1.0);
    const double xFrac = (off + 1.0) * 0.5;
    // Upper-third vertical bias (0.25 at neutral offset) keeps heads/faces framed when cropping mixed photos.
    const double yFrac = (off >= 0.0) ? (0.25 + 0.75 * off) : (0.25 * (1.0 + off));
    const QString scaleCrop = QString("[%1:v:0]scale=%2:%3:force_original_aspect_ratio=increase:flags=lanczos,"
                                      "crop=%2:%3:(iw-ow)*%4:(ih-oh)*%5,setsar=1")
                                  .arg(clipIndex).arg(targetW).arg(targetH)
                                  .arg(xFrac, 0, 'f', 3).arg(yFrac, 0, 'f', 3);
    const QString mot = photoMotion.trimmed();
    if (!photoClipUsesZoompan(mot, dur, isHookShot)) {
        return QString("%1,fps=30,settb=AVTB,format=yuv420p%2").arg(scaleCrop, outLabel);
    }

    const int frames = std::max(2, static_cast<int>(std::lround(std::max(0.08, dur) * 30.0)));
    const int denom = std::max(1, frames - 1);
    // Smoothstep cubic easing p*p*(3-2*p) gives organic ease-in/out on still photos.
    const QString prog = QString("min(on/%1,1)").arg(denom);
    const QString ease = QString("(%1*%1*(3-2*%1))").arg(prog);
    QString zp;
    if (isHookShot) {
        // Hook buildup shot: steady atmospheric slow push-in right up to the beat drop.
        zp = QString("zoompan=z='1.0+0.09*%1':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                 .arg(ease).arg(frames).arg(targetW).arg(targetH);
    } else if (mot == "ken_burns") {
        if (clipIndex % 2 == 0) {
            zp = QString("zoompan=z='1.0+0.14*%1':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                     .arg(ease).arg(frames).arg(targetW).arg(targetH);
        } else {
            zp = QString("zoompan=z='1.14-0.14*%1':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                     .arg(ease).arg(frames).arg(targetW).arg(targetH);
        }
    } else if (mot == "zoom_punch") {
        const double punchFrames = std::max(2.0, frames * 0.35);
        zp = QString("zoompan=z='1.04+0.18*pow(max(0,1-on/%1),2)':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                 .arg(punchFrames, 0, 'f', 2).arg(frames).arg(targetW).arg(targetH);
    } else if (mot == "alternating_pan") {
        if (clipIndex % 2 == 0) {
            zp = QString("zoompan=z='1.14':x='(iw-iw/zoom)*%1':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                     .arg(ease).arg(frames).arg(targetW).arg(targetH);
        } else {
            zp = QString("zoompan=z='1.14':x='(iw-iw/zoom)*(1-%1)':y='(ih-ih/zoom)/2':d=%2:s=%3x%4:fps=30")
                     .arg(ease).arg(frames).arg(targetW).arg(targetH);
        }
    } else {
        return QString("%1,fps=30,settb=AVTB,format=yuv420p%2").arg(scaleCrop, outLabel);
    }
    return QString("%1,%2,settb=AVTB,format=yuv420p%3").arg(scaleCrop, zp, outLabel);
}

void appendClipInputs(QStringList &args, const ExportOptions &opts, int *nextInputIdx) {
    const QStringList paths = opts.clipPaths.isEmpty() ? QStringList{opts.videoPath} : opts.clipPaths;
    for (int i = 0; i < paths.size(); ++i) {
        const QString &cp = paths.at(i);
        const bool isImg = (i < opts.clipIsImage.size())
            ? opts.clipIsImage.at(i)
            : Backend::isImagePath(cp);
        const double dur = (i < opts.clipDurations.size() && opts.clipDurations.at(i) > 0.05)
            ? opts.clipDurations.at(i)
            : (opts.videoDuration > 0.05 ? opts.videoDuration : 1.5);
        const bool useZoompan = photoClipUsesZoompan(opts.photoMotion, dur, opts.hookEnabled && i == 0);
        if (isImg && !useZoompan) {
            args << "-loop" << "1" << "-framerate" << "30"
                 << "-t" << QString::number(dur, 'f', 3) << "-i" << cp;
        } else {
            args << "-i" << cp;
        }
        if (nextInputIdx)
            (*nextInputIdx)++;
    }
}

// Builds multi-clip / photo-montage video (+ optional audio) stitch preamble filtergraph segments.
// Populates vOutLabel and (if includeAudio) aOutLabel.
QStringList buildMultiClipPreamble(const ExportOptions &opts, bool includeAudio,
                                   QString *vOutLabel, QString *aOutLabel) {
    QStringList segs;
    const QStringList paths = opts.clipPaths.isEmpty() ? QStringList{opts.videoPath} : opts.clipPaths;
    const int n = paths.size();
    const bool hasPhoto = anyClipIsImage(opts);
    int targetW = makeEven(opts.videoWidth > 0 ? opts.videoWidth : 1280);
    int targetH = makeEven(opts.videoHeight > 0 ? opts.videoHeight : 720);
    if (hasPhoto)
        resolvePhotoCanvasSize(opts, &targetW, &targetH);

    const QString xfadeName = Backend::xfadeNameForTransition(opts.clipTransition);
    const bool useXfade = (n >= 2 && !xfadeName.isEmpty());

    QStringList vIns;
    QStringList aIns;
    QList<double> effDurs;
    effDurs.reserve(n);
    for (int i = 0; i < n; ++i) {
        const QString cv = QString("[cv%1]").arg(i);
        const bool isImg = (i < opts.clipIsImage.size())
            ? opts.clipIsImage.at(i)
            : Backend::isImagePath(paths.at(i));
        const double dur = (i < opts.clipDurations.size() && opts.clipDurations.at(i) > 0.05)
            ? opts.clipDurations.at(i)
            : (opts.videoDuration > 0.05 ? opts.videoDuration : 1.5);
        effDurs.append(dur);

        if (isImg) {
            segs << buildPhotoClipFilter(i, dur, targetW, targetH, opts.photoMotion, cv,
                                         opts.hookEnabled && i == 0, opts.reframeOffset);
        } else if (hasPhoto) {
            segs << QString("[%1:v:0]scale=%2:%3:force_original_aspect_ratio=increase:flags=lanczos,"
                            "crop=%2:%3,setsar=1,fps=30,settb=AVTB,format=yuv420p%4")
                        .arg(i).arg(targetW).arg(targetH).arg(cv);
        } else {
            segs << QString("[%1:v:0]scale=%2:%3:force_original_aspect_ratio=decrease,"
                            "pad=%2:%3:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=30,settb=AVTB,format=yuv420p%4")
                        .arg(i).arg(targetW).arg(targetH).arg(cv);
        }
        vIns << cv;

        if (includeAudio) {
            const QString ca = QString("[ca%1]").arg(i);
            const bool hasA = !isImg && ((i < opts.clipHasAudio.size()) ? opts.clipHasAudio.at(i) : opts.videoHasAudio);
            if (hasA) {
                segs << QString("[%1:a:0]aresample=44100,aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo%2")
                            .arg(i).arg(ca);
            } else {
                segs << QString("anullsrc=r=44100:cl=stereo,atrim=duration=%1,asetpts=PTS-STARTPTS%2")
                            .arg(dur, 0, 'f', 3).arg(ca);
            }
            aIns << ca;
        }
    }

    QString vCur;
    QString aCur;
    if (n == 1) {
        vCur = vIns.at(0);
        if (includeAudio)
            aCur = aIns.at(0);
    } else if (useXfade) {
        double runningDur = effDurs.at(0);
        vCur = vIns.at(0);
        for (int i = 1; i < n; ++i) {
            const double fadeD = pairFadeDuration(effDurs.at(i - 1), effDurs.at(i), opts.transitionDuration);
            const double offset = std::max(0.0, runningDur - fadeD);
            const QString nextV = (i == n - 1) ? QString("[vjoined]") : QString("[vx%1]").arg(i);
            segs << QString("%1%2xfade=transition=%3:duration=%4:offset=%5%6")
                        .arg(vCur, vIns.at(i), xfadeName)
                        .arg(fadeD, 0, 'f', 3)
                        .arg(offset, 0, 'f', 3)
                        .arg(nextV);
            vCur = nextV;
            runningDur = offset + effDurs.at(i);
        }

        if (includeAudio) {
            aCur = aIns.at(0);
            for (int i = 1; i < n; ++i) {
                const double fadeD = pairFadeDuration(effDurs.at(i - 1), effDurs.at(i), opts.transitionDuration);
                const QString nextA = (i == n - 1) ? QString("[ajoined]") : QString("[ax%1]").arg(i);
                segs << QString("%1%2acrossfade=d=%3:c1=tri:c2=tri%4")
                            .arg(aCur, aIns.at(i))
                            .arg(fadeD, 0, 'f', 3)
                            .arg(nextA);
                aCur = nextA;
            }
        }
    } else {
        segs << QString("%1concat=n=%2:v=1:a=0[vjoined]").arg(vIns.join("")).arg(n);
        vCur = "[vjoined]";
        if (includeAudio) {
            segs << QString("%1concat=n=%2:v=0:a=1,aresample=44100[ajoined]").arg(aIns.join("")).arg(n);
            aCur = "[ajoined]";
        }
    }

    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    if (trimmed) {
        const double ts = std::max(0.0, opts.videoTrimStart);
        const double te = (opts.videoTrimEnd > ts) ? std::min(opts.videoDuration, opts.videoTrimEnd) : opts.videoDuration;
        segs << QString("%1trim=start=%2:end=%3,setpts=PTS-STARTPTS[vtrimmed]")
                    .arg(vCur).arg(ts, 0, 'f', 3).arg(te, 0, 'f', 3);
        vCur = "[vtrimmed]";
        if (includeAudio) {
            segs << QString("%1atrim=start=%2:end=%3,asetpts=PTS-STARTPTS[atrimmed]")
                        .arg(aCur).arg(ts, 0, 'f', 3).arg(te, 0, 'f', 3);
            aCur = "[atrimmed]";
        }
    }

    if (vOutLabel) *vOutLabel = vCur;
    if (aOutLabel) *aOutLabel = aCur;
    return segs;
}

// Reusable original-audio filtergraph builder shared across MP4, Audio-only, and Preview renders.
QStringList buildOrigAudioGraphImpl(const ExportOptions &opts, const QString &origInLabel,
                                    const QString &outLabel, double vol,
                                    const QStringList &extraTail, bool hasNewAudio,
                                    bool *isComplexOut = nullptr) {
    QStringList segs;
    QStringList aLinear;
    QString aCur = origInLabel;
    bool complexA = false;
    aLinear << "aresample=async=1:first_pts=0";

    if (opts.cleanSpeech)
        aLinear << "highpass=f=80" << "afftdn" << "speechnorm";

    const auto flushA = [&](const QString &nextLbl) {
        if (!aLinear.isEmpty()) {
            segs << QString("%1%2%3").arg(aCur, aLinear.join(','), nextLbl);
            aLinear.clear();
            aCur = nextLbl;
        }
    };

    // Silence removal jump-cut slicing (at trimmed source timestamps, with 8ms anti-click edge fades).
    const double trimDur = Backend::computeTrimmedDuration(opts);
    if (opts.removeSilence && !opts.keptSegments.isEmpty() && trimDur > 0.1) {
        QList<TimeRange> validSegs;
        for (const TimeRange &r : opts.keptSegments) {
            const double s = std::clamp(r.start, 0.0, trimDur);
            const double e = std::clamp(r.end, s, trimDur);
            if (e - s > 0.04)
                validSegs.append({s, e});
        }
        if (validSegs.size() == 1) {
            aLinear << QString("atrim=start=%1:end=%2")
                           .arg(validSegs.first().start, 0, 'f', 3)
                           .arg(validSegs.first().end, 0, 'f', 3)
                    << "asetpts=PTS-STARTPTS";
        } else if (validSegs.size() >= 2) {
            complexA = true;
            flushA("[apre_sil]");
            QStringList splitLbls;
            for (int i = 0; i < validSegs.size(); ++i)
                splitLbls << QString("[aks%1]").arg(i);
            segs << QString("%1asplit=%2%3").arg(aCur).arg(validSegs.size()).arg(splitLbls.join(""));

            QStringList concatIns;
            for (int i = 0; i < validSegs.size(); ++i) {
                const TimeRange &r = validSegs.at(i);
                const double segDur = r.end - r.start;
                QStringList sf;
                sf << QString("atrim=start=%1:end=%2").arg(r.start, 0, 'f', 3).arg(r.end, 0, 'f', 3)
                   << "asetpts=PTS-STARTPTS"
                   << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
                // Tiny 8ms edge fades prevent clicks without altering A/V sync duration.
                if (i > 0 && segDur > 0.03)
                    sf << "afade=t=in:st=0:d=0.008";
                if (i + 1 < validSegs.size() && segDur > 0.03)
                    sf << QString("afade=t=out:st=%1:d=0.008").arg(std::max(0.0, segDur - 0.008), 0, 'f', 3);
                const QString outLbl = QString("[akr%1]").arg(i);
                segs << QString("%1%2%3").arg(splitLbls.at(i), sf.join(','), outLbl);
                concatIns << outLbl;
            }
            segs << QString("%1concat=n=%2:v=0:a=1,aresample=44100[akept]").arg(concatIns.join("")).arg(validSegs.size());
            aCur = "[akept]";
        }
    }

    const QList<SpeedSegment> rampSegs = buildSpeedSegments(opts);
    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);

    if (rampSegs.size() >= 2) {
        complexA = true;
        flushA("[apre_spd]");
        QStringList splitLbls;
        for (int i = 0; i < rampSegs.size(); ++i)
            splitLbls << QString("[as%1]").arg(i);
        segs << QString("%1asplit=%2%3").arg(aCur).arg(rampSegs.size()).arg(splitLbls.join(""));

        QStringList concatIns;
        for (int i = 0; i < rampSegs.size(); ++i) {
            const SpeedSegment &seg = rampSegs.at(i);
            QStringList sf;
            sf << QString("atrim=start=%1:end=%2")
                      .arg(seg.start, 0, 'f', 3)
                      .arg(seg.end, 0, 'f', 3);
            sf << "asetpts=PTS-STARTPTS";
            const QString tempo = Backend::buildAtempoChain(seg.speed);
            if (!tempo.isEmpty())
                sf << tempo << "asetpts=PTS-STARTPTS";
            sf << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
            const QString outLbl = QString("[ar%1]").arg(i);
            segs << QString("%1%2%3").arg(splitLbls.at(i), sf.join(','), outLbl);
            concatIns << outLbl;
        }
        segs << QString("%1concat=n=%2:v=0:a=1,aresample=44100[aspd]").arg(concatIns.join("")).arg(rampSegs.size());
        aCur = "[aspd]";
    } else {
        const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : baseSpeed;
        const QString tempo = Backend::buildAtempoChain(spd);
        if (!tempo.isEmpty())
            aLinear << tempo;
    }

    if (opts.playbackMode == "reverse") {
        aLinear << "areverse";
    } else if (opts.playbackMode == "boomerang") {
        complexA = true;
        flushA("[apre_bm]");
        segs << QString("%1asplit=2[abmf][abmr0]").arg(aCur);
        segs << "[abmr0]areverse[abmr]";
        segs << "[abmf][abmr]concat=n=2:v=0:a=1[abm]";
        aCur = "[abm]";
    }

    const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
    const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
    if (fStart > 0.01) {
        const int delayMs = static_cast<int>(std::lround(fStart * 1000.0));
        aLinear << QString("adelay=%1:all=1").arg(delayMs);
    }
    if (fEnd > 0.01)
        aLinear << QString("apad=pad_dur=%1").arg(fEnd, 0, 'f', 3);

    if (hasNewAudio || std::abs(vol - 1.0) > 0.005)
        aLinear << QString("volume=%1").arg(vol, 0, 'f', 3);
    aLinear << extraTail;

    if (isComplexOut)
        *isComplexOut = complexA;
    if (!complexA && outLabel.isEmpty())
        return aLinear;

    if (!aLinear.isEmpty()) {
        flushA(outLabel);
    } else if (!outLabel.isEmpty() && aCur != outLabel) {
        segs << QString("%1anull%2").arg(aCur, outLabel);
    }
    return segs;
}

QStringList buildPostAudioFilters(const ExportOptions &opts, double finalDur) {
    QStringList postAudioFilters = buildAudioEffectFilters(opts);
    if (opts.fadeIn && finalDur > 0.5) {
        const double fadeDur = std::min(0.4, finalDur * 0.25);
        postAudioFilters << QString("afade=t=in:st=0:d=%1").arg(fadeDur, 0, 'f', 3);
    }
    if (opts.fadeOut && finalDur > 0.8) {
        const double fadeDur = std::min(0.5, finalDur * 0.15);
        const double fadeStart = std::max(0.0, finalDur - fadeDur);
        postAudioFilters << QString("afade=t=out:st=%1:d=%2")
                                .arg(fadeStart, 0, 'f', 3)
                                .arg(fadeDur, 0, 'f', 3);
    }
    if (opts.normalizeLoudness)
        postAudioFilters << "loudnorm=I=-14:TP=-1.5:LRA=11";
    return postAudioFilters;
}

// Appends the mixed original+new audio filtergraph (with optional sidechain auto-ducking).
void appendMixAudioGraph(QStringList &fcParts, const ExportOptions &opts,
                         const QString &origRef, int audioInputIdx,
                         double finalDur, const QStringList &postAudioFilters,
                         const QString &outLabel = "[aout]") {
    if (opts.autoDuck) {
        fcParts << buildOrigAudioGraphImpl(
            opts, origRef, "[orig_fmt]", opts.originalVolume,
            {"aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo"}, true);
        fcParts << "[orig_fmt]asplit=2[orig_mix][orig_sc]";

        QStringList newFilters;
        newFilters << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
        newFilters << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
        if (finalDur > 0.1)
            newFilters << QString("atrim=duration=%1").arg(finalDur + 0.5, 0, 'f', 3) << "asetpts=PTS-STARTPTS";
        fcParts << QString("[%1:a:0]%2[newa_raw]").arg(audioInputIdx).arg(newFilters.join(','));
        fcParts << "[newa_raw][orig_sc]sidechaincompress=threshold=0.04:ratio=6:attack=25:release=350:makeup=1[newa_duck]";
        QString mixExpr = "[orig_mix][newa_duck]amix=inputs=2:duration=first:dropout_transition=0:normalize=0";
        if (!postAudioFilters.isEmpty())
            mixExpr += "," + postAudioFilters.join(',');
        mixExpr += outLabel;
        fcParts << mixExpr;
    } else {
        fcParts << buildOrigAudioGraphImpl(opts, origRef, "[orig]", opts.originalVolume, {}, true);
        fcParts << QString("[%1:a:0]volume=%2[newa]").arg(audioInputIdx).arg(opts.newAudioVolume, 0, 'f', 3);
        QString mixExpr = "[orig][newa]amix=inputs=2:duration=first:dropout_transition=0:normalize=0";
        if (!postAudioFilters.isEmpty())
            mixExpr += "," + postAudioFilters.join(',');
        mixExpr += outLabel;
        fcParts << mixExpr;
    }
}

QString findGeneratedSubtitleFile(const QString &dirPath) {
    QDir dir(dirPath);
    const QStringList srts = dir.entryList({"*.srt", "*.ass"}, QDir::Files, QDir::Time);
    if (!srts.isEmpty())
        return dir.filePath(srts.first());
    return {};
}

} // namespace

Backend::Backend(FilePicker *picker, const QString &downloadsDir, QObject *parent)
    : QObject(parent),
      m_picker(picker),
      m_downloadsDir(downloadsDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : downloadsDir),
      m_ffmpegBin(findToolExecutable("ffmpeg")),
      m_ffprobeBin(findToolExecutable("ffprobe")),
      m_ytDlpBin(findToolExecutable("yt-dlp")) {
    if (m_downloadsDir.isEmpty())
        m_downloadsDir = QDir::homePath() + "/Downloads";

    m_lastVideoDir = m_downloadsDir;
    m_lastAudioDir = m_downloadsDir;
    m_lastSubtitleDir = m_downloadsDir;
    m_lastLutDir = m_downloadsDir;
    m_toolsAvailable = !m_ffmpegBin.isEmpty() && !m_ffprobeBin.isEmpty();
    detectVocalSeparator();
    detectWhisperTool();
    detectFfmpegCapabilities();

    if (!m_toolsAvailable) {
        m_errorText = tr("ffmpeg and ffprobe are required. Install ffmpeg to swap audio.");
    }

    // Stream live FFmpeg -progress pipe:1 updates for export and preview renders.
    connect(&m_exportProcess, &QProcess::readyReadStandardOutput, this, &Backend::handleExportProgressOutput);
    connect(&m_previewProcess, &QProcess::readyReadStandardOutput, this, &Backend::handlePreviewProgressOutput);

    // Export process handles silence detection, vidstab pass 1, AI vocal isolation, 2-pass target MB, and final mux.
    connect(&m_exportProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_exporting)
            return;

        if (m_exportStage == ExportStage::DetectingSilence) {
            const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError());
            if (code != 0 || status != QProcess::NormalExit) {
                finishExportFailure(stderrText.trimmed().isEmpty()
                    ? tr("Silence detection failed (exit code %1).").arg(code)
                    : tr("Silence detection failed: %1").arg(stderrText.trimmed().section('\n', -1)));
                return;
            }
            int pauses = 0;
            const double baseDur = trimmedDuration();
            m_keptSegments = parseSilenceDetectOutput(stderrText, baseDur, 0.08, 0.15, &pauses);
            m_silencePauseCount = pauses;
            double keptTotal = 0.0;
            for (const TimeRange &r : m_keptSegments)
                keptTotal += std::max(0.0, r.end - r.start);
            m_silenceSavedSec = (pauses > 0 && keptTotal > 0.05) ? std::max(0.0, baseDur - keptTotal) : 0.0;
            m_silenceAnalyzed = true;
            emit silenceChanged();
            emit effectiveDurationChanged();
            startPostSilenceExportStages();
            return;
        }

        if (m_exportStage == ExportStage::StabilizingPass1) {
            if (code != 0 || status != QProcess::NormalExit || m_pendingTrfPath.isEmpty() ||
                !QFileInfo::exists(m_pendingTrfPath)) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Video stabilization analysis failed (exit code %1).").arg(code)
                    : tr("Video stabilization failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startAudioPrepOrFinalMux();
            return;
        }

        if (m_exportStage == ExportStage::ExtractingOriginalAudio) {
            if (code != 0 || status != QProcess::NormalExit || !m_exportWorkDir ||
                !QFileInfo::exists(m_exportWorkDir->filePath("orig.wav"))) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Failed to extract original audio (exit code %1).").arg(code)
                    : tr("Failed to extract original audio: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startVocalSeparationStage();
            return;
        }

        if (m_exportStage == ExportStage::IsolatingVocals) {
            const QString stemsDir = m_exportWorkDir ? m_exportWorkDir->filePath("stems") : QString();
            const QString vocalsWav = (code == 0 && status == QProcess::NormalExit)
                ? findIsolatedVocalsWav(stemsDir)
                : QString();
            if (vocalsWav.isEmpty()) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Vocal separation with %1 failed (exit code %2).").arg(m_vocalSeparatorTool).arg(code)
                    : tr("Vocal separation failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            m_pendingVocalsPath = vocalsWav;
            startFinalMuxStage(vocalsWav, true);
            return;
        }

        if (m_exportStage == ExportStage::TwoPassEncodePass1) {
            if (code != 0 || status != QProcess::NormalExit) {
                const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
                finishExportFailure(stderrText.isEmpty()
                    ? tr("Target-size pass 1 failed (exit code %1).").arg(code)
                    : tr("Target-size pass 1 failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            // Proceed to pass 2 using the same bitrate and passlog file.
            m_exportStage = ExportStage::MuxingFinal;
            m_exportStageBase = 0.45;
            m_exportStageWeight = 0.55;
            m_exportProgressBuf.clear();
            const int targetMb = targetMbForFormat(m_exportFormat, m_targetSizeMb);
            m_statusText = tr("Encoding target %1 MB (pass 2/2)…").arg(targetMb);
            emit stateChanged();

            ExportOptions pass2Opts = currentExportOptions(m_pendingTempPath, m_pendingVocalsPath, m_pendingTrfPath, false);
            pass2Opts.twoPassNumber = 2;
            pass2Opts.passLogFile = m_pendingPassLogPath;
            pass2Opts.targetVideoBitrateKbps = m_pendingTargetVideoKbps;
            pass2Opts.targetAudioBitrateKbps = m_pendingTargetAudioKbps;
            m_exportProcess.start(m_ffmpegBin, buildFfmpegArgs(pass2Opts));
            return;
        }

        // ExportStage::MuxingFinal — retry once with software libx264 if GPU encoding fails.
        if ((code != 0 || status != QProcess::NormalExit || !QFileInfo::exists(m_pendingTempPath)) &&
            m_tryingHardwareEncode) {
            QFile::remove(m_pendingTempPath);
            m_tryingHardwareEncode = false;
            m_statusText = tr("Hardware encode failed — retrying with libx264…");
            emit stateChanged();
            startFinalMuxStage(m_pendingVocalsPath, false);
            return;
        }

        const QString tempPath = m_pendingTempPath;
        const QString destPath = m_pendingDestPath;
        m_exporting = false;
        m_exportStage = ExportStage::Idle;
        m_tryingHardwareEncode = false;
        m_exportProgress = 0.0;
        m_exportEta.clear();
        m_exportProgressBuf.clear();
        m_pendingTempPath.clear();
        m_pendingDestPath.clear();
        m_pendingTrfPath.clear();
        m_pendingVocalsPath.clear();
        m_pendingPassLogPath.clear();
        m_exportWorkDir.reset();

        if (code != 0 || status != QProcess::NormalExit || !QFileInfo::exists(tempPath)) {
            QFile::remove(tempPath);
            const QString stderrText = QString::fromUtf8(m_exportProcess.readAllStandardError()).trimmed();
            m_errorText = stderrText.isEmpty()
                ? tr("Export failed (exit code %1).").arg(code)
                : tr("Export failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit progressChanged();
            emit stateChanged();
            emit exportFinished(false, {});
            return;
        }

        // Atomic swap: remove old destination only after the new file is complete.
        if (QFileInfo::exists(destPath))
            QFile::remove(destPath);
        if (!QFile::rename(tempPath, destPath)) {
            QFile::remove(tempPath);
            m_errorText = tr("Could not save output to %1.").arg(destPath);
            m_statusText.clear();
            emit progressChanged();
            emit stateChanged();
            emit exportFinished(false, {});
            return;
        }

        m_outputPath = destPath;
        m_errorText.clear();
        m_statusText = tr("Saved %1").arg(QFileInfo(destPath).fileName());
        emit progressChanged();
        emit stateChanged();
        emit exportFinished(true, destPath);
    });

    connect(&m_exportProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_exporting)
            return;
        finishExportFailure(m_exportStage == ExportStage::IsolatingVocals
            ? tr("Failed to launch %1.").arg(m_vocalSeparatorTool)
            : tr("Failed to launch ffmpeg."));
    });

    // Async silence detection process.
    connect(&m_silenceProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_detectingSilence)
            return;
        m_detectingSilence = false;
        const QString stderrText = QString::fromUtf8(m_silenceProcess.readAllStandardError());
        if (code != 0 || status != QProcess::NormalExit) {
            m_errorText = tr("Silence detection failed (exit code %1).").arg(code);
            emit silenceChanged();
            emit stateChanged();
            return;
        }
        int pauses = 0;
        const double baseDur = trimmedDuration();
        m_keptSegments = parseSilenceDetectOutput(stderrText, baseDur, 0.08, 0.15, &pauses);
        m_silencePauseCount = pauses;
        double keptTotal = 0.0;
        for (const TimeRange &r : m_keptSegments)
            keptTotal += std::max(0.0, r.end - r.start);
        m_silenceSavedSec = (pauses > 0 && keptTotal > 0.05) ? std::max(0.0, baseDur - keptTotal) : 0.0;
        m_silenceAnalyzed = true;
        if (pauses > 0) {
            m_statusText = tr("Found %n pause(s) — cuts %1s", "", pauses)
                               .arg(m_silenceSavedSec, 0, 'f', 1);
        } else {
            m_statusText = tr("No long silences detected");
        }
        invalidatePreviewCache();
        emit silenceChanged();
        emit effectiveDurationChanged();
        emit stateChanged();
    });

    connect(&m_silenceProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_detectingSilence)
            return;
        m_detectingSilence = false;
        m_errorText = tr("Failed to launch ffmpeg.");
        emit silenceChanged();
        emit stateChanged();
    });

    // Async local AI auto-captions process (WAV extract -> whisper).
    connect(&m_captionProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_transcribing)
            return;

        if (m_captionStage == CaptionStage::ExtractingWav) {
            if (code != 0 || status != QProcess::NormalExit || !QFileInfo::exists(m_captionWavPath)) {
                m_transcribing = false;
                m_captionStage = CaptionStage::Idle;
                m_errorText = tr("Failed to extract audio for auto-captions (exit code %1).").arg(code);
                m_statusText.clear();
                emit stateChanged();
                return;
            }
            const QString modelPath = (m_whisperTool == "whisper-cli") ? findWhisperModelPath() : QString();
            if (m_whisperTool == "whisper-cli" && modelPath.isEmpty()) {
                m_transcribing = false;
                m_captionStage = CaptionStage::Idle;
                m_errorText = tr("whisper-cli needs a GGML model. Set WHISPER_MODEL or place ggml-base.bin in ~/.local/share/whisper/");
                m_statusText.clear();
                emit stateChanged();
                return;
            }
            m_captionStage = CaptionStage::Transcribing;
            m_statusText = tr("Generating captions with %1…").arg(m_whisperTool);
            emit stateChanged();
            m_captionProcess.start(m_whisperBin, buildWhisperArgs(m_whisperTool, m_captionWavPath, m_captionsDir->path(), modelPath));
            return;
        }

        // CaptionStage::Transcribing
        m_transcribing = false;
        m_captionStage = CaptionStage::Idle;
        const QString srtPath = (code == 0 && status == QProcess::NormalExit && m_captionsDir)
            ? findGeneratedSubtitleFile(m_captionsDir->path())
            : QString();
        if (srtPath.isEmpty()) {
            const QString stderrText = QString::fromUtf8(m_captionProcess.readAllStandardError()).trimmed();
            m_errorText = stderrText.isEmpty()
                ? tr("Auto-captions failed (exit code %1).").arg(code)
                : tr("Auto-captions failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit stateChanged();
            return;
        }

        setSubtitlePath(srtPath);
        m_statusText = tr("Auto-captions ready (%1)").arg(QFileInfo(srtPath).fileName());
        emit stateChanged();
    });

    connect(&m_captionProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_transcribing)
            return;
        m_transcribing = false;
        m_captionStage = CaptionStage::Idle;
        m_errorText = tr("Failed to launch %1.").arg(m_whisperTool.isEmpty() ? QString("whisper") : m_whisperTool);
        m_statusText.clear();
        emit stateChanged();
    });

    // Async audio waveform peak extraction.
    connect(&m_waveformProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_waveformLoading = false;
        if (code == 0 && status == QProcess::NormalExit) {
            const QByteArray raw = m_waveformProcess.readAllStandardOutput();
            m_audioPeaks = computePeaksFromPcm(raw, 160);
        } else {
            m_audioPeaks.clear();
        }
        emit waveformChanged();
    });

    connect(&m_waveformProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_waveformLoading = false;
        m_audioPeaks.clear();
        emit waveformChanged();
    });

    // Async audio beat detection for 1-click beat-sync montage cuts.
    connect(&m_beatProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_detectingBeats)
            return;
        m_detectingBeats = false;
        if (code != 0 || status != QProcess::NormalExit) {
            m_errorText = tr("Beat detection failed (exit code %1).").arg(code);
            emit beatsChanged();
            emit stateChanged();
            return;
        }
        const QByteArray rawPcm = m_beatProcess.readAllStandardOutput();
        const double dropSec = detectBeatDropFromPcm(rawPcm, 4000, 60.0);
        const int bpm = estimateBpmFromPcm(rawPcm, 4000, 60.0);
        const QList<double> beats = detectBeatsFromPcm(rawPcm, 4000, 0.28, 60.0);
        if (beats.isEmpty()) {
            m_statusText = tr("No clear beats detected — try a tempo preset.");
            emit beatsChanged();
            emit stateChanged();
            return;
        }
        applyDetectedBeats(beats, bpm, dropSec);
    });

    connect(&m_beatProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_detectingBeats)
            return;
        m_detectingBeats = false;
        m_errorText = tr("Failed to launch ffmpeg.");
        emit beatsChanged();
        emit stateChanged();
    });

    // Async yt-dlp URL download.
    connect(&m_downloadProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString target = m_downloadTarget;
        m_downloading = false;
        m_downloadTarget.clear();

        const QString stdoutText = QString::fromUtf8(m_downloadProcess.readAllStandardOutput()).trimmed();
        const QString stderrText = QString::fromUtf8(m_downloadProcess.readAllStandardError()).trimmed();

        QString downloadedPath;
        const QStringList lines = stdoutText.split('\n', Qt::SkipEmptyParts);
        for (int i = lines.size() - 1; i >= 0; --i) {
            const QString candidate = lines.at(i).trimmed();
            if (QFileInfo::exists(candidate)) {
                downloadedPath = candidate;
                break;
            }
        }

        if (code != 0 || status != QProcess::NormalExit || downloadedPath.isEmpty()) {
            m_errorText = stderrText.isEmpty()
                ? tr("URL download failed (exit code %1).").arg(code)
                : tr("URL download failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit stateChanged();
            emit downloadFinished(false, target, {});
            return;
        }

        const bool loaded = (target == "video") ? setVideoPath(downloadedPath) : setAudioPath(downloadedPath);
        if (loaded) {
            m_statusText = tr("Downloaded %1").arg(QFileInfo(downloadedPath).fileName());
            m_errorText.clear();
            emit stateChanged();
        }
        emit downloadFinished(loaded, target, downloadedPath);
    });

    connect(&m_downloadProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_downloading)
            return;
        const QString target = m_downloadTarget;
        m_downloading = false;
        m_downloadTarget.clear();
        m_errorText = tr("Failed to launch yt-dlp.");
        m_statusText.clear();
        emit stateChanged();
        emit downloadFinished(false, target, {});
    });

    // Async 720p preview render cache for heavy FFmpeg-only effects.
    connect(&m_previewProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_renderingPreview)
            return;

        if (m_previewStage == PreviewStage::StabilizingPass1) {
            if (code != 0 || status != QProcess::NormalExit || m_previewPendingTrfPath.isEmpty() ||
                !QFileInfo::exists(m_previewPendingTrfPath)) {
                const QString stderrText = QString::fromUtf8(m_previewProcess.readAllStandardError()).trimmed();
                finishPreviewFailure(stderrText.isEmpty()
                    ? tr("Preview render failed (exit code %1).").arg(code)
                    : tr("Preview render failed: %1").arg(stderrText.section('\n', -1)));
                return;
            }
            startPreviewFinalPass();
            return;
        }

        const QString outPath = m_previewPendingPath;
        m_renderingPreview = false;
        m_previewStage = PreviewStage::Idle;
        m_previewProgress = 0.0;
        m_previewProgressBuf.clear();
        m_previewPendingPath.clear();
        m_previewPendingTrfPath.clear();

        if (code != 0 || status != QProcess::NormalExit || outPath.isEmpty() || !QFileInfo::exists(outPath)) {
            if (!outPath.isEmpty())
                QFile::remove(outPath);
            const QString stderrText = QString::fromUtf8(m_previewProcess.readAllStandardError()).trimmed();
            m_errorText = stderrText.isEmpty()
                ? tr("Preview render failed (exit code %1).").arg(code)
                : tr("Preview render failed: %1").arg(stderrText.section('\n', -1));
            m_statusText.clear();
            emit progressChanged();
            emit previewCacheChanged();
            emit stateChanged();
            emit previewRenderFinished(false, {});
            return;
        }

        if (!m_previewCachePath.isEmpty() && m_previewCachePath != outPath)
            QFile::remove(m_previewCachePath);
        m_previewCachePath = outPath;
        m_previewCacheUrl = QUrl::fromLocalFile(outPath);
        generatePreviewThumbnail(outPath);
        m_errorText.clear();
        m_statusText = tr("Rendered 720p preview ready");
        emit progressChanged();
        emit previewCacheChanged();
        emit stateChanged();
        emit previewRenderFinished(true, m_previewCacheUrl);
    });

    connect(&m_previewProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_renderingPreview)
            return;
        finishPreviewFailure(tr("Failed to launch ffmpeg."));
    });
}

Backend::~Backend() {
    auto stopProc = [](QProcess &proc) {
        if (proc.state() != QProcess::NotRunning) {
            proc.blockSignals(true);
            proc.kill();
            proc.waitForFinished(1500);
            proc.blockSignals(false);
        }
    };
    stopProc(m_exportProcess);
    stopProc(m_previewProcess);
    stopProc(m_waveformProcess);
    stopProc(m_beatProcess);
    stopProc(m_downloadProcess);
    stopProc(m_silenceProcess);
    stopProc(m_captionProcess);

    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_exportWorkDir.reset();
    m_previewCacheDir.reset();
    m_captionsDir.reset();
}

void Backend::detectVocalSeparator() {
    const QString demucs = findToolExecutable("demucs");
    if (!demucs.isEmpty()) {
        m_vocalSeparatorBin = demucs;
        m_vocalSeparatorTool = "demucs";
        return;
    }
    const QString audioSep = findToolExecutable("audio-separator");
    if (!audioSep.isEmpty()) {
        m_vocalSeparatorBin = audioSep;
        m_vocalSeparatorTool = "audio-separator";
        return;
    }
    m_vocalSeparatorBin.clear();
    m_vocalSeparatorTool.clear();
}

void Backend::detectWhisperTool() {
    const QString whisperCli = findToolExecutable("whisper-cli");
    if (!whisperCli.isEmpty()) {
        m_whisperBin = whisperCli;
        m_whisperTool = "whisper-cli";
        return;
    }
    const QString whisper = findToolExecutable("whisper");
    if (!whisper.isEmpty()) {
        m_whisperBin = whisper;
        m_whisperTool = "whisper";
        return;
    }
    const QString faster = findToolExecutable("faster-whisper");
    if (!faster.isEmpty()) {
        m_whisperBin = faster;
        m_whisperTool = "faster-whisper";
        return;
    }
    m_whisperBin.clear();
    m_whisperTool.clear();
}

QString Backend::findWhisperModelPath() {
    const QString envModel = qEnvironmentVariable("WHISPER_MODEL").trimmed();
    if (!envModel.isEmpty() && QFileInfo::exists(envModel))
        return envModel;

    const QStringList candidates{
        QDir::homePath() + "/.local/share/whisper/ggml-base.bin",
        QDir::homePath() + "/.local/share/whisper/ggml-base.en.bin",
        QDir::homePath() + "/.local/share/whisper/ggml-small.bin",
        QDir::homePath() + "/.local/share/whisper/ggml-tiny.bin",
        "/usr/share/whisper.cpp/ggml-base.bin",
        "/usr/share/whisper.cpp/ggml-small.bin",
        "/usr/share/whisper.cpp/ggml-tiny.bin"
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c))
            return c;
    }
    return {};
}

QStringList Backend::buildWhisperArgs(const QString &tool, const QString &wavPath,
                                      const QString &outDir, const QString &modelPath) {
    if (tool == "whisper-cli") {
        QStringList args;
        if (!modelPath.isEmpty())
            args << "-m" << modelPath;
        args << "-f" << wavPath
             << "-osrt"
             << "-of" << (outDir + "/captions");
        return args;
    }
    if (tool == "faster-whisper") {
        return {wavPath, "--output_format", "srt", "--output_dir", outDir};
    }
    // openai-whisper CLI (`whisper`)
    return {wavPath, "--model", "base", "--output_format", "srt", "--output_dir", outDir};
}

bool Backend::probeFilterAvailable(const QString &ffmpegBin, const QString &filterName) {
    if (ffmpegBin.isEmpty() || filterName.isEmpty())
        return false;
    QProcess proc;
    proc.start(ffmpegBin, {"-hide_banner", "-filters"});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
        return false;
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    const QRegularExpression re(QString("\\b%1\\b").arg(QRegularExpression::escape(filterName)));
    return re.match(out).hasMatch();
}

QString Backend::detectHardwareEncoder(const QString &ffmpegBin, QString *vaapiDeviceOut) {
    if (vaapiDeviceOut)
        vaapiDeviceOut->clear();
    if (ffmpegBin.isEmpty())
        return {};

    QProcess proc;
    proc.start(ffmpegBin, {"-hide_banner", "-encoders"});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
        return {};
    const QString encoders = QString::fromUtf8(proc.readAllStandardOutput());

    if (encoders.contains("h264_nvenc") && QFileInfo::exists("/dev/nvidiactl")) {
        if (testEncoderLaunch(ffmpegBin, {
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-c:v", "h264_nvenc"
            })) {
            return "h264_nvenc";
        }
    }

    if (encoders.contains("h264_vaapi")) {
        const QString dev = findVaapiRenderDevice();
        if (!dev.isEmpty() && testEncoderLaunch(ffmpegBin, {
                "-vaapi_device", dev,
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-vf", "format=nv12,hwupload",
                "-c:v", "h264_vaapi"
            })) {
            if (vaapiDeviceOut)
                *vaapiDeviceOut = dev;
            return "h264_vaapi";
        }
    }

    if (encoders.contains("h264_qsv")) {
        if (testEncoderLaunch(ffmpegBin, {
                "-f", "lavfi", "-i", "color=c=black:s=128x128:d=0.1",
                "-c:v", "h264_qsv"
            })) {
            return "h264_qsv";
        }
    }

    return {};
}

void Backend::detectFfmpegCapabilities() {
    m_vidstabAvailable = false;
    m_hwEncoderName.clear();
    m_vaapiDevice.clear();
    if (m_ffmpegBin.isEmpty())
        return;

    auto &cache = capabilityCache();
    auto it = cache.constFind(m_ffmpegBin);
    if (it != cache.constEnd()) {
        m_vidstabAvailable = it->vidstab;
        m_hwEncoderName = it->hwEncoder;
        m_vaapiDevice = it->vaapiDevice;
        return;
    }

    CachedCapabilities caps;
    QProcess fProc;
    fProc.start(m_ffmpegBin, {"-hide_banner", "-filters"});
    if (fProc.waitForFinished(5000) && fProc.exitCode() == 0) {
        const QString out = QString::fromUtf8(fProc.readAllStandardOutput());
        caps.vidstab = out.contains("vidstabdetect") && out.contains("vidstabtransform");
    }

    caps.hwEncoder = detectHardwareEncoder(m_ffmpegBin, &caps.vaapiDevice);
    cache.insert(m_ffmpegBin, caps);

    m_vidstabAvailable = caps.vidstab;
    m_hwEncoderName = caps.hwEncoder;
    m_vaapiDevice = caps.vaapiDevice;
}

QString Backend::videoName() const {
    return m_videoPath.isEmpty() ? QString() : QFileInfo(m_videoPath).fileName();
}

QString Backend::audioName() const {
    return m_audioPath.isEmpty() ? QString() : QFileInfo(m_audioPath).fileName();
}

QString Backend::subtitleName() const {
    return m_subtitlePath.isEmpty() ? QString() : QFileInfo(m_subtitlePath).fileName();
}

QString Backend::lutName() const {
    return m_lutPath.isEmpty() ? QString() : QFileInfo(m_lutPath).fileName();
}

QString Backend::outputName() const {
    return m_outputPath.isEmpty() ? QString() : QFileInfo(m_outputPath).fileName();
}

QString Backend::defaultOutputName() const {
    if (m_videoPath.isEmpty())
        return {};
    return QFileInfo(defaultOutputPath(m_videoPath, hasAudio(), m_exportFormat, m_targetSizeMb)).fileName();
}

bool Backend::canExport() const {
    if (!hasVideo() || m_exporting || m_downloading || !m_toolsAvailable)
        return false;
    if (m_exportFormat == "audio")
        return hasAudio() || m_videoHasAudio || !m_sfxHits.isEmpty() ||
               (m_transitionSfx != "none" && m_clips.size() >= 2);
    if (m_exportFormat != "mp4" || m_targetSizeMb > 0)
        return true;
    const bool hasAudioFx = m_cleanSpeech || m_audioEffect != "none" || m_audioPitch != 0 ||
                            std::abs(m_audioBass) > 0.1 || std::abs(m_audioTreble) > 0.1;
    const bool hasSfx = !m_sfxHits.isEmpty() || (m_transitionSfx != "none" && m_clips.size() >= 2);
    return hasAudio() || hasActiveVideoEdits() || hasAudioFx || hasSfx || m_removeSilence ||
           m_clips.size() > 1 || hasPhotos();
}

// --- Progress parsing helpers ---

bool Backend::parseFfmpegProgressLine(const QString &line, qint64 *outTimeUsOut, bool *endedOut) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
        return false;

    if (trimmed.startsWith("progress=")) {
        if (endedOut)
            *endedOut = (trimmed.mid(9) == "end");
        return true;
    }

    if (trimmed.startsWith("out_time_us=")) {
        const QString val = trimmed.mid(12);
        bool ok = false;
        const qint64 us = val.toLongLong(&ok);
        if (ok && us >= 0) {
            if (outTimeUsOut)
                *outTimeUsOut = us;
            return true;
        }
        return false;
    }

    if (trimmed.startsWith("out_time=")) {
        const QString val = trimmed.mid(9);
        bool ok = false;
        const double sec = parseTime(val, &ok);
        if (ok && sec >= 0.0) {
            if (outTimeUsOut)
                *outTimeUsOut = static_cast<qint64>(std::llround(sec * 1000000.0));
            return true;
        }
    }
    return false;
}

double Backend::computeProgress(qint64 outTimeUs, double expectedDurationSec) {
    if (outTimeUs < 0 || expectedDurationSec <= 0.01)
        return 0.0;
    const double sec = static_cast<double>(outTimeUs) / 1000000.0;
    return std::clamp(sec / expectedDurationSec, 0.0, 1.0);
}

QString Backend::formatEta(double progress, double elapsedSec) {
    if (progress < 0.03 || progress >= 0.995 || elapsedSec < 0.5)
        return {};
    const double totalEst = elapsedSec / progress;
    const double rem = std::max(0.0, totalEst - elapsedSec);
    const int remInt = static_cast<int>(std::ceil(rem));
    if (remInt <= 0)
        return {};
    if (remInt < 60)
        return QString("~%1s").arg(remInt);
    const int mins = remInt / 60;
    const int secs = remInt % 60;
    return QString("~%1m %2s").arg(mins).arg(secs, 2, 10, QChar('0'));
}

void Backend::handleExportProgressOutput() {
    if (!m_exporting)
        return;
    m_exportProgressBuf.append(m_exportProcess.readAllStandardOutput());
    bool updated = false;
    while (true) {
        const int nl = m_exportProgressBuf.indexOf('\n');
        if (nl < 0)
            break;
        const QString line = QString::fromUtf8(m_exportProgressBuf.left(nl));
        m_exportProgressBuf.remove(0, nl + 1);
        qint64 us = -1;
        bool ended = false;
        if (parseFfmpegProgressLine(line, &us, &ended)) {
            if (us >= 0 && m_exportExpectedDuration > 0.05) {
                const double stageFrac = computeProgress(us, m_exportExpectedDuration);
                const double combined = std::clamp(m_exportStageBase + stageFrac * m_exportStageWeight, 0.0, 0.99);
                if (std::abs(combined - m_exportProgress) >= 0.005) {
                    m_exportProgress = combined;
                    const double elapsed = m_exportTimer.isValid() ? (m_exportTimer.elapsed() / 1000.0) : 0.0;
                    m_exportEta = formatEta(m_exportProgress, elapsed);
                    updated = true;
                }
            } else if (ended) {
                const double targetEnd = std::clamp(m_exportStageBase + m_exportStageWeight, 0.0, 0.99);
                if (targetEnd > m_exportProgress) {
                    m_exportProgress = targetEnd;
                    updated = true;
                }
            }
        }
    }
    if (updated)
        emit progressChanged();
}

void Backend::handlePreviewProgressOutput() {
    if (!m_renderingPreview)
        return;
    m_previewProgressBuf.append(m_previewProcess.readAllStandardOutput());
    bool updated = false;
    const double dur = std::max(0.1, effectiveDuration());
    while (true) {
        const int nl = m_previewProgressBuf.indexOf('\n');
        if (nl < 0)
            break;
        const QString line = QString::fromUtf8(m_previewProgressBuf.left(nl));
        m_previewProgressBuf.remove(0, nl + 1);
        qint64 us = -1;
        bool ended = false;
        if (parseFfmpegProgressLine(line, &us, &ended)) {
            if (us >= 0) {
                double frac = computeProgress(us, dur);
                if (m_previewStage == PreviewStage::StabilizingPass1)
                    frac *= 0.45;
                else if (m_stabilizeVideo)
                    frac = 0.45 + frac * 0.55;
                if (std::abs(frac - m_previewProgress) >= 0.01) {
                    m_previewProgress = std::clamp(frac, 0.0, 0.99);
                    updated = true;
                }
            }
        }
    }
    if (updated)
        emit progressChanged();
}

// --- Silence detection parser & runner ---

QList<TimeRange> Backend::parseSilenceDetectOutput(const QString &stderrText, double clipDuration,
                                                   double padSec, double minKeepSec,
                                                   int *pauseCountOut) {
    if (pauseCountOut)
        *pauseCountOut = 0;
    if (clipDuration <= 0.1)
        return {};

    QList<TimeRange> silences;
    static const QRegularExpression reStart(R"(silence_start:\s*([0-9]+(?:\.[0-9]+)?))");
    static const QRegularExpression reEnd(R"(silence_end:\s*([0-9]+(?:\.[0-9]+)?))");

    double openStart = -1.0;
    const QStringList lines = stderrText.split('\n');
    for (const QString &line : lines) {
        const auto mStart = reStart.match(line);
        if (mStart.hasMatch()) {
            openStart = mStart.captured(1).toDouble();
        }
        const auto mEnd = reEnd.match(line);
        if (mEnd.hasMatch()) {
            const double endT = mEnd.captured(1).toDouble();
            const double startT = (openStart >= 0.0) ? openStart : 0.0;
            if (endT > startT)
                silences.append({std::clamp(startT, 0.0, clipDuration), std::clamp(endT, 0.0, clipDuration)});
            openStart = -1.0;
        }
    }
    if (openStart >= 0.0 && openStart < clipDuration)
        silences.append({std::clamp(openStart, 0.0, clipDuration), clipDuration});

    if (silences.isEmpty())
        return {};

    // Compute complementary non-silent ranges, padded slightly so word edges stay crisp.
    QList<TimeRange> rawKept;
    double cursor = 0.0;
    for (const TimeRange &sil : silences) {
        if (sil.start > cursor + 0.02)
            rawKept.append({cursor, sil.start});
        cursor = std::max(cursor, sil.end);
    }
    if (clipDuration > cursor + 0.02)
        rawKept.append({cursor, clipDuration});

    if (rawKept.isEmpty())
        return {};

    QList<TimeRange> padded;
    for (const TimeRange &r : rawKept) {
        const double s = std::clamp(r.start - padSec, 0.0, clipDuration);
        const double e = std::clamp(r.end + padSec, 0.0, clipDuration);
        if (e - s < minKeepSec)
            continue;
        if (!padded.isEmpty() && s <= padded.last().end + 0.02) {
            padded.last().end = std::max(padded.last().end, e);
        } else {
            padded.append({s, e});
        }
    }

    if (padded.isEmpty())
        return {};

    // Check whether anything meaningful is actually removed.
    double keptTotal = 0.0;
    for (const TimeRange &r : padded)
        keptTotal += (r.end - r.start);
    if (keptTotal >= clipDuration - 0.1)
        return {};

    // Count removed pauses (gaps between kept segments plus trimmed leading/trailing silence).
    int pauses = std::max(0, static_cast<int>(padded.size()) - 1);
    if (padded.first().start > 0.15)
        ++pauses;
    if (clipDuration - padded.last().end > 0.15)
        ++pauses;
    if (pauseCountOut)
        *pauseCountOut = std::max(1, pauses);

    return padded;
}

QStringList Backend::buildSilenceDetectArgs() const {
    QStringList args{"-hide_banner", "-v", "info"};
    if (m_clips.size() >= 2) {
        ExportOptions opts = currentExportOptions({});
        appendClipInputs(args, opts, nullptr);
        QString vLbl, aLbl;
        QStringList segs = buildMultiClipPreamble(opts, true, &vLbl, &aLbl);
        segs << QString("%1nullsink").arg(vLbl);
        segs << QString("%1silencedetect=noise=-30dB:d=0.45[adet]").arg(aLbl);
        args << "-filter_complex" << segs.join(';')
             << "-map" << "[adet]" << "-f" << "null" << "-";
        return args;
    }

    if (hasVideoTrim()) {
        if (m_videoTrimStart > 0.01)
            args << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
        if (trimmedDuration() > 0.05)
            args << "-t" << QString::number(trimmedDuration(), 'f', 3);
    }
    args << "-i" << m_videoPath
         << "-vn"
         << "-af" << "silencedetect=noise=-30dB:d=0.45"
         << "-f" << "null" << "-";
    return args;
}

void Backend::invalidateSilenceAnalysis() {
    if (m_silenceProcess.state() != QProcess::NotRunning) {
        m_silenceProcess.blockSignals(true);
        m_silenceProcess.kill();
        m_silenceProcess.waitForFinished(1000);
        m_silenceProcess.blockSignals(false);
    }
    const bool had = m_detectingSilence || m_silenceAnalyzed || !m_keptSegments.isEmpty() || m_silencePauseCount > 0;
    m_detectingSilence = false;
    m_silenceAnalyzed = false;
    m_silencePauseCount = 0;
    m_silenceSavedSec = 0.0;
    m_keptSegments.clear();
    if (had)
        emit silenceChanged();
}

void Backend::detectSilence() {
    if (!hasVideo() || !m_videoHasAudio || m_ffmpegBin.isEmpty() || m_exporting)
        return;
    invalidateSilenceAnalysis();
    m_detectingSilence = true;
    m_statusText = tr("Detecting silences…");
    emit silenceChanged();
    emit stateChanged();
    m_silenceProcess.start(m_ffmpegBin, buildSilenceDetectArgs());
}

bool Backend::detectSilenceSync(QString *errorOut) {
    if (!hasVideo() || !m_videoHasAudio || m_ffmpegBin.isEmpty()) {
        if (errorOut) *errorOut = tr("Load a video with audio to detect silences.");
        return false;
    }
    QProcess proc;
    proc.start(m_ffmpegBin, buildSilenceDetectArgs());
    if (!proc.waitForFinished(60000) || proc.exitCode() != 0) {
        if (errorOut) *errorOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return false;
    }
    const QString stderrText = QString::fromUtf8(proc.readAllStandardError());
    int pauses = 0;
    const double baseDur = trimmedDuration();
    m_keptSegments = parseSilenceDetectOutput(stderrText, baseDur, 0.08, 0.15, &pauses);
    m_silencePauseCount = pauses;
    double keptTotal = 0.0;
    for (const TimeRange &r : m_keptSegments)
        keptTotal += std::max(0.0, r.end - r.start);
    m_silenceSavedSec = (pauses > 0 && keptTotal > 0.05) ? std::max(0.0, baseDur - keptTotal) : 0.0;
    m_silenceAnalyzed = true;
    emit silenceChanged();
    emit effectiveDurationChanged();
    return true;
}

// --- Multi-format helpers ---

int Backend::targetMbForFormat(const QString &exportFormat, int customTargetMb) {
    if (exportFormat == "target10") return 10;
    if (exportFormat == "target16") return 16;
    if (exportFormat == "target25") return 25;
    if (customTargetMb > 0) return customTargetMb;
    return 0;
}

int Backend::computeTargetVideoBitrateKbps(int targetMb, double durationSec, bool hasAudio,
                                           int *audioBitrateKbpsOut) {
    const double safeDur = std::max(0.5, durationSec);
    // Reserve 5% headroom for MP4 muxer overhead so output stays reliably under the limit.
    const double targetBits = static_cast<double>(std::max(1, targetMb)) * 1024.0 * 1024.0 * 8.0 * 0.95;
    const int totalKbps = static_cast<int>(std::floor((targetBits / safeDur) / 1000.0));

    int audioKbps = 0;
    if (hasAudio) {
        if (totalKbps < 400)
            audioKbps = 64;
        else if (totalKbps < 1000)
            audioKbps = 96;
        else
            audioKbps = 128;
    }
    if (audioBitrateKbpsOut)
        *audioBitrateKbpsOut = audioKbps;

    return std::max(100, totalKbps - audioKbps);
}

QString Backend::defaultOutputPath(const QString &videoPath, bool hasReplacementAudio,
                                   const QString &exportFormat, int targetSizeMb) {
    const QFileInfo fi(videoPath);
    const QString base = fi.absolutePath() + "/" + fi.completeBaseName();
    if (exportFormat == "gif")
        return base + ".gif";
    if (exportFormat == "audio")
        return base + "_audio.m4a";
    const int mb = targetMbForFormat(exportFormat, targetSizeMb);
    if (mb > 0)
        return base + QString("_%1mb.mp4").arg(mb);
    const QString suffix = hasReplacementAudio ? QString("_dubbed.mp4") : QString("_edited.mp4");
    return base + suffix;
}

// --- Unified Undo / Redo Snapshot ---

EditSnapshot Backend::captureSnapshot() const {
    EditSnapshot s;
    s.clips = m_clips;
    s.clipTransition = m_clipTransition;
    s.transitionDuration = m_transitionDuration;
    s.photoMotion = m_photoMotion;
    s.defaultPhotoDuration = m_defaultPhotoDuration;
    s.hookEnabled = m_hookEnabled;
    s.beatDropSec = m_beatDropSec;
    s.transitionSfx = m_transitionSfx;
    s.transitionSfxPath = m_transitionSfxPath;
    s.sfxVolume = m_sfxVolume;
    s.sfxHits = m_sfxHits;
    s.masks = m_masks;
    s.effectLayers = m_effectLayers;
    s.videoTrimStart = m_videoTrimStart;
    s.videoTrimEnd = m_videoTrimEnd;
    s.playbackSpeed = m_playbackSpeed;
    s.smoothSlowMo = m_smoothSlowMo;
    s.speedRampEnabled = m_speedRampEnabled;
    s.rampStart = m_rampStart;
    s.rampEnd = m_rampEnd;
    s.rampSpeed = m_rampSpeed;
    s.aspectRatio = m_aspectRatio;
    s.reframeMode = m_reframeMode;
    s.reframeOffset = m_reframeOffset;
    s.flipHorizontal = m_flipHorizontal;
    s.rotateDegrees = m_rotateDegrees;
    s.videoFadeIn = m_videoFadeIn;
    s.videoFadeOut = m_videoFadeOut;
    s.colorPreset = m_colorPreset;
    s.colorBrightness = m_colorBrightness;
    s.colorContrast = m_colorContrast;
    s.colorSaturation = m_colorSaturation;
    s.colorWarmth = m_colorWarmth;
    s.colorGamma = m_colorGamma;
    s.sharpenAmount = m_sharpenAmount;
    s.lutPath = m_lutPath;
    s.vignette = m_vignette;
    s.videoEffect = m_videoEffect;
    s.filmGrain = m_filmGrain;
    s.chromaShift = m_chromaShift;
    s.bloomAmount = m_bloomAmount;
    s.blurAmount = m_blurAmount;
    s.cinemaBars = m_cinemaBars;
    s.frameStyle = m_frameStyle;
    s.zoomLevel = m_zoomLevel;
    s.cameraMotion = m_cameraMotion;
    s.playbackMode = m_playbackMode;
    s.freezeStartSec = m_freezeStartSec;
    s.freezeEndSec = m_freezeEndSec;
    s.stabilizeVideo = m_stabilizeVideo;
    s.enhanceVideo = m_enhanceVideo;
    s.overlayText = m_overlayText;
    s.overlayPosition = m_overlayPosition;
    s.overlayStyle = m_overlayStyle;
    s.overlaySize = m_overlaySize;
    s.overlayTiming = m_overlayTiming;
    s.hookImagePath = m_hookImagePath;
    s.hookImageScale = m_hookImageScale;
    s.hookImageY = m_hookImageY;
    s.emblemPath = m_emblemPath;
    s.emblemOpacity = m_emblemOpacity;
    s.emblemScale = m_emblemScale;
    s.emblemTiming = m_emblemTiming;
    s.subtitlePath = m_subtitlePath;
    s.originalVolume = m_originalVolume;
    s.newAudioVolume = m_newAudioVolume;
    s.fadeIn = m_fadeIn;
    s.fadeOut = m_fadeOut;
    s.normalizeLoudness = m_normalizeLoudness;
    s.isolateVocals = m_isolateVocals;
    s.cleanSpeech = m_cleanSpeech;
    s.autoDuck = m_autoDuck;
    s.audioEffect = m_audioEffect;
    s.audioPitch = m_audioPitch;
    s.audioBass = m_audioBass;
    s.audioTreble = m_audioTreble;
    s.removeSilence = m_removeSilence;
    s.useHardwareEncode = m_useHardwareEncode;
    s.exportFormat = m_exportFormat;
    s.targetSizeMb = m_targetSizeMb;
    return s;
}

void Backend::restoreSnapshot(const EditSnapshot &s) {
    const bool trimChangedFlag = (std::abs(m_videoTrimStart - s.videoTrimStart) > 0.005 ||
                                  std::abs(m_videoTrimEnd - s.videoTrimEnd) > 0.005);
    const bool clipsChangedFlag = (m_clips.size() != s.clips.size()) ||
                                  (m_clipTransition != s.clipTransition) ||
                                  (std::abs(m_transitionDuration - s.transitionDuration) > 0.005);
    m_restoringSnapshot = true;
    if (!s.clips.isEmpty() || m_clips.isEmpty())
        m_clips = s.clips;
    m_clipTransition = s.clipTransition;
    m_transitionDuration = s.transitionDuration;
    m_photoMotion = s.photoMotion;
    m_defaultPhotoDuration = s.defaultPhotoDuration;
    m_hookEnabled = s.hookEnabled;
    m_beatDropSec = s.beatDropSec;
    m_transitionSfx = s.transitionSfx;
    m_transitionSfxPath = s.transitionSfxPath;
    m_sfxVolume = s.sfxVolume;
    m_sfxHits = s.sfxHits;
    m_masks = s.masks;
    m_effectLayers = s.effectLayers;
    m_videoTrimStart = s.videoTrimStart;
    m_videoTrimEnd = s.videoTrimEnd;
    m_playbackSpeed = s.playbackSpeed;
    m_smoothSlowMo = s.smoothSlowMo;
    m_speedRampEnabled = s.speedRampEnabled;
    m_rampStart = s.rampStart;
    m_rampEnd = s.rampEnd;
    m_rampSpeed = s.rampSpeed;
    m_aspectRatio = s.aspectRatio;
    m_reframeMode = s.reframeMode;
    m_reframeOffset = s.reframeOffset;
    m_flipHorizontal = s.flipHorizontal;
    m_rotateDegrees = s.rotateDegrees;
    m_videoFadeIn = s.videoFadeIn;
    m_videoFadeOut = s.videoFadeOut;
    m_colorPreset = s.colorPreset;
    m_colorBrightness = s.colorBrightness;
    m_colorContrast = s.colorContrast;
    m_colorSaturation = s.colorSaturation;
    m_colorWarmth = s.colorWarmth;
    m_colorGamma = s.colorGamma;
    m_sharpenAmount = s.sharpenAmount;
    m_lutPath = s.lutPath;
    m_vignette = s.vignette;
    m_videoEffect = s.videoEffect;
    m_filmGrain = s.filmGrain;
    m_chromaShift = s.chromaShift;
    m_bloomAmount = s.bloomAmount;
    m_blurAmount = s.blurAmount;
    m_cinemaBars = s.cinemaBars;
    m_frameStyle = s.frameStyle;
    m_zoomLevel = s.zoomLevel;
    m_cameraMotion = s.cameraMotion;
    m_playbackMode = s.playbackMode;
    m_freezeStartSec = s.freezeStartSec;
    m_freezeEndSec = s.freezeEndSec;
    m_stabilizeVideo = s.stabilizeVideo;
    m_enhanceVideo = s.enhanceVideo;
    m_overlayText = s.overlayText;
    m_overlayPosition = s.overlayPosition;
    m_overlayStyle = s.overlayStyle;
    m_overlaySize = s.overlaySize;
    m_overlayTiming = s.overlayTiming;
    m_hookImagePath = s.hookImagePath;
    m_hookImageScale = s.hookImageScale;
    m_hookImageY = s.hookImageY;
    m_emblemPath = s.emblemPath;
    m_emblemOpacity = s.emblemOpacity;
    m_emblemScale = s.emblemScale;
    m_emblemTiming = s.emblemTiming;
    m_subtitlePath = s.subtitlePath;
    m_originalVolume = s.originalVolume;
    m_newAudioVolume = s.newAudioVolume;
    m_fadeIn = s.fadeIn;
    m_fadeOut = s.fadeOut;
    m_normalizeLoudness = s.normalizeLoudness;
    m_isolateVocals = s.isolateVocals;
    m_cleanSpeech = s.cleanSpeech;
    m_autoDuck = s.autoDuck;
    m_audioEffect = s.audioEffect;
    m_audioPitch = s.audioPitch;
    m_audioBass = s.audioBass;
    m_audioTreble = s.audioTreble;
    m_removeSilence = s.removeSilence;
    m_useHardwareEncode = s.useHardwareEncode;
    m_exportFormat = s.exportFormat;
    m_targetSizeMb = s.targetSizeMb;
    if (!m_clips.isEmpty())
        recalcClipsMetadata(false);
    m_videoTrimStart = std::clamp(s.videoTrimStart, 0.0, m_videoDuration);
    m_videoTrimEnd = std::clamp(s.videoTrimEnd, m_videoTrimStart, m_videoDuration);
    m_restoringSnapshot = false;

    if (trimChangedFlag || clipsChangedFlag)
        invalidateSilenceAnalysis();
    invalidatePreviewCache();
    emit clipsChanged();
    emit sfxHitsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit masksChanged();
    emit effectLayersChanged();
    emit historyChanged();
    emit stateChanged();
}

void Backend::recordUndoSnapshot(const QString &coalesceTag) {
    if (m_restoringSnapshot)
        return;

    if (m_editGroupDepth > 0) {
        if (m_editGroupRecorded)
            return;
        m_editGroupRecorded = true;
    } else if (!coalesceTag.isEmpty() && coalesceTag == m_lastUndoTag &&
               m_lastUndoTimer.isValid() && m_lastUndoTimer.elapsed() < 450 &&
               !m_undoStack.isEmpty()) {
        // Coalesce rapid drags on the same slider into a single undo entry.
        m_lastUndoTimer.restart();
        return;
    }

    m_undoStack.append(captureSnapshot());
    if (m_undoStack.size() > 50)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    m_lastUndoTag = coalesceTag;
    m_lastUndoTimer.restart();
    emit historyChanged();
}

void Backend::beginEditGroup() {
    if (m_editGroupDepth == 0)
        m_editGroupRecorded = false;
    ++m_editGroupDepth;
}

void Backend::endEditGroup() {
    if (m_editGroupDepth <= 0)
        return;
    --m_editGroupDepth;
    if (m_editGroupDepth == 0) {
        m_editGroupRecorded = false;
        m_lastUndoTag.clear();
    }
}

void Backend::undo() {
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(captureSnapshot());
    if (m_redoStack.size() > 50)
        m_redoStack.removeFirst();
    const EditSnapshot prev = m_undoStack.takeLast();
    m_lastUndoTag.clear();
    restoreSnapshot(prev);
}

void Backend::redo() {
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(captureSnapshot());
    if (m_undoStack.size() > 50)
        m_undoStack.removeFirst();
    const EditSnapshot next = m_redoStack.takeLast();
    m_lastUndoTag.clear();
    restoreSnapshot(next);
}

// --- Multi-Clip & Photo Montage Sequence ---

bool Backend::isImagePath(const QString &path) {
    return isImageSuffix(QFileInfo(path).suffix());
}

bool Backend::isValidTransition(const QString &transition) {
    static const QStringList valid{
        "cut", "crossfade", "flash", "fadeblack", "zoom", "whip_left", "whip_right", "glitch"
    };
    return valid.contains(transition);
}

bool Backend::isValidPhotoMotion(const QString &motion) {
    static const QStringList valid{"none", "ken_burns", "zoom_punch", "alternating_pan"};
    return valid.contains(motion);
}

bool Backend::isValidSfxType(const QString &type) {
    static const QStringList valid{"none", "whoosh", "bass_drop", "flash_pop", "shutter", "riser", "custom"};
    return valid.contains(type);
}

QString Backend::xfadeNameForTransition(const QString &transition) {
    if (transition == "crossfade") return "fade";
    if (transition == "flash") return "fadewhite";
    if (transition == "fadeblack") return "fadeblack";
    if (transition == "zoom") return "zoomin";
    if (transition == "whip_left") return "slideleft";
    if (transition == "whip_right") return "slideright";
    if (transition == "glitch") return "pixelize";
    return {};
}

void Backend::computePhotoCanvasSize(int firstW, int firstH, int *outW, int *outH) {
    int w = firstW;
    int h = firstH;
    if (w <= 0 || h <= 0) {
        w = 1080;
        h = 1920;
    } else if (h > w) {
        // Portrait photo: snap 9:16-ish high-res photos to 1080x1920, otherwise clamp to fit 1080x1920.
        const double ar = static_cast<double>(w) / static_cast<double>(h);
        if ((w >= 1080 || h >= 1920) && std::abs(ar - 9.0 / 16.0) < 0.03) {
            w = 1080;
            h = 1920;
        } else if (w > 1080 || h > 1920) {
            const double scale = std::min(1080.0 / w, 1920.0 / h);
            w = static_cast<int>(std::lround(w * scale));
            h = static_cast<int>(std::lround(h * scale));
        }
    } else if (w > h) {
        // Landscape photo: snap 16:9-ish high-res photos to 1920x1080, otherwise clamp to fit 1920x1080.
        const double ar = static_cast<double>(w) / static_cast<double>(h);
        if ((w >= 1920 || h >= 1080) && std::abs(ar - 16.0 / 9.0) < 0.03) {
            w = 1920;
            h = 1080;
        } else if (w > 1920 || h > 1080) {
            const double scale = std::min(1920.0 / w, 1080.0 / h);
            w = static_cast<int>(std::lround(w * scale));
            h = static_cast<int>(std::lround(h * scale));
        }
    } else {
        // Square photo: clamp to max 1080x1080.
        if (w > 1080) {
            w = 1080;
            h = 1080;
        }
    }
    if (outW) *outW = makeEven(w);
    if (outH) *outH = makeEven(h);
}

QList<double> Backend::computeTransitionTimestamps(const ExportOptions &opts) {
    QList<double> cuts;
    const int n = opts.clipPaths.size();
    if (n < 2)
        return cuts;

    const bool useXfade = !xfadeNameForTransition(opts.clipTransition).isEmpty();
    auto durAt = [&](int idx) -> double {
        if (idx >= 0 && idx < opts.clipDurations.size() && opts.clipDurations.at(idx) > 0.05)
            return opts.clipDurations.at(idx);
        return 1.5;
    };

    double running = durAt(0);
    for (int i = 1; i < n; ++i) {
        const double nextDur = durAt(i);
        if (useXfade) {
            const double fadeD = pairFadeDuration(durAt(i - 1), nextDur, opts.transitionDuration);
            const double offset = std::max(0.0, running - fadeD);
            cuts.append(offset + fadeD * 0.5);
            running = offset + nextDur;
        } else {
            cuts.append(running);
            running += nextDur;
        }
    }
    return cuts;
}

namespace {

struct PcmBeatAnalysis {
    int hop = 1;
    double framesPerSec = 100.0;
    QVector<double> fullRms;
    QVector<double> bassRms;
    QVector<double> activeRms;
    QVector<double> flux;
    double maxFull = 0.0;
    double maxBass = 0.0;
    double maxActive = 0.0;
    bool usingBass = false;
};

PcmBeatAnalysis analyzePcmForBeats(const QByteArray &pcm16, int sampleRate, double maxDurationSec) {
    PcmBeatAnalysis out;
    const int totalSamples = pcm16.size() / 2;
    if (totalSamples <= 0 || sampleRate <= 0)
        return out;

    out.hop = std::max(1, sampleRate / 100); // 10ms resolution (100 Hz)
    out.framesPerSec = static_cast<double>(sampleRate) / static_cast<double>(out.hop);
    const int maxSamples = (maxDurationSec > 0.1)
        ? std::min(totalSamples, static_cast<int>(std::llround(maxDurationSec * sampleRate)))
        : totalSamples;
    const int frameCount = maxSamples / out.hop;
    if (frameCount < 4)
        return out;

    out.fullRms.resize(frameCount);
    out.bassRms.resize(frameCount);

    // 2-pole lowpass at 170 Hz isolates bass kicks/drums from vocals and melody.
    const double rc = 1.0 / (2.0 * M_PI * 170.0);
    const double dt = 1.0 / static_cast<double>(sampleRate);
    const double alpha = dt / (rc + dt);
    double lp1 = 0.0;
    double lp2 = 0.0;

    const char *data = pcm16.constData();
    for (int f = 0; f < frameCount; ++f) {
        double sumFull = 0.0;
        double sumBass = 0.0;
        const int base = f * out.hop;
        for (int s = 0; s < out.hop; ++s) {
            qint16 sample = 0;
            std::memcpy(&sample, data + (base + s) * 2, sizeof(qint16));
            const double v = static_cast<double>(sample) / 32768.0;
            lp1 += alpha * (v - lp1);
            lp2 += alpha * (lp1 - lp2);
            sumFull += v * v;
            sumBass += lp2 * lp2;
        }
        const double rf = std::sqrt(sumFull / out.hop);
        const double rb = std::sqrt(sumBass / out.hop);
        out.fullRms[f] = rf;
        out.bassRms[f] = rb;
        if (rf > out.maxFull) out.maxFull = rf;
        if (rb > out.maxBass) out.maxBass = rb;
    }

    if (out.maxFull < 1e-4)
        return out;

    out.usingBass = (out.maxBass > 0.10 * out.maxFull && out.maxBass > 1e-4);
    out.activeRms = out.usingBass ? out.bassRms : out.fullRms;
    out.maxActive = out.usingBass ? out.maxBass : out.maxFull;

    out.flux.resize(frameCount);
    out.flux[0] = out.activeRms[0];
    for (int f = 1; f < frameCount; ++f)
        out.flux[f] = std::max(0.0, out.activeRms[f] - out.activeRms[f - 1]);

    return out;
}

} // namespace

double Backend::detectBeatDropFromPcm(const QByteArray &pcm16, int sampleRate, double maxDurationSec) {
    const PcmBeatAnalysis a = analyzePcmForBeats(pcm16, sampleRate, maxDurationSec);
    const int frameCount = a.activeRms.size();
    if (frameCount < 180 || a.maxActive < 1e-4)
        return 0.0;

    const QVector<double> &rms = a.activeRms;
    const double maxVal = a.maxActive;

    QVector<double> pref(frameCount + 1, 0.0);
    for (int f = 0; f < frameCount; ++f)
        pref[f + 1] = pref[f] + rms[f];

    const int win = std::max(1, static_cast<int>(std::lround(0.80 * a.framesPerSec)));
    const int scanEnd = std::min(frameCount - win, static_cast<int>(std::lround(10.0 * a.framesPerSec)));
    if (scanEnd <= win)
        return 0.0;

    // Normalize against peak 0.80s window energy (invariant to sustained bass vs punchy staccato kicks).
    double maxWinMean = 0.0;
    for (int f = 0; f + win <= frameCount; ++f) {
        const double m = (pref[f + win] - pref[f]) / win;
        if (m > maxWinMean)
            maxWinMean = m;
    }
    if (maxWinMean < 1e-4)
        return 0.0;

    int bestFrame = -1;
    double bestScore = 0.0;
    for (int f = win; f < scanEnd; ++f) {
        const double before = (pref[f] - pref[f - win]) / win;
        const double after = (pref[f + win] - pref[f]) / win;
        const double ratio = after / (before + 1e-4);
        if (before < 0.35 * maxWinMean && after > 0.45 * maxWinMean && ratio >= 2.2) {
            const double score = (after - before) * std::min(ratio, 10.0);
            if (score > bestScore) {
                bestScore = score;
                bestFrame = f;
            }
        }
    }

    if (bestFrame < 0)
        return 0.0;

    // Refine to exact rising edge of the first bass impact at the drop.
    const int rStart = std::max(0, bestFrame - static_cast<int>(std::lround(0.35 * a.framesPerSec)));
    const int rEnd = std::min(frameCount - 1, bestFrame + static_cast<int>(std::lround(0.50 * a.framesPerSec)));
    for (int k = rStart; k <= rEnd; ++k) {
        if (rms[k] >= 0.32 * maxVal)
            return static_cast<double>(k) / a.framesPerSec;
    }
    return static_cast<double>(bestFrame) / a.framesPerSec;
}

int Backend::estimateBpmFromPcm(const QByteArray &pcm16, int sampleRate, double maxDurationSec) {
    const PcmBeatAnalysis a = analyzePcmForBeats(pcm16, sampleRate, maxDurationSec);
    const int frameCount = a.flux.size();
    if (frameCount < 30 || a.maxActive < 1e-4)
        return 0;

    const double dropSec = detectBeatDropFromPcm(pcm16, sampleRate, maxDurationSec);
    int startFrame = (dropSec >= 0.8)
        ? std::max(0, static_cast<int>(std::lround((dropSec - 0.15) * a.framesPerSec)))
        : 0;
    if (frameCount - startFrame < 120)
        startFrame = 0;

    int bestBpm = 0;
    double bestScore = 0.0;
    for (int bpm = 72; bpm <= 175; ++bpm) {
        const double lagF = (60.0 / static_cast<double>(bpm)) * a.framesPerSec;
        const int lag0 = static_cast<int>(std::floor(lagF));
        const double frac = lagF - static_cast<double>(lag0);
        if (lag0 < 1 || startFrame + lag0 + 1 >= frameCount)
            continue;

        double ac = 0.0;
        const int firstI = startFrame + lag0 + 1;
        for (int i = firstI; i < frameCount; ++i) {
            const double prev = a.flux[i - lag0] * (1.0 - frac) + a.flux[i - lag0 - 1] * frac;
            ac += a.flux[i] * prev;
        }
        ac /= static_cast<double>(std::max(1, frameCount - firstI));

        // Perceptual tempo prior centered at 118 BPM prevents half/double-tempo octave errors.
        const double octDiff = std::log2(static_cast<double>(bpm) / 118.0);
        const double prior = std::exp(-0.5 * (octDiff / 0.55) * (octDiff / 0.55));
        const double score = ac * prior;
        if (score > bestScore) {
            bestScore = score;
            bestBpm = bpm;
        }
    }
    return bestScore > 1e-7 ? bestBpm : 0;
}

QList<double> Backend::detectBeatsFromPcm(const QByteArray &pcm16, int sampleRate,
                                          double minIntervalSec, double maxDurationSec) {
    QList<double> beats;
    const PcmBeatAnalysis a = analyzePcmForBeats(pcm16, sampleRate, maxDurationSec);
    const int frameCount = a.flux.size();
    if (frameCount < 4 || a.maxActive < 1e-4)
        return beats;

    const double totalDur = static_cast<double>(frameCount) / a.framesPerSec;
    const double dropSec = detectBeatDropFromPcm(pcm16, sampleRate, maxDurationSec);
    const int bpm = estimateBpmFromPcm(pcm16, sampleRate, maxDurationSec);

    if (bpm >= 72 && bpm <= 175) {
        const double period = 60.0 / static_cast<double>(bpm);
        const double searchStart = (dropSec >= 0.8) ? std::max(0.0, dropSec - 0.10) : 0.0;

        double bestPhi = 0.0;
        double bestPhaseScore = -1.0;
        for (double phi = 0.0; phi < period; phi += 0.005) {
            double t = phi;
            while (t < searchStart)
                t += period;
            double sc = 0.0;
            while (t < totalDur) {
                const int f = static_cast<int>(std::lround(t * a.framesPerSec));
                double localMax = 0.0;
                for (int df = -1; df <= 1; ++df) {
                    const int idx = f + df;
                    if (idx >= 0 && idx < frameCount && a.flux[idx] > localMax)
                        localMax = a.flux[idx];
                }
                sc += localMax;
                t += period;
            }
            if (sc > bestPhaseScore) {
                bestPhaseScore = sc;
                bestPhi = phi;
            }
        }

        // Locate active signal range so we never emit phantom beats in leading or trailing silence.
        int firstActive = 0;
        while (firstActive < frameCount && a.activeRms[firstActive] < 0.12 * a.maxActive)
            ++firstActive;
        int lastActive = frameCount - 1;
        while (lastActive > firstActive && a.activeRms[lastActive] < 0.12 * a.maxActive)
            --lastActive;
        const double firstActiveSec = static_cast<double>(firstActive) / a.framesPerSec;
        const double lastActiveSec = static_cast<double>(lastActive) / a.framesPerSec;

        double gridStart = bestPhi;
        if (dropSec >= 0.8) {
            const double snappedDrop = bestPhi + std::round((dropSec - bestPhi) / period) * period;
            gridStart = std::max(0.0, snappedDrop);
        } else {
            while (gridStart < firstActiveSec - 0.06)
                gridStart += period;
        }

        const double step = (period >= minIntervalSec * 0.85) ? period : period * std::ceil(minIntervalSec / period);
        const double gridEnd = std::min(totalDur, lastActiveSec + 0.12 * period);
        for (double t = gridStart; t <= gridEnd + 1e-6; t += step) {
            if (t >= 0.0)
                beats.append(std::round(t * 1000.0) / 1000.0);
        }
        if (beats.size() >= 2)
            return beats;
        beats.clear();
    }

    // Fallback adaptive onset peak picker for non-periodic percussive audio.
    const int winHalf = 40; // +-0.40s adaptive local window at 100 Hz
    const double safeMinInterval = std::max(0.12, minIntervalSec);
    double lastPeakStrength = -1.0;

    for (int f = 1; f + 1 < frameCount; ++f) {
        if (a.activeRms[f] < 0.12 * a.maxActive)
            continue;
        const double o = a.flux[f];
        if (o <= 0.0 || o < a.flux[f - 1] || o < a.flux[f + 1] ||
            (o == a.flux[f - 1] && o == a.flux[f + 1]))
            continue;

        const int wStart = std::max(0, f - winHalf);
        const int wEnd = std::min(frameCount - 1, f + winHalf);
        const int count = wEnd - wStart + 1;
        double sum = 0.0;
        for (int k = wStart; k <= wEnd; ++k)
            sum += a.flux[k];
        const double mean = sum / count;
        double varSum = 0.0;
        for (int k = wStart; k <= wEnd; ++k) {
            const double diff = a.flux[k] - mean;
            varSum += diff * diff;
        }
        const double sd = std::sqrt(varSum / count);
        if (o <= mean + 1.10 * sd)
            continue;

        const double t = static_cast<double>(f) / a.framesPerSec;
        if (beats.isEmpty() || (t - beats.last()) >= safeMinInterval) {
            beats.append(t);
            lastPeakStrength = o;
        } else if (o > lastPeakStrength) {
            beats.last() = t;
            lastPeakStrength = o;
        }
    }
    return beats;
}

bool Backend::hasPhotos() const {
    for (const ClipItem &c : m_clips) {
        if (c.isImage)
            return true;
    }
    return false;
}

int Backend::photoCount() const {
    int n = 0;
    for (const ClipItem &c : m_clips) {
        if (c.isImage)
            ++n;
    }
    return n;
}

QVariantList Backend::clips() const {
    QVariantList out;
    out.reserve(m_clips.size());
    const bool useXfade = (m_clips.size() >= 2 && !xfadeNameForTransition(m_clipTransition).isEmpty());
    double cursor = 0.0;
    for (int i = 0; i < m_clips.size(); ++i) {
        const ClipItem &c = m_clips.at(i);
        const double d = std::max(0.05, c.duration);
        const double visualStart = cursor;
        double overlap = 0.0;
        if (i > 0 && useXfade) {
            overlap = pairFadeDuration(m_clips.at(i - 1).duration, d, m_transitionDuration);
            cursor = std::max(0.0, cursor - overlap);
        }
        const double endSec = cursor + d;
        QVariantMap m;
        m.insert("path", c.path);
        m.insert("name", QFileInfo(c.path).fileName());
        m.insert("duration", c.duration);
        m.insert("startSec", cursor);
        m.insert("visualStartSec", visualStart);
        m.insert("endSec", endSec);
        m.insert("overlapSec", overlap);
        m.insert("width", c.width);
        m.insert("height", c.height);
        m.insert("hasAudio", c.hasAudio);
        m.insert("isImage", c.isImage);
        m.insert("thumbUrl", c.thumbUrl.isEmpty() && c.isImage ? QUrl::fromLocalFile(c.path) : c.thumbUrl);
        m.insert("resolution", (c.width > 0 && c.height > 0) ? QString("%1×%2").arg(c.width).arg(c.height) : QString());
        out.append(m);
        cursor = endSec;
    }
    return out;
}

QStringList Backend::clipPaths() const {
    QStringList out;
    out.reserve(m_clips.size());
    for (const ClipItem &c : m_clips)
        out.append(c.path);
    return out;
}

void Backend::setDefaultPhotoDuration(double seconds) {
    const double clamped = std::clamp(seconds, 0.08, 15.0);
    if (std::abs(clamped - m_defaultPhotoDuration) < 0.005)
        return;
    recordUndoSnapshot("defaultPhotoDur");
    m_defaultPhotoDuration = clamped;
    emit stateChanged();
}

void Backend::setClipTransition(const QString &transition) {
    const QString norm = isValidTransition(transition) ? transition : QString("cut");
    if (m_clipTransition == norm)
        return;
    recordUndoSnapshot();
    m_clipTransition = norm;
    recalcClipsMetadata(true);
    invalidatePreviewCache();
    emit clipsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
}

void Backend::setTransitionDuration(double seconds) {
    const double clamped = std::clamp(seconds, 0.15, 0.60);
    if (std::abs(clamped - m_transitionDuration) < 0.005)
        return;
    recordUndoSnapshot("transitionDur");
    m_transitionDuration = clamped;
    recalcClipsMetadata(true);
    invalidatePreviewCache();
    emit clipsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
}

void Backend::setPhotoMotion(const QString &motion) {
    const QString norm = isValidPhotoMotion(motion) ? motion : QString("none");
    if (m_photoMotion == norm)
        return;
    recordUndoSnapshot();
    m_photoMotion = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setHookEnabled(bool enabled) {
    if (m_hookEnabled == enabled)
        return;
    recordUndoSnapshot();
    m_hookEnabled = enabled;
    if (m_hookEnabled) {
        if (!m_clips.isEmpty() && m_clips.first().isImage) {
            m_clips[0].duration = std::clamp(m_beatDropSec, 0.08, 30.0);
            recalcClipsMetadata(true);
        }
        if (m_overlayTiming == "full" && !m_overlayText.trimmed().isEmpty())
            m_overlayTiming = "hook";
    }
    invalidatePreviewCache();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setBeatDropSec(double seconds) {
    const double clamped = std::clamp(seconds, 0.08, 30.0);
    const bool clip0NeedsSync = m_hookEnabled && !m_clips.isEmpty() && m_clips.first().isImage &&
                                std::abs(m_clips.first().duration - clamped) >= 0.005;
    if (std::abs(clamped - m_beatDropSec) < 0.005 && !clip0NeedsSync)
        return;
    recordUndoSnapshot("beatDropSec");
    m_beatDropSec = clamped;
    if (m_hookEnabled && !m_clips.isEmpty() && m_clips.first().isImage) {
        m_clips[0].duration = clamped;
        recalcClipsMetadata(true);
        emit clipsChanged();
        emit trimChanged();
        emit effectiveDurationChanged();
    }
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setBeatDropAtPlayhead(double playheadSec) {
    const double clamped = std::clamp(playheadSec, 0.08, 30.0);
    beginEditGroup();
    if (!m_hookEnabled)
        setHookEnabled(true);
    setBeatDropSec(clamped);
    endEditGroup();
    if (!m_beatTimestamps.isEmpty() && m_clips.size() >= 2)
        applyDetectedBeats(m_beatTimestamps, m_estimatedBpm);
}

void Backend::pickHookEditPhotos() {
    if (!m_picker)
        return;
    m_picker->openFiles(
        tr("Select Hook + Beat-Drop Photos (1st = Hook Intro)"),
        tr("Photo files"),
        {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp", "*.tif", "*.tiff"},
        m_lastVideoDir,
        [this](const QStringList &paths, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (paths.isEmpty())
                return;
            if (!setMediaPaths(paths))
                return;
            beginEditGroup();
            m_hookEnabled = true;
            m_beatDropSec = 2.50;
            m_aspectRatio = "3:4";
            m_reframeMode = "crop";
            m_colorPreset = "phonk";
            m_vignette = true;
            m_clipTransition = "flash";
            m_transitionDuration = 0.18;
            m_photoMotion = "zoom_punch";
            m_overlayPosition = "center";
            m_overlayStyle = "bold";
            m_overlaySize = "large";
            m_overlayTiming = "hook";
            m_defaultPhotoDuration = 0.62;
            for (int i = 0; i < m_clips.size(); ++i) {
                if (!m_clips[i].isImage)
                    continue;
                m_clips[i].duration = (i == 0) ? m_beatDropSec : m_defaultPhotoDuration;
            }
            recalcClipsMetadata(true);
            endEditGroup();
            invalidatePreviewCache();
            emit clipsChanged();
            emit trimChanged();
            emit effectiveDurationChanged();
            emit stateChanged();
        });
}

void Backend::setTransitionSfx(const QString &sfx) {
    const QString norm = isValidSfxType(sfx) ? sfx : QString("none");
    if (m_transitionSfx == norm)
        return;
    recordUndoSnapshot();
    m_transitionSfx = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setTransitionSfxPath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearTransitionSfx();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("SFX file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    recordUndoSnapshot();
    m_transitionSfxPath = absPath;
    m_transitionSfx = "custom";
    m_lastAudioDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

QString Backend::transitionSfxName() const {
    return m_transitionSfxPath.isEmpty() ? QString() : QFileInfo(m_transitionSfxPath).fileName();
}

void Backend::pickTransitionSfx() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Custom Transition SFX"),
        tr("Audio files"),
        {"*.wav", "*.mp3", "*.m4a", "*.flac", "*.ogg", "*.opus", "*.aac"},
        m_lastAudioDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setTransitionSfxPath(path);
        });
}

void Backend::clearTransitionSfx() {
    if (m_transitionSfx == "none" && m_transitionSfxPath.isEmpty())
        return;
    recordUndoSnapshot();
    m_transitionSfx = "none";
    m_transitionSfxPath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSfxVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_sfxVolume) < 0.005)
        return;
    recordUndoSnapshot("sfxVol");
    m_sfxVolume = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

QVariantList Backend::sfxHits() const {
    QVariantList out;
    out.reserve(m_sfxHits.size());
    for (const SfxHit &h : m_sfxHits) {
        QVariantMap m;
        m.insert("id", h.id);
        m.insert("type", h.type);
        m.insert("timestamp", h.timestamp);
        m.insert("volume", h.volume);
        m.insert("customPath", h.customPath);
        m.insert("customName", h.customPath.isEmpty() ? QString() : QFileInfo(h.customPath).fileName());
        out.append(m);
    }
    return out;
}

QString Backend::addSfxHit(const QString &type, double timestampSec, double volume, const QString &customPath) {
    const QString normType = (isValidSfxType(type) && type != "none") ? type : QString("whoosh");
    QString cleanCustom;
    if (normType == "custom") {
        cleanCustom = normalizePath(customPath);
        if (cleanCustom.isEmpty() || !QFileInfo::exists(cleanCustom)) {
            m_errorText = tr("SFX file not found: %1").arg(cleanCustom);
            emit stateChanged();
            return {};
        }
        cleanCustom = QFileInfo(cleanCustom).absoluteFilePath();
    }

    SfxHit hit;
    hit.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    hit.type = normType;
    const double maxT = m_videoDuration > 0.05 ? m_videoDuration : std::max(0.0, timestampSec);
    hit.timestamp = std::clamp(timestampSec, 0.0, maxT);
    hit.volume = std::clamp(volume, 0.0, 1.0);
    hit.customPath = cleanCustom;

    recordUndoSnapshot();
    m_sfxHits.append(hit);
    std::sort(m_sfxHits.begin(), m_sfxHits.end(), [](const SfxHit &a, const SfxHit &b) {
        return a.timestamp < b.timestamp;
    });
    invalidatePreviewCache();
    emit sfxHitsChanged();
    emit stateChanged();
    return hit.id;
}

void Backend::removeSfxHit(const QString &id) {
    for (int i = 0; i < m_sfxHits.size(); ++i) {
        if (m_sfxHits.at(i).id == id) {
            recordUndoSnapshot();
            m_sfxHits.removeAt(i);
            invalidatePreviewCache();
            emit sfxHitsChanged();
            emit stateChanged();
            return;
        }
    }
}

void Backend::clearSfxHits() {
    if (m_sfxHits.isEmpty())
        return;
    recordUndoSnapshot();
    m_sfxHits.clear();
    invalidatePreviewCache();
    emit sfxHitsChanged();
    emit stateChanged();
}

QVariantList Backend::beatTimestamps() const {
    QVariantList out;
    out.reserve(m_beatTimestamps.size());
    for (double t : m_beatTimestamps)
        out.append(t);
    return out;
}

QStringList Backend::buildBeatDetectArgs() const {
    const double maxWin = std::clamp(std::max(15.0, m_clips.size() * 3.0), 15.0, 60.0);
    QStringList args{"-v", "error"};
    if (m_audioStart > 0.01)
        args << "-ss" << QString::number(m_audioStart, 'f', 3);
    args << "-i" << m_audioPath
         << "-t" << QString::number(maxWin, 'f', 2)
         << "-vn" << "-ac" << "1" << "-ar" << "4000" << "-f" << "s16le" << "-";
    return args;
}

void Backend::setBeatsPerCut(int beats) {
    const int norm = (beats >= 4) ? 4 : (beats >= 2 ? 2 : 1);
    if (norm == m_beatsPerCut && std::abs(m_beatMultiplier - static_cast<double>(norm)) < 0.01)
        return;
    m_beatsPerCut = norm;
    m_beatMultiplier = static_cast<double>(norm);
    if (!m_beatTimestamps.isEmpty() && m_clips.size() >= 2) {
        applyDetectedBeats(m_beatTimestamps, m_estimatedBpm, -1.0);
        return;
    }
    emit stateChanged();
}

void Backend::setBeatMultiplier(double mult) {
    static constexpr double kAllowed[] = {0.2, 0.25, 0.5, 1.0, 2.0, 4.0};
    double snapped = 1.0;
    double bestDist = 1e9;
    for (double v : kAllowed) {
        const double d = std::abs(mult - v);
        if (d < bestDist) {
            bestDist = d;
            snapped = v;
        }
    }
    if (std::abs(snapped - m_beatMultiplier) < 0.005)
        return;
    m_beatMultiplier = snapped;
    m_beatsPerCut = (snapped >= 3.5) ? 4 : (snapped >= 1.5 ? 2 : 1);
    if (!m_beatTimestamps.isEmpty() && m_clips.size() >= 2) {
        applyDetectedBeats(m_beatTimestamps, m_estimatedBpm, -1.0);
        return;
    }
    emit stateChanged();
}

void Backend::applyDetectedBeats(const QList<double> &beats, int estimatedBpm, double detectedDropSec) {
    m_beatTimestamps = beats;
    if (estimatedBpm > 0)
        m_estimatedBpm = estimatedBpm;
    if (detectedDropSec >= 0.0)
        m_detectedDropSec = detectedDropSec;

    if (m_clips.size() >= 2 && !beats.isEmpty()) {
        // When a clear vocal-intro -> bass-drop transition is freshly detected, auto-lock Hook Clip #0
        // right up to the snapped drop beat so the drop kicks hit on Clip #1!
        if (detectedDropSec >= 0.8 && m_clips.first().isImage) {
            double snappedDrop = detectedDropSec;
            double bestDist = 0.16;
            for (double b : beats) {
                const double dist = std::abs(b - detectedDropSec);
                if (dist < bestDist) {
                    bestDist = dist;
                    snappedDrop = b;
                }
            }
            m_detectedDropSec = snappedDrop;
            if (!m_hookEnabled || std::abs(m_beatDropSec - 2.5) < 0.02) {
                m_hookEnabled = true;
                m_beatDropSec = std::clamp(snappedDrop, 0.5, 15.0);
            }
        }

        // When Hook mode is active, Clip #0 holds cleanly until beatDropSec,
        // and only beats at or after beatDropSec pace the Drop Montage clips (#1..N-1).
        const bool lockHook = m_hookEnabled && m_clips.first().isImage;
        const double dropAnchor = lockHook ? std::clamp(m_beatDropSec, 0.08, 30.0) : 0.0;
        const double mult = std::clamp(m_beatMultiplier, 0.2, 4.0);
        const double maxClipDur = (mult >= 3.5) ? 8.0 : (mult >= 1.5 ? 6.0 : 4.0);
        const bool useXfade = !xfadeNameForTransition(m_clipTransition).isEmpty();

        QList<double> intervals;
        double medianInterval = 0.5 * mult;

        if (m_estimatedBpm >= 72 && m_estimatedBpm <= 175) {
            // Phase-locked BPM pacing: exact sub-beat (0.10s strobe, 1/4x, 1/2x) or multi-beat (1x, 2x, 4x) grid.
            const double beatPeriod = 60.0 / static_cast<double>(m_estimatedBpm);
            const double step = (mult <= 0.21)
                ? std::clamp(beatPeriod * 0.2, 0.08, 0.15)
                : std::clamp(beatPeriod * mult, 0.08, maxClipDur);
            medianInterval = step;
        } else {
            QList<double> rawCuts;
            for (double b : beats) {
                if (lockHook) {
                    if (b >= dropAnchor + 0.18)
                        rawCuts.append(b - dropAnchor);
                } else {
                    if (b >= 0.22)
                        rawCuts.append(b);
                }
            }
            if (rawCuts.isEmpty()) {
                for (double b : beats) {
                    if (b >= 0.22)
                        rawCuts.append(b);
                }
            }
            if (rawCuts.isEmpty())
                rawCuts = beats;

            QList<double> cuts;
            const int group = std::max(1, m_beatsPerCut);
            if (group > 1 && rawCuts.size() >= group) {
                for (int i = group - 1; i < rawCuts.size(); i += group)
                    cuts.append(rawCuts.at(i));
            }
            if (cuts.isEmpty())
                cuts = rawCuts;

            if (!cuts.isEmpty()) {
                intervals.append(std::clamp(cuts.first() * std::min(1.0, mult), 0.08, maxClipDur));
                for (int i = 1; i < cuts.size(); ++i)
                    intervals.append(std::clamp((cuts.at(i) - cuts.at(i - 1)) * std::min(1.0, mult), 0.08, maxClipDur));
            }
            if (!intervals.isEmpty()) {
                QList<double> sorted = intervals;
                std::sort(sorted.begin(), sorted.end());
                medianInterval = sorted.at(sorted.size() / 2);
            }
        }

        recordUndoSnapshot();
        m_defaultPhotoDuration = std::clamp(medianInterval, 0.08, 15.0);
        int ivIdx = 0;
        for (int i = 0; i < m_clips.size(); ++i) {
            if (!m_clips[i].isImage)
                continue;
            if (lockHook && i == 0) {
                m_clips[0].duration = dropAnchor;
                continue;
            }
            double dur = (ivIdx < intervals.size()) ? intervals.at(ivIdx) : medianInterval;
            // Compensate for xfade overlap when xfade is active and clip is long enough for transitions.
            if (useXfade && i > 0 && dur > 0.22)
                dur = std::clamp(dur + std::min(m_transitionDuration, dur * 0.45) * 0.5, 0.08, maxClipDur);
            m_clips[i].duration = std::clamp(dur, 0.08, maxClipDur);
            ++ivIdx;
        }
        recalcClipsMetadata(true);
        invalidatePreviewCache();
        if (m_estimatedBpm > 0 && lockHook && m_detectedDropSec >= 0.8) {
            m_statusText = tr("Synced %n clips (%1 BPM · drop %2s · %3s/cut)", "", m_clips.size())
                               .arg(m_estimatedBpm)
                               .arg(m_beatDropSec, 0, 'f', 2)
                               .arg(medianInterval, 0, 'f', 2);
        } else if (m_estimatedBpm > 0) {
            m_statusText = tr("Synced %n clips (%1 BPM · %2s/cut)", "", m_clips.size())
                               .arg(m_estimatedBpm)
                               .arg(medianInterval, 0, 'f', 2);
        } else {
            m_statusText = tr("Synced %n clips to beat (%1s avg)", "", m_clips.size())
                               .arg(medianInterval, 0, 'f', 2);
        }
        m_errorText.clear();
        emit clipsChanged();
        emit trimChanged();
        emit effectiveDurationChanged();
    }
    emit beatsChanged();
    emit stateChanged();
}

void Backend::fillClipsToAudio() {
    if (!hasAudio() || !hasPhotos() || m_clips.size() < 2)
        return;

    const double targetDur = std::max(0.5, m_audioDuration - m_audioStart);
    if (m_videoDuration >= targetDur - 0.04) {
        m_statusText = tr("Timeline already fills the audio track.");
        emit stateChanged();
        return;
    }

    const int startIdx = (m_hookEnabled && m_clips.first().isImage) ? 1 : 0;
    QList<ClipItem> pool;
    for (int i = startIdx; i < m_clips.size(); ++i) {
        if (m_clips.at(i).isImage)
            pool.append(m_clips.at(i));
    }
    if (pool.isEmpty())
        return;

    recordUndoSnapshot();
    const bool useXfade = !xfadeNameForTransition(m_clipTransition).isEmpty();
    auto computeCurrentTotal = [&]() -> double {
        double total = 0.0;
        for (int i = 0; i < m_clips.size(); ++i) {
            if (i > 0 && useXfade) {
                const double prevDur = std::max(0.08, m_clips.at(i - 1).duration);
                const double curDur = std::max(0.08, m_clips.at(i).duration);
                total -= std::min({m_transitionDuration, prevDur * 0.45, curDur * 0.45});
            }
            total += std::max(0.08, m_clips.at(i).duration);
        }
        return total;
    };

    double curTotal = computeCurrentTotal();
    int poolIdx = 0;
    constexpr int kMaxFilledClips = 160;
    while (curTotal < targetDur - 0.04 && m_clips.size() < kMaxFilledClips) {
        ClipItem next = pool.at(poolIdx % pool.size());
        ++poolIdx;
        const double remaining = targetDur - curTotal;
        const double prevDur = std::max(0.08, m_clips.last().duration);
        double overlap = useXfade ? std::min({m_transitionDuration, prevDur * 0.45, next.duration * 0.45}) : 0.0;
        const double netAdd = std::max(0.05, next.duration - overlap);
        if (netAdd > remaining + 0.04) {
            // Trim final photo cleanly to end right on the song end.
            const double trimmed = std::max(0.08, remaining + (useXfade ? std::min(overlap, remaining * 0.4) : 0.0));
            next.duration = trimmed;
        }
        m_clips.append(next);
        curTotal = computeCurrentTotal();
    }

    recalcClipsMetadata(true);
    invalidatePreviewCache();
    m_statusText = tr("Filled song to %1s (%n clips)", "", m_clips.size()).arg(m_videoDuration, 0, 'f', 1);
    m_errorText.clear();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::syncClipsToBeats() {
    if (!hasAudio() || m_clips.size() < 2 || m_ffmpegBin.isEmpty() || m_exporting || m_detectingBeats)
        return;
    if (m_beatProcess.state() != QProcess::NotRunning) {
        m_beatProcess.blockSignals(true);
        m_beatProcess.kill();
        m_beatProcess.waitForFinished(1000);
        m_beatProcess.blockSignals(false);
    }
    m_detectingBeats = true;
    m_statusText = tr("Detecting audio beats…");
    m_errorText.clear();
    emit beatsChanged();
    emit stateChanged();
    m_beatProcess.start(m_ffmpegBin, buildBeatDetectArgs());
}

bool Backend::syncClipsToBeatsSync(QString *errorOut) {
    if (!hasAudio() || m_clips.size() < 2 || m_ffmpegBin.isEmpty()) {
        if (errorOut) *errorOut = tr("Load an audio track and at least 2 clips or photos to beat-sync.");
        return false;
    }
    QProcess proc;
    proc.start(m_ffmpegBin, buildBeatDetectArgs());
    if (!proc.waitForFinished(30000) || proc.exitCode() != 0) {
        if (errorOut) *errorOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return false;
    }
    const QByteArray rawPcm = proc.readAllStandardOutput();
    const double dropSec = detectBeatDropFromPcm(rawPcm, 4000, 60.0);
    const int bpm = estimateBpmFromPcm(rawPcm, 4000, 60.0);
    const QList<double> beats = detectBeatsFromPcm(rawPcm, 4000, 0.28, 60.0);
    if (beats.isEmpty()) {
        if (errorOut) *errorOut = tr("No clear beats detected in audio.");
        return false;
    }
    applyDetectedBeats(beats, bpm, dropSec);
    return true;
}

void Backend::recalcClipsMetadata(bool resetTrim) {
    if (m_clips.isEmpty()) {
        m_videoPath.clear();
        m_videoDuration = 0.0;
        m_videoWidth = 0;
        m_videoHeight = 0;
        m_videoHasAudio = false;
        m_videoResolution.clear();
        m_videoThumbUrl = QUrl();
        m_videoTrimStart = 0.0;
        m_videoTrimEnd = 0.0;
        return;
    }

    const ClipItem &first = m_clips.first();
    const bool firstChanged = (m_videoPath != first.path);
    m_videoPath = first.path;
    int canvasW = first.width;
    int canvasH = first.height;
    if (hasPhotos())
        computePhotoCanvasSize(canvasW, canvasH, &canvasW, &canvasH);
    m_videoWidth = canvasW;
    m_videoHeight = canvasH;
    m_videoResolution = (canvasW > 0 && canvasH > 0)
        ? QString("%1×%2").arg(canvasW).arg(canvasH)
        : QString();

    double totalDur = 0.0;
    bool anyAudio = false;
    const bool useXfade = (m_clips.size() >= 2 && !xfadeNameForTransition(m_clipTransition).isEmpty());
    for (int i = 0; i < m_clips.size(); ++i) {
        const ClipItem &c = m_clips.at(i);
        const double d = std::max(0.05, c.duration);
        if (i == 0) {
            totalDur = d;
        } else if (useXfade) {
            const double fadeD = pairFadeDuration(m_clips.at(i - 1).duration, d, m_transitionDuration);
            totalDur = std::max(0.0, totalDur - fadeD) + d;
        } else {
            totalDur += d;
        }
        if (c.hasAudio && !c.isImage)
            anyAudio = true;
    }

    m_videoDuration = std::max(0.1, totalDur);
    m_videoHasAudio = anyAudio;
    if (resetTrim) {
        m_videoTrimStart = 0.0;
        m_videoTrimEnd = m_videoDuration;
    } else {
        m_videoTrimStart = std::clamp(m_videoTrimStart, 0.0, m_videoDuration);
        m_videoTrimEnd = std::clamp(m_videoTrimEnd, m_videoTrimStart, m_videoDuration);
    }
    if (m_speedRampEnabled)
        clampRampToTrim();
    if (firstChanged)
        generateThumbnail(m_videoPath);
}

void Backend::pickPhotos() {
    if (!m_picker)
        return;
    m_picker->openFiles(
        tr("Add Photos"),
        tr("Photo files"),
        {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp", "*.tif", "*.tiff"},
        m_lastVideoDir,
        [this](const QStringList &paths, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!paths.isEmpty())
                addClips(paths);
        });
}

void Backend::pickAdditionalClip() {
    if (!m_picker)
        return;
    m_picker->openFiles(
        tr("Add Clips or Photos"),
        tr("Video & Photo files"),
        {"*.mp4", "*.mov", "*.mkv", "*.webm", "*.m4v", "*.avi",
         "*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp", "*.tif", "*.tiff"},
        m_lastVideoDir,
        [this](const QStringList &paths, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!paths.isEmpty())
                addClips(paths);
        });
}

bool Backend::setMediaPaths(const QStringList &pathsOrUrls) {
    if (pathsOrUrls.isEmpty())
        return false;
    bool loadedFirst = false;
    for (const QString &p : pathsOrUrls) {
        if (!loadedFirst) {
            if (setVideoPath(p))
                loadedFirst = true;
        } else {
            addClip(p);
        }
    }
    return loadedFirst;
}

bool Backend::addClips(const QStringList &pathsOrUrls) {
    if (pathsOrUrls.isEmpty())
        return false;
    bool anyAdded = false;
    beginEditGroup();
    for (const QString &p : pathsOrUrls) {
        if (addClip(p))
            anyAdded = true;
    }
    endEditGroup();
    return anyAdded;
}

bool Backend::addClip(const QString &pathOrUrl) {
    if (!hasVideo())
        return setVideoPath(pathOrUrl);

    const QString path = normalizePath(pathOrUrl);
    if (path.isEmpty())
        return false;

    const MediaProbe info = probeFile(m_ffprobeBin, path);
    if (!info.ok || !info.hasVideo) {
        m_errorText = info.error.isEmpty()
            ? tr("%1 has no video stream.").arg(QFileInfo(path).fileName())
            : info.error;
        emit stateChanged();
        return false;
    }

    recordUndoSnapshot();
    ClipItem item;
    item.path = QFileInfo(path).absoluteFilePath();
    item.isImage = info.isImage;
    item.duration = info.isImage ? m_defaultPhotoDuration : std::max(0.1, info.duration);
    item.width = info.width;
    item.height = info.height;
    item.hasAudio = !info.isImage && info.hasAudio;
    if (info.isImage)
        item.thumbUrl = QUrl::fromLocalFile(item.path);
    m_clips.append(item);
    m_lastVideoDir = QFileInfo(item.path).absolutePath();

    recalcClipsMetadata(true);
    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    m_outputPath.clear();
    m_errorText.clear();
    emit clipsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    return true;
}

void Backend::setClipDuration(int index, double seconds) {
    if (index < 0 || index >= m_clips.size())
        return;
    const double clamped = std::clamp(seconds, 0.08, 30.0);
    if (std::abs(m_clips[index].duration - clamped) < 0.005)
        return;
    recordUndoSnapshot(QString("clipDur_%1").arg(index));
    m_clips[index].duration = clamped;
    if (index == 0 && m_hookEnabled && m_clips[0].isImage)
        m_beatDropSec = clamped;
    recalcClipsMetadata(true);
    invalidatePreviewCache();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setClipEndAtTime(int index, double endSeconds) {
    if (index < 0 || index >= m_clips.size() || !m_clips[index].isImage)
        return;
    const QVariantList list = clips();
    if (index >= list.size())
        return;
    const double startSec = list.at(index).toMap().value("startSec").toDouble();
    const double targetDur = std::clamp(endSeconds - startSec, 0.08, 30.0);
    setClipDuration(index, targetDur);
}

void Backend::rollClipBoundary(int leftIndex, double deltaSeconds) {
    if (leftIndex < 0 || leftIndex + 1 >= m_clips.size())
        return;
    if (!m_clips[leftIndex].isImage || !m_clips[leftIndex + 1].isImage)
        return;
    const double curL = m_clips[leftIndex].duration;
    const double curR = m_clips[leftIndex + 1].duration;
    const double minDelta = std::max(0.08 - curL, curR - 30.0);
    const double maxDelta = std::min(30.0 - curL, curR - 0.08);
    const double d = std::clamp(deltaSeconds, minDelta, maxDelta);
    if (std::abs(d) < 0.005)
        return;
    recordUndoSnapshot(QString("rollClip_%1").arg(leftIndex));
    m_clips[leftIndex].duration = curL + d;
    m_clips[leftIndex + 1].duration = curR - d;
    if (leftIndex == 0 && m_hookEnabled)
        m_beatDropSec = m_clips[0].duration;
    recalcClipsMetadata(true);
    invalidatePreviewCache();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::applyUniformPhotoDuration(double seconds) {
    const double clamped = std::clamp(seconds, 0.08, 15.0);
    beginEditGroup();
    bool changedAny = (std::abs(m_defaultPhotoDuration - clamped) >= 0.005);
    if (changedAny) {
        recordUndoSnapshot("uniformPhotoDur");
        m_defaultPhotoDuration = clamped;
    }
    for (int i = 0; i < m_clips.size(); ++i) {
        // Keep Clip #0 locked to beatDropSec when Hook + Beat-Drop mode is active.
        if (m_hookEnabled && i == 0)
            continue;
        ClipItem &c = m_clips[i];
        if (c.isImage && std::abs(c.duration - clamped) >= 0.005) {
            if (!changedAny) {
                recordUndoSnapshot("uniformPhotoDur");
                changedAny = true;
            }
            c.duration = clamped;
        }
    }
    endEditGroup();
    if (!changedAny)
        return;
    recalcClipsMetadata(true);
    invalidatePreviewCache();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::removeClip(int index) {
    if (index < 0 || index >= m_clips.size())
        return;
    if (m_clips.size() > 1)
        recordUndoSnapshot();
    m_clips.removeAt(index);
    if (m_clips.isEmpty()) {
        recalcClipsMetadata(true);
        m_masks.clear();
        m_effectLayers.clear();
        m_sfxHits.clear();
        m_beatTimestamps.clear();
        m_estimatedBpm = 0;
        m_detectedDropSec = 0.0;
        m_beatMultiplier = 1.0;
        m_undoStack.clear();
        m_redoStack.clear();
        invalidateSilenceAnalysis();
        invalidatePreviewCache();
        emit clipsChanged();
        emit sfxHitsChanged();
        emit beatsChanged();
        emit masksChanged();
        emit effectLayersChanged();
        emit historyChanged();
        emit stateChanged();
        emit trimChanged();
        emit effectiveDurationChanged();
        return;
    }
    recalcClipsMetadata(true);
    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    emit clipsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
}

void Backend::moveClip(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_clips.size() ||
        toIndex < 0 || toIndex >= m_clips.size() || fromIndex == toIndex)
        return;
    recordUndoSnapshot();
    m_clips.move(fromIndex, toIndex);
    recalcClipsMetadata(true);
    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    emit clipsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
}

// --- Duration & Edit Queries ---

double Backend::computeTrimmedDuration(const ExportOptions &opts) {
    if (opts.videoDuration <= 0.0)
        return 0.0;
    const double start = std::clamp(opts.videoTrimStart, 0.0, opts.videoDuration);
    const double end = (opts.videoTrimEnd > start)
        ? std::min(opts.videoDuration, opts.videoTrimEnd)
        : opts.videoDuration;
    return std::max(0.0, end - start);
}

double Backend::computeEffectiveDuration(const ExportOptions &opts) {
    const double baseDur = computePreSpeedDuration(opts);
    if (baseDur <= 0.0)
        return 0.0;

    const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
    double spedDur = baseDur / baseSpeed;

    const QList<SpeedSegment> segs = buildSpeedSegments(opts);
    if (!segs.isEmpty()) {
        spedDur = 0.0;
        for (const SpeedSegment &seg : segs)
            spedDur += std::max(0.0, seg.end - seg.start) / seg.speed;
    }

    if (opts.playbackMode == "boomerang")
        spedDur *= 2.0;

    const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
    const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
    return spedDur + fStart + fEnd;
}

bool Backend::hasVideoEdits(const ExportOptions &opts) {
    if (opts.clipPaths.size() >= 2 || anyClipIsImage(opts))
        return true;
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    if (trimmed || !opts.masks.isEmpty() || !opts.effectLayers.isEmpty() || opts.enhanceVideo)
        return true;
    if (opts.removeSilence && !opts.keptSegments.isEmpty())
        return true;
    if (std::abs(opts.playbackSpeed - 1.0) > 0.005)
        return true;
    if (opts.speedRampEnabled && !buildSpeedSegments(opts).isEmpty())
        return true;
    if (opts.aspectRatio != "original" && !opts.aspectRatio.isEmpty())
        return true;
    if (opts.flipHorizontal || (opts.rotateDegrees % 360) != 0)
        return true;
    if (opts.videoFadeIn || opts.videoFadeOut)
        return true;
    if (opts.colorPreset != "none" && !opts.colorPreset.isEmpty())
        return true;
    if (hasCustomColorAdjustments(opts))
        return true;
    if (opts.vignette)
        return true;
    if (opts.videoEffect != "none" && !opts.videoEffect.isEmpty())
        return true;
    if (opts.filmGrain > 0.01 || opts.chromaShift > 0.01 || opts.bloomAmount > 0.01 || opts.blurAmount > 0.01)
        return true;
    if (opts.cinemaBars || (opts.frameStyle != "none" && !opts.frameStyle.isEmpty()))
        return true;
    if (opts.zoomLevel > 1.01 || (opts.cameraMotion != "none" && !opts.cameraMotion.isEmpty()))
        return true;
    if (opts.playbackMode == "reverse" || opts.playbackMode == "boomerang")
        return true;
    if (opts.freezeStartSec > 0.01 || opts.freezeEndSec > 0.01)
        return true;
    if (opts.stabilizeVideo)
        return true;
    if (!opts.overlayText.trimmed().isEmpty() || !opts.subtitlePath.trimmed().isEmpty() ||
        !opts.hookImagePath.trimmed().isEmpty() || !opts.emblemPath.trimmed().isEmpty())
        return true;
    if (opts.exportFormat == "gif" || targetMbForFormat(opts.exportFormat, opts.targetSizeMb) > 0)
        return true;
    return false;
}

bool Backend::losslessVideo() const {
    return !hasVideoEdits(currentExportOptions({}));
}

int Backend::activeEditCount() const {
    int count = 0;
    if (std::abs(m_playbackSpeed - 1.0) > 0.005) ++count;
    if (m_speedRampEnabled) ++count;
    if (m_aspectRatio != "original") ++count;
    if (m_flipHorizontal) ++count;
    if (m_rotateDegrees != 0) ++count;
    if (m_videoFadeIn || m_videoFadeOut) ++count;
    if (m_colorPreset != "none") ++count;
    if (std::abs(m_colorBrightness) > 0.005 || std::abs(m_colorContrast) > 0.005 ||
        std::abs(m_colorSaturation) > 0.005 || std::abs(m_colorWarmth) > 0.005 ||
        std::abs(m_colorGamma) > 0.005 || std::abs(m_sharpenAmount) > 0.01) ++count;
    if (!m_lutPath.trimmed().isEmpty()) ++count;
    if (m_vignette) ++count;
    if (m_videoEffect != "none") ++count;
    count += m_effectLayers.size();
    if (m_filmGrain > 0.01) ++count;
    if (m_chromaShift > 0.01) ++count;
    if (m_bloomAmount > 0.01) ++count;
    if (m_blurAmount > 0.01) ++count;
    if (m_cinemaBars) ++count;
    if (m_frameStyle != "none") ++count;
    if (m_zoomLevel > 1.01) ++count;
    if (m_cameraMotion != "none") ++count;
    if (m_clipTransition != "cut" && m_clips.size() >= 2) ++count;
    if (m_photoMotion != "none" && hasPhotos()) ++count;
    if (m_transitionSfx != "none" && m_clips.size() >= 2) ++count;
    count += m_sfxHits.size();
    if (m_playbackMode != "normal") ++count;
    if (m_freezeStartSec > 0.01 || m_freezeEndSec > 0.01) ++count;
    if (m_stabilizeVideo) ++count;
    if (m_removeSilence) ++count;
    if (m_cleanSpeech) ++count;
    if (m_autoDuck) ++count;
    if (m_audioEffect != "none") ++count;
    if (m_audioPitch != 0 || std::abs(m_audioBass) > 0.1 || std::abs(m_audioTreble) > 0.1) ++count;
    if (!m_overlayText.trimmed().isEmpty()) ++count;
    if (!m_hookImagePath.trimmed().isEmpty()) ++count;
    if (!m_emblemPath.trimmed().isEmpty()) ++count;
    if (!m_subtitlePath.trimmed().isEmpty()) ++count;
    if (m_useHardwareEncode && hwEncoderAvailable()) ++count;
    return count;
}

bool Backend::hasHeavyEffects() const {
    if (m_clips.size() >= 2 || hasPhotos())
        return true;
    if (!m_sfxHits.isEmpty() || m_transitionSfx != "none")
        return true;
    if (!m_masks.isEmpty())
        return true;
    if (!m_effectLayers.isEmpty())
        return true;
    if (m_removeSilence)
        return true;
    if (!m_lutPath.trimmed().isEmpty())
        return true;
    if (m_videoEffect == "pixel" || m_videoEffect == "sketch" || m_videoEffect == "trails" || m_videoEffect == "dreamy")
        return true;
    if (m_bloomAmount > 0.01 || m_cameraMotion != "none")
        return true;
    if (m_smoothSlowMo == "optical" && (m_playbackSpeed < 0.99 || m_speedRampEnabled))
        return true;
    if (m_stabilizeVideo)
        return true;
    if (m_playbackMode == "reverse" || m_playbackMode == "boomerang")
        return true;
    if (!m_subtitlePath.trimmed().isEmpty())
        return true;
    return false;
}

double Backend::trimmedDuration() const {
    if (m_videoDuration <= 0.0)
        return 0.0;
    const double end = m_videoTrimEnd > m_videoTrimStart ? m_videoTrimEnd : m_videoDuration;
    return std::max(0.0, end - m_videoTrimStart);
}

double Backend::effectiveDuration() const {
    return computeEffectiveDuration(currentExportOptions({}));
}

bool Backend::hasVideoTrim() const {
    if (m_videoDuration <= 0.1)
        return false;
    return m_videoTrimStart > 0.05 || (m_videoTrimEnd > 0.0 && m_videoTrimEnd < m_videoDuration - 0.05);
}

void Backend::clampRampToTrim() {
    const double dur = trimmedDuration();
    if (dur <= 0.2) {
        m_rampStart = 0.0;
        m_rampEnd = 0.0;
        return;
    }
    const double minSpan = std::min(0.25, dur);
    if (m_rampEnd <= m_rampStart + 0.05 || m_rampEnd > dur) {
        if (m_rampStart <= 0.01 && m_rampEnd <= 0.01) {
            m_rampStart = dur * 0.30;
            m_rampEnd = std::max(m_rampStart + minSpan, dur * 0.65);
        }
        m_rampStart = std::clamp(m_rampStart, 0.0, std::max(0.0, dur - minSpan));
        m_rampEnd = std::clamp(m_rampEnd, m_rampStart + minSpan, dur);
    }
}

void Backend::setVideoTrimStart(double seconds) {
    setVideoTrim(seconds, m_videoTrimEnd > 0.0 ? m_videoTrimEnd : m_videoDuration);
}

void Backend::setVideoTrimEnd(double seconds) {
    setVideoTrim(m_videoTrimStart, seconds);
}

void Backend::setVideoTrim(double startSeconds, double endSeconds) {
    if (m_videoDuration <= 0.0)
        return;

    const double minSpan = std::min(0.5, m_videoDuration);
    double s = std::clamp(startSeconds, 0.0, std::max(0.0, m_videoDuration - minSpan));
    double e = std::clamp(endSeconds, minSpan, m_videoDuration);
    if (e - s < minSpan) {
        if (std::abs(s - m_videoTrimStart) > std::abs(e - m_videoTrimEnd))
            s = std::max(0.0, e - minSpan);
        else
            e = std::min(m_videoDuration, s + minSpan);
    }

    if (std::abs(s - m_videoTrimStart) < 0.01 && std::abs(e - m_videoTrimEnd) < 0.01)
        return;

    recordUndoSnapshot("trim");
    const bool wasLossless = losslessVideo();
    m_videoTrimStart = s;
    m_videoTrimEnd = e;
    clampRampToTrim();
    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    emit trimChanged();
    emit effectiveDurationChanged();
    if (wasLossless != losslessVideo() || m_speedRampEnabled)
        emit stateChanged();
}

void Backend::resetVideoTrim() {
    if (m_videoDuration <= 0.0)
        return;
    setVideoTrim(0.0, m_videoDuration);
}

void Backend::setAudioStart(double seconds) {
    const double maxStart = std::max(0.0, m_audioDuration - 0.5);
    const double clamped = std::clamp(seconds, 0.0, maxStart);
    if (std::abs(clamped - m_audioStart) < 0.01)
        return;
    m_audioStart = clamped;
    emit audioStartChanged();
}

void Backend::setOriginalVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (std::abs(clamped - m_originalVolume) < 0.005)
        return;
    recordUndoSnapshot("origVol");
    m_originalVolume = clamped;
    emit stateChanged();
}

void Backend::setNewAudioVolume(double volume) {
    const double clamped = std::clamp(volume, 0.0, 1.5);
    if (std::abs(clamped - m_newAudioVolume) < 0.005)
        return;
    recordUndoSnapshot("newVol");
    m_newAudioVolume = clamped;
    emit stateChanged();
}

void Backend::setFadeIn(bool enabled) {
    if (m_fadeIn == enabled)
        return;
    recordUndoSnapshot();
    m_fadeIn = enabled;
    emit stateChanged();
}

void Backend::setFadeOut(bool enabled) {
    if (m_fadeOut == enabled)
        return;
    recordUndoSnapshot();
    m_fadeOut = enabled;
    emit stateChanged();
}

void Backend::setNormalizeLoudness(bool enabled) {
    if (m_normalizeLoudness == enabled)
        return;
    recordUndoSnapshot();
    m_normalizeLoudness = enabled;
    emit stateChanged();
}

void Backend::setCleanSpeech(bool enabled) {
    if (m_cleanSpeech == enabled)
        return;
    recordUndoSnapshot();
    m_cleanSpeech = enabled;
    emit stateChanged();
}

void Backend::setAutoDuck(bool enabled) {
    if (m_autoDuck == enabled)
        return;
    recordUndoSnapshot();
    m_autoDuck = enabled;
    if (m_autoDuck && m_originalVolume < 0.05 && m_videoHasAudio)
        m_originalVolume = 0.85;
    emit stateChanged();
}

void Backend::setAudioEffect(const QString &effect) {
    static const QStringList valid{
        "none", "reverb", "hall", "slowed_reverb", "lofi",
        "telephone", "bass_boost", "wide", "underwater", "robot"
    };
    const QString norm = valid.contains(effect) ? effect : QString("none");
    if (m_audioEffect == norm)
        return;
    recordUndoSnapshot();
    m_audioEffect = norm;
    emit stateChanged();
}

void Backend::setAudioPitch(int semitones) {
    const int clamped = std::clamp(semitones, -6, 6);
    if (m_audioPitch == clamped)
        return;
    recordUndoSnapshot("audioPitch");
    m_audioPitch = clamped;
    emit stateChanged();
}

void Backend::setAudioBass(double db) {
    const double clamped = std::clamp(db, -10.0, 10.0);
    if (std::abs(clamped - m_audioBass) < 0.1)
        return;
    recordUndoSnapshot("audioBass");
    m_audioBass = clamped;
    emit stateChanged();
}

void Backend::setAudioTreble(double db) {
    const double clamped = std::clamp(db, -10.0, 10.0);
    if (std::abs(clamped - m_audioTreble) < 0.1)
        return;
    recordUndoSnapshot("audioTreble");
    m_audioTreble = clamped;
    emit stateChanged();
}

void Backend::resetAudioEffects() {
    if (m_audioEffect == "none" && m_audioPitch == 0 &&
        std::abs(m_audioBass) < 0.1 && std::abs(m_audioTreble) < 0.1)
        return;
    beginEditGroup();
    setAudioEffect("none");
    setAudioPitch(0);
    setAudioBass(0.0);
    setAudioTreble(0.0);
    endEditGroup();
}

void Backend::setRemoveSilence(bool enabled) {
    if (m_removeSilence == enabled)
        return;
    recordUndoSnapshot();
    m_removeSilence = enabled;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
    if (m_removeSilence && hasVideo() && m_videoHasAudio && !m_silenceAnalyzed && !m_detectingSilence && !m_exporting)
        detectSilence();
}

void Backend::setIsolateVocals(bool enabled) {
    if (enabled && !vocalSeparatorAvailable()) {
        m_isolateVocals = false;
        m_errorText = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        emit stateChanged();
        return;
    }
    if (m_isolateVocals == enabled)
        return;
    recordUndoSnapshot();
    m_isolateVocals = enabled;
    if (m_isolateVocals && m_originalVolume < 0.05)
        m_originalVolume = 0.85;
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::generateAutoCaptions() {
    if (!hasVideo() || m_exporting || m_downloading || m_transcribing)
        return;
    if (!m_videoHasAudio) {
        m_errorText = tr("This video has no audio track to transcribe.");
        emit stateChanged();
        return;
    }
    if (!whisperAvailable()) {
        m_errorText = tr("Auto-captions require whisper-cli, whisper, or faster-whisper. Install with: uv tool install openai-whisper");
        emit stateChanged();
        return;
    }

    m_captionsDir = std::make_unique<QTemporaryDir>();
    if (!m_captionsDir->isValid()) {
        m_errorText = tr("Could not create temporary directory for auto-captions.");
        emit stateChanged();
        return;
    }

    m_captionWavPath = m_captionsDir->filePath("speech.wav");
    m_transcribing = true;
    m_captionStage = CaptionStage::ExtractingWav;
    m_errorText.clear();
    m_statusText = tr("Extracting speech for auto-captions…");
    emit stateChanged();

    QStringList args{"-v", "error", "-y"};
    if (hasVideoTrim()) {
        if (m_videoTrimStart > 0.01)
            args << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
        if (trimmedDuration() > 0.05)
            args << "-t" << QString::number(trimmedDuration(), 'f', 3);
    }
    args << "-i" << m_videoPath
         << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "16000" << "-ac" << "1"
         << m_captionWavPath;
    m_captionProcess.start(m_ffmpegBin, args);
}

void Backend::cancelAutoCaptions() {
    if (!m_transcribing)
        return;
    if (m_captionProcess.state() != QProcess::NotRunning) {
        m_captionProcess.blockSignals(true);
        m_captionProcess.kill();
        m_captionProcess.waitForFinished(1500);
        m_captionProcess.blockSignals(false);
    }
    m_transcribing = false;
    m_captionStage = CaptionStage::Idle;
    m_statusText = tr("Auto-captions cancelled.");
    emit stateChanged();
}

void Backend::setEnhanceVideo(bool enabled) {
    if (m_enhanceVideo == enabled)
        return;
    recordUndoSnapshot();
    m_enhanceVideo = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

// --- Video editing setters ---

void Backend::setPlaybackSpeed(double speed) {
    const double clamped = std::clamp(speed, 0.25, 2.0);
    if (std::abs(clamped - m_playbackSpeed) < 0.005)
        return;
    recordUndoSnapshot("speed");
    m_playbackSpeed = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setSmoothSlowMo(const QString &mode) {
    const QString norm = (mode == "blend" || mode == "optical") ? mode : QString("off");
    if (m_smoothSlowMo == norm)
        return;
    recordUndoSnapshot();
    m_smoothSlowMo = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSpeedRampEnabled(bool enabled) {
    if (m_speedRampEnabled == enabled)
        return;
    recordUndoSnapshot();
    m_speedRampEnabled = enabled;
    if (m_speedRampEnabled)
        clampRampToTrim();
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setRampStart(double seconds) {
    setRampRange(seconds, m_rampEnd);
}

void Backend::setRampEnd(double seconds) {
    setRampRange(m_rampStart, seconds);
}

void Backend::setRampRange(double startSeconds, double endSeconds) {
    const double dur = trimmedDuration();
    if (dur <= 0.2)
        return;
    const double minSpan = std::min(0.25, dur);
    double s = std::clamp(startSeconds, 0.0, std::max(0.0, dur - minSpan));
    double e = std::clamp(endSeconds, minSpan, dur);
    if (e - s < minSpan) {
        if (std::abs(s - m_rampStart) > std::abs(e - m_rampEnd))
            s = std::max(0.0, e - minSpan);
        else
            e = std::min(dur, s + minSpan);
    }
    if (std::abs(s - m_rampStart) < 0.01 && std::abs(e - m_rampEnd) < 0.01)
        return;
    recordUndoSnapshot("rampRange");
    m_rampStart = s;
    m_rampEnd = e;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setRampSpeed(double speed) {
    const double clamped = std::clamp(speed, 0.25, 0.75);
    if (std::abs(clamped - m_rampSpeed) < 0.005)
        return;
    recordUndoSnapshot();
    m_rampSpeed = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setAspectRatio(const QString &ratio) {
    static const QStringList valid{"original", "9:16", "3:4", "4:5", "1:1", "16:9"};
    const QString norm = valid.contains(ratio) ? ratio : QString("original");
    if (m_aspectRatio == norm)
        return;
    recordUndoSnapshot();
    m_aspectRatio = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setReframeMode(const QString &mode) {
    const QString norm = (mode == "blur") ? QString("blur") : QString("crop");
    if (m_reframeMode == norm)
        return;
    recordUndoSnapshot();
    m_reframeMode = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setReframeOffset(double offset) {
    const double clamped = std::clamp(offset, -1.0, 1.0);
    if (std::abs(clamped - m_reframeOffset) < 0.005)
        return;
    recordUndoSnapshot("reframeOffset");
    m_reframeOffset = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setFlipHorizontal(bool enabled) {
    if (m_flipHorizontal == enabled)
        return;
    recordUndoSnapshot();
    m_flipHorizontal = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setRotateDegrees(int degrees) {
    int norm = ((degrees % 360) + 360) % 360;
    if (norm != 0 && norm != 90 && norm != 180 && norm != 270)
        norm = 0;
    if (m_rotateDegrees == norm)
        return;
    recordUndoSnapshot();
    m_rotateDegrees = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::rotateClockwise() {
    setRotateDegrees((m_rotateDegrees + 90) % 360);
}

void Backend::setVideoFadeIn(bool enabled) {
    if (m_videoFadeIn == enabled)
        return;
    recordUndoSnapshot();
    m_videoFadeIn = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setVideoFadeOut(bool enabled) {
    if (m_videoFadeOut == enabled)
        return;
    recordUndoSnapshot();
    m_videoFadeOut = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorPreset(const QString &preset) {
    static const QStringList valid{
        "none", "phonk", "warm", "moody", "vivid", "crisp", "bw",
        "teal_orange", "vintage", "cyberpunk", "noir", "sepia", "pastel", "golden"
    };
    const QString norm = valid.contains(preset) ? preset : QString("none");
    if (m_colorPreset == norm)
        return;
    recordUndoSnapshot();
    m_colorPreset = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorBrightness(double value) {
    const double clamped = std::clamp(value, -0.5, 0.5);
    if (std::abs(clamped - m_colorBrightness) < 0.005)
        return;
    recordUndoSnapshot("brightness");
    m_colorBrightness = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorContrast(double value) {
    const double clamped = std::clamp(value, -0.5, 0.5);
    if (std::abs(clamped - m_colorContrast) < 0.005)
        return;
    recordUndoSnapshot("contrast");
    m_colorContrast = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorSaturation(double value) {
    const double clamped = std::clamp(value, -1.0, 1.0);
    if (std::abs(clamped - m_colorSaturation) < 0.005)
        return;
    recordUndoSnapshot("saturation");
    m_colorSaturation = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorWarmth(double value) {
    const double clamped = std::clamp(value, -1.0, 1.0);
    if (std::abs(clamped - m_colorWarmth) < 0.005)
        return;
    recordUndoSnapshot("warmth");
    m_colorWarmth = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setColorGamma(double value) {
    const double clamped = std::clamp(value, -0.5, 0.5);
    if (std::abs(clamped - m_colorGamma) < 0.005)
        return;
    recordUndoSnapshot("gamma");
    m_colorGamma = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSharpenAmount(double value) {
    const double clamped = std::clamp(value, -1.0, 1.0);
    if (std::abs(clamped - m_sharpenAmount) < 0.01)
        return;
    recordUndoSnapshot("sharpen");
    m_sharpenAmount = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setLutPath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearLut();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("LUT file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    if (m_lutPath == absPath)
        return;
    recordUndoSnapshot();
    m_lutPath = absPath;
    m_lastLutDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::pickLut() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select 3D LUT File"),
        tr("3D LUT files"),
        {"*.cube"},
        m_lastLutDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setLutPath(path);
        });
}

void Backend::clearLut() {
    if (m_lutPath.isEmpty())
        return;
    recordUndoSnapshot();
    m_lutPath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::resetColorAdjustments() {
    if (std::abs(m_colorBrightness) < 0.005 && std::abs(m_colorContrast) < 0.005 &&
        std::abs(m_colorSaturation) < 0.005 && std::abs(m_colorWarmth) < 0.005 &&
        std::abs(m_colorGamma) < 0.005 && std::abs(m_sharpenAmount) < 0.01 &&
        m_lutPath.isEmpty())
        return;
    beginEditGroup();
    setColorBrightness(0.0);
    setColorContrast(0.0);
    setColorSaturation(0.0);
    setColorWarmth(0.0);
    setColorGamma(0.0);
    setSharpenAmount(0.0);
    clearLut();
    endEditGroup();
}

void Backend::setVignette(bool enabled) {
    if (m_vignette == enabled)
        return;
    recordUndoSnapshot();
    m_vignette = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setVideoEffect(const QString &effect) {
    static const QStringList valid{
        "none", "vhs", "glitch", "dreamy", "pixel", "sketch", "trails", "mirror", "negative"
    };
    const QString norm = valid.contains(effect) ? effect : QString("none");
    if (m_videoEffect == norm)
        return;
    recordUndoSnapshot();
    m_videoEffect = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setFilmGrain(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    if (std::abs(clamped - m_filmGrain) < 0.01)
        return;
    recordUndoSnapshot("filmGrain");
    m_filmGrain = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setChromaShift(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    if (std::abs(clamped - m_chromaShift) < 0.01)
        return;
    recordUndoSnapshot("chromaShift");
    m_chromaShift = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setBloomAmount(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    if (std::abs(clamped - m_bloomAmount) < 0.01)
        return;
    recordUndoSnapshot("bloomAmount");
    m_bloomAmount = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setBlurAmount(double value) {
    const double clamped = std::clamp(value, 0.0, 1.0);
    if (std::abs(clamped - m_blurAmount) < 0.01)
        return;
    recordUndoSnapshot("blurAmount");
    m_blurAmount = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setCinemaBars(bool enabled) {
    if (m_cinemaBars == enabled)
        return;
    recordUndoSnapshot();
    m_cinemaBars = enabled;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setFrameStyle(const QString &style) {
    static const QStringList valid{"none", "thin", "polaroid", "film"};
    const QString norm = valid.contains(style) ? style : QString("none");
    if (m_frameStyle == norm)
        return;
    recordUndoSnapshot();
    m_frameStyle = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setZoomLevel(double value) {
    const double clamped = std::clamp(value, 1.0, 2.0);
    if (std::abs(clamped - m_zoomLevel) < 0.01)
        return;
    recordUndoSnapshot("zoomLevel");
    m_zoomLevel = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setCameraMotion(const QString &motion) {
    static const QStringList valid{"none", "zoom_in", "zoom_out", "pan_left", "pan_right", "shake", "pulse"};
    const QString norm = valid.contains(motion) ? motion : QString("none");
    if (m_cameraMotion == norm)
        return;
    recordUndoSnapshot();
    m_cameraMotion = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::resetVisualEffects() {
    if (m_videoEffect == "none" && m_filmGrain < 0.01 && m_chromaShift < 0.01 &&
        m_bloomAmount < 0.01 && m_blurAmount < 0.01 && !m_cinemaBars && m_frameStyle == "none")
        return;
    beginEditGroup();
    setVideoEffect("none");
    setFilmGrain(0.0);
    setChromaShift(0.0);
    setBloomAmount(0.0);
    setBlurAmount(0.0);
    setCinemaBars(false);
    setFrameStyle("none");
    endEditGroup();
}

void Backend::setPlaybackMode(const QString &mode) {
    const QString norm = (mode == "reverse" || mode == "boomerang") ? mode : QString("normal");
    if (m_playbackMode == norm)
        return;
    recordUndoSnapshot();
    m_playbackMode = norm;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setFreezeStartSec(double seconds) {
    const double clamped = std::clamp(seconds, 0.0, 3.0);
    if (std::abs(clamped - m_freezeStartSec) < 0.01)
        return;
    recordUndoSnapshot("freezeStart");
    m_freezeStartSec = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setFreezeEndSec(double seconds) {
    const double clamped = std::clamp(seconds, 0.0, 3.0);
    if (std::abs(clamped - m_freezeEndSec) < 0.01)
        return;
    recordUndoSnapshot("freezeEnd");
    m_freezeEndSec = clamped;
    invalidatePreviewCache();
    emit effectiveDurationChanged();
    emit stateChanged();
}

void Backend::setStabilizeVideo(bool enabled) {
    if (enabled && !m_vidstabAvailable) {
        m_stabilizeVideo = false;
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }
    if (m_stabilizeVideo == enabled)
        return;
    recordUndoSnapshot();
    m_stabilizeVideo = enabled;
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::setOverlayText(const QString &text) {
    if (m_overlayText == text)
        return;
    recordUndoSnapshot("overlayText");
    m_overlayText = text;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setOverlayPosition(const QString &position) {
    const QString norm = (position == "top" || position == "center") ? position : QString("bottom");
    if (m_overlayPosition == norm)
        return;
    recordUndoSnapshot();
    m_overlayPosition = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setOverlayStyle(const QString &style) {
    static const QStringList valid{"pill", "bold", "neon", "minimal", "cinema"};
    const QString norm = valid.contains(style) ? style : QString("pill");
    if (m_overlayStyle == norm)
        return;
    recordUndoSnapshot();
    m_overlayStyle = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setOverlaySize(const QString &size) {
    const QString norm = (size == "small" || size == "large") ? size : QString("medium");
    if (m_overlaySize == norm)
        return;
    recordUndoSnapshot();
    m_overlaySize = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setOverlayTiming(const QString &timing) {
    const QString norm = (timing == "hook" || timing == "drop") ? timing : QString("full");
    if (m_overlayTiming == norm)
        return;
    recordUndoSnapshot();
    m_overlayTiming = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setHookImagePath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearHookImage();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("Image file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    if (m_hookImagePath == absPath)
        return;
    recordUndoSnapshot();
    m_hookImagePath = absPath;
    m_lastVideoDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

QString Backend::hookImageName() const {
    return m_hookImagePath.isEmpty() ? QString() : QFileInfo(m_hookImagePath).fileName();
}

void Backend::setHookImageScale(double scale) {
    const double clamped = std::clamp(scale, 0.10, 0.65);
    if (std::abs(clamped - m_hookImageScale) < 0.005)
        return;
    recordUndoSnapshot("hookImgScale");
    m_hookImageScale = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setHookImageY(double yNorm) {
    const double clamped = std::clamp(yNorm, 0.10, 0.90);
    if (std::abs(clamped - m_hookImageY) < 0.005)
        return;
    recordUndoSnapshot("hookImgY");
    m_hookImageY = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::pickHookImage() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Hook Sticker / Flag PNG"),
        tr("Image files"),
        {"*.png", "*.webp", "*.jpg", "*.jpeg"},
        m_lastVideoDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setHookImagePath(path);
        });
}

void Backend::clearHookImage() {
    if (m_hookImagePath.isEmpty())
        return;
    recordUndoSnapshot();
    m_hookImagePath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setEmblemPath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearEmblemImage();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("Image file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    if (m_emblemPath == absPath)
        return;
    recordUndoSnapshot();
    m_emblemPath = absPath;
    m_lastVideoDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

QString Backend::emblemName() const {
    return m_emblemPath.isEmpty() ? QString() : QFileInfo(m_emblemPath).fileName();
}

void Backend::setEmblemOpacity(double opacity) {
    const double clamped = std::clamp(opacity, 0.10, 1.0);
    if (std::abs(clamped - m_emblemOpacity) < 0.005)
        return;
    recordUndoSnapshot("emblemOpacity");
    m_emblemOpacity = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setEmblemScale(double scale) {
    const double clamped = std::clamp(scale, 0.10, 0.75);
    if (std::abs(clamped - m_emblemScale) < 0.005)
        return;
    recordUndoSnapshot("emblemScale");
    m_emblemScale = clamped;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setEmblemTiming(const QString &timing) {
    const QString norm = (timing == "full" || timing == "hook") ? timing : QString("drop");
    if (m_emblemTiming == norm)
        return;
    recordUndoSnapshot();
    m_emblemTiming = norm;
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::pickEmblemImage() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Drop Emblem / Watermark PNG"),
        tr("PNG / Image files"),
        {"*.png", "*.webp", "*.jpg", "*.jpeg"},
        m_lastVideoDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setEmblemPath(path);
        });
}

void Backend::clearEmblemImage() {
    if (m_emblemPath.isEmpty())
        return;
    recordUndoSnapshot();
    m_emblemPath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setSubtitlePath(const QString &pathOrUrl) {
    const QString norm = normalizePath(pathOrUrl);
    if (norm.isEmpty()) {
        clearSubtitle();
        return;
    }
    if (!QFileInfo::exists(norm)) {
        m_errorText = tr("Subtitle file not found: %1").arg(norm);
        emit stateChanged();
        return;
    }
    const QString absPath = QFileInfo(norm).absoluteFilePath();
    if (m_subtitlePath == absPath)
        return;
    recordUndoSnapshot();
    m_subtitlePath = absPath;
    m_lastSubtitleDir = QFileInfo(absPath).absolutePath();
    invalidatePreviewCache();
    if (m_toolsAvailable)
        m_errorText.clear();
    emit stateChanged();
}

void Backend::pickSubtitle() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Subtitle File"),
        tr("Subtitle files"),
        {"*.srt", "*.ass", "*.ssa"},
        m_lastSubtitleDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setSubtitlePath(path);
        });
}

void Backend::clearSubtitle() {
    if (m_subtitlePath.isEmpty())
        return;
    recordUndoSnapshot();
    m_subtitlePath.clear();
    invalidatePreviewCache();
    emit stateChanged();
}

void Backend::setUseHardwareEncode(bool enabled) {
    if (enabled && !hwEncoderAvailable()) {
        m_useHardwareEncode = false;
        emit stateChanged();
        return;
    }
    if (m_useHardwareEncode == enabled)
        return;
    recordUndoSnapshot();
    m_useHardwareEncode = enabled;
    emit stateChanged();
}

void Backend::setExportFormat(const QString &format) {
    static const QStringList valid{"mp4", "target10", "target16", "target25", "gif", "audio"};
    const QString norm = valid.contains(format) ? format : QString("mp4");
    if (m_exportFormat == norm)
        return;
    recordUndoSnapshot();
    m_exportFormat = norm;
    if (norm == "target10") m_targetSizeMb = 10;
    else if (norm == "target16") m_targetSizeMb = 16;
    else if (norm == "target25") m_targetSizeMb = 25;
    else m_targetSizeMb = 0;
    emit stateChanged();
}

void Backend::setTargetSizeMb(int mb) {
    const int clamped = std::clamp(mb, 0, 500);
    if (m_targetSizeMb == clamped)
        return;
    recordUndoSnapshot();
    m_targetSizeMb = clamped;
    if (clamped == 10) m_exportFormat = "target10";
    else if (clamped == 16) m_exportFormat = "target16";
    else if (clamped == 25) m_exportFormat = "target25";
    else if (clamped == 0 && m_exportFormat.startsWith("target")) m_exportFormat = "mp4";
    emit stateChanged();
}

void Backend::resetVideoEdits() {
    recordUndoSnapshot();
    m_playbackSpeed = 1.0;
    m_smoothSlowMo = "off";
    m_speedRampEnabled = false;
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    m_rampSpeed = 0.5;
    m_aspectRatio = "original";
    m_reframeMode = "crop";
    m_reframeOffset = 0.0;
    m_flipHorizontal = false;
    m_rotateDegrees = 0;
    m_videoFadeIn = false;
    m_videoFadeOut = false;
    m_colorPreset = "none";
    m_colorBrightness = 0.0;
    m_colorContrast = 0.0;
    m_colorSaturation = 0.0;
    m_colorWarmth = 0.0;
    m_colorGamma = 0.0;
    m_sharpenAmount = 0.0;
    m_lutPath.clear();
    m_vignette = false;
    m_videoEffect = "none";
    m_filmGrain = 0.0;
    m_chromaShift = 0.0;
    m_bloomAmount = 0.0;
    m_blurAmount = 0.0;
    m_cinemaBars = false;
    m_frameStyle = "none";
    m_zoomLevel = 1.0;
    m_cameraMotion = "none";
    m_clipTransition = "cut";
    m_transitionDuration = 0.30;
    m_photoMotion = "none";
    m_hookEnabled = false;
    m_beatDropSec = 2.5;
    m_transitionSfx = "none";
    m_transitionSfxPath.clear();
    m_sfxVolume = 0.75;
    const bool hadSfxHits = !m_sfxHits.isEmpty();
    m_sfxHits.clear();
    m_playbackMode = "normal";
    m_freezeStartSec = 0.0;
    m_freezeEndSec = 0.0;
    m_stabilizeVideo = false;
    m_overlayText.clear();
    m_overlayPosition = "bottom";
    m_overlayStyle = "pill";
    m_overlaySize = "medium";
    m_overlayTiming = "full";
    m_hookImagePath.clear();
    m_hookImageScale = 0.28;
    m_hookImageY = 0.66;
    m_emblemPath.clear();
    m_emblemOpacity = 0.78;
    m_emblemScale = 0.34;
    m_emblemTiming = "drop";
    m_subtitlePath.clear();
    m_removeSilence = false;
    m_cleanSpeech = false;
    m_autoDuck = false;
    m_audioEffect = "none";
    m_audioPitch = 0;
    m_audioBass = 0.0;
    m_audioTreble = 0.0;
    m_useHardwareEncode = false;
    const bool hadLayers = !m_effectLayers.isEmpty();
    m_effectLayers.clear();
    if (!m_clips.isEmpty())
        recalcClipsMetadata(true);
    invalidatePreviewCache();
    if (hadLayers)
        emit effectLayersChanged();
    if (hadSfxHits)
        emit sfxHitsChanged();
    emit clipsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit stateChanged();
}

QVariantList Backend::masks() const {
    QVariantList out;
    out.reserve(m_masks.size());
    for (const MaskBox &b : m_masks) {
        QVariantMap m;
        m.insert("id", b.id);
        m.insert("x", b.x);
        m.insert("y", b.y);
        m.insert("w", b.w);
        m.insert("h", b.h);
        m.insert("hasTimeRange", b.hasTimeRange);
        m.insert("start", b.start);
        m.insert("end", b.end);
        out.append(m);
    }
    return out;
}

MaskBox Backend::clampMaskToVideo(const MaskBox &box, int videoWidth, int videoHeight) {
    MaskBox out = box;
    if (videoWidth < 4 || videoHeight < 4) {
        out.x = std::max(1, out.x);
        out.y = std::max(1, out.y);
        out.w = std::max(2, out.w);
        out.h = std::max(2, out.h);
        return out;
    }
    // FFmpeg delogo interpolates from a 1px border outside [x, x+w) x [y, y+h),
    // so keep at least a 1px margin on all four edges of the source frame.
    out.x = std::clamp(out.x, 1, videoWidth - 3);
    out.y = std::clamp(out.y, 1, videoHeight - 3);
    out.w = std::clamp(out.w, 2, videoWidth - 1 - out.x);
    out.h = std::clamp(out.h, 2, videoHeight - 1 - out.y);
    return out;
}

QString Backend::addMask(int x, int y, int w, int h, bool hasTimeRange, double start, double end) {
    if (w < 4 || h < 4)
        return {};

    MaskBox box;
    box.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    box.x = x;
    box.y = y;
    box.w = w;
    box.h = h;
    box = clampMaskToVideo(box, m_videoWidth, m_videoHeight);
    box.hasTimeRange = hasTimeRange && (end > start);
    if (box.hasTimeRange) {
        box.start = std::clamp(start, 0.0, std::max(0.0, m_videoDuration));
        box.end = std::clamp(end, box.start + 0.1, std::max(box.start + 0.1, m_videoDuration));
    }

    const bool wasEmpty = m_masks.isEmpty();
    recordUndoSnapshot();
    m_masks.append(box);
    invalidatePreviewCache();
    emit masksChanged();
    if (wasEmpty)
        emit stateChanged();
    return box.id;
}

void Backend::updateMaskTime(const QString &id, bool hasTimeRange, double start, double end) {
    for (int i = 0; i < m_masks.size(); ++i) {
        if (m_masks[i].id == id) {
            recordUndoSnapshot();
            m_masks[i].hasTimeRange = hasTimeRange && (end > start);
            if (m_masks[i].hasTimeRange) {
                m_masks[i].start = std::clamp(start, 0.0, std::max(0.0, m_videoDuration));
                m_masks[i].end = std::clamp(end, m_masks[i].start + 0.1, std::max(m_masks[i].start + 0.1, m_videoDuration));
            } else {
                m_masks[i].start = 0.0;
                m_masks[i].end = 0.0;
            }
            invalidatePreviewCache();
            emit masksChanged();
            return;
        }
    }
}

void Backend::removeMask(const QString &id) {
    for (int i = 0; i < m_masks.size(); ++i) {
        if (m_masks[i].id == id) {
            recordUndoSnapshot();
            m_masks.removeAt(i);
            invalidatePreviewCache();
            emit masksChanged();
            if (m_masks.isEmpty())
                emit stateChanged();
            return;
        }
    }
}

void Backend::clearMasks() {
    if (m_masks.isEmpty())
        return;
    recordUndoSnapshot();
    m_masks.clear();
    invalidatePreviewCache();
    emit masksChanged();
    emit stateChanged();
}

bool Backend::isValidLayerEffect(const QString &effect) {
    static const QStringList valid{
        "blur", "pixel", "glitch", "vhs", "bw", "warm", "cyberpunk", "sepia",
        "negative", "sketch", "vivid", "brighten", "darken", "grain", "chroma", "bloom"
    };
    return valid.contains(effect);
}

QVariantList Backend::effectLayers() const {
    QVariantList out;
    out.reserve(m_effectLayers.size());
    for (const EffectLayer &l : m_effectLayers) {
        QVariantMap m;
        m.insert("id", l.id);
        m.insert("effect", l.effect);
        m.insert("intensity", l.intensity);
        m.insert("hasRegion", l.hasRegion);
        m.insert("x", l.x);
        m.insert("y", l.y);
        m.insert("w", l.w);
        m.insert("h", l.h);
        m.insert("hasTimeRange", l.hasTimeRange);
        m.insert("start", l.start);
        m.insert("end", l.end);
        out.append(m);
    }
    return out;
}

EffectLayer Backend::clampEffectLayerToVideo(const EffectLayer &layer, int videoWidth, int videoHeight) {
    EffectLayer out = layer;
    out.effect = isValidLayerEffect(out.effect) ? out.effect : QString("blur");
    out.intensity = std::clamp(out.intensity, 0.1, 1.0);
    if (!out.hasRegion)
        return out;

    if (videoWidth < 1 || videoHeight < 1) {
        out.x = std::max(0, out.x);
        out.y = std::max(0, out.y);
        out.w = std::max(1, out.w);
        out.h = std::max(1, out.h);
        return out;
    }

    out.x = std::clamp(out.x, 0, videoWidth - 1);
    out.y = std::clamp(out.y, 0, videoHeight - 1);
    out.w = std::clamp(out.w, 1, videoWidth - out.x);
    out.h = std::clamp(out.h, 1, videoHeight - out.y);
    return out;
}

QString Backend::addEffectLayer(const QString &effect, double intensity,
                                bool hasRegion, int x, int y, int w, int h,
                                bool hasTimeRange, double start, double end) {
    EffectLayer layer;
    layer.id = QUuid::createUuid().toString(QUuid::Id128).left(10);
    layer.effect = isValidLayerEffect(effect) ? effect : QString("blur");
    layer.intensity = std::clamp(intensity, 0.1, 1.0);
    layer.hasRegion = hasRegion;
    if (hasRegion) {
        layer.x = x;
        layer.y = y;
        layer.w = std::max(1, w);
        layer.h = std::max(1, h);
    } else if (m_videoWidth > 0 && m_videoHeight > 0) {
        // Store a sensible default pixel box in case user switches from Full Frame to Pixel Box.
        layer.x = m_videoWidth / 4;
        layer.y = m_videoHeight / 4;
        layer.w = std::max(1, m_videoWidth / 2);
        layer.h = std::max(1, m_videoHeight / 2);
    }
    layer = clampEffectLayerToVideo(layer, m_videoWidth, m_videoHeight);

    layer.hasTimeRange = hasTimeRange && (end > start);
    if (layer.hasTimeRange) {
        const double maxDur = std::max(0.1, m_videoDuration > 0.0 ? m_videoDuration : end);
        layer.start = std::clamp(start, 0.0, std::max(0.0, maxDur - 0.1));
        layer.end = std::clamp(end, layer.start + 0.1, maxDur);
    }

    recordUndoSnapshot();
    m_effectLayers.append(layer);
    invalidatePreviewCache();
    emit effectLayersChanged();
    emit stateChanged();
    return layer.id;
}

void Backend::updateEffectLayer(const QString &id, const QString &effect, double intensity,
                                bool hasRegion, int x, int y, int w, int h,
                                bool hasTimeRange, double start, double end) {
    for (int i = 0; i < m_effectLayers.size(); ++i) {
        if (m_effectLayers[i].id == id) {
            EffectLayer updated = m_effectLayers[i];
            updated.effect = isValidLayerEffect(effect) ? effect : updated.effect;
            updated.intensity = std::clamp(intensity, 0.1, 1.0);
            updated.hasRegion = hasRegion;
            if (hasRegion) {
                updated.x = x;
                updated.y = y;
                updated.w = std::max(1, w);
                updated.h = std::max(1, h);
                updated = clampEffectLayerToVideo(updated, m_videoWidth, m_videoHeight);
            } else {
                // Keep stored box values intact so toggling Pixel Box back restores them.
                updated.x = std::max(0, x);
                updated.y = std::max(0, y);
                updated.w = std::max(1, w);
                updated.h = std::max(1, h);
            }
            updated.hasTimeRange = hasTimeRange && (end > start);
            if (updated.hasTimeRange) {
                const double maxDur = std::max(0.1, m_videoDuration > 0.0 ? m_videoDuration : end);
                updated.start = std::clamp(start, 0.0, std::max(0.0, maxDur - 0.1));
                updated.end = std::clamp(end, updated.start + 0.1, maxDur);
            } else {
                updated.start = 0.0;
                updated.end = 0.0;
            }
            recordUndoSnapshot("fxLayer_" + id);
            m_effectLayers[i] = updated;
            invalidatePreviewCache();
            emit effectLayersChanged();
            emit stateChanged();
            return;
        }
    }
}

void Backend::removeEffectLayer(const QString &id) {
    for (int i = 0; i < m_effectLayers.size(); ++i) {
        if (m_effectLayers[i].id == id) {
            recordUndoSnapshot();
            m_effectLayers.removeAt(i);
            invalidatePreviewCache();
            emit effectLayersChanged();
            emit stateChanged();
            return;
        }
    }
}

void Backend::clearEffectLayers() {
    if (m_effectLayers.isEmpty())
        return;
    recordUndoSnapshot();
    m_effectLayers.clear();
    invalidatePreviewCache();
    emit effectLayersChanged();
    emit stateChanged();
}

QString Backend::normalizePath(const QString &pathOrUrl) const {
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith("file://"))
        return QUrl(trimmed).toLocalFile();
    return trimmed;
}

void Backend::pickVideo() {
    if (!m_picker)
        return;
    m_picker->openFiles(
        tr("Select Target Video or Photos"),
        tr("Video & Photo files"),
        {"*.mp4", "*.mov", "*.mkv", "*.webm", "*.m4v", "*.avi",
         "*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp", "*.tif", "*.tiff"},
        m_lastVideoDir,
        [this](const QStringList &paths, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (paths.size() == 1)
                setVideoPath(paths.first());
            else if (paths.size() > 1)
                setMediaPaths(paths);
        });
}

void Backend::pickAudio() {
    if (!m_picker)
        return;
    m_picker->openFile(
        tr("Select Audio or Video Source"),
        tr("Video & Audio files"),
        {"*.mp4", "*.mov", "*.mkv", "*.webm", "*.mp3", "*.m4a", "*.wav", "*.flac", "*.ogg", "*.opus", "*.aac"},
        m_lastAudioDir,
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                setAudioPath(path);
        });
}

QString Backend::findLatestVideo(const QString &directory) {
    QDir dir(directory);
    if (!dir.exists())
        return {};
    const auto entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Time);
    for (const QFileInfo &info : entries) {
        if (isVideoSuffix(info.suffix()))
            return info.absoluteFilePath();
    }
    return {};
}

void Backend::loadLatestDownload() {
    const QString latest = findLatestVideo(m_downloadsDir);
    if (latest.isEmpty()) {
        m_errorText = tr("No video files found in %1.").arg(m_downloadsDir);
        emit stateChanged();
        return;
    }
    setVideoPath(latest);
}

bool Backend::loadDemoProject() {
    if (m_exporting || m_downloading)
        return false;

    auto dir = std::make_unique<QTemporaryDir>();
    if (!dir->isValid()) {
        m_errorText = tr("Could not create temporary workspace for demo project.");
        emit stateChanged();
        return false;
    }

    auto paintSlide = [](const QString &path, const QColor &skyTop, const QColor &skyBot,
                         const QColor &accent, const QColor &ridge, int motif) {
        QImage img(720, 960, QImage::Format_RGB32);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        QLinearGradient bg(0, 0, 0, 960);
        bg.setColorAt(0.0, skyTop);
        bg.setColorAt(0.58, skyBot);
        bg.setColorAt(1.0, ridge.darker(160));
        p.fillRect(img.rect(), bg);

        // Sun / atmospheric glow orb
        const qreal sunX = (motif % 2 == 0) ? 360.0 : (motif % 3 == 0 ? 480.0 : 250.0);
        const qreal sunY = 260.0 + (motif % 3) * 40.0;
        QRadialGradient rad(sunX, sunY, 340);
        rad.setColorAt(0.0, QColor(accent.red(), accent.green(), accent.blue(), 215));
        rad.setColorAt(0.45, QColor(accent.red(), accent.green(), accent.blue(), 75));
        rad.setColorAt(1.0, QColor(accent.red(), accent.green(), accent.blue(), 0));
        p.fillRect(img.rect(), rad);

        // Crisp stylized sun / moon disc
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 220));
        p.drawEllipse(QPointF(sunX, sunY), 74, 74);

        // Layered dramatic mountain silhouettes (looks striking with Phonk HDR + vignette)
        auto drawRidge = [&](int baseY, int peak1X, int peak1Y, int peak2X, int peak2Y, const QColor &col) {
            QPolygonF poly;
            poly << QPointF(0, 960) << QPointF(0, baseY)
                 << QPointF(peak1X, peak1Y) << QPointF(360, baseY - 20)
                 << QPointF(peak2X, peak2Y) << QPointF(720, baseY + 15)
                 << QPointF(720, 960);
            p.setBrush(col);
            p.drawPolygon(poly);
        };
        drawRidge(600, 170 + motif * 18, 420 + (motif % 2) * 35, 550 - motif * 12, 445, ridge.lighter(125));
        drawRidge(720, 260 - motif * 14, 540, 610, 560 - (motif % 3) * 25, ridge);
        drawRidge(830, 140, 700, 490, 680 + motif * 8, ridge.darker(155));

        p.end();
        return img.save(path, "JPG", 92);
    };

    auto paintHookBanner = [](const QString &path) {
        QImage img(240, 140, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor("#111114"), 5));
        p.setBrush(QColor("#b91c1c"));
        p.drawRoundedRect(QRectF(6, 6, 228, 128), 8, 8);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#111114"));
        p.drawRect(QRectF(8, 8, 224, 38));
        p.setBrush(QColor("#15803d"));
        p.drawRect(QRectF(8, 94, 224, 38));
        p.setBrush(QColor("#facc15"));
        p.drawEllipse(QPointF(120, 70), 22, 22);
        p.setBrush(QColor("#111114"));
        QPolygonF peak;
        peak << QPointF(103, 82) << QPointF(120, 56) << QPointF(137, 82);
        p.drawPolygon(peak);
        p.end();
        return img.save(path, "PNG");
    };

    auto paintDropEmblem = [](const QString &path) {
        QImage img(320, 320, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(255, 255, 255, 235), 6));
        p.setBrush(QColor(18, 18, 22, 115));
        p.drawEllipse(QPointF(160, 160), 112, 112);
        p.setPen(QPen(QColor(255, 214, 10, 235), 3));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(160, 160), 92, 92);
        // 8-point geometric star crest
        QPolygonF star;
        constexpr double kPi = 3.14159265358979323846;
        for (int i = 0; i < 16; ++i) {
            const double ang = i * kPi / 8.0 - kPi / 2.0;
            const double r = (i % 2 == 0) ? 74.0 : 34.0;
            star << QPointF(160.0 + r * std::cos(ang), 160.0 + r * std::sin(ang));
        }
        p.setPen(QPen(QColor(255, 255, 255, 230), 3));
        p.setBrush(QColor(255, 255, 255, 45));
        p.drawPolygon(star);
        p.end();
        return img.save(path, "PNG");
    };

    auto writeBeatDropWav = [](const QString &path, int durationSec, double dropSec, double bpm) {
        constexpr int sr = 44100;
        const int numSamples = sr * durationSec;
        QByteArray pcm(numSamples * 2, 0);
        auto *out = reinterpret_cast<qint16 *>(pcm.data());
        const double beatInterval = 60.0 / bpm;
        constexpr double kTwoPi = 6.28318530717958647692;
        for (int i = 0; i < numSamples; ++i) {
            const double t = static_cast<double>(i) / sr;
            double val = 0.0;
            if (t < dropSec) {
                // Atmospheric buildup + rising tension before the drop
                const double prog = t / std::max(0.1, dropSec);
                const double pad = (0.14 + 0.16 * prog) *
                    (std::sin(kTwoPi * 110.0 * t) + 0.5 * std::sin(kTwoPi * 165.0 * t));
                const double riser = (prog > 0.65)
                    ? 0.24 * (prog - 0.65) / 0.35 * std::sin(kTwoPi * (180.0 + 520.0 * prog) * t)
                    : 0.0;
                val = pad + riser;
            } else {
                // Heavy Phonk-style beat drop every beatInterval
                const double rel = t - dropSec;
                const double inBeat = std::fmod(rel, beatInterval);
                if (inBeat < 0.16) {
                    const double env = std::exp(-inBeat * 20.0);
                    const double freq = 145.0 * std::exp(-inBeat * 14.0) + 46.0;
                    val += 0.84 * env * std::sin(kTwoPi * freq * inBeat);
                }
                const double bass = 0.18 * std::sin(kTwoPi * 55.0 * rel) +
                                    0.08 * std::sin(kTwoPi * 220.0 * rel);
                val += bass;
            }
            out[i] = static_cast<qint16>(std::clamp(val, -0.98, 0.98) * 32767.0);
        }
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        const quint32 dataBytes = static_cast<quint32>(pcm.size());
        const quint32 chunkSize = 36 + dataBytes;
        const quint16 audioFmt = 1, channels = 1, bits = 16;
        const quint32 sr32 = sr;
        const quint32 byteRate = sr32 * channels * (bits / 8);
        const quint16 blockAlign = channels * (bits / 8);
        const quint32 sub1 = 16;
        f.write("RIFF", 4);
        f.write(reinterpret_cast<const char *>(&chunkSize), 4);
        f.write("WAVEfmt ", 8);
        f.write(reinterpret_cast<const char *>(&sub1), 4);
        f.write(reinterpret_cast<const char *>(&audioFmt), 2);
        f.write(reinterpret_cast<const char *>(&channels), 2);
        f.write(reinterpret_cast<const char *>(&sr32), 4);
        f.write(reinterpret_cast<const char *>(&byteRate), 4);
        f.write(reinterpret_cast<const char *>(&blockAlign), 2);
        f.write(reinterpret_cast<const char *>(&bits), 2);
        f.write("data", 4);
        f.write(reinterpret_cast<const char *>(&dataBytes), 4);
        f.write(pcm);
        return true;
    };

    const QString p1 = dir->filePath("01_hook_horizon.jpg");
    const QString p2 = dir->filePath("02_crimson_peaks.jpg");
    const QString p3 = dir->filePath("03_storm_valley.jpg");
    const QString p4 = dir->filePath("04_golden_dusk.jpg");
    const QString p5 = dir->filePath("05_obsidian_ridge.jpg");
    const QString p6 = dir->filePath("06_ember_dawn.jpg");
    const QString flagPng = dir->filePath("hook_banner.png");
    const QString crestPng = dir->filePath("drop_crest.png");
    const QString wav = dir->filePath("phonk_drop_96bpm.wav");

    if (!paintSlide(p1, QColor("#1b263b"), QColor("#415a77"), QColor("#f59e0b"), QColor("#24242e"), 0) ||
        !paintSlide(p2, QColor("#2c0b0e"), QColor("#6e1423"), QColor("#fb7185"), QColor("#1e1316"), 1) ||
        !paintSlide(p3, QColor("#0d1b2a"), QColor("#1b4965"), QColor("#38bdf8"), QColor("#121a24"), 2) ||
        !paintSlide(p4, QColor("#2a160c"), QColor("#7c2d12"), QColor("#fbbf24"), QColor("#211612"), 3) ||
        !paintSlide(p5, QColor("#141418"), QColor("#2d2d3a"), QColor("#e2e8f0"), QColor("#0d0d11"), 4) ||
        !paintSlide(p6, QColor("#1a1033"), QColor("#4c1d95"), QColor("#f472b6"), QColor("#181226"), 5) ||
        !paintHookBanner(flagPng) ||
        !paintDropEmblem(crestPng) ||
        !writeBeatDropWav(wav, 10, 2.40, 96.0)) {
        m_errorText = tr("Could not generate sample demo media.");
        emit stateChanged();
        return false;
    }

    m_demoDir = std::move(dir);
    clearAll();
    if (!setMediaPaths({p1, p2, p3, p4, p5, p6}))
        return false;
    if (!setAudioPath(wav))
        return false;

    beginEditGroup();
    setAspectRatio("3:4");
    setHookEnabled(true);
    setBeatDropSec(2.40);
    applyUniformPhotoDuration(0.62);
    setClipTransition("flash");
    setTransitionDuration(0.18);
    setPhotoMotion("zoom_punch");
    setColorPreset("phonk");
    setVignette(true);
    setOverlayText("ECHOES OF TIME");
    setOverlayPosition("center");
    setOverlayStyle("bold");
    setOverlaySize("large");
    setOverlayTiming("hook");
    setHookImagePath(flagPng);
    setEmblemPath(crestPng);
    setEmblemTiming("drop");
    setEmblemOpacity(0.75);
    endEditGroup();

    m_statusText = tr("Example loaded — press Space to play or drag the Drop marker");
    m_errorText.clear();
    emit stateChanged();
    return true;
}

MediaProbe Backend::probeFile(const QString &ffprobeBin, const QString &path) {
    MediaProbe result;
    if (ffprobeBin.isEmpty()) {
        result.error = tr("ffprobe is not installed.");
        return result;
    }
    if (!QFileInfo::exists(path)) {
        result.error = tr("File not found: %1").arg(path);
        return result;
    }

    QProcess proc;
    proc.start(ffprobeBin, {"-v", "error", "-print_format", "json", "-show_format", "-show_streams", path});
    if (!proc.waitForFinished(10000) || proc.exitCode() != 0) {
        result.error = tr("Could not inspect %1.").arg(QFileInfo(path).fileName());
        return result;
    }

    const QJsonObject root = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
    const QJsonObject fmt = root.value("format").toObject();
    result.isImage = isImageSuffix(QFileInfo(path).suffix());
    result.duration = result.isImage ? 0.0 : fmt.value("duration").toString().toDouble();

    const QJsonArray streams = root.value("streams").toArray();
    for (const QJsonValue &val : streams) {
        const QJsonObject s = val.toObject();
        const QString type = s.value("codec_type").toString();
        if (type == "video" && !result.hasVideo) {
            result.hasVideo = true;
            result.width = s.value("width").toInt();
            result.height = s.value("height").toInt();
            result.videoCodec = s.value("codec_name").toString();
            if (!result.isImage && result.duration <= 0.0)
                result.duration = s.value("duration").toString().toDouble();
        } else if (type == "audio" && !result.hasAudio && !result.isImage) {
            result.hasAudio = true;
            result.audioCodec = s.value("codec_name").toString();
            result.sampleRate = s.value("sample_rate").toString().toInt();
            if (result.duration <= 0.0)
                result.duration = s.value("duration").toString().toDouble();
        }
    }

    result.ok = result.hasVideo || result.hasAudio;
    if (!result.ok)
        result.error = tr("No supported video or audio streams found in %1.").arg(QFileInfo(path).fileName());
    return result;
}

void Backend::generateThumbnail(const QString &videoPath) {
    m_videoThumbUrl = QUrl();
    if (!m_thumbDir.isValid() || m_ffmpegBin.isEmpty())
        return;

    const QString outJpg = m_thumbDir.filePath(QString("thumb_%1.jpg").arg(++m_thumbCounter));
    const bool isImg = isImagePath(videoPath);
    const double seek = (!isImg && m_videoDuration > 1.0) ? 0.5 : 0.0;

    QStringList args{"-v", "error", "-y"};
    if (!isImg)
        args << "-ss" << QString::number(seek, 'f', 2);
    args << "-i" << videoPath
         << "-vframes" << "1"
         << "-vf" << "scale='min(480,iw)':-2"
         << "-q:v" << "4"
         << outJpg;

    QProcess proc;
    proc.start(m_ffmpegBin, args);
    if (proc.waitForFinished(5000) && proc.exitCode() == 0 && QFileInfo::exists(outJpg))
        m_videoThumbUrl = QUrl::fromLocalFile(outJpg);
    else if (isImg && QFileInfo::exists(videoPath))
        m_videoThumbUrl = QUrl::fromLocalFile(videoPath);
}

QVariantList Backend::computePeaksFromPcm(const QByteArray &pcm16, int bucketCount) {
    QVariantList result;
    const int totalSamples = pcm16.size() / 2;
    if (totalSamples <= 0 || bucketCount <= 0)
        return result;

    const int buckets = std::min(bucketCount, totalSamples);
    QVector<int> rawPeaks(buckets, 0);
    const char *data = pcm16.constData();
    int globalMax = 0;

    for (int b = 0; b < buckets; ++b) {
        const qint64 startIdx = (static_cast<qint64>(b) * totalSamples) / buckets;
        const qint64 endIdx = std::max(startIdx + 1, (static_cast<qint64>(b + 1) * totalSamples) / buckets);
        int localMax = 0;
        for (qint64 i = startIdx; i < endIdx && i < totalSamples; ++i) {
            qint16 sample = 0;
            std::memcpy(&sample, data + (i * 2), sizeof(qint16));
            const int mag = std::abs(static_cast<int>(sample));
            if (mag > localMax)
                localMax = mag;
        }
        rawPeaks[b] = localMax;
        if (localMax > globalMax)
            globalMax = localMax;
    }

    result.reserve(buckets);
    const double denom = globalMax > 0 ? static_cast<double>(globalMax) : 32768.0;
    for (int b = 0; b < buckets; ++b) {
        const double normalized = static_cast<double>(rawPeaks[b]) / denom;
        result.append(std::clamp(normalized, 0.05, 1.0));
    }
    return result;
}

void Backend::startWaveformExtraction(const QString &audioPath) {
    if (m_waveformProcess.state() != QProcess::NotRunning) {
        m_waveformProcess.blockSignals(true);
        m_waveformProcess.kill();
        m_waveformProcess.waitForFinished(1000);
        m_waveformProcess.blockSignals(false);
    }

    m_audioPeaks.clear();
    if (audioPath.isEmpty() || m_ffmpegBin.isEmpty()) {
        m_waveformLoading = false;
        emit waveformChanged();
        return;
    }

    m_waveformLoading = true;
    emit waveformChanged();

    m_waveformProcess.start(m_ffmpegBin, {
        "-v", "error",
        "-i", audioPath,
        "-vn",
        "-ac", "1",
        "-ar", "2000",
        "-f", "s16le",
        "-"
    });
}

bool Backend::setVideoPath(const QString &pathOrUrl) {
    const QString path = normalizePath(pathOrUrl);
    if (path.isEmpty())
        return false;

    const MediaProbe info = probeFile(m_ffprobeBin, path);
    if (!info.ok || !info.hasVideo) {
        m_errorText = info.error.isEmpty()
            ? tr("%1 has no video stream.").arg(QFileInfo(path).fileName())
            : info.error;
        emit stateChanged();
        return false;
    }

    const QString absPath = QFileInfo(path).absoluteFilePath();
    m_clips.clear();
    ClipItem first;
    first.path = absPath;
    first.isImage = info.isImage;
    first.duration = info.isImage ? m_defaultPhotoDuration : std::max(0.1, info.duration);
    first.width = info.width;
    first.height = info.height;
    first.hasAudio = !info.isImage && info.hasAudio;
    if (info.isImage)
        first.thumbUrl = QUrl::fromLocalFile(absPath);
    m_clips.append(first);

    m_videoPath = absPath;
    m_lastVideoDir = QFileInfo(m_videoPath).absolutePath();
    int canvasW = info.width;
    int canvasH = info.height;
    if (info.isImage)
        computePhotoCanvasSize(canvasW, canvasH, &canvasW, &canvasH);
    m_videoDuration = first.duration;
    m_videoWidth = canvasW;
    m_videoHeight = canvasH;
    m_videoHasAudio = first.hasAudio;
    m_videoResolution = (canvasW > 0 && canvasH > 0)
        ? QString("%1×%2").arg(canvasW).arg(canvasH)
        : QString();

    m_videoTrimStart = 0.0;
    m_videoTrimEnd = m_videoDuration;
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    if (m_speedRampEnabled)
        clampRampToTrim();
    m_masks.clear();
    m_effectLayers.clear();
    m_sfxHits.clear();
    m_beatTimestamps.clear();
    m_estimatedBpm = 0;
    m_undoStack.clear();
    m_redoStack.clear();
    m_lastUndoTag.clear();

    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();

    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    generateThumbnail(m_videoPath);
    emit clipsChanged();
    emit sfxHitsChanged();
    emit beatsChanged();
    emit stateChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit masksChanged();
    emit effectLayersChanged();
    emit historyChanged();
    return true;
}

bool Backend::setAudioPath(const QString &pathOrUrl) {
    const QString path = normalizePath(pathOrUrl);
    if (path.isEmpty())
        return false;

    const MediaProbe info = probeFile(m_ffprobeBin, path);
    if (!info.ok || !info.hasAudio) {
        m_errorText = info.error.isEmpty()
            ? tr("%1 has no audio track.").arg(QFileInfo(path).fileName())
            : info.error;
        emit stateChanged();
        return false;
    }

    m_audioPath = QFileInfo(path).absoluteFilePath();
    m_lastAudioDir = QFileInfo(m_audioPath).absolutePath();
    m_audioDuration = info.duration;
    m_audioInfo = info.audioCodec.toUpper();
    if (info.sampleRate > 0)
        m_audioInfo += QString(" · %1 kHz").arg(info.sampleRate / 1000.0, 0, 'f', info.sampleRate % 1000 == 0 ? 0 : 1);

    m_audioStart = 0.0;
    m_beatTimestamps.clear();
    m_estimatedBpm = 0;
    m_outputPath.clear();
    m_statusText.clear();
    m_errorText.clear();

    startWaveformExtraction(m_audioPath);
    emit beatsChanged();
    emit audioStartChanged();
    emit stateChanged();
    return true;
}

bool Backend::loadAudioBookmark(const QString &pathOrUrl, double startSeconds) {
    if (!setAudioPath(pathOrUrl))
        return false;
    setAudioStart(startSeconds);
    return true;
}

void Backend::nudgeAudioStart(double deltaSeconds) {
    setAudioStart(m_audioStart + deltaSeconds);
}

double Backend::parseTime(const QString &text, bool *ok) {
    const QString s = text.trimmed();
    if (s.isEmpty()) {
        if (ok) *ok = false;
        return 0.0;
    }

    const QStringList parts = s.split(':');
    bool valid = false;
    double seconds = 0.0;

    if (parts.size() == 1) {
        seconds = parts[0].toDouble(&valid);
    } else if (parts.size() == 2) {
        bool okM = false, okS = false;
        const int mins = parts[0].toInt(&okM);
        const double secs = parts[1].toDouble(&okS);
        valid = okM && okS && mins >= 0 && secs >= 0.0;
        seconds = mins * 60.0 + secs;
    } else if (parts.size() == 3) {
        bool okH = false, okM = false, okS = false;
        const int hrs = parts[0].toInt(&okH);
        const int mins = parts[1].toInt(&okM);
        const double secs = parts[2].toDouble(&okS);
        valid = okH && okM && okS && hrs >= 0 && mins >= 0 && secs >= 0.0;
        seconds = hrs * 3600.0 + mins * 60.0 + secs;
    }

    if (ok) *ok = valid && seconds >= 0.0;
    return valid ? std::max(0.0, seconds) : 0.0;
}

bool Backend::setAudioStartFromText(const QString &text) {
    bool ok = false;
    const double secs = parseTime(text, &ok);
    if (!ok)
        return false;
    setAudioStart(secs);
    return true;
}

QString Backend::formatTime(double seconds) const {
    if (seconds < 0.0 || !std::isfinite(seconds))
        seconds = 0.0;
    const int totalSecs = static_cast<int>(std::floor(seconds));
    const int hrs = totalSecs / 3600;
    const int mins = (totalSecs % 3600) / 60;
    const int secs = totalSecs % 60;
    if (hrs > 0)
        return QString("%1:%2:%3").arg(hrs).arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'));
    return QString("%1:%2").arg(mins).arg(secs, 2, 10, QChar('0'));
}

QString Backend::escapeFilterValue(const QString &value) {
    QString out;
    out.reserve(value.size() + 16);
    for (const QChar c : value) {
        if (c == '\\')
            out += "\\\\\\\\";
        else if (c == '\'')
            out += "'\\\\\\''";
        else if (c == ':')
            out += "\\:";
        else if (c == '[')
            out += "\\[";
        else if (c == ']')
            out += "\\]";
        else
            out += c;
    }
    return out;
}

QString Backend::escapeDrawtextText(const QString &text) {
    QString out;
    out.reserve(text.size() + 16);
    for (const QChar c : text) {
        if (c == '\\')
            out += "\\\\\\\\";
        else if (c == '\'')
            out += "'\\\\\\''";
        else if (c == ':')
            out += "\\:";
        else if (c == '%')
            out += "\\%";
        else if (c == '\n')
            out += "\\n";
        else
            out += c;
    }
    return out;
}

QString Backend::buildAtempoChain(double speed) {
    const double clamped = std::clamp(speed, 0.25, 2.0);
    if (std::abs(clamped - 1.0) < 0.005)
        return {};
    QStringList filters;
    double rem = clamped;
    while (rem < 0.5 - 1e-6) {
        filters << "atempo=0.5";
        rem /= 0.5;
    }
    while (rem > 2.0 + 1e-6) {
        filters << "atempo=2.0";
        rem /= 2.0;
    }
    filters << QString("atempo=%1").arg(rem, 0, 'f', 4);
    return filters.join(',');
}

QString Backend::buildVideoFilterGraph(const ExportOptions &opts, const QString &inLabel,
                                       const QString &outLabel, bool *isComplexOut,
                                       bool includeVaapiUpload, bool includeTemporalFilters,
                                       int hookImageInputIdx, int emblemInputIdx) {
    QStringList graphSegments;
    QStringList linear;
    QString cur = inLabel;
    bool isComplex = false;

    const auto flushLinear = [&](const QString &nextLabel) {
        if (!linear.isEmpty()) {
            graphSegments << QString("%1%2%3").arg(cur, linear.join(','), nextLabel);
            linear.clear();
            cur = nextLabel;
        }
    };

    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);

    // 1. Stabilization pass 2 (after trim, before delogo/geometry).
    if (includeTemporalFilters && opts.stabilizeVideo && !opts.vidstabTrfPath.isEmpty()) {
        linear << QString("vidstabtransform=input='%1':smoothing=10:zoom=2")
                      .arg(escapeFilterValue(opts.vidstabTrfPath));
    }

    // 2. Delogo masks at original coordinates before any transform or upscale.
    for (const MaskBox &raw : opts.masks) {
        const MaskBox box = clampMaskToVideo(raw, opts.videoWidth, opts.videoHeight);
        QString filter = QString("delogo=x=%1:y=%2:w=%3:h=%4").arg(box.x).arg(box.y).arg(box.w).arg(box.h);
        if (includeTemporalFilters && box.hasTimeRange && box.end > box.start) {
            const double relStart = std::max(0.0, box.start - trimStart);
            const double relEnd = box.end - trimStart;
            if (relEnd <= 0.05)
                continue;
            filter += QString(":enable='between(t,%1,%2)'")
                          .arg(relStart, 0, 'f', 3)
                          .arg(std::max(relStart + 0.05, relEnd), 0, 'f', 3);
        }
        linear << filter;
    }

    // 2.2. Per-pixel & per-second Effect Layers (applied in source coordinates and source time).
    for (int i = 0; i < opts.effectLayers.size(); ++i) {
        const EffectLayer layer = clampEffectLayerToVideo(opts.effectLayers.at(i), opts.videoWidth, opts.videoHeight);
        QString enableClause;
        if (includeTemporalFilters && layer.hasTimeRange && layer.end > layer.start) {
            const double relStart = std::max(0.0, layer.start - trimStart);
            const double relEnd = layer.end - trimStart;
            if (relEnd <= 0.05)
                continue;
            enableClause = QString(":enable='between(t,%1,%2)'")
                               .arg(relStart, 0, 'f', 3)
                               .arg(std::max(relStart + 0.05, relEnd), 0, 'f', 3);
        }

        const int boxW = layer.hasRegion ? layer.w : (opts.videoWidth > 0 ? opts.videoWidth : 1280);
        const int boxH = layer.hasRegion ? layer.h : (opts.videoHeight > 0 ? opts.videoHeight : 720);
        const QString fxFilter = buildEffectLayerFilter(layer.effect, layer.intensity, boxW, boxH);

        if (!layer.hasRegion && enableClause.isEmpty()) {
            // Untimed full-frame layer can stay linear.
            linear << fxFilter;
        } else {
            isComplex = true;
            flushLinear(QString("[vfxpre%1]").arg(i));
            const QString baseLbl = QString("[vfxb%1]").arg(i);
            const QString regLbl = QString("[vfxr%1]").arg(i);
            const QString filtLbl = QString("[vfxf%1]").arg(i);
            const QString outLbl = QString("[vfxo%1]").arg(i);
            graphSegments << QString("%1split=2%2%3").arg(cur, baseLbl, regLbl);
            if (layer.hasRegion) {
                graphSegments << QString("%1format=rgba,crop=w=%2:h=%3:x=%4:y=%5,%6%7")
                                     .arg(regLbl)
                                     .arg(layer.w).arg(layer.h).arg(layer.x).arg(layer.y)
                                     .arg(fxFilter, filtLbl);
                graphSegments << QString("%1%2overlay=x=%3:y=%4%5%6")
                                     .arg(baseLbl, filtLbl)
                                     .arg(layer.x).arg(layer.y)
                                     .arg(enableClause, outLbl);
            } else {
                graphSegments << QString("%1format=rgba,%2%3").arg(regLbl, fxFilter, filtLbl);
                graphSegments << QString("%1%2overlay=x=0:y=0%3%4").arg(baseLbl, filtLbl, enableClause, outLbl);
            }
            cur = outLbl;
        }
    }

    // 2.5. Silence / dead-air jump-cut slicing (before flip/reframe/speed while timestamps are 1:1 with trimmed source).
    if (includeTemporalFilters && opts.removeSilence && !opts.keptSegments.isEmpty() && trimDur > 0.1) {
        QList<TimeRange> validSegs;
        for (const TimeRange &r : opts.keptSegments) {
            const double s = std::clamp(r.start, 0.0, trimDur);
            const double e = std::clamp(r.end, s, trimDur);
            if (e - s > 0.04)
                validSegs.append({s, e});
        }
        if (validSegs.size() == 1) {
            linear << QString("trim=start=%1:end=%2")
                          .arg(validSegs.first().start, 0, 'f', 3)
                          .arg(validSegs.first().end, 0, 'f', 3)
                   << "setpts=PTS-STARTPTS";
        } else if (validSegs.size() >= 2) {
            isComplex = true;
            flushLinear("[vpre_sil]");
            QStringList splitLabels;
            for (int i = 0; i < validSegs.size(); ++i)
                splitLabels << QString("[vks%1]").arg(i);
            graphSegments << QString("%1split=%2%3").arg(cur).arg(validSegs.size()).arg(splitLabels.join(""));

            QStringList concatInputs;
            for (int i = 0; i < validSegs.size(); ++i) {
                const TimeRange &r = validSegs.at(i);
                const QString outSeg = QString("[vkr%1]").arg(i);
                graphSegments << QString("%1trim=start=%2:end=%3,setpts=PTS-STARTPTS%4")
                                     .arg(splitLabels.at(i))
                                     .arg(r.start, 0, 'f', 3)
                                     .arg(r.end, 0, 'f', 3)
                                     .arg(outSeg);
                concatInputs << outSeg;
            }
            graphSegments << QString("%1concat=n=%2:v=1:a=0[vkept]").arg(concatInputs.join("")).arg(validSegs.size());
            cur = "[vkept]";
        }
    }

    // 3. Flip / Rotate.
    if (opts.flipHorizontal)
        linear << "hflip";
    const int rot = ((opts.rotateDegrees % 360) + 360) % 360;
    if (rot == 90)
        linear << "transpose=1";
    else if (rot == 180)
        linear << "hflip,vflip";
    else if (rot == 270)
        linear << "transpose=2";

    // 4. Aspect ratio / Reframe (Crop & Fill or Blur Background).
    // For photo montages in crop mode, buildMultiClipPreamble already scales & crops every photo
    // directly into the target aspect canvas with portrait-safe framing (avoiding double-crop).
    const bool photoDirectAspect = anyClipIsImage(opts) && opts.reframeMode != "blur";
    double arNum = 0.0, arDen = 0.0;
    if (!photoDirectAspect && parseAspectRatio(opts.aspectRatio, &arNum, &arDen)) {
        const double targetAR = arNum / arDen;
        const int effW = (rot == 90 || rot == 270) ? opts.videoHeight : opts.videoWidth;
        const int effH = (rot == 90 || rot == 270) ? opts.videoWidth : opts.videoHeight;

        if (opts.reframeMode == "blur") {
            isComplex = true;
            flushLinear("[vpre_ar]");

            int outW = 1080, outH = 1920;
            if (effW > 0 && effH > 0) {
                const double srcAR = static_cast<double>(effW) / static_cast<double>(effH);
                if (srcAR > targetAR) {
                    outW = makeEven(effW);
                    outH = makeEven(static_cast<int>(std::lround(outW / targetAR)));
                } else {
                    outH = makeEven(effH);
                    outW = makeEven(static_cast<int>(std::lround(outH * targetAR)));
                }
            } else {
                if (opts.aspectRatio == "9:16") { outW = 1080; outH = 1920; }
                else if (opts.aspectRatio == "3:4") { outW = 1080; outH = 1440; }
                else if (opts.aspectRatio == "4:5") { outW = 1080; outH = 1350; }
                else if (opts.aspectRatio == "1:1") { outW = 1080; outH = 1080; }
                else { outW = 1920; outH = 1080; }
            }

            graphSegments << QString("%1split=2[vbg0][vfg0]").arg(cur);
            graphSegments << QString("[vbg0]scale=%1:%2:force_original_aspect_ratio=increase,"
                                     "crop=%1:%2,gblur=sigma=24,setsar=1[vbg]")
                                 .arg(outW).arg(outH);
            graphSegments << QString("[vfg0]scale=%1:%2:force_original_aspect_ratio=decrease,"
                                     "setsar=1[vfg]")
                                 .arg(outW).arg(outH);
            graphSegments << "[vbg][vfg]overlay=(W-w)/2:(H-h)/2[var]";
            cur = "[var]";
        } else {
            const double offset = std::clamp(opts.reframeOffset, -1.0, 1.0);
            if (effW > 0 && effH > 0) {
                const double srcAR = static_cast<double>(effW) / static_cast<double>(effH);
                int cropW = effW, cropH = effH, cropX = 0, cropY = 0;
                if (srcAR > targetAR) {
                    cropH = makeEven(effH);
                    cropW = std::min(effW, makeEven(static_cast<int>(std::lround(cropH * targetAR))));
                    const int maxX = std::max(0, effW - cropW);
                    cropX = std::clamp(static_cast<int>(std::lround(maxX * (offset + 1.0) * 0.5)), 0, maxX);
                    cropY = std::max(0, (effH - cropH) / 2);
                } else {
                    cropW = makeEven(effW);
                    cropH = std::min(effH, makeEven(static_cast<int>(std::lround(cropW / targetAR))));
                    const int maxY = std::max(0, effH - cropH);
                    cropX = std::max(0, (effW - cropW) / 2);
                    cropY = std::clamp(static_cast<int>(std::lround(maxY * (offset + 1.0) * 0.5)), 0, maxY);
                }
                linear << QString("crop=w=%1:h=%2:x=%3:y=%4,setsar=1")
                              .arg(cropW).arg(cropH).arg(cropX).arg(cropY);
            } else {
                const double factor = (offset + 1.0) * 0.5;
                linear << QString("crop=w='if(gt(iw/ih,%1/%2),trunc(ih*%1/%2/2)*2,trunc(iw/2)*2)':"
                                  "h='if(gt(iw/ih,%1/%2),trunc(ih/2)*2,trunc(iw*%2/%1/2)*2)':"
                                  "x='(iw-ow)*%3':y='(ih-oh)*%3',setsar=1")
                              .arg(arNum, 0, 'f', 0)
                              .arg(arDen, 0, 'f', 0)
                              .arg(factor, 0, 'f', 3);
            }
        }
    }

    // 5. Enhance / 1080p.
    if (opts.enhanceVideo) {
        linear << "hqdn3d=1.5:1.5:6:6";
        linear << "scale=w='if(gt(ih,iw),max(iw,1080),-2)':h='if(gt(ih,iw),-2,max(ih,1080))':flags=lanczos";
        linear << "unsharp=5:5:0.7:5:5:0.0";
        linear << "eq=contrast=1.04:saturation=1.06:brightness=0.01";
    }

    // 5b. Static Zoom punch-in & Dynamic Camera Motion (Ken Burns / Pan / Shake / Beat Pulse).
    const double zoom = std::clamp(opts.zoomLevel, 1.0, 2.0);
    if (zoom > 1.01) {
        int workW = 1280, workH = 720;
        computeWorkingFrameSize(opts, &workW, &workH);
        linear << QString("crop=w='trunc(iw/%1/2)*2':h='trunc(ih/%1/2)*2':x='(iw-ow)/2':y='(ih-oh)/2'")
                      .arg(zoom, 0, 'f', 3);
        if (opts.videoWidth > 0 && opts.videoHeight > 0)
            linear << QString("scale=%1:%2:flags=lanczos").arg(workW).arg(workH);
        else
            linear << QString("scale=w='trunc(iw*%1/2)*2':h='trunc(ih*%1/2)*2':flags=lanczos").arg(zoom, 0, 'f', 3);
    }

    if (includeTemporalFilters && opts.cameraMotion != "none" && !opts.cameraMotion.isEmpty()) {
        int workW = 1280, workH = 720;
        computeWorkingFrameSize(opts, &workW, &workH);
        const double motDur = std::max(0.5, computePreSpeedDuration(opts));
        if (opts.cameraMotion == "zoom_in") {
            linear << QString("scale=w='max(%1,trunc(iw*(1+0.18*min(1,t/%3))/2)*2)':"
                              "h='max(%2,trunc(ih*(1+0.18*min(1,t/%3))/2)*2)':eval=frame")
                          .arg(workW).arg(workH).arg(motDur, 0, 'f', 2);
            linear << QString("crop=w=%1:h=%2:x='(iw-ow)/2':y='(ih-oh)/2'").arg(workW).arg(workH);
        } else if (opts.cameraMotion == "zoom_out") {
            linear << QString("scale=w='max(%1,trunc(iw*(1.18-0.18*min(1,t/%3))/2)*2)':"
                              "h='max(%2,trunc(ih*(1.18-0.18*min(1,t/%3))/2)*2)':eval=frame")
                          .arg(workW).arg(workH).arg(motDur, 0, 'f', 2);
            linear << QString("crop=w=%1:h=%2:x='(iw-ow)/2':y='(ih-oh)/2'").arg(workW).arg(workH);
        } else if (opts.cameraMotion == "pan_left") {
            linear << "scale=w='trunc(iw*1.16/2)*2':h='trunc(ih*1.16/2)*2'";
            linear << QString("crop=w='trunc(iw/1.16/2)*2':h='trunc(ih/1.16/2)*2':"
                              "x='(iw-ow)*(1-min(1,t/%1))':y='(ih-oh)/2'")
                          .arg(motDur, 0, 'f', 2);
        } else if (opts.cameraMotion == "pan_right") {
            linear << "scale=w='trunc(iw*1.16/2)*2':h='trunc(ih*1.16/2)*2'";
            linear << QString("crop=w='trunc(iw/1.16/2)*2':h='trunc(ih/1.16/2)*2':"
                              "x='(iw-ow)*min(1,t/%1)':y='(ih-oh)/2'")
                          .arg(motDur, 0, 'f', 2);
        } else if (opts.cameraMotion == "shake") {
            QStringList beatTerms;
            for (double b : opts.beatTimestamps) {
                if (b < 0.0 || b > motDur + 0.2)
                    continue;
                beatTerms << QString("max(0,1-abs(t-%1)/0.14)").arg(b, 0, 'f', 3);
                if (beatTerms.size() >= 48)
                    break;
            }
            linear << "scale=w='trunc(iw*1.10/2)*2':h='trunc(ih*1.10/2)*2'";
            if (!beatTerms.isEmpty()) {
                const QString env = QString("(0.14+0.26*min(1,%1))").arg(beatTerms.join("+"));
                linear << QString("crop=w='trunc(iw/1.10/2)*2':h='trunc(ih/1.10/2)*2':"
                                  "x='(iw-ow)/2+sin(t*19)*(iw-ow)*%1':y='(ih-oh)/2+cos(t*15)*(ih-oh)*%1'")
                              .arg(env);
            } else {
                linear << "crop=w='trunc(iw/1.10/2)*2':h='trunc(ih/1.10/2)*2':"
                          "x='(iw-ow)/2+sin(t*19)*(iw-ow)*0.32':y='(ih-oh)/2+cos(t*15)*(ih-oh)*0.32'";
            }
        } else if (opts.cameraMotion == "pulse") {
            QStringList beatTerms;
            for (double b : opts.beatTimestamps) {
                if (b < 0.0 || b > motDur + 0.2)
                    continue;
                beatTerms << QString("max(0,1-abs(t-%1)/0.14)").arg(b, 0, 'f', 3);
                if (beatTerms.size() >= 48)
                    break;
            }
            if (!beatTerms.isEmpty()) {
                const QString pulseFactor = QString("1.0+0.09*min(1,%1)").arg(beatTerms.join("+"));
                linear << QString("scale=w='max(%1,trunc(iw*(%3)/2)*2)':"
                                  "h='max(%2,trunc(ih*(%3)/2)*2)':eval=frame")
                              .arg(workW).arg(workH).arg(pulseFactor);
            } else {
                linear << QString("scale=w='max(%1,trunc(iw*(1.04+0.05*abs(sin(t*PI*2)))/2)*2)':"
                                  "h='max(%2,trunc(ih*(1.04+0.05*abs(sin(t*PI*2)))/2)*2)':eval=frame")
                              .arg(workW).arg(workH);
            }
            linear << QString("crop=w=%1:h=%2:x='(iw-ow)/2':y='(ih-oh)/2'").arg(workW).arg(workH);
        }
    }

    // 6. Speed / Slow-Mo / Smooth-Interp / 1-Segment Speed Ramp.
    if (includeTemporalFilters) {
        const double baseSpeed = std::clamp(opts.playbackSpeed, 0.25, 2.0);
        const QList<SpeedSegment> rampSegs = buildSpeedSegments(opts);
        const bool useBlend = (opts.smoothSlowMo == "blend");
        const bool useOptical = (opts.smoothSlowMo == "optical");

        if (rampSegs.size() >= 2) {
            isComplex = true;
            flushLinear("[vpre_spd]");

            QStringList splitLabels;
            for (int i = 0; i < rampSegs.size(); ++i)
                splitLabels << QString("[vs%1]").arg(i);
            graphSegments << QString("%1split=%2%3").arg(cur).arg(rampSegs.size()).arg(splitLabels.join(""));

            const bool anySmooth = useBlend || useOptical;
            QStringList concatInputs;
            for (int i = 0; i < rampSegs.size(); ++i) {
                const SpeedSegment &seg = rampSegs.at(i);
                QStringList segFilters;
                segFilters << QString("trim=start=%1:end=%2")
                                  .arg(seg.start, 0, 'f', 3)
                                  .arg(seg.end, 0, 'f', 3);
                if (std::abs(seg.speed - 1.0) > 0.005)
                    segFilters << QString("setpts=(PTS-STARTPTS)/%1").arg(seg.speed, 0, 'f', 4);
                else
                    segFilters << "setpts=PTS-STARTPTS";

                if (anySmooth) {
                    if (seg.speed < 0.99) {
                        if (useOptical)
                            segFilters << "minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:vsbmc=1" << "fps=60";
                        else
                            segFilters << "framerate=fps=60" << "fps=60";
                    } else {
                        segFilters << "fps=60";
                    }
                }
                const QString outSeg = QString("[vr%1]").arg(i);
                graphSegments << QString("%1%2%3").arg(splitLabels.at(i), segFilters.join(','), outSeg);
                concatInputs << outSeg;
            }
            graphSegments << QString("%1concat=n=%2:v=1:a=0[vspd]")
                                 .arg(concatInputs.join("")).arg(rampSegs.size());
            cur = "[vspd]";
        } else {
            const double spd = (rampSegs.size() == 1) ? rampSegs.first().speed : baseSpeed;
            if (std::abs(spd - 1.0) > 0.005) {
                linear << QString("setpts=PTS/%1").arg(spd, 0, 'f', 4);
                if (spd < 0.99) {
                    if (useOptical)
                        linear << "minterpolate=fps=60:mi_mode=mci:mc_mode=aobmc:vsbmc=1" << "fps=60";
                    else if (useBlend)
                        linear << "framerate=fps=60" << "fps=60";
                }
            }
        }

        // 7. Reverse / Boomerang.
        if (opts.playbackMode == "reverse") {
            linear << "reverse";
        } else if (opts.playbackMode == "boomerang") {
            isComplex = true;
            flushLinear("[vpre_bm]");
            graphSegments << QString("%1split=2[vbmf][vbmr0]").arg(cur);
            graphSegments << "[vbmr0]reverse[vbmr]";
            graphSegments << "[vbmf][vbmr]concat=n=2:v=1:a=0[vbm]";
            cur = "[vbm]";
        }

        // 8. Freeze Frame Hold (tpad).
        const double fStart = std::clamp(opts.freezeStartSec, 0.0, 3.0);
        const double fEnd = std::clamp(opts.freezeEndSec, 0.0, 3.0);
        if (fStart > 0.01 || fEnd > 0.01) {
            QStringList tpadParts;
            if (fStart > 0.01)
                tpadParts << QString("start_duration=%1:start_mode=clone").arg(fStart, 0, 'f', 3);
            if (fEnd > 0.01)
                tpadParts << QString("stop_duration=%1:stop_mode=clone").arg(fEnd, 0, 'f', 3);
            linear << ("tpad=" + tpadParts.join(':'));
        }
    }

    // 9. Color Preset + Custom Color Sliders + 3D LUT + Vignette.
    const QString colorF = colorPresetFilter(opts.colorPreset);
    if (!colorF.isEmpty())
        linear << colorF;
    const QString customColorF = customColorFilter(opts);
    if (!customColorF.isEmpty())
        linear << customColorF;
    if (!opts.lutPath.trimmed().isEmpty())
        linear << QString("lut3d=file='%1'").arg(escapeFilterValue(opts.lutPath.trimmed()));
    if (opts.vignette)
        linear << "vignette=PI/4";

    // 9b. Creative Visual FX & Stackable Overlays.
    if (opts.videoEffect == "vhs") {
        linear << "chromashift=cbh=-3:crh=3" << "noise=alls=14:allf=t+u" << "eq=saturation=0.88:contrast=1.06";
    } else if (opts.videoEffect == "glitch") {
        linear << "rgbashift=rh=-6:bh=6:rv=2:bv=-2" << "eq=contrast=1.14:saturation=1.15";
    } else if (opts.videoEffect == "dreamy") {
        isComplex = true;
        flushLinear("[vpre_dr]");
        graphSegments << QString("%1split=2[vdr0][vdr1]").arg(cur);
        graphSegments << "[vdr1]gblur=sigma=14,eq=brightness=0.06[vdrb]";
        graphSegments << "[vdr0][vdrb]blend=all_mode=screen:all_opacity=0.38[vdro]";
        cur = "[vdro]";
    } else if (opts.videoEffect == "pixel") {
        linear << "pixelize=w=12:h=12";
    } else if (opts.videoEffect == "sketch") {
        linear << "edgedetect=low=0.1:high=0.35:mode=colormix";
    } else if (opts.videoEffect == "trails") {
        linear << "lagfun=decay=0.92";
    } else if (opts.videoEffect == "mirror") {
        isComplex = true;
        flushLinear("[vpre_mir]");
        graphSegments << QString("%1crop=trunc(iw/4)*2:ih:0:0,split=2[vml][vmr0]").arg(cur);
        graphSegments << "[vmr0]hflip[vmr]";
        graphSegments << "[vml][vmr]hstack[vmir]";
        cur = "[vmir]";
    } else if (opts.videoEffect == "negative") {
        linear << "negate";
    }

    if (opts.blurAmount > 0.01) {
        const double sigma = std::clamp(opts.blurAmount, 0.0, 1.0) * 18.0;
        linear << QString("gblur=sigma=%1").arg(sigma, 0, 'f', 2);
    }
    if (opts.chromaShift > 0.01) {
        const int px = std::max(1, static_cast<int>(std::lround(std::clamp(opts.chromaShift, 0.0, 1.0) * 10.0)));
        linear << QString("rgbashift=rh=-%1:bh=%1").arg(px);
    }
    if (opts.bloomAmount > 0.01) {
        isComplex = true;
        flushLinear("[vpre_bl]");
        const double opacity = std::clamp(opts.bloomAmount, 0.0, 1.0) * 0.55;
        graphSegments << QString("%1split=2[vbl0][vbl1]").arg(cur);
        graphSegments << "[vbl1]gblur=sigma=14,eq=brightness=0.05[vblb]";
        graphSegments << QString("[vbl0][vblb]blend=all_mode=screen:all_opacity=%1[vblo]").arg(opacity, 0, 'f', 2);
        cur = "[vblo]";
    }
    if (opts.filmGrain > 0.01) {
        const int strength = 4 + static_cast<int>(std::lround(std::clamp(opts.filmGrain, 0.0, 1.0) * 24.0));
        linear << QString("noise=alls=%1:allf=t+u").arg(strength);
    }
    if (opts.cinemaBars) {
        linear << "drawbox=x=0:y=0:w=iw:h=ih*0.12:color=black@1:t=fill"
               << "drawbox=x=0:y=ih-ih*0.12:w=iw:h=ih*0.12:color=black@1:t=fill";
    }
    if (opts.frameStyle == "thin") {
        linear << "drawbox=x=0:y=0:w=iw:h=ih:color=white@0.92:t=max(4\\,min(iw\\,ih)/70)";
    } else if (opts.frameStyle == "polaroid") {
        linear << "pad=iw+round(iw*0.08):ih+round(ih*0.16):(ow-iw)/2:round(ih*0.04):white"
               << "scale=w='trunc(iw/2)*2':h='trunc(ih/2)*2'";
    } else if (opts.frameStyle == "film") {
        linear << "drawbox=x=0:y=0:w=iw*0.045:h=ih:color=black@1:t=fill"
               << "drawbox=x=iw-iw*0.045:y=0:w=iw*0.045:h=ih:color=black@1:t=fill";
    }

    // 10. Video Fade In / Out.
    if (includeTemporalFilters) {
        const double finalDur = computeEffectiveDuration(opts);
        if (opts.videoFadeIn && finalDur > 0.5) {
            const double fadeDur = std::min(0.4, finalDur * 0.25);
            linear << QString("fade=t=in:st=0:d=%1").arg(fadeDur, 0, 'f', 3);
        }
        if (opts.videoFadeOut && finalDur > 0.8) {
            const double fadeDur = std::min(0.5, finalDur * 0.15);
            const double fadeStart = std::max(0.0, finalDur - fadeDur);
            linear << QString("fade=t=out:st=%1:d=%2")
                          .arg(fadeStart, 0, 'f', 3)
                          .arg(fadeDur, 0, 'f', 3);
        }
    }

    // 11. Quick Text Overlay (5 typography styles & 3 sizes) & Subtitle Burn-In.
    const QString textTrimmed = opts.overlayText.trimmed();
    if (!textTrimmed.isEmpty()) {
        QString yExpr = "h-text_h-h*0.08";
        if (opts.overlayPosition == "top")
            yExpr = "h*0.08";
        else if (opts.overlayPosition == "center")
            yExpr = "(h-text_h)/2";

        QString sizeExpr = "max(24\\,h/22)";
        if (opts.overlaySize == "small")
            sizeExpr = "max(18\\,h/28)";
        else if (opts.overlaySize == "large")
            sizeExpr = "max(32\\,h/15)";

        QString styleParams;
        if (opts.overlayStyle == "bold") {
            styleParams = "font='Sans Bold':fontcolor=white:borderw=5:bordercolor=black@1.0";
        } else if (opts.overlayStyle == "neon") {
            styleParams = "font='Sans Bold':fontcolor=#FFD60A:borderw=3:bordercolor=black@0.9:shadowcolor=#FFD60A@0.45:shadowx=0:shadowy=0";
        } else if (opts.overlayStyle == "minimal") {
            styleParams = "font='Sans':fontcolor=white:shadowcolor=black@0.75:shadowx=2:shadowy=2";
        } else if (opts.overlayStyle == "cinema") {
            styleParams = "font='Sans Bold':fontcolor=#FDE047:borderw=2:bordercolor=black@0.9:shadowcolor=black@0.7:shadowx=2:shadowy=2";
        } else {
            styleParams = "font='Sans Bold':fontcolor=white:borderw=2:bordercolor=black@0.85:box=1:boxcolor=black@0.45:boxborderw=10";
        }

        QString textEnable;
        if (includeTemporalFilters && opts.hookEnabled) {
            const double dropT = std::clamp(opts.beatDropSec, 0.08, 30.0);
            if (opts.overlayTiming == "hook")
                textEnable = QString(":enable='lt(t,%1)'").arg(dropT, 0, 'f', 3);
            else if (opts.overlayTiming == "drop")
                textEnable = QString(":enable='gte(t,%1)'").arg(dropT, 0, 'f', 3);
        }

        linear << QString("drawtext=text='%1':%2:fontsize=%3:x=(w-text_w)/2:y=%4%5")
                      .arg(escapeDrawtextText(textTrimmed), styleParams, sizeExpr, yExpr, textEnable);
    }
    if (!opts.subtitlePath.trimmed().isEmpty()) {
        linear << QString("subtitles='%1'").arg(escapeFilterValue(opts.subtitlePath.trimmed()));
    }

    // 11b. Hook Sticker / Flag PNG & Center Drop Emblem / Watermark PNG overlays.
    if (hookImageInputIdx >= 0 || emblemInputIdx >= 0) {
        int workW = 1080, workH = 1440;
        computeWorkingFrameSize(opts, &workW, &workH);
        const double dropT = std::clamp(opts.beatDropSec, 0.08, 30.0);

        if (hookImageInputIdx >= 0) {
            isComplex = true;
            flushLinear("[vpre_himg]");
            const double sc = std::clamp(opts.hookImageScale, 0.10, 0.65);
            const double yNorm = std::clamp(opts.hookImageY, 0.10, 0.90);
            const int targetOvW = makeEven(std::max(32, static_cast<int>(std::lround(workW * sc))));
            graphSegments << QString("[%1:v:0]scale=%2:-2,format=rgba[vhookimg]")
                                 .arg(hookImageInputIdx).arg(targetOvW);
            QString en;
            if (includeTemporalFilters && opts.hookEnabled)
                en = QString(":enable='lt(t,%1)'").arg(dropT, 0, 'f', 3);
            graphSegments << QString("%1[vhookimg]overlay=x=(W-w)/2:y=round(H*%2-h/2):eof_action=repeat:shortest=0%3[vpost_himg]")
                                 .arg(cur).arg(yNorm, 0, 'f', 3).arg(en);
            cur = "[vpost_himg]";
        }

        if (emblemInputIdx >= 0) {
            isComplex = true;
            flushLinear("[vpre_emb]");
            const double sc = std::clamp(opts.emblemScale, 0.10, 0.75);
            const double op = std::clamp(opts.emblemOpacity, 0.10, 1.0);
            const int targetOvW = makeEven(std::max(32, static_cast<int>(std::lround(workW * sc))));
            QString alphaFilter = (op < 0.995)
                ? QString(",colorchannelmixer=aa=%1").arg(op, 0, 'f', 3)
                : QString();
            graphSegments << QString("[%1:v:0]scale=%2:-2,format=rgba%3[vembimg]")
                                 .arg(emblemInputIdx).arg(targetOvW).arg(alphaFilter);
            QString en;
            if (includeTemporalFilters && opts.hookEnabled) {
                if (opts.emblemTiming == "drop")
                    en = QString(":enable='gte(t,%1)'").arg(dropT, 0, 'f', 3);
                else if (opts.emblemTiming == "hook")
                    en = QString(":enable='lt(t,%1)'").arg(dropT, 0, 'f', 3);
            }
            graphSegments << QString("%1[vembimg]overlay=x=(W-w)/2:y=(H-h)/2:eof_action=repeat:shortest=0%2[vpost_emb]")
                                 .arg(cur, en);
            cur = "[vpost_emb]";
        }
    }

    // 12. VAAPI surface upload when hardware VAAPI encoding is active.
    if (includeVaapiUpload)
        linear << "format=nv12" << "hwupload";

    if (isComplexOut)
        *isComplexOut = isComplex;

    if (!isComplex)
        return linear.join(',');

    if (!linear.isEmpty()) {
        flushLinear(outLabel);
    } else if (cur != outLabel) {
        graphSegments << QString("%1null%2").arg(cur, outLabel);
    }
    return graphSegments.join(';');
}

QString Backend::buildVideoFilterChain(const ExportOptions &opts) {
    bool isComplex = false;
    return buildVideoFilterGraph(opts, "[0:v:0]", "[vout]", &isComplex, false);
}

QStringList Backend::buildVidstabPass1Args(const ExportOptions &opts, const QString &trfPath) {
    const bool trimmed = opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);

    QStringList args{"-v", "error", "-y", "-progress", "pipe:1", "-nostats"};
    if (trimmed) {
        if (trimStart > 0.01)
            args << "-ss" << QString::number(trimStart, 'f', 3);
        if (trimDur > 0.05)
            args << "-t" << QString::number(trimDur, 'f', 3);
    }
    args << "-i" << opts.videoPath
         << "-vf" << QString("vidstabdetect=shakiness=5:accuracy=15:result='%1'").arg(escapeFilterValue(trfPath))
         << "-f" << "null" << "-";
    return args;
}

QStringList Backend::buildGifArgs(const ExportOptions &opts) {
    const bool useClipPreamble = (opts.clipPaths.size() >= 2) || anyClipIsImage(opts);
    const bool trimmed = !useClipPreamble && opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);

    QStringList args{"-v", "error", "-y", "-progress", "pipe:1", "-nostats"};
    if (useClipPreamble) {
        appendClipInputs(args, opts, nullptr);
    } else {
        if (trimmed) {
            if (trimStart > 0.01)
                args << "-ss" << QString::number(trimStart, 'f', 3);
            if (trimDur > 0.05)
                args << "-t" << QString::number(trimDur, 'f', 3);
        }
        args << "-i" << opts.videoPath;
    }

    QStringList fcParts;
    QString vIn = "[0:v:0]";
    if (useClipPreamble) {
        fcParts << buildMultiClipPreamble(opts, false, &vIn, nullptr);
    }

    bool isComplexVideo = false;
    const QString videoGraph = buildVideoFilterGraph(opts, vIn, "[vgif_in]", &isComplexVideo, false);
    if (isComplexVideo) {
        fcParts << videoGraph;
        vIn = "[vgif_in]";
    } else if (!videoGraph.isEmpty()) {
        fcParts << QString("%1%2[vgif_in]").arg(vIn, videoGraph);
        vIn = "[vgif_in]";
    }

    fcParts << QString("%1fps=15,scale='min(480,iw)':-1:flags=lanczos,split[gif0][gif1]").arg(vIn);
    fcParts << "[gif0]palettegen=stats_mode=diff[pal]";
    fcParts << "[gif1][pal]paletteuse=dither=bayer:bayer_scale=3[gifout]";

    args << "-filter_complex" << fcParts.join(';')
         << "-map" << "[gifout]"
         << "-an"
         << opts.tempOutputPath;
    return args;
}

QStringList Backend::buildAudioOnlyArgs(const ExportOptions &opts) {
    const bool useClipPreamble = (opts.clipPaths.size() >= 2) || anyClipIsImage(opts);
    const bool hasNewAudio = !opts.audioPath.trimmed().isEmpty();
    const bool trimmed = !useClipPreamble && opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);
    const double finalDur = computeEffectiveDuration(opts);
    const QList<ResolvedSfxEvent> sfxEvents = collectSfxEvents(opts, finalDur);
    const bool hasSfx = !sfxEvents.isEmpty();
    const bool mixOriginal = hasNewAudio && opts.originalVolume > 0.001 &&
                             (opts.videoHasAudio || !opts.isolatedVocalsPath.isEmpty());
    const bool needOrigInputs = (!hasNewAudio && opts.videoHasAudio && opts.isolatedVocalsPath.isEmpty()) ||
                                (mixOriginal && opts.isolatedVocalsPath.isEmpty());

    QStringList args{"-v", "error", "-y", "-progress", "pipe:1", "-nostats"};
    int nextInputIdx = 0;

    if (needOrigInputs) {
        if (useClipPreamble) {
            appendClipInputs(args, opts, &nextInputIdx);
        } else {
            if (trimmed) {
                if (trimStart > 0.01)
                    args << "-ss" << QString::number(trimStart, 'f', 3);
                if (trimDur > 0.05)
                    args << "-t" << QString::number(trimDur, 'f', 3);
            }
            args << "-i" << opts.videoPath;
            ++nextInputIdx;
        }
    }

    int audioInputIdx = -1;
    if (hasNewAudio) {
        args << "-stream_loop" << "-1";
        if (opts.audioStart > 0.01)
            args << "-ss" << QString::number(opts.audioStart, 'f', 3);
        args << "-i" << opts.audioPath;
        audioInputIdx = nextInputIdx++;
    }

    int vocalsInputIdx = -1;
    if (!opts.isolatedVocalsPath.isEmpty()) {
        args << "-i" << opts.isolatedVocalsPath;
        vocalsInputIdx = nextInputIdx++;
    }

    const QHash<QString, int> customSfxMap = appendCustomSfxInputs(args, sfxEvents, &nextInputIdx);

    const QStringList postAudioFilters = buildPostAudioFilters(opts, finalDur);
    QStringList fcParts;
    QString origRef = (vocalsInputIdx >= 0) ? QString("[%1:a:0]").arg(vocalsInputIdx) : QString("[0:a:0]");

    if (useClipPreamble && needOrigInputs) {
        QString vDummy;
        fcParts << buildMultiClipPreamble(opts, true, &vDummy, &origRef);
        // Sink unused video pad so filter_complex doesn't leave an unconnected output.
        fcParts << QString("%1nullsink").arg(vDummy);
    }

    const QString baseTarget = hasSfx ? QString("[abase_sfx]") : QString("[aout]");
    if (!hasNewAudio) {
        const bool keepOrigAudio = opts.videoHasAudio || vocalsInputIdx >= 0;
        if (!keepOrigAudio && hasSfx) {
            appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, {}, "[aout]", finalDur);
            args << "-filter_complex" << fcParts.join(';') << "-map" << "[aout]";
        } else {
            const double effOrigVol = opts.originalVolume > 0.001 ? opts.originalVolume : 1.0;
            if (!fcParts.isEmpty() || hasSfx) {
                fcParts << buildOrigAudioGraphImpl(opts, origRef, baseTarget, effOrigVol, postAudioFilters, false);
                if (hasSfx)
                    appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
                args << "-filter_complex" << fcParts.join(';') << "-map" << "[aout]";
            } else {
                bool complexA = false;
                const QStringList aGraph = buildOrigAudioGraphImpl(opts, origRef, "[aout]", effOrigVol, postAudioFilters, false, &complexA);
                if (complexA) {
                    args << "-filter_complex" << aGraph.join(';') << "-map" << "[aout]";
                } else {
                    const QString origMap = (vocalsInputIdx >= 0) ? QString("%1:a:0").arg(vocalsInputIdx) : QString("0:a:0");
                    args << "-map" << origMap;
                    const QStringList lin = buildOrigAudioGraphImpl(opts, origRef, {}, effOrigVol, postAudioFilters, false);
                    if (lin.size() > 1)
                        args << "-af" << lin.join(',');
                }
            }
        }
    } else if (mixOriginal) {
        appendMixAudioGraph(fcParts, opts, origRef, audioInputIdx, finalDur, postAudioFilters, baseTarget);
        if (hasSfx)
            appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
        args << "-filter_complex" << fcParts.join(';') << "-map" << "[aout]";
    } else if (hasSfx) {
        QStringList af;
        if (opts.cleanSpeech)
            af << "highpass=f=80" << "afftdn" << "speechnorm";
        if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
            af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
        af << postAudioFilters;
        if (finalDur > 0.1)
            af << QString("atrim=duration=%1").arg(finalDur, 0, 'f', 3) << "asetpts=PTS-STARTPTS";
        af << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
        fcParts << QString("[%1:a:0]%2[abase_sfx]").arg(audioInputIdx).arg(af.join(','));
        appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, "[abase_sfx]", "[aout]", finalDur);
        args << "-filter_complex" << fcParts.join(';') << "-map" << "[aout]";
    } else {
        args << "-map" << QString("%1:a:0").arg(audioInputIdx);
        QStringList af;
        if (opts.cleanSpeech)
            af << "highpass=f=80" << "afftdn" << "speechnorm";
        if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
            af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
        af << postAudioFilters;
        if (!af.isEmpty())
            args << "-af" << af.join(',');
        if (finalDur > 0.1)
            args << "-t" << QString::number(finalDur, 'f', 3);
    }

    args << "-vn";
    if (opts.tempOutputPath.endsWith(".mp3", Qt::CaseInsensitive)) {
        args << "-c:a" << "libmp3lame" << "-q:a" << "2";
    } else {
        args << "-c:a" << "aac" << "-b:a" << "192k" << "-movflags" << "+faststart";
    }
    if ((mixOriginal || hasSfx) && finalDur > 0.1)
        args << "-t" << QString::number(finalDur, 'f', 3);
    args << opts.tempOutputPath;
    return args;
}

QStringList Backend::buildFrameExportArgs(const ExportOptions &opts, double timestampSeconds,
                                          const QString &outPngPath) {
    const double ts = std::clamp(timestampSeconds, 0.0, std::max(0.0, opts.videoDuration));
    const bool singleImg = anyClipIsImage(opts) && opts.clipPaths.size() <= 1;
    QStringList args{"-v", "error", "-y"};
    if (!singleImg && ts > 0.005)
        args << "-ss" << QString::number(ts, 'f', 3);
    args << "-i" << opts.videoPath;

    // Filter timed masks & effect layers to those active at this exact frame timestamp.
    ExportOptions frameOpts = opts;
    QList<MaskBox> activeMasks;
    for (const MaskBox &m : opts.masks) {
        if (!m.hasTimeRange || (ts >= m.start - 0.02 && ts <= m.end + 0.02))
            activeMasks.append(m);
    }
    frameOpts.masks = activeMasks;

    QList<EffectLayer> activeLayers;
    for (const EffectLayer &l : opts.effectLayers) {
        if (!l.hasTimeRange || (ts >= l.start - 0.02 && ts <= l.end + 0.02))
            activeLayers.append(l);
    }
    frameOpts.effectLayers = activeLayers;

    bool isComplex = false;
    const QString vf = buildVideoFilterGraph(frameOpts, "[0:v:0]", "[vout]", &isComplex, false, false);
    if (isComplex) {
        args << "-filter_complex" << vf << "-map" << "[vout]";
    } else {
        args << "-map" << "0:v:0";
        if (!vf.isEmpty())
            args << "-vf" << vf;
    }
    args << "-vframes" << "1" << outPngPath;
    return args;
}

QStringList Backend::buildFfmpegArgs(const ExportOptions &opts) {
    if (opts.exportFormat == "gif")
        return buildGifArgs(opts);
    if (opts.exportFormat == "audio")
        return buildAudioOnlyArgs(opts);

    const bool useClipPreamble = (opts.clipPaths.size() >= 2) || anyClipIsImage(opts);
    const bool isPass1 = (opts.twoPassNumber == 1);
    const bool isPass2 = (opts.twoPassNumber == 2);
    const bool hasNewAudio = !isPass1 && !opts.audioPath.trimmed().isEmpty();
    const bool trimmed = !useClipPreamble && opts.videoDuration > 0.1 &&
        (opts.videoTrimStart > 0.05 || (opts.videoTrimEnd > 0.0 && opts.videoTrimEnd < opts.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, opts.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(opts);
    const double finalDur = computeEffectiveDuration(opts);
    const QList<ResolvedSfxEvent> sfxEvents = isPass1 ? QList<ResolvedSfxEvent>{} : collectSfxEvents(opts, finalDur);
    const bool hasSfx = !sfxEvents.isEmpty();

    const bool needVideoEncode = hasVideoEdits(opts) || isPass1 || isPass2;
    const bool useHw = !isPass1 && !isPass2 && needVideoEncode && opts.useHardwareEncode && !opts.hwEncoder.isEmpty();
    const bool useVaapi = useHw && (opts.hwEncoder == "h264_vaapi");

    QStringList args{"-v", "error", "-y", "-progress", "pipe:1", "-nostats"};
    if (useVaapi) {
        const QString dev = opts.vaapiDevice.isEmpty() ? QString("/dev/dri/renderD128") : opts.vaapiDevice;
        args << "-vaapi_device" << dev;
    }

    int nextInputIdx = 0;
    if (useClipPreamble) {
        appendClipInputs(args, opts, &nextInputIdx);
    } else {
        if (trimmed) {
            if (trimStart > 0.01)
                args << "-ss" << QString::number(trimStart, 'f', 3);
            if (trimDur > 0.05)
                args << "-t" << QString::number(trimDur, 'f', 3);
        }
        args << "-i" << opts.videoPath;
        ++nextInputIdx;
    }

    int audioInputIdx = -1;
    if (hasNewAudio) {
        args << "-stream_loop" << "-1";
        if (opts.audioStart > 0.01)
            args << "-ss" << QString::number(opts.audioStart, 'f', 3);
        args << "-i" << opts.audioPath;
        audioInputIdx = nextInputIdx++;
    }

    int vocalsInputIdx = -1;
    if (!isPass1 && !opts.isolatedVocalsPath.isEmpty()) {
        args << "-i" << opts.isolatedVocalsPath;
        vocalsInputIdx = nextInputIdx++;
    }

    const QHash<QString, int> customSfxMap = appendCustomSfxInputs(args, sfxEvents, &nextInputIdx);

    int hookImgInputIdx = -1;
    if (!opts.hookImagePath.trimmed().isEmpty()) {
        args << "-i" << opts.hookImagePath.trimmed();
        hookImgInputIdx = nextInputIdx++;
    }
    int emblemInputIdx = -1;
    if (!opts.emblemPath.trimmed().isEmpty()) {
        args << "-i" << opts.emblemPath.trimmed();
        emblemInputIdx = nextInputIdx++;
    }

    QStringList preambleParts;
    QString vInLabel = "[0:v:0]";
    QString aJoinedLabel;
    const bool needOrigAudioFromClips = !isPass1 && useClipPreamble && opts.videoHasAudio &&
                                        opts.isolatedVocalsPath.isEmpty() &&
                                        (!hasNewAudio || opts.originalVolume > 0.001);
    if (useClipPreamble) {
        preambleParts = buildMultiClipPreamble(opts, needOrigAudioFromClips, &vInLabel, &aJoinedLabel);
    }

    bool isComplexVideo = false;
    QString videoGraph = buildVideoFilterGraph(opts, vInLabel, "[vout]", &isComplexVideo, useVaapi,
                                               true, hookImgInputIdx, emblemInputIdx);
    if (useClipPreamble) {
        if (!isComplexVideo) {
            if (!videoGraph.isEmpty())
                preambleParts << QString("%1%2[vout]").arg(vInLabel, videoGraph);
            else
                preambleParts << QString("%1null[vout]").arg(vInLabel);
        } else {
            preambleParts << videoGraph;
        }
        videoGraph = preambleParts.join(';');
        isComplexVideo = true;
    }

    const QStringList postAudioFilters = buildPostAudioFilters(opts, finalDur);
    bool hasOutputAudio = false;

    if (isPass1) {
        // 2-pass target-MB pass 1: video only to /dev/null.
        if (isComplexVideo) {
            args << "-filter_complex" << videoGraph << "-map" << "[vout]";
        } else {
            args << "-map" << "0:v:0";
            if (!videoGraph.isEmpty())
                args << "-vf" << videoGraph;
        }
        args << "-an"
             << "-c:v" << "libx264"
             << "-preset" << "medium"
             << "-b:v" << QString("%1k").arg(std::max(100, opts.targetVideoBitrateKbps))
             << "-pass" << "1"
             << "-passlogfile" << opts.passLogFile
             << "-pix_fmt" << "yuv420p"
             << "-f" << "null" << "-";
        return args;
    }

    if (!hasNewAudio) {
        const bool keepOrigAudio = opts.videoHasAudio || vocalsInputIdx >= 0;
        hasOutputAudio = keepOrigAudio || hasSfx;
        const double effOrigVol = opts.originalVolume > 0.001 ? opts.originalVolume : 1.0;

        if (!keepOrigAudio && !hasSfx) {
            if (isComplexVideo) {
                args << "-filter_complex" << videoGraph << "-map" << "[vout]";
            } else {
                args << "-map" << "0:v:0";
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            }
            args << "-an";
        } else if (!keepOrigAudio && hasSfx) {
            QStringList fcParts;
            if (isComplexVideo)
                fcParts << videoGraph;
            appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, {}, "[aout]", finalDur);
            args << "-filter_complex" << fcParts.join(';');
            if (isComplexVideo) {
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else {
                args << "-map" << "0:v:0" << "-map" << "[aout]";
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            }
        } else {
            const QString origRef = (vocalsInputIdx >= 0)
                ? QString("[%1:a:0]").arg(vocalsInputIdx)
                : (!aJoinedLabel.isEmpty() ? aJoinedLabel : QString("[0:a:0]"));
            const QString origMap = (vocalsInputIdx >= 0)
                ? QString("%1:a:0").arg(vocalsInputIdx)
                : QString("0:a:0");

            const QString baseTarget = hasSfx ? QString("[abase_sfx]") : QString("[aout]");
            bool isComplexAudio = false;
            QStringList audioCheck = buildOrigAudioGraphImpl(opts, origRef, baseTarget, effOrigVol, postAudioFilters, false, &isComplexAudio);
            if (hasSfx) {
                isComplexAudio = true;
                appendSfxMixGraph(audioCheck, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
            }

            if (isComplexVideo) {
                QStringList fcParts;
                fcParts << videoGraph;
                fcParts << audioCheck;
                args << "-filter_complex" << fcParts.join(';');
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else if (isComplexAudio) {
                args << "-filter_complex" << audioCheck.join(';');
                args << "-map" << "0:v:0" << "-map" << "[aout]";
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            } else {
                args << "-map" << "0:v:0" << "-map" << origMap;
                const QStringList linearAf = buildOrigAudioGraphImpl(opts, origRef, {}, effOrigVol, postAudioFilters, false);
                if (linearAf.size() > 1)
                    args << "-af" << linearAf.join(',');
                if (!videoGraph.isEmpty())
                    args << "-vf" << videoGraph;
            }
        }
    } else {
        hasOutputAudio = true;
        const bool mixOriginal = opts.originalVolume > 0.001 &&
                                 (opts.videoHasAudio || vocalsInputIdx >= 0);
        const QString origRef = (vocalsInputIdx >= 0)
            ? QString("[%1:a:0]").arg(vocalsInputIdx)
            : (!aJoinedLabel.isEmpty() ? aJoinedLabel : QString("[0:a:0]"));
        const QString baseTarget = hasSfx ? QString("[abase_sfx]") : QString("[aout]");

        if (isComplexVideo) {
            QStringList fcParts;
            fcParts << videoGraph;

            if (mixOriginal) {
                appendMixAudioGraph(fcParts, opts, origRef, audioInputIdx, finalDur, postAudioFilters, baseTarget);
                if (hasSfx)
                    appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
                args << "-filter_complex" << fcParts.join(';');
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else {
                QStringList af;
                if (opts.cleanSpeech)
                    af << "highpass=f=80" << "afftdn" << "speechnorm";
                if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
                    af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
                af << postAudioFilters;
                if (hasSfx) {
                    af << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
                    fcParts << QString("[%1:a:0]%2[abase_sfx]").arg(audioInputIdx).arg(af.join(','));
                    appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, "[abase_sfx]", "[aout]", finalDur);
                    args << "-filter_complex" << fcParts.join(';');
                    args << "-map" << "[vout]" << "-map" << "[aout]";
                } else if (!af.isEmpty()) {
                    fcParts << QString("[%1:a:0]%2[aout]").arg(audioInputIdx).arg(af.join(','));
                    args << "-filter_complex" << fcParts.join(';');
                    args << "-map" << "[vout]" << "-map" << "[aout]";
                } else {
                    args << "-filter_complex" << fcParts.join(';');
                    args << "-map" << "[vout]" << "-map" << QString("%1:a:0").arg(audioInputIdx);
                }
            }
        } else if (mixOriginal || hasSfx) {
            QStringList fcParts;
            if (mixOriginal) {
                appendMixAudioGraph(fcParts, opts, origRef, audioInputIdx, finalDur, postAudioFilters, baseTarget);
            } else {
                QStringList af;
                if (opts.cleanSpeech)
                    af << "highpass=f=80" << "afftdn" << "speechnorm";
                if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
                    af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
                af << postAudioFilters;
                af << "aformat=sample_fmts=fltp:sample_rates=44100:channel_layouts=stereo";
                fcParts << QString("[%1:a:0]%2[abase_sfx]").arg(audioInputIdx).arg(af.join(','));
            }
            if (hasSfx)
                appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
            args << "-filter_complex" << fcParts.join(';');
            args << "-map" << "0:v:0" << "-map" << "[aout]";
            if (!videoGraph.isEmpty())
                args << "-vf" << videoGraph;
        } else {
            args << "-map" << "0:v:0" << "-map" << QString("%1:a:0").arg(audioInputIdx);
            QStringList af;
            if (opts.cleanSpeech)
                af << "highpass=f=80" << "afftdn" << "speechnorm";
            if (std::abs(opts.newAudioVolume - 1.0) > 0.005)
                af << QString("volume=%1").arg(opts.newAudioVolume, 0, 'f', 3);
            af << postAudioFilters;
            if (!af.isEmpty())
                args << "-af" << af.join(',');
            if (!videoGraph.isEmpty())
                args << "-vf" << videoGraph;
        }
    }

    if (isPass2) {
        const int vKbps = std::max(100, opts.targetVideoBitrateKbps);
        args << "-c:v" << "libx264"
             << "-preset" << "medium"
             << "-b:v" << QString("%1k").arg(vKbps)
             << "-maxrate" << QString("%1k").arg(static_cast<int>(std::lround(vKbps * 1.5)))
             << "-bufsize" << QString("%1k").arg(vKbps * 2)
             << "-pass" << "2"
             << "-passlogfile" << opts.passLogFile
             << "-pix_fmt" << "yuv420p";
    } else if (needVideoEncode) {
        if (useVaapi) {
            args << "-c:v" << "h264_vaapi" << "-qp" << "20";
        } else if (useHw && opts.hwEncoder == "h264_nvenc") {
            args << "-c:v" << "h264_nvenc" << "-preset" << "p4" << "-cq" << "20" << "-pix_fmt" << "yuv420p";
        } else if (useHw && opts.hwEncoder == "h264_qsv") {
            args << "-c:v" << "h264_qsv" << "-preset" << "medium" << "-global_quality" << "20" << "-pix_fmt" << "nv12";
        } else {
            args << "-c:v" << "libx264" << "-preset" << "medium" << "-crf" << "18" << "-pix_fmt" << "yuv420p";
        }
    } else {
        args << "-c:v" << "copy";
    }

    if (hasOutputAudio) {
        const int aKbps = isPass2 ? std::max(64, opts.targetAudioBitrateKbps) : 192;
        args << "-c:a" << "aac" << "-b:a" << QString("%1k").arg(aKbps);
        args << "-shortest";
    }
    args << "-movflags" << "+faststart";
    args << opts.tempOutputPath;
    return args;
}

QStringList Backend::buildPreviewRenderArgs(const ExportOptions &opts) {
    ExportOptions p = opts;
    p.audioPath.clear();
    p.isolatedVocalsPath.clear();
    p.useHardwareEncode = false;
    p.hwEncoder.clear();
    p.vaapiDevice.clear();
    p.exportFormat = "mp4";
    p.targetSizeMb = 0;

    const bool useClipPreamble = (p.clipPaths.size() >= 2) || anyClipIsImage(p);
    const bool trimmed = !useClipPreamble && p.videoDuration > 0.1 &&
        (p.videoTrimStart > 0.05 || (p.videoTrimEnd > 0.0 && p.videoTrimEnd < p.videoDuration - 0.05));
    const double trimStart = trimmed ? std::max(0.0, p.videoTrimStart) : 0.0;
    const double trimDur = computeTrimmedDuration(p);
    const double finalDur = computeEffectiveDuration(p);
    const QList<ResolvedSfxEvent> sfxEvents = collectSfxEvents(p, finalDur);
    const bool hasSfx = !sfxEvents.isEmpty();

    QStringList args{"-v", "error", "-y", "-progress", "pipe:1", "-nostats"};
    int nextInputIdx = 0;
    if (useClipPreamble) {
        appendClipInputs(args, p, &nextInputIdx);
    } else {
        if (trimmed) {
            if (trimStart > 0.01)
                args << "-ss" << QString::number(trimStart, 'f', 3);
            if (trimDur > 0.05)
                args << "-t" << QString::number(trimDur, 'f', 3);
        }
        args << "-i" << p.videoPath;
        ++nextInputIdx;
    }

    const QHash<QString, int> customSfxMap = appendCustomSfxInputs(args, sfxEvents, &nextInputIdx);

    int hookImgInputIdx = -1;
    if (!p.hookImagePath.trimmed().isEmpty()) {
        args << "-i" << p.hookImagePath.trimmed();
        hookImgInputIdx = nextInputIdx++;
    }
    int emblemInputIdx = -1;
    if (!p.emblemPath.trimmed().isEmpty()) {
        args << "-i" << p.emblemPath.trimmed();
        emblemInputIdx = nextInputIdx++;
    }

    const QString cap720 = "scale=w='min(1280,iw)':h='min(720,ih)':force_original_aspect_ratio=decrease:force_divisible_by=2";
    QStringList preambleParts;
    QString vInLabel = "[0:v:0]";
    QString aJoinedLabel;
    if (useClipPreamble) {
        preambleParts = buildMultiClipPreamble(p, p.videoHasAudio, &vInLabel, &aJoinedLabel);
    }

    bool isComplexVideo = false;
    QString videoGraph = buildVideoFilterGraph(p, vInLabel, "[vpre720]", &isComplexVideo, false,
                                               true, hookImgInputIdx, emblemInputIdx);
    if (useClipPreamble) {
        if (isComplexVideo) {
            preambleParts << videoGraph;
            preambleParts << QString("[vpre720]%1[vout]").arg(cap720);
        } else if (!videoGraph.isEmpty()) {
            preambleParts << QString("%1%2,%3[vout]").arg(vInLabel, videoGraph, cap720);
        } else {
            preambleParts << QString("%1%2[vout]").arg(vInLabel, cap720);
        }
        videoGraph = preambleParts.join(';');
        isComplexVideo = true;
    } else {
        if (isComplexVideo) {
            videoGraph += QString(";[vpre720]%1[vout]").arg(cap720);
        } else if (!videoGraph.isEmpty()) {
            videoGraph += "," + cap720;
        } else {
            videoGraph = cap720;
        }
    }

    const bool hasOutAudio = p.videoHasAudio || hasSfx;
    if (!hasOutAudio) {
        if (isComplexVideo) {
            args << "-filter_complex" << videoGraph << "-map" << "[vout]" << "-an";
        } else {
            args << "-map" << "0:v:0" << "-vf" << videoGraph << "-an";
        }
    } else if (!p.videoHasAudio && hasSfx) {
        QStringList fcParts;
        if (isComplexVideo)
            fcParts << videoGraph;
        appendSfxMixGraph(fcParts, sfxEvents, customSfxMap, {}, "[aout]", finalDur);
        args << "-filter_complex" << fcParts.join(';');
        if (isComplexVideo) {
            args << "-map" << "[vout]" << "-map" << "[aout]";
        } else {
            args << "-map" << "0:v:0" << "-map" << "[aout]" << "-vf" << videoGraph;
        }
    } else {
        const QString origRef = !aJoinedLabel.isEmpty() ? aJoinedLabel : QString("[0:a:0]");
        const QString baseTarget = hasSfx ? QString("[abase_sfx]") : QString("[aout]");
        bool complexAudio = false;
        QStringList aGraph = buildOrigAudioGraphImpl(p, origRef, baseTarget, 1.0, {}, false, &complexAudio);
        if (hasSfx) {
            complexAudio = true;
            appendSfxMixGraph(aGraph, sfxEvents, customSfxMap, baseTarget, "[aout]", finalDur);
        }
        if (isComplexVideo || complexAudio) {
            QStringList fcParts;
            if (isComplexVideo)
                fcParts << videoGraph;
            fcParts << aGraph;
            args << "-filter_complex" << fcParts.join(';');
            if (isComplexVideo) {
                args << "-map" << "[vout]" << "-map" << "[aout]";
            } else {
                args << "-map" << "0:v:0" << "-map" << "[aout]" << "-vf" << videoGraph;
            }
        } else {
            args << "-map" << "0:v:0" << "-map" << "0:a:0" << "-vf" << videoGraph;
            const QStringList lin = buildOrigAudioGraphImpl(p, origRef, {}, 1.0, {}, false);
            if (lin.size() > 1)
                args << "-af" << lin.join(',');
        }
    }

    args << "-c:v" << "libx264" << "-preset" << "ultrafast" << "-crf" << "24" << "-pix_fmt" << "yuv420p";
    if (hasOutAudio)
        args << "-c:a" << "aac" << "-b:a" << "128k" << "-shortest";
    args << "-movflags" << "+faststart" << p.tempOutputPath;
    return args;
}

QStringList Backend::buildYtDlpArgs(const QString &url, const QString &downloadsDir, const QString &target) {
    QStringList args{
        "--no-playlist",
        "--restrict-filenames",
        "-P", downloadsDir,
        "-o", "%(title).80s [%(id)s].%(ext)s",
        "--print", "after_move:filepath"
    };
    if (target == "audio") {
        args << "-x" << "--audio-format" << "m4a" << "--audio-quality" << "0";
    } else {
        args << "-f" << "bv*[ext=mp4]+ba[ext=m4a]/b[ext=mp4]/bv*+ba/b"
             << "--merge-output-format" << "mp4";
    }
    args << "--" << url.trimmed();
    return args;
}

void Backend::downloadFromUrl(const QString &url, const QString &target) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty() || (!trimmed.startsWith("http://") && !trimmed.startsWith("https://"))) {
        m_errorText = tr("Enter a valid http:// or https:// URL.");
        emit stateChanged();
        return;
    }
    if (!ytDlpAvailable()) {
        m_errorText = tr("yt-dlp is required to download URLs. Install yt-dlp first.");
        emit stateChanged();
        return;
    }
    if (m_downloading || m_exporting)
        return;

    QDir().mkpath(m_downloadsDir);
    const QString normTarget = (target == "audio") ? QString("audio") : QString("video");
    m_downloading = true;
    m_downloadTarget = normTarget;
    m_errorText.clear();
    m_statusText = (normTarget == "audio")
        ? tr("Downloading audio from URL…")
        : tr("Downloading video from URL…");
    emit stateChanged();

    m_downloadProcess.start(m_ytDlpBin, buildYtDlpArgs(trimmed, m_downloadsDir, normTarget));
}

void Backend::cancelDownload() {
    if (!m_downloading)
        return;
    m_downloadProcess.blockSignals(true);
    m_downloadProcess.kill();
    m_downloadProcess.waitForFinished(1500);
    m_downloadProcess.blockSignals(false);
    m_downloading = false;
    m_downloadTarget.clear();
    m_statusText = tr("Download cancelled.");
    emit stateChanged();
}

ExportOptions Backend::currentExportOptions(const QString &tempOutputPath,
                                            const QString &isolatedVocalsPath,
                                            const QString &vidstabTrfPath,
                                            bool allowHardwareEncode) const {
    ExportOptions opts;
    opts.videoPath = m_videoPath;
    for (const ClipItem &c : m_clips) {
        opts.clipPaths.append(c.path);
        opts.clipDurations.append(c.duration);
        opts.clipHasAudio.append(c.hasAudio);
        opts.clipIsImage.append(c.isImage);
    }
    opts.clipTransition = m_clipTransition;
    opts.transitionDuration = m_transitionDuration;
    opts.photoMotion = m_photoMotion;
    opts.hookEnabled = m_hookEnabled;
    opts.beatDropSec = m_beatDropSec;
    opts.transitionSfx = m_transitionSfx;
    opts.transitionSfxPath = m_transitionSfxPath;
    opts.sfxVolume = m_sfxVolume;
    opts.sfxHits = m_sfxHits;
    opts.beatTimestamps = m_beatTimestamps;

    opts.audioPath = m_audioPath;
    opts.tempOutputPath = tempOutputPath;
    opts.isolatedVocalsPath = isolatedVocalsPath;
    opts.vidstabTrfPath = vidstabTrfPath;
    opts.videoWidth = m_videoWidth;
    opts.videoHeight = m_videoHeight;
    opts.videoDuration = m_videoDuration;
    opts.videoHasAudio = m_videoHasAudio;
    opts.videoTrimStart = m_videoTrimStart;
    opts.videoTrimEnd = m_videoTrimEnd;
    opts.audioStart = m_audioStart;
    opts.originalVolume = m_originalVolume;
    opts.newAudioVolume = m_newAudioVolume;
    opts.fadeIn = m_fadeIn;
    opts.fadeOut = m_fadeOut;
    opts.normalizeLoudness = m_normalizeLoudness;
    opts.cleanSpeech = m_cleanSpeech;
    opts.autoDuck = m_autoDuck;
    opts.audioEffect = m_audioEffect;
    opts.audioPitch = m_audioPitch;
    opts.audioBass = m_audioBass;
    opts.audioTreble = m_audioTreble;
    opts.removeSilence = m_removeSilence;
    opts.keptSegments = m_keptSegments;
    opts.enhanceVideo = m_enhanceVideo;
    opts.masks = m_masks;
    opts.effectLayers = m_effectLayers;

    opts.playbackSpeed = m_playbackSpeed;
    opts.smoothSlowMo = m_smoothSlowMo;
    opts.speedRampEnabled = m_speedRampEnabled;
    opts.rampStart = m_rampStart;
    opts.rampEnd = m_rampEnd;
    opts.rampSpeed = m_rampSpeed;

    opts.aspectRatio = m_aspectRatio;
    opts.reframeMode = m_reframeMode;
    opts.reframeOffset = m_reframeOffset;

    opts.flipHorizontal = m_flipHorizontal;
    opts.rotateDegrees = m_rotateDegrees;

    opts.videoFadeIn = m_videoFadeIn;
    opts.videoFadeOut = m_videoFadeOut;

    opts.colorPreset = m_colorPreset;
    opts.colorBrightness = m_colorBrightness;
    opts.colorContrast = m_colorContrast;
    opts.colorSaturation = m_colorSaturation;
    opts.colorWarmth = m_colorWarmth;
    opts.colorGamma = m_colorGamma;
    opts.sharpenAmount = m_sharpenAmount;
    opts.lutPath = m_lutPath;
    opts.vignette = m_vignette;
    opts.videoEffect = m_videoEffect;
    opts.filmGrain = m_filmGrain;
    opts.chromaShift = m_chromaShift;
    opts.bloomAmount = m_bloomAmount;
    opts.blurAmount = m_blurAmount;
    opts.cinemaBars = m_cinemaBars;
    opts.frameStyle = m_frameStyle;
    opts.zoomLevel = m_zoomLevel;
    opts.cameraMotion = m_cameraMotion;

    opts.playbackMode = m_playbackMode;

    opts.freezeStartSec = m_freezeStartSec;
    opts.freezeEndSec = m_freezeEndSec;

    opts.stabilizeVideo = m_stabilizeVideo;

    opts.overlayText = m_overlayText;
    opts.overlayPosition = m_overlayPosition;
    opts.overlayStyle = m_overlayStyle;
    opts.overlaySize = m_overlaySize;
    opts.overlayTiming = m_overlayTiming;
    opts.hookImagePath = m_hookImagePath;
    opts.hookImageScale = m_hookImageScale;
    opts.hookImageY = m_hookImageY;
    opts.emblemPath = m_emblemPath;
    opts.emblemOpacity = m_emblemOpacity;
    opts.emblemScale = m_emblemScale;
    opts.emblemTiming = m_emblemTiming;
    opts.subtitlePath = m_subtitlePath;

    opts.useHardwareEncode = allowHardwareEncode && m_useHardwareEncode && !m_hwEncoderName.isEmpty();
    opts.hwEncoder = opts.useHardwareEncode ? m_hwEncoderName : QString();
    opts.vaapiDevice = opts.useHardwareEncode ? m_vaapiDevice : QString();
    opts.exportFormat = m_exportFormat;
    opts.targetSizeMb = m_targetSizeMb;
    return opts;
}

QString Backend::findIsolatedVocalsWav(const QString &stemsDir) {
    if (stemsDir.isEmpty() || !QFileInfo::exists(stemsDir))
        return {};
    QString vocalMatch;
    QString fallbackWav;
    QDirIterator it(stemsDir, {"*.wav"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        const QString name = QFileInfo(p).fileName().toLower();
        if (name == "vocals.wav")
            return p;
        if (name.contains("vocal") && vocalMatch.isEmpty())
            vocalMatch = p;
        if (fallbackWav.isEmpty())
            fallbackWav = p;
    }
    return vocalMatch.isEmpty() ? fallbackWav : vocalMatch;
}

void Backend::finishExportFailure(const QString &message) {
    m_exporting = false;
    m_exportStage = ExportStage::Idle;
    m_tryingHardwareEncode = false;
    m_exportProgress = 0.0;
    m_exportEta.clear();
    m_exportProgressBuf.clear();
    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_pendingTempPath.clear();
    m_pendingDestPath.clear();
    m_pendingTrfPath.clear();
    m_pendingVocalsPath.clear();
    m_pendingPassLogPath.clear();
    m_exportWorkDir.reset();
    m_errorText = message;
    m_statusText.clear();
    emit progressChanged();
    emit stateChanged();
    emit exportFinished(false, {});
}

void Backend::cancelExport() {
    if (!m_exporting)
        return;
    if (m_exportProcess.state() != QProcess::NotRunning) {
        m_exportProcess.blockSignals(true);
        m_exportProcess.kill();
        m_exportProcess.waitForFinished(1500);
        m_exportProcess.blockSignals(false);
    }
    if (!m_pendingTempPath.isEmpty())
        QFile::remove(m_pendingTempPath);
    m_exporting = false;
    m_exportStage = ExportStage::Idle;
    m_tryingHardwareEncode = false;
    m_exportProgress = 0.0;
    m_exportEta.clear();
    m_exportProgressBuf.clear();
    m_pendingTempPath.clear();
    m_pendingDestPath.clear();
    m_pendingTrfPath.clear();
    m_pendingVocalsPath.clear();
    m_pendingPassLogPath.clear();
    m_exportWorkDir.reset();
    m_errorText.clear();
    m_statusText = tr("Export cancelled.");
    emit progressChanged();
    emit stateChanged();
    emit exportFinished(false, {});
}

void Backend::startVocalSeparationStage() {
    if (!m_exportWorkDir) {
        finishExportFailure(tr("Temporary workspace unavailable for vocal isolation."));
        return;
    }
    const QString origWav = m_exportWorkDir->filePath("orig.wav");
    const QString stemsDir = m_exportWorkDir->filePath("stems");
    QDir().mkpath(stemsDir);

    m_exportStage = ExportStage::IsolatingVocals;
    m_statusText = tr("Removing background music with %1…").arg(m_vocalSeparatorTool);
    emit stateChanged();

    QStringList args;
    if (m_vocalSeparatorTool == "demucs") {
        args << "--two-stems=vocals" << "-o" << stemsDir << origWav;
    } else {
        args << "--single_stem" << "Vocals" << "--output_format" << "WAV"
             << "--output_dir" << stemsDir << origWav;
    }
    m_exportProcess.start(m_vocalSeparatorBin, args);
}

void Backend::startFinalMuxStage(const QString &isolatedVocalsPath, bool allowHardwareEncode) {
    m_exportProgressBuf.clear();
    m_exportExpectedDuration = std::max(0.1, effectiveDuration());

    const int targetMb = targetMbForFormat(m_exportFormat, m_targetSizeMb);
    if (targetMb > 0 && m_exportFormat != "gif" && m_exportFormat != "audio") {
        if (!m_exportWorkDir) {
            m_exportWorkDir = std::make_unique<QTemporaryDir>();
            if (!m_exportWorkDir->isValid()) {
                finishExportFailure(tr("Could not create temporary directory for 2-pass encode."));
                return;
            }
        }
        m_pendingPassLogPath = m_exportWorkDir->filePath("ffmpeg2pass");
        const bool outHasAudio = hasAudio() || m_videoHasAudio || !isolatedVocalsPath.isEmpty();
        m_pendingTargetVideoKbps = computeTargetVideoBitrateKbps(targetMb, m_exportExpectedDuration, outHasAudio,
                                                                 &m_pendingTargetAudioKbps);
        m_exportStage = ExportStage::TwoPassEncodePass1;
        m_exportStageBase = 0.0;
        m_exportStageWeight = 0.45;
        m_tryingHardwareEncode = false;
        m_statusText = tr("Encoding target %1 MB (pass 1/2)…").arg(targetMb);
        emit stateChanged();

        ExportOptions pass1Opts = currentExportOptions(m_pendingTempPath, isolatedVocalsPath, m_pendingTrfPath, false);
        pass1Opts.twoPassNumber = 1;
        pass1Opts.passLogFile = m_pendingPassLogPath;
        pass1Opts.targetVideoBitrateKbps = m_pendingTargetVideoKbps;
        pass1Opts.targetAudioBitrateKbps = m_pendingTargetAudioKbps;
        m_exportProcess.start(m_ffmpegBin, buildFfmpegArgs(pass1Opts));
        return;
    }

    m_exportStage = ExportStage::MuxingFinal;
    if (m_stabilizeVideo) {
        m_exportStageBase = 0.45;
        m_exportStageWeight = 0.55;
    } else {
        m_exportStageBase = 0.0;
        m_exportStageWeight = 1.0;
    }

    const ExportOptions opts = currentExportOptions(m_pendingTempPath, isolatedVocalsPath,
                                                    m_pendingTrfPath, allowHardwareEncode);
    m_tryingHardwareEncode = (m_exportFormat == "mp4") && opts.useHardwareEncode && hasVideoEdits(opts);

    if (m_exportFormat == "gif")
        m_statusText = tr("Rendering optimized GIF…");
    else if (m_exportFormat == "audio")
        m_statusText = tr("Extracting audio…");
    else if (!isolatedVocalsPath.isEmpty())
        m_statusText = tr("Mixing isolated speech with new audio…");
    else if (m_stabilizeVideo)
        m_statusText = tr("Stabilizing and rendering video (pass 2/2)…");
    else if (losslessVideo())
        m_statusText = tr("Swapping audio…");
    else if (m_tryingHardwareEncode)
        m_statusText = tr("Rendering video with GPU (%1)…").arg(opts.hwEncoder);
    else if (!hasAudio())
        m_statusText = tr("Exporting edited video…");
    else
        m_statusText = tr("Rendering video & audio…");
    emit stateChanged();

    m_exportProcess.start(m_ffmpegBin, buildFfmpegArgs(opts));
}

void Backend::startAudioPrepOrFinalMux() {
    const bool runAiVocals = m_isolateVocals && m_videoHasAudio && (!hasAudio() || m_originalVolume > 0.001) &&
                             m_exportFormat != "gif";
    if (runAiVocals) {
        if (!m_exportWorkDir) {
            m_exportWorkDir = std::make_unique<QTemporaryDir>();
            if (!m_exportWorkDir->isValid()) {
                finishExportFailure(tr("Could not create temporary directory for vocal isolation."));
                return;
            }
        }
        m_exportStage = ExportStage::ExtractingOriginalAudio;
        m_statusText = tr("Extracting original audio…");
        emit stateChanged();

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (trimmedDuration() > 0.05)
                extractArgs << "-t" << QString::number(trimmedDuration(), 'f', 3);
        }
        extractArgs << "-i" << m_videoPath
                    << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "44100" << "-ac" << "2"
                    << m_exportWorkDir->filePath("orig.wav");
        m_exportProcess.start(m_ffmpegBin, extractArgs);
        return;
    }

    startFinalMuxStage({}, true);
}

void Backend::startPostSilenceExportStages() {
    if (m_stabilizeVideo && m_exportFormat != "audio") {
        if (!m_exportWorkDir) {
            m_exportWorkDir = std::make_unique<QTemporaryDir>();
            if (!m_exportWorkDir->isValid()) {
                finishExportFailure(tr("Could not create temporary directory for video stabilization."));
                return;
            }
        }
        m_pendingTrfPath = m_exportWorkDir->filePath("transforms.trf");
        m_exportStage = ExportStage::StabilizingPass1;
        m_exportStageBase = 0.0;
        m_exportStageWeight = 0.45;
        m_exportExpectedDuration = std::max(0.1, trimmedDuration());
        m_exportProgressBuf.clear();
        m_statusText = tr("Analyzing camera motion (pass 1/2)…");
        emit stateChanged();

        const ExportOptions pass1Opts = currentExportOptions(m_pendingTempPath);
        m_exportProcess.start(m_ffmpegBin, buildVidstabPass1Args(pass1Opts, m_pendingTrfPath));
        return;
    }

    startAudioPrepOrFinalMux();
}

void Backend::startExport(const QString &destinationPath) {
    if (!canExport())
        return;

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        m_errorText = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        emit stateChanged();
        return;
    }

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }

    const QFileInfo destInfo(destinationPath);
    const QString absDest = destInfo.absoluteFilePath();
    for (const ClipItem &c : m_clips) {
        if (absDest == c.path) {
            m_errorText = tr("Choose a different output filename so the original file stays safe.");
            emit stateChanged();
            return;
        }
    }
    if (!m_audioPath.isEmpty() && absDest == m_audioPath) {
        m_errorText = tr("Choose a different output filename so the original file stays safe.");
        emit stateChanged();
        return;
    }

    if (m_renderingPreview)
        cancelPreviewRender();

    QString defaultSuffix = "mp4";
    if (m_exportFormat == "gif") defaultSuffix = "gif";
    else if (m_exportFormat == "audio") defaultSuffix = "m4a";
    const QString suffix = destInfo.suffix().isEmpty() ? defaultSuffix : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    m_pendingDestPath = absDest;
    m_pendingTempPath = tempPath;
    m_pendingTrfPath.clear();
    m_pendingVocalsPath.clear();
    m_pendingPassLogPath.clear();
    m_tryingHardwareEncode = false;
    m_exporting = true;
    m_exportProgress = 0.0;
    m_exportEta.clear();
    m_exportStageBase = 0.0;
    m_exportStageWeight = 1.0;
    m_exportProgressBuf.clear();
    m_exportTimer.restart();
    m_errorText.clear();
    emit progressChanged();

    if (m_removeSilence && m_videoHasAudio && !m_silenceAnalyzed) {
        m_exportStage = ExportStage::DetectingSilence;
        m_statusText = tr("Detecting silences…");
        emit stateChanged();
        m_exportProcess.start(m_ffmpegBin, buildSilenceDetectArgs());
        return;
    }

    startPostSilenceExportStages();
}

void Backend::exportDefault() {
    if (!canExport())
        return;
    startExport(defaultOutputPath(m_videoPath, hasAudio(), m_exportFormat, m_targetSizeMb));
}

void Backend::exportAs() {
    if (!canExport() || !m_picker)
        return;
    const QFileInfo suggested(defaultOutputPath(m_videoPath, hasAudio(), m_exportFormat, m_targetSizeMb));
    QString title = hasAudio() ? tr("Export Swapped Video") : tr("Export Edited Video");
    if (m_exportFormat == "gif")
        title = tr("Export Animated GIF");
    else if (m_exportFormat == "audio")
        title = tr("Export Audio Track");

    m_picker->saveFile(
        title,
        suggested.fileName(),
        suggested.absolutePath(),
        [this](const QString &path, const QString &error) {
            if (!error.isEmpty()) {
                m_errorText = error;
                emit stateChanged();
                return;
            }
            if (!path.isEmpty())
                startExport(path);
        });
}

bool Backend::saveCurrentFrame(double timestampSeconds, const QString &destinationPath) {
    if (!hasVideo() || m_ffmpegBin.isEmpty() || m_exporting)
        return false;

    const QFileInfo vidInfo(m_videoPath);
    const QString dest = destinationPath.isEmpty()
        ? (vidInfo.absolutePath() + "/" + vidInfo.completeBaseName() + "_frame.png")
        : QFileInfo(destinationPath).absoluteFilePath();

    const QFileInfo destInfo(dest);
    const QString tempPng = destInfo.absolutePath() + "/.dub-frame-" +
                            QUuid::createUuid().toString(QUuid::Id128).left(10) + ".png";

    const ExportOptions opts = currentExportOptions({});
    QProcess proc;
    proc.start(m_ffmpegBin, buildFrameExportArgs(opts, timestampSeconds, tempPng));
    if (!proc.waitForFinished(15000) || proc.exitCode() != 0 || !QFileInfo::exists(tempPng)) {
        QFile::remove(tempPng);
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        m_errorText = err.isEmpty()
            ? tr("Could not capture frame.")
            : tr("Could not capture frame: %1").arg(err.section('\n', -1));
        emit stateChanged();
        return false;
    }

    if (QFileInfo::exists(dest))
        QFile::remove(dest);
    if (!QFile::rename(tempPng, dest)) {
        QFile::remove(tempPng);
        m_errorText = tr("Could not save frame to %1.").arg(dest);
        emit stateChanged();
        return false;
    }

    m_outputPath = dest;
    m_errorText.clear();
    m_statusText = tr("Saved frame %1").arg(destInfo.fileName());
    emit stateChanged();
    return true;
}

void Backend::generatePreviewThumbnail(const QString &previewVideoPath) {
    m_previewThumbUrl = QUrl();
    if (!m_previewCacheDir || !m_previewCacheDir->isValid() || m_ffmpegBin.isEmpty())
        return;

    const QString outJpg = m_previewCacheDir->filePath(QString("preview_thumb_%1.jpg").arg(++m_previewCounter));
    const double seek = effectiveDuration() > 1.0 ? 0.5 : 0.0;

    QProcess proc;
    proc.start(m_ffmpegBin, {
        "-v", "error", "-y",
        "-ss", QString::number(seek, 'f', 2),
        "-i", previewVideoPath,
        "-vframes", "1",
        "-q:v", "4",
        outJpg
    });
    if (proc.waitForFinished(5000) && proc.exitCode() == 0 && QFileInfo::exists(outJpg))
        m_previewThumbUrl = QUrl::fromLocalFile(outJpg);
}

void Backend::finishPreviewFailure(const QString &message) {
    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    m_previewProgress = 0.0;
    m_previewProgressBuf.clear();
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_errorText = message;
    m_statusText.clear();
    emit progressChanged();
    emit previewCacheChanged();
    emit stateChanged();
    emit previewRenderFinished(false, {});
}

void Backend::startPreviewFinalPass() {
    m_previewStage = PreviewStage::Rendering;
    m_previewProgressBuf.clear();
    m_statusText = tr("Rendering quick 720p preview…");
    emit stateChanged();

    const ExportOptions opts = currentExportOptions(m_previewPendingPath, {}, m_previewPendingTrfPath, false);
    m_previewProcess.start(m_ffmpegBin, buildPreviewRenderArgs(opts));
}

void Backend::renderPreview() {
    if (!hasVideo() || m_exporting || m_downloading || m_renderingPreview || !m_toolsAvailable)
        return;

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        m_errorText = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        emit stateChanged();
        return;
    }

    if (!m_previewCacheDir || !m_previewCacheDir->isValid()) {
        m_previewCacheDir = std::make_unique<QTemporaryDir>();
        if (!m_previewCacheDir->isValid()) {
            m_errorText = tr("Could not create temporary directory for preview cache.");
            emit stateChanged();
            return;
        }
    }

    m_previewPendingPath = m_previewCacheDir->filePath(QString("preview_%1.mp4").arg(++m_previewCounter));
    m_previewPendingTrfPath.clear();
    m_renderingPreview = true;
    m_previewProgress = 0.0;
    m_previewProgressBuf.clear();
    m_errorText.clear();
    emit progressChanged();
    emit previewCacheChanged();

    if (m_stabilizeVideo) {
        m_previewPendingTrfPath = m_previewCacheDir->filePath(QString("preview_%1.trf").arg(m_previewCounter));
        m_previewStage = PreviewStage::StabilizingPass1;
        m_statusText = tr("Analyzing preview motion (pass 1/2)…");
        emit stateChanged();
        const ExportOptions pass1Opts = currentExportOptions(m_previewPendingPath);
        m_previewProcess.start(m_ffmpegBin, buildVidstabPass1Args(pass1Opts, m_previewPendingTrfPath));
        return;
    }

    startPreviewFinalPass();
}

void Backend::cancelPreviewRender() {
    if (!m_renderingPreview)
        return;
    if (m_previewProcess.state() != QProcess::NotRunning) {
        m_previewProcess.blockSignals(true);
        m_previewProcess.kill();
        m_previewProcess.waitForFinished(1500);
        m_previewProcess.blockSignals(false);
    }
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    m_previewProgress = 0.0;
    m_previewProgressBuf.clear();
    m_statusText.clear();
    emit progressChanged();
    emit previewCacheChanged();
    emit stateChanged();
}

void Backend::invalidatePreviewCache() {
    const bool hadWork = m_renderingPreview || !m_previewCacheUrl.isEmpty() || !m_previewCachePath.isEmpty();
    if (!hadWork)
        return;

    if (m_previewProcess.state() != QProcess::NotRunning) {
        m_previewProcess.blockSignals(true);
        m_previewProcess.kill();
        m_previewProcess.waitForFinished(1500);
        m_previewProcess.blockSignals(false);
    }
    if (!m_previewPendingPath.isEmpty())
        QFile::remove(m_previewPendingPath);
    if (!m_previewCachePath.isEmpty())
        QFile::remove(m_previewCachePath);
    if (!m_previewThumbUrl.isEmpty())
        QFile::remove(m_previewThumbUrl.toLocalFile());

    m_renderingPreview = false;
    m_previewStage = PreviewStage::Idle;
    m_previewProgress = 0.0;
    m_previewProgressBuf.clear();
    m_previewPendingPath.clear();
    m_previewPendingTrfPath.clear();
    m_previewCachePath.clear();
    m_previewCacheUrl = QUrl();
    m_previewThumbUrl = QUrl();
    emit progressChanged();
    emit previewCacheChanged();
}

bool Backend::exportToSync(const QString &destinationPath, QString *errorOut) {
    if (!canExport()) {
        if (errorOut) *errorOut = m_errorText.isEmpty() ? tr("Load a video with an audio source or active video edits.") : m_errorText;
        return false;
    }

    if (m_isolateVocals && !vocalSeparatorAvailable()) {
        if (errorOut) *errorOut = tr("AI vocal isolation requires demucs or audio-separator. Install with: uv tool install demucs");
        return false;
    }

    if (m_stabilizeVideo && !m_vidstabAvailable) {
        if (errorOut) *errorOut = tr("Video stabilization requires ffmpeg compiled with libvidstab.");
        return false;
    }

    const QFileInfo destInfo(destinationPath);
    const QString absDest = destInfo.absoluteFilePath();
    for (const ClipItem &c : m_clips) {
        if (absDest == c.path) {
            if (errorOut) *errorOut = tr("Output path cannot overwrite an input file.");
            return false;
        }
    }
    if (!m_audioPath.isEmpty() && absDest == m_audioPath) {
        if (errorOut) *errorOut = tr("Output path cannot overwrite an input file.");
        return false;
    }

    if (m_removeSilence && m_videoHasAudio && !m_silenceAnalyzed) {
        if (!detectSilenceSync(errorOut))
            return false;
    }

    QString defaultSuffix = "mp4";
    if (m_exportFormat == "gif") defaultSuffix = "gif";
    else if (m_exportFormat == "audio") defaultSuffix = "m4a";
    const QString suffix = destInfo.suffix().isEmpty() ? defaultSuffix : destInfo.suffix();
    const QString tempPath = destInfo.absolutePath() + "/.dub-" +
                             QUuid::createUuid().toString(QUuid::Id128).left(10) + "." + suffix;

    QTemporaryDir workDir;
    QString vidstabTrfPath;
    if (m_stabilizeVideo && m_exportFormat != "audio") {
        if (!workDir.isValid()) {
            if (errorOut) *errorOut = tr("Could not create temporary directory for video stabilization.");
            return false;
        }
        vidstabTrfPath = workDir.filePath("transforms.trf");
        QProcess pStab;
        pStab.start(m_ffmpegBin, buildVidstabPass1Args(currentExportOptions(tempPath), vidstabTrfPath));
        if (!pStab.waitForFinished(240000) || pStab.exitCode() != 0 || !QFileInfo::exists(vidstabTrfPath)) {
            if (errorOut) *errorOut = QString::fromUtf8(pStab.readAllStandardError()).trimmed();
            return false;
        }
    }

    QString isolatedVocalsPath;
    if (m_isolateVocals && m_videoHasAudio && (!hasAudio() || m_originalVolume > 0.001) && m_exportFormat != "gif") {
        const QString origWav = workDir.filePath("orig.wav");
        const QString stemsDir = workDir.filePath("stems");
        QDir().mkpath(stemsDir);

        QStringList extractArgs{"-v", "error", "-y"};
        if (hasVideoTrim()) {
            if (m_videoTrimStart > 0.01)
                extractArgs << "-ss" << QString::number(m_videoTrimStart, 'f', 3);
            if (trimmedDuration() > 0.05)
                extractArgs << "-t" << QString::number(trimmedDuration(), 'f', 3);
        }
        extractArgs << "-i" << m_videoPath
                    << "-vn" << "-acodec" << "pcm_s16le" << "-ar" << "44100" << "-ac" << "2"
                    << origWav;

        QProcess pExtract;
        pExtract.start(m_ffmpegBin, extractArgs);
        if (!pExtract.waitForFinished(120000) || pExtract.exitCode() != 0 || !QFileInfo::exists(origWav)) {
            if (errorOut) *errorOut = QString::fromUtf8(pExtract.readAllStandardError()).trimmed();
            return false;
        }

        QStringList sepArgs;
        if (m_vocalSeparatorTool == "demucs")
            sepArgs << "--two-stems=vocals" << "-o" << stemsDir << origWav;
        else
            sepArgs << "--single_stem" << "Vocals" << "--output_format" << "WAV" << "--output_dir" << stemsDir << origWav;

        QProcess pSep;
        pSep.start(m_vocalSeparatorBin, sepArgs);
        if (!pSep.waitForFinished(300000) || pSep.exitCode() != 0) {
            if (errorOut) *errorOut = QString::fromUtf8(pSep.readAllStandardError()).trimmed();
            return false;
        }

        isolatedVocalsPath = findIsolatedVocalsWav(stemsDir);
        if (isolatedVocalsPath.isEmpty()) {
            if (errorOut) *errorOut = tr("Could not locate isolated vocals stem.");
            return false;
        }
    }

    const int targetMb = targetMbForFormat(m_exportFormat, m_targetSizeMb);
    if (targetMb > 0 && m_exportFormat != "gif" && m_exportFormat != "audio") {
        if (!workDir.isValid()) {
            if (errorOut) *errorOut = tr("Could not create temporary directory for 2-pass encode.");
            return false;
        }
        const QString passLog = workDir.filePath("ffmpeg2pass");
        const bool outHasAudio = hasAudio() || m_videoHasAudio || !isolatedVocalsPath.isEmpty();
        int aKbps = 128;
        const int vKbps = computeTargetVideoBitrateKbps(targetMb, effectiveDuration(), outHasAudio, &aKbps);

        ExportOptions p1 = currentExportOptions(tempPath, isolatedVocalsPath, vidstabTrfPath, false);
        p1.twoPassNumber = 1;
        p1.passLogFile = passLog;
        p1.targetVideoBitrateKbps = vKbps;
        p1.targetAudioBitrateKbps = aKbps;
        QProcess proc1;
        proc1.start(m_ffmpegBin, buildFfmpegArgs(p1));
        if (!proc1.waitForFinished(240000) || proc1.exitCode() != 0) {
            if (errorOut) *errorOut = QString::fromUtf8(proc1.readAllStandardError()).trimmed();
            return false;
        }

        ExportOptions p2 = p1;
        p2.twoPassNumber = 2;
        QProcess proc2;
        proc2.start(m_ffmpegBin, buildFfmpegArgs(p2));
        if (!proc2.waitForFinished(240000) || proc2.exitCode() != 0 || !QFileInfo::exists(tempPath)) {
            QFile::remove(tempPath);
            if (errorOut) *errorOut = QString::fromUtf8(proc2.readAllStandardError()).trimmed();
            return false;
        }
    } else {
        const ExportOptions hwOpts = currentExportOptions(tempPath, isolatedVocalsPath, vidstabTrfPath, true);
        QProcess proc;
        proc.start(m_ffmpegBin, buildFfmpegArgs(hwOpts));
        bool ok = proc.waitForFinished(240000) && proc.exitCode() == 0 && QFileInfo::exists(tempPath);

        if (!ok && m_exportFormat == "mp4" && hwOpts.useHardwareEncode && hasVideoEdits(hwOpts)) {
            QFile::remove(tempPath);
            const ExportOptions swOpts = currentExportOptions(tempPath, isolatedVocalsPath, vidstabTrfPath, false);
            QProcess swProc;
            swProc.start(m_ffmpegBin, buildFfmpegArgs(swOpts));
            ok = swProc.waitForFinished(240000) && swProc.exitCode() == 0 && QFileInfo::exists(tempPath);
            if (!ok) {
                QFile::remove(tempPath);
                if (errorOut)
                    *errorOut = QString::fromUtf8(swProc.readAllStandardError()).trimmed();
                return false;
            }
        } else if (!ok) {
            QFile::remove(tempPath);
            if (errorOut)
                *errorOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            return false;
        }
    }

    if (QFileInfo::exists(absDest))
        QFile::remove(absDest);
    if (!QFile::rename(tempPath, absDest)) {
        QFile::remove(tempPath);
        if (errorOut) *errorOut = tr("Could not move output into place.");
        return false;
    }

    m_outputPath = absDest;
    return true;
}

void Backend::openOutputFile() {
    if (!m_outputPath.isEmpty() && QFileInfo::exists(m_outputPath))
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_outputPath));
}

void Backend::openOutputFolder() {
    if (!m_outputPath.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_outputPath).absolutePath()));
}

void Backend::clearAll() {
    if (m_exporting || m_downloading)
        return;

    if (m_waveformProcess.state() != QProcess::NotRunning) {
        m_waveformProcess.blockSignals(true);
        m_waveformProcess.kill();
        m_waveformProcess.waitForFinished(1000);
        m_waveformProcess.blockSignals(false);
    }
    if (m_beatProcess.state() != QProcess::NotRunning) {
        m_beatProcess.blockSignals(true);
        m_beatProcess.kill();
        m_beatProcess.waitForFinished(1000);
        m_beatProcess.blockSignals(false);
    }
    if (m_transcribing)
        cancelAutoCaptions();

    invalidateSilenceAnalysis();
    invalidatePreviewCache();
    m_previewCacheDir.reset();

    m_clips.clear();
    m_clipTransition = "cut";
    m_transitionDuration = 0.30;
    m_photoMotion = "none";
    m_defaultPhotoDuration = 1.5;
    m_hookEnabled = false;
    m_beatDropSec = 2.5;
    m_transitionSfx = "none";
    m_transitionSfxPath.clear();
    m_sfxVolume = 0.75;
    m_sfxHits.clear();
    m_beatTimestamps.clear();
    m_estimatedBpm = 0;
    m_detectedDropSec = 0.0;
    m_beatsPerCut = 1;
    m_beatMultiplier = 1.0;
    m_detectingBeats = false;
    m_videoPath.clear();
    m_videoDuration = 0.0;
    m_videoWidth = 0;
    m_videoHeight = 0;
    m_videoHasAudio = false;
    m_videoResolution.clear();
    m_videoThumbUrl = QUrl();
    m_videoTrimStart = 0.0;
    m_videoTrimEnd = 0.0;

    m_audioPath.clear();
    m_audioDuration = 0.0;
    m_audioInfo.clear();
    m_audioStart = 0.0;
    m_audioPeaks.clear();
    m_waveformLoading = false;

    m_originalVolume = 0.0;
    m_newAudioVolume = 1.0;
    m_fadeIn = false;
    m_fadeOut = false;
    m_normalizeLoudness = false;
    m_cleanSpeech = false;
    m_autoDuck = false;
    m_audioEffect = "none";
    m_audioPitch = 0;
    m_audioBass = 0.0;
    m_audioTreble = 0.0;
    m_removeSilence = false;
    m_isolateVocals = false;
    m_enhanceVideo = false;
    m_masks.clear();
    m_effectLayers.clear();
    m_undoStack.clear();
    m_redoStack.clear();
    m_lastUndoTag.clear();

    m_playbackSpeed = 1.0;
    m_smoothSlowMo = "off";
    m_speedRampEnabled = false;
    m_rampStart = 0.0;
    m_rampEnd = 0.0;
    m_rampSpeed = 0.5;
    m_aspectRatio = "original";
    m_reframeMode = "crop";
    m_reframeOffset = 0.0;
    m_flipHorizontal = false;
    m_rotateDegrees = 0;
    m_videoFadeIn = false;
    m_videoFadeOut = false;
    m_colorPreset = "none";
    m_colorBrightness = 0.0;
    m_colorContrast = 0.0;
    m_colorSaturation = 0.0;
    m_colorWarmth = 0.0;
    m_colorGamma = 0.0;
    m_sharpenAmount = 0.0;
    m_lutPath.clear();
    m_vignette = false;
    m_videoEffect = "none";
    m_filmGrain = 0.0;
    m_chromaShift = 0.0;
    m_bloomAmount = 0.0;
    m_blurAmount = 0.0;
    m_cinemaBars = false;
    m_frameStyle = "none";
    m_zoomLevel = 1.0;
    m_cameraMotion = "none";
    m_playbackMode = "normal";
    m_freezeStartSec = 0.0;
    m_freezeEndSec = 0.0;
    m_stabilizeVideo = false;
    m_overlayText.clear();
    m_overlayPosition = "bottom";
    m_overlayStyle = "pill";
    m_overlaySize = "medium";
    m_overlayTiming = "full";
    m_hookImagePath.clear();
    m_hookImageScale = 0.28;
    m_hookImageY = 0.66;
    m_emblemPath.clear();
    m_emblemOpacity = 0.78;
    m_emblemScale = 0.34;
    m_emblemTiming = "drop";
    m_subtitlePath.clear();
    m_useHardwareEncode = false;
    m_exportFormat = "mp4";
    m_targetSizeMb = 0;

    m_outputPath.clear();
    m_statusText.clear();
    if (m_toolsAvailable)
        m_errorText.clear();

    emit clipsChanged();
    emit sfxHitsChanged();
    emit beatsChanged();
    emit trimChanged();
    emit effectiveDurationChanged();
    emit waveformChanged();
    emit masksChanged();
    emit effectLayersChanged();
    emit historyChanged();
    emit audioStartChanged();
    emit stateChanged();
}
