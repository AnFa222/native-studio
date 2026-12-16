#pragma once

#include "extension_api.h"
#include "extensiondecoration.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <memory>
#include <functional>
#include <vector>

class QAction;
class QLibrary;
class QMenu;
class QWidget;
class MainWindow;

struct ExtensionViewInfo
{
    QString id;
    QString title;
    QString dockObjectName;
    uint32_t defaultLocation = NS_VIEW_LOCATION_LEFT;
};

struct NativeExtensionInfo
{
    QString id;
    QString name;
    QString version;
    QString description;
    QString author;
    QString filePath;
    QString manifestPath;
    QStringList permissions;
    QString minHostVersion;     // optional: oldest Native Studio this extension works with
    uint32_t abiVersion = 0;
    bool bundled = false;
    bool enabled = true;
    bool loaded = false;
    bool pendingRestart = false;
};

struct ExtensionSettingsPageInfo
{
    QString title;
    QStringList keywords;
    QWidget *widget = nullptr;
    std::function<void()> apply;
    std::function<void()> restoreDefaults;
};

class ExtensionManager final : public QObject
{
    Q_OBJECT

public:
    ExtensionManager(MainWindow *window, QMenu *extensionsMenu, QObject *parent = nullptr);
    ~ExtensionManager() override;

    // The running Native Studio version (e.g. "0.25.0").
    [[nodiscard]] static QString hostVersion();
    // Plain-language meaning of a manifest permission, e.g. "Read the text of the open document". Unknown
    // permissions are returned as written.
    [[nodiscard]] static QString describePermission(const QString &permission);
    // One line per permission: "Plain description (permission.id)".
    [[nodiscard]] static QStringList describePermissions(const QStringList &permissions);
    // A link-style button that opens a popup listing what an extension may do (kept out of the details text).
    [[nodiscard]] static class QPushButton *createPermissionsLink(class QWidget *parent);
    static void showPermissionsDialog(class QWidget *parent, const QString &extensionName, const QStringList &permissions);
    int loadExtensions(const QString &directory, bool bundled = false);
    int loadDefaultExtensions();
    void loadDefaultExtensionsAsync();
    void shutdown();

    [[nodiscard]] QList<NativeExtensionInfo> loadedExtensions() const;
    [[nodiscard]] QList<NativeExtensionInfo> installedExtensions() const;
    [[nodiscard]] QStringList commandIds() const;
    [[nodiscard]] QStringList viewIds() const;
    [[nodiscard]] bool viewInfo(const QString &viewId, ExtensionViewInfo *result) const;
    QWidget *createView(const QString &viewId, QWidget *parent, const QString &projectRoot);
    void notifyProjectChanged(const QString &projectRoot);
    [[nodiscard]] QList<ExtensionSettingsPageInfo> createSettingsPages(QWidget *parent) const;
    void notifyDocumentWillSave();
    void notifyBreakpointsChanged(const QString &filePath);
    // Opened / saved / closed / active-document / project / changed events (NS_EVENT_*).
    void notifyEvent(uint32_t eventType, const QString &path, const QString &text = {},
                     const QString &projectRoot = {});
    // Runs a registered command by id (false when there is none).
    bool runCommand(const QString &commandId);
    // Marks extensions put on `path`, all extensions merged.
    [[nodiscard]] QList<ExtensionDecoration> decorationsFor(const QString &path) const;
    // Answers from extension providers (empty / false when none answers).
    [[nodiscard]] QStringList providerCompletions(const QString &path, const QString &text, int line,
                                                  int column, const QString &word) const;
    [[nodiscard]] QString providerHover(const QString &path, const QString &text, int line, int column,
                                        const QString &word) const;
    [[nodiscard]] bool providerDefinition(const QString &path, const QString &text, int line, int column,
                                          const QString &word, QString *targetPath, int *targetLine,
                                          int *targetColumn) const;
    bool importExtension(const QString &manifestPath, QString *error = nullptr,
                         bool *restartRequired = nullptr);
    bool setExtensionEnabled(const QString &id, bool enabled, QString *error = nullptr);
    bool removeExtension(const QString &id, QString *error = nullptr);
    [[nodiscard]] static QString userExtensionDirectory();
    static void applyPendingOperations();

signals:
    void extensionLoaded(const QString &extensionId);
    void loadingFinished(int loadedCount);
    void editorDecorationsChanged(const QString &path);

private:
    struct LoadedExtension;
    struct RegisteredCommand;
    struct RegisteredEvent;
    struct RegisteredSettingsPage;
    struct RegisteredView;
    struct RegisteredProvider;
    struct Contribution;
    struct PendingManifest {
        QString filePath;
        bool bundled = false;
    };

