#include "recipes.h"
#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>

EditRecipes::EditRecipes(const QString &storagePath, QObject *parent)
    : QObject(parent),
      m_storagePath(storagePath) {
    if (m_storagePath.isEmpty()) {
        QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
        if (configDir.isEmpty())
            configDir = QDir::homePath() + "/.config";
        m_storagePath = configDir + "/dub/recipes.json";
    }
    load();
}

QVariantMap EditRecipes::defaultSettings() {
    QVariantMap s;
    s.insert("playbackSpeed", 1.0);
    s.insert("smoothSlowMo", QString("off"));
    s.insert("aspectRatio", QString("original"));
    s.insert("reframeMode", QString("crop"));
    s.insert("reframeOffset", 0.0);
    s.insert("flipHorizontal", false);
    s.insert("rotateDegrees", 0);
    s.insert("colorPreset", QString("none"));
    s.insert("brightness", 0.0);
    s.insert("contrast", 0.0);
    s.insert("saturation", 0.0);
    s.insert("warmth", 0.0);
    s.insert("gamma", 0.0);
    s.insert("sharpen", 0.0);
    s.insert("vignette", false);
    s.insert("videoEffect", QString("none"));
    s.insert("filmGrain", 0.0);
    s.insert("chromaShift", 0.0);
    s.insert("bloomAmount", 0.0);
    s.insert("blurAmount", 0.0);
    s.insert("cinemaBars", false);
    s.insert("frameStyle", QString("none"));
    s.insert("zoomLevel", 1.0);
    s.insert("cameraMotion", QString("none"));
    s.insert("enhanceVideo", false);
    s.insert("videoFadeIn", false);
    s.insert("videoFadeOut", false);
    s.insert("fadeIn", false);
    s.insert("fadeOut", false);
    s.insert("normalizeLoudness", false);
    s.insert("cleanSpeech", false);
    s.insert("autoDuck", false);
    s.insert("audioEffect", QString("none"));
    s.insert("audioPitch", 0);
    s.insert("audioBass", 0.0);
    s.insert("audioTreble", 0.0);
    s.insert("removeSilence", false);
    s.insert("freezeStartSec", 0.0);
    s.insert("freezeEndSec", 0.0);
    s.insert("stabilizeVideo", false);
    s.insert("useHardwareEncode", false);
    s.insert("clipTransition", QString("cut"));
    s.insert("transitionDuration", 0.30);
    s.insert("photoMotion", QString("none"));
    s.insert("defaultPhotoDuration", 1.5);
    s.insert("hookEnabled", false);
    s.insert("beatDropSec", 2.5);
    s.insert("overlayTiming", QString("full"));
    s.insert("emblemTiming", QString("drop"));
    s.insert("transitionSfx", QString("none"));
    s.insert("sfxVolume", 0.75);
    return s;
}

