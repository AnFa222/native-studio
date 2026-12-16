#include "gitlineinfo.h"
#include "linediff.h"
#include "codeeditor.h"
#include "extensionmanager.h"
#include "extensionmanagerdialog.h"
#include "extensionstoredialog.h"
#include "languagemanager.h"
#include "keybindingsdialog.h"
#include "mainwindow.h"
#include "extension_api.h"
#include "gdbmi.h"
#include "textreplace.h"
#include "projecttasks.h"
#include "quickfixes.h"
#include "settingsbackup.h"
#include "updatechecker.h"
#include "symbolranges.h"
#include "dependencyanalyzer.h"
#include "todotxt.h"
#include "projectsearchwidget.h"
#include "pluginmanagerdialog.h"
#include "projectexplorer.h"
#include "releasecatalog.h"
#include "settingsdialog.h"
#include "terminalwidget.h"

#include <QFile>
#include <QAction>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QCompleter>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QSyntaxHighlighter>
#include <QTemporaryDir>
#include <QPair>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QLibrary>
#include <QSignalSpy>
#include <QStatusBar>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTabBar>
#include <QTest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QTimer>
#include <QDialog>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextLayout>
#include <QTreeWidget>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QScrollBar>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>

namespace {
class SettingGuard
{
public:
    explicit SettingGuard(QString key)
        : m_key(std::move(key)), m_existed(QSettings().contains(m_key)),
          m_value(QSettings().value(m_key))
    {
    }
    ~SettingGuard()
    {
        if (m_existed) QSettings().setValue(m_key, m_value);
        else QSettings().remove(m_key);
    }

private:
    QString m_key;
    bool m_existed = false;
    QVariant m_value;
};

class ApplicationSettingsGuard
{
public:
    ApplicationSettingsGuard()
        : m_organization(QCoreApplication::organizationName()),
          m_application(QCoreApplication::applicationName()),
          m_format(QSettings::defaultFormat())
    {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           QDir(QDir::tempPath()).filePath(QStringLiteral("native-studio-tests")));
        QCoreApplication::setOrganizationName(QStringLiteral("NativeStudioTests"));
        QCoreApplication::setApplicationName(QStringLiteral("ThemeSettings"));
    }
    ~ApplicationSettingsGuard()
    {
        QCoreApplication::setOrganizationName(m_organization);
        QCoreApplication::setApplicationName(m_application);
        QSettings::setDefaultFormat(m_format);
    }

private:
    QString m_organization;
    QString m_application;
    QSettings::Format m_format;
};

class EnvironmentGuard
{
public:
    EnvironmentGuard(QByteArray key, const QByteArray &value)
        : m_key(std::move(key)), m_existed(qEnvironmentVariableIsSet(m_key.constData())),
          m_value(qgetenv(m_key.constData()))
    {
        qputenv(m_key.constData(), value);
    }
    ~EnvironmentGuard()
    {
        if (m_existed) qputenv(m_key.constData(), m_value);
        else qunsetenv(m_key.constData());
    }

private:
    QByteArray m_key;
    bool m_existed = false;
    QByteArray m_value;
};
}

static QString resolveVersionFile(const QJsonObject &entry, const QString &host,
                                  const std::function<QString(const QJsonObject &)> &fileOf)
{
    return fileOf(ReleaseCatalog::resolveVersion(entry, host));
}

class EditorTests final : public QObject
{
    Q_OBJECT

private slots:
    void startsWithOneUntitledEditor();
    void loadsServicesIncrementally();
    void roundTripsUtf8File();
    void openingSameFileReusesTab();
    void highlightsCppKeywords();
    void explorerShowsEveryFileType();
    void loadsPythonPlugin();
    void unknownLanguageUsesPlainText();
    void terminalRunsProgram();
    void terminalAcceptsPythonInput();
    void terminalTerminatesRunningProgram();
    void runActionTracksSupportedFile();
    void lineNumberGutterTracksDocument();
    void pluginExplorerHasMarketplaceControls();
    void pythonDebuggerStepsAndRemoves();
    void dockPanelsDragWithMouse();
    void gutterBreakpointsAndBracketMatching();
    void editorRemembersLineEndingAndEncoding();
    void commandPaletteSearchesMenuActions();
    void cppBuildReportsProblemsThenRuns();
    void cppSymbolsIncludeMacrosAndScopedEnums();
    void hostBreakpointApiAndGoToDefinition();
    void resetLayoutRestoresDefaultDocks();
    void statusBarShowsClickableFileFormat();
    void releaseCatalogSelectsStreamsAndVerifiesChecksums();
    void editorFoldsRegions();
    void editorLineOperations();
    void textReplaceHonoursOptions();
    void projectSearchGroupsByFile();
    void breadcrumbsShowPathAndSymbols();
    void webLanguagePluginsProvideSupport();
    void markdownPreviewExtensionRendersActiveDocument();
    void gdbMiParserDecodesRecords();
    void dockCanOpenAsLargeEditorTab();
    void systemLanguagePluginsProvideSupport();
    void projectTasksAreDiscoveredAndParsed();
    void quickFixesRepairCommonProblems();
    void multipleCursorsEditTogether();
    void minimapFollowsSettingAndDraws();
    void updateCheckerComparesVersions();
    void settingsBackupRoundTrips();
    void settingsDialogExposesNewFeatures();
    void editorAreaViewReopensInEditorArea();
    void dependencyMatchingIsCallAndImportAware();
    void todoTxtParsesAndEdits();
    void sidebarRemembersTheFrontTab();
    void temporaryEnvironmentIsBackedByThePlugin();
    void todoExtensionKeepsTasksInTheProject();
    void releaseIndexKeepsHistoryForOlderHosts();
    void formattingOnSaveKeepsCursorAndScroll();
    void sessionIsSavedAsFileAndWhileWorking();
    void lineDiffMarksAddedModifiedDeleted();
    void blameParsingAndRelativeTime();
    void editorShowsGitMarkersAndBlame();
    void gitDecorationsCanBeToggledFromViewMenu();
    void extensionManifestCanRequireNewerHost();
    void symbolRangesFindBodies();
    void dependencyAnalyzerLinksSymbols();
    void hostExposesSymbolsAndProjectFiles();
    void dependencyGraphExtensionShowsGraph();
    void cppDebuggerDrivesGdbEndToEnd();
    void codeTidyFormatsDocumentAndSave();
    void extensionManagerShowsManifestControls();
    void extensionStoreHasMarketplaceControls();
    void settingsCenterIncludesCoreAndPluginPages();
    void lightThemeUsesDarkText();
    void darkThemeKeepsCompactChrome();
    void languagePluginsProvideCompletions();
    void languagePluginsDetectErrors();
    void pythonAnalyzerFindsSemanticProblems();
    void languagePluginsAcceptValidSyntax();
    void editorAcceptsPopupCompletion();
    void analysisRefreshKeepsCompletionOpen();
    void backspaceRestoresCompletionSuggestions();
    void escapeThenEnterDoesNotAcceptCompletion();
    void autoClosesAndKeepsPairsOnBackspace();
    void autoIndentsUsingLanguagePlugins();
    void problemsPanelTracksDiagnostics();
    void nativeWorkspaceFeaturesAreLazyAndAvailable();
    void closingLastFileShowsEmptyEditorState();
    void findAndReplaceCurrentDocument();
    void autoSaveWritesNamedFiles();
    void restoresExtensionDockLayoutAfterDeferredLoad();
    void gitChangesViewGroupsRepositoryState();
};

void EditorTests::startsWithOneUntitledEditor()
{
    MainWindow window;
    QCOMPARE(window.editorTabs()->count(), 1);
    QCOMPARE(window.editorTabs()->tabText(0), QStringLiteral("Untitled"));
    QVERIFY(window.editorTabs()->isMovable());
    QVERIFY(window.projectTree() != nullptr);
    QVERIFY(window.languageManager()->languages().isEmpty());
    QVERIFY(window.extensionManager()->loadedExtensions().isEmpty());
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("projectSearchWidget")) == nullptr);
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("gitWidget")) == nullptr);
    QVERIFY(window.findChild<QTabWidget *>(QStringLiteral("secondaryEditorTabs")) == nullptr);
    auto *closeButton = window.editorTabs()->tabBar()->tabButton(0, QTabBar::RightSide);
    QVERIFY(closeButton != nullptr);
    QCOMPARE(closeButton->objectName(), QStringLiteral("editorTabCloseButton"));
    auto *closeToolButton = qobject_cast<QToolButton *>(closeButton);
    QVERIFY(closeToolButton != nullptr);
    QCOMPARE(closeToolButton->text(), QStringLiteral("\u00d7"));
}

void EditorTests::loadsServicesIncrementally()
{
    MainWindow window;
    QSignalSpy finished(&window, &MainWindow::servicesLoaded);
    window.startDeferredServices();

    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
    QVERIFY(window.languageManager()->languages().contains(QStringLiteral("Python")));
    const auto extensions = window.extensionManager()->loadedExtensions();
    QVERIFY(std::any_of(extensions.cbegin(), extensions.cend(), [](const auto &extension) {
        return extension.id == QStringLiteral("dev.nativestudio.code_tidy");
    }));
    QVERIFY(std::any_of(extensions.cbegin(), extensions.cend(), [](const auto &extension) {
        return extension.id == QStringLiteral("dev.nativestudio.git");
    }));
}

void EditorTests::roundTripsUtf8File()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("hello.cpp"));

    CodeEditor editor;
    editor.setPlainText(QString::fromUtf8("// café\nint main() { return 0; }\n"));
    QString error;
    QVERIFY2(editor.saveToFile(path, &error), qPrintable(error));
    QVERIFY(!editor.document()->isModified());

    CodeEditor loaded;
    QVERIFY2(loaded.loadFromFile(path, &error), qPrintable(error));
    QCOMPARE(loaded.toPlainText(), editor.toPlainText());
    QCOMPARE(loaded.filePath(), QFileInfo(path).absoluteFilePath());
}

void EditorTests::openingSameFileReusesTab()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("sample.cpp"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("int value = 42;\n"), 16);
    file.close();

    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    window.openFile(path);
    QCOMPARE(window.editorTabs()->count(), 1);
    QCOMPARE(qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget())->toPlainText(),
             QStringLiteral("int value = 42;\n"));
}

void EditorTests::highlightsCppKeywords()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("language.cpp"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("constexpr int answer = 42;");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    QVERIFY(window.languageManager()->languages().contains(QStringLiteral("C++")));
    window.openFile(path);
    auto *interpreter = window.findChild<QToolButton *>(
        QStringLiteral("pythonInterpreterSelector"));
    QVERIFY(interpreter != nullptr);
    QVERIFY(interpreter->text().startsWith(QStringLiteral("Python:")));
    QCOMPARE(interpreter->parentWidget(), window.statusBar());
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    QCoreApplication::processEvents();
    const auto block = editor->document()->firstBlock();
    bool foundKeywordFormat = false;
    for (const auto &range : block.layout()->formats()) {
        if (range.start == 0 && range.length == 9 && range.format.fontWeight() >= QFont::DemiBold) {
            foundKeywordFormat = true;
        }
    }
    QVERIFY(foundKeywordFormat);
}

void EditorTests::explorerShowsEveryFileType()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile python(directory.filePath(QStringLiteral("tool.py")));
    QVERIFY(python.open(QIODevice::WriteOnly));
    python.write("print('native')\n");
    python.close();

    MainWindow window;
    window.openProject(directory.path());
    auto *explorer = window.projectExplorer();
    QCOMPARE(explorer->rootPath(), QFileInfo(directory.path()).absoluteFilePath());
    const QModelIndex root = explorer->model()->index(directory.path());
    QTRY_VERIFY_WITH_TIMEOUT(explorer->model()->rowCount(root) > 0, 3000);
    QVERIFY(explorer->model()->index(directory.filePath(QStringLiteral("tool.py"))).isValid());
}

void EditorTests::unknownLanguageUsesPlainText()
{
    MainWindow window;
    window.loadServicesNow();
    QCOMPARE(window.languageManager()->languageForFile(QStringLiteral("notes.xyz")),
             QStringLiteral("Plain Text"));
}

void EditorTests::loadsPythonPlugin()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("example.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("def greet(name):\n    print(f\"Hello {name}\")\n");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    QVERIFY(window.languageManager()->languages().contains(QStringLiteral("Python")));
    QCOMPARE(window.languageManager()->languageForFile(path), QStringLiteral("Python"));
    const auto runConfiguration = window.languageManager()->runConfiguration(path);
    QVERIFY(runConfiguration.isValid());
    QVERIFY(runConfiguration.arguments.contains(QStringLiteral("-u")));
    QVERIFY(runConfiguration.arguments.contains(QFileInfo(path).absoluteFilePath()));
    window.openFile(path);
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    QCoreApplication::processEvents();

    const auto block = editor->document()->firstBlock();
    bool foundKeyword = false;
    for (const auto &range : block.layout()->formats()) {
        if (range.start == 0 && range.length == 3 && range.format.fontWeight() >= QFont::DemiBold) {
            foundKeyword = true;
        }
    }
    QVERIFY(foundKeyword);
}

void EditorTests::terminalRunsProgram()
{
    MainWindow window;
    window.loadServicesNow();
    QVERIFY(window.terminal()->findChild<QLineEdit *>(QStringLiteral("terminalInput")) == nullptr);
    QVERIFY(window.terminal()->findChild<QWidget *>(QStringLiteral("terminalHeader")) == nullptr);
    auto *terminalView = window.terminal()->findChild<QPlainTextEdit *>(
        QStringLiteral("terminalOutput"));
    auto *terminate = window.findChild<QToolButton *>(
        QStringLiteral("terminateTerminalButton"));
    QVERIFY(terminalView != nullptr);
    QVERIFY(terminalView->styleSheet().contains(QStringLiteral("#ffffff")));
    QVERIFY(terminate != nullptr);
    QVERIFY(terminate->text().isEmpty());
    QCOMPARE(terminate->size(), QSize(12, 12));
    auto *terminalTabs = window.findChild<QTabWidget *>(QStringLiteral("terminalTabs"));
    QVERIFY(terminalTabs != nullptr);
    QCOMPARE(terminalTabs->cornerWidget(Qt::TopRightCorner), terminate);
    QVERIFY(window.findChild<QAction *>(QStringLiteral("preferencesAction")) != nullptr);
    QSignalSpy finished(window.terminal(), &TerminalWidget::commandFinished);
#ifdef Q_OS_WIN
    window.terminal()->executeProgram(QStringLiteral("cmd.exe"),
                                      {QStringLiteral("/C"), QStringLiteral("echo terminal-ready")});
#else
    window.terminal()->executeProgram(QStringLiteral("/bin/sh"),
                                      {QStringLiteral("-c"), QStringLiteral("echo terminal-ready")});
#endif
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QVERIFY(window.terminal()->outputText().contains(QStringLiteral("terminal-ready")));
    terminate->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.terminal()->outputText().contains(
        QStringLiteral("Terminal shell stopped")), 3000);
    QVERIFY(!window.terminal()->outputText().contains(QStringLiteral("Process crashed")));
}

void EditorTests::terminalAcceptsPythonInput()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("interactive.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("name = input('Name: ')\nprint(f'Hello {name}', flush=True)\n");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    window.show();
    const auto configuration = window.languageManager()->runConfiguration(path);
    QVERIFY(configuration.isValid());
    auto *view = window.terminal()->findChild<QPlainTextEdit *>(QStringLiteral("terminalOutput"));
    QVERIFY(view != nullptr);
    QSignalSpy finished(window.terminal(), &TerminalWidget::commandFinished);
    window.terminal()->executeProgram(configuration.program, configuration.arguments,
                                      configuration.workingDirectory);
    QTRY_VERIFY_WITH_TIMEOUT(window.terminal()->outputText().contains(QStringLiteral("Name: ")),
                             5000);
    view->setFocus();
    QTest::keyClicks(view, QStringLiteral("Native"));
    QTest::keyClick(view, Qt::Key_Return);
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
    QVERIFY(window.terminal()->outputText().contains(QStringLiteral("Hello Native")));
}

void EditorTests::terminalTerminatesRunningProgram()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("long_running.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("import time\nprint('waiting', flush=True)\ntime.sleep(30)\n");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    const auto configuration = window.languageManager()->runConfiguration(path);
    auto *terminate = window.findChild<QToolButton *>(
        QStringLiteral("terminateTerminalButton"));
    QVERIFY(terminate != nullptr);
    QSignalSpy finished(window.terminal(), &TerminalWidget::commandFinished);
    window.terminal()->executeProgram(configuration.program, configuration.arguments,
                                      configuration.workingDirectory);
    QTRY_VERIFY_WITH_TIMEOUT(window.terminal()->outputText().contains(QStringLiteral("waiting")),
                             5000);
    QVERIFY(terminate->isEnabled());
    terminate->click();
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
    QVERIFY(window.terminal()->outputText().contains(QStringLiteral("Terminating")));
    QVERIFY(window.terminal()->outputText().contains(QStringLiteral("Process terminated")));
    QVERIFY(!window.terminal()->outputText().contains(QStringLiteral("Process crashed")));
}

void EditorTests::runActionTracksSupportedFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pythonPath = directory.filePath(QStringLiteral("supported.py"));
    const QString textPath = directory.filePath(QStringLiteral("unsupported.xyz"));
    for (const auto &path : {pythonPath, textPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("content\n");
    }

    MainWindow window;
    window.loadServicesNow();
    auto *runAction = window.findChild<QAction *>(QStringLiteral("runCurrentFileAction"));
    QVERIFY(runAction != nullptr);
    QVERIFY(!runAction->isVisible());

    window.openFile(pythonPath);
    QVERIFY(runAction->isVisible());
    window.openFile(textPath);
    QVERIFY(!runAction->isVisible());
}

void EditorTests::lineNumberGutterTracksDocument()
{
    CodeEditor editor;
    const int singleDigitWidth = editor.lineNumberAreaWidth();
    QStringList lines;
    for (int line = 1; line <= 120; ++line) lines.append(QStringLiteral("line %1").arg(line));
    editor.setPlainText(lines.join(QLatin1Char('\n')));

    QVERIFY(editor.findChild<QWidget *>(QStringLiteral("lineNumberArea")) != nullptr);
    QVERIFY(editor.lineNumberAreaWidth() > singleDigitWidth);
}

void EditorTests::pluginExplorerHasMarketplaceControls()
{
    MainWindow window;
    window.loadServicesNow();
    PluginManagerDialog dialog(window.languageManager());

    QCOMPARE(dialog.windowTitle(), QStringLiteral("Plugin Explorer"));
    auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("pluginSearch"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("pluginTable"));
    auto *install = dialog.findChild<QPushButton *>(QStringLiteral("installPluginButton"));
    auto *refresh = dialog.findChild<QPushButton *>(QStringLiteral("refreshPluginCatalog"));
    QVERIFY(search != nullptr);
    QVERIFY(table != nullptr);
    QVERIFY(install != nullptr);
    QVERIFY(refresh != nullptr);
    QCOMPARE(table->columnCount(), 5);
    QVERIFY(table->rowCount() >= 2);
}

void EditorTests::dockPanelsDragWithMouse()
{
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *explorer = window.findChild<QDockWidget *>(QStringLiteral("projectExplorerDock"));
    auto *outline = window.findChild<QDockWidget *>(QStringLiteral("outlineDock"));
    auto *terminal = window.findChild<QDockWidget *>(QStringLiteral("terminalDock"));
    QVERIFY(explorer && outline && terminal);
    outline->show();
    QTest::qWait(50);
    QCOMPARE(window.dockWidgetArea(outline), Qt::RightDockWidgetArea);

    auto drag = [&](QDockWidget *dock, const QPoint &globalTarget) {
        QWidget *bar = dock->titleBarWidget();
        QVERIFY(bar != nullptr);
        const QPoint start(20, bar->height() / 2);
        QTest::mousePress(bar, Qt::LeftButton, {}, start);
        const QPoint startGlobal = bar->mapToGlobal(start);
        for (int i = 1; i <= 8; ++i) {
            const QPoint step = startGlobal + (globalTarget - startGlobal) * i / 8;
            QTest::mouseMove(bar, bar->mapFromGlobal(step));
        }
        QTest::mouseRelease(bar, Qt::LeftButton, {}, bar->mapFromGlobal(globalTarget));
        QTest::qWait(100);
    };
    auto pointIn = [&](QDockWidget *dock, double fx, double fy) {
        return dock->mapToGlobal(QPoint(int(dock->width() * fx), int(dock->height() * fy)));
    };

    // Stack the outline below the explorer in the left dock area.
    drag(outline, pointIn(explorer, 0.5, 0.9));
    QCOMPARE(window.dockWidgetArea(outline), Qt::LeftDockWidgetArea);
    QCOMPARE(window.dockWidgetArea(explorer), Qt::LeftDockWidgetArea);
    QVERIFY(outline->mapToGlobal(QPoint()).y() > explorer->mapToGlobal(QPoint()).y());
    QVERIFY(outline->isVisible() && !outline->isFloating());

    // Drop in the middle of the terminal: joins it as a tab.
    drag(outline, pointIn(terminal, 0.5, 0.5));
    QCOMPARE(window.dockWidgetArea(outline), Qt::BottomDockWidgetArea);
    QVERIFY(window.tabifiedDockWidgets(terminal).contains(outline));

    // Drop on the terminal's top band: stacked above, no longer a tab.
    drag(outline, pointIn(terminal, 0.5, 0.03));
    QVERIFY(!window.tabifiedDockWidgets(terminal).contains(outline));
    QVERIFY(outline->mapToGlobal(QPoint()).y() < terminal->mapToGlobal(QPoint()).y());

    // Dragging outside the window floats it; Escape cancels.
    const QPoint outside = window.mapToGlobal(QPoint(window.width() + 80, 200));
    drag(outline, outside);
    QVERIFY(outline->isFloating());
}

void EditorTests::pythonDebuggerStepsAndRemoves()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir userExtensions;
    QVERIFY(userExtensions.isValid());
    EnvironmentGuard extensionDirectory(
        QByteArrayLiteral("NATIVE_STUDIO_USER_EXTENSION_DIR"), userExtensions.path().toUtf8());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("variables.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("answer = 21\ndef double(value):\n    result = value * 2\n    return result\n"
               "final = double(answer)\ndone = final + 1\n");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    const QString extensionId = QStringLiteral("dev.nativestudio.python_variable_explorer");
    auto *manager = window.extensionManager();
    const auto bundledBeforeInstall = manager->installedExtensions();
    QVERIFY(std::none_of(bundledBeforeInstall.cbegin(), bundledBeforeInstall.cend(),
        [](const auto &extension) {
            return extension.bundled
                && (extension.id == QStringLiteral("dev.nativestudio.hello")
                    || extension.id == QStringLiteral(
                        "dev.nativestudio.python_variable_explorer"));
        }));
    QString storeDirectory = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("extensions/store"));
    if (!QDir(storeDirectory).exists()) {
        storeDirectory = QDir(QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral(".."))).filePath(QStringLiteral("extensions/store"));
    }
    QString importError;
    bool restartRequired = false;
    QVERIFY2(manager->importExtension(
        QDir(storeDirectory).filePath(QStringLiteral("native_python_debugger.json")),
        &importError, &restartRequired), qPrintable(importError));
    QVERIFY(!restartRequired);
    const auto loaded = manager->loadedExtensions();
    const auto found = std::find_if(loaded.cbegin(), loaded.cend(),
        [&extensionId](const auto &extension) { return extension.id == extensionId; });
    QVERIFY(found != loaded.cend());
    QVERIFY(!found->bundled);
    QVERIFY(found->loaded);
    QVERIFY(manager->viewIds().contains(
        QStringLiteral("python.debugger")));

    QVERIFY(window.showExtensionView(QStringLiteral("python.debugger")));
    auto *debugger = window.findChild<QWidget *>(QStringLiteral("pythonDebugger"));
    QVERIFY(debugger != nullptr);
    auto *debuggerDock = window.findChild<QDockWidget *>(QStringLiteral("pythonDebuggerDock"));
    QVERIFY(debuggerDock != nullptr);
    QCOMPARE(debuggerDock->allowedAreas(), Qt::AllDockWidgetAreas);
    QVERIFY(!debuggerDock->features().testFlag(QDockWidget::DockWidgetMovable));
    QVERIFY(debuggerDock->titleBarWidget() != nullptr);
    QCOMPARE(debuggerDock->titleBarWidget()->objectName(),
             QStringLiteral("nativeDockTitleBar"));
    QVERIFY(debuggerDock->findChild<QObject *>(
        QStringLiteral("extensionDockReleasePoll")) == nullptr);
    window.addDockWidget(Qt::LeftDockWidgetArea, debuggerDock);
    QCOMPARE(window.dockWidgetArea(debuggerDock), Qt::LeftDockWidgetArea);
    auto *start = debugger->findChild<QToolButton *>(QStringLiteral("pythonDebuggerStart"));
    auto *continueButton = debugger->findChild<QToolButton *>(
        QStringLiteral("pythonDebuggerContinue"));
    auto *stepOver = debugger->findChild<QToolButton *>(QStringLiteral("pythonDebuggerStepOver"));
    auto *stepInto = debugger->findChild<QToolButton *>(QStringLiteral("pythonDebuggerStepInto"));
    auto *stepOut = debugger->findChild<QToolButton *>(QStringLiteral("pythonDebuggerStepOut"));
    auto *stop = debugger->findChild<QToolButton *>(QStringLiteral("pythonDebuggerStop"));
    auto *tree = debugger->findChild<QTreeWidget *>(QStringLiteral("pythonDebuggerVariables"));
    auto *stack = debugger->findChild<QTreeWidget *>(QStringLiteral("pythonDebuggerStack"));
    auto *status = debugger->findChild<QLabel *>(QStringLiteral("pythonDebuggerStatus"));
    auto *fileLabel = debugger->findChild<QLabel *>(QStringLiteral("pythonDebuggerFile"));
    auto *breakpointLine = debugger->findChild<QSpinBox *>(
        QStringLiteral("pythonDebuggerBreakpointLine"));
    auto *addBreakpoint = debugger->findChild<QToolButton *>(
        QStringLiteral("pythonDebuggerAddBreakpoint"));
    QVERIFY(start != nullptr);
    QVERIFY(continueButton != nullptr);
    QVERIFY(stepOver != nullptr);
    QVERIFY(stepInto != nullptr);
    QVERIFY(stepOut != nullptr);
    QVERIFY(stop != nullptr);
    QVERIFY(tree != nullptr);
    QVERIFY(stack != nullptr);
    QVERIFY(status != nullptr);
    QVERIFY(fileLabel != nullptr);
    QVERIFY(breakpointLine != nullptr);
    QVERIFY(addBreakpoint != nullptr);
    QVERIFY(fileLabel->text().contains(QStringLiteral("variables.py")));
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("Paused")), 5000);
    QVERIFY(stepOver->isEnabled());
    stepOver->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("Paused")), 5000);
    QVERIFY(tree->findItems(QStringLiteral("answer"), Qt::MatchExactly, 0).size() == 1);
    QCOMPARE(tree->findItems(QStringLiteral("answer"), Qt::MatchExactly, 0)
                 .first()->text(2), QStringLiteral("21"));
    QVERIFY(stack->topLevelItemCount() >= 1);
    stepOver->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("line 5")), 5000);
    stepInto->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("line 3")), 5000);
    QVERIFY(stack->topLevelItemCount() >= 2);
    QVERIFY(tree->findItems(QStringLiteral("value"), Qt::MatchExactly, 0).size() == 1);
    stepOut->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("line 6")), 5000);
    QCOMPARE(tree->findItems(QStringLiteral("final"), Qt::MatchExactly, 0)
                 .first()->text(2), QStringLiteral("42"));
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(start->isEnabled(), 3000);
    breakpointLine->setValue(6);
    addBreakpoint->click();
    start->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("line 1")), 5000);
    continueButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("line 6")), 5000);
    stop->click();

    QString removalError;
    QVERIFY2(manager->removeExtension(extensionId, &removalError), qPrintable(removalError));
    const auto remaining = manager->installedExtensions();
    QVERIFY(std::none_of(remaining.cbegin(), remaining.cend(),
        [&extensionId](const auto &extension) { return extension.id == extensionId; }));
    QVERIFY(!manager->viewIds().contains(QStringLiteral("python.debugger")));
}

