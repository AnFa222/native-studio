#pragma once

#include <QMainWindow>
#include <functional>
#include <memory>
#include <QRegularExpression>
#include <QPointer>
#include <QStringList>
#include <QVariant>

#include "languageplugin.h"

struct ProjectTask;
class UpdateChecker;
class CodeEditor;
class QAction;
class QJsonArray;
class QDragEnterEvent;
class QDropEvent;
class QIcon;
class QCheckBox;
class QLineEdit;
class QMenu;
class QLabel;
class LanguageManager;
class ExtensionManager;
class ProjectExplorer;
class QDockWidget;
class QPlainTextEdit;
class QProcess;
class QTemporaryDir;
class QTabWidget;
class QTreeWidget;
class QSplitter;
class TerminalWidget;
class QTreeView;
class QTimer;
class QToolBar;
class QToolButton;
class QWidget;
class ProjectSearchWidget;
struct ExplorerFileDecoration;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    [[nodiscard]] QTabWidget *editorTabs() const;
    [[nodiscard]] QTreeView *projectTree() const;
    [[nodiscard]] ProjectExplorer *projectExplorer() const;
    [[nodiscard]] LanguageManager *languageManager() const;
    [[nodiscard]] ExtensionManager *extensionManager() const;
    [[nodiscard]] TerminalWidget *terminal() const;
    [[nodiscard]] QString activeFilePath() const;
    [[nodiscard]] QString projectDirectory() const;
    [[nodiscard]] bool activeDocumentModified() const;
    [[nodiscard]] QString activeDocumentText() const;
    void startDeferredServices();
    void loadServicesNow();
    void restoreSessionDeferred();
    [[nodiscard]] static QString sessionFilePath();       // where the open tabs are remembered
    [[nodiscard]] bool sessionAutosaveActive() const { return m_sessionAutosave; }
    bool restoreWindowLayout();
    void showExtensionMessage(const QString &message, int timeoutMs = 3000);
    bool insertExtensionText(const QString &text);
    bool replaceExtensionDocument(const QString &text);
    bool runExtensionProcess(const QString &program, const QStringList &arguments,
                             const QString &workingDirectory = {});
    bool showExtensionView(const QString &viewId);
    bool revealExtensionLocation(const QString &path, int line);
    // Data for native extensions (see extension_api.h).
    bool activeCursor(int *line, int *column) const;
    [[nodiscard]] QJsonArray symbolsForExtension(const QString &path) const;
    [[nodiscard]] QStringList projectFilesForExtension() const;
    [[nodiscard]] QString projectFileText(const QString &path) const;
    void setExtensionFileDecorations(const QString &extensionId,
                                     const QList<ExplorerFileDecoration> &decorations);
    // Contributions from extensions (the caller owns nothing: the returned objects are deleted by the
    // extension manager when the extension unloads).
    QObject *addExtensionMenuAction(const QString &menu, const QString &title, std::function<void()> run);
    QObject *addExtensionEditorAction(const QString &title, const QString &tooltip, std::function<void()> run);
    QObject *addExtensionStatusItem(const QString &text, const QString &tooltip, std::function<void()> run);
    bool writeExtensionProjectFile(const QString &path, const QString &text);
    bool terminalSendLine(const QString &line);
    [[nodiscard]] QString terminalOutput() const;
    void applyExtensionDecorations(const QString &path);
    [[nodiscard]] QList<int> breakpointsForFile(const QString &path) const;
    bool setBreakpointForFile(const QString &path, int line, bool enabled);
    bool setExecutionLineForFile(const QString &path, int line);

signals:
    void servicesLoaded();
    void breakpointsChanged(const QString &path);

