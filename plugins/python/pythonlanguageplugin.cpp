#include "pythonlanguageplugin.h"

#include "pythonhighlighter.h"

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QFileDialog>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
struct Delimiter
{
    QChar character;
    int line;
    int column;
};

bool delimitersMatch(QChar opening, QChar closing)
{
    return (opening == QLatin1Char('(') && closing == QLatin1Char(')'))
        || (opening == QLatin1Char('[') && closing == QLatin1Char(']'))
        || (opening == QLatin1Char('{') && closing == QLatin1Char('}'));
}

CodeDiagnostic diagnostic(int line, int column, QString message,
                          DiagnosticSeverity severity = DiagnosticSeverity::Error)
{
    return {line, column, 1, severity, std::move(message)};
}

QString codeWithoutPythonStringsAndComments(const QString &text)
{
    QString code = text;
    bool comment = false;
    bool quoted = false;
    bool triple = false;
    bool escaped = false;
    QChar quote;

    for (qsizetype index = 0; index < text.size(); ++index) {
        const QChar current = text.at(index);
        const QChar next = index + 1 < text.size() ? text.at(index + 1) : QChar{};
        const QChar afterNext = index + 2 < text.size() ? text.at(index + 2) : QChar{};

        if (comment) {
            if (current == QLatin1Char('\n')) {
                comment = false;
            } else {
                code[index] = QLatin1Char(' ');
            }
            continue;
        }

        if (quoted) {
            if (current == QLatin1Char('\n')) {
                if (!triple) quoted = false;
                escaped = false;
                continue;
            }
            code[index] = QLatin1Char(' ');
            if (escaped) {
                escaped = false;
                continue;
            }
            if (current == QLatin1Char('\\')) {
                escaped = true;
                continue;
            }
            if (triple && current == quote && next == quote && afterNext == quote) {
                code[index + 1] = QLatin1Char(' ');
                code[index + 2] = QLatin1Char(' ');
                index += 2;
                quoted = false;
            } else if (!triple && current == quote) {
                quoted = false;
            }
            continue;
        }

        if (current == QLatin1Char('#')) {
            code[index] = QLatin1Char(' ');
            comment = true;
            continue;
        }
        if (current != QLatin1Char('\'') && current != QLatin1Char('"')) continue;

        qsizetype prefixStart = index;
        while (prefixStart > 0 && text.at(prefixStart - 1).isLetter()) --prefixStart;
        const QString prefix = text.mid(prefixStart, index - prefixStart).toLower();
        static const QSet<QString> stringPrefixes{
            QStringLiteral("r"), QStringLiteral("u"), QStringLiteral("b"),
            QStringLiteral("f"), QStringLiteral("br"), QStringLiteral("rb"),
            QStringLiteral("fr"), QStringLiteral("rf")
        };
        if (stringPrefixes.contains(prefix)) {
            for (qsizetype prefixIndex = prefixStart; prefixIndex < index; ++prefixIndex)
                code[prefixIndex] = QLatin1Char(' ');
        }
        quote = current;
        triple = next == current && afterNext == current;
        code[index] = QLatin1Char(' ');
        if (triple) {
            code[index + 1] = QLatin1Char(' ');
            code[index + 2] = QLatin1Char(' ');
            index += 2;
        }
        quoted = true;
        escaped = false;
    }
    return code;
}

int indentationWidth(const QString &line, int *characterCount = nullptr)
{
    int width = 0;
    int count = 0;
    while (count < line.size()) {
        if (line.at(count) == QLatin1Char(' ')) {
            ++width;
        } else if (line.at(count) == QLatin1Char('\t')) {
            width += 4 - (width % 4);
        } else {
            break;
        }
        ++count;
    }
    if (characterCount) *characterCount = count;
    return width;
}

int topLevelColon(const QString &line)
{
    int depth = 0;
    for (int index = 0; index < line.size(); ++index) {
        const QChar character = line.at(index);
        if (character == QLatin1Char('(') || character == QLatin1Char('[')
            || character == QLatin1Char('{')) {
            ++depth;
        } else if (character == QLatin1Char(')') || character == QLatin1Char(']')
                   || character == QLatin1Char('}')) {
            depth = qMax(0, depth - 1);
        } else if (character == QLatin1Char(':') && depth == 0) {
            return index;
        }
    }
    return -1;
}
}