void EditorTests::codeTidyFormatsDocumentAndSave()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("tidy.cpp"));
    QFile seed(path);
    QVERIFY(seed.open(QIODevice::WriteOnly));
    seed.write("int original;\n");
    seed.close();

    MainWindow window;
    window.loadServicesNow();
    auto *manager = window.extensionManager();
    const auto installed = manager->installedExtensions();
    const auto tidy = std::find_if(installed.cbegin(), installed.cend(), [](const auto &extension) {
        return extension.id == QStringLiteral("dev.nativestudio.code_tidy");
    });
    QVERIFY(tidy != installed.cend());
    QVERIFY(tidy->bundled);
    QVERIFY(tidy->loaded);
    QVERIFY(QDir::fromNativeSeparators(tidy->manifestPath)
                .contains(QStringLiteral("/extensions/bundled/")));
    QString removalError;
    QVERIFY(!manager->removeExtension(tidy->id, &removalError));
    QVERIFY(removalError.contains(QStringLiteral("disabled"), Qt::CaseInsensitive));
    QString updateError;
    QVERIFY(!manager->importExtension(tidy->manifestPath, &updateError));
    QVERIFY(updateError.contains(QStringLiteral("cannot be replaced"), Qt::CaseInsensitive));

    window.openFile(path);
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    editor->setPlainText(QStringLiteral("\tint value = 1;   \n\n\n"));
    const QString commandId = QStringLiteral("dev.nativestudio.code_tidy.format_document");
    auto *formatAction = window.findChild<QAction *>(
        QStringLiteral("extensionCommand.%1").arg(commandId));
    QVERIFY(formatAction != nullptr);
    formatAction->trigger();
    QCOMPARE(editor->toPlainText(), QStringLiteral("    int value = 1;\n"));

    editor->setPlainText(QStringLiteral("\tint saved = 2; \t\n\n"));
    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveFileAction"));
    QVERIFY(saveAction != nullptr);
    saveAction->trigger();
    QFile saved(path);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QString savedText = QString::fromUtf8(saved.readAll());
    savedText.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    QCOMPARE(savedText, QStringLiteral("    int saved = 2;\n"));

    const QString pythonPath = directory.filePath(QStringLiteral("tidy.py"));
    QFile pythonSeed(pythonPath);
    QVERIFY(pythonSeed.open(QIODevice::WriteOnly));
    pythonSeed.write("pass\n");
    pythonSeed.close();
    window.openFile(pythonPath);
    auto *pythonEditor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(pythonEditor != nullptr);
    pythonEditor->setPlainText(QStringLiteral(
        "import os\n"
        "from . import helper\n"
        "@decorator\n"
        "def greet( name:str=\"world\",age=1 ):\n"
        " print( \"hello\",name )\n"
        " if(age>0):\n"
        "\n"
        "\n"
        "  return [{\"age\":age,\"name\":name}]\n"
        "class Person:\n"
        " def speak( self ):\n"
        "  \"\"\"keep   this\n"
        " literal   spacing\n"
        "  \"\"\"\n"
        "  return \"ok\"\n"));
    formatAction->trigger();
    QCOMPARE(pythonEditor->toPlainText(), QStringLiteral(
        "import os\n"
        "from . import helper\n"
        "\n"
        "\n"
        "@decorator\n"
        "def greet(name: str = \"world\", age=1):\n"
        "    print(\"hello\", name)\n"
        "    if (age > 0):\n"
        "        return [{\"age\": age, \"name\": name}]\n"
        "\n"
        "\n"
        "class Person:\n"
        "\n"
        "    def speak(self):\n"
        "        \"\"\"keep   this\n"
        " literal   spacing\n"
        "  \"\"\"\n"
        "        return \"ok\"\n"));
}

void EditorTests::extensionManagerShowsManifestControls()
{
    MainWindow window;
    window.loadServicesNow();
    ExtensionManagerDialog dialog(window.extensionManager());

    QCOMPARE(dialog.windowTitle(), QStringLiteral("Installed Extensions"));
    auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("extensionSearch"));
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("extensionTable"));
    auto *import = dialog.findChild<QPushButton *>(QStringLiteral("importExtensionManifest"));
    auto *toggle = dialog.findChild<QPushButton *>(QStringLiteral("toggleExtension"));
    auto *remove = dialog.findChild<QPushButton *>(QStringLiteral("removeExtension"));
    QVERIFY(search != nullptr);
    QVERIFY(table != nullptr);
    QVERIFY(import != nullptr);
    QVERIFY(toggle != nullptr);
    QVERIFY(remove != nullptr);
    QCOMPARE(table->columnCount(), 6);
    QVERIFY(table->rowCount() >= 2);
    int bundledRow = -1;
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, 1)->text() == QStringLiteral("dev.nativestudio.code_tidy")) {
            bundledRow = row;
            break;
        }
    }
    QVERIFY(bundledRow >= 0);
    table->selectRow(bundledRow);
    QCoreApplication::processEvents();
    QVERIFY(toggle->isEnabled());
    QVERIFY(!remove->isEnabled());

    // Permissions are not in the details text: a link-style button opens them in a popup.
    auto *link = dialog.findChild<QPushButton *>(QStringLiteral("viewExtensionPermissions"));
    auto *details = dialog.findChild<QLabel *>(QStringLiteral("extensionDetails"));
    QVERIFY(link != nullptr && details != nullptr);
    QVERIFY(!link->isHidden());
    QVERIFY(!details->text().contains(QStringLiteral("Permissions")));
    bool popupShown = false;
    QTimer::singleShot(300, [&popupShown] {
        auto *popup = QApplication::activeModalWidget();
        if (!popup) return;
        popupShown = popup->objectName() == QStringLiteral("extensionPermissionsDialog")
            && popup->findChild<QLabel *>(QStringLiteral("extensionPermissionsText"))->text().contains(QStringLiteral("(editor.read)"));
        popup->close();
    });
    link->click();
    QVERIFY(popupShown);
}

void EditorTests::extensionStoreHasMarketplaceControls()
{
    MainWindow window;
    window.loadServicesNow();
    ExtensionStoreDialog dialog(window.extensionManager());

    QCOMPARE(dialog.windowTitle(), QStringLiteral("Extension Store"));
    QVERIFY(dialog.findChild<QLineEdit *>(QStringLiteral("extensionStoreSearch")) != nullptr);
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("extensionStoreTable"));
    QVERIFY(table != nullptr);
    QCOMPARE(table->columnCount(), 5);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("installExtensionButton")) != nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(
        QStringLiteral("refreshExtensionCatalog")) != nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("toggleExtension")) == nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("removeExtension")) == nullptr);
}

void EditorTests::settingsCenterIncludesCoreAndPluginPages()
{
    ApplicationSettingsGuard applicationSettings;
    const QString formatPath = QStringLiteral(
        "extensions/settings/dev.nativestudio.code_tidy/format_on_save");
    const QString indentPath = QStringLiteral(
        "extensions/settings/dev.nativestudio.code_tidy/python_indent_width");
    const QString gitPath = QStringLiteral(
        "extensions/settings/dev.nativestudio.git/git_path");
    SettingGuard formatGuard(formatPath);
    SettingGuard indentGuard(indentPath);
    SettingGuard gitGuard(gitPath);
    QSettings().remove(formatPath);
    QSettings().remove(indentPath);
    QSettings().remove(gitPath);

    MainWindow window;
    window.loadServicesNow();
    SettingsDialog dialog(window.languageManager(), window.extensionManager());

    QCOMPARE(dialog.windowTitle(), QStringLiteral("Settings"));
    auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("settingsSearch"));
    auto *categories = dialog.findChild<QListWidget *>(QStringLiteral("settingsCategories"));
    QVERIFY(search != nullptr);
    QVERIFY(categories != nullptr);
    QVERIFY(categories->count() >= 5);
    QVERIFY(dialog.findChild<QComboBox *>(QStringLiteral("colorThemeSetting")) != nullptr);
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("editorAutoClosePairsSetting")) != nullptr);
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("editorAutoIndentSetting")) != nullptr);
    QVERIFY(dialog.findChild<QCheckBox *>(QStringLiteral("editorAutoSaveSetting")) != nullptr);
    QVERIFY(dialog.findChild<QSpinBox *>(QStringLiteral("editorAutoSaveDelaySetting")) != nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("settingsManagePlugins")) != nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("settingsManageExtensions")) != nullptr);
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("pythonSettingsPage")) != nullptr);
    QVERIFY(dialog.findChild<QPushButton *>(QStringLiteral("selectPythonInterpreter")) != nullptr);
    QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("terminalFollowThemeSetting")) != nullptr);
    QVERIFY(dialog.findChild<QWidget *>(
        QStringLiteral("extensionSettingsPage.dev.nativestudio.code_tidy")) != nullptr);
    auto *formatOnSave = dialog.findChild<QCheckBox *>(
        QStringLiteral("extensionSetting.dev.nativestudio.code_tidy.format_on_save"));
    QVERIFY(formatOnSave != nullptr);
    auto *pythonIndent = dialog.findChild<QSpinBox *>(
        QStringLiteral("extensionSetting.dev.nativestudio.code_tidy.python_indent_width"));
    QVERIFY(pythonIndent != nullptr);
    QCOMPARE(pythonIndent->value(), 4);
    auto *gitExecutable = dialog.findChild<QLineEdit *>(
        QStringLiteral("extensionSetting.dev.nativestudio.git.git_path"));
    QVERIFY(gitExecutable != nullptr);
    QCOMPARE(gitExecutable->text(), QStringLiteral("git"));
    search->setText(QStringLiteral("interpreter"));
    int visibleCategories = 0;
    for (int index = 0; index < categories->count(); ++index)
        visibleCategories += categories->item(index)->isHidden() ? 0 : 1;
    QCOMPARE(visibleCategories, 1);

    formatOnSave->setChecked(false);
    pythonIndent->setValue(2);
    auto *buttons = dialog.findChild<QDialogButtonBox *>();
    QVERIFY(buttons != nullptr);
    buttons->button(QDialogButtonBox::Ok)->click();
    QCOMPARE(QSettings().value(formatPath).toString(), QStringLiteral("false"));
    QCOMPARE(QSettings().value(indentPath).toString(), QStringLiteral("2"));
}

void EditorTests::lightThemeUsesDarkText()
{
    ApplicationSettingsGuard applicationSettings;
    SettingGuard themeGuard(QStringLiteral("appearance/theme"));
    SettingGuard terminalThemeGuard(QStringLiteral("terminal/followTheme"));
    QSettings testSettings;
    testSettings.setValue(QStringLiteral("appearance/theme"), QStringLiteral("light"));
    testSettings.setValue(QStringLiteral("terminal/followTheme"), true);
    testSettings.sync();
    QCOMPARE(testSettings.value(QStringLiteral("appearance/theme")).toString(),
             QStringLiteral("light"));

    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    QCOMPARE(QSettings().value(QStringLiteral("appearance/theme")).toString(),
             QStringLiteral("light"));
    QVERIFY(window.styleSheet().contains(QStringLiteral("QMainWindow, QDialog")));
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    auto *terminalView = window.terminal()->findChild<QPlainTextEdit *>(
        QStringLiteral("terminalOutput"));
    QVERIFY(editor != nullptr);
    QVERIFY(terminalView != nullptr);
    QCOMPARE(editor->palette().color(QPalette::Text), QColor(QStringLiteral("#101828")));
    QVERIFY(terminalView->styleSheet().contains(QStringLiteral("color: #24292f")));
    QVERIFY(terminalView->styleSheet().contains(QStringLiteral("background: #ffffff")));
}

void EditorTests::darkThemeKeepsCompactChrome()
{
    ApplicationSettingsGuard applicationSettings;
    SettingGuard themeGuard(QStringLiteral("appearance/theme"));
    QSettings().setValue(QStringLiteral("appearance/theme"), QStringLiteral("dark"));

    MainWindow window;
    const QString style = window.styleSheet();
    QVERIFY(style.contains(QStringLiteral("QToolBar { background: #14171c")));
    QVERIFY(style.contains(QStringLiteral("QTabBar::tab { background: transparent")));
    QVERIFY(!style.contains(QStringLiteral("padding: 9px 16px")));
    QVERIFY(!style.contains(QLatin1Char('$')));
    QVERIFY(style.contains(QStringLiteral("QToolButton#editorTabCloseButton")));
}

void EditorTests::languagePluginsProvideCompletions()
{
    MainWindow window;
    window.loadServicesNow();
    const auto pythonItems = window.languageManager()->completionItems(
        QStringLiteral("example.py"),
        QStringLiteral("\"\"\"docstring_words should not complete\"\"\"\n"
                       "def custom_symbol():\n    real_value = 'hello_from_string'\n"
                       "    # comment_words should not complete\n    pri"));
    QVERIFY(pythonItems.contains(QStringLiteral("print")));
    QVERIFY(pythonItems.contains(QStringLiteral("custom_symbol")));
    QVERIFY(pythonItems.contains(QStringLiteral("real_value")));
    QVERIFY(!pythonItems.contains(QStringLiteral("hello_from_string")));
    QVERIFY(!pythonItems.contains(QStringLiteral("comment_words")));
    QVERIFY(!pythonItems.contains(QStringLiteral("docstring_words")));

    const auto cppItems = window.languageManager()->completionItems(
        QStringLiteral("example.cpp"),
        QStringLiteral("struct CustomWidget {};\nint real_value = 1;\n"
                       "const char *message = \"hello_from_string\";\n"
                       "const char *raw = R\"(raw_string_words)\";\n"
                       "// comment_words should not complete\n"
                       "/* block_comment_words should not complete */\nconste"));
    QVERIFY(cppItems.contains(QStringLiteral("constexpr")));
    QVERIFY(cppItems.contains(QStringLiteral("CustomWidget")));
    QVERIFY(cppItems.contains(QStringLiteral("real_value")));
    QVERIFY(!cppItems.contains(QStringLiteral("hello_from_string")));
    QVERIFY(!cppItems.contains(QStringLiteral("comment_words")));
    QVERIFY(!cppItems.contains(QStringLiteral("raw_string_words")));
    QVERIFY(!cppItems.contains(QStringLiteral("block_comment_words")));
}

void EditorTests::languagePluginsDetectErrors()
{
    MainWindow window;
    window.loadServicesNow();
    const auto pythonProblems = window.languageManager()->diagnostics(
        QStringLiteral("broken.py"),
        QStringLiteral("if {'key': 1}\n    pass\n"));
    QVERIFY(!pythonProblems.isEmpty());
    QVERIFY(std::any_of(pythonProblems.cbegin(), pythonProblems.cend(), [](const auto &problem) {
        return problem.message.contains(QStringLiteral("Expected ':'"));
    }));

    const auto indentationProblems = window.languageManager()->diagnostics(
        QStringLiteral("indentation.py"), QStringLiteral("def greet():\nprint('hello')\n"));
    QVERIFY(std::any_of(indentationProblems.cbegin(), indentationProblems.cend(), [](const auto &problem) {
        return problem.message.contains(QStringLiteral("Expected an indented block"));
    }));

    const auto cppProblems = window.languageManager()->diagnostics(
        QStringLiteral("broken.cpp"),
        QStringLiteral("#else\nint main() {\n    int value = 42\n"
                       "    if value > 0 {\n        return value\n    }\n}\n"));
    QVERIFY(!cppProblems.isEmpty());
    QVERIFY(std::any_of(cppProblems.cbegin(), cppProblems.cend(), [](const auto &problem) {
        return problem.message.contains(QStringLiteral("Expected ';'"));
    }));
    QVERIFY(std::any_of(cppProblems.cbegin(), cppProblems.cend(), [](const auto &problem) {
        return problem.message.contains(QStringLiteral("Expected '('"));
    }));
    QVERIFY(std::any_of(cppProblems.cbegin(), cppProblems.cend(), [](const auto &problem) {
        return problem.message.contains(QStringLiteral("no matching #if"));
    }));
}

void EditorTests::pythonAnalyzerFindsSemanticProblems()
{
    MainWindow window;
    window.loadServicesNow();
    const auto problems = window.languageManager()->diagnostics(
        QStringLiteral("analysis.py"),
        QStringLiteral("import os\n"
                       "\"floating string\"\n"
                       "def greet(unused, items=[]):\n"
                       "    value = 42\n"
                       "    print(missing_name)\n"
                       "    return 1\n"
                       "    print('unreachable')\n"));
    const auto hasMessage = [&problems](const QString &text) {
        return std::any_of(problems.cbegin(), problems.cend(), [&text](const auto &problem) {
            return problem.message.contains(text, Qt::CaseInsensitive);
        });
    };
    QVERIFY(hasMessage(QStringLiteral("Imported name 'os' is never used")));
    QVERIFY(hasMessage(QStringLiteral("Standalone string literal")));
    QVERIFY(hasMessage(QStringLiteral("Mutable default argument")));
    QVERIFY(hasMessage(QStringLiteral("Undefined name 'missing_name'")));
    QVERIFY(hasMessage(QStringLiteral("Local variable 'value'")));
    QVERIFY(hasMessage(QStringLiteral("Unreachable code")));

    // `== None` / `== True` are flagged, but numbers are not (0 == False and 1 == True in Python).
    const auto comparisons = window.languageManager()->diagnostics(
        QStringLiteral("compare.py"),
        QStringLiteral("def check(a, b):\n"
                       "    if len(a) == 0:\n        return 1\n"
                       "    if len(a) != 1:\n        return 2\n"
                       "    if b == 0.0:\n        return 3\n"
                       "    if a == None:\n        return 4\n"
                       "    return b == True\n"));
    int isHints = 0;
    for (const auto &problem : comparisons)
        if (problem.message.contains(QStringLiteral("Use 'is' or 'is not'"))) {
            ++isHints;
            QVERIFY2(problem.line >= 6, qPrintable(QString::number(problem.line)));      // only the None / True lines
        }
    QCOMPARE(isHints, 2);
}

void EditorTests::languagePluginsAcceptValidSyntax()
{
    MainWindow window;
    window.loadServicesNow();
    const auto pythonProblems = window.languageManager()->diagnostics(
        QStringLiteral("valid.py"),
        QStringLiteral("def greet(\n"
                       "    name: str,\n"
                       ") -> dict:\n"
                       "    if name:\n"
                       "        return {'message': name}\n"
                       "    return None\n"));
    QVERIFY(pythonProblems.isEmpty());

    const auto cppProblems = window.languageManager()->diagnostics(
        QStringLiteral("valid.cpp"),
        QStringLiteral("#include <string>\n"
                       "int main(\n"
                       ")\n"
                       "{\n"
                       "    const std::string text = \"{ not code }\";\n"
                       "    // if broken words should be ignored\n"
                       "    return 0;\n"
                       "}\n"));
    QVERIFY(cppProblems.isEmpty());
}

void EditorTests::editorAcceptsPopupCompletion()
{
    CodeEditor editor;
    editor.setCompletionItems({QStringLiteral("print"), QStringLiteral("property")});
    editor.show();
    editor.setFocus();
    QCoreApplication::processEvents();

    QTest::keyClicks(&editor, QStringLiteral("p"));
    QVERIFY(editor.completionPopupVisible());
    QTest::keyClicks(&editor, QStringLiteral("r"));
    QVERIFY(editor.completionPopupVisible());

    // Simulate the delayed plugin-analysis pass. It discovers the partial
    // document identifier "pr", but must not collapse the active popup.
    editor.setCompletionItems({QStringLiteral("pr"), QStringLiteral("print"),
                               QStringLiteral("property")});
    QVERIFY(editor.completionPopupVisible());

    QTest::keyClicks(&editor, QStringLiteral("i"));
    QVERIFY(editor.completionPopupVisible());
    QTest::keyClicks(&editor, QStringLiteral("n"));
    QVERIFY(editor.completionPopupVisible());
    QTest::keyClick(&editor, Qt::Key_Tab);
    QCOMPARE(editor.toPlainText(), QStringLiteral("print"));
}

void EditorTests::analysisRefreshKeepsCompletionOpen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("completion.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    window.show();
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    editor->setFocus();
    QCoreApplication::processEvents();

    QTest::keyClicks(editor, QStringLiteral("pr"));
    QTRY_VERIFY(editor->completionPopupVisible());
    QTest::qWait(350);
    QVERIFY(editor->completionPopupVisible());

    QTest::keyClicks(editor, QStringLiteral("i"));
    QTest::qWait(350);
    QVERIFY(editor->completionPopupVisible());
}

void EditorTests::backspaceRestoresCompletionSuggestions()
{
    CodeEditor editor;
    editor.setCompletionItems({QStringLiteral("print"), QStringLiteral("property")});
    editor.show();
    editor.setFocus();
    QCoreApplication::processEvents();
    auto *completer = editor.findChild<QCompleter *>();
    QVERIFY(completer != nullptr);

    QTest::keyClicks(&editor, QStringLiteral("prix"));
    QVERIFY(!editor.completionPopupVisible());
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QVERIFY(editor.completionPopupVisible());
    QCOMPARE(completer->completionCount(), 1);

    QTest::keyClick(&editor, Qt::Key_Backspace);
    QVERIFY(editor.completionPopupVisible());
    QCOMPARE(completer->completionCount(), 2);
}

void EditorTests::escapeThenEnterDoesNotAcceptCompletion()
{
    CodeEditor editor;
    editor.setCompletionItems({QStringLiteral("print"), QStringLiteral("property")});
    editor.show();
    editor.setFocus();
    QCoreApplication::processEvents();

    QTest::keyClicks(&editor, QStringLiteral("pr"));
    QVERIFY(editor.completionPopupVisible());
    QTest::keyClick(&editor, Qt::Key_Escape);
    QVERIFY(!editor.completionPopupVisible());

    QTest::keyClick(&editor, Qt::Key_Return);
    QCOMPARE(editor.toPlainText(), QStringLiteral("pr\n"));
}

void EditorTests::autoClosesAndKeepsPairsOnBackspace()
{
    CodeEditor editor;
    editor.show();
    editor.setFocus();
    QCoreApplication::processEvents();

    QTest::keyClick(&editor, Qt::Key_ParenLeft);
    QCOMPARE(editor.toPlainText(), QStringLiteral("()"));
    QCOMPARE(editor.textCursor().position(), 1);
    QTest::keyClick(&editor, Qt::Key_ParenRight);
    QCOMPARE(editor.toPlainText(), QStringLiteral("()"));
    QCOMPARE(editor.textCursor().position(), 2);

    editor.clear();
    QTest::keyClick(&editor, Qt::Key_BracketLeft);
    QCOMPARE(editor.toPlainText(), QStringLiteral("[]"));

    editor.clear();
    QTest::keyClick(&editor, Qt::Key_ParenLeft);
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(editor.toPlainText(), QStringLiteral(")"));
    QCOMPARE(editor.textCursor().position(), 0);

    editor.clear();
    QTest::keyClick(&editor, Qt::Key_QuoteDbl);
    QCOMPARE(editor.toPlainText(), QStringLiteral("\"\""));
    QCOMPARE(editor.textCursor().position(), 1);
    QTest::keyClick(&editor, Qt::Key_QuoteDbl);
    QCOMPARE(editor.toPlainText(), QStringLiteral("\"\""));
    QCOMPARE(editor.textCursor().position(), 2);

    editor.setPlainText(QStringLiteral("value"));
    editor.selectAll();
    QTest::keyClick(&editor, Qt::Key_BraceLeft);
    QCOMPARE(editor.toPlainText(), QStringLiteral("{value}"));
    QCOMPARE(editor.textCursor().selectedText(), QStringLiteral("value"));
}

void EditorTests::autoIndentsUsingLanguagePlugins()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pythonPath = directory.filePath(QStringLiteral("indent.py"));
    const QString cppPath = directory.filePath(QStringLiteral("indent.cpp"));
    for (const QString &path : {pythonPath, cppPath}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
    }

    MainWindow window;
    window.loadServicesNow();
    window.openFile(pythonPath);
    auto *pythonEditor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(pythonEditor != nullptr);
    pythonEditor->setPlainText(QStringLiteral("if ready:"));
    pythonEditor->moveCursor(QTextCursor::End);
    QTest::keyClick(pythonEditor, Qt::Key_Return);
    QCOMPARE(pythonEditor->toPlainText(), QStringLiteral("if ready:\n    "));
    QTest::keyClick(pythonEditor, Qt::Key_Backspace);
    QCOMPARE(pythonEditor->toPlainText(), QStringLiteral("if ready:\n"));

    pythonEditor->setPlainText(QStringLiteral("      "));
    pythonEditor->moveCursor(QTextCursor::End);
    QTest::keyClick(pythonEditor, Qt::Key_Backspace);
    QCOMPARE(pythonEditor->toPlainText(), QStringLiteral("    "));

    window.openFile(cppPath);
    auto *cppEditor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(cppEditor != nullptr);
    cppEditor->clear();
    QTest::keyClick(cppEditor, Qt::Key_BraceLeft);
    QCOMPARE(cppEditor->toPlainText(), QStringLiteral("{}"));
    QTest::keyClick(cppEditor, Qt::Key_Return);
    QCOMPARE(cppEditor->toPlainText(), QStringLiteral("{\n    \n}"));
    QCOMPARE(cppEditor->textCursor().position(), 6);
}

