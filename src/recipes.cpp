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
    s.insert("vignette", false);
    s.insert("enhanceVideo", false);
    s.insert("videoFadeIn", false);
    s.insert("videoFadeOut", false);
    s.insert("fadeIn", false);
    s.insert("fadeOut", false);
    s.insert("normalizeLoudness", false);
    s.insert("cleanSpeech", false);
    s.insert("autoDuck", false);
    s.insert("removeSilence", false);
    s.insert("freezeStartSec", 0.0);
    s.insert("freezeEndSec", 0.0);
    s.insert("stabilizeVideo", false);
    s.insert("useHardwareEncode", false);
    return s;
}

QVariantMap EditRecipes::sanitizeSettings(const QVariantMap &raw) {
    QVariantMap s = defaultSettings();
    s.insert("playbackSpeed", std::clamp(raw.value("playbackSpeed", 1.0).toDouble(), 0.25, 2.0));

    const QString smooth = raw.value("smoothSlowMo", "off").toString();
    s.insert("smoothSlowMo", (smooth == "blend" || smooth == "optical") ? smooth : QString("off"));

    static const QStringList validAspects{"original", "9:16", "4:5", "1:1", "16:9"};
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

    static const QStringList validColors{"none", "warm", "moody", "vivid", "crisp", "bw"};
    const QString col = raw.value("colorPreset", "none").toString();
    s.insert("colorPreset", validColors.contains(col) ? col : QString("none"));
    s.insert("brightness", std::clamp(raw.value("brightness", 0.0).toDouble(), -0.5, 0.5));
    s.insert("contrast", std::clamp(raw.value("contrast", 0.0).toDouble(), -0.5, 0.5));
    s.insert("saturation", std::clamp(raw.value("saturation", 0.0).toDouble(), -1.0, 1.0));
    s.insert("warmth", std::clamp(raw.value("warmth", 0.0).toDouble(), -1.0, 1.0));
    s.insert("vignette", raw.value("vignette", false).toBool());

    s.insert("enhanceVideo", raw.value("enhanceVideo", false).toBool());
    s.insert("videoFadeIn", raw.value("videoFadeIn", false).toBool());
    s.insert("videoFadeOut", raw.value("videoFadeOut", false).toBool());
    s.insert("fadeIn", raw.value("fadeIn", false).toBool());
    s.insert("fadeOut", raw.value("fadeOut", false).toBool());
    s.insert("normalizeLoudness", raw.value("normalizeLoudness", false).toBool());
    s.insert("cleanSpeech", raw.value("cleanSpeech", false).toBool());
    s.insert("autoDuck", raw.value("autoDuck", false).toBool());
    s.insert("removeSilence", raw.value("removeSilence", false).toBool());
    s.insert("freezeStartSec", std::clamp(raw.value("freezeStartSec", 0.0).toDouble(), 0.0, 3.0));
    s.insert("freezeEndSec", std::clamp(raw.value("freezeEndSec", 0.0).toDouble(), 0.0, 3.0));
    s.insert("stabilizeVideo", raw.value("stabilizeVideo", false).toBool());
    s.insert("useHardwareEncode", raw.value("useHardwareEncode", false).toBool());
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
    if (col == "warm") parts << tr("Warm");
    else if (col == "moody") parts << tr("Moody");
    else if (col == "vivid") parts << tr("Vivid");
    else if (col == "crisp") parts << tr("Crisp");
    else if (col == "bw") parts << tr("B&W");

    if (std::abs(s.value("brightness", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("contrast", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("saturation", 0.0).toDouble()) > 0.005 ||
        std::abs(s.value("warmth", 0.0).toDouble()) > 0.005) {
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
    if (s.value("removeSilence").toBool())
        parts << tr("Jump-Cut");
    if (s.value("freezeStartSec").toDouble() > 0.01 || s.value("freezeEndSec").toDouble() > 0.01)
        parts << tr("Freeze");
    if (s.value("stabilizeVideo").toBool())
        parts << tr("Stab");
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
    settings.insert("vignette", backend->vignette());
    settings.insert("enhanceVideo", backend->enhanceVideo());
    settings.insert("videoFadeIn", backend->videoFadeIn());
    settings.insert("videoFadeOut", backend->videoFadeOut());
    settings.insert("fadeIn", backend->fadeIn());
    settings.insert("fadeOut", backend->fadeOut());
    settings.insert("normalizeLoudness", backend->normalizeLoudness());
    settings.insert("cleanSpeech", backend->cleanSpeech());
    settings.insert("autoDuck", backend->autoDuck());
    settings.insert("removeSilence", backend->removeSilence());
    settings.insert("freezeStartSec", backend->freezeStartSec());
    settings.insert("freezeEndSec", backend->freezeEndSec());
    settings.insert("stabilizeVideo", backend->stabilizeVideo());
    settings.insert("useHardwareEncode", backend->useHardwareEncode());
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

    // Check user recipes first so a user recipe can override a built-in name if desired.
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

    // Also match English canonical starter names even when running under another locale.
    const QString lower = needle.toLower();
    if (lower == "clean reel (9:16)" || lower == "clean-reel")
        return "builtin-clean-reel";
    if (lower == "moody slow-mo" || lower == "moody-slowmo")
        return "builtin-moody-slowmo";
    if (lower == "crisp 1080p polish" || lower == "crisp-1080p")
        return "builtin-crisp-1080p";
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
    backend->setVignette(foundSettings.value("vignette").toBool());
    backend->setEnhanceVideo(foundSettings.value("enhanceVideo").toBool());
    backend->setVideoFadeIn(foundSettings.value("videoFadeIn").toBool());
    backend->setVideoFadeOut(foundSettings.value("videoFadeOut").toBool());
    backend->setFadeIn(foundSettings.value("fadeIn").toBool());
    backend->setFadeOut(foundSettings.value("fadeOut").toBool());
    backend->setNormalizeLoudness(foundSettings.value("normalizeLoudness").toBool());
    backend->setCleanSpeech(foundSettings.value("cleanSpeech").toBool());
    backend->setAutoDuck(foundSettings.value("autoDuck").toBool());
    backend->setRemoveSilence(foundSettings.value("removeSilence").toBool());
    backend->setFreezeStartSec(foundSettings.value("freezeStartSec").toDouble());
    backend->setFreezeEndSec(foundSettings.value("freezeEndSec").toDouble());

    const bool wantStab = foundSettings.value("stabilizeVideo").toBool();
    backend->setStabilizeVideo(wantStab && backend->vidstabAvailable());

    const bool wantHw = foundSettings.value("useHardwareEncode").toBool();
    backend->setUseHardwareEncode(wantHw && backend->hwEncoderAvailable());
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
