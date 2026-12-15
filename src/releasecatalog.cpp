#include "releasecatalog.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace ReleaseCatalog {

QUrl releasesUrl()
{
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases?per_page=30")
                    .arg(QString::fromLatin1(Repository)));
}

void applyHeaders(QNetworkRequest &request)
{
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "Native-Studio-Catalog");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
}

QString platformKey()
{
#ifdef Q_OS_WIN
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

ReleaseInfo selectRelease(const QJsonArray &releases, const QString &tagPrefix)
{
    for (const QJsonValue &value : releases) {
        const QJsonObject release = value.toObject();
        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        if (!tag.startsWith(tagPrefix) || release.value(QStringLiteral("draft")).toBool()
            || release.value(QStringLiteral("prerelease")).toBool()) continue;
        ReleaseInfo info;
        info.tag = tag;
        for (const QJsonValue &assetValue : release.value(QStringLiteral("assets")).toArray()) {
            const QJsonObject asset = assetValue.toObject();
            info.assetUrls.insert(asset.value(QStringLiteral("name")).toString(),
                                  asset.value(QStringLiteral("browser_download_url")).toString());
        }
        return info;
    }
    return {};
}

PlatformAsset platformAsset(const QJsonObject &binaries, const ReleaseInfo &release)
{
    const QJsonObject entry = binaries.value(platformKey()).toObject();
    PlatformAsset asset;
    asset.file = entry.value(QStringLiteral("file")).toString();
    asset.sha256 = entry.value(QStringLiteral("sha256")).toString().trimmed().toLower();
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    if (asset.file.isEmpty() || QFileInfo(asset.file).fileName() != asset.file
        || !hex.match(asset.sha256).hasMatch()) return {};
    asset.url = release.assetUrls.value(asset.file);
    return asset.url.isEmpty() ? PlatformAsset{} : asset;
}

bool sha256Matches(const QByteArray &data, const QString &expectedHex)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()
        == expectedHex.trimmed().toLower().toLatin1();
}

}