void EditorTests::problemsPanelTracksDiagnostics()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("broken.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("def broken()\n    pass\n");
    file.close();

    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    auto *problems = window.findChild<QTreeWidget *>(QStringLiteral("problemsTree"));
    QVERIFY(problems != nullptr);
    QVERIFY(problems->topLevelItemCount() > 0);
    auto *fileGroup = problems->topLevelItem(0);
    QVERIFY(fileGroup->childCount() > 0);
    auto *severityGroup = fileGroup->child(0);
    QVERIFY(severityGroup->childCount() > 0);
    QVERIFY(severityGroup->child(0)->text(2).contains(QStringLiteral("Expected ':'")));
}

void EditorTests::nativeWorkspaceFeaturesAreLazyAndAvailable()
{
    ApplicationSettingsGuard applicationSettings;
    QSettings().remove(QStringLiteral("session/documents"));
    QFile::remove(MainWindow::sessionFilePath());
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("symbols.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("class Greeter:\n    def hello(self):\n        return 'hi'\n");
    file.close();

    MainWindow window;
    QVERIFY(window.projectTree()->isHidden());
    QVERIFY(window.projectExplorer()->findChild<QPushButton *>(
        QStringLiteral("explorerOpenFolder")) != nullptr);
    window.loadServicesNow();
    window.openProject(directory.path());
    QVERIFY(!window.projectTree()->isHidden());
    QVERIFY(window.projectTree()->expandsOnDoubleClick());
    QVERIFY(window.projectExplorer()->findChild<QLineEdit *>(
        QStringLiteral("explorerFilter")) != nullptr);

    for (const QString &id : {QStringLiteral("quickOpenAction"),
                              QStringLiteral("projectSearchAction"),
                              QStringLiteral("splitEditorAction"),
                              QStringLiteral("toggleExplorerAction"),
                              QStringLiteral("keybindingsAction"),
                              QStringLiteral("newTerminalAction")})
        QVERIFY2(window.findChild<QAction *>(id) != nullptr, qPrintable(id));
    auto *openFolderAction = window.findChild<QAction *>(QStringLiteral("openProjectAction"));
    QVERIFY(openFolderAction != nullptr);
    QVERIFY(openFolderAction->text().contains(QStringLiteral("Open Folder")));
    QVERIFY(window.findChild<QToolBar *>(QStringLiteral("fileToolbar")) == nullptr);
    auto *extensionStoreAction = window.findChild<QAction *>(
        QStringLiteral("extensionStoreAction"));
    QVERIFY(extensionStoreAction != nullptr);
    QCOMPARE(extensionStoreAction->text(), QStringLiteral("Extension Store…"));
    auto *manageExtensionsAction = window.findChild<QAction *>(
        QStringLiteral("manageExtensionsAction"));
    QVERIFY(manageExtensionsAction != nullptr);
    KeybindingsDialog keybindings(window.findChildren<QAction *>(), &window);
    auto *keybindingsTable = keybindings.findChild<QTableWidget *>(QStringLiteral("keybindingsTable"));
    QVERIFY(keybindingsTable != nullptr);
    QCOMPARE(keybindingsTable->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOn);

    window.openFile(path);
    const auto symbols = window.languageManager()->documentSymbols(
        path, QStringLiteral("class Greeter:\n    def hello(self):\n        pass\n"));
    QCOMPARE(symbols.size(), 2);
    auto *outline = window.findChild<QTreeWidget *>(QStringLiteral("outlineTree"));
    QVERIFY(outline != nullptr);
    QVERIFY(outline->topLevelItemCount() > 0);

    auto *splitToggle = window.findChild<QAction *>(QStringLiteral("splitEditorAction"));
    QVERIFY(splitToggle->isCheckable());
    QVERIFY(!splitToggle->isChecked());
    splitToggle->trigger();
    QVERIFY(splitToggle->isChecked());
    auto *secondaryTabs = window.findChild<QTabWidget *>(QStringLiteral("secondaryEditorTabs"));
    QVERIFY(secondaryTabs != nullptr);
    {
        // Toggling off merges the right-hand tabs back into the main group.
        const int total = window.editorTabs()->count() + secondaryTabs->count();
        splitToggle->trigger();
        QVERIFY(!splitToggle->isChecked());
        QCOMPARE(window.editorTabs()->count(), total);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(window.findChild<QTabWidget *>(QStringLiteral("secondaryEditorTabs")) == nullptr);
        splitToggle->trigger();
        QVERIFY(splitToggle->isChecked());
        secondaryTabs = window.findChild<QTabWidget *>(QStringLiteral("secondaryEditorTabs"));
        QVERIFY(secondaryTabs != nullptr);
    }
    auto *tabMime = new QMimeData;
    tabMime->setData(QStringLiteral("application/x-native-studio-editor-tab"), path.toUtf8());
    QDragEnterEvent tabDragEnter(QPoint(20, 20), Qt::CopyAction, tabMime,
                                 Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window.editorTabs(), &tabDragEnter);
    QDropEvent tabDrop(QPointF(20, 20), Qt::CopyAction, tabMime,
                       Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window.editorTabs(), &tabDrop);
    bool movedToPrimary = false;
    for (int index = 0; index < window.editorTabs()->count(); ++index) {
        auto *candidate = qobject_cast<CodeEditor *>(window.editorTabs()->widget(index));
        if (candidate && candidate->filePath() == QFileInfo(path).absoluteFilePath()) {
            movedToPrimary = true;
            break;
        }
    }
    QVERIFY(movedToPrimary);
    delete tabMime;
    auto *terminals = window.findChild<QTabWidget *>(QStringLiteral("terminalTabs"));
    QVERIFY(terminals != nullptr);
    const int terminalCount = terminals->count();
    window.findChild<QAction *>(QStringLiteral("newTerminalAction"))->trigger();
    QCOMPARE(terminals->count(), terminalCount + 1);

    window.findChild<QAction *>(QStringLiteral("projectSearchAction"))->trigger();
    QVERIFY(window.findChild<QWidget *>(QStringLiteral("projectSearchWidget")) != nullptr);
    auto *gitAction = window.findChild<QAction *>(QStringLiteral(
        "extensionCommand.dev.nativestudio.git.open_source_control"));
    QVERIFY(gitAction != nullptr);
    QCOMPARE(gitAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+G")));
    gitAction->trigger();
    auto *gitWidget = window.findChild<QWidget *>(QStringLiteral("gitWidget"));
    QVERIFY(gitWidget != nullptr);
    for (const QString &button : {QStringLiteral("gitPull"), QStringLiteral("gitPush"),
                                  QStringLiteral("gitRestore"), QStringLiteral("gitStageAll"),
                                  QStringLiteral("gitUnstageAll"), QStringLiteral("gitSwitchBranch"),
                                  QStringLiteral("gitCommit"), QStringLiteral("gitMoreActions")}) {
        auto *toolButton = gitWidget->findChild<QToolButton *>(button);
        QVERIFY2(toolButton != nullptr, qPrintable(button));
        QVERIFY2(toolButton->text().isEmpty(), qPrintable(button));
        QVERIFY2(toolButton->width() <= 28, qPrintable(button));
    }
    for (const QString &action : {QStringLiteral("githubSignIn"), QStringLiteral("gitFetch"),
                                  QStringLiteral("gitHistory"), QStringLiteral("gitStash"),
                                  QStringLiteral("gitStashPop"), QStringLiteral("gitCreateBranch"),
                                  QStringLiteral("gitInit"), QStringLiteral("gitClone"),
                                  QStringLiteral("gitOpenGitHub")})
        QVERIFY2(gitWidget->findChild<QAction *>(action) != nullptr, qPrintable(action));
    for (const QString &command : {
             QStringLiteral("dev.nativestudio.git.sign_in_github"),
             QStringLiteral("dev.nativestudio.git.pull"),
             QStringLiteral("dev.nativestudio.git.push")}) {
        QVERIFY(window.extensionManager()->commandIds().contains(command));
    }

    const auto extensions = window.extensionManager()->installedExtensions();
    const auto tidy = std::find_if(extensions.cbegin(), extensions.cend(), [](const auto &extension) {
        return extension.id == QStringLiteral("dev.nativestudio.code_tidy");
    });
    QVERIFY(tidy != extensions.cend());
    QVERIFY(tidy->permissions.contains(QStringLiteral("editor.write")));
    const auto git = std::find_if(extensions.cbegin(), extensions.cend(), [](const auto &extension) {
        return extension.id == QStringLiteral("dev.nativestudio.git");
    });
    QVERIFY(git != extensions.cend());
    QVERIFY(git->bundled);
    QVERIFY(git->permissions.contains(QStringLiteral("ui.views")));
    QVERIFY(git->permissions.contains(QStringLiteral("process.execute")));
    QVERIFY(window.extensionManager()->viewIds().contains(QStringLiteral("git.sourceControl")));

    auto *secondary = window.findChild<QTabWidget *>(QStringLiteral("secondaryEditorTabs"));
    auto *editor = qobject_cast<CodeEditor *>(secondary ? secondary->currentWidget() : nullptr);
    if (!editor) editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    editor->appendPlainText(QStringLiteral("# unsaved session text"));
    QVERIFY(window.close());
    QFile sessionFile(MainWindow::sessionFilePath());
    QVERIFY(sessionFile.open(QIODevice::ReadOnly));
    const QVariantList session = QJsonDocument::fromJson(sessionFile.readAll()).object()
        .value(QStringLiteral("documents")).toArray().toVariantList();
    QVERIFY(!session.isEmpty());
    QVERIFY(std::any_of(session.cbegin(), session.cend(), [](const QVariant &entry) {
        return entry.toMap().value(QStringLiteral("text")).toString()
            .contains(QStringLiteral("unsaved session text"));
    }));

    MainWindow restored;
    restored.restoreSessionDeferred();
    QTRY_VERIFY_WITH_TIMEOUT(restored.findChild<QTabWidget *>(
        QStringLiteral("secondaryEditorTabs")) != nullptr, 2000);
    bool restoredUnsavedText = false;
    for (QTabWidget *tabs : restored.findChildren<QTabWidget *>()) {
        for (int index = 0; index < tabs->count(); ++index) {
            auto *restoredEditor = qobject_cast<CodeEditor *>(tabs->widget(index));
            restoredUnsavedText = restoredUnsavedText || (restoredEditor
                && restoredEditor->toPlainText().contains(QStringLiteral("unsaved session text")));
        }
    }
    QVERIFY(restoredUnsavedText);
}

void EditorTests::findAndReplaceCurrentDocument()
{
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    editor->setPlainText(QStringLiteral("one two one"));
    editor->moveCursor(QTextCursor::Start);
    window.findChild<QAction *>(QStringLiteral("replaceAction"))->trigger();
    auto *popup = window.findChild<QWidget *>(QStringLiteral("findReplaceBar"));
    auto *replaceRow = window.findChild<QWidget *>(QStringLiteral("replaceText"))->parentWidget();
    QVERIFY(popup != nullptr);
    QVERIFY(!popup->isHidden());
    QVERIFY(!replaceRow->isHidden());
    QVERIFY(popup->geometry().right() <= window.editorTabs()->geometry().right());
    auto *find = window.findChild<QLineEdit *>(QStringLiteral("findText"));
    auto *replace = window.findChild<QLineEdit *>(QStringLiteral("replaceText"));
    QVERIFY(find != nullptr);
    QVERIFY(replace != nullptr);
    find->setText(QStringLiteral("one"));
    replace->setText(QStringLiteral("three"));
    window.findChild<QAction *>(QStringLiteral("findNextButton"))->trigger();
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("one"));
    window.findChild<QAction *>(QStringLiteral("replaceCurrentButton"))->trigger();
    window.findChild<QAction *>(QStringLiteral("replaceAllButton"))->trigger();
    QCOMPARE(editor->toPlainText(), QStringLiteral("three two three"));
    QTest::keyClick(find, Qt::Key_Escape);
    QVERIFY(popup->isHidden());
}

void EditorTests::closingLastFileShowsEmptyEditorState()
{
    ApplicationSettingsGuard applicationSettings;
    MainWindow window;
    auto *closeButton = qobject_cast<QToolButton *>(
        window.editorTabs()->tabBar()->tabButton(0, QTabBar::RightSide));
    QVERIFY(closeButton != nullptr);
    QTest::mouseClick(closeButton, Qt::LeftButton);
    QCOMPARE(window.editorTabs()->count(), 0);
    auto *empty = window.findChild<QWidget *>(QStringLiteral("editorEmptyState"));
    QVERIFY(empty != nullptr);
    QVERIFY(!empty->isHidden());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    window.openProject(directory.path());
    auto *closeFolder = window.findChild<QAction *>(QStringLiteral("closeProjectAction"));
    QVERIFY(closeFolder != nullptr);
    QCOMPARE(closeFolder->text(), QStringLiteral("Close Folder"));
    QVERIFY(closeFolder->icon().isNull());
    QVERIFY(closeFolder->isEnabled());
    closeFolder->trigger();
    QVERIFY(window.projectDirectory().isEmpty());
    QVERIFY(window.projectTree()->isHidden());
    QVERIFY(!closeFolder->isEnabled());
    QCOMPARE(window.editorTabs()->count(), 0);
}

void EditorTests::autoSaveWritesNamedFiles()
{
    ApplicationSettingsGuard applicationSettings;
    QSettings().setValue(QStringLiteral("editor/autoSave"), true);
    QSettings().setValue(QStringLiteral("editor/autoSaveDelayMs"), 250);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("autosave.txt"));
    QFile seed(path);
    QVERIFY(seed.open(QIODevice::WriteOnly));
    seed.write("before");
    seed.close();
    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    QTextCursor cursor = editor->textCursor();
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("after"));
    editor->setTextCursor(cursor);
    QVERIFY(editor->document()->isModified());
    QTRY_VERIFY_WITH_TIMEOUT(!editor->document()->isModified(), 3000);
    QFile saved(path);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(saved.readAll()).trimmed(), QStringLiteral("after"));
}

void EditorTests::restoresExtensionDockLayoutAfterDeferredLoad()
{
    ApplicationSettingsGuard applicationSettings;
    QSettings().clear();
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    {
        MainWindow original;
        original.show();
        original.openProject(directory.path());
        original.loadServicesNow();
        QVERIFY(original.showExtensionView(QStringLiteral("git.sourceControl")));
        auto *gitDock = original.findChild<QDockWidget *>(QStringLiteral("gitDock"));
        auto *outlineDock = original.findChild<QDockWidget *>(QStringLiteral("outlineDock"));
        QVERIFY(gitDock != nullptr);
        QVERIFY(outlineDock != nullptr);
        outlineDock->show();
        gitDock->show();
        original.addDockWidget(Qt::RightDockWidgetArea, gitDock);
        QCoreApplication::processEvents();
        original.tabifyDockWidget(outlineDock, gitDock);
        gitDock->raise();
        QCoreApplication::processEvents();
        QVERIFY(original.tabifiedDockWidgets(outlineDock).contains(gitDock));
        QVERIFY(original.close());
    }

    MainWindow restored;
    QVERIFY(restored.restoreWindowLayout());
    QVERIFY(restored.findChild<QDockWidget *>(QStringLiteral("gitDock")) == nullptr);
    restored.loadServicesNow();
    auto *gitDock = restored.findChild<QDockWidget *>(QStringLiteral("gitDock"));
    auto *outlineDock = restored.findChild<QDockWidget *>(QStringLiteral("outlineDock"));
    QVERIFY(gitDock != nullptr);
    QVERIFY(outlineDock != nullptr);
    QCOMPARE(restored.dockWidgetArea(gitDock), Qt::RightDockWidgetArea);
    QVERIFY(restored.tabifiedDockWidgets(outlineDock).contains(gitDock));
    QCOMPARE(gitDock->property("extensionViewId").toString(),
             QStringLiteral("git.sourceControl"));
    QSettings().clear();
}

void EditorTests::gitChangesViewGroupsRepositoryState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto git = [&directory](const QStringList &arguments) {
        QProcess process;
        process.setWorkingDirectory(directory.path());
        process.start(QStringLiteral("git"), arguments);
        return process.waitForFinished(5000) && process.exitCode() == 0;
    };
    if (!git({QStringLiteral("init")})) QSKIP("Git is unavailable");
    QVERIFY(git({QStringLiteral("config"), QStringLiteral("user.email"),
                 QStringLiteral("tests@nativestudio.local")}));
    QVERIFY(git({QStringLiteral("config"), QStringLiteral("user.name"),
                 QStringLiteral("Native Studio Tests")}));
    QFile tracked(directory.filePath(QStringLiteral("tracked.cpp")));
    QVERIFY(tracked.open(QIODevice::WriteOnly));
    tracked.write("int value = 1;\n");
    tracked.close();
    QVERIFY(git({QStringLiteral("add"), QStringLiteral("tracked.cpp")}));
    QVERIFY(git({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")}));
    QVERIFY(tracked.open(QIODevice::Append));
    tracked.write("int changed = 2;\n");
    tracked.close();
    QFile staged(directory.filePath(QStringLiteral("staged.py")));
    QVERIFY(staged.open(QIODevice::WriteOnly));
    staged.write("print('staged')\n");
    staged.close();
    QVERIFY(git({QStringLiteral("add"), QStringLiteral("staged.py")}));
    QFile untracked(directory.filePath(QStringLiteral("untracked.txt")));
    QVERIFY(untracked.open(QIODevice::WriteOnly));
    untracked.write("new\n");
    untracked.close();

    MainWindow window;
    window.openProject(directory.path());
    window.loadServicesNow();
    QVERIFY(window.showExtensionView(QStringLiteral("git.sourceControl")));
    auto *changes = window.findChild<QTreeWidget *>(QStringLiteral("gitChanges"));
    QVERIFY(changes != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(changes->topLevelItemCount(), 3, 5000);
    QStringList groups;
    QStringList files;
    for (int row = 0; row < changes->topLevelItemCount(); ++row) {
        QTreeWidgetItem *group = changes->topLevelItem(row);
        groups.push_back(group->text(0));
        for (int child = 0; child < group->childCount(); ++child)
            files.push_back(group->child(child)->text(0));
    }
    QVERIFY(std::any_of(groups.cbegin(), groups.cend(), [](const QString &group) {
        return group.startsWith(QStringLiteral("STAGED CHANGES"));
    }));
    QVERIFY(std::any_of(groups.cbegin(), groups.cend(), [](const QString &group) {
        return group.startsWith(QStringLiteral("CHANGES"));
    }));
    QVERIFY(std::any_of(groups.cbegin(), groups.cend(), [](const QString &group) {
        return group.startsWith(QStringLiteral("UNTRACKED"));
    }));
    QVERIFY(files.contains(QStringLiteral("staged.py")));
    QVERIFY(files.contains(QStringLiteral("tracked.cpp")));
    QVERIFY(files.contains(QStringLiteral("untracked.txt")));
    const QModelIndex trackedIndex = window.projectExplorer()->model()->index(
        directory.filePath(QStringLiteral("tracked.cpp")));
    QVERIFY(trackedIndex.isValid());
    QVERIFY(trackedIndex.data(Qt::ForegroundRole).isValid());
    QVERIFY(trackedIndex.data(Qt::ToolTipRole).toString().contains(
        QStringLiteral("Modified"), Qt::CaseInsensitive));
}

void EditorTests::gutterBreakpointsAndBracketMatching()
{
    CodeEditor editor;
    editor.resize(500, 300);
    editor.show();
    editor.setPlainText(QStringLiteral("one\ntwo(three)\nfour\n"));
    QSignalSpy changed(&editor, &CodeEditor::breakpointsChanged);
    editor.toggleBreakpoint(2);
    QCOMPARE(editor.breakpoints(), QList<int>{2});
    QCOMPARE(changed.count(), 1);

    // A breakpoint follows its line when text is inserted above it.
    QTextCursor top(editor.document());
    top.insertText(QStringLiteral("zero\n"));
    QCOMPARE(editor.breakpoints(), QList<int>{3});

    // Clicking the gutter toggles a breakpoint on that line.
    auto *gutter = editor.findChild<QWidget *>(QStringLiteral("lineNumberArea"));
    QVERIFY(gutter != nullptr);
    const QRect fourth = editor.cursorRect(
        QTextCursor(editor.document()->findBlockByNumber(3)));
    QTest::mouseClick(gutter, Qt::LeftButton, Qt::NoModifier, QPoint(6, fourth.center().y()));
    QCOMPARE(editor.breakpoints(), (QList<int>{3, 4}));
    editor.setBreakpoint(3, false);
    editor.setBreakpoint(4, false);
    QVERIFY(editor.breakpoints().isEmpty());

    editor.setExecutionLine(2);
    QCOMPARE(editor.executionLine(), 2);
    QCOMPARE(editor.textCursor().blockNumber(), 1);
    editor.setExecutionLine(0);
    QCOMPARE(editor.executionLine(), 0);

    // Matching brackets are highlighted next to the cursor.
    QTextCursor cursor(editor.document()->findBlockByNumber(2));
    cursor.setPosition(cursor.block().position() + 4);   // right after "two("
    editor.setTextCursor(cursor);
    int bracketMarks = 0;
    for (const auto &selection : editor.extraSelections())
        if (selection.cursor.selectedText().size() == 1
            && QString(QLatin1String("()")).contains(selection.cursor.selectedText()))
            ++bracketMarks;
    QCOMPARE(bracketMarks, 2);
}

void EditorTests::editorRemembersLineEndingAndEncoding()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("crlf.txt"));
    const QByteArray original = QByteArray("\xEF\xBB\xBF") + "alpha\r\nbeta\r\n";
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(original);
    }
    CodeEditor editor;
    QVERIFY(editor.loadFromFile(path));
    QCOMPARE(editor.lineEnding(), CodeEditor::LineEnding::CrLf);
    QCOMPARE(editor.textEncoding(), CodeEditor::TextEncoding::Utf8Bom);
    QVERIFY(!editor.toPlainText().contains(QLatin1Char('\r')));
    QVERIFY(editor.saveToFile());
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }
    editor.setLineEnding(CodeEditor::LineEnding::Lf);
    editor.setTextEncoding(CodeEditor::TextEncoding::Utf8);
    QVERIFY(editor.document()->isModified());
    QVERIFY(editor.saveToFile());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("alpha\nbeta\n"));

    editor.setIndentation(true, 2);
    QVERIFY(editor.insertSpaces());
    editor.setPlainText(QString());
    editor.setFocus();
    QTest::keyClick(&editor, Qt::Key_Tab);
    QCOMPARE(editor.toPlainText(), QStringLiteral("  "));
}

void EditorTests::commandPaletteSearchesMenuActions()
{
    MainWindow window;
    window.show();
    QStringList labels;
    bool filtered = false;
    QTimer::singleShot(150, &window, [&] {
        QDialog *palette = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets())
            if (widget->objectName() == QStringLiteral("commandPalette"))
                palette = qobject_cast<QDialog *>(widget);
        QVERIFY(palette != nullptr);
        auto *list = palette->findChild<QListWidget *>(QStringLiteral("commandPaletteList"));
        auto *input = palette->findChild<QLineEdit *>(QStringLiteral("commandPaletteInput"));
        for (int row = 0; row < list->count(); ++row) labels << list->item(row)->text();
        input->setText(QStringLiteral("reset lay"));
        filtered = list->count() >= 1
            && list->item(0)->text().contains(QStringLiteral("Reset Layout"));
        palette->reject();
    });
    window.findChild<QAction *>(QStringLiteral("commandPaletteAction"))->trigger();
    QVERIFY(labels.size() > 15);
    QVERIFY(std::any_of(labels.cbegin(), labels.cend(), [](const QString &label) {
        return label.contains(QStringLiteral("Open Folder"));
    }));
    QVERIFY(filtered);
}

void EditorTests::cppBuildReportsProblemsThenRuns()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("hello.cpp"));
    const auto write = [&path](const QByteArray &text) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
    };
    write("#include <cstdio>\nint main()\n{\n    int unused = ;\n    return 0;\n}\n");

    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    auto *builder = window.languageManager()->buildProvider(path);
    QVERIFY(builder != nullptr);
    if (!builder->buildConfiguration(path).isValid()) QSKIP("No C++ compiler is installed");
    auto *build = window.findChild<QAction *>(QStringLiteral("buildCurrentFileAction"));
    QVERIFY(build != nullptr);
    QVERIFY(build->isEnabled());
    auto *output = window.findChild<QPlainTextEdit *>(QStringLiteral("buildOutput"));
    auto *problems = window.findChild<QTreeWidget *>(QStringLiteral("problemsTree"));
    QVERIFY(output != nullptr);
    QVERIFY(problems != nullptr);

    build->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(output->toPlainText().contains(QStringLiteral("Build failed")), 60000);
    bool foundBuildError = false;
    for (int top = 0; top < problems->topLevelItemCount(); ++top) {
        const auto *group = problems->topLevelItem(top);
        if (group->text(0) != QStringLiteral("Build")) continue;
        for (int child = 0; child < group->childCount(); ++child)
            if (group->child(child)->text(0) == QStringLiteral("Error")
                && group->child(child)->data(1, Qt::UserRole).toInt() == 3)
                foundBuildError = true;
    }
    QVERIFY2(foundBuildError, qPrintable(output->toPlainText()));

    write("#include <cstdio>\nint main()\n{\n    std::puts(\"built\");\n    return 0;\n}\n");
    window.findChild<QAction *>(QStringLiteral("saveFileAction"));
    // Reload the changed file into the editor so the build picks it up.
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QVERIFY(editor != nullptr);
    QVERIFY(editor->loadFromFile(path));
    output->clear();
    build->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(output->toPlainText().contains(QStringLiteral("Build succeeded")), 60000);
    const auto run = builder->runBuiltConfiguration(path);
    QVERIFY(QFileInfo::exists(run.program));
}