QVariantMap EditRecipes::sanitizeSettings(const QVariantMap &raw) {
    QVariantMap s = defaultSettings();
    s.insert("playbackSpeed", std::clamp(raw.value("playbackSpeed", 1.0).toDouble(), 0.25, 2.0));

    const QString smooth = raw.value("smoothSlowMo", "off").toString();
    s.insert("smoothSlowMo", (smooth == "blend" || smooth == "optical") ? smooth : QString("off"));

    static const QStringList validAspects{"original", "9:16", "3:4", "4:5", "1:1", "16:9"};
    const QString ar = raw.value("aspectRatio", "original").toString();
    s.insert("aspectRatio", validAspects.contains(ar) ? ar : QString("original"));

    const QString mode = raw.value("reframeMode", "crop").toString();
    s.insert("reframeMode", mode == "blur" ? QString("blur") : QString("crop"));
    s.insert("reframeOffset", std::clamp(raw.value("reframeOffset", 0.0).toDouble(), -1.0, 1.0));

    s.insert("flipHorizontal", raw.value("flipHorizontal", false).toBool());
    int rot = ((raw.value("rotateDegrees", 0).toInt() % 360) + 360) % 360;
    if (rot != 0 && rot != 90 && rot != 180 && rot != 270)
        rot = 0;
    s.insert("rotateDegrees", rot);

    static const QStringList validColors{
        "none", "phonk", "warm", "moody", "vivid", "crisp", "bw",
        "teal_orange", "vintage", "cyberpunk", "noir", "sepia", "pastel", "golden"
    };
    const QString col = raw.value("colorPreset", "none").toString();
    s.insert("colorPreset", validColors.contains(col) ? col : QString("none"));
    s.insert("brightness", std::clamp(raw.value("brightness", 0.0).toDouble(), -0.5, 0.5));
    s.insert("contrast", std::clamp(raw.value("contrast", 0.0).toDouble(), -0.5, 0.5));
    s.insert("saturation", std::clamp(raw.value("saturation", 0.0).toDouble(), -1.0, 1.0));
    s.insert("warmth", std::clamp(raw.value("warmth", 0.0).toDouble(), -1.0, 1.0));
    s.insert("gamma", std::clamp(raw.value("gamma", 0.0).toDouble(), -0.5, 0.5));
    s.insert("sharpen", std::clamp(raw.value("sharpen", 0.0).toDouble(), -1.0, 1.0));
    s.insert("vignette", raw.value("vignette", false).toBool());

    static const QStringList validFx{
        "none", "vhs", "glitch", "dreamy", "pixel", "sketch", "trails", "mirror", "negative"
    };
    const QString fx = raw.value("videoEffect", "none").toString();
    s.insert("videoEffect", validFx.contains(fx) ? fx : QString("none"));
    s.insert("filmGrain", std::clamp(raw.value("filmGrain", 0.0).toDouble(), 0.0, 1.0));
    s.insert("chromaShift", std::clamp(raw.value("chromaShift", 0.0).toDouble(), 0.0, 1.0));
    s.insert("bloomAmount", std::clamp(raw.value("bloomAmount", 0.0).toDouble(), 0.0, 1.0));
    s.insert("blurAmount", std::clamp(raw.value("blurAmount", 0.0).toDouble(), 0.0, 1.0));
    s.insert("cinemaBars", raw.value("cinemaBars", false).toBool());

    static const QStringList validFrames{"none", "thin", "polaroid", "film"};
    const QString frame = raw.value("frameStyle", "none").toString();
    s.insert("frameStyle", validFrames.contains(frame) ? frame : QString("none"));

    s.insert("zoomLevel", std::clamp(raw.value("zoomLevel", 1.0).toDouble(), 1.0, 2.0));
    static const QStringList validMotions{"none", "zoom_in", "zoom_out", "pan_left", "pan_right", "shake", "pulse"};
    const QString mot = raw.value("cameraMotion", "none").toString();
    s.insert("cameraMotion", validMotions.contains(mot) ? mot : QString("none"));

    s.insert("enhanceVideo", raw.value("enhanceVideo", false).toBool());
    s.insert("videoFadeIn", raw.value("videoFadeIn", false).toBool());
    s.insert("videoFadeOut", raw.value("videoFadeOut", false).toBool());
    s.insert("fadeIn", raw.value("fadeIn", false).toBool());
    s.insert("fadeOut", raw.value("fadeOut", false).toBool());
    s.insert("normalizeLoudness", raw.value("normalizeLoudness", false).toBool());
    s.insert("cleanSpeech", raw.value("cleanSpeech", false).toBool());
    s.insert("autoDuck", raw.value("autoDuck", false).toBool());

    static const QStringList validAudioFx{
        "none", "reverb", "hall", "slowed_reverb", "lofi",
        "telephone", "bass_boost", "wide", "underwater", "robot"
    };
    const QString afx = raw.value("audioEffect", "none").toString();
    s.insert("audioEffect", validAudioFx.contains(afx) ? afx : QString("none"));
    s.insert("audioPitch", std::clamp(raw.value("audioPitch", 0).toInt(), -6, 6));
    s.insert("audioBass", std::clamp(raw.value("audioBass", 0.0).toDouble(), -10.0, 10.0));
    s.insert("audioTreble", std::clamp(raw.value("audioTreble", 0.0).toDouble(), -10.0, 10.0));

    s.insert("removeSilence", raw.value("removeSilence", false).toBool());
    s.insert("freezeStartSec", std::clamp(raw.value("freezeStartSec", 0.0).toDouble(), 0.0, 3.0));
    s.insert("freezeEndSec", std::clamp(raw.value("freezeEndSec", 0.0).toDouble(), 0.0, 3.0));
    s.insert("stabilizeVideo", raw.value("stabilizeVideo", false).toBool());
    s.insert("useHardwareEncode", raw.value("useHardwareEncode", false).toBool());

    const QString trans = raw.value("clipTransition", "cut").toString();
    s.insert("clipTransition", Backend::isValidTransition(trans) ? trans : QString("cut"));
    s.insert("transitionDuration", std::clamp(raw.value("transitionDuration", 0.30).toDouble(), 0.15, 0.60));

    const QString pmot = raw.value("photoMotion", "none").toString();
    s.insert("photoMotion", Backend::isValidPhotoMotion(pmot) ? pmot : QString("none"));
    s.insert("defaultPhotoDuration", std::clamp(raw.value("defaultPhotoDuration", 1.5).toDouble(), 0.08, 15.0));
    s.insert("hookEnabled", raw.value("hookEnabled", false).toBool());
    s.insert("beatDropSec", std::clamp(raw.value("beatDropSec", 2.5).toDouble(), 0.08, 30.0));
    const QString ot = raw.value("overlayTiming", "full").toString();
    s.insert("overlayTiming", (ot == "hook" || ot == "drop") ? ot : QString("full"));
    const QString et = raw.value("emblemTiming", "drop").toString();
    s.insert("emblemTiming", (et == "full" || et == "hook") ? et : QString("drop"));

    const QString tsfx = raw.value("transitionSfx", "none").toString();
    s.insert("transitionSfx", (Backend::isValidSfxType(tsfx) && tsfx != "custom") ? tsfx : QString("none"));
    s.insert("sfxVolume", std::clamp(raw.value("sfxVolume", 0.75).toDouble(), 0.0, 1.0));
    return s;
}

