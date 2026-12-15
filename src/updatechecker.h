#pragma once

#include <QJsonObject>
#include <QObject>
#include <QStringList>

class ExtensionManager;
class LanguageManager;
class QNetworkAccessManager;

struct UpdateSummary
{
    QStringList plugins;      // "C++ Language Support 1.4.0 → 1.5.0"
    QStringList extensions;
    QString error;            // non-empty when the check could not complete
    [[nodiscard]] int count() const { return static_cast<int>(plugins.size() + extensions.size()); }
};

// Looks at the newest plugins-v* / extensions-v* GitHub releases and reports installed plugins and
// extensions that have a newer version published. It never installs anything by itself.
class UpdateChecker final : public QObject
{
    Q_OBJECT

public:
    UpdateChecker(LanguageManager *languages, ExtensionManager *extensions, QObject *parent = nullptr);

    void check();
    [[nodiscard]] bool isRunning() const { return m_running; }

    // Pure comparison helpers (exposed for testing): `index` is a release index.json document.
    static UpdateSummary comparePlugins(const QJsonObject &index,
                                        const QStringList &installedFileNames,
                                        const QStringList &installedVersions);
    static UpdateSummary compareExtensions(const QJsonObject &index,
                                           const QStringList &installedIds,
                                           const QStringList &installedVersions);

signals:
    void finished(const UpdateSummary &summary);

private:
    void fail(const QString &message);
    void fetchIndex(const QString &url, const QString &kind);
    void part(const QString &kind, const QJsonObject &index);

    LanguageManager *m_languages = nullptr;
    ExtensionManager *m_extensions = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    bool m_running = false;
    int m_pending = 0;
    UpdateSummary m_summary;
};
