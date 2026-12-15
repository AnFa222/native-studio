#include "cppdebuggerwidget.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QToolButton *debugButton(QWidget *parent, const QString &text, const QString &tooltip, const QString &name)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setText(text);
    button->setToolTip(tooltip);
    button->setAccessibleName(tooltip);
    button->setFixedSize(28, 26);
    return button;
}

bool isCSource(const QString &path)
{
    return QFileInfo(path).suffix().compare(QStringLiteral("c"), Qt::CaseInsensitive) == 0;
}

bool isDebuggableSource(const QString &path)
{
    static const QStringList suffixes{"c", "cc", "cpp", "cxx", "c++"};
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

QString quoteForMi(const QString &text)
{
    QString quoted = text;
    quoted.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + quoted + QLatin1Char('"');
}

QString debugBinaryPath(const QString &source)
{
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(
        QFileInfo(source).absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    QString name = QFileInfo(source).completeBaseName();
#ifdef Q_OS_WIN
    name += QStringLiteral(".exe");
#endif
    return QDir::tempPath() + QStringLiteral("/NativeStudio/cppdebug/") + hash + QLatin1Char('/') + name;
}

void prependToPath(QProcess *process, const QString &directory)
{
    if (directory.isEmpty()) return;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PATH"), QDir::toNativeSeparators(directory)
        + QDir::listSeparator() + environment.value(QStringLiteral("PATH")));
    process->setProcessEnvironment(environment);
}

}

CppDebuggerWidget::CppDebuggerWidget(QWidget *parent)
    : QWidget(parent), m_fileLabel(new QLabel(tr("No C/C++ file selected"), this))
    , m_status(new QLabel(tr("Open a saved C or C++ file and press Start."), this))
    , m_variables(new QTreeWidget(this)), m_stack(new QTreeWidget(this))
    , m_output(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("cppDebugger"));
    m_fileLabel->setObjectName(QStringLiteral("cppDebuggerFile"));
    m_status->setObjectName(QStringLiteral("cppDebuggerStatus"));
    m_status->setWordWrap(true);
    m_start = debugButton(this, QStringLiteral("▶"), tr("Build and Start Debugging"), QStringLiteral("cppDebuggerStart"));
    m_start->setProperty("accent", true);
    m_continue = debugButton(this, QStringLiteral("▶▶"), tr("Continue"), QStringLiteral("cppDebuggerContinue"));
    m_stepInto = debugButton(this, QStringLiteral("↘"), tr("Step Into"), QStringLiteral("cppDebuggerStepInto"));
    m_stepOver = debugButton(this, QStringLiteral("→"), tr("Step Over"), QStringLiteral("cppDebuggerStepOver"));
    m_stepOut = debugButton(this, QStringLiteral("↗"), tr("Step Out"), QStringLiteral("cppDebuggerStepOut"));
    m_stop = debugButton(this, QStringLiteral("■"), tr("Stop Debugging"), QStringLiteral("cppDebuggerStop"));
    m_stop->setProperty("danger", true);
    auto *controls = new QHBoxLayout;
    controls->setSpacing(3);
    for (QToolButton *button : {m_start, m_continue, m_stepInto, m_stepOver, m_stepOut, m_stop})
        controls->addWidget(button);
    controls->addStretch();

    m_variables->setObjectName(QStringLiteral("cppDebuggerVariables"));
    m_variables->setHeaderLabels({tr("Name"), tr("Type"), tr("Value")});
    m_variables->setRootIsDecorated(false);
    m_variables->setAlternatingRowColors(true);
    m_variables->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_variables->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_variables->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_stack->setObjectName(QStringLiteral("cppDebuggerStack"));
    m_stack->setHeaderLabels({tr("Call Stack")});
    m_stack->setRootIsDecorated(false);
    m_stack->setMaximumHeight(130);
    m_output->setObjectName(QStringLiteral("cppDebuggerOutput"));
    m_output->setReadOnly(true);
    m_output->setPlaceholderText(tr("Build messages and program output appear here."));
    m_output->setMaximumHeight(150);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);
    layout->addWidget(m_fileLabel);
    layout->addLayout(controls);
    layout->addWidget(m_status);
    layout->addWidget(new QLabel(tr("VARIABLES"), this));
    layout->addWidget(m_variables, 1);
    layout->addWidget(new QLabel(tr("CALL STACK"), this));
    layout->addWidget(m_stack);
    layout->addWidget(new QLabel(tr("OUTPUT"), this));
    layout->addWidget(m_output);

    connect(m_start, &QToolButton::clicked, this, &CppDebuggerWidget::startDebugging);
    connect(m_continue, &QToolButton::clicked, this, &CppDebuggerWidget::continueDebugging);
    connect(m_stepInto, &QToolButton::clicked, this, &CppDebuggerWidget::stepInto);
    connect(m_stepOver, &QToolButton::clicked, this, &CppDebuggerWidget::stepOver);
    connect(m_stepOut, &QToolButton::clicked, this, &CppDebuggerWidget::stepOut);
    connect(m_stop, &QToolButton::clicked, this, &CppDebuggerWidget::stopDebugging);
    connect(m_stack, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (item && m_state == State::Paused) showFrame(item->data(0, Qt::UserRole).toInt());
    });
    setState(State::Idle, m_status->text());
}