    [[nodiscard]] static QString fromView(NsStringView view);
    [[nodiscard]] static bool readManifest(const QString &path, bool bundled,
                                           NativeExtensionInfo *info, QString *error = nullptr);
    [[nodiscard]] static QStringList disabledExtensionIds();
    static void setDisabledExtensionIds(const QStringList &ids);
    [[nodiscard]] static QString bundledExtensionDirectory();
    [[nodiscard]] static QString multiConfigExtensionDirectory();
    [[nodiscard]] static QString safeInstallBase(const QString &id);
    [[nodiscard]] QList<NativeExtensionInfo> manifestsInDirectory(const QString &directory,
                                                                  bool bundled) const;
    bool loadManifest(const QString &manifestPath, bool bundled);
    void queueManifestDirectory(const QString &directory, bool bundled);
    void loadNextManifest();
    [[nodiscard]] bool containsExtension(const QString &id) const;
    bool registerCommand(LoadedExtension *owner, const NsCommandSpec *command);
    bool registerEvent(LoadedExtension *owner, uint32_t eventType,
                       NsEventCallback callback, void *userData);
    bool registerSettingsPage(LoadedExtension *owner, const NsSettingsPageSpec *page);
    bool registerView(LoadedExtension *owner, const NsViewSpec *view);
    void triggerCommand(RegisteredCommand *command);
    void removeCommands(LoadedExtension *owner);
    void removeEvents(LoadedExtension *owner);
    void removeSettingsPages(LoadedExtension *owner);
    void removeViews(LoadedExtension *owner);
    void removeContributions(LoadedExtension *owner);
    [[nodiscard]] static QString normalizedPath(const QString &path);
    [[nodiscard]] RegisteredCommand *findCommand(const LoadedExtension *owner, const QString &id) const;
    [[nodiscard]] QStringList callProviders(uint32_t kind, const QString &path, const QString &text, int line,
                                            int column, const QString &word, bool firstOnly) const;
    [[nodiscard]] QString extensionSetting(LoadedExtension *owner, const QString &key) const;
    [[nodiscard]] bool hasPermission(const LoadedExtension *owner, const QString &permission) const;
    [[nodiscard]] QMenu *commandMenu(const QString &category);

