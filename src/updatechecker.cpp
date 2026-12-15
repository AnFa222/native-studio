#include "updatechecker.h"

#include "extensionmanager.h"
#include "languagemanager.h"
#include "releasecatalog.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

UpdateChecker::UpdateChecker(LanguageManager *languages, ExtensionManager *extensions, QObject *parent)
    : QObject(parent)
    , m_languages(languages)
    , m_extensions(extensions)
    , m_network(new QNetworkAccessManager(this))
{
}

UpdateSummary UpdateChecker::comparePlugins(const QJsonObject &index, const QStringList &installedFileNames,
                                            const QStringList &installedVersions)
{
    UpdateSummary summary;
    static const QRegularExpression platformSuffix(QStringLiteral("-(windows|linux|macos)(?=\\.[^.]+$)"));
    for (const auto &value : index.value(QStringLiteral("plugins")).toArray()) {
        const auto object = ReleaseCatalog::resolveVersion(value.toObject());
        const auto binaries = object.value(QStringLiteral("binaries")).toObject();
        const auto platform = binaries.value(ReleaseCatalog::platformKey()).toObject();
        QString file = platform.value(QStringLiteral("installAs")).toString();
        if (file.isEmpty()) {
            file = platform.value(QStringLiteral("file")).toString();
            file.remove(platformSuffix);
        }
        if (file.isEmpty()) continue;
        for (int i = 0; i < installedFileNames.size(); ++i) {
            if (installedFileNames.at(i).compare(file, Qt::CaseInsensitive) != 0) continue;
            const QString latest = object.value(QStringLiteral("version")).toString();
            if (ReleaseCatalog::isNewerVersion(latest, installedVersions.at(i)))
                summary.plugins.push_back(QStringLiteral("%1  %2 → %3").arg(
                    object.value(QStringLiteral("name")).toString(file), installedVersions.at(i), latest));
        }
    }
    return summary;
}

UpdateSummary UpdateChecker::compareExtensions(const QJsonObject &index, const QStringList &installedIds,
                                               const QStringList &installedVersions)
{
    UpdateSummary summary;
    for (const auto &value : index.value(QStringLiteral("extensions")).toArray()) {
        const auto object = ReleaseCatalog::resolveVersion(value.toObject());
        const QString id = object.value(QStringLiteral("id")).toString();
        const int at = static_cast<int>(installedIds.indexOf(id));
        if (at < 0) continue;
        // Only count entries that ship a binary for this platform.
        if (object.value(QStringLiteral("binaries")).toObject().value(ReleaseCatalog::platformKey()).toObject().isEmpty())
            continue;
        const QString latest = object.value(QStringLiteral("version")).toString();
        if (ReleaseCatalog::isNewerVersion(latest, installedVersions.at(at)))
            summary.extensions.push_back(QStringLiteral("%1  %2 → %3").arg(
                object.value(QStringLiteral("name")).toString(id), installedVersions.at(at), latest));
    }
    return summary;
}

void UpdateChecker::fail(const QString &message)
{
    if (!m_running) return;
    m_running = false;
    m_summary.error = message;
    emit finished(m_summary);
}

void UpdateChecker::check()
{
    if (m_running) return;
    m_running = true;
    m_summary = {};
    m_pending = 0;
    QNetworkRequest request(ReleaseCatalog::releasesUrl());
    ReleaseCatalog::applyHeaders(request);
    auto *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply->errorString());
            return;
        }
        const auto releases = QJsonDocument::fromJson(reply->readAll()).array();
        const auto pluginRelease = ReleaseCatalog::selectRelease(
            releases, QString::fromLatin1(ReleaseCatalog::PluginsTagPrefix));
        const auto extensionRelease = ReleaseCatalog::selectRelease(
            releases, QString::fromLatin1(ReleaseCatalog::ExtensionsTagPrefix));
        const QString indexName = QString::fromLatin1(ReleaseCatalog::IndexAssetName);
        const QString pluginIndex = pluginRelease.assetUrls.value(indexName);
        const QString extensionIndex = extensionRelease.assetUrls.value(indexName);
        m_pending = (pluginIndex.isEmpty() ? 0 : 1) + (extensionIndex.isEmpty() ? 0 : 1);
        if (m_pending == 0) {
            m_running = false;
            emit finished(m_summary);   // nothing published: nothing to update
            return;
        }
        if (!pluginIndex.isEmpty()) fetchIndex(pluginIndex, QStringLiteral("plugins"));
        if (!extensionIndex.isEmpty()) fetchIndex(extensionIndex, QStringLiteral("extensions"));
    });
}

void UpdateChecker::fetchIndex(const QString &url, const QString &kind)
{
    QNetworkRequest request{QUrl(url)};
    ReleaseCatalog::applyHeaders(request);
    auto *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, kind] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply->errorString());
            return;
        }
        part(kind, QJsonDocument::fromJson(ReleaseCatalog::withoutBom(reply->readAll())).object());
    });
}

void UpdateChecker::part(const QString &kind, const QJsonObject &index)
{
    if (!m_running) return;
    if (kind == QLatin1String("plugins") && m_languages) {
        QStringList files;
        QStringList versions;
        for (const auto &info : m_languages->pluginInfos()) {
            // Already downloaded and waiting for a restart: not an update to offer again.
            if (QFileInfo::exists(QDir(LanguageManager::userPluginDirectory())
                                      .filePath(QFileInfo(info.filePath).fileName() + QStringLiteral(".pending"))))
                continue;
            files.push_back(QFileInfo(info.filePath).fileName());
            versions.push_back(info.version);
        }
        m_summary.plugins = comparePlugins(index, files, versions).plugins;
    } else if (kind == QLatin1String("extensions") && m_extensions) {
        QStringList ids;
        QStringList versions;
        for (const auto &info : m_extensions->installedExtensions()) {
            if (info.pendingRestart) continue;      // staged update waiting for a restart
            ids.push_back(info.id);
            versions.push_back(info.version);
        }
        m_summary.extensions = compareExtensions(index, ids, versions).extensions;
    }
    if (--m_pending <= 0) {
        m_running = false;
        emit finished(m_summary);
    }
}