PythonLanguagePlugin::~PythonLanguagePlugin()
{
    shutdown();
}

QString PythonLanguagePlugin::interpreterExecutable() const
{
    const QString configured = QSettings().value(
        QStringLiteral("plugins/python/interpreter")).toString();
    if (QFileInfo(configured).isFile()) return QFileInfo(configured).absoluteFilePath();
#ifdef Q_OS_WIN
    const QStringList candidates{QStringLiteral("python"), QStringLiteral("python3"),
                                 QStringLiteral("py")};
#else
    const QStringList candidates{QStringLiteral("python3"), QStringLiteral("python")};
#endif
    for (const QString &candidate : candidates) {
        const QString executable = QStandardPaths::findExecutable(candidate);
        if (!executable.isEmpty()) return executable;
    }
#ifdef Q_OS_WIN
    return QStringLiteral("py");
#else
    return QStringLiteral("python3");
#endif
}

QStringList PythonLanguagePlugin::interpreterPrefixArguments(const QString &executable) const
{
    if (QFileInfo(executable).completeBaseName().compare(QStringLiteral("py"),
                                                         Qt::CaseInsensitive) == 0)
        return {QStringLiteral("-3")};
    return {};
}

QWidget *PythonLanguagePlugin::createStatusWidget(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("pythonInterpreterSelector"));
    const auto updateButton = [this, button] {
        const QString executable = interpreterExecutable();
        const QString name = QFileInfo(executable).fileName();
        button->setText(name.isEmpty() ? tr("Python: Select Interpreter")
                                       : tr("Python: %1").arg(name));
        button->setToolTip(tr("Python interpreter: %1\nClick to select another interpreter.")
                               .arg(QDir::toNativeSeparators(executable)));
    };
    updateButton();
    connect(this, &PythonLanguagePlugin::interpreterChanged, button, updateButton);
    connect(button, &QToolButton::clicked, this, [this, button] {
        selectInterpreter(button);
    });
    return button;
}

bool PythonLanguagePlugin::selectInterpreter(QWidget *parent)
{
    const QString current = interpreterExecutable();
#ifdef Q_OS_WIN
    const QString filter = tr("Python executables (python.exe python3.exe py.exe);;All files (*)");
#else
    const QString filter = tr("All files (*)");
#endif
    const QString selected = QFileDialog::getOpenFileName(
        parent, tr("Select Python Interpreter"), QFileInfo(current).absolutePath(), filter);
    if (selected.isEmpty() || !QFileInfo(selected).isFile()) return false;
    shutdown();
    m_analyzerUnavailable = false;
    QSettings().setValue(QStringLiteral("plugins/python/interpreter"),
                         QFileInfo(selected).absoluteFilePath());
    emit interpreterChanged();
    return true;
}

void PythonLanguagePlugin::useAutomaticInterpreter()
{
    shutdown();
    m_analyzerUnavailable = false;
    QSettings().remove(QStringLiteral("plugins/python/interpreter"));
    emit interpreterChanged();
}

QString PythonLanguagePlugin::settingsTitle() const
{
    return tr("Python");
}

QStringList PythonLanguagePlugin::settingsKeywords() const
{
    return {tr("interpreter"), tr("python executable"), tr("analysis"), tr("run")};
}