CppDebuggerWidget::~CppDebuggerWidget()
{
    if (m_executionLineSetter && !m_source.isEmpty()) m_executionLineSetter(m_source, 0);
    for (QProcess *process : {m_build, m_gdb}) {
        if (!process) continue;
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1500);
        }
    }
}

void CppDebuggerWidget::setPathProvider(std::function<QString()> provider) { m_pathProvider = std::move(provider); }
void CppDebuggerWidget::setGdbPathProvider(std::function<QString()> provider) { m_gdbProvider = std::move(provider); }
void CppDebuggerWidget::setLocationRevealer(std::function<void(const QString &, int)> revealer)
{
    m_locationRevealer = std::move(revealer);
}
void CppDebuggerWidget::setBreakpointBackend(std::function<QList<int>(const QString &)> getter,
                                             std::function<void(const QString &, int)> executionLine)
{
    m_breakpointGetter = std::move(getter);
    m_executionLineSetter = std::move(executionLine);
}

void CppDebuggerWidget::setSourcePath(const QString &path)
{
    if (m_state != State::Idle) return;
    m_source = path;
    m_fileLabel->setText(path.isEmpty() ? tr("No C/C++ file selected")
                                        : QDir::toNativeSeparators(path));
}

QString CppDebuggerWidget::statusText() const { return m_status->text(); }

QString CppDebuggerWidget::findCompiler(bool forC)
{
    const QSettings settings;
    QString configured = settings.value(QStringLiteral("plugins/cpp/compiler")).toString().trimmed();
    const QStringList names = forC ? QStringList{"gcc", "clang", "cc"} : QStringList{"g++", "clang++", "c++"};
    if (!configured.isEmpty()) {
        QString resolved = QFileInfo(configured).isAbsolute() ? configured
                                                              : QStandardPaths::findExecutable(configured);
        if (!resolved.isEmpty() && QFileInfo::exists(resolved)) {
            if (forC) {
                // The setting names the C++ driver; derive the C driver next to it.
                QString c = resolved;
                c.replace(QStringLiteral("g++"), QStringLiteral("gcc")).replace(QStringLiteral("clang++"), QStringLiteral("clang"));
                if (QFileInfo::exists(c)) return c;
            }
            return resolved;
        }
    }
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) return found;
    }
#ifdef Q_OS_WIN
    for (const QString &directory : {QStringLiteral("C:/msys64/ucrt64/bin"), QStringLiteral("C:/msys64/mingw64/bin"),
                                     QStringLiteral("C:/mingw64/bin"), QStringLiteral("C:/MinGW/bin")})
        for (const QString &name : names)
            if (QFileInfo::exists(directory + QLatin1Char('/') + name + QStringLiteral(".exe")))
                return directory + QLatin1Char('/') + name + QStringLiteral(".exe");
#endif
    return {};
}

QString CppDebuggerWidget::findGdb(const QString &configured, const QString &compiler)
{
    const QString wanted = configured.trimmed().isEmpty() ? QStringLiteral("gdb") : configured.trimmed();
    if (QFileInfo(wanted).isAbsolute()) return QFileInfo::exists(wanted) ? wanted : QString{};
    const QString onPath = QStandardPaths::findExecutable(wanted);
    if (!onPath.isEmpty()) return onPath;
    // MSYS2 / MinGW toolchains ship gdb next to the compiler.
    if (!compiler.isEmpty()) {
        const QString beside = QFileInfo(compiler).absolutePath() + QLatin1Char('/') + wanted
#ifdef Q_OS_WIN
            + QStringLiteral(".exe")
#endif
            ;
        if (QFileInfo::exists(beside)) return beside;
    }
    return {};
}

