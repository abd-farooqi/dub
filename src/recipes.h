#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class Backend;

// Persists 1-click Edit Recipes (custom presets) atomically to ~/.config/dub/recipes.json
// alongside 3 read-only built-in starter recipes.
class EditRecipes : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList recipes READ recipes NOTIFY changed)
    Q_PROPERTY(int userRecipeCount READ userRecipeCount NOTIFY changed)

public:
    explicit EditRecipes(const QString &storagePath = {}, QObject *parent = nullptr);

    QVariantList recipes() const;
    int userRecipeCount() const { return m_userRecipes.size(); }
    QString storagePath() const { return m_storagePath; }

    Q_INVOKABLE QString saveFromBackend(const QString &name, Backend *backend);
    Q_INVOKABLE bool applyToBackend(const QString &id, Backend *backend) const;
    Q_INVOKABLE bool applyByName(const QString &nameOrId, Backend *backend) const;
    Q_INVOKABLE QString findRecipeId(const QString &nameOrId) const;
    Q_INVOKABLE bool deleteRecipe(const QString &id);

signals:
    void changed();

private:
    QVariantList builtInRecipes() const;
    static QString buildSummary(const QVariantMap &settings);
    static QVariantMap defaultSettings();
    static QVariantMap sanitizeSettings(const QVariantMap &raw);
    void load();
    void save() const;

    QString m_storagePath;
    QVariantList m_userRecipes;
};
