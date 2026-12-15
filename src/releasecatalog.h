#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>
#include <QVersionNumber>

class QNetworkRequest;

// Plugins and extensions are published as two GitHub release streams in the Native Studio
// repository: "plugins-v<version>" (all language plugins) and "extensions-v<version>" (all
// native extensions). Every release carries an index.json describing its contents, the
// binaries, and a SHA-256 checksum for each binary, so the catalog always matches the files.
namespace ReleaseCatalog {

constexpr auto Repository = "AnFa222/native-studio";
constexpr auto PluginsTagPrefix = "plugins-v";
constexpr auto ExtensionsTagPrefix = "extensions-v";
constexpr auto IndexAssetName = "index.json";

// Release files written by some Windows tools start with a UTF-8 byte-order mark, which
// QJsonDocument refuses; strip it before parsing.
[[nodiscard]] inline QByteArray withoutBom(QByteArray data)
{
    if (data.startsWith("\xEF\xBB\xBF")) data.remove(0, 3);
    return data;
}

// True when `available` is a newer version than `installed` ("v" prefixes are ignored; versions
// that do not parse are compared for inequality).
[[nodiscard]] inline bool isNewerVersion(QString available, QString installed)
{
    if (available.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) available.remove(0, 1);
    if (installed.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) installed.remove(0, 1);
    const auto left = QVersionNumber::fromString(available);
    const auto right = QVersionNumber::fromString(installed);
    if (!left.isNull() && !right.isNull()) return QVersionNumber::compare(left, right) > 0;
    return available != installed;
}

struct ReleaseInfo
{
    QString tag;
    QHash<QString, QString> assetUrls;   // asset file name -> download URL
    [[nodiscard]] bool isValid() const { return !tag.isEmpty(); }
};

struct PlatformAsset
{
    QString file;
    QString sha256;
    QString url;
    QString installAs;     // plain file name to install under, when the release file name differs
    [[nodiscard]] bool isValid() const { return !file.isEmpty() && !url.isEmpty(); }
};

[[nodiscard]] QUrl releasesUrl();
void applyHeaders(QNetworkRequest &request);
[[nodiscard]] QString platformKey();

// Newest published release whose tag starts with tagPrefix. GitHub lists newest first.
[[nodiscard]] ReleaseInfo selectRelease(const QJsonArray &releases, const QString &tagPrefix);

// Resolves {"windows": {"file": "...", "sha256": "..."}, ...} for this platform. A checksum
// is mandatory; entries without one are rejected.
[[nodiscard]] PlatformAsset platformAsset(const QJsonObject &binaries, const ReleaseInfo &release);

// This build's version, for comparing with an entry's "minHostVersion".
[[nodiscard]] QString hostVersion();

// An index entry describes the newest version and may carry a "history" array of older versions, each
// with its own "version", "minHostVersion", "binaries" and "manifest". Returns the entry as it should be
// installed by a host of this version: the newest version whose minHostVersion this host satisfies
// (an empty minHostVersion fits every host), or the newest one when none fits.
[[nodiscard]] QJsonObject resolveVersion(const QJsonObject &entry, const QString &host = hostVersion());

[[nodiscard]] bool sha256Matches(const QByteArray &data, const QString &expectedHex);

}