void EditorTests::cppSymbolsIncludeMacrosAndScopedEnums()
{
    LanguageManager manager;
    manager.loadDefaultPlugins();
    const auto symbols = manager.documentSymbols(QStringLiteral("x.cpp"), QStringLiteral(
        "#define MAX_ITEMS 8\n"
        "enum class Color { Red };\n"
        "template <typename T> struct Box { };\n"
        "using Id = int;\n"
        "int Box::size() const { return 0; }\n"));
    QStringList names;
    for (const auto &symbol : symbols) names << symbol.kind + QLatin1Char(':') + symbol.name;
    QVERIFY2(names.contains(QStringLiteral("macro:MAX_ITEMS")), qPrintable(names.join(QLatin1Char(','))));
    QVERIFY2(names.contains(QStringLiteral("enum_class:Color")), qPrintable(names.join(QLatin1Char(','))));
    QVERIFY(names.contains(QStringLiteral("struct:Box")));
    QVERIFY(names.contains(QStringLiteral("alias:Id")));
    QVERIFY(names.contains(QStringLiteral("function:Box::size")));
}

void EditorTests::hostBreakpointApiAndGoToDefinition()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("defs.py"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x = 1\n\ndef target():\n    return 2\n\ntarget()\n");
    }
    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    QSignalSpy spy(&window, &MainWindow::breakpointsChanged);
    QVERIFY(window.breakpointsForFile(path).isEmpty());
    QVERIFY(window.setBreakpointForFile(path, 4, true));
    QCOMPARE(window.breakpointsForFile(path), QList<int>{4});
    QCOMPARE(spy.count(), 1);
    QVERIFY(window.setExecutionLineForFile(path, 4));
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    QCOMPARE(editor->executionLine(), 4);
    QVERIFY(window.setExecutionLineForFile(path, 0));
    QCOMPARE(editor->executionLine(), 0);
    QVERIFY(!window.setBreakpointForFile(directory.filePath(QStringLiteral("other.py")), 1, true));

    QTextCursor cursor(editor->document()->findBlockByNumber(5));
    editor->setTextCursor(cursor);
    emit editor->definitionRequested(QStringLiteral("target"));
    QCOMPARE(qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget())
                 ->textCursor().blockNumber(), 2);
}

void EditorTests::resetLayoutRestoresDefaultDocks()
{
    MainWindow window;
    window.show();
    auto *terminal = window.findChild<QDockWidget *>(QStringLiteral("terminalDock"));
    QVERIFY(terminal != nullptr);
    window.removeDockWidget(terminal);
    window.addDockWidget(Qt::LeftDockWidgetArea, terminal);
    terminal->show();
    QCOMPARE(window.dockWidgetArea(terminal), Qt::LeftDockWidgetArea);
    window.findChild<QAction *>(QStringLiteral("resetLayoutAction"))->trigger();
    QCOMPARE(window.dockWidgetArea(terminal), Qt::BottomDockWidgetArea);
    QVERIFY(terminal->isVisible());
}

void EditorTests::statusBarShowsClickableFileFormat()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("format.cpp"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("int main() {}\n");
    }
    MainWindow window;
    window.show();
    window.loadServicesNow();
    window.openFile(path);
    for (const char *name : {"statusIndentation", "statusEncoding", "statusLineEnding", "statusLanguage"}) {
        auto *button = window.findChild<QToolButton *>(QString::fromLatin1(name));
        QVERIFY2(button != nullptr, name);
        QVERIFY2(!button->isHidden(), name);
    }
    QCOMPARE(window.findChild<QToolButton *>(QStringLiteral("statusEncoding"))->text(),
             QStringLiteral("UTF-8"));
    QCOMPARE(window.findChild<QToolButton *>(QStringLiteral("statusLineEnding"))->text(),
             QStringLiteral("LF"));
    QCOMPARE(window.findChild<QToolButton *>(QStringLiteral("statusLanguage"))->text(),
             QStringLiteral("C++"));
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    editor->setLineEnding(CodeEditor::LineEnding::CrLf);
    QCOMPARE(window.findChild<QToolButton *>(QStringLiteral("statusLineEnding"))->text(),
             QStringLiteral("CRLF"));
    editor->setIndentation(true, 2);
    QCOMPARE(window.findChild<QToolButton *>(QStringLiteral("statusIndentation"))->text(),
             QStringLiteral("Spaces: 2"));
}

void EditorTests::releaseCatalogSelectsStreamsAndVerifiesChecksums()
{
    QCOMPARE(ReleaseCatalog::withoutBom(QByteArray("\xEF\xBB\xBF{}")), QByteArray("{}"));
    QCOMPARE(ReleaseCatalog::withoutBom(QByteArray("{}")), QByteArray("{}"));
    const auto release = [](const QString &tag, bool prerelease, const QString &asset) {
        return QJsonObject{{QStringLiteral("tag_name"), tag},
                           {QStringLiteral("prerelease"), prerelease},
                           {QStringLiteral("assets"), QJsonArray{QJsonObject{
                               {QStringLiteral("name"), asset},
                               {QStringLiteral("browser_download_url"),
                                QStringLiteral("https://example.test/") + asset}}}}};
    };
    const QJsonArray releases{release(QStringLiteral("v0.24.0"), false, QStringLiteral("app.zip")),
        release(QStringLiteral("plugins-v3"), true, QStringLiteral("beta.dll")),
        release(QStringLiteral("extensions-v2"), false, QStringLiteral("ext.dll")),
        release(QStringLiteral("plugins-v2"), false, QStringLiteral("lang.dll")),
        release(QStringLiteral("plugins-v1"), false, QStringLiteral("old.dll"))};
    const auto plugins = ReleaseCatalog::selectRelease(releases, QStringLiteral("plugins-v"));
    QCOMPARE(plugins.tag, QStringLiteral("plugins-v2"));   // newest stable, skips the prerelease
    QVERIFY(plugins.assetUrls.contains(QStringLiteral("lang.dll")));
    QCOMPARE(ReleaseCatalog::selectRelease(releases, QStringLiteral("extensions-v")).tag,
             QStringLiteral("extensions-v2"));
    QVERIFY(!ReleaseCatalog::selectRelease(releases, QStringLiteral("nothing-v")).isValid());

    const QByteArray payload("binary");
    const QString good = QString::fromLatin1(
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
    QVERIFY(ReleaseCatalog::sha256Matches(payload, good));
    QVERIFY(ReleaseCatalog::sha256Matches(payload, good.toUpper()));
    QVERIFY(!ReleaseCatalog::sha256Matches(payload + "x", good));

    const QString platform = ReleaseCatalog::platformKey();
    const auto binaries = [&](const QString &file, const QString &sha) {
        return QJsonObject{{platform, QJsonObject{{QStringLiteral("file"), file},
                                                  {QStringLiteral("sha256"), sha}}}};
    };
    const auto ok = ReleaseCatalog::platformAsset(binaries(QStringLiteral("lang.dll"), good), plugins);
    QVERIFY(ok.isValid());
    QCOMPARE(ok.url, QStringLiteral("https://example.test/lang.dll"));
    // A missing checksum, a path in the file name, or a file absent from the release is rejected.
    QVERIFY(!ReleaseCatalog::platformAsset(binaries(QStringLiteral("lang.dll"), {}), plugins).isValid());
    QVERIFY(!ReleaseCatalog::platformAsset(binaries(QStringLiteral("../lang.dll"), good), plugins).isValid());
    QVERIFY(!ReleaseCatalog::platformAsset(binaries(QStringLiteral("missing.dll"), good), plugins).isValid());
}

void EditorTests::editorFoldsRegions()
{
    CodeEditor editor;
    editor.setPlainText(QStringLiteral(
        "def outer():\n    a = 1\n    def inner():\n        b = 2\n        c = 3\n    return a\nafter = 1\n"));
    const auto visible = [&editor](int line) {
        return editor.document()->findBlockByNumber(line - 1).isVisible();
    };
    editor.toggleFoldAtLine(3);                       // fold inner()
    QVERIFY(editor.isFolded(3));
    QVERIFY(!visible(4) && !visible(5) && visible(6));
    editor.toggleFoldAtLine(1);                       // fold outer() around it
    QVERIFY(!visible(2) && !visible(6) && visible(7));
    editor.toggleFoldAtLine(1);                       // unfold outer(): inner() stays folded
    QVERIFY(visible(2) && visible(6) && !visible(4));
    editor.unfoldAll();
    QVERIFY(visible(4) && !editor.isFolded(3));
    editor.foldAll();
    QVERIFY(editor.isFolded(1) && !visible(2) && visible(7));

    // Editing inside a folded region expands it again.
    QTextCursor edit(editor.document()->findBlockByNumber(1));
    edit.insertText(QStringLiteral("x"));
    QVERIFY(!editor.isFolded(1));
    QVERIFY(visible(2));
}

void EditorTests::editorLineOperations()
{
    CodeEditor editor;
    editor.setCommentSyntaxProvider([] { return CommentSyntax{QStringLiteral("//"), {}, {}}; });
    editor.setPlainText(QStringLiteral("one\ntwo\nthree\nfour"));
    const auto lines = [&editor] { return editor.toPlainText().split(QLatin1Char('\n')); };
    const auto cursorOn = [&editor](int line) {
        editor.setTextCursor(QTextCursor(editor.document()->findBlockByNumber(line - 1)));
    };

    cursorOn(2);
    editor.moveLines(-1);
    QCOMPARE(lines(), (QStringList{"two", "one", "three", "four"}));
    QCOMPARE(editor.textCursor().blockNumber(), 0);
    editor.moveLines(1);
    QCOMPARE(lines(), (QStringList{"one", "two", "three", "four"}));
    cursorOn(4);
    editor.moveLines(1);                               // already last: no change
    QCOMPARE(lines(), (QStringList{"one", "two", "three", "four"}));

    cursorOn(1);
    editor.duplicateLines();
    QCOMPARE(lines(), (QStringList{"one", "one", "two", "three", "four"}));
    cursorOn(1);
    editor.deleteLines();
    QCOMPARE(lines(), (QStringList{"one", "two", "three", "four"}));
    cursorOn(4);
    editor.deleteLines();
    QCOMPARE(lines(), (QStringList{"one", "two", "three"}));

    // Comment / uncomment a multi-line selection.
    QTextCursor selection(editor.document());
    selection.setPosition(0);
    selection.setPosition(editor.toPlainText().size() - 2, QTextCursor::KeepAnchor);
    editor.setTextCursor(selection);
    editor.toggleComment();
    QCOMPARE(lines(), (QStringList{"// one", "// two", "// three"}));
    editor.toggleComment();
    QCOMPARE(lines(), (QStringList{"one", "two", "three"}));

    // Tab indents a multi-line selection, Shift+Tab outdents it.
    editor.setIndentation(true, 4);
    selection.setPosition(0);
    selection.setPosition(editor.toPlainText().size(), QTextCursor::KeepAnchor);
    editor.setTextCursor(selection);
    editor.indentSelection();
    QCOMPARE(lines(), (QStringList{"    one", "    two", "    three"}));
    editor.outdentSelection();
    QCOMPARE(lines(), (QStringList{"one", "two", "three"}));
}

void EditorTests::textReplaceHonoursOptions()
{
    SearchOptions options;
    options.text = QStringLiteral("count");
    int n = 0;
    // Whole word + case sensitive.
    options.wholeWord = true;
    options.caseSensitive = true;
    QCOMPARE(TextReplace::apply(QStringLiteral("count counter Count count_x count"),
                                options.toRegex(), QStringLiteral("total"), -1, &n),
             QStringLiteral("total counter Count count_x total"));
    QCOMPARE(n, 2);
    // Case-insensitive plain text treats regex characters literally.
    SearchOptions literal;
    literal.text = QStringLiteral("a.b");
    QCOMPARE(TextReplace::apply(QStringLiteral("a.b axb A.B"), literal.toRegex(),
                                QStringLiteral("x\\1"), -1, &n, true),
             QStringLiteral("x\\1 axb x\\1"));
    QCOMPARE(n, 2);
    // Regex with capture groups, limited to one line.
    SearchOptions regex;
    regex.text = QStringLiteral("(\\w+)=(\\d+)");
    regex.regex = true;
    QCOMPARE(TextReplace::apply(QStringLiteral("a=1\nb=2\nc=3"), regex.toRegex(),
                                QStringLiteral("\\2=\\1"), 1, &n),
             QStringLiteral("a=1\n2=b\nc=3"));
    QCOMPARE(n, 1);
    QString error;
    SearchOptions broken;
    broken.text = QStringLiteral("(");
    broken.regex = true;
    QVERIFY(!broken.toRegex(&error).isValid());
    QVERIFY(!error.isEmpty());

    // Files keep their BOM and CRLF line endings.
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("f.txt"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("\xEF\xBB\xBFone two\r\ntwo three\r\n");
    }
    SearchOptions two;
    two.text = QStringLiteral("two");
    QCOMPARE(TextReplace::replaceInFile(path, two.toRegex(), QStringLiteral("2"), -1), 2);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("\xEF\xBB\xBFone 2\r\n2 three\r\n"));
}

void EditorTests::projectSearchGroupsByFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto write = [&directory](const QString &name, const QByteArray &bytes) {
        QFile file(directory.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    };
    write(QStringLiteral("a.txt"), "alpha beta\nBeta again\n");
    write(QStringLiteral("b.txt"), "nothing\nbeta\n");
    ProjectSearchWidget widget;
    widget.setRootPath(directory.path());
    auto *text = widget.findChild<QLineEdit *>(QStringLiteral("projectSearchText"));
    auto *results = widget.findChild<QTreeWidget *>(QStringLiteral("projectSearchResults"));
    auto *summary = widget.findChild<QLabel *>(QStringLiteral("projectSearchSummary"));
    QVERIFY(text && results && summary);
    const auto search = [&](const QString &query) {
        text->setText(query);
        emit text->returnPressed();
        QTRY_VERIFY_WITH_TIMEOUT(summary->text() != QStringLiteral("Searching…"), 3000);
    };
    search(QStringLiteral("beta"));
    QCOMPARE(results->topLevelItemCount(), 2);                       // grouped by file
    QCOMPARE(results->topLevelItem(0)->childCount() + results->topLevelItem(1)->childCount(), 3);
    widget.findChild<QToolButton *>(QStringLiteral("searchMatchCase"))->setChecked(true);
    QTRY_VERIFY_WITH_TIMEOUT(summary->text() != QStringLiteral("Searching…"), 3000);
    QCOMPARE(results->topLevelItem(0)->childCount() + results->topLevelItem(1)->childCount(), 2);
    widget.findChild<QToolButton *>(QStringLiteral("searchRegex"))->setChecked(true);
    search(QStringLiteral("("));
    QVERIFY(summary->text().contains(QStringLiteral("Invalid")));
    QCOMPARE(results->topLevelItemCount(), 0);
}

void EditorTests::breadcrumbsShowPathAndSymbols()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("crumbs.py"));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("class Greeter:\n    def hello(self):\n        return 1\n\nx = 2\n");
    }
    MainWindow window;
    window.loadServicesNow();
    window.openFile(path);
    auto *editor = qobject_cast<CodeEditor *>(window.editorTabs()->currentWidget());
    auto *label = window.findChild<QLabel *>(QStringLiteral("breadcrumbLabel"));
    QVERIFY(editor && label);
    editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(2)));
    QVERIFY(label->text().contains(QStringLiteral("crumbs.py")));
    QVERIFY(label->text().contains(QStringLiteral("Greeter")));
    QVERIFY(label->text().contains(QStringLiteral("hello")));
    editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(4)));   // x = 2, outside
    QVERIFY(!label->text().contains(QStringLiteral("hello")));
    QVERIFY(!label->text().contains(QStringLiteral("Greeter")));
}

void EditorTests::webLanguagePluginsProvideSupport()
{
    LanguageManager manager;
    manager.loadDefaultPlugins();
    for (const char *file : {"a.json", "a.html", "a.css", "a.js", "a.md"})
        QVERIFY2(!manager.languageForFile(QString::fromLatin1(file)).isEmpty(), file);
    QCOMPARE(manager.languageForFile(QStringLiteral("x.JSON")), QStringLiteral("JSON"));
    QCOMPARE(manager.languageForFile(QStringLiteral("x.md")), QStringLiteral("Markdown"));

    // JSON: syntax errors are located, comments are tolerated, keys are listed.
    QVERIFY(manager.diagnostics(QStringLiteral("a.json"), QStringLiteral("{\"a\": 1, // note\n \"b\": [1, 2]}")).isEmpty());
    const auto bad = manager.diagnostics(QStringLiteral("a.json"), QStringLiteral("{\n  \"a\": 1,\n  \"b\": ]\n}"));
    QCOMPARE(bad.size(), 1);
    QCOMPARE(bad.first().line, 2);
    const auto keys = manager.documentSymbols(QStringLiteral("a.json"),
        QStringLiteral("{\n  \"name\": \"x\",\n  \"deps\": {\n    \"a\": 1\n  }\n}"));
    QStringList keyNames;
    for (const auto &key : keys) keyNames << key.name;
    QVERIFY2(keyNames.contains(QStringLiteral("name")) && keyNames.contains(QStringLiteral("deps")),
             qPrintable(keyNames.join(QLatin1Char(','))));

    // JavaScript: functions, classes and methods; unbalanced brackets are flagged.
    const auto jsSymbols = manager.documentSymbols(QStringLiteral("a.js"), QStringLiteral(
        "function top() {}\nconst arrow = (x) => x;\nclass Widget {\n  render() {\n    if (1) {}\n  }\n}\n"));
    QStringList js;
    for (const auto &symbol : jsSymbols) js << symbol.kind + QLatin1Char(':') + symbol.name;
    QVERIFY2(js == (QStringList{"function:top", "function:arrow", "class:Widget", "method:render"}),
             qPrintable(js.join(QLatin1Char(','))));
    QVERIFY(manager.diagnostics(QStringLiteral("a.js"), QStringLiteral("const s = \"}\"; // (\nf(1);\n")).isEmpty());
    QCOMPARE(manager.diagnostics(QStringLiteral("a.js"), QStringLiteral("function f() {\n  g(1;\n}\n")).size(), 2);
    QCOMPARE(manager.indentationDeltaAfterLine(QStringLiteral("a.js"), QStringLiteral("if (x) {")), 1);
    QCOMPARE(manager.commentSyntax(QStringLiteral("a.js")).line, QStringLiteral("//"));

    // CSS: rule outline and brace balance.
    const auto css = manager.documentSymbols(QStringLiteral("a.css"),
        QStringLiteral(".card { color: red; }\n@media (max-width: 600px) {\n  .card { margin: 0; }\n}\n"));
    QCOMPARE(css.size(), 3);
    QCOMPARE(css.at(2).depth, 1);
    QVERIFY(!manager.diagnostics(QStringLiteral("a.css"), QStringLiteral(".a { color: red;\n")).isEmpty());
    QVERIFY(manager.commentSyntax(QStringLiteral("a.css")).line.isEmpty());
    QCOMPARE(manager.commentSyntax(QStringLiteral("a.css")).blockStart, QStringLiteral("/*"));

    // HTML: heading/id outline, unclosed tags, void elements are fine.
    const auto html = manager.documentSymbols(QStringLiteral("a.html"),
        QStringLiteral("<body>\n  <h1>Title</h1>\n  <div id=\"app\">\n    <h2>Sub</h2>\n  </div>\n</body>\n"));
    QStringList htmlNames;
    for (const auto &symbol : html) htmlNames << symbol.name;
    QCOMPARE(htmlNames, (QStringList{"Title", "#app", "Sub"}));
    QVERIFY(manager.diagnostics(QStringLiteral("a.html"),
        QStringLiteral("<div><img src=\"x\"><br><p>hi</p></div>")).isEmpty());
    const auto unclosed = manager.diagnostics(QStringLiteral("a.html"), QStringLiteral("<div><span>x</div>"));
    QCOMPARE(unclosed.size(), 1);
    QVERIFY(unclosed.first().message.contains(QStringLiteral("span")));
    QCOMPARE(manager.indentationDeltaAfterLine(QStringLiteral("a.html"), QStringLiteral("<ul class=\"x\">")), 1);
    QCOMPARE(manager.indentationDeltaAfterLine(QStringLiteral("a.html"), QStringLiteral("<br>")), 0);

    // Markdown: headings (skipping fenced code) with nesting depth.
    const auto md = manager.documentSymbols(QStringLiteral("a.md"),
        QStringLiteral("# Top\n```\n# not a heading\n```\n## Child\n"));
    QCOMPARE(md.size(), 2);
    QCOMPARE(md.at(1).depth, 1);
    QCOMPARE(manager.commentSyntax(QStringLiteral("a.md")).blockStart, QStringLiteral("<!--"));

    // Highlighters attach and survive multiline state (block comment / template literal / fence).
    QTextDocument document;
    document.setPlainText(QStringLiteral("/* a\nb */ let x = `t\nu`;"));
    auto *highlighter = manager.createHighlighter(QStringLiteral("a.js"), &document);
    QVERIFY(highlighter != nullptr);
    highlighter->rehighlight();
    QCOMPARE(document.findBlockByNumber(0).userState(), 1);
    QCOMPARE(document.findBlockByNumber(1).userState(), 2);
    QCOMPARE(document.findBlockByNumber(2).userState(), 0);
}

namespace {
struct FakeHost
{
    QString path;
    QString text;
    NsViewSpec registeredView{};
    QByteArray viewId;
    QByteArray commandId;
    int shown = 0;
};
FakeHost *fakeHost = nullptr;

size_t fakeString(const QString &value, char *buffer, size_t capacity)
{
    const QByteArray bytes = value.toUtf8();
    if (buffer && capacity >= size_t(bytes.size())) memcpy(buffer, bytes.constData(), size_t(bytes.size()));
    return size_t(bytes.size());
}
}

void EditorTests::markdownPreviewExtensionRendersActiveDocument()
{
    QLibrary library(QStringLiteral(QT_TESTCASE_BUILDDIR "/extensions/store/native_markdown_preview"));
    QVERIFY2(library.load(), qPrintable(library.errorString()));
    const auto entry = reinterpret_cast<NsExtensionEntryFunction>(library.resolve("ns_extension_entry"));
    QVERIFY(entry != nullptr);
    const NsExtensionDescriptor *descriptor = entry();
    QCOMPARE(QString::fromUtf8(descriptor->id.data, qsizetype(descriptor->id.size)),
             QStringLiteral("dev.nativestudio.markdown_preview"));

    FakeHost host;
    host.path = QStringLiteral("C:/proj/readme.md");
    host.text = QStringLiteral("# Heading\n\nSome **bold** text\n\n- [x] done\n");
    fakeHost = &host;
    NsHostApi api{};
    api.struct_size = sizeof(NsHostApi);
    api.abi_version = NS_EXTENSION_ABI_VERSION;
    api.register_command = [](void *, NsExtensionHandle, const NsCommandSpec *command) -> int32_t {
        fakeHost->commandId = QByteArray(command->id.data, qsizetype(command->id.size));
        return 1;
    };
    api.register_view = [](void *, NsExtensionHandle, const NsViewSpec *view) -> int32_t {
        fakeHost->registeredView = *view;
        fakeHost->viewId = QByteArray(view->id.data, qsizetype(view->id.size));
        return 1;
    };
    api.show_view = [](void *, NsStringView) -> int32_t { ++fakeHost->shown; return 1; };
    api.show_message = [](void *, NsStringView, uint32_t) {};
    api.get_active_document_text = [](void *, char *buffer, size_t capacity) -> size_t {
        return fakeString(fakeHost->text, buffer, capacity);
    };
    api.get_active_document_path = [](void *, char *buffer, size_t capacity) -> size_t {
        return fakeString(fakeHost->path, buffer, capacity);
    };
    QCOMPARE(descriptor->activate(descriptor->extension_context, &api, nullptr), 0);
    QCOMPARE(host.viewId, QByteArray("markdown.preview"));
    QCOMPARE(host.commandId, QByteArray("dev.nativestudio.markdown_preview.open"));

    QWidget parent;
    parent.show();
    auto *created = static_cast<QWidget *>(host.registeredView.create(
        host.registeredView.user_data, &parent, NsStringView{}));
    QVERIFY(created != nullptr);
    auto *browser = created->findChild<QTextBrowser *>(QStringLiteral("markdownPreviewBrowser"));
    QVERIFY(browser != nullptr);
    QVERIFY(browser->toPlainText().contains(QStringLiteral("Heading")));
    QVERIFY(browser->toPlainText().contains(QStringLiteral("bold")));
    QVERIFY(!browser->toPlainText().contains(QStringLiteral("**")));

    // Non-Markdown files leave the last preview alone.
    host.path = QStringLiteral("C:/proj/main.cpp");
    host.text = QStringLiteral("int main() {}");
    created->show();
    QTest::qWait(500);
    QVERIFY(browser->toPlainText().contains(QStringLiteral("Heading")));
    // Edits to a Markdown file are picked up by the timer.
    host.path = QStringLiteral("C:/proj/readme.md");
    host.text = QStringLiteral("# Renamed\n");
    QTRY_VERIFY_WITH_TIMEOUT(browser->toPlainText().contains(QStringLiteral("Renamed")), 2000);
    QVERIFY(!browser->toPlainText().contains(QStringLiteral("Heading")));

    delete created;
    descriptor->deactivate(descriptor->extension_context);
    fakeHost = nullptr;
}

void EditorTests::gdbMiParserDecodesRecords()
{
    using Kind = GdbMi::Record::Kind;
    auto record = GdbMi::parseLine(QStringLiteral(
        "12*stopped,reason=\"breakpoint-hit\",frame={addr=\"0x1\",func=\"square\",args=[{name=\"v\",value=\"7\"}],"
        "file=\"a.cpp\",fullname=\"C:/p/a.cpp\",line=\"3\"},thread-id=\"1\""));
    QCOMPARE(record.kind, Kind::Exec);
    QCOMPARE(record.token, 12);
    QCOMPARE(record.klass, QStringLiteral("stopped"));
    QCOMPARE(GdbMi::lookup(record.results, QStringLiteral("frame.func")).toString(), QStringLiteral("square"));
    QCOMPARE(GdbMi::lookup(record.results, QStringLiteral("frame.line")).toInt(), 3);
    const QVariantList args = GdbMi::lookup(record.results, QStringLiteral("frame.args")).toList();
    QCOMPARE(args.size(), 1);
    QCOMPARE(args.first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("v"));

    // Lists of repeated results become a list of single-entry maps.
    record = GdbMi::parseLine(QStringLiteral(
        "3^done,stack=[frame={level=\"0\",func=\"f\"},frame={level=\"1\",func=\"main\"}]"));
    QCOMPARE(record.kind, Kind::Result);
    const QVariantList frames = record.results.value(QStringLiteral("stack")).toList();
    QCOMPARE(frames.size(), 2);
    QCOMPARE(frames.at(1).toMap().value(QStringLiteral("frame")).toMap().value(QStringLiteral("func")).toString(),
             QStringLiteral("main"));

    record = GdbMi::parseLine(QStringLiteral("7^error,msg=\"No symbol \\\"zz\\\" in current context.\""));
    QCOMPARE(record.klass, QStringLiteral("error"));
    QCOMPARE(record.results.value(QStringLiteral("msg")).toString(),
             QStringLiteral("No symbol \"zz\" in current context."));

    // Streams decode escapes, including octal UTF-8 bytes.
    record = GdbMi::parseLine(QStringLiteral("@\"caf\\303\\251\\n\""));
    QCOMPARE(record.kind, Kind::Target);
    QCOMPARE(record.text, QStringLiteral("caf\u00e9\n"));
    QCOMPARE(GdbMi::parseLine(QStringLiteral("~\"hello\\n\"")).kind, Kind::Console);
    QCOMPARE(GdbMi::parseLine(QStringLiteral("(gdb) ")).kind, Kind::Prompt);

    // Program output that merely starts with digits is not mistaken for a record.
    record = GdbMi::parseLine(QStringLiteral("49"));
    QCOMPARE(record.kind, Kind::Other);
    QCOMPARE(record.text, QStringLiteral("49"));
    record = GdbMi::parseLine(QStringLiteral("3 apples"));
    QCOMPARE(record.kind, Kind::Other);
    QCOMPARE(record.token, -1);
}

