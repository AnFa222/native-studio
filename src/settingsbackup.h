#pragma once

#include <QJsonObject>
#include <QStringList>

class QSettings;

// Export / import of user preferences (appearance, editor, terminal, tasks, updates, keyboard
// shortcuts, plugin and extension options) as a portable JSON file. Machine-specific state such
// as window layout, recent files and the last update check is never exported.
namespace SettingsBackup {

constexpr int SchemaVersion = 1;

[[nodiscard]] bool isBackedUpKey(const QString &key);

// `installedPlugins` / `installedExtensions` are recorded so an import can tell what is missing.
[[nodiscard]] QJsonObject exportSettings(QSettings &settings, const QStringList &installedPlugins = {},
                                         const QStringList &installedExtensions = {});

struct ImportResult
{
    int applied = 0;
    int skipped = 0;
    QStringList plugins;
    QStringList extensions;
    QString error;
    [[nodiscard]] bool ok() const { return error.isEmpty(); }
};

[[nodiscard]] ImportResult importSettings(QSettings &settings, const QJsonObject &document);

}