QWidget *PythonLanguagePlugin::createSettingsWidget(QWidget *parent)
{
    auto *page = new QWidget(parent);
    page->setObjectName(QStringLiteral("pythonSettingsPage"));
    auto *layout = new QVBoxLayout(page);
    auto *heading = new QLabel(tr("Python"), page);
    heading->setProperty("settingsHeading", true);
    layout->addWidget(heading);
    auto *description = new QLabel(
        tr("Choose the interpreter used to run Python files and power full diagnostics."), page);
    description->setWordWrap(true);
    layout->addWidget(description);
    auto *path = new QLabel(page);
    path->setObjectName(QStringLiteral("pythonInterpreterPath"));
    path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    path->setWordWrap(true);
    layout->addWidget(path);
    auto *actions = new QHBoxLayout;
    auto *select = new QPushButton(tr("Select Interpreter…"), page);
    select->setObjectName(QStringLiteral("selectPythonInterpreter"));
    auto *automatic = new QPushButton(tr("Use Auto-Detected"), page);
    automatic->setObjectName(QStringLiteral("autoDetectPythonInterpreter"));
    actions->addWidget(select);
    actions->addWidget(automatic);
    actions->addStretch();
    layout->addLayout(actions);
    layout->addStretch();
    const auto updatePath = [this, path] {
        const QString custom = QSettings().value(
            QStringLiteral("plugins/python/interpreter")).toString();
        path->setText(custom.isEmpty()
            ? tr("Auto-detected: %1").arg(QDir::toNativeSeparators(interpreterExecutable()))
            : tr("Selected: %1").arg(QDir::toNativeSeparators(custom)));
    };
    updatePath();
    connect(this, &PythonLanguagePlugin::interpreterChanged, page, updatePath);
    connect(select, &QPushButton::clicked, this, [this, select] { selectInterpreter(select); });
    connect(automatic, &QPushButton::clicked, this,
            &PythonLanguagePlugin::useAutomaticInterpreter);
    return page;
}

void PythonLanguagePlugin::shutdown()
{
    if (!m_analyzerProcess || m_analyzerProcess->state() == QProcess::NotRunning) return;
    m_analyzerProcess->closeWriteChannel();
    m_analyzerProcess->terminate();
    if (!m_analyzerProcess->waitForFinished(150)) {
        m_analyzerProcess->kill();
        m_analyzerProcess->waitForFinished(150);
    }
}

bool PythonLanguagePlugin::ensureAnalyzerRunning() const
{
    if (m_analyzerUnavailable) return false;
    if (m_analyzerProcess && m_analyzerProcess->state() == QProcess::Running) return true;

    QFile scriptFile(QStringLiteral(":/native_studio/python/analyzer.py"));
    if (!scriptFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_analyzerUnavailable = true;
        return false;
    }
    const QString script = QString::fromUtf8(scriptFile.readAll());
    if (!m_analyzerProcess)
        m_analyzerProcess = new QProcess(const_cast<PythonLanguagePlugin *>(this));

    const QString executable = interpreterExecutable();
    if (!executable.isEmpty()) {
        QStringList arguments = interpreterPrefixArguments(executable);
        arguments << QStringLiteral("-u") << QStringLiteral("-c") << script;
        m_analyzerProcess->setProgram(executable);
        m_analyzerProcess->setArguments(arguments);
        m_analyzerProcess->setProcessChannelMode(QProcess::SeparateChannels);
        m_analyzerProcess->start();
        if (m_analyzerProcess->waitForStarted(700)) return true;
        m_analyzerProcess->close();
    }
    m_analyzerUnavailable = true;
    return false;
}

