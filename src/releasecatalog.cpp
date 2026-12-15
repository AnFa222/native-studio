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
    asset.installAs = entry.value(QStringLiteral("installAs")).toString();
    if (!asset.installAs.isEmpty() && QFileInfo(asset.installAs).fileName() != asset.installAs) return {};
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    if (asset.file.isEmpty() || QFileInfo(asset.file).fileName() != asset.file
        || !hex.match(asset.sha256).hasMatch()) return {};
    asset.url = release.assetUrls.value(asset.file);
    return asset.url.isEmpty() ? PlatformAsset{} : asset;
}

QString hostVersion()
{
#ifdef NATIVE_STUDIO_VERSION
    return QStringLiteral(NATIVE_STUDIO_VERSION);
#else
    return QStringLiteral("0");
#endif
}

QJsonObject resolveVersion(const QJsonObject &entry, const QString &host)
{
    const auto fits = [&host](const QString &minimum) {
        return minimum.trimmed().isEmpty() || !isNewerVersion(minimum.trimmed(), host);
    };
    if (fits(entry.value(QStringLiteral("minHostVersion")).toString())) return entry;
    QJsonObject base = entry;
    base.remove(QStringLiteral("history"));
    QJsonObject best;
    QString bestVersion;
    for (const QJsonValue &value : entry.value(QStringLiteral("history")).toArray()) {
        const QJsonObject old = value.toObject();
        const QString version = old.value(QStringLiteral("version")).toString();
        if (version.isEmpty() || !fits(old.value(QStringLiteral("minHostVersion")).toString())) continue;
        if (!bestVersion.isEmpty() && !isNewerVersion(version, bestVersion)) continue;
        bestVersion = version;
        best = old;
    }
    if (bestVersion.isEmpty()) return entry;
    for (auto it = best.constBegin(); it != best.constEnd(); ++it) base.insert(it.key(), it.value());
    if (!best.contains(QStringLiteral("minHostVersion"))) base.remove(QStringLiteral("minHostVersion"));
    return base;
}

bool sha256Matches(const QByteArray &data, const QString &expectedHex)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()
        == expectedHex.trimmed().toLower().toLatin1();
}

}