public slots:
    void openProject(const QString &directory);
    void openFile(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void createFile();
    void chooseFile();
    void chooseProject();
    void closeProject();
    void runProjectTask();
    void configureTasks();
    void terminateTask();
    void checkForUpdates(bool userInitiated);
    void showQuickFixes(CodeEditor *editor, int line);
    bool saveCurrentFile();
    bool saveCurrentFileAs();
    void closeTab(int index);
    void reloadLanguagePlugins();
    void managePlugins();
    void manageExtensions();
    void showExtensionStore();
    void runCurrentFile();
    void buildCurrentFile();
    void showCommandPalette();
    void resetLayout();
    void goToDefinition(const QString &word);
    void showSymbolPicker(bool wholeProject);
    void renameSymbol();
    void updateBreadcrumbs();
    int applyReplaceToPath(const QString &path, const QRegularExpression &regex,
                           const QString &replacement, int onlyLine, bool literal);
    [[nodiscard]] QStringList projectSourceFiles(int budget) const;
    void showIndentationMenu();
    void showEncodingMenu();
    void showLineEndingMenu();
    void showLanguageMenu();
    void quickOpen();
    void showProjectSearch();
    void splitEditorRight();
    void setEditorSplit(bool split);
    void updateSplitActionState();
    void showKeybindings();
    void newTerminal();
    void newPowerShellTerminal();
    void showFind();
    void showReplace();
    void findNext();
    void findPrevious();
    void replaceCurrent();
    void replaceAll();

private:
    [[nodiscard]] CodeEditor *currentEditor() const;
    [[nodiscard]] CodeEditor *editorAt(int index) const;
    [[nodiscard]] int findEditor(const QString &path) const;
    [[nodiscard]] QPair<QTabWidget *, int> findEditorLocation(const QString &path) const;
    CodeEditor *addEditor(const QString &title = tr("Untitled"));
    CodeEditor *editorAt(QTabWidget *tabs, int index) const;
    QList<QTabWidget *> editorGroups() const;
    void configureEditorGroup(QTabWidget *tabs);
    void installTabCloseButton(QTabWidget *tabs, int index);
    void closeTabIn(QTabWidget *tabs, int index);
    void moveEditorToGroup(const QString &path, QTabWidget *destination);
    bool saveEditor(CodeEditor *editor, bool forceDialog = false);
    bool confirmCloseEditor(CodeEditor *editor);
    void updateTabTitle(CodeEditor *editor);
    void createActions();
    void createFindBar();
    void positionFindBar();
    void setFindReplaceVisible(bool visible);
    bool findText(bool backward);
    void applyTheme();
    void applySettings();
    void updateRunAction();
    void updateFormatStatus();
    void startBuild(bool thenRun);
    void runBuiltOrInterpreted(const QString &path);
    void createTemporaryEnvironment(const QString &language);
    void deleteTemporaryEnvironment();
    void updateTemporaryEnvironmentActions();
    void rebuildTemporaryEnvironmentMenu();
    void updateLanguageFeatures(CodeEditor *editor);
    void refreshLanguageFeatures();
    void rebuildLanguageStatusWidgets();
    void updateLanguageStatusWidgets();
    void updateStartupStatus();
    void restoreSavedExtensionViews();
    void updateProblems(CodeEditor *editor);
    void updateOutline(CodeEditor *editor);
    void saveSession();
    void restoreSession();
    void restoreNextSessionDocument();
    void applyStoredKeybindings();
    void configureDockWidget(QDockWidget *dock);
    void beginDockDrag(QDockWidget *dock);
    void updateDockDrag(QDockWidget *dock, const QPoint &globalPosition);
    void finishDockDrag(QDockWidget *dock, const QPoint &globalPosition, bool cancelled);
    [[nodiscard]] QDockWidget *dockAt(const QPoint &position, QDockWidget *exclude) const;
    [[nodiscard]] QRect dockDropGeometry(const QPoint &position) const;
    bool placeDockWidget(QDockWidget *dock, const QPoint &position);
    void moveDockToEditor(QDockWidget *dock);
    bool restoreDockedView(QWidget *widget);
    QHash<QWidget *, QPointer<QDockWidget>> m_dockedInEditor;
    TerminalWidget *createTerminal(const QString &title, const QString &program = {},
                                   const QStringList &arguments = {});
    void updateTerminalCloseButtons();
    void closeTerminalTab(int index);
    void connectTerminal(TerminalWidget *terminal);
    [[nodiscard]] static QIcon createRunIcon();

    QTabWidget *m_tabs = nullptr;
    QTabWidget *m_secondaryTabs = nullptr;
    QAction *m_splitEditorAction = nullptr;
    QTabWidget *m_activeTabs = nullptr;
    QSplitter *m_editorSplitter = nullptr;
    ProjectExplorer *m_projectExplorer = nullptr;
    LanguageManager *m_languageManager = nullptr;
    ExtensionManager *m_extensionManager = nullptr;
    TerminalWidget *m_terminal = nullptr;
    QTabWidget *m_terminalTabs = nullptr;
    QToolButton *m_terminalTerminateButton = nullptr;
    QDockWidget *m_projectExplorerDock = nullptr;
    QDockWidget *m_terminalDock = nullptr;
    QDockWidget *m_problemsDock = nullptr;
    QTreeWidget *m_problemsTree = nullptr;
    QDockWidget *m_outlineDock = nullptr;
    QTreeWidget *m_outlineTree = nullptr;
    QWidget *m_breadcrumbBar = nullptr;
    QLabel *m_breadcrumbLabel = nullptr;
    QTimer *m_breadcrumbTimer = nullptr;
    QPointer<CodeEditor> m_breadcrumbEditor;
    mutable QPointer<CodeEditor> m_lastEditor;   // last editor shown, for dock views opened as tabs
    int m_breadcrumbRevision = -1;
    QList<CodeSymbol> m_breadcrumbSymbols;
    QDockWidget *m_searchDock = nullptr;
    QWidget *m_dockDropOverlay = nullptr;
    QDockWidget *m_draggedDock = nullptr;
    QPoint m_dockDragOffset;
    ProjectSearchWidget *m_projectSearch = nullptr;
    QList<QPointer<QToolBar>> m_editorActionBars;      // the button strip at the end of each editor tab bar
    QList<QPointer<QAction>> m_editorTitleActions;
    void addEditorTitleAction(QAction *action);
    QAction *m_runAction = nullptr;
    QAction *m_closeProjectAction = nullptr;
    QWidget *m_findBar = nullptr;
    QWidget *m_replaceRow = nullptr;
    QLineEdit *m_findText = nullptr;
    QLineEdit *m_replaceText = nullptr;
    QToolButton *m_findCaseSensitive = nullptr;
    QMenu *m_extensionsMenu = nullptr;
    QLabel *m_cursorStatus = nullptr;
    QToolButton *m_indentStatus = nullptr;
    QToolButton *m_encodingStatus = nullptr;
    QToolButton *m_eolStatus = nullptr;
    QToolButton *m_languageStatus = nullptr;
    QAction *m_buildAction = nullptr;
    QProcess *m_buildProcess = nullptr;
    QMenu *m_tempEnvMenu = nullptr;
    QAction *m_tempEnvDeleteAction = nullptr;
    QProcess *m_tempEnvProcess = nullptr;
    std::unique_ptr<QTemporaryDir> m_tempEnvDir;
    QString m_tempEnvPreviousProject;   // reopened when the temporary workspace is deleted
    QString m_tempEnvLanguage;      // language the environment was made for; "" = none

    QProcess *m_taskProcess = nullptr;
    UpdateChecker *m_updateChecker = nullptr;
    QToolButton *m_updatesButton = nullptr;
    QAction *m_terminateTaskAction = nullptr;
    void startTask(const ProjectTask &task);
    int quickPick(const QString &title, const QStringList &items, const QString &placeholder = {});
    QList<BuildProblem> m_buildProblems;
    QDockWidget *m_outputDock = nullptr;
    QPlainTextEdit *m_outputView = nullptr;
    struct LanguageStatusItem {
        QWidget *widget = nullptr;
        QStringList extensions;
    };
    QList<LanguageStatusItem> m_languageStatusItems;
    QString m_projectDirectory;
    bool m_servicesStarted = false;
    bool m_languageLoadingDone = false;
    bool m_extensionLoadingDone = false;
    QVariantList m_pendingSessionDocuments;
    QTimer *m_sessionSaveTimer = nullptr;
    QTimer *m_documentChangedTimer = nullptr;
    void connectEditorToExtensions(CodeEditor *editor);
    QAction *m_gitMarkersAction = nullptr;
    QAction *m_gitBlameAction = nullptr;
    bool m_sessionAutosave = false;      // only after the saved session has been restored
    void scheduleSessionSave();
    void startSessionAutosave();
    int m_sessionDocumentIndex = 0;
    int m_sessionPrimaryIndex = 0;
    int m_sessionSecondaryIndex = -1;
    int m_sessionActiveGroup = 0;
    QByteArray m_sessionSplitterState;
    QByteArray m_savedWindowState;
    bool m_windowLayoutRestored = false;
};
