#include "settingsbackup.h"

#include <QJsonArray>
#include <QSettings>
#include <QVariant>

namespace SettingsBackup {

bool isBackedUpKey(const QString &key)
{
    static const QStringList groups{"appearance/", "editor/", "terminal/", "tasks/", "updates/",
                                    "keybindings/", "plugins/", "extensions/"};
    bool allowed = false;
    for (const QString &group : groups) allowed = allowed || key.startsWith(group);
    if (!allowed) return false;
    static const QStringList machineSpecific{"lastCheck", "geometry", "windowState", "recent", "session",
                                             "lastDirectory", "path"};
    for (const QString &marker : machineSpecific)
        if (key.contains(marker, Qt::CaseInsensitive)) return false;
    return true;
}

QJsonObject exportSettings(QSettings &settings, const QStringList &installedPlugins,
                           const QStringList &installedExtensions)
{
    QJsonObject values;
    const QStringList keys = settings.allKeys();
    for (const QString &key : keys) {
        if (!isBackedUpKey(key)) continue;
        const QVariant value = settings.value(key);
        if (value.typeId() == QMetaType::QStringList) {
            values.insert(key, QJsonArray::fromStringList(value.toStringList()));
        } else if (value.typeId() == QMetaType::Bool || value.typeId() == QMetaType::Int
                   || value.typeId() == QMetaType::Double || value.typeId() == QMetaType::LongLong
                   || value.typeId() == QMetaType::QString) {
            values.insert(key, QJsonValue::fromVariant(value));
        } else if (value.canConvert<QString>() && !value.toString().isEmpty()) {
            values.insert(key, value.toString());
        }
    }
    QJsonObject root;
    root.insert(QStringLiteral("app"), QStringLiteral("Native Studio"));
    root.insert(QStringLiteral("schema"), SchemaVersion);
    root.insert(QStringLiteral("settings"), values);
    root.insert(QStringLiteral("plugins"), QJsonArray::fromStringList(installedPlugins));
    root.insert(QStringLiteral("extensions"), QJsonArray::fromStringList(installedExtensions));
    return root;
}

ImportResult importSettings(QSettings &settings, const QJsonObject &document)
{
    ImportResult result;
    if (document.value(QStringLiteral("app")).toString() != QLatin1String("Native Studio")
        || !document.value(QStringLiteral("settings")).isObject()) {
        result.error = QStringLiteral("This is not a Native Studio settings file.");
        return result;
    }
    if (document.value(QStringLiteral("schema")).toInt() > SchemaVersion) {
        result.error = QStringLiteral("This settings file was made by a newer version of Native Studio.");
        return result;
    }
    const QJsonObject values = document.value(QStringLiteral("settings")).toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (!isBackedUpKey(it.key())) { ++result.skipped; continue; }
        const QJsonValue &value = it.value();
        if (value.isArray()) {
            QStringList list;
            for (const auto &entry : value.toArray()) list.push_back(entry.toString());
            settings.setValue(it.key(), list);
        } else if (value.isBool() || value.isDouble() || value.isString()) {
            settings.setValue(it.key(), value.toVariant());
        } else {
            ++result.skipped;
            continue;
        }
        ++result.applied;
    }
    settings.sync();
    for (const auto &entry : document.value(QStringLiteral("plugins")).toArray())
        result.plugins.push_back(entry.toString());
    for (const auto &entry : document.value(QStringLiteral("extensions")).toArray())
        result.extensions.push_back(entry.toString());
    return result;
}

}