void CppDebuggerWidget::setState(State state, const QString &status)
{
    m_state = state;
    m_status->setText(status);
    m_start->setEnabled(state == State::Idle);
    for (QToolButton *button : {m_continue, m_stepInto, m_stepOver, m_stepOut})
        button->setEnabled(state == State::Paused);
    m_stop->setEnabled(state != State::Idle);
}

void CppDebuggerWidget::appendOutput(const QString &text)
{
    if (text.isEmpty()) return;
    m_output->moveCursor(QTextCursor::End);
    m_output->insertPlainText(text);
    if (!text.endsWith(QLatin1Char('\n'))) m_output->insertPlainText(QStringLiteral("\n"));
    m_output->moveCursor(QTextCursor::End);
}

void CppDebuggerWidget::startDebugging()
{
    if (m_state != State::Idle) return;
    const QString path = m_pathProvider ? m_pathProvider() : m_source;
    if (path.isEmpty() || !isDebuggableSource(path) || !QFileInfo::exists(path)) {
        setState(State::Idle, tr("Open and save a C or C++ file (.c, .cpp, .cc, .cxx) before debugging."));
        return;
    }
    m_source = QFileInfo(path).absoluteFilePath();
    m_fileLabel->setText(QDir::toNativeSeparators(m_source));
    m_variables->clear();
    m_stack->clear();
    m_output->clear();
    m_stopRequested = false;

    const bool forC = isCSource(m_source);
    const QString compiler = findCompiler(forC);
    if (compiler.isEmpty()) {
        setState(State::Idle, tr("No compiler found. Install g++ (for example MSYS2 ucrt64) or set the "
                                 "compiler in Settings › C++."));
        return;
    }
    m_executable = debugBinaryPath(m_source);
    QDir().mkpath(QFileInfo(m_executable).absolutePath());
    QFile::remove(m_executable);

    const QSettings settings;
    QStringList arguments;
    if (!forC) arguments << QStringLiteral("-std=") + settings.value(QStringLiteral("plugins/cpp/standard"),
                                                                     QStringLiteral("c++20")).toString();
    arguments << QStringLiteral("-g") << QStringLiteral("-O0") << QStringLiteral("-fdiagnostics-color=never");
#ifdef Q_OS_WIN
    arguments << QStringLiteral("-static");
#endif
    arguments << QDir::toNativeSeparators(m_source) << QStringLiteral("-o") << QDir::toNativeSeparators(m_executable);

    delete m_build;
    m_build = new QProcess(this);
    m_build->setProcessChannelMode(QProcess::MergedChannels);
    m_build->setWorkingDirectory(QFileInfo(m_source).absolutePath());
    prependToPath(m_build, QFileInfo(compiler).absolutePath());
    connect(m_build, &QProcess::readyRead, this, [this] {
        appendOutput(QString::fromLocal8Bit(m_build->readAll()).trimmed());
    });
    connect(m_build, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_state == State::Building)
            setState(State::Idle, tr("The compiler could not be started."));
    });
    connect(m_build, &QProcess::finished, this, [this, compiler](int code, QProcess::ExitStatus status) {
        if (m_state != State::Building) return;
        if (status != QProcess::NormalExit || code != 0 || !QFileInfo::exists(m_executable)) {
            setState(State::Idle, tr("Build failed — fix the errors above and start again."));
            return;
        }
        launchGdb(m_executable);
        Q_UNUSED(compiler)
    });
    setState(State::Building, tr("Building debug binary…"));
    appendOutput(QStringLiteral("> %1 %2").arg(QFileInfo(compiler).fileName(), arguments.join(QLatin1Char(' '))));
    m_build->start(compiler, arguments);
}

