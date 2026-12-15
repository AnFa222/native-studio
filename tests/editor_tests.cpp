#include "codeeditor.h"
#include "extensionmanager.h"
#include "extensionmanagerdialog.h"
#include "extensionstoredialog.h"
#include "languagemanager.h"
#include "keybindingsdialog.h"
#include "mainwindow.h"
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
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QStatusBar>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTabBar>
#include <QTest>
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
    const QVariantList session = QSettings().value(QStringLiteral("session/documents")).toList();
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

QTEST_MAIN(EditorTests)
#include "editor_tests.moc"