std::optional<QList<CodeDiagnostic>>
PythonLanguagePlugin::analyzerDiagnostics(const QString &documentText) const
{
    if (!ensureAnalyzerRunning()) return std::nullopt;
    const auto analyzerFailure = [this]() -> std::optional<QList<CodeDiagnostic>> {
        m_analyzerUnavailable = true;
        const_cast<PythonLanguagePlugin *>(this)->shutdown();
        return std::nullopt;
    };

    QJsonObject request;
    request.insert(QStringLiteral("source"), documentText);
    QByteArray payload = QJsonDocument(request).toJson(QJsonDocument::Compact);
    payload.append('\n');
    if (m_analyzerProcess->write(payload) != payload.size()
        || !m_analyzerProcess->waitForBytesWritten(300)) return analyzerFailure();

    QElapsedTimer timer;
    timer.start();
    while (!m_analyzerProcess->canReadLine() && timer.elapsed() < 1200) {
        if (m_analyzerProcess->state() == QProcess::NotRunning) break;
        m_analyzerProcess->waitForReadyRead(50);
    }
    if (!m_analyzerProcess->canReadLine()) return analyzerFailure();

    QJsonParseError parseError;
    const QJsonDocument response = QJsonDocument::fromJson(
        m_analyzerProcess->readLine().trimmed(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !response.isArray())
        return analyzerFailure();

    QList<CodeDiagnostic> diagnostics;
    const QJsonArray entries = response.array();
    diagnostics.reserve(entries.size());
    for (const QJsonValue &value : entries) {
        const QJsonObject entry = value.toObject();
        const QString message = entry.value(QStringLiteral("message")).toString();
        if (message.startsWith(QStringLiteral("Python analyzer failed:"))) return analyzerFailure();
        diagnostics.push_back({
            entry.value(QStringLiteral("line")).toInt(),
            entry.value(QStringLiteral("column")).toInt(),
            qMax(1, entry.value(QStringLiteral("length")).toInt(1)),
            entry.value(QStringLiteral("severity")).toString() == QStringLiteral("error")
                ? DiagnosticSeverity::Error : DiagnosticSeverity::Warning,
            message
        });
    }
    return diagnostics;
}

QString PythonLanguagePlugin::languageName() const
{
    return QStringLiteral("Python");
}

QStringList PythonLanguagePlugin::fileExtensions() const
{
    return {QStringLiteral("py"), QStringLiteral("pyw"), QStringLiteral("pyi")};
}

QSyntaxHighlighter *PythonLanguagePlugin::createHighlighter(QTextDocument *document)
{
    return new PythonHighlighter(document);
}

int PythonLanguagePlugin::indentationDeltaAfterLine(const QString &lineText) const
{
    return codeWithoutPythonStringsAndComments(lineText).trimmed().endsWith(QLatin1Char(':')) ? 1 : 0;
}

QList<CodeSymbol> PythonLanguagePlugin::documentSymbols(const QString &documentText) const
{
    QList<CodeSymbol> symbols;
    const QStringList lines = codeWithoutPythonStringsAndComments(documentText).split(QLatin1Char('\n'));
    const QRegularExpression pattern(
        QStringLiteral(R"(^(\s*)(?:async\s+)?(def|class)\s+([A-Za-z_][A-Za-z0-9_]*))"));
    for (int line = 0; line < lines.size(); ++line) {
        const auto match = pattern.match(lines.at(line));
        if (!match.hasMatch()) continue;
        const int spaces = static_cast<int>(match.captured(1).size());
        symbols.push_back({match.captured(3), match.captured(2), line,
                           static_cast<int>(match.capturedStart(3)), spaces / 4});
    }
    return symbols;
}

RunConfiguration PythonLanguagePlugin::runConfiguration(const QString &filePath) const
{
    RunConfiguration configuration;
    configuration.program = interpreterExecutable();
    configuration.arguments = interpreterPrefixArguments(configuration.program);
    configuration.arguments << QStringLiteral("-u") << QFileInfo(filePath).absoluteFilePath();
    configuration.workingDirectory = QFileInfo(filePath).absolutePath();
    return configuration;
}

QString PythonLanguagePlugin::environmentName() const
{
    return tr("Python virtual environment");
}

RunConfiguration PythonLanguagePlugin::createEnvironment(const QString &directory) const
{
    RunConfiguration configuration;
    const QString executable = interpreterExecutable();
    // "py" and "python3" are placeholders when nothing was found: only offer this when it can start.
    if (QStandardPaths::findExecutable(executable).isEmpty() && !QFileInfo(executable).isFile()) return configuration;
    configuration.program = executable;
    configuration.arguments = interpreterPrefixArguments(executable);
    configuration.arguments << QStringLiteral("-m") << QStringLiteral("venv") << QDir::toNativeSeparators(directory);
    return configuration;
}

namespace {
// Where the venv keeps its programs: "Scripts" for the python.org layout, "bin" for MSYS2/Unix builds.
QString venvBinFolder(const QString &directory)
{
    for (const QString &folder : {QStringLiteral("Scripts"), QStringLiteral("bin")})
        for (const QString &name : {QStringLiteral("python.exe"), QStringLiteral("python"), QStringLiteral("python3")})
            if (QFileInfo::exists(QDir(directory).filePath(folder + QLatin1Char('/') + name))) return folder;
    return QStringLiteral("bin");
}
QString venvPython(const QString &directory)
{
    const QString folder = venvBinFolder(directory);
    for (const QString &name : {QStringLiteral("python.exe"), QStringLiteral("python"), QStringLiteral("python3")}) {
        const QString path = QDir(directory).filePath(folder + QLatin1Char('/') + name);
        if (QFileInfo::exists(path)) return path;
    }
    return QDir(directory).filePath(folder + QStringLiteral("/python"));
}
}

QString PythonLanguagePlugin::activationCommand(const QString &directory) const
{
    const QString folder = venvBinFolder(directory);
#ifdef Q_OS_WIN
    const QString batch = QDir(directory).filePath(folder + QStringLiteral("/activate.bat"));
    if (QFileInfo::exists(batch)) return QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(batch));
    // No activate.bat (an MSYS2-style venv): do what it would do.
    return QStringLiteral("set \"VIRTUAL_ENV=%1\" && set \"PATH=%2;%PATH%\"")
        .arg(QDir::toNativeSeparators(directory), QDir::toNativeSeparators(QDir(directory).filePath(folder)));
#else
    return QStringLiteral(". \"%1\"").arg(QDir(directory).filePath(folder + QStringLiteral("/activate")));
#endif
}