void CppDebuggerWidget::launchGdb(const QString &executable)
{
    const QString compiler = findCompiler(isCSource(m_source));
    const QString gdb = findGdb(m_gdbProvider ? m_gdbProvider() : QString{}, compiler);
    if (gdb.isEmpty()) {
        setState(State::Idle, tr("GDB was not found. Install it (MSYS2: pacman -S mingw-w64-ucrt-x86_64-gdb) "
                                 "or set its path in the extension settings."));
        return;
    }
    delete m_gdb;
    m_gdb = new QProcess(this);
    m_gdb->setProcessChannelMode(QProcess::SeparateChannels);
    prependToPath(m_gdb, QFileInfo(gdb).absolutePath());
    m_buffer.clear();
    m_handlers.clear();
    m_breakpointNumbers.clear();
    m_breakpointsDirty = false;
    connect(m_gdb, &QProcess::readyReadStandardOutput, this, &CppDebuggerWidget::consumeOutput);
    connect(m_gdb, &QProcess::readyReadStandardError, this, [this] {
        appendOutput(QString::fromLocal8Bit(m_gdb->readAllStandardError()).trimmed());
    });
    connect(m_gdb, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) sessionEnded(tr("GDB could not be started."));
    });
    QProcess *const session = m_gdb;
    connect(m_gdb, &QProcess::finished, this, [this, session] {
        // A previous session's gdb may finish after a new build already started.
        if (session != m_gdb || m_state == State::Building) return;
        sessionEnded(m_stopRequested ? tr("Debugging stopped.") : tr("The debugger session ended."));
    });
    setState(State::Starting, tr("Starting GDB…"));
    m_gdb->setWorkingDirectory(QFileInfo(m_source).absolutePath());
    m_gdb->start(gdb, {QStringLiteral("--interpreter=mi3"), QStringLiteral("--quiet"), QStringLiteral("-nh"),
                       QStringLiteral("--args"), QDir::toNativeSeparators(executable)});

    sendCommand(QStringLiteral("-gdb-set pagination off"));
    sendCommand(QStringLiteral("-gdb-set confirm off"));
    sendCommand(QStringLiteral("-gdb-set breakpoint pending on"));
    sendCommand(QStringLiteral("-gdb-set print elements 64"));
    const QList<int> lines = m_breakpointGetter ? m_breakpointGetter(m_source) : QList<int>{};
    for (int line : lines) {
        sendCommand(QStringLiteral("-break-insert -f %1").arg(quoteForMi(
                        QDir::fromNativeSeparators(m_source) + QLatin1Char(':') + QString::number(line))),
                    [this, line](const GdbMi::Record &record) {
            if (record.klass == QStringLiteral("done"))
                m_breakpointNumbers.insert(line, GdbMi::lookup(record.results, QStringLiteral("bkpt.number")).toInt());
        });
    }
    // Without breakpoints, stop at main() so the program can still be stepped through.
    sendCommand(lines.isEmpty() ? QStringLiteral("-exec-run --start") : QStringLiteral("-exec-run"));
    setState(State::Running, lines.isEmpty() ? tr("Running to main()…") : tr("Running…"));
}

void CppDebuggerWidget::sendCommand(const QString &command, Handler handler)
{
    if (!m_gdb || m_gdb->state() == QProcess::NotRunning) return;
    const int token = ++m_token;
    if (handler) m_handlers.insert(token, std::move(handler));
    m_gdb->write(QByteArray::number(token) + command.toUtf8() + '\n');
}

void CppDebuggerWidget::consumeOutput()
{
    m_buffer += m_gdb->readAllStandardOutput();
    for (;;) {
        const qsizetype newline = m_buffer.indexOf('\n');
        if (newline < 0) break;
        const QString line = QString::fromUtf8(m_buffer.left(newline));
        m_buffer.remove(0, newline + 1);
        handleRecord(GdbMi::parseLine(line));
    }
}

void CppDebuggerWidget::handleRecord(const GdbMi::Record &record)
{
    using Kind = GdbMi::Record::Kind;
    switch (record.kind) {
    case Kind::Result: {
        const Handler handler = m_handlers.take(record.token);
        if (record.klass == QStringLiteral("error"))
            appendOutput(tr("[gdb] %1").arg(record.results.value(QStringLiteral("msg")).toString()));
        if (handler) handler(record);
        break;
    }
    case Kind::Exec:
        if (record.klass == QStringLiteral("stopped")) handleStopped(record.results);
        break;
    case Kind::Target:
        appendOutput(record.text);
        break;
    case Kind::Other:
        if (!record.text.trimmed().isEmpty()) appendOutput(record.text);   // inferior stdout
        break;
    default:
        break;   // console/log streams and notifications are gdb chatter
    }
}