namespace {
struct DebugHost
{
    QString path;
    QList<int> breakpoints;
    QList<QPair<QString, int>> executionLines;
    NsViewSpec view{};
    NsEventCallback breakpointCallback = nullptr;
    void *breakpointUserData = nullptr;
};
DebugHost *debugHost = nullptr;
}

void EditorTests::cppDebuggerDrivesGdbEndToEnd()
{
    const QStringList searchDirectories{QStringLiteral("C:/msys64/ucrt64/bin"), QStringLiteral("C:/msys64/mingw64/bin")};
    const auto find = [&](const QString &name) {
        QString found = QStandardPaths::findExecutable(name);
        for (const QString &directory : searchDirectories)
            if (found.isEmpty() && QFileInfo::exists(directory + QLatin1Char('/') + name + QStringLiteral(".exe")))
                found = directory + QLatin1Char('/') + name + QStringLiteral(".exe");
        return found;
    };
    if (find(QStringLiteral("g++")).isEmpty() || find(QStringLiteral("gdb")).isEmpty())
        QSKIP("g++ and gdb are required for this test");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString source = directory.filePath(QStringLiteral("dbg target.cpp"));   // a space in the path on purpose
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#include <cstdio>\n"            // 1
                   "int square(int v) {\n"           // 2
                   "    int result = v * v;\n"       // 3
                   "    return result;\n"            // 4
                   "}\n"                             // 5
                   "int main() {\n"                  // 6
                   "    int x = 7;\n"                // 7
                   "    int y = square(x);\n"        // 8
                   "    std::printf(\"%d\\n\", y);\n"// 9
                   "    return 0;\n"                 // 10
                   "}\n");
    }

    QLibrary library(QStringLiteral(QT_TESTCASE_BUILDDIR "/extensions/store/native_cpp_debugger"));
    QVERIFY2(library.load(), qPrintable(library.errorString()));
    const auto entry = reinterpret_cast<NsExtensionEntryFunction>(library.resolve("ns_extension_entry"));
    QVERIFY(entry != nullptr);
    const NsExtensionDescriptor *descriptor = entry();

    DebugHost host;
    host.path = QDir::fromNativeSeparators(source);
    host.breakpoints = {3};
    debugHost = &host;
    NsHostApi api{};
    api.struct_size = sizeof(NsHostApi);
    api.abi_version = NS_EXTENSION_ABI_VERSION;
    api.register_command = [](void *, NsExtensionHandle, const NsCommandSpec *) -> int32_t { return 1; };
    api.register_view = [](void *, NsExtensionHandle, const NsViewSpec *view) -> int32_t {
        debugHost->view = *view;
        return 1;
    };
    api.register_settings_page = [](void *, NsExtensionHandle, const NsSettingsPageSpec *) -> int32_t { return 1; };
    api.get_extension_setting = [](void *, NsExtensionHandle, NsStringView, char *, size_t) -> size_t { return 0; };
    api.register_event_listener = [](void *, NsExtensionHandle, uint32_t type, NsEventCallback callback,
                                     void *userData) -> int32_t {
        if (type == NS_EVENT_BREAKPOINTS_CHANGED) {
            debugHost->breakpointCallback = callback;
            debugHost->breakpointUserData = userData;
        }
        return 1;
    };
    api.show_view = [](void *, NsStringView) -> int32_t { return 1; };
    api.show_message = [](void *, NsStringView, uint32_t) {};
    api.reveal_file_line = [](void *, NsStringView, uint32_t) -> int32_t { return 1; };
    api.get_active_document_path = [](void *, char *buffer, size_t capacity) -> size_t {
        return fakeString(debugHost->path, buffer, capacity);
    };
    api.get_breakpoints = [](void *, NsStringView, uint32_t *lines, size_t capacity) -> size_t {
        const size_t count = size_t(debugHost->breakpoints.size());
        for (size_t index = 0; lines && index < qMin(count, capacity); ++index)
            lines[index] = uint32_t(debugHost->breakpoints.at(qsizetype(index)));
        return count;
    };
    api.set_breakpoint = [](void *, NsStringView, uint32_t, uint32_t) -> int32_t { return 1; };
    api.set_execution_line = [](void *, NsStringView path, uint32_t line) -> int32_t {
        debugHost->executionLines.push_back({QString::fromUtf8(path.data, qsizetype(path.size)), int(line)});
        return 1;
    };
    QCOMPARE(descriptor->activate(descriptor->extension_context, &api, nullptr), 0);
    QVERIFY(host.breakpointCallback != nullptr);

    QWidget parent;
    parent.show();
    auto *view = static_cast<QWidget *>(host.view.create(host.view.user_data, &parent, NsStringView{}));
    QVERIFY(view != nullptr);
    const auto button = [view](const char *name) {
        return view->findChild<QToolButton *>(QString::fromLatin1(name));
    };
    auto *status = view->findChild<QLabel *>(QStringLiteral("cppDebuggerStatus"));
    auto *variables = view->findChild<QTreeWidget *>(QStringLiteral("cppDebuggerVariables"));
    auto *stack = view->findChild<QTreeWidget *>(QStringLiteral("cppDebuggerStack"));
    auto *output = view->findChild<QPlainTextEdit *>(QStringLiteral("cppDebuggerOutput"));
    QVERIFY(status && variables && stack && output && button("cppDebuggerStart"));
    QVERIFY(button("cppDebuggerStart")->isEnabled());
    QVERIFY(!button("cppDebuggerContinue")->isEnabled());

    const auto lastLine = [&host] { return host.executionLines.isEmpty() ? 0 : host.executionLines.last().second; };
    const auto variableValue = [variables](const QString &name) {
        for (int row = 0; row < variables->topLevelItemCount(); ++row)
            if (variables->topLevelItem(row)->text(0) == name) return variables->topLevelItem(row)->text(2);
        return QString{};
    };

    button("cppDebuggerStart")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(button("cppDebuggerContinue")->isEnabled(), qPrintable(status->text() + output->toPlainText()), 40000);
    QCOMPARE(lastLine(), 3);
    QCOMPARE(host.executionLines.last().first, host.path);
    QVERIFY(status->text().contains(QStringLiteral("square")));
    QTRY_COMPARE_WITH_TIMEOUT(variableValue(QStringLiteral("v")), QStringLiteral("7"), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(stack->topLevelItemCount(), 2, 5000);
    QVERIFY(stack->topLevelItem(0)->text(0).contains(QStringLiteral("square")));
    QVERIFY(stack->topLevelItem(1)->text(0).contains(QStringLiteral("main")));

    // Step over: line 4, and `result` now holds 49.
    button("cppDebuggerStepOver")->click();
    QTRY_COMPARE_WITH_TIMEOUT(lastLine(), 4, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(variableValue(QStringLiteral("result")), QStringLiteral("49"), 5000);

    // Moving the breakpoint while paused takes effect: drop line 3, add line 9.
    host.breakpoints = {9};
    host.breakpointCallback(host.breakpointUserData, nullptr);
    button("cppDebuggerContinue")->click();
    QTRY_COMPARE_WITH_TIMEOUT(lastLine(), 9, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(variableValue(QStringLiteral("y")), QStringLiteral("49"), 5000);

    button("cppDebuggerContinue")->click();
    QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("exited normally")), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(button("cppDebuggerStart")->isEnabled(), 5000);
    QVERIFY2(output->toPlainText().contains(QStringLiteral("49")), qPrintable(output->toPlainText()));
    QCOMPARE(lastLine(), 0);                           // marker cleared at exit

    // A build error is reported and leaves the debugger idle.
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("int main() { return missing; }\n");
    }
    button("cppDebuggerStart")->click();
    QTRY_VERIFY2_WITH_TIMEOUT(status->text().contains(QStringLiteral("Build failed")),
                              qPrintable(status->text() + QStringLiteral(" | ") + output->toPlainText()), 30000);
    QVERIFY(button("cppDebuggerStart")->isEnabled());
    QVERIFY(output->toPlainText().contains(QStringLiteral("missing")));

    delete view;
    descriptor->deactivate(descriptor->extension_context);
    debugHost = nullptr;
}

void EditorTests::dockCanOpenAsLargeEditorTab()
{
    ApplicationSettingsGuard settingsGuard;
    MainWindow window;
    window.resize(1100, 700);
    window.show();
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("terminalDock"));
    QVERIFY(dock != nullptr);
    QWidget *content = dock->widget();
    auto *button = dock->titleBarWidget()->findChild<QToolButton *>(QStringLiteral("dockExpandButton"));
    QVERIFY(button != nullptr);
    const int before = window.editorTabs()->count();
    button->click();
    QCOMPARE(window.editorTabs()->count(), before + 1);
    QCOMPARE(window.editorTabs()->widget(window.editorTabs()->currentIndex()), content);
    QVERIFY(dock->isHidden());
    // Closing that tab closes the panel: it returns to its dock but stays hidden, instead of
    // popping back up wherever it used to be docked.
    window.editorTabs()->tabBar()->setCurrentIndex(window.editorTabs()->currentIndex());
    emit window.editorTabs()->tabCloseRequested(window.editorTabs()->currentIndex());
    QCOMPARE(window.editorTabs()->count(), before);
    QCOMPARE(dock->widget(), content);
    QVERIFY(dock->isHidden());
    dock->show();
    QVERIFY(dock->isVisible());

    // Same for extension views: opening one that is in an editor tab selects that tab, and closing
    // the tab closes the view; the command opens it again.
    window.loadServicesNow();
    QVERIFY(window.showExtensionView(QStringLiteral("git.sourceControl")));
    auto *gitDock = window.findChild<QDockWidget *>(QStringLiteral("gitDock"));
    QVERIFY(gitDock != nullptr);
    QWidget *gitContent = gitDock->widget();
    gitDock->titleBarWidget()->findChild<QToolButton *>(QStringLiteral("dockExpandButton"))->click();
    const int withGit = window.editorTabs()->count();
    QCOMPARE(window.editorTabs()->widget(window.editorTabs()->currentIndex()), gitContent);
    window.editorTabs()->setCurrentIndex(0);
    QVERIFY(window.showExtensionView(QStringLiteral("git.sourceControl")));
    QCOMPARE(window.editorTabs()->widget(window.editorTabs()->currentIndex()), gitContent);
    QVERIFY(gitDock->isHidden());                                               // not the dock behind it
    emit window.editorTabs()->tabCloseRequested(window.editorTabs()->currentIndex());
    QCOMPARE(window.editorTabs()->count(), withGit - 1);
    QVERIFY(gitDock->isHidden());
    QVERIFY(window.showExtensionView(QStringLiteral("git.sourceControl")));
    QVERIFY(gitDock->isVisible());
}

void EditorTests::systemLanguagePluginsProvideSupport()
{
    LanguageManager manager;
    manager.loadDefaultPlugins();
    QCOMPARE(manager.languageForFile(QStringLiteral("a.ts")), QStringLiteral("TypeScript"));
    QCOMPARE(manager.languageForFile(QStringLiteral("a.tsx")), QStringLiteral("TypeScript"));
    QCOMPARE(manager.languageForFile(QStringLiteral("a.rs")), QStringLiteral("Rust"));
    QCOMPARE(manager.languageForFile(QStringLiteral("a.go")), QStringLiteral("Go"));

    const auto names = [](const QList<CodeSymbol> &symbols) {
        QStringList out;
        for (const auto &symbol : symbols) out << symbol.kind + QLatin1Char(':') + symbol.name;
        return out;
    };
    const QStringList ts = names(manager.documentSymbols(QStringLiteral("a.ts"), QStringLiteral(
        "interface Shape {\n}\nclass Circle {\n  area(): number {\n    return 1;\n  }\n}\n"
        "export function make(): Circle {}\nconst f = (x: number): number => x;\ntype Id = string;\nenum Color { Red }\n")));
    QCOMPARE(ts, (QStringList{"interface:Shape", "class:Circle", "method:area", "function:make",
                              "function:f", "type:Id", "enum:Color"}));
    QCOMPARE(manager.commentSyntax(QStringLiteral("a.ts")).line, QStringLiteral("//"));
    QVERIFY(!manager.diagnostics(QStringLiteral("a.ts"), QStringLiteral("function f() {\n  g(1;\n}\n")).isEmpty());

    const QStringList rust = names(manager.documentSymbols(QStringLiteral("a.rs"), QStringLiteral(
        "struct Point {\n    x: i32,\n}\nimpl Point {\n    pub fn new() -> Self {\n        Point { x: 0 }\n    }\n}\nfn main() {}\n")));
    QCOMPARE(rust, (QStringList{"struct:Point", "class:Point", "method:new", "function:main"}));
    // Lifetimes and char literals must not confuse bracket checking.
    QVERIFY(manager.diagnostics(QStringLiteral("a.rs"), QStringLiteral(
        "fn f<'a>(x: &'a str) -> char {\n    let c = '{';\n    c\n}\n")).isEmpty());
    auto *rustBuild = manager.buildProvider(QStringLiteral("a.rs"));
    QVERIFY(rustBuild != nullptr);
    const auto rustProblems = rustBuild->parseBuildOutput(QStringLiteral(
        "error[E0425]: cannot find value `y` in this scope\n --> src/main.rs:3:5\n  |\n3 |     y\n  |     ^ not found\n\n"
        "warning: unused variable: `z`\n --> src/main.rs:7:9\n\nerror: aborting due to 1 previous error\n"),
        QStringLiteral("C:/proj"));
    QCOMPARE(rustProblems.size(), 2);
    QCOMPARE(rustProblems.at(0).line, 3);
    QCOMPARE(rustProblems.at(0).column, 5);
    QVERIFY(rustProblems.at(0).severity == DiagnosticSeverity::Error);
    QVERIFY(rustProblems.at(1).severity == DiagnosticSeverity::Warning);
    QVERIFY(rustProblems.at(0).filePath.endsWith(QStringLiteral("src/main.rs")));

    const QStringList go = names(manager.documentSymbols(QStringLiteral("a.go"), QStringLiteral(
        "package main\n\nfunc main() {\n}\n\ntype Server struct {\n}\n\nfunc (s *Server) Start() {\n}\n")));
    QCOMPARE(go, (QStringList{"function:main", "struct:Server", "method:Start"}));
    auto *goBuild = manager.buildProvider(QStringLiteral("a.go"));
    QVERIFY(goBuild != nullptr);
    const auto goProblems = goBuild->parseBuildOutput(QStringLiteral("# cmd\n./main.go:5:2: undefined: x\n"),
                                                      QStringLiteral("C:/proj"));
    QCOMPARE(goProblems.size(), 1);
    QCOMPARE(goProblems.first().line, 5);
}

void EditorTests::projectTasksAreDiscoveredAndParsed()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto write = [&dir](const QString &name, const QByteArray &content) {
        QFileInfo info(dir.filePath(name));
        QDir().mkpath(info.absolutePath());
        QFile file(info.absoluteFilePath());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    };
    write(QStringLiteral("CMakeLists.txt"), "project(x)\n");
    write(QStringLiteral("package.json"), "{\"scripts\":{\"build\":\"tsc\",\"start\":\"node .\",\"lint\":\"eslint .\"}}");
    write(QStringLiteral(".nativestudio/tasks.json"),
          "{\"tasks\":[{\"label\":\"Custom\",\"command\":\"echo\",\"args\":[\"hi there\"],\"cwd\":\"sub\",\"group\":\"Build\"}]}");

    QString error;
    const auto tasks = ProjectTasks::discover(dir.path(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QStringList labels;
    for (const auto &task : tasks) labels << task.label;
    QCOMPARE(labels.first(), QStringLiteral("Custom"));      // explicit tasks win
    QVERIFY(labels.contains(QStringLiteral("CMake: Build")));
    QVERIFY(labels.contains(QStringLiteral("npm run build")));
    QVERIFY(labels.contains(QStringLiteral("npm run lint")));
    QCOMPARE(tasks.first().commandLine, QStringLiteral("echo \"hi there\""));
    QCOMPARE(tasks.first().group, QStringLiteral("build"));
    QVERIFY(tasks.first().workingDirectory.endsWith(QStringLiteral("/sub")));
    QVERIFY(ProjectTasks::discover(QString{}).isEmpty());

    write(QStringLiteral(".nativestudio/tasks.json"), "{ not json");
    QString brokenError;
    (void)ProjectTasks::discover(dir.path(), &brokenError);
    QVERIFY(!brokenError.isEmpty());

    const auto problems = ProjectTasks::parseProblems(QStringLiteral(
        "src/a.cpp:3:5: error: 'x' was not declared in this scope\n"
        "src/a.cpp:9:1: warning: unused variable 'y'\n"
        "src/a.cpp:9:1: note: declared here\n"
        "src/app.ts(12,7): error TS2304: Cannot find name 'foo'.\n"
        "error[E0308]: mismatched types\n --> src/lib.rs:4:9\n"
        "./main.go:5:2: undefined: z\n"), QStringLiteral("C:/proj"));
    QCOMPARE(problems.size(), 5);
    QCOMPARE(problems.at(0).line, 3);
    QVERIFY(problems.at(1).severity == DiagnosticSeverity::Warning);
    QCOMPARE(problems.at(2).line, 12);
    QCOMPARE(problems.at(3).column, 9);
    QVERIFY(problems.at(4).filePath.endsWith(QStringLiteral("main.go")));
}

void EditorTests::quickFixesRepairCommonProblems()
{
    using namespace QuickFixes;
    QCOMPARE(standardHeaderFor(QStringLiteral("cout")), QStringLiteral("<iostream>"));
    QCOMPARE(standardHeaderFor(QStringLiteral("nonsense")), QString{});

    const QString cpp = QStringLiteral("#include <iostream>\n\nint main() {\n    std::vector<int> v\n    return 0;\n}\n");
    // Missing header: inserted after the last #include.
    auto fixes = forDiagnostic(QStringLiteral("a.cpp"), QStringLiteral("'vector' is not a member of 'std'"),
                               3, 9, 1, cpp);
    QCOMPARE(fixes.size(), 1);
    QCOMPARE(fixes.first().title, QStringLiteral("Add #include <vector>"));
    QTextDocument doc(cpp);
    QVERIFY(apply(&doc, fixes.first()));
    QVERIFY(doc.toPlainText().startsWith(QStringLiteral("#include <iostream>\n#include <vector>\n")));
    // Already included: nothing to offer.
    QVERIFY(forDiagnostic(QStringLiteral("a.cpp"), QStringLiteral("'vector' is not a member of 'std'"), 3, 9, 1,
                          QStringLiteral("#include <vector>\nint x;\n")).isEmpty());
    // Not C++: no include fix.
    QVERIFY(forDiagnostic(QStringLiteral("a.py"), QStringLiteral("'vector' is not a member of 'std'"), 0, 0, 1, cpp).isEmpty());

    // GCC reports the next token; the semicolon belongs at the end of the previous line.
    fixes = forDiagnostic(QStringLiteral("a.cpp"), QStringLiteral("expected ';' before 'return'"), 4, 4, 1, cpp);
    QCOMPARE(fixes.size(), 1);
    QTextDocument semi(cpp);
    QVERIFY(apply(&semi, fixes.first()));
    QVERIFY(semi.toPlainText().contains(QStringLiteral("std::vector<int> v;\n    return 0;")));

    // "did you mean" becomes a rename.
    const QString typo = QStringLiteral("int main() {\n    prinft(1);\n}\n");
    fixes = forDiagnostic(QStringLiteral("a.cpp"), QStringLiteral("'prinft' was not declared in this scope; did you mean 'printf'?"),
                          1, 4, 6, typo);
    QCOMPARE(fixes.size(), 1);
    QCOMPARE(fixes.first().title, QStringLiteral("Change 'prinft' to 'printf'"));
    QTextDocument renamed(typo);
    QVERIFY(apply(&renamed, fixes.first()));
    QVERIFY(renamed.toPlainText().contains(QStringLiteral("printf(1);")));
    QVERIFY(renamed.toPlainText().contains(QStringLiteral("int main()")));

    // Brackets: remove an extra closer / close an unclosed paren.
    fixes = forDiagnostic(QStringLiteral("a.js"), QStringLiteral("Unmatched ')'"), 0, 4, 1, QStringLiteral("f(1));\n"));
    QCOMPARE(fixes.size(), 1);
    QTextDocument brackets(QStringLiteral("f(1));\n"));
    QVERIFY(apply(&brackets, fixes.first()));
    QCOMPARE(brackets.toPlainText(), QStringLiteral("f(1);\n"));
    fixes = forDiagnostic(QStringLiteral("a.js"), QStringLiteral("Unclosed '('"), 0, 1, 1, QStringLiteral("f(1;\n"));
    QVERIFY(fixes.size() >= 1);
    QTextDocument unclosed(QStringLiteral("f(1;\n"));
    QVERIFY(apply(&unclosed, fixes.first()));
    QVERIFY(unclosed.toPlainText().startsWith(QStringLiteral("f(1;)")) || unclosed.toPlainText().startsWith(QStringLiteral("f(1;")));

    // HTML: close a tag, remove a stray closing tag.
    fixes = forDiagnostic(QStringLiteral("a.html"), QStringLiteral("<span> is never closed"), 0, 5, 1,
                          QStringLiteral("<div><span>x</div>"));
    QCOMPARE(fixes.size(), 1);
    QTextDocument html(QStringLiteral("<div><span>x</div>"));
    QVERIFY(apply(&html, fixes.first()));
    QVERIFY(html.toPlainText().endsWith(QStringLiteral("\n</span>")));
    fixes = forDiagnostic(QStringLiteral("a.html"), QStringLiteral("Unexpected closing tag </b>"), 0, 3, 4,
                          QStringLiteral("<i></b></i>"));
    QCOMPARE(fixes.size(), 1);
    QTextDocument stray(QStringLiteral("<i></b></i>"));
    QVERIFY(apply(&stray, fixes.first()));
    QCOMPARE(stray.toPlainText(), QStringLiteral("<i></i>"));

    // Out-of-range edits are refused and leave the document untouched.
    QTextDocument small(QStringLiteral("a"));
    QVERIFY(!apply(&small, Fix{QStringLiteral("bad"), {{5, 0, 0, QStringLiteral("x")}}}));
    QCOMPARE(small.toPlainText(), QStringLiteral("a"));

    // Unrelated messages offer nothing.
    QVERIFY(forDiagnostic(QStringLiteral("a.cpp"), QStringLiteral("something else"), 0, 0, 1, cpp).isEmpty());
}

void EditorTests::multipleCursorsEditTogether()
{
    ApplicationSettingsGuard settingsGuard;
    CodeEditor editor;
    editor.resize(500, 300);
    editor.show();
    editor.setPlainText(QStringLiteral("foo bar\nfoo baz\nfoo qux\n"));
    QTextCursor start = editor.textCursor();
    start.setPosition(1);
    editor.setTextCursor(start);

    editor.addNextOccurrence();                       // first press selects the word
    QCOMPARE(editor.textCursor().selectedText(), QStringLiteral("foo"));
    QCOMPARE(editor.cursorCount(), 1);
    editor.addNextOccurrence();
    editor.addNextOccurrence();
    QCOMPARE(editor.cursorCount(), 3);
    editor.addNextOccurrence();                       // wraps; every occurrence is already selected
    QCOMPARE(editor.cursorCount(), 3);

    QTest::keyClicks(&editor, QStringLiteral("X"));
    QCOMPARE(editor.toPlainText(), QStringLiteral("X bar\nX baz\nX qux\n"));
    QCOMPARE(editor.cursorCount(), 3);
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(editor.toPlainText(), QStringLiteral(" bar\n baz\n qux\n"));
    QTest::keyClicks(&editor, QStringLiteral("ok"));
    QCOMPARE(editor.toPlainText(), QStringLiteral("ok bar\nok baz\nok qux\n"));
    QTest::keyClick(&editor, Qt::Key_End);            // moving applies to every cursor
    QTest::keyClicks(&editor, QStringLiteral("!"));
    QCOMPARE(editor.toPlainText(), QStringLiteral("ok bar!\nok baz!\nok qux!\n"));
    editor.document()->undo();                        // one edit block per keystroke
    QCOMPARE(editor.toPlainText(), QStringLiteral("ok bar\nok baz\nok qux\n"));
    QTest::keyClick(&editor, Qt::Key_Escape);
    QCOMPARE(editor.cursorCount(), 1);
    QTest::keyClicks(&editor, QStringLiteral("Z"));   // single cursor again
    QCOMPARE(editor.toPlainText().count(QLatin1Char('Z')), 1);

    // Cursors above/below keep the column; Enter keeps indentation on every line.
    editor.setPlainText(QStringLiteral("ab\ncd\nef"));
    QTextCursor mid = editor.textCursor();
    mid.setPosition(1);
    editor.setTextCursor(mid);
    editor.addCursorVertically(1);
    editor.addCursorVertically(1);
    QCOMPARE(editor.cursorCount(), 3);
    QTest::keyClicks(&editor, QStringLiteral("!"));
    QCOMPARE(editor.toPlainText(), QStringLiteral("a!b\nc!d\ne!f"));
    editor.clearExtraCursors();
    QCOMPARE(editor.cursorCount(), 1);

    editor.setPlainText(QStringLiteral("a b a b a"));
    QTextCursor word = editor.textCursor();
    word.setPosition(0);
    editor.setTextCursor(word);
    editor.selectAllOccurrences();
    QCOMPARE(editor.cursorCount(), 3);
    // Overlapping cursors collapse into one.
    editor.clearExtraCursors();
    editor.addCursorAtPosition(3);
    editor.addCursorAtPosition(3);                    // clicking an extra caret again removes it
    QCOMPARE(editor.cursorCount(), 1);

    // The setting switches the feature off.
    QSettings settings;
    settings.setValue(QStringLiteral("editor/multiCursor"), false);
    editor.reloadSettings();
    editor.addCursorAtPosition(2);
    QCOMPARE(editor.cursorCount(), 1);
    settings.remove(QStringLiteral("editor/multiCursor"));
    editor.reloadSettings();
}

void EditorTests::minimapFollowsSettingAndDraws()
{
    ApplicationSettingsGuard settingsGuard;
    CodeEditor editor;
    editor.resize(700, 400);
    editor.setPlainText(QStringLiteral("int main() {\n    return 0;\n}\n"));
    editor.show();
    auto *mini = editor.findChild<QWidget *>(QStringLiteral("miniMap"));
    QVERIFY(mini != nullptr);
    QTRY_VERIFY(mini->isVisible());
    QVERIFY(mini->width() >= 80);
    QVERIFY(mini->x() >= editor.viewport()->geometry().right());
    const QImage image = mini->grab().toImage();
    QVERIFY(!image.isNull());
    const qreal scale = image.devicePixelRatio();   // grab() is device-pixel sized on scaled displays
    QVERIFY(image.pixel(static_cast<int>(6 * scale), static_cast<int>(1 * scale))
            != image.pixel(static_cast<int>((mini->width() - 6) * scale), static_cast<int>(1 * scale)));   // text bar vs background

    // Selected lines show up in the minimap, and disappear with the selection.
    editor.setPlainText(QStringLiteral("alpha\nbeta\ngamma\ndelta\n"));
    QTest::qWait(300);
    const QImage plain = mini->grab().toImage();
    QTextCursor selection(editor.document());
    selection.setPosition(editor.document()->findBlockByNumber(1).position());
    selection.setPosition(editor.document()->findBlockByNumber(2).position() + 3, QTextCursor::KeepAnchor);
    editor.setTextCursor(selection);
    const QImage selected = mini->grab().toImage();
    QVERIFY(selected != plain);
    int changed = 0;
    for (int y = 0; y < selected.height(); ++y)
        if (selected.pixel(selected.width() - 6, y) != plain.pixel(plain.width() - 6, y)) ++changed;
    QVERIFY2(changed >= 2, "the selected lines are marked across the minimap width");
    selection.clearSelection();
    editor.setTextCursor(selection);
    QCOMPARE(mini->grab().toImage(), plain);

    QSettings settings;
    settings.setValue(QStringLiteral("editor/minimap"), false);
    editor.reloadSettings();
    QVERIFY(!mini->isVisible());
    settings.setValue(QStringLiteral("editor/minimap"), true);
    editor.reloadSettings();
    QTRY_VERIFY(mini->isVisible());
    settings.remove(QStringLiteral("editor/minimap"));

    // The folding setting hides fold start markers and unfolds everything.
    editor.setPlainText(QStringLiteral("def f():\n    a = 1\n    b = 2\nx = 1\n"));
    editor.toggleFoldAtLine(1);
    QVERIFY(editor.isFolded(1));
    settings.setValue(QStringLiteral("editor/folding"), false);
    editor.reloadSettings();
    QVERIFY(!editor.isFolded(1));
    editor.toggleFoldAtLine(1);
    QVERIFY(!editor.isFolded(1));
    settings.remove(QStringLiteral("editor/folding"));
    editor.reloadSettings();
}

void EditorTests::updateCheckerComparesVersions()
{
    const QString platform = ReleaseCatalog::platformKey();
    const auto binary = [&platform](const QString &file) {
        QJsonObject entry;
        entry.insert(QStringLiteral("file"), file);
        QJsonObject binaries;
        binaries.insert(platform, entry);
        return binaries;
    };
    const auto plugin = [&](const QString &name, const QString &version, const QString &file) {
        QJsonObject object;
        object.insert(QStringLiteral("name"), name);
        object.insert(QStringLiteral("version"), version);
        object.insert(QStringLiteral("binaries"), binary(file));
        return object;
    };
    QJsonObject pluginIndex;
    pluginIndex.insert(QStringLiteral("plugins"), QJsonArray{
        plugin(QStringLiteral("C++"), QStringLiteral("1.5.0"), QStringLiteral("language_cpp-") + platform + QStringLiteral(".dll")),
        plugin(QStringLiteral("Python"), QStringLiteral("2.2.0"), QStringLiteral("language_python-") + platform + QStringLiteral(".dll")),
        plugin(QStringLiteral("Go"), QStringLiteral("1.0.0"), QStringLiteral("language_go-") + platform + QStringLiteral(".dll"))});
    const auto plugins = UpdateChecker::comparePlugins(pluginIndex,
        {QStringLiteral("language_cpp.dll"), QStringLiteral("language_python.dll")},
        {QStringLiteral("1.4.0"), QStringLiteral("2.2.0")});
    QCOMPARE(plugins.plugins.size(), 1);              // only C++ is newer; Go is not installed
    QVERIFY(plugins.plugins.first().contains(QStringLiteral("1.4.0")));
    QVERIFY(plugins.plugins.first().contains(QStringLiteral("1.5.0")));

    QJsonObject extensionIndex;
    const auto extension = [&](const QString &id, const QString &version) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), id);
        object.insert(QStringLiteral("name"), id);
        object.insert(QStringLiteral("version"), version);
        object.insert(QStringLiteral("binaries"), binary(id + QStringLiteral(".dll")));
        return object;
    };
    QJsonObject noBinary = extension(QStringLiteral("c"), QStringLiteral("9.0.0"));
    noBinary.remove(QStringLiteral("binaries"));
    extensionIndex.insert(QStringLiteral("extensions"), QJsonArray{
        extension(QStringLiteral("a"), QStringLiteral("1.2.0")), extension(QStringLiteral("b"), QStringLiteral("1.0.0")), noBinary});
    const auto extensions = UpdateChecker::compareExtensions(extensionIndex,
        {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")},
        {QStringLiteral("1.1.0"), QStringLiteral("1.0.0"), QStringLiteral("1.0.0")});
    QCOMPARE(extensions.extensions.size(), 1);
    QVERIFY(ReleaseCatalog::isNewerVersion(QStringLiteral("v1.10.0"), QStringLiteral("1.9.0")));
    QVERIFY(!ReleaseCatalog::isNewerVersion(QStringLiteral("1.0.0"), QStringLiteral("1.0.0")));
}