RunConfiguration PythonLanguagePlugin::runInEnvironment(const QString &filePath, const QString &directory) const
{
    RunConfiguration configuration;
    configuration.program = venvPython(directory);
    configuration.arguments << QStringLiteral("-u") << QFileInfo(filePath).absoluteFilePath();
    configuration.workingDirectory = QFileInfo(filePath).absolutePath();
    return configuration;
}

QStringList PythonLanguagePlugin::completionItems(const QString &documentText) const
{
    QSet<QString> items = {
        QStringLiteral("and"), QStringLiteral("as"), QStringLiteral("assert"),
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
        QStringLiteral("class"), QStringLiteral("continue"), QStringLiteral("def"),
        QStringLiteral("del"), QStringLiteral("elif"), QStringLiteral("else"),
        QStringLiteral("except"), QStringLiteral("False"), QStringLiteral("finally"),
        QStringLiteral("for"), QStringLiteral("from"), QStringLiteral("global"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("is"), QStringLiteral("lambda"), QStringLiteral("match"),
        QStringLiteral("None"), QStringLiteral("nonlocal"), QStringLiteral("not"),
        QStringLiteral("or"), QStringLiteral("pass"), QStringLiteral("raise"),
        QStringLiteral("return"), QStringLiteral("True"), QStringLiteral("try"),
        QStringLiteral("while"), QStringLiteral("with"), QStringLiteral("yield"),
        QStringLiteral("print"), QStringLiteral("len"), QStringLiteral("range"),
        QStringLiteral("enumerate"), QStringLiteral("zip"), QStringLiteral("open"),
        QStringLiteral("input"), QStringLiteral("int"), QStringLiteral("float"),
        QStringLiteral("str"), QStringLiteral("list"), QStringLiteral("dict"),
        QStringLiteral("set"), QStringLiteral("tuple"), QStringLiteral("bool"),
        QStringLiteral("super"), QStringLiteral("property"), QStringLiteral("staticmethod"),
        QStringLiteral("classmethod"), QStringLiteral("isinstance"), QStringLiteral("Exception")
    };
    const QRegularExpression identifier(QStringLiteral(R"(\b[A-Za-z_][A-Za-z0-9_]*\b)"));
    auto matches = identifier.globalMatch(codeWithoutPythonStringsAndComments(documentText));
    while (matches.hasNext()) items.insert(matches.next().captured());

    QStringList result(items.begin(), items.end());
    result.sort(Qt::CaseInsensitive);
    return result;
}

QList<CodeDiagnostic> PythonLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (const auto diagnostics = analyzerDiagnostics(documentText)) return *diagnostics;

    QList<CodeDiagnostic> result;
    QList<Delimiter> delimiters;
    bool comment = false;
    bool quoted = false;
    bool triple = false;
    bool escaped = false;
    QChar quote;
    int constructLine = 0;
    int constructColumn = 0;
    int line = 0;
    int column = 0;

    for (qsizetype index = 0; index < documentText.size(); ++index) {
        const QChar current = documentText.at(index);
        const QChar next = index + 1 < documentText.size() ? documentText.at(index + 1) : QChar{};
        const QChar afterNext = index + 2 < documentText.size() ? documentText.at(index + 2) : QChar{};

        if (current == QLatin1Char('\n')) {
            comment = false;
            if (quoted && !triple && !escaped) {
                result.push_back(diagnostic(constructLine, constructColumn,
                                            QStringLiteral("Unterminated string literal")));
                quoted = false;
            }
            escaped = false;
            ++line;
            column = 0;
            continue;
        }
        if (comment) {
            ++column;
            continue;
        }
        if (quoted) {
            if (escaped) {
                escaped = false;
            } else if (current == QLatin1Char('\\')) {
                escaped = true;
            } else if (triple && current == quote && next == quote && afterNext == quote) {
                quoted = false;
                triple = false;
                index += 2;
                column += 3;
                continue;
            } else if (!triple && current == quote) {
                quoted = false;
            }
            ++column;
            continue;
        }

        if (current == QLatin1Char('#')) {
            comment = true;
            ++column;
            continue;
        }
        if (current == QLatin1Char('"') || current == QLatin1Char('\'')) {
            quote = current;
            quoted = true;
            triple = next == current && afterNext == current;
            constructLine = line;
            constructColumn = column;
            if (triple) {
                index += 2;
                column += 3;
            } else {
                ++column;
            }
            continue;
        }
        if (current == QLatin1Char('(') || current == QLatin1Char('[')
            || current == QLatin1Char('{')) {
            delimiters.push_back({current, line, column});
        } else if (current == QLatin1Char(')') || current == QLatin1Char(']')
                   || current == QLatin1Char('}')) {
            if (delimiters.isEmpty()) {
                result.push_back(diagnostic(line, column,
                    QStringLiteral("Unmatched closing '%1'").arg(current)));
            } else {
                const auto opening = delimiters.takeLast();
                if (!delimitersMatch(opening.character, current)) {
                    result.push_back(diagnostic(line, column,
                        QStringLiteral("Closing '%1' does not match '%2'")
                            .arg(current, opening.character)));
                }
            }
        }
        ++column;
    }

    if (quoted)
        result.push_back(diagnostic(constructLine, constructColumn,
            triple ? QStringLiteral("Unterminated triple-quoted string")
                   : QStringLiteral("Unterminated string literal")));
    for (const auto &opening : delimiters)
        result.push_back(diagnostic(opening.line, opening.column,
            QStringLiteral("Unclosed '%1'").arg(opening.character)));

    const QRegularExpression suiteHeader(QStringLiteral(
        R"(^\s*(async\s+(?:def|for|with)|def|class|if|elif|else|for|while|try|except|finally|with|match|case)\b)"));
    const auto lines = documentText.split(QLatin1Char('\n'));
    const auto codeLines = codeWithoutPythonStringsAndComments(documentText).split(QLatin1Char('\n'));
    QList<int> indentationLevels{0};
    bool expectsIndentedBlock = false;
    int suiteIndentation = 0;
    int suiteLine = -1;
    int continuationDepth = 0;
    bool explicitContinuation = false;
    QString pendingSuiteKind;
    int pendingSuiteIndentation = 0;
    int pendingSuiteLine = -1;
    for (int lineNumber = 0; lineNumber < lines.size(); ++lineNumber) {
        const QString &sourceLine = lines.at(lineNumber);
        const QString syntaxLine = codeLines.value(lineNumber);
        int indentationLength = 0;
        const int indentation = indentationWidth(sourceLine, &indentationLength);
        const QString indentationText = sourceLine.left(indentationLength);
        if (indentationText.contains(QLatin1Char(' '))
            && indentationText.contains(QLatin1Char('\t'))) {
            result.push_back(diagnostic(lineNumber, 0,
                QStringLiteral("Indentation mixes tabs and spaces"), DiagnosticSeverity::Warning));
        }

        const QString code = syntaxLine.trimmed();
        const int depthBeforeLine = continuationDepth;
        const bool continuedFromPreviousLine = explicitContinuation;
        for (const QChar character : syntaxLine) {
            if (character == QLatin1Char('(') || character == QLatin1Char('[')
                || character == QLatin1Char('{')) ++continuationDepth;
            else if (character == QLatin1Char(')') || character == QLatin1Char(']')
                     || character == QLatin1Char('}')) continuationDepth = qMax(0, continuationDepth - 1);
        }
        explicitContinuation = code.endsWith(QLatin1Char('\\'));
        if (code.isEmpty()) continue;

        const auto possibleHeader = suiteHeader.match(code);
        if (depthBeforeLine == 0 && !continuedFromPreviousLine
            && (continuationDepth > 0 || explicitContinuation)
            && possibleHeader.hasMatch()) {
            pendingSuiteKind = possibleHeader.captured(1).simplified();
            pendingSuiteIndentation = indentation;
            pendingSuiteLine = lineNumber;
        }
        if (depthBeforeLine > 0 || continuedFromPreviousLine) {
            if (continuationDepth == 0 && !explicitContinuation && !pendingSuiteKind.isEmpty()) {
                const int colon = topLevelColon(code);
                if (colon < 0) {
                    result.push_back(diagnostic(pendingSuiteLine, 0, QStringLiteral("Expected ':'")));
                } else if (code.mid(colon + 1).trimmed().isEmpty()) {
                    expectsIndentedBlock = true;
                    suiteIndentation = pendingSuiteIndentation;
                    suiteLine = pendingSuiteLine;
                }
                pendingSuiteKind.clear();
            }
            continue;
        }
        if (continuationDepth > 0 || explicitContinuation) continue;

        if (expectsIndentedBlock) {
            if (indentation <= suiteIndentation) {
                result.push_back(diagnostic(suiteLine, 0,
                    QStringLiteral("Expected an indented block")));
            } else if (indentation > indentationLevels.constLast()) {
                indentationLevels.push_back(indentation);
            }
            expectsIndentedBlock = false;
        } else {
            while (indentationLevels.size() > 1
                   && indentation < indentationLevels.constLast()) indentationLevels.removeLast();
            if (indentation > indentationLevels.constLast()) {
                result.push_back(diagnostic(lineNumber, 0, QStringLiteral("Unexpected indentation")));
            } else if (indentation != indentationLevels.constLast()) {
                result.push_back(diagnostic(lineNumber, 0, QStringLiteral("Inconsistent indentation")));
            }
        }

        const auto header = possibleHeader;
        if (!header.hasMatch()) continue;
        const int colon = topLevelColon(code);
        if (colon < 0) {
            result.push_back(diagnostic(lineNumber, qMax(0, sourceLine.size() - 1),
                                        QStringLiteral("Expected ':'")));
            continue;
        }

        const QString kind = header.captured(1).simplified();
        const QString beforeColon = code.left(colon).trimmed();
        bool malformed = false;
        if (kind == QStringLiteral("def") || kind == QStringLiteral("async def")) {
            static const QRegularExpression definition(QStringLiteral(
                R"(^(?:async\s+)?def\s+[A-Za-z_][A-Za-z0-9_]*\s*\(.*\)\s*(?:->\s*.+)?$)"));
            malformed = !definition.match(beforeColon).hasMatch();
        } else if (kind == QStringLiteral("class")) {
            static const QRegularExpression classDefinition(QStringLiteral(
                R"(^class\s+[A-Za-z_][A-Za-z0-9_]*(?:\s*\(.*\))?$)"));
            malformed = !classDefinition.match(beforeColon).hasMatch();
        } else if (kind == QStringLiteral("for") || kind == QStringLiteral("async for")) {
            malformed = !beforeColon.contains(QRegularExpression(QStringLiteral(R"(\s+in\s+)")));
        } else if (kind == QStringLiteral("if") || kind == QStringLiteral("elif")
                   || kind == QStringLiteral("while") || kind == QStringLiteral("with")
                   || kind == QStringLiteral("async with") || kind == QStringLiteral("match")
                   || kind == QStringLiteral("case")) {
            malformed = beforeColon.mid(kind.size()).trimmed().isEmpty();
        }
        if (malformed) {
            result.push_back(diagnostic(lineNumber, indentationLength,
                QStringLiteral("Malformed %1 statement").arg(kind)));
        }

        if (code.mid(colon + 1).trimmed().isEmpty()) {
            expectsIndentedBlock = true;
            suiteIndentation = indentation;
            suiteLine = lineNumber;
        }
    }
    if (expectsIndentedBlock)
        result.push_back(diagnostic(suiteLine, 0, QStringLiteral("Expected an indented block")));
    return result;
}

CommentSyntax PythonLanguagePlugin::commentSyntax() const
{
    return {QStringLiteral("#"), {}, {}};
}

QString PythonLanguagePlugin::scratchFileName() const
{
    return QStringLiteral("main.py");
}

QString PythonLanguagePlugin::scratchTemplate() const
{
    return QStringLiteral("print(\"Hello from a temporary Python workspace\")\n");
}