QString EditRecipes::buildSummary(const QVariantMap &s) {
    QStringList parts;
    const QString ar = s.value("aspectRatio", "original").toString();
    if (ar != "original")
        parts << (s.value("reframeMode").toString() == "blur" ? tr("%1 Blur").arg(ar) : ar);

    const double spd = s.value("playbackSpeed", 1.0).toDouble();
    if (std::abs(spd - 1.0) > 0.005) {
        QString spdText = QString::number(spd, 'g', 3) + "×";
        const QString smooth = s.value("smoothSlowMo", "off").toString();
        if (spd < 0.99 && smooth == "blend")
            spdText += " 60fps";
        else if (spd < 0.99 && smooth == "optical")
            spdText += " " + tr("Flow");
        parts << spdText;
    }

    const QString col = s.value("colorPreset", "none").toString();
    if (col == "phonk") parts << tr("Edit HDR");
    else if (col == "warm") parts << tr("Warm");
    else if (col == "moody") parts << tr("Moody");
    else if (col == "vivid") parts << tr("Vivid");
    else if (col == "crisp") parts << tr("Crisp");
    else if (col == "bw") parts << tr("B&W");
    else if (col == "teal_orange") parts << tr("Teal & Orange");
    else if (col == "vintage") parts << tr("Vintage");
    else if (col == "cyberpunk") parts << tr("Cyberpunk");
    else if (col == "noir") parts << tr("Noir");
    else if (col == "sepia") parts << tr("Sepia");
    else if (col == "pastel") parts << tr("Pastel");
    else if (col == "golden") parts << tr("Golden Hour");

    const QString fx = s.value("videoEffect", "none").toString();
    if (fx == "vhs") parts << "VHS";
    else if (fx == "glitch") parts << tr("Glitch");
    else if (fx == "dreamy") parts << tr("Dreamy");
    else if (fx == "pixel") parts << tr("Pixel");
    else if (fx == "sketch") parts << tr("Sketch");
    else if (fx == "trails") parts << tr("Trails");
    else if (fx == "mirror") parts << tr("Mirror");
    else if (fx == "negative") parts << tr("Invert");

    if (s.value("cinemaBars").toBool())
        parts << tr("2.35:1 Bars");
    if (s.value("filmGrain", 0.0).toDouble() > 0.01)
        parts << tr("Grain");
    if (s.value("bloomAmount", 0.0).toDouble() > 0.01)
        parts << tr("Bloom");
    if (s.value("chromaShift", 0.0).toDouble() > 0.01)
        parts << tr("RGB Shift");
    if (s.value("cameraMotion", "none").toString() != "none")
        parts << tr("Motion");

    if (std::abs(s.value("brightness", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("contrast", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("saturation", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("warmth", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("gamma", 0.0).toDouble()) > 0.005) {
        parts << tr("Color");
    }

    if (s.value("vignette").toBool())
        parts << tr("Vignette");
    if (s.value("enhanceVideo").toBool())
        parts << "1080p";
    if (s.value("flipHorizontal").toBool())
        parts << tr("Flip");
    const int rot = s.value("rotateDegrees").toInt();
    if (rot != 0)
        parts << QString("%1°").arg(rot);
    if (s.value("videoFadeIn").toBool() || s.value("videoFadeOut").toBool() ||
        s.value("fadeIn").toBool() || s.value("fadeOut").toBool())
        parts << tr("Fades");
    if (s.value("normalizeLoudness").toBool())
        parts << "-14 LUFS";
    if (s.value("cleanSpeech").toBool())
        parts << tr("Clean Speech");
    if (s.value("autoDuck").toBool())
        parts << tr("Auto-Duck");

    const QString afx = s.value("audioEffect", "none").toString();
    if (afx == "reverb") parts << tr("Reverb");
    else if (afx == "hall") parts << tr("Hall");
    else if (afx == "slowed_reverb") parts << tr("Slowed+Reverb");
    else if (afx == "lofi") parts << tr("Lo-Fi");
    else if (afx == "telephone") parts << tr("Phone");
    else if (afx == "bass_boost") parts << tr("Bass Boost");
    else if (afx == "wide") parts << tr("Wide");
    else if (afx == "underwater") parts << tr("Underwater");
    else if (afx == "robot") parts << tr("Flanger");

    if (s.value("removeSilence").toBool())
        parts << tr("Jump-Cut");
    if (s.value("freezeStartSec").toDouble() > 0.01 || s.value("freezeEndSec").toDouble() > 0.01)
        parts << tr("Freeze");
    if (s.value("stabilizeVideo").toBool())
        parts << tr("Stab");
    const QString trans = s.value("clipTransition", "cut").toString();
    if (trans == "crossfade") parts << tr("Crossfade");
    else if (trans == "flash") parts << tr("Flash");
    else if (trans == "fadeblack") parts << tr("Dip Black");
    else if (trans == "zoom") parts << tr("Zoom");
    else if (trans == "whip_left") parts << tr("Whip Left");
    else if (trans == "whip_right") parts << tr("Whip Right");
    else if (trans == "glitch") parts << tr("Glitch");

    const QString pmot = s.value("photoMotion", "none").toString();
    if (pmot == "ken_burns") parts << tr("Ken Burns");
    else if (pmot == "zoom_punch") parts << tr("Zoom Punch");
    else if (pmot == "alternating_pan") parts << tr("Alt Pan");

    const QString tsfx = s.value("transitionSfx", "none").toString();
    if (tsfx != "none" && !tsfx.isEmpty())
        parts << tr("SFX");

    if (s.value("useHardwareEncode").toBool())
        parts << "GPU";

    if (parts.isEmpty())
        return tr("Default settings");
    return parts.join(" · ");
}

QVariantList EditRecipes::builtInRecipes() const {
    QVariantList list;

    auto makeBuiltIn = [](const QString &id, const QString &name, const QVariantMap &overrides) {
        QVariantMap settings = defaultSettings();
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it)
            settings.insert(it.key(), it.value());
        QVariantMap item;
        item.insert("id", id);
        item.insert("name", name);
        item.insert("builtIn", true);
        item.insert("summary", buildSummary(settings));
        item.insert("settings", settings);
        return item;
    };

    list.append(makeBuiltIn("builtin-hook-beat-drop", tr("Hook + Beat Drop (3:4)"), {
        {"aspectRatio", QString("3:4")},
        {"reframeMode", QString("crop")},
        {"hookEnabled", true},
        {"beatDropSec", 2.5},
        {"overlayTiming", QString("hook")},
        {"emblemTiming", QString("drop")},
        {"clipTransition", QString("flash")},
        {"transitionDuration", 0.18},
        {"photoMotion", QString("zoom_punch")},
        {"defaultPhotoDuration", 0.62},
        {"colorPreset", QString("phonk")},
        {"vignette", true},
        {"normalizeLoudness", true}
    }));

    list.append(makeBuiltIn("builtin-clean-reel", tr("Clean Reel (9:16)"), {
        {"aspectRatio", QString("9:16")},
        {"reframeMode", QString("crop")},
        {"colorPreset", QString("crisp")},
        {"enhanceVideo", true},
        {"videoFadeIn", true},
        {"videoFadeOut", true},
        {"fadeIn", true},
        {"fadeOut", true},
        {"normalizeLoudness", true}
    }));

    list.append(makeBuiltIn("builtin-moody-slowmo", tr("Moody Slow-Mo"), {
        {"playbackSpeed", 0.5},
        {"smoothSlowMo", QString("blend")},
        {"colorPreset", QString("moody")},
        {"vignette", true},
        {"videoFadeIn", true},
        {"videoFadeOut", true},
        {"fadeIn", true},
        {"fadeOut", true}
    }));

    list.append(makeBuiltIn("builtin-crisp-1080p", tr("Crisp 1080p Polish"), {
        {"enhanceVideo", true},
        {"colorPreset", QString("crisp")},
        {"normalizeLoudness", true},
        {"videoFadeOut", true},
        {"fadeOut", true}
    }));

    list.append(makeBuiltIn("builtin-cinematic", tr("Cinematic 2.35:1"), {
        {"colorPreset", QString("teal_orange")},
        {"cinemaBars", true},
        {"filmGrain", 0.25},
        {"vignette", true},
        {"videoFadeIn", true},
        {"videoFadeOut", true}
    }));

    list.append(makeBuiltIn("builtin-vhs", tr("VHS Retro Aesthetic"), {
        {"colorPreset", QString("vintage")},
        {"videoEffect", QString("vhs")},
        {"filmGrain", 0.35},
        {"audioEffect", QString("lofi")}
    }));

    list.append(makeBuiltIn("builtin-slowed-reverb", tr("Slowed + Reverb Vibe"), {
        {"playbackSpeed", 0.85},
        {"smoothSlowMo", QString("blend")},
        {"colorPreset", QString("moody")},
        {"bloomAmount", 0.4},
        {"vignette", true},
        {"audioEffect", QString("slowed_reverb")}
    }));

    list.append(makeBuiltIn("builtin-beat-sync-photo", tr("Beat-Sync Photo Edit"), {
        {"aspectRatio", QString("9:16")},
        {"reframeMode", QString("crop")},
        {"clipTransition", QString("flash")},
        {"transitionDuration", 0.25},
        {"photoMotion", QString("zoom_punch")},
        {"defaultPhotoDuration", 0.5},
        {"transitionSfx", QString("whoosh")},
        {"sfxVolume", 0.75},
        {"colorPreset", QString("vivid")},
        {"vignette", true},
        {"normalizeLoudness", true}
    }));

    return list;
}

QVariantList EditRecipes::recipes() const {
    QVariantList all = builtInRecipes();
    for (const QVariant &v : m_userRecipes) {
        QVariantMap item = v.toMap();
        item.insert("summary", buildSummary(item.value("settings").toMap()));
        all.append(item);
    }
    return all;
}

QString EditRecipes::saveFromBackend(const QString &name, Backend *backend) {
    if (!backend)
        return {};
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty())
        return {};

    QVariantMap settings;
    settings.insert("playbackSpeed", backend->playbackSpeed());
    settings.insert("smoothSlowMo", backend->smoothSlowMo());
    settings.insert("aspectRatio", backend->aspectRatio());
    settings.insert("reframeMode", backend->reframeMode());
    settings.insert("reframeOffset", backend->reframeOffset());
    settings.insert("flipHorizontal", backend->flipHorizontal());
    settings.insert("rotateDegrees", backend->rotateDegrees());
    settings.insert("colorPreset", backend->colorPreset());
    settings.insert("brightness", backend->colorBrightness());
    settings.insert("contrast", backend->colorContrast());
    settings.insert("saturation", backend->colorSaturation());
    settings.insert("warmth", backend->colorWarmth());
    settings.insert("gamma", backend->colorGamma());
    settings.insert("sharpen", backend->sharpenAmount());
    settings.insert("vignette", backend->vignette());
    settings.insert("videoEffect", backend->videoEffect());
    settings.insert("filmGrain", backend->filmGrain());
    settings.insert("chromaShift", backend->chromaShift());
    settings.insert("bloomAmount", backend->bloomAmount());
    settings.insert("blurAmount", backend->blurAmount());
    settings.insert("cinemaBars", backend->cinemaBars());
    settings.insert("frameStyle", backend->frameStyle());
    settings.insert("zoomLevel", backend->zoomLevel());
    settings.insert("cameraMotion", backend->cameraMotion());
    settings.insert("enhanceVideo", backend->enhanceVideo());
    settings.insert("videoFadeIn", backend->videoFadeIn());
    settings.insert("videoFadeOut", backend->videoFadeOut());
    settings.insert("fadeIn", backend->fadeIn());
    settings.insert("fadeOut", backend->fadeOut());
    settings.insert("normalizeLoudness", backend->normalizeLoudness());
    settings.insert("cleanSpeech", backend->cleanSpeech());
    settings.insert("autoDuck", backend->autoDuck());
    settings.insert("audioEffect", backend->audioEffect());
    settings.insert("audioPitch", backend->audioPitch());
    settings.insert("audioBass", backend->audioBass());
    settings.insert("audioTreble", backend->audioTreble());
    settings.insert("removeSilence", backend->removeSilence());
    settings.insert("freezeStartSec", backend->freezeStartSec());
    settings.insert("freezeEndSec", backend->freezeEndSec());
    settings.insert("stabilizeVideo", backend->stabilizeVideo());
    settings.insert("useHardwareEncode", backend->useHardwareEncode());
    settings.insert("clipTransition", backend->clipTransition());
    settings.insert("transitionDuration", backend->transitionDuration());
    settings.insert("photoMotion", backend->photoMotion());
    settings.insert("defaultPhotoDuration", backend->defaultPhotoDuration());
    settings.insert("hookEnabled", backend->hookEnabled());
    settings.insert("beatDropSec", backend->beatDropSec());
    settings.insert("overlayTiming", backend->overlayTiming());
    settings.insert("emblemTiming", backend->emblemTiming());
    settings.insert("transitionSfx", backend->transitionSfx());
    settings.insert("sfxVolume", backend->sfxVolume());
    settings = sanitizeSettings(settings);

    for (int i = 0; i < m_userRecipes.size(); ++i) {
        QVariantMap existing = m_userRecipes.at(i).toMap();
        if (QString::compare(existing.value("name").toString(), cleanName, Qt::CaseInsensitive) == 0) {
            existing.insert("name", cleanName);
            existing.insert("settings", settings);
            existing.insert("summary", buildSummary(settings));
            existing.insert("builtIn", false);
            m_userRecipes.removeAt(i);
            m_userRecipes.prepend(existing);
            save();
            emit changed();
            return existing.value("id").toString();
        }
    }

    const QString id = "user-" + QUuid::createUuid().toString(QUuid::Id128).left(12);
    QVariantMap entry;
    entry.insert("id", id);
    entry.insert("name", cleanName);
    entry.insert("builtIn", false);
    entry.insert("summary", buildSummary(settings));
    entry.insert("settings", settings);

    m_userRecipes.prepend(entry);
    save();
    emit changed();
    return id;
}

QString EditRecipes::findRecipeId(const QString &nameOrId) const {
    const QString needle = nameOrId.trimmed();
    if (needle.isEmpty())
        return {};

    for (const QVariant &v : m_userRecipes) {
        const QVariantMap item = v.toMap();
        if (item.value("id").toString() == needle ||
            QString::compare(item.value("name").toString(), needle, Qt::CaseInsensitive) == 0) {
            return item.value("id").toString();
        }
    }

    const QVariantList builtIns = builtInRecipes();
    for (const QVariant &v : builtIns) {
        const QVariantMap item = v.toMap();
        if (item.value("id").toString() == needle ||
            QString::compare(item.value("name").toString(), needle, Qt::CaseInsensitive) == 0) {
            return item.value("id").toString();
        }
    }

    const QString lower = needle.toLower();
    if (lower == "hook + beat drop (3:4)" || lower == "hook-beat-drop" || lower == "phonk-edit")
        return "builtin-hook-beat-drop";
    if (lower == "clean reel (9:16)" || lower == "clean-reel")
        return "builtin-clean-reel";
    if (lower == "moody slow-mo" || lower == "moody-slowmo")
        return "builtin-moody-slowmo";
    if (lower == "crisp 1080p polish" || lower == "crisp-1080p")
        return "builtin-crisp-1080p";
    if (lower == "cinematic 2.35:1" || lower == "cinematic")
        return "builtin-cinematic";
    if (lower == "vhs retro aesthetic" || lower == "vhs")
        return "builtin-vhs";
    if (lower == "slowed + reverb vibe" || lower == "slowed-reverb")
        return "builtin-slowed-reverb";
    if (lower == "beat-sync photo edit" || lower == "beat-sync-photo" || lower == "photo-edit")
        return "builtin-beat-sync-photo";
    return {};
}

bool EditRecipes::applyByName(const QString &nameOrId, Backend *backend) const {
    const QString id = findRecipeId(nameOrId);
    if (id.isEmpty())
        return false;
    return applyToBackend(id, backend);
}

bool EditRecipes::applyToBackend(const QString &id, Backend *backend) const {
    if (!backend || id.isEmpty())
        return false;

    QVariantMap foundSettings;
    bool found = false;

    const QVariantList all = recipes();
    for (const QVariant &v : all) {
        const QVariantMap item = v.toMap();
        if (item.value("id").toString() == id) {
            foundSettings = sanitizeSettings(item.value("settings").toMap());
            found = true;
            break;
        }
    }
    if (!found)
        return false;

    backend->beginEditGroup();
    backend->setPlaybackSpeed(foundSettings.value("playbackSpeed").toDouble());
    backend->setSmoothSlowMo(foundSettings.value("smoothSlowMo").toString());
    backend->setAspectRatio(foundSettings.value("aspectRatio").toString());
    backend->setReframeMode(foundSettings.value("reframeMode").toString());
    backend->setReframeOffset(foundSettings.value("reframeOffset").toDouble());
    backend->setFlipHorizontal(foundSettings.value("flipHorizontal").toBool());
    backend->setRotateDegrees(foundSettings.value("rotateDegrees").toInt());
    backend->setColorPreset(foundSettings.value("colorPreset").toString());
    backend->setColorBrightness(foundSettings.value("brightness").toDouble());
    backend->setColorContrast(foundSettings.value("contrast").toDouble());
    backend->setColorSaturation(foundSettings.value("saturation").toDouble());
    backend->setColorWarmth(foundSettings.value("warmth").toDouble());
    backend->setColorGamma(foundSettings.value("gamma").toDouble());
    backend->setSharpenAmount(foundSettings.value("sharpen").toDouble());
    backend->setVignette(foundSettings.value("vignette").toBool());
    backend->setVideoEffect(foundSettings.value("videoEffect").toString());
    backend->setFilmGrain(foundSettings.value("filmGrain").toDouble());
    backend->setChromaShift(foundSettings.value("chromaShift").toDouble());
    backend->setBloomAmount(foundSettings.value("bloomAmount").toDouble());
    backend->setBlurAmount(foundSettings.value("blurAmount").toDouble());
    backend->setCinemaBars(foundSettings.value("cinemaBars").toBool());
    backend->setFrameStyle(foundSettings.value("frameStyle").toString());
    backend->setZoomLevel(foundSettings.value("zoomLevel").toDouble());
    backend->setCameraMotion(foundSettings.value("cameraMotion").toString());
    backend->setEnhanceVideo(foundSettings.value("enhanceVideo").toBool());
    backend->setVideoFadeIn(foundSettings.value("videoFadeIn").toBool());
    backend->setVideoFadeOut(foundSettings.value("videoFadeOut").toBool());
    backend->setFadeIn(foundSettings.value("fadeIn").toBool());
    backend->setFadeOut(foundSettings.value("fadeOut").toBool());
    backend->setNormalizeLoudness(foundSettings.value("normalizeLoudness").toBool());
    backend->setCleanSpeech(foundSettings.value("cleanSpeech").toBool());
    backend->setAutoDuck(foundSettings.value("autoDuck").toBool());
    backend->setAudioEffect(foundSettings.value("audioEffect").toString());
    backend->setAudioPitch(foundSettings.value("audioPitch").toInt());
    backend->setAudioBass(foundSettings.value("audioBass").toDouble());
    backend->setAudioTreble(foundSettings.value("audioTreble").toDouble());
    backend->setRemoveSilence(foundSettings.value("removeSilence").toBool());
    backend->setFreezeStartSec(foundSettings.value("freezeStartSec").toDouble());
    backend->setFreezeEndSec(foundSettings.value("freezeEndSec").toDouble());

    const bool wantStab = foundSettings.value("stabilizeVideo").toBool();
    backend->setStabilizeVideo(wantStab && backend->vidstabAvailable());

    const bool wantHw = foundSettings.value("useHardwareEncode").toBool();
    backend->setUseHardwareEncode(wantHw && backend->hwEncoderAvailable());

    backend->setClipTransition(foundSettings.value("clipTransition", "cut").toString());
    backend->setTransitionDuration(foundSettings.value("transitionDuration", 0.30).toDouble());
    backend->setPhotoMotion(foundSettings.value("photoMotion", "none").toString());
    backend->setHookEnabled(foundSettings.value("hookEnabled", false).toBool());
    if (foundSettings.value("hookEnabled", false).toBool())
        backend->setBeatDropSec(foundSettings.value("beatDropSec", 2.5).toDouble());
    backend->setOverlayTiming(foundSettings.value("overlayTiming", "full").toString());
    backend->setEmblemTiming(foundSettings.value("emblemTiming", "drop").toString());
    const double photoDur = foundSettings.value("defaultPhotoDuration", 1.5).toDouble();
    if (backend->hasPhotos() && std::abs(photoDur - 1.5) > 0.01)
        backend->applyUniformPhotoDuration(photoDur);
    else
        backend->setDefaultPhotoDuration(photoDur);
    backend->setTransitionSfx(foundSettings.value("transitionSfx", "none").toString());
    backend->setSfxVolume(foundSettings.value("sfxVolume", 0.75).toDouble());
    backend->endEditGroup();

    return true;
}

bool EditRecipes::deleteRecipe(const QString &id) {
    if (id.isEmpty() || id.startsWith("builtin-"))
        return false;
    for (int i = 0; i < m_userRecipes.size(); ++i) {
        if (m_userRecipes.at(i).toMap().value("id").toString() == id) {
            m_userRecipes.removeAt(i);
            save();
            emit changed();
            return true;
        }
    }
    return false;
}

void EditRecipes::load() {
    m_userRecipes.clear();

    QFile file(m_storagePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;

    const QJsonArray arr = doc.object().value("recipes").toArray();
    for (const QJsonValue &val : arr) {
        const QJsonObject obj = val.toObject();
        const QString name = obj.value("name").toString().trimmed();
        if (name.isEmpty())
            continue;
        QString id = obj.value("id").toString();
        if (id.isEmpty() || id.startsWith("builtin-"))
            id = "user-" + QUuid::createUuid().toString(QUuid::Id128).left(12);
        const QVariantMap settings = sanitizeSettings(obj.value("settings").toObject().toVariantMap());
        QVariantMap entry;
        entry.insert("id", id);
        entry.insert("name", name);
        entry.insert("builtIn", false);
        entry.insert("summary", buildSummary(settings));
        entry.insert("settings", settings);
        m_userRecipes.append(entry);
    }
}

void EditRecipes::save() const {
    const QFileInfo targetInfo(m_storagePath);
    QDir().mkpath(targetInfo.absolutePath());

    QJsonArray arr;
    for (const QVariant &v : m_userRecipes) {
        const QVariantMap item = v.toMap();
        QJsonObject obj;
        obj.insert("id", item.value("id").toString());
        obj.insert("name", item.value("name").toString());
        obj.insert("settings", QJsonObject::fromVariantMap(sanitizeSettings(item.value("settings").toMap())));
        arr.append(obj);
    }

    QJsonObject root;
    root.insert("version", 1);
    root.insert("recipes", arr);

    QSaveFile file(m_storagePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}