void CppDebuggerWidget::handleStopped(const QVariantMap &results)
{
    const QString reason = results.value(QStringLiteral("reason")).toString();
    if (reason.startsWith(QStringLiteral("exited"))) {
        const QString code = results.value(QStringLiteral("exit-code")).toString();
        const QString message = reason == QStringLiteral("exited-signalled")
            ? tr("Program terminated by signal %1.").arg(results.value(QStringLiteral("signal-name")).toString())
            : (code.isEmpty() || code == QStringLiteral("0") ? tr("Program exited normally.")
                                                              : tr("Program exited with code %1.").arg(code.toInt(nullptr, 8)));
        appendOutput(message);
        if (m_executionLineSetter) m_executionLineSetter(m_source, 0);
        m_stopRequested = true;      // expected shutdown
        shutdownGdb(800);
        setState(State::Idle, message);
        return;
    }
    const QVariantMap frame = results.value(QStringLiteral("frame")).toMap();
    const QString function = frame.value(QStringLiteral("func")).toString();
    const int line = frame.value(QStringLiteral("line")).toInt();
    QString status;
    if (reason == QStringLiteral("signal-received"))
        status = tr("Stopped: %1 (%2)").arg(results.value(QStringLiteral("signal-name")).toString(),
                                            results.value(QStringLiteral("signal-meaning")).toString());
    else
        status = reason == QStringLiteral("breakpoint-hit") ? tr("Paused at breakpoint") : tr("Paused");
    if (!function.isEmpty()) status += tr(" — %1() line %2").arg(function).arg(line);
    setState(State::Paused, status);
    const QString fullname = frame.value(QStringLiteral("fullname")).toString();
    if (!fullname.isEmpty() && line > 0 && m_executionLineSetter) m_executionLineSetter(fullname, line);
    if (m_breakpointsDirty) applyBreakpointDiff();
    refreshFrames();
    refreshVariables();
}

void CppDebuggerWidget::refreshFrames()
{
    sendCommand(QStringLiteral("-stack-list-frames"), [this](const GdbMi::Record &record) {
        m_stack->clear();
        const QVariantList frames = record.results.value(QStringLiteral("stack")).toList();
        QSignalBlocker blocker(m_stack);
        for (const QVariant &entry : frames) {
            const QVariantMap frame = entry.toMap().value(QStringLiteral("frame")).toMap();
            auto *item = new QTreeWidgetItem(m_stack);
            const QString file = QFileInfo(frame.value(QStringLiteral("file")).toString()).fileName();
            item->setText(0, file.isEmpty()
                ? frame.value(QStringLiteral("func")).toString()
                : tr("%1()  %2:%3").arg(frame.value(QStringLiteral("func")).toString(), file,
                                       frame.value(QStringLiteral("line")).toString()));
            item->setData(0, Qt::UserRole, frame.value(QStringLiteral("level")).toInt());
            item->setData(0, Qt::UserRole + 1, frame.value(QStringLiteral("fullname")).toString());
            item->setData(0, Qt::UserRole + 2, frame.value(QStringLiteral("line")).toInt());
        }
        if (m_stack->topLevelItemCount() > 0) m_stack->setCurrentItem(m_stack->topLevelItem(0));
    });
}

void CppDebuggerWidget::refreshVariables()
{
    sendCommand(QStringLiteral("-stack-list-variables --simple-values"), [this](const GdbMi::Record &record) {
        m_variables->clear();
        int evaluated = 0;
        for (const QVariant &entry : record.results.value(QStringLiteral("variables")).toList()) {
            const QVariantMap variable = entry.toMap();
            auto *item = new QTreeWidgetItem(m_variables);
            const QString name = variable.value(QStringLiteral("name")).toString();
            item->setText(0, name);
            item->setText(1, variable.value(QStringLiteral("type")).toString());
            if (variable.contains(QStringLiteral("value"))) {
                item->setText(2, variable.value(QStringLiteral("value")).toString());
            } else if (evaluated++ < 40) {
                // Aggregates have no "simple" value: ask gdb to print them.
                item->setText(2, QStringLiteral("…"));
                sendCommand(QStringLiteral("-data-evaluate-expression %1").arg(quoteForMi(name)),
                            [this, name](const GdbMi::Record &reply) {
                    const QString value = reply.klass == QStringLiteral("done")
                        ? reply.results.value(QStringLiteral("value")).toString() : QStringLiteral("<unavailable>");
                    for (int row = 0; row < m_variables->topLevelItemCount(); ++row)
                        if (m_variables->topLevelItem(row)->text(0) == name)
                            m_variables->topLevelItem(row)->setText(2, value);
                });
            }
        }
    });
}