void EditorTests::settingsBackupRoundTrips()
{
    ApplicationSettingsGuard settingsGuard;
    QSettings settings;
    settings.setValue(QStringLiteral("editor/fontSize"), 14);
    settings.setValue(QStringLiteral("editor/wordWrap"), true);
    settings.setValue(QStringLiteral("editor/fontFamily"), QStringLiteral("Consolas"));
    settings.setValue(QStringLiteral("keybindings/saveAction"), QStringLiteral("Ctrl+Alt+S"));
    settings.setValue(QStringLiteral("plugins/disabled"), QStringList{QStringLiteral("language_x.dll")});
    settings.setValue(QStringLiteral("updates/lastCheck"), QStringLiteral("today"));
    settings.setValue(QStringLiteral("window/geometry"), QStringLiteral("blob"));
    QVERIFY(SettingsBackup::isBackedUpKey(QStringLiteral("editor/fontSize")));
    QVERIFY(!SettingsBackup::isBackedUpKey(QStringLiteral("updates/lastCheck")));
    QVERIFY(!SettingsBackup::isBackedUpKey(QStringLiteral("window/geometry")));
    QVERIFY(!SettingsBackup::isBackedUpKey(QStringLiteral("evil/key")));

    const QJsonObject document = SettingsBackup::exportSettings(settings,
        {QStringLiteral("C++")}, {QStringLiteral("dev.nativestudio.git")});
    const QJsonObject values = document.value(QStringLiteral("settings")).toObject();
    QVERIFY(values.contains(QStringLiteral("editor/fontSize")));
    QVERIFY(values.contains(QStringLiteral("keybindings/saveAction")));
    QVERIFY(!values.contains(QStringLiteral("updates/lastCheck")));
    QVERIFY(!values.contains(QStringLiteral("window/geometry")));
    QCOMPARE(document.value(QStringLiteral("extensions")).toArray().first().toString(),
             QStringLiteral("dev.nativestudio.git"));

    settings.setValue(QStringLiteral("editor/fontSize"), 9);
    settings.setValue(QStringLiteral("editor/wordWrap"), false);
    settings.remove(QStringLiteral("plugins/disabled"));
    QJsonObject tampered = document;
    QJsonObject tamperedValues = values;
    tamperedValues.insert(QStringLiteral("evil/key"), QStringLiteral("x"));
    tamperedValues.insert(QStringLiteral("editor/nested"), QJsonObject{{QStringLiteral("a"), 1}});
    tampered.insert(QStringLiteral("settings"), tamperedValues);
    const auto result = SettingsBackup::importSettings(settings, tampered);
    QVERIFY2(result.ok(), qPrintable(result.error));
    QCOMPARE(result.skipped, 2);
    QCOMPARE(settings.value(QStringLiteral("editor/fontSize")).toInt(), 14);
    QVERIFY(settings.value(QStringLiteral("editor/wordWrap")).toBool());
    QCOMPARE(settings.value(QStringLiteral("plugins/disabled")).toStringList(),
             QStringList{QStringLiteral("language_x.dll")});
    QVERIFY(!settings.contains(QStringLiteral("evil/key")));
    QCOMPARE(result.extensions, QStringList{QStringLiteral("dev.nativestudio.git")});

    QVERIFY(!SettingsBackup::importSettings(settings, QJsonObject{}).ok());
    QJsonObject newer = document;
    newer.insert(QStringLiteral("schema"), 99);
    QVERIFY(!SettingsBackup::importSettings(settings, newer).ok());

    for (const char *key : {"editor/fontSize", "editor/wordWrap", "editor/fontFamily", "keybindings/saveAction",
                            "plugins/disabled", "updates/lastCheck", "window/geometry"})
        settings.remove(QString::fromLatin1(key));
}

void EditorTests::settingsDialogExposesNewFeatures()
{
    ApplicationSettingsGuard settingsGuard;
    SettingsDialog dialog(nullptr, nullptr);
    QStringList pages;
    auto *categories = dialog.findChild<QListWidget *>(QStringLiteral("settingsCategories"));
    QVERIFY(categories != nullptr);
    for (int i = 0; i < categories->count(); ++i) pages << categories->item(i)->text();
    for (const QString &expected : {QStringLiteral("Tasks"), QStringLiteral("Updates"), QStringLiteral("Backup & Sync")})
        QVERIFY2(pages.contains(expected), qPrintable(pages.join(QLatin1Char(','))));
    for (const char *name : {"editorMinimapSetting", "editorBreadcrumbsSetting", "editorFoldingSetting",
                             "editorBracketMatchingSetting", "editorMultiCursorSetting", "editorInsertSpacesSetting",
                             "tasksSaveFirstSetting", "tasksShowOutputSetting", "tasksShowProblemsSetting",
                             "updatesAutoSetting", "settingsExport", "settingsImport", "settingsCheckUpdates"})
        QVERIFY2(dialog.findChild<QWidget *>(QString::fromLatin1(name)) != nullptr, name);
    auto *minimap = dialog.findChild<QCheckBox *>(QStringLiteral("editorMinimapSetting"));
    auto *tasksOutput = dialog.findChild<QCheckBox *>(QStringLiteral("tasksShowOutputSetting"));
    auto *frequency = dialog.findChild<QComboBox *>(QStringLiteral("updatesFrequencySetting"));
    QVERIFY(minimap->isChecked());
    minimap->setChecked(false);
    tasksOutput->setChecked(false);
    frequency->setCurrentIndex(frequency->findData(QStringLiteral("weekly")));
    QMetaObject::invokeMethod(&dialog, "accept");
    QSettings settings;
    QVERIFY(!settings.value(QStringLiteral("editor/minimap")).toBool());
    QVERIFY(!settings.value(QStringLiteral("tasks/showOutput")).toBool());
    QCOMPARE(settings.value(QStringLiteral("updates/frequency")).toString(), QStringLiteral("weekly"));
    for (const char *key : {"editor/minimap", "editor/breadcrumbs", "editor/folding", "editor/bracketMatching",
                            "editor/multiCursor", "editor/insertSpaces", "tasks/saveBeforeRun", "tasks/showOutput",
                            "tasks/showProblems", "updates/autoCheck", "updates/frequency"})
        settings.remove(QString::fromLatin1(key));
    // "Restore defaults" brings the new options back to their defaults.
    SettingsDialog again(nullptr, nullptr);
    again.findChild<QCheckBox *>(QStringLiteral("editorMinimapSetting"))->setChecked(false);
    QMetaObject::invokeMethod(&again, "restoreDefaults");
    QVERIFY(again.findChild<QCheckBox *>(QStringLiteral("editorMinimapSetting"))->isChecked());
}

namespace {
CodeEditor *activeEditorOf(MainWindow &window)
{
    const auto editors = window.findChildren<CodeEditor *>();
    for (CodeEditor *editor : editors)
        if (editor->isVisibleTo(&window)) return editor;
    return editors.isEmpty() ? nullptr : editors.first();
}
}

void EditorTests::temporaryEnvironmentIsBackedByThePlugin()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir project;
    QVERIFY(project.isValid());
    const QString python = project.filePath(QStringLiteral("hello.py"));
    const QString cpp = project.filePath(QStringLiteral("hello.cpp"));
    for (const QString &path : {python, cpp}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(path.endsWith(QStringLiteral(".py")) ? "print('hi')\n" : "int main() { return 0; }\n");
    }
    MainWindow window;
    window.loadServicesNow();
    window.openProject(project.path());
    auto *menu = window.findChild<QMenu *>(QStringLiteral("newTemporaryEnvironmentMenu"));
    auto *remove = window.findChild<QAction *>(QStringLiteral("deleteTemporaryEnvironmentAction"));
    QVERIFY(menu != nullptr && remove != nullptr);
    QVERIFY(menu->isEnabled());                                       // always available, whatever file is open
    emit menu->aboutToShow();                                         // lists the languages whose plugins support it

    // Languages whose plugin supports it are listed; C++ has no environment support and is not.
    auto *create = menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_python"));
    QVERIFY(create != nullptr);
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_javascript")) != nullptr);
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_c++")) == nullptr);
    QVERIFY(!remove->isEnabled());
    window.openFile(cpp);                                             // the choice does not depend on the open file
    QVERIFY(menu->isEnabled());
    if (!create->isEnabled()) QSKIP("No Python interpreter available for the Python plugin.");
    create->trigger();
    emit menu->aboutToShow();
    create = menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_python"));
    QVERIFY(!create->isEnabled());                                    // one at a time
    QTRY_VERIFY_WITH_TIMEOUT(remove->isEnabled()
                             && !window.statusBar()->currentMessage().startsWith(QStringLiteral("Creating")), 120000);
    QTRY_VERIFY_WITH_TIMEOUT(window.projectDirectory().contains(QStringLiteral("NativeStudioEnv-")), 60000);
    const QString environment = QFileInfo(window.projectDirectory()).absolutePath() + QStringLiteral("/env");
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(environment + QStringLiteral("/pyvenv.cfg")), 120000);
    emit menu->aboutToShow();
    create = menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_python"));
    QVERIFY(!create->isEnabled());                                    // already active

    // It is a workspace: a temporary project with a starter file already open, ready to run.
    QTRY_VERIFY_WITH_TIMEOUT(window.activeFilePath().endsWith(QStringLiteral("/main.py")), 20000);
    QVERIFY(window.activeFilePath().contains(QStringLiteral("NativeStudioEnv-")));
    QVERIFY(window.projectDirectory().contains(QStringLiteral("NativeStudioEnv-")));
    QVERIFY(activeEditorOf(window)->toPlainText().contains(QStringLiteral("Hello")));
    auto *actionBar = window.findChild<QToolBar *>(QStringLiteral("editorActionBar"));   // end of the tab bar
    QVERIFY(actionBar != nullptr);
    auto *runAction = window.findChild<QAction *>(QStringLiteral("runCurrentFileAction"));
    QVERIFY(actionBar->actions().contains(runAction) && runAction->isVisible());
    // An extension's button joins the same strip (the add_editor_action API).
    auto *extraAction = qobject_cast<QAction *>(window.addExtensionEditorAction(QStringLiteral("Todo"), QStringLiteral("Show the todo list"), [] {}));
    QVERIFY(extraAction != nullptr && actionBar->actions().contains(extraAction));
    window.show(); QTest::qWait(300);
    QVERIFY(actionBar->widgetForAction(runAction) != nullptr && actionBar->widgetForAction(runAction)->isVisibleTo(actionBar));

    activeEditorOf(window)->moveCursor(QTextCursor::End);
    activeEditorOf(window)->insertPlainText(QStringLiteral("print('typed, never saved by hand')\n"));
    QVERIFY(activeEditorOf(window)->document()->isModified());
    window.findChild<QAction *>(QStringLiteral("runCurrentFileAction"))->trigger();   // saves silently, runs in the environment
    QTRY_VERIFY2_WITH_TIMEOUT(window.terminal()->outputText().contains(QStringLiteral("typed, never saved by hand")), qPrintable(window.terminal()->outputText()), 30000);

    remove->trigger();                                                // the folder goes away with it
    QVERIFY(!QFileInfo::exists(environment));
    QVERIFY(window.projectDirectory().isEmpty() || !window.projectDirectory().contains(QStringLiteral("NativeStudioEnv-")));
    QVERIFY(!remove->isEnabled());
    emit menu->aboutToShow();
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("newTemporaryEnvironment_python"))->isEnabled());
}

void EditorTests::sidebarRemembersTheFrontTab()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir project;
    QVERIFY(project.isValid());
    QString explorerName;
    QString gitName;
    {
        MainWindow window;
        window.loadServicesNow();
        window.openProject(project.path());
        window.show();
        QVERIFY(window.showExtensionView(QStringLiteral("git.sourceControl")));
        QDockWidget *git = nullptr;
        for (QDockWidget *dock : window.findChildren<QDockWidget *>())
            if (dock->property("extensionViewId").toString() == QStringLiteral("git.sourceControl")) git = dock;
        QVERIFY(git != nullptr);
        QDockWidget *explorer = nullptr;                          // stack Source Control behind the Explorer, as in a saved layout
        for (QWidget *parent = window.projectExplorer()->parentWidget(); parent && !explorer; parent = parent->parentWidget())
            explorer = qobject_cast<QDockWidget *>(parent);
        QVERIFY(explorer != nullptr);
        window.tabifyDockWidget(explorer, git);
        QVERIFY(!window.tabifiedDockWidgets(git).isEmpty());
        QTest::qWait(300);
        git->raise();
        QTest::qWait(150);
        explorer->raise();                                        // the user is on Explorer
        QTest::qWait(150);
        explorerName = explorer->objectName();
        gitName = git->objectName();
        window.close();
    }
    const QStringList fronts = QSettings().value(QStringLiteral("window/frontDocks")).toStringList();
    QVERIFY2(fronts.contains(explorerName) && !fronts.contains(gitName), qPrintable(fronts.join(QLatin1Char(','))));
    // Source Control is still open behind it.
    QVERIFY(QSettings().value(QStringLiteral("window/visibleExtensionViews")).toStringList()
                .contains(QStringLiteral("git.sourceControl")));

    MainWindow again;
    again.restoreWindowLayout();
    again.loadServicesNow();
    again.show();
    QTest::qWait(300);
    auto *explorerAgain = again.findChild<QDockWidget *>(explorerName);
    QVERIFY(explorerAgain != nullptr);
    QVERIFY(explorerAgain->isVisible());
}

void EditorTests::todoTxtParsesAndEdits()
{
    using namespace TodoTxt;
    Task open = parseLine(QStringLiteral("(A) 2026-12-15 Call Mom +family @phone due:2026-12-20 ref:src/a.cpp:42"));
    QVERIFY(!open.done);
    QCOMPARE(open.priority, QChar(u'A'));
    QCOMPARE(open.created, QDate(2026, 12, 15));
    QCOMPARE(open.projects, QStringList{QStringLiteral("family")});
    QCOMPARE(open.contexts, QStringList{QStringLiteral("phone")});
    QCOMPARE(open.due(), QDate(2026, 12, 20));
    QCOMPARE(open.reference(), QStringLiteral("src/a.cpp:42"));
    QVERIFY(open.description.startsWith(QStringLiteral("Call Mom")));
    QCOMPARE(formatLine(open), open.raw);

    Task done = parseLine(QStringLiteral("x 2026-12-16 2026-12-15 Buy milk"));
    QVERIFY(done.done);
    QCOMPARE(done.completed, QDate(2026, 12, 16));
    QCOMPARE(done.created, QDate(2026, 12, 15));
    QCOMPARE(done.description, QStringLiteral("Buy milk"));
    QVERIFY(!parseLine(QStringLiteral("xylophone lessons")).done);          // "x" must be its own word
    QVERIFY(parseLine(QStringLiteral("see http://example.com")).tags.isEmpty());

    File file(QStringLiteral("(B) write docs\r\n\r\nfix bug +app\r\n"));
    QCOMPARE(file.taskCount(), 2);
    file.add(QStringLiteral("(C) 2026-12-15 plan trip"), {}, QDate(2026, 12, 15));
    QVERIFY(file.text().endsWith(QStringLiteral("(C) 2026-12-15 plan trip\r\n")));   // keeps CRLF, takes typed priority
    QVERIFY(file.setDone(QStringLiteral("(B) write docs"), true, QDate(2026, 12, 16)));
    QVERIFY(file.text().contains(QStringLiteral("x 2026-12-16 write docs pri:B")));
    QVERIFY(file.setDone(QStringLiteral("x 2026-12-16 write docs pri:B"), false, QDate(2026, 12, 17)));
    QVERIFY(file.text().startsWith(QStringLiteral("(B) write docs\r\n")));         // priority restored
    QVERIFY(file.setPriority(QStringLiteral("fix bug +app"), QChar(u'A')));
    QVERIFY(file.text().contains(QStringLiteral("(A) fix bug +app")));
    QVERIFY(file.remove(QStringLiteral("(A) fix bug +app")));
    QVERIFY(!file.remove(QStringLiteral("(A) fix bug +app")));
    QCOMPARE(file.taskCount(), 2);
}

void EditorTests::todoExtensionKeepsTasksInTheProject()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir userExtensions;
    QVERIFY(userExtensions.isValid());
    EnvironmentGuard extensionDirectory(
        QByteArrayLiteral("NATIVE_STUDIO_USER_EXTENSION_DIR"), userExtensions.path().toUtf8());
    QTemporaryDir project;
    QVERIFY(project.isValid());
    {
        QFile todo(project.filePath(QStringLiteral("todo.txt")));
        QVERIFY(todo.open(QIODevice::WriteOnly));
        todo.write("(A) first task\nx 2026-12-01 old task\n");
        QFile source(project.filePath(QStringLiteral("main.cpp")));
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("int main() {\n    // TODO: handle errors\n    return 0;\n}\n");
    }
    MainWindow window;
    window.loadServicesNow();
    window.openProject(project.path());
    QString storeDirectory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("extensions/store"));
    if (!QDir(storeDirectory).exists())
        storeDirectory = QDir(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(".."))).filePath(QStringLiteral("extensions/store"));
    QString error;
    bool restart = false;
    QVERIFY2(window.extensionManager()->importExtension(
        QDir(storeDirectory).filePath(QStringLiteral("native_todo.json")), &error, &restart), qPrintable(error));
    QVERIFY(window.extensionManager()->viewIds().contains(QStringLiteral("todo.list")));
    QVERIFY(window.showExtensionView(QStringLiteral("todo.list")));
    auto *list = window.findChild<QListWidget *>(QStringLiteral("todoList"));
    QVERIFY(list != nullptr);
    QTRY_COMPARE(list->count(), 2);
    QCOMPARE(list->item(0)->text(), QStringLiteral("(A) first task"));            // open tasks first
    QCOMPARE(list->item(1)->checkState(), Qt::Checked);

    // Ticking a task writes todo.txt in the standard format.
    list->item(0)->setCheckState(Qt::Checked);
    const auto fileText = [&] {
        QFile file(project.filePath(QStringLiteral("todo.txt")));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
    };
    QTRY_VERIFY2(fileText().contains(QStringLiteral("pri:A")), qPrintable(fileText()));
    QVERIFY(fileText().contains(QStringLiteral("old task")));

    // "Add Todo for This Line" stores a reference back to the line.
    window.openFile(project.filePath(QStringLiteral("main.cpp")));
    activeEditorOf(window)->setTextCursor(QTextCursor(activeEditorOf(window)->document()->findBlockByNumber(1)));
    QVERIFY(window.extensionManager()->runCommand(QStringLiteral("dev.nativestudio.todo.add_for_line")));
    QTRY_VERIFY2(fileText().contains(QStringLiteral("handle errors ref:main.cpp:2")), qPrintable(fileText()));
    QTRY_COMPARE(list->count(), 3);

    auto *input = window.findChild<QLineEdit *>(QStringLiteral("todoInput"));
    QVERIFY(input != nullptr);
    input->setText(QStringLiteral("(B) ship it +release"));
    QTest::keyClick(input, Qt::Key_Return);
    QTRY_VERIFY2(fileText().contains(QStringLiteral("(B) ")) && fileText().contains(QStringLiteral("ship it +release")), qPrintable(fileText()));

    // The TODO comment is marked in the editor.
    QTRY_VERIFY(!window.extensionManager()->decorationsFor(project.filePath(QStringLiteral("main.cpp"))).isEmpty());
}