    static int32_t hostRegisterCommand(void *hostContext, NsExtensionHandle extension,
                                       const NsCommandSpec *command);
    static void hostShowMessage(void *hostContext, NsStringView message, uint32_t timeoutMs);
    static void hostLog(void *hostContext, NsLogLevel level, NsStringView message);
    static int32_t hostOpenFile(void *hostContext, NsStringView path);
    static int32_t hostInsertText(void *hostContext, NsStringView text);
    static int32_t hostReplaceDocumentText(void *hostContext, NsStringView text);
    static int32_t hostRunProcess(void *hostContext, NsStringView program,
                                  const NsStringView *arguments, size_t argumentCount,
                                  NsStringView workingDirectory);
    static int32_t hostRegisterEventListener(void *hostContext, NsExtensionHandle extension,
                                             uint32_t eventType, NsEventCallback callback,
                                             void *userData);
    static size_t hostGetActiveDocumentText(void *hostContext, char *buffer, size_t capacity);
    static size_t hostGetActiveDocumentPath(void *hostContext, char *buffer, size_t capacity);
    static int32_t hostGetActiveCursor(void *hostContext, uint32_t *line, uint32_t *column);
    static size_t hostGetDocumentSymbols(void *hostContext, NsStringView path, char *buffer, size_t capacity);
    static size_t hostListProjectFiles(void *hostContext, char *buffer, size_t capacity);
    static size_t hostReadProjectFile(void *hostContext, NsStringView path, char *buffer, size_t capacity);
    static int32_t hostRevealFileLine(void *hostContext, NsStringView path, uint32_t line);
    static size_t hostGetBreakpoints(void *hostContext, NsStringView path, uint32_t *lines,
                                     size_t capacity);
    static int32_t hostSetBreakpoint(void *hostContext, NsStringView path, uint32_t line,
                                     uint32_t enabled);
    static int32_t hostSetExecutionLine(void *hostContext, NsStringView path, uint32_t line);
    static int32_t hostRegisterSettingsPage(void *hostContext, NsExtensionHandle extension,
                                            const NsSettingsPageSpec *page);
    static size_t hostGetExtensionSetting(void *hostContext, NsExtensionHandle extension,
                                          NsStringView key, char *buffer, size_t capacity);
    static int32_t hostShowView(void *hostContext, NsStringView viewId);
    static int32_t hostRegisterView(void *hostContext, NsExtensionHandle extension,
                                    const NsViewSpec *view);
    static int32_t hostSetFileDecorations(void *hostContext, NsExtensionHandle extension,
                                          const NsFileDecoration *decorations,
                                          size_t decorationCount);

    static int32_t hostSetEditorDecorations(void *hostContext, NsExtensionHandle extension, NsStringView path,
                                            const NsEditorDecoration *decorations, size_t count);
    static int32_t hostAddMenuAction(void *hostContext, NsExtensionHandle extension, NsStringView menu,
                                     NsStringView title, NsStringView commandId);
    static int32_t hostSetStatusItem(void *hostContext, NsExtensionHandle extension, NsStringView id,
                                     NsStringView text, NsStringView tooltip, NsStringView commandId);
    static int32_t hostWriteProjectFile(void *hostContext, NsStringView path, NsStringView text);
    static int32_t hostRegisterProvider(void *hostContext, NsExtensionHandle extension, uint32_t kind,
                                        NsProviderCallback callback, void *userData);
    static int32_t hostTerminalSend(void *hostContext, NsStringView line);
    static size_t hostTerminalRead(void *hostContext, char *buffer, size_t capacity);
    static int32_t hostAddEditorAction(void *hostContext, NsExtensionHandle extension, NsStringView title,
                                       NsStringView tooltip, NsStringView commandId);

    MainWindow *m_window = nullptr;
    QMenu *m_extensionsMenu = nullptr;
    NsHostApi m_hostApi{};
    std::vector<std::unique_ptr<LoadedExtension>> m_extensions;
    std::vector<std::unique_ptr<RegisteredCommand>> m_commands;
    std::vector<std::unique_ptr<RegisteredEvent>> m_events;
    std::vector<std::unique_ptr<RegisteredSettingsPage>> m_settingsPages;
    std::vector<std::unique_ptr<RegisteredView>> m_views;
    std::vector<std::unique_ptr<RegisteredProvider>> m_providers;
    std::vector<std::unique_ptr<Contribution>> m_contributions;
    // owner extension id -> normalised file path -> marks
    QHash<QString, QHash<QString, QList<ExtensionDecoration>>> m_decorations;
    QList<PendingManifest> m_pendingManifests;
    int m_asyncLoadedCount = 0;
    bool m_asyncLoading = false;
    bool m_shuttingDown = false;
};