void CppDebuggerWidget::showFrame(int level)
{
    sendCommand(QStringLiteral("-stack-select-frame %1").arg(level));
    refreshVariables();
    for (int index = 0; index < m_stack->topLevelItemCount(); ++index) {
        QTreeWidgetItem *item = m_stack->topLevelItem(index);
        if (item->data(0, Qt::UserRole).toInt() != level) continue;
        const QString file = item->data(0, Qt::UserRole + 1).toString();
        const int line = item->data(0, Qt::UserRole + 2).toInt();
        if (!file.isEmpty() && line > 0 && m_executionLineSetter) m_executionLineSetter(file, line);
    }
}

void CppDebuggerWidget::resume(const char *command)
{
    if (m_state != State::Paused) return;
    if (m_executionLineSetter) m_executionLineSetter(m_source, 0);
    setState(State::Running, tr("Running…"));
    sendCommand(QString::fromLatin1(command));
}

void CppDebuggerWidget::continueDebugging() { resume("-exec-continue"); }
void CppDebuggerWidget::stepInto() { resume("-exec-step"); }
void CppDebuggerWidget::stepOver() { resume("-exec-next"); }
void CppDebuggerWidget::stepOut() { resume("-exec-finish"); }

void CppDebuggerWidget::stopDebugging()
{
    if (m_state == State::Idle) return;
    m_stopRequested = true;
    if (m_state == State::Building && m_build) {
        m_build->kill();
        setState(State::Idle, tr("Build cancelled."));
        return;
    }
    if (m_gdb && m_gdb->state() != QProcess::NotRunning) {
        shutdownGdb(600);
    } else {
        sessionEnded(tr("Debugging stopped."));
    }
}

void CppDebuggerWidget::shutdownGdb(int killAfterMs)
{
    sendCommand(QStringLiteral("-gdb-exit"));
    const QPointer<QProcess> process(m_gdb);
    QTimer::singleShot(killAfterMs, this, [process] {
        if (process && process->state() != QProcess::NotRunning) process->kill();
    });
}

void CppDebuggerWidget::sessionEnded(const QString &message)
{
    if (m_executionLineSetter && !m_source.isEmpty()) m_executionLineSetter(m_source, 0);
    m_breakpointNumbers.clear();
    m_handlers.clear();
    if (m_state != State::Idle || m_status->text() != message) {
        // Keep an exit message already shown by handleStopped().
        if (m_state != State::Idle) setState(State::Idle, message);
    }
    m_stopRequested = false;
}

void CppDebuggerWidget::refreshBreakpoints()
{
    if (m_state == State::Paused) applyBreakpointDiff();
    else if (m_state == State::Running) m_breakpointsDirty = true;
}

void CppDebuggerWidget::applyBreakpointDiff()
{
    m_breakpointsDirty = false;
    if (!m_breakpointGetter || m_source.isEmpty()) return;
    const QList<int> wanted = m_breakpointGetter(m_source);
    for (auto it = m_breakpointNumbers.begin(); it != m_breakpointNumbers.end();) {
        if (!wanted.contains(it.key())) {
            sendCommand(QStringLiteral("-break-delete %1").arg(it.value()));
            it = m_breakpointNumbers.erase(it);
        } else {
            ++it;
        }
    }
    for (int line : wanted) {
        if (m_breakpointNumbers.contains(line)) continue;
        m_breakpointNumbers.insert(line, 0);   // reserve so repeated events do not double-insert
        sendCommand(QStringLiteral("-break-insert -f %1").arg(quoteForMi(
                        QDir::fromNativeSeparators(m_source) + QLatin1Char(':') + QString::number(line))),
                    [this, line](const GdbMi::Record &record) {
            if (record.klass == QStringLiteral("done"))
                m_breakpointNumbers[line] = GdbMi::lookup(record.results, QStringLiteral("bkpt.number")).toInt();
            else
                m_breakpointNumbers.remove(line);
        });
    }
}