void EditorTests::dependencyMatchingIsCallAndImportAware()
{
    using namespace DependencyAnalyzer;
    const auto json = [](std::initializer_list<std::tuple<const char *, const char *, int, int, int>> items) {
        QJsonArray array;
        for (const auto &[name, kind, line, end, depth] : items)
            array.push_back(QJsonObject{{QStringLiteral("name"), QString::fromLatin1(name)},
                                        {QStringLiteral("kind"), QString::fromLatin1(kind)},
                                        {QStringLiteral("line"), line}, {QStringLiteral("endLine"), end},
                                        {QStringLiteral("depth"), depth}});
        return QJsonDocument(array).toJson(QJsonDocument::Compact);
    };
    // log.py defines error(); engine.py imports log; other.py is unrelated but also calls "error".
    SourceFile log;
    log.path = QStringLiteral("C:/p/log.py");
    log.text = QStringLiteral("def error(message):\n    print(message)\n");
    log.symbolsJson = json({{"error", "function", 1, 2, 0}});
    SourceFile engine;
    engine.path = QStringLiteral("C:/p/engine.py");
    engine.text = QStringLiteral("from log import error\n\ndef run(error_count):\n    error = 1\n    error(\"x\")\n"
                                 "\ndef quiet(x):\n    error = x\n    return error\n");
    engine.symbolsJson = json({{"run", "function", 3, 5, 0}, {"quiet", "function", 7, 9, 0}});
    SourceFile other;
    other.path = QStringLiteral("C:/p/other.py");
    other.text = QStringLiteral("def tidy():\n    error(2)\n");
    other.symbolsJson = json({{"tidy", "function", 1, 2, 0}});

    const auto find = [](const Index &index, const char *name) {
        for (const auto &s : index.symbols) if (s.name == QLatin1String(name)) return s.id;
        return -1;
    };
    // Default: calls only + imports only.
    Index strict = build({log, engine, other});
    QCOMPARE(strict.uses.value(find(strict, "run")), (QList<int>{find(strict, "error")}));
    QVERIFY2(strict.uses.value(find(strict, "quiet")).isEmpty(), "a variable named like a function is not a call");
    QVERIFY2(strict.uses.value(find(strict, "tidy")).isEmpty(), "other.py does not import log.py");
    // Imports off: the unrelated file links too, but a variable still is not a call.
    Options all;
    all.importedOnly = false;
    Index loose = build({log, engine, other}, all);
    QCOMPARE(loose.uses.value(find(loose, "tidy")), (QList<int>{find(loose, "error")}));
    QVERIFY(loose.uses.value(find(loose, "quiet")).isEmpty());
    // Calls off: even a plain mention counts.
    Options mentions;
    mentions.callsOnly = false;
    Index mentioned = build({log, engine, other}, mentions);
    QVERIFY(mentioned.uses.value(find(mentioned, "quiet")).contains(find(mentioned, "error")));

    // Member calls prefer members; classes count without parentheses; Go sees its own folder.
    SourceFile shapes;
    shapes.path = QStringLiteral("C:/p/shapes.cpp");
    shapes.text = QStringLiteral("void draw() {}\nclass Box { void draw() {} };\n"
                                 "void use() {\n  Box b;\n  b.draw();\n}\nvoid plain() {\n  draw();\n}\n");
    shapes.symbolsJson = json({{"draw", "function", 1, 1, 0}, {"Box", "class", 2, 2, 0}, {"draw", "method", 2, 2, 1},
                               {"use", "function", 3, 6, 0}, {"plain", "function", 7, 9, 0}});
    Index cpp = build({shapes});
    QList<int> useTargets = cpp.uses.value(find(cpp, "use"));
    QVERIFY(useTargets.contains(find(cpp, "Box")));                           // `Box b;` has no parentheses
    int memberDraw = -1, freeDraw = -1;
    for (const auto &s : cpp.symbols) if (s.name == QLatin1String("draw")) (s.kind == QLatin1String("method") ? memberDraw : freeDraw) = s.id;
    QVERIFY(useTargets.contains(memberDraw) && !useTargets.contains(freeDraw));   // b.draw() -> the method
    QVERIFY(cpp.uses.value(find(cpp, "plain")).contains(freeDraw));               // draw() -> the free function
    SourceFile goA, goB;
    goA.path = QStringLiteral("C:/p/pkg/a.go");
    goA.text = QStringLiteral("package pkg\nfunc A() {\n  B()\n}\n");
    goA.symbolsJson = json({{"A", "function", 2, 4, 0}});
    goB.path = QStringLiteral("C:/p/pkg/b.go");
    goB.text = QStringLiteral("package pkg\nfunc B() {}\n");
    goB.symbolsJson = json({{"B", "function", 2, 2, 0}});
    Index go = build({goA, goB});
    QCOMPARE(go.uses.value(find(go, "A")), (QList<int>{find(go, "B")}));
    // symbolAt tolerates different spellings of the path.
    QCOMPARE(symbolAt(strict, QStringLiteral("c:\\P\\Engine.py"), 4), find(strict, "run"));
}

void EditorTests::extensionManifestCanRequireNewerHost()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir userExtensions;
    QVERIFY(userExtensions.isValid());
    EnvironmentGuard extensionDirectory(
        QByteArrayLiteral("NATIVE_STUDIO_USER_EXTENSION_DIR"), userExtensions.path().toUtf8());
    MainWindow window;
    window.loadServicesNow();
    QString storeDirectory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("extensions/store"));
    if (!QDir(storeDirectory).exists())
        storeDirectory = QDir(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(".."))).filePath(QStringLiteral("extensions/store"));
    // A copy of the graph's manifest that asks for a Native Studio from the far future.
    QTemporaryDir staging;
    QVERIFY(staging.isValid());
    QVERIFY(QFile::copy(QDir(storeDirectory).filePath(QStringLiteral("native_dependency_graph.dll")),
                        staging.filePath(QStringLiteral("native_dependency_graph.dll"))));
    QFile source(QDir(storeDirectory).filePath(QStringLiteral("native_dependency_graph.json")));
    QVERIFY(source.open(QIODevice::ReadOnly));
    QJsonObject manifest = QJsonDocument::fromJson(source.readAll()).object();
    QVERIFY(!manifest.value(QStringLiteral("minHostVersion")).toString().isEmpty());     // the graph declares one
    const QString manifestPath = staging.filePath(QStringLiteral("future.json"));
    manifest.insert(QStringLiteral("minHostVersion"), QStringLiteral("99.0.0"));
    QFile future(manifestPath);
    QVERIFY(future.open(QIODevice::WriteOnly));
    future.write(QJsonDocument(manifest).toJson());
    future.close();
    QString error;
    bool restart = false;
    QVERIFY(!window.extensionManager()->importExtension(manifestPath, &error, &restart));
    QVERIFY2(error.contains(QStringLiteral("99.0.0")) && error.contains(ExtensionManager::hostVersion()), qPrintable(error));
    manifest.insert(QStringLiteral("minHostVersion"), ExtensionManager::hostVersion());   // exactly this version is fine
    QVERIFY(future.open(QIODevice::WriteOnly | QIODevice::Truncate));
    future.write(QJsonDocument(manifest).toJson());
    future.close();
    QVERIFY2(window.extensionManager()->importExtension(manifestPath, &error, &restart), qPrintable(error));
}

void EditorTests::lineDiffMarksAddedModifiedDeleted()
{
    using LineDiff::LineState;
    const auto lines = [](const char *text) { return GitLineInfo::splitLines(QString::fromLatin1(text)); };
    const QStringList base = lines("a\nb\nc\nd\ne\n");
    // identical
    auto same = LineDiff::compute(base, base);
    QVERIFY(same.deletedBefore.isEmpty());
    QCOMPARE(same.states, (QVector<LineState>(5, LineState::Unchanged)));
    QCOMPARE(same.baseLine, (QVector<int>{0, 1, 2, 3, 4}));
    // b changed, f appended, d deleted
    auto r = LineDiff::compute(base, lines("a\nB\nc\ne\nf\n"));
    QCOMPARE(r.states, (QVector<LineState>{LineState::Unchanged, LineState::Modified, LineState::Unchanged,
                                           LineState::Unchanged, LineState::Added}));
    QCOMPARE(r.baseLine, (QVector<int>{0, -1, 2, 4, -1}));
    QVERIFY(r.deletedBefore.contains(3));                  // "d" vanished before "e"
    // inserted in the middle
    r = LineDiff::compute(base, lines("a\nb\nx\ny\nc\nd\ne\n"));
    QCOMPARE(r.states.at(2), LineState::Added);
    QCOMPARE(r.states.at(3), LineState::Added);
    QCOMPARE(r.states.at(4), LineState::Unchanged);
    QVERIFY(r.deletedBefore.isEmpty());
    // everything removed / file emptied at the end / a block replaced by fewer lines
    r = LineDiff::compute(base, {});
    QVERIFY(r.states.isEmpty() && r.deletedBefore.contains(0));
    r = LineDiff::compute(base, lines("a\nb\n"));
    QVERIFY(r.deletedBefore.contains(2));
    r = LineDiff::compute(base, lines("a\nX\ne\n"));
    QCOMPARE(r.states.at(1), LineState::Modified);
    QVERIFY(r.deletedBefore.contains(2));
    // new file
    r = LineDiff::compute({}, lines("x\ny\n"));
    QCOMPARE(r.states, (QVector<LineState>(2, LineState::Added)));
}

void EditorTests::blameParsingAndRelativeTime()
{
    const QByteArray porcelain =
        "1111111111111111111111111111111111111111 1 1 2\n"
        "author Ada Lovelace\nauthor-mail <a@x>\nauthor-time 1700000000\nsummary First engine\nfilename f.txt\n\tline one\n"
        "1111111111111111111111111111111111111111 2 2\n\tline two\n"
        "2222222222222222222222222222222222222222 3 3 1\n"
        "author Grace Hopper\nauthor-time 1700100000\nsummary Add compiler\nfilename f.txt\n\tline three\n";
    const auto blame = GitLineInfo::parseBlame(porcelain);
    QCOMPARE(blame.size(), 3);
    QCOMPARE(blame.at(0).author, QStringLiteral("Ada Lovelace"));
    QCOMPARE(blame.at(1).author, QStringLiteral("Ada Lovelace"));      // repeated commit reuses its details
    QCOMPARE(blame.at(1).summary, QStringLiteral("First engine"));
    QCOMPARE(blame.at(2).author, QStringLiteral("Grace Hopper"));
    QCOMPARE(blame.at(2).commit, QStringLiteral("22222222"));
    const QDateTime now = QDateTime::fromSecsSinceEpoch(1'800'000'000);
    QCOMPARE(GitLineInfo::relativeTime(now.addSecs(-10), now), QStringLiteral("just now"));
    QCOMPARE(GitLineInfo::relativeTime(now.addSecs(-3600), now), QStringLiteral("1 hour ago"));
    QCOMPARE(GitLineInfo::relativeTime(now.addDays(-3), now), QStringLiteral("3 days ago"));
    QCOMPARE(GitLineInfo::relativeTime(now.addDays(-400), now), QStringLiteral("1 year ago"));
}

void EditorTests::editorShowsGitMarkersAndBlame()
{
    if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) QSKIP("git is not installed");
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir repo;
    QVERIFY(repo.isValid());
    const auto git = [&repo](const QStringList &arguments) {
        QProcess process;
        process.setWorkingDirectory(repo.path());
        process.start(QStringLiteral("git"), arguments);
        return process.waitForFinished(20000) && process.exitCode() == 0;
    };
    QVERIFY(git({"init", "-q"}));
    QVERIFY(git({"config", "user.name", "Test Author"}));
    QVERIFY(git({"config", "user.email", "t@example.com"}));
    QVERIFY(git({"config", "core.autocrlf", "false"}));
    const QString file = repo.filePath(QStringLiteral("sample.txt"));
    {
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("one\ntwo\nthree\nfour\n");
    }
    QVERIFY(git({"add", "sample.txt"}));
    QVERIFY(git({"commit", "-q", "-m", "Initial lines"}));

    QSettings().setValue(QStringLiteral("extensions/settings/dev.nativestudio.git/inline_blame"), true);   // blame is off by default
    CodeEditor editor;
    editor.resize(600, 300);
    editor.show();
    QVERIFY(editor.loadFromFile(file));
    // Committed text: nothing marked, and blame names the author on the cursor line.
    QTRY_VERIFY_WITH_TIMEOUT(editor.inlineBlameText().contains(QStringLiteral("Test Author")), 30000);
    QVERIFY(editor.inlineBlameText().contains(QStringLiteral("Initial lines")));
    QVERIFY(editor.gitDiff().deletedBefore.isEmpty());
    // Edit: change line 2, add a line at the end.
    editor.setPlainText(QStringLiteral("one\nTWO\nthree\nfour\nfive"));
    QTRY_VERIFY_WITH_TIMEOUT(editor.gitDiff().states.size() == 5
                             && editor.gitDiff().states.at(1) == LineDiff::LineState::Modified, 3000);
    QCOMPARE(editor.gitDiff().states.at(4), LineDiff::LineState::Added);
    QTextCursor cursor(editor.document()->findBlockByNumber(1));
    editor.setTextCursor(cursor);
    QVERIFY(editor.inlineBlameText().contains(QStringLiteral("uncommitted")));
    // The gutter and viewport paint without trouble with markers present.
    QVERIFY(!editor.grab().isNull());
    // Setting off: no markers and no blame.
    QSettings().setValue(QStringLiteral("extensions/settings/dev.nativestudio.git/change_markers"), false);
    QSettings().setValue(QStringLiteral("extensions/settings/dev.nativestudio.git/inline_blame"), false);
    editor.reloadSettings();
    QTRY_VERIFY_WITH_TIMEOUT(editor.gitDiff().states.isEmpty(), 3000);
    QVERIFY(editor.inlineBlameText().isEmpty());
    // A file outside any repository is simply unmarked.
    QTemporaryDir plain;
    QFile other(plain.filePath(QStringLiteral("x.txt")));
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write("x\n");
    other.close();
    QSettings().setValue(QStringLiteral("extensions/settings/dev.nativestudio.git/change_markers"), true);
    editor.reloadSettings();
    QVERIFY(editor.loadFromFile(other.fileName()));
    QTest::qWait(600);
    QVERIFY(editor.gitDiff().states.isEmpty());
}

void EditorTests::formattingOnSaveKeepsCursorAndScroll()
{
    ApplicationSettingsGuard applicationSettings;
    MainWindow window;
    window.show();
    auto *editor = activeEditorOf(window);
    QVERIFY(editor != nullptr);
    QString text;
    for (int line = 0; line < 120; ++line) text += QStringLiteral("line %1   \n").arg(line);   // trailing spaces to tidy
    editor->setPlainText(text);
    QTextCursor cursor(editor->document()->findBlockByNumber(40));
    cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, 3);
    editor->setTextCursor(cursor);
    editor->ensureCursorVisible();
    const int scroll = editor->verticalScrollBar()->value();
    QString tidy;
    for (int line = 0; line < 120; ++line) tidy += QStringLiteral("line %1\n").arg(line);
    QVERIFY(window.replaceExtensionDocument(tidy));
    QCOMPARE(editor->toPlainText(), tidy);
    QCOMPARE(editor->textCursor().blockNumber(), 40);
    QCOMPARE(editor->textCursor().positionInBlock(), 3);
    QCOMPARE(editor->verticalScrollBar()->value(), scroll);
    editor->document()->undo();                                   // one undo step restores the original
    QCOMPARE(editor->toPlainText(), text);
    // A change in the number of lines (e.g. blank lines added or trimmed) keeps the cursor on its line.
    const QString shorter = tidy.left(tidy.indexOf(QStringLiteral("line 5\n"))) + tidy.mid(tidy.indexOf(QStringLiteral("line 6\n")));
    QVERIFY(window.replaceExtensionDocument(shorter));
    QCOMPARE(editor->toPlainText(), shorter);
    QCOMPARE(editor->textCursor().blockNumber(), 40);
    QVERIFY(window.replaceExtensionDocument(text));
    // Appending a final newline (what Code Tidy does to "after") must not touch the existing text.
    editor->setPlainText(QStringLiteral("after"));
    QVERIFY(window.replaceExtensionDocument(QStringLiteral("after\n")));
    QCOMPARE(editor->toPlainText(), QStringLiteral("after\n"));
    QVERIFY(window.replaceExtensionDocument(QStringLiteral("a\nafter\n")));
    QCOMPARE(editor->toPlainText(), QStringLiteral("a\nafter\n"));
    editor->setPlainText(text);
    // Identical text is a no-op.
    QVERIFY(window.replaceExtensionDocument(text));
    QCOMPARE(editor->toPlainText(), text);
}

void EditorTests::sessionIsSavedAsFileAndWhileWorking()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir project;
    for (const char *name : {"a.py", "b.py"}) {
        QFile file(project.filePath(QString::fromLatin1(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x = 1\n");
    }
    QFile::remove(MainWindow::sessionFilePath());
    {
        MainWindow window;
        window.show();
        window.restoreSessionDeferred();                     // starts autosave (nothing saved to restore yet)
        QTRY_VERIFY_WITH_TIMEOUT(window.sessionAutosaveActive(), 2000);
        window.openProject(project.path());
        window.openFile(project.filePath(QStringLiteral("a.py")));
        window.openFile(project.filePath(QStringLiteral("b.py")));
        // No close: the session must already be on disk shortly after the tabs changed.
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(MainWindow::sessionFilePath()), 6000);
        QFile file(MainWindow::sessionFilePath());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray json = file.readAll();
        QTRY_VERIFY_WITH_TIMEOUT(json.contains("b.py") || [&] {
            QFile again(MainWindow::sessionFilePath());
            return again.open(QIODevice::ReadOnly) && again.readAll().contains("b.py");
        }(), 6000);
    }
    MainWindow restored;
    restored.restoreSessionDeferred();
    bool foundB = false;
    QTRY_VERIFY_WITH_TIMEOUT(([&] {
        for (int index = 0; index < restored.editorTabs()->count(); ++index) {
            auto *editor = qobject_cast<CodeEditor *>(restored.editorTabs()->widget(index));
            if (editor && editor->filePath().endsWith(QStringLiteral("b.py"))) foundB = true;
        }
        return foundB;
    })(), 4000);
}

void EditorTests::gitDecorationsCanBeToggledFromViewMenu()
{
    ApplicationSettingsGuard applicationSettings;
    MainWindow window;
    auto *markers = window.findChild<QAction *>(QStringLiteral("toggleGitMarkersAction"));
    auto *blame = window.findChild<QAction *>(QStringLiteral("toggleGitBlameAction"));
    QVERIFY(markers && blame);
    QVERIFY(markers->isChecked());                   // markers on, blame off by default
    QVERIFY(!blame->isChecked());
    auto *editor = activeEditorOf(window);
    QVERIFY(editor != nullptr);
    QVERIFY(editor->gitMarkersEnabled());
    blame->trigger();
    QVERIFY(QSettings().value(QStringLiteral("extensions/settings/dev.nativestudio.git/inline_blame")).toBool());
    markers->trigger();
    QVERIFY(!QSettings().value(QStringLiteral("extensions/settings/dev.nativestudio.git/change_markers"), true).toBool());
    QVERIFY(!editor->gitMarkersEnabled());
    markers->trigger();
    QVERIFY(editor->gitMarkersEnabled());
}

void EditorTests::releaseIndexKeepsHistoryForOlderHosts()
{
    const QString platform = ReleaseCatalog::platformKey();
    const auto binary = [&platform](const char *file) {
        return QJsonObject{{platform, QJsonObject{{"file", QString::fromLatin1(file)}, {"sha256", QString(64, QLatin1Char('a'))},
                                                  {"installAs", QStringLiteral("language_x.dll")}}}};
    };
    QJsonObject entry{{"id", "dev.x"}, {"name", "X"}, {"version", "3.0.0"}, {"minHostVersion", "0.30.0"},
                      {"binaries", binary("language_x.dll")},
                      {"history", QJsonArray{QJsonObject{{"version", "2.0.0"}, {"minHostVersion", "0.20.0"}, {"binaries", binary("x-2.0.0.dll")}},
                                             QJsonObject{{"version", "2.5.0"}, {"minHostVersion", "0.25.0"}, {"binaries", binary("x-2.5.0.dll")}},
                                             QJsonObject{{"version", "1.0.0"}, {"binaries", binary("x-1.0.0.dll")}}}}};
    const auto fileOf = [&platform](const QJsonObject &resolved) {
        return resolved.value(QStringLiteral("binaries")).toObject().value(platform).toObject().value(QStringLiteral("file")).toString();
    };
    // New enough host: the newest. Older hosts: the newest version they can run. Very old: no minimum at all.
    QCOMPARE(resolveVersionFile(entry, QStringLiteral("0.30.0"), fileOf), QStringLiteral("language_x.dll"));
    QCOMPARE(resolveVersionFile(entry, QStringLiteral("0.26.1"), fileOf), QStringLiteral("x-2.5.0.dll"));
    QCOMPARE(resolveVersionFile(entry, QStringLiteral("0.20.0"), fileOf), QStringLiteral("x-2.0.0.dll"));
    QCOMPARE(resolveVersionFile(entry, QStringLiteral("0.1.0"), fileOf), QStringLiteral("x-1.0.0.dll"));
    QCOMPARE(ReleaseCatalog::resolveVersion(entry, QStringLiteral("0.26.1")).value(QStringLiteral("version")).toString(),
             QStringLiteral("2.5.0"));
    QVERIFY(!ReleaseCatalog::resolveVersion(entry, QStringLiteral("0.26.1")).contains(QStringLiteral("history")));
    // Nothing fits (no history): the entry itself, so the store can say "Needs Native Studio X".
    QJsonObject lonely = entry;
    lonely.remove(QStringLiteral("history"));
    QCOMPARE(fileOf(ReleaseCatalog::resolveVersion(lonely, QStringLiteral("0.1.0"))), QStringLiteral("language_x.dll"));
    // installAs lets a versioned release file install under the plain plugin name.
    ReleaseCatalog::ReleaseInfo release;
    release.tag = QStringLiteral("plugins-v2");
    release.assetUrls.insert(QStringLiteral("x-2.5.0.dll"), QStringLiteral("https://example.invalid/x"));
    const auto asset = ReleaseCatalog::platformAsset(
        ReleaseCatalog::resolveVersion(entry, QStringLiteral("0.26.1")).value(QStringLiteral("binaries")).toObject(), release);
    QVERIFY(asset.isValid());
    QCOMPARE(asset.installAs, QStringLiteral("language_x.dll"));
    // The update checker offers the version this host can run, not one it cannot.
    const QJsonObject index{{"plugins", QJsonArray{QJsonObject{{"id", "dev.x"}, {"name", "X"}, {"version", "3.0.0"},
        {"minHostVersion", "999.0.0"}, {"binaries", binary("language_x-windows.dll")},
        {"history", QJsonArray{QJsonObject{{"version", "2.0.0"}, {"binaries", binary("x-2.0.0.dll")}}}}}}}};
    QVERIFY(UpdateChecker::comparePlugins(index, {QStringLiteral("language_x.dll")}, {QStringLiteral("2.0.0")}).plugins.isEmpty());
    QCOMPARE(UpdateChecker::comparePlugins(index, {QStringLiteral("language_x.dll")}, {QStringLiteral("1.0.0")}).plugins.size(), 1);
}

void EditorTests::editorAreaViewReopensInEditorArea()
{
    ApplicationSettingsGuard applicationSettings;
    QTemporaryDir userExtensions;
    QVERIFY(userExtensions.isValid());
    EnvironmentGuard extensionDirectory(
        QByteArrayLiteral("NATIVE_STUDIO_USER_EXTENSION_DIR"), userExtensions.path().toUtf8());
    MainWindow window;
    window.loadServicesNow();
    QString storeDirectory = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("extensions/store"));
    if (!QDir(storeDirectory).exists())
        storeDirectory = QDir(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(".."))).filePath(QStringLiteral("extensions/store"));
    QString importError;
    bool restartRequired = false;
    QVERIFY2(window.extensionManager()->importExtension(
        QDir(storeDirectory).filePath(QStringLiteral("native_dependency_graph.json")), &importError, &restartRequired),
        qPrintable(importError));
    QVERIFY(!restartRequired);

    const int before = window.editorTabs()->count();
    QVERIFY(window.showExtensionView(QStringLiteral("dependency.graph")));
    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("dependencyGraphDock"));
    QVERIFY(dock != nullptr);
    QCOMPARE(window.editorTabs()->count(), before + 1);          // opens in the editor area
    QVERIFY(dock->isHidden());
    // Close the tab, open it again: it must come back as an editor tab, not as a side/bottom dock.
    emit window.editorTabs()->tabCloseRequested(window.editorTabs()->currentIndex());
    QCOMPARE(window.editorTabs()->count(), before);
    QVERIFY(dock->isHidden());
    QVERIFY(window.showExtensionView(QStringLiteral("dependency.graph")));
    QCOMPARE(window.editorTabs()->count(), before + 1);
    QVERIFY(dock->isHidden());
    // Already open: shown again just selects that tab.
    window.editorTabs()->setCurrentIndex(0);
    QVERIFY(window.showExtensionView(QStringLiteral("dependency.graph")));
    QCOMPARE(window.editorTabs()->count(), before + 1);
    QCOMPARE(window.editorTabs()->currentIndex(), before);
}

void EditorTests::symbolRangesFindBodies()
{
    const auto symbol = [](const char *name, int line, int column = 0) {
        CodeSymbol s;
        s.name = QString::fromLatin1(name);
        s.kind = QStringLiteral("function");
        s.line = line;
        s.column = column;
        return s;
    };
    const QString cpp = QStringLiteral(
        "int a(int x) {\n  if (x) {\n    return 1; // }\n  }\n  return \"}\"[0];\n}\n"      // 0..5
        "int decl(int);\n"                                                                  // 6
        "class K {\n public:\n  void m(\n      int y) {\n  }\n};\n"                          // 7..12
        "int after() { return 0; }\n");                                                     // 13
    const QList<int> ends = SymbolRanges::endLines(cpp, {symbol("a", 0), symbol("decl", 6), symbol("K", 7),
                                                         symbol("m", 9), symbol("after", 13)});
    QCOMPARE(ends, (QList<int>{5, 6, 12, 11, 13}));

    const QString python = QStringLiteral(
        "def outer():\n    x = 1\n\n    def inner():\n        return x\n\n    return inner\n\nvalue = 3\n");
    const QList<int> pyEnds = SymbolRanges::endLines(python, {symbol("outer", 0), symbol("inner", 3)});
    QCOMPARE(pyEnds, (QList<int>{6, 4}));

    QVERIFY(SymbolRanges::isCodeKind(QStringLiteral("method")));
    QVERIFY(SymbolRanges::isCodeKind(QStringLiteral("enum_class")));
    QVERIFY(!SymbolRanges::isCodeKind(QStringLiteral("macro")));
    QVERIFY(SymbolRanges::endLines(QString{}, {}).isEmpty());
}

void EditorTests::dependencyAnalyzerLinksSymbols()
{
    using namespace DependencyAnalyzer;
    const auto json = [](std::initializer_list<std::tuple<const char *, const char *, int, int>> items) {
        QJsonArray array;
        for (const auto &[name, kind, line, end] : items)
            array.push_back(QJsonObject{{QStringLiteral("name"), QString::fromLatin1(name)},
                                        {QStringLiteral("kind"), QString::fromLatin1(kind)},
                                        {QStringLiteral("line"), line}, {QStringLiteral("endLine"), end},
                                        {QStringLiteral("depth"), 0}});
        return QJsonDocument(array).toJson(QJsonDocument::Compact);
    };
    SourceFile geometry;
    geometry.path = QStringLiteral("C:/p/geometry.cpp");
    geometry.text = QStringLiteral(
        "double square(double x) {\n  return x * x; // calls helper() only in a comment\n}\n"    // 1-3
        "class Circle {\n  double area(double r) {\n    return 3.14 * square(r);\n  }\n};\n"      // 4-8
        "double total(double r) {\n  Circle c;\n  return c.area(r) + square(r) + \"square\";\n}\n"); // 9-12
    geometry.symbolsJson = json({{"square", "function", 1, 3}, {"Circle", "class", 4, 8}, {"area", "function", 5, 7},
                                 {"total", "function", 9, 12}, {"MAX", "macro", 13, 13}});
    SourceFile app;
    app.path = QStringLiteral("C:/p/app.py");
    app.text = QStringLiteral("from geometry import total, Circle\ndef main():\n    # total is mentioned in a comment\n    print(total(2))\n    return Circle\n");
    app.symbolsJson = json({{"main", "function", 2, 5}});

    SourceFile again = geometry;                                              // same file, spelled differently
    again.path = QStringLiteral("C:\\P\\Geometry.cpp");
    QCOMPARE(build({geometry, app, again}).symbols.size(), 5);
    const Index index = build({geometry, app});
    QCOMPARE(index.symbols.size(), 5);          // the macro is not a code symbol
    const auto id = [&index](const char *name) {
        for (const auto &s : index.symbols) if (s.name == QLatin1String(name)) return s.id;
        return -1;
    };
    const int square = id("square"), circle = id("Circle"), area = id("area"), total = id("total"), mainFn = id("main");
    QVERIFY(square >= 0 && circle >= 0 && area >= 0 && total >= 0 && mainFn >= 0);
    QCOMPARE(index.uses.value(area), (QList<int>{square}));
    QCOMPARE(index.uses.value(total), (QList<int>{square, circle, area}));     // strings/comments ignored
    QCOMPARE(index.uses.value(mainFn), (QList<int>{circle, total}));            // '#' comment ignored in .py
    QVERIFY(!index.uses.value(circle).contains(area));                          // members are not dependencies
    QVERIFY(index.uses.value(circle).contains(square));                         // but what they use is
    QVERIFY(index.usedBy.value(square).contains(total));
    QVERIFY(!index.uses.value(square).contains(square));
    QCOMPARE(symbolAt(index, geometry.path, 6), area);                          // innermost wins over the class
    QCOMPARE(symbolAt(index, geometry.path, 8), circle);
    QCOMPARE(symbolAt(index, geometry.path, 13), -1);

    const Graph both = subgraph(index, total, 1, Direction::Both);
    QSet<int> shown;
    for (const auto &n : both.nodes) shown.insert(n.id);
    QCOMPARE(shown, (QSet<int>{total, square, circle, area, mainFn}));
    for (const auto &n : both.nodes) {
        if (n.id == mainFn) QCOMPARE(n.layer, -1);
        if (n.id == square) QCOMPARE(n.layer, 1);
    }
    const Graph usesOnly = subgraph(index, mainFn, 2, Direction::Uses);
    QSet<int> reach;
    for (const auto &n : usesOnly.nodes) reach.insert(n.id);
    QVERIFY(reach.contains(square));                                            // main -> total -> square
    const Graph usedByOnly = subgraph(index, square, 1, Direction::UsedBy);
    QCOMPARE(usedByOnly.nodes.size(), 1 + index.usedBy.value(square).size());
    QVERIFY(subgraph(index, 99, 1, Direction::Both).nodes.isEmpty());
    QVERIFY(subgraph(index, total, 5, Direction::Both, 3).truncated);
}

void EditorTests::hostExposesSymbolsAndProjectFiles()
{
    ApplicationSettingsGuard settingsGuard;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("shapes.cpp"));
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("double square(double x) {\n  return x * x;\n}\n\nvoid use() {\n  square(2);\n}\n");
    }
    QTemporaryDir outside;
    QFile secret(outside.filePath(QStringLiteral("secret.cpp")));
    QVERIFY(secret.open(QIODevice::WriteOnly));
    secret.write("int hidden() { return 1; }\n");
    secret.close();

    MainWindow window;
    QSignalSpy loaded(&window, &MainWindow::servicesLoaded);
    window.startDeferredServices();
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 8000);
    window.openProject(dir.path());

    const QJsonArray symbols = window.symbolsForExtension(source);
    QCOMPARE(symbols.size(), 2);
    QCOMPARE(symbols.at(0).toObject().value(QStringLiteral("name")).toString(), QStringLiteral("square"));
    QCOMPARE(symbols.at(0).toObject().value(QStringLiteral("line")).toInt(), 1);
    QCOMPARE(symbols.at(0).toObject().value(QStringLiteral("endLine")).toInt(), 3);
    QCOMPARE(symbols.at(1).toObject().value(QStringLiteral("endLine")).toInt(), 7);
    QVERIFY(window.projectFilesForExtension().contains(source));
    QVERIFY(window.projectFileText(source).contains(QStringLiteral("square")));
    QVERIFY(window.projectFileText(secret.fileName()).isEmpty());               // outside the project
    QVERIFY(window.projectFileText(dir.filePath(QStringLiteral("../../etc/passwd"))).isEmpty());
    QVERIFY(window.symbolsForExtension(secret.fileName()).isEmpty());

    const QString pyPath = dir.filePath(QStringLiteral("log.py"));
    {
        QFile file(pyPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("def error(message):\r\n    print(message)\r\n    with open('e.log', 'a') as f:\r\n        f.write(message)\r\n\r\nclass Log:\r\n    def info(self):\r\n        error('x')\r\n");
    }
    const QJsonArray pySymbols = window.symbolsForExtension(pyPath);
    QCOMPARE(pySymbols.size(), 3);
    QCOMPARE(pySymbols.at(0).toObject().value(QStringLiteral("kind")).toString(), QStringLiteral("function"));
    QCOMPARE(pySymbols.at(0).toObject().value(QStringLiteral("endLine")).toInt(), 4);
    QCOMPARE(pySymbols.at(1).toObject().value(QStringLiteral("endLine")).toInt(), 8);
    QCOMPARE(pySymbols.at(2).toObject().value(QStringLiteral("endLine")).toInt(), 8);

    window.openFile(source);                                                    // unsaved edits are visible
    activeEditorOf(window)->moveCursor(QTextCursor::End);
    activeEditorOf(window)->insertPlainText(QStringLiteral("\nint added() { return 2; }\n"));
    QVERIFY(window.projectFileText(source).contains(QStringLiteral("added")));
    QCOMPARE(window.symbolsForExtension(QString{}).size(), 3);                  // "" = the active editor
    int line = 0, column = 0;
    QVERIFY(window.activeCursor(&line, &column));
    QVERIFY(line >= 8);
}

void EditorTests::dependencyGraphExtensionShowsGraph()
{
    ApplicationSettingsGuard settingsGuard;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = dir.filePath(QStringLiteral("shapes.cpp"));
    {
        QFile file(source);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("double square(double x) {\n  return x * x;\n}\n\n"
                   "double cube(double x) {\n  return square(x) * x;\n}\n\n"
                   "double total(double x) {\n  return cube(x) + square(x);\n}\n");
    }
    MainWindow window;
    QSignalSpy loaded(&window, &MainWindow::servicesLoaded);
    window.startDeferredServices();
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 8000);
    window.openProject(dir.path());
    window.openFile(source);
    QTextCursor cursor(activeEditorOf(window)->document()->findBlockByNumber(5));   // inside cube()
    activeEditorOf(window)->setTextCursor(cursor);

    QLibrary library(QStringLiteral(QT_TESTCASE_BUILDDIR "/extensions/store/native_dependency_graph"));
    QVERIFY2(library.load(), qPrintable(library.errorString()));
    const auto entry = reinterpret_cast<NsExtensionEntryFunction>(library.resolve("ns_extension_entry"));
    QVERIFY(entry != nullptr);
    const NsExtensionDescriptor *descriptor = entry();

    // The extension talks to the real window through the same data the ExtensionManager exposes.
    static MainWindow *hostWindow = nullptr;
    hostWindow = &window;
    struct Captured { NsViewSpec view{}; QByteArray viewId, commandId; NsCommandSpec command{}; } captured;
    static Captured *capture = nullptr;
    capture = &captured;
    static const auto copyFn = [](const QByteArray &bytes, char *buffer, size_t capacity) -> size_t {
        if (buffer && capacity >= size_t(bytes.size())) std::memcpy(buffer, bytes.constData(), size_t(bytes.size()));
        return size_t(bytes.size());
    };
    NsHostApi api{};
    api.struct_size = sizeof(NsHostApi);
    api.abi_version = NS_EXTENSION_ABI_VERSION;
    api.register_command = [](void *, NsExtensionHandle, const NsCommandSpec *command) -> int32_t {
        capture->command = *command;
        capture->commandId = QByteArray(command->id.data, qsizetype(command->id.size));
        return 1;
    };
    api.register_view = [](void *, NsExtensionHandle, const NsViewSpec *view) -> int32_t {
        capture->view = *view;
        capture->viewId = QByteArray(view->id.data, qsizetype(view->id.size));
        return 1;
    };
    api.show_view = [](void *, NsStringView) -> int32_t { return 1; };
    api.show_message = [](void *, NsStringView, uint32_t) {};
    api.get_active_document_path = [](void *, char *b, size_t c) -> size_t { return copyFn(hostWindow->activeFilePath().toUtf8(), b, c); };
    api.get_active_cursor = [](void *, uint32_t *l, uint32_t *col) -> int32_t {
        int line = 0, column = 0;
        if (!hostWindow->activeCursor(&line, &column)) return 0;
        *l = uint32_t(line); *col = uint32_t(column);
        return 1;
    };
    api.get_document_symbols = [](void *, NsStringView p, char *b, size_t c) -> size_t {
        return copyFn(QJsonDocument(hostWindow->symbolsForExtension(QString::fromUtf8(p.data, qsizetype(p.size)))).toJson(QJsonDocument::Compact), b, c);
    };
    api.list_project_files = [](void *, char *b, size_t c) -> size_t {
        QStringList files = hostWindow->projectFilesForExtension();
        // The same files again, spelled differently (as a project scan and an editor can disagree).
        const QStringList original = files;
        for (const QString &file : original) files.push_back(QDir::toNativeSeparators(file).toUpper().replace(QLatin1Char('\\'), QLatin1Char('/')));
        return copyFn(QJsonDocument(QJsonArray::fromStringList(files)).toJson(QJsonDocument::Compact), b, c);
    };
    api.read_project_file = [](void *, NsStringView p, char *b, size_t c) -> size_t {
        return copyFn(hostWindow->projectFileText(QString::fromUtf8(p.data, qsizetype(p.size))).toUtf8(), b, c);
    };
    static QHash<QString, QString> extensionSettings;
    extensionSettings.clear();
    static QStringList settingKeys;
    static QString unsafeLabel;
    static int unsafeMinimum = 0;
    settingKeys.clear();
    api.register_settings_page = [](void *, NsExtensionHandle, const NsSettingsPageSpec *page) -> int32_t {
        for (size_t i = 0; i < page->setting_count; ++i) {
            settingKeys << QString::fromUtf8(page->settings[i].key.data, qsizetype(page->settings[i].key.size));
            if (i == 1) {
                unsafeLabel = QString::fromUtf8(page->settings[i].label.data, qsizetype(page->settings[i].label.size));
                unsafeMinimum = int(page->settings[i].minimum);
            }
        }
        return 1;
    };
    api.get_extension_setting = [](void *, NsExtensionHandle, NsStringView key, char *b, size_t c) -> size_t {
        return copyFn(extensionSettings.value(QString::fromUtf8(key.data, qsizetype(key.size))).toUtf8(), b, c);
    };
    static QString revealed;
    revealed.clear();
    api.reveal_file_line = [](void *, NsStringView p, uint32_t line) -> int32_t {
        revealed = QStringLiteral("%1:%2").arg(QFileInfo(QString::fromUtf8(p.data, qsizetype(p.size))).fileName()).arg(line);
        return 1;
    };
    QCOMPARE(descriptor->activate(descriptor->extension_context, &api, reinterpret_cast<NsExtensionHandle>(quintptr(1))), 0);
    QCOMPARE(settingKeys, (QStringList{"unsafe_deep_graphs", "unsafe_max_depth", "unsafe_max_nodes",
                                       "imports_only"}));
    QVERIFY(unsafeLabel.contains(QStringLiteral("unsafe")));
    QCOMPARE(unsafeMinimum, 7);
    QCOMPARE(captured.viewId, QByteArray("dependency.graph"));
    QCOMPARE(captured.view.default_location, uint32_t(NS_VIEW_LOCATION_EDITOR));
    QCOMPARE(captured.commandId, QByteArray("dev.nativestudio.dependency_graph.show"));

    QWidget parent;
    parent.resize(900, 500);
    parent.show();
    auto *created = static_cast<QWidget *>(captured.view.create(captured.view.user_data, &parent, NsStringView{}));
    QVERIFY(created != nullptr);
    created->setParent(&parent);
    created->resize(900, 500);
    created->show();
    captured.command.callback(captured.command.user_data, nullptr);             // "Show Dependency Graph"

    auto *title = created->findChild<QLabel *>(QStringLiteral("dependencyGraphTitle"));
    auto *status = created->findChild<QLabel *>(QStringLiteral("dependencyGraphStatus"));
    auto *view = created->findChild<QGraphicsView *>(QStringLiteral("dependencyGraphView"));
    QVERIFY(title && status && view);
    QVERIFY2(title->text().contains(QStringLiteral("cube")), qPrintable(title->text()));
    QVERIFY2(status->text().contains(QStringLiteral("3 symbols, 3 links")), qPrintable(status->text()));
    QVERIFY2(status->text().contains(QStringLiteral("showing 3 nodes, 2 links")), qPrintable(status->text()));
    QVERIFY(created->grab().toImage().width() > 0);

    // The graph starts fitted to the view, follows resizes, and stops following once the user zooms.
    const QRectF visibleScene = view->mapToScene(view->viewport()->rect()).boundingRect();
    QVERIFY(visibleScene.contains(view->scene()->itemsBoundingRect()));
    const double fitted = view->transform().m11();
    created->findChild<QPushButton *>(QStringLiteral("dependencyGraphZoomIn"))->click();
    QVERIFY(view->transform().m11() > fitted * 1.2);
    QWheelEvent wheel(QPointF(view->viewport()->rect().center()), QPointF(), QPoint(), QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    const double beforeWheel = view->transform().m11();
    QApplication::sendEvent(view->viewport(), &wheel);
    QVERIFY(view->transform().m11() < beforeWheel);                              // wheel down zooms out
    created->resize(1200, 700);
    QVERIFY(qFuzzyCompare(view->transform().m11() / beforeWheel, view->transform().m11() / beforeWheel));
    created->findChild<QPushButton *>(QStringLiteral("dependencyGraphFit"))->click();
    QVERIFY(qAbs(view->transform().m11() - fitted) / fitted < 0.6);
    const double afterFit = view->transform().m11();
    created->resize(700, 400);
    QTRY_VERIFY(view->transform().m11() < afterFit);                             // refits when resized

    // Dragging pans the view (from empty space and from a node), even while the graph is fitted,
    // and a drag that starts on a node is not a click on it.
    const auto panBy = [&](QPoint from, QPoint to) {
        const int h = view->horizontalScrollBar()->value();
        const int v = view->verticalScrollBar()->value();
        QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(view->viewport(), from + (to - from) / 2);
        QTest::mouseMove(view->viewport(), to);
        QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, to);
        return view->horizontalScrollBar()->value() != h || view->verticalScrollBar()->value() != v;
    };
    revealed.clear();
    QVERIFY(panBy(QPoint(20, view->viewport()->height() - 20), QPoint(120, view->viewport()->height() - 70)));
    QGraphicsItem *firstNode = nullptr;
    for (QGraphicsItem *item : view->scene()->items())
        if (item->toolTip().startsWith(QStringLiteral("function cube"))) firstNode = item;
    QVERIFY(firstNode != nullptr);
    const QPoint onNode = view->mapFromScene(firstNode->sceneBoundingRect().center());
    QVERIFY(panBy(onNode, onNode + QPoint(-60, 40)));
    QTest::qWait(QApplication::doubleClickInterval() + 200);
    QVERIFY2(revealed.isEmpty(), "dragging a node must not reveal it");
    // Zoom keeps the point under the cursor where it was.
    const QPoint anchorPoint(view->viewport()->width() / 3, view->viewport()->height() / 3);
    const QPointF sceneBefore = view->mapToScene(anchorPoint);
    QWheelEvent zoomWheel(QPointF(anchorPoint), QPointF(), QPoint(), QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(view->viewport(), &zoomWheel);
    QVERIFY(QLineF(view->mapToScene(anchorPoint), sceneBefore).length() < 3.0);
    created->findChild<QPushButton *>(QStringLiteral("dependencyGraphFit"))->click();

    // Right-clicking a node fades everything except it and its chain of connections to the root.
    const auto nodeNamed = [&](const char *prefix) {
        QGraphicsItem *found = nullptr;
        for (QGraphicsItem *item : view->scene()->items())
            if (item->toolTip().startsWith(QString::fromLatin1(prefix))) found = item;
        return found;
    };
    QGraphicsItem *squareNode = nodeNamed("function square");
    QGraphicsItem *cubeNode = nodeNamed("function cube");
    QGraphicsItem *totalNode = nodeNamed("function total");
    QVERIFY(squareNode && cubeNode && totalNode);
    const QPoint squareAt = view->mapFromScene(squareNode->sceneBoundingRect().center());
    QTest::mouseClick(view->viewport(), Qt::RightButton, Qt::NoModifier, squareAt);
    QCOMPARE(squareNode->opacity(), 1.0);
    QCOMPARE(cubeNode->opacity(), 1.0);                                         // the root
    QVERIFY(totalNode->opacity() < 0.5);                                        // not on square's path
    int lit = 0, faded = 0;
    for (QGraphicsItem *item : view->scene()->items()) {
        if (!item->toolTip().isEmpty() || item == squareNode) continue;
        (item->opacity() == 1.0 ? lit : faded)++;
    }
    QVERIFY(lit >= 1 && faded >= 1);                                            // the square->cube edge lit, the other faded
    QTest::mouseClick(view->viewport(), Qt::RightButton, Qt::NoModifier, squareAt);   // again: clears
    QCOMPARE(totalNode->opacity(), 1.0);
    QTest::mouseClick(view->viewport(), Qt::RightButton, Qt::NoModifier, squareAt);
    QVERIFY(totalNode->opacity() < 0.5);
    QTest::mouseClick(view->viewport(), Qt::RightButton, Qt::NoModifier, QPoint(20, view->viewport()->height() - 20));
    QCOMPARE(totalNode->opacity(), 1.0);                                        // empty space clears

    // Depth is a drop-down (a spin box's buttons were unreachable); a deeper graph shows more nodes.
    auto *depthBox = created->findChild<QComboBox *>(QStringLiteral("dependencyGraphDepth"));
    QVERIFY(depthBox != nullptr);
    QCOMPARE(depthBox->count(), 6);
    depthBox->setCurrentIndex(0);                                              // depth 1: cube, square, total
    QVERIFY2(status->text().contains(QStringLiteral("showing 3 nodes")), qPrintable(status->text()));
    depthBox->setCurrentIndex(3);
    QVERIFY2(status->text().contains(QStringLiteral("showing 3 nodes")), qPrintable(status->text()));
    depthBox->setCurrentIndex(1);
    // Unsafe mode (off by default) offers deeper graphs, each marked as unsafe.
    QCOMPARE(depthBox->itemText(depthBox->count() - 1), QStringLiteral("Depth 6"));
    extensionSettings.insert(QStringLiteral("unsafe_deep_graphs"), QStringLiteral("true"));
    extensionSettings.insert(QStringLiteral("unsafe_max_depth"), QStringLiteral("12"));
    captured.command.callback(captured.command.user_data, nullptr);
    QCOMPARE(depthBox->count(), 12);
    QCOMPARE(depthBox->itemText(11), QString::fromUtf8("\xE2\x9A\xA0 Depth 12"));        // warning symbol, no extra text
    QVERIFY(depthBox->view()->minimumWidth() >= depthBox->fontMetrics().horizontalAdvance(depthBox->itemText(11)));
    QCOMPARE(depthBox->itemText(5), QStringLiteral("Depth 6"));
    QVERIFY2(status->text().contains(QStringLiteral("unsafe limits on")), qPrintable(status->text()));
    depthBox->setCurrentIndex(9);
    QVERIFY2(status->text().contains(QStringLiteral("showing 3 nodes")), qPrintable(status->text()));
    extensionSettings.insert(QStringLiteral("unsafe_max_depth"), QStringLiteral("999"));   // out-of-range is clamped
    captured.command.callback(captured.command.user_data, nullptr);
    QCOMPARE(depthBox->count(), 50);
    extensionSettings.clear();                                                             // switched off again
    captured.command.callback(captured.command.user_data, nullptr);
    QCOMPARE(depthBox->count(), 6);
    QVERIFY(depthBox->currentData().toInt() <= 6);
    depthBox->setCurrentIndex(1);

    // A big graph is fitted far below the usual minimum zoom; zooming must still work from there.
    view->resetTransform();
    view->scale(0.01, 0.01);
    const double tiny = view->transform().m11();
    created->findChild<QPushButton *>(QStringLiteral("dependencyGraphZoomIn"))->click();
    QVERIFY2(view->transform().m11() > tiny * 1.2, "zoom in must work below the old 0.03 floor");
    QWheelEvent tinyWheel(QPointF(view->viewport()->rect().center()), QPointF(), QPoint(), QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    const double beforeTinyWheel = view->transform().m11();
    QApplication::sendEvent(view->viewport(), &tinyWheel);
    QVERIFY(view->transform().m11() > beforeTinyWheel);
    created->findChild<QPushButton *>(QStringLiteral("dependencyGraphFit"))->click();

    // Direction and depth controls redraw: cube uses square (1 link) and is used by total (1 link).
    auto *direction = created->findChild<QComboBox *>(QStringLiteral("dependencyGraphDirection"));
    direction->setCurrentIndex(1);
    QVERIFY2(status->text().contains(QStringLiteral("showing 2 nodes, 1 links")), qPrintable(status->text()));
    direction->setCurrentIndex(0);

    // Clicking a node reveals it in the editor; double-clicking re-centres the graph on it.
    const auto items = view->scene()->items();
    QGraphicsItem *square = nullptr;
    for (QGraphicsItem *item : items)
        if (item->toolTip().startsWith(QStringLiteral("function square"))) square = item;
    QVERIFY(square != nullptr);
    const QPoint center = view->mapFromScene(square->sceneBoundingRect().center());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, center);
    QVERIFY(revealed.isEmpty());                                                // waits out a possible double-click
    QTRY_COMPARE_WITH_TIMEOUT(revealed, QStringLiteral("shapes.cpp:1"), 2000);
    revealed.clear();
    QTest::mouseDClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, center);
    QTRY_VERIFY2(title->text().contains(QStringLiteral("square")), qPrintable(title->text()));
    QTest::qWait(QApplication::doubleClickInterval() + 200);
    QVERIFY2(revealed.isEmpty(), "a double-click must not also jump to the file");
    auto *back = created->findChild<QPushButton *>(QStringLiteral("dependencyGraphBack"));
    QVERIFY(back->isEnabled());
    back->click();
    QVERIFY(title->text().contains(QStringLiteral("cube")));

    QTabWidget *editorTabs = nullptr;
    for (QTabWidget *tabs : window.findChildren<QTabWidget *>())
        if (tabs->indexOf(activeEditorOf(window)) >= 0) editorTabs = tabs;
    QVERIFY(editorTabs != nullptr);
    editorTabs->setCurrentIndex(editorTabs->addTab(new QLabel(QStringLiteral("docked view")), QStringLiteral("VIEW")));
    QCOMPARE(QFileInfo(window.activeFilePath()).fileName(), QStringLiteral("shapes.cpp"));
    int dockedLine = 0, dockedColumn = 0;
    QVERIFY(window.activeCursor(&dockedLine, &dockedColumn));
    QCOMPARE(dockedLine, 6);
    captured.command.callback(captured.command.user_data, nullptr);
    QVERIFY2(title->text().contains(QStringLiteral("cube")), qPrintable(title->text()));
    editorTabs->setCurrentIndex(0);

    // Outside any function the view says so instead of drawing a stale graph.
    activeEditorOf(window)->setTextCursor(QTextCursor(activeEditorOf(window)->document()->findBlockByNumber(3)));
    captured.command.callback(captured.command.user_data, nullptr);
    QVERIFY(title->text().isEmpty());

    // Refresh goes to the function under the cursor as it is now (e.g. a file opened after the graph).
    auto *refreshButton = created->findChild<QPushButton *>(QStringLiteral("dependencyGraphRefresh"));
    QVERIFY(refreshButton != nullptr);
    QVERIFY(created->findChild<QCheckBox *>(QStringLiteral("dependencyGraphFollow")) == nullptr);   // no follow mode
    activeEditorOf(window)->setTextCursor(QTextCursor(activeEditorOf(window)->document()->findBlockByNumber(9)));   // total()
    QTest::qWait(900);
    QVERIFY2(title->text().isEmpty(), "the graph does not move on its own");
    refreshButton->click();
    QVERIFY2(title->text().contains(QStringLiteral("total")), qPrintable(title->text()));
    activeEditorOf(window)->setTextCursor(QTextCursor(activeEditorOf(window)->document()->findBlockByNumber(3)));   // blank line
    refreshButton->click();
    QVERIFY2(title->text().contains(QStringLiteral("total")), "outside any function, Refresh keeps what was shown");
    activeEditorOf(window)->setTextCursor(QTextCursor(activeEditorOf(window)->document()->findBlockByNumber(5)));   // cube()
    refreshButton->click();
    QVERIFY2(title->text().contains(QStringLiteral("cube")), qPrintable(title->text()));
    QVERIFY(!created->findChild<QPushButton *>(QStringLiteral("dependencyGraphBack"))->isEnabled());

    delete created;
    descriptor->deactivate(descriptor->extension_context);
}

QTEST_MAIN(EditorTests)
#include "editor_tests.moc"
