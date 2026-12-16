#include "golanguageplugin.h"

#include <QDir>
#include "environmenthelp.h"
#include <QFileInfo>
#include <QStandardPaths>

namespace {
QString goExecutable()
{
    QString path = QStandardPaths::findExecutable(QStringLiteral("go"));
#ifdef Q_OS_WIN
    if (path.isEmpty()) path = QStandardPaths::findExecutable(QStringLiteral("go"), {QStringLiteral("C:/Program Files/Go/bin")});
#endif
    return path;
}
QString outputPath(const QString &filePath)
{
    const QFileInfo info(filePath);
#ifdef Q_OS_WIN
    return info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral(".exe"));
#else
    return info.absoluteDir().filePath(info.completeBaseName());
#endif
}
bool inModule(const QString &filePath)
{
    QDir dir = QFileInfo(filePath).absoluteDir();
    for (int hops = 0; hops < 8; ++hops) {
        if (dir.exists(QStringLiteral("go.mod"))) return true;
        if (!dir.cdUp()) break;
    }
    return false;
}
}

const LanguageSpec &GoLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("Go");
        s.extensions = {QStringLiteral("go")};
        const QStringList keywords{"break", "case", "chan", "const", "continue", "default", "defer", "else",
            "fallthrough", "for", "func", "go", "goto", "if", "import", "interface", "map", "package", "range",
            "return", "select", "struct", "switch", "type", "var"};
        const QStringList types{"bool", "byte", "complex64", "complex128", "error", "float32", "float64", "int",
            "int8", "int16", "int32", "int64", "rune", "string", "uint", "uint8", "uint16", "uint32", "uint64",
            "uintptr", "any", "comparable"};
        const QStringList builtins{"append", "cap", "clear", "close", "copy", "delete", "len", "make", "max",
            "min", "new", "panic", "print", "println", "recover"};
        s.rules = {
            {QStringLiteral(R"(\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\())"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(\b[A-Z][A-Za-z0-9_]*\b)"), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(keywords.join(QLatin1Char('|'))), QStringLiteral("keyword"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(types.join(QLatin1Char('|'))), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(builtins.join(QLatin1Char('|'))), QStringLiteral("function"), 0},
            {QStringLiteral(R"(\b(?:true|false|nil|iota)\b)"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(\b(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|0[oO]?[0-7_]+|\d[\d_]*(?:\.\d+)?(?:[eE][+-]?\d+)?i?)\b)"),
             QStringLiteral("number"), 0},
            {QStringLiteral(R"("(?:\\.|[^"\\])*")"), QStringLiteral("string"), 0},
            {QStringLiteral(R"('(?:\\.|[^'\\])+')"), QStringLiteral("string"), 0},
            {QStringLiteral(R"(//.*$)"), QStringLiteral("comment"), 0},
        };
        s.multiline = {{QStringLiteral("/*"), QStringLiteral("*/"), QStringLiteral("comment")},
                       {QStringLiteral("`"), QStringLiteral("`"), QStringLiteral("string")}};
        s.respectStrings = true;
        s.lineComment = QStringLiteral("//");
        s.completions = keywords + types + builtins;
        s.comment = {QStringLiteral("//"), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{[(");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> GoLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    QList<CodeDiagnostic> result = RuleLanguage::bracketDiagnostics(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true));
    for (CodeDiagnostic &diagnostic : result) diagnostic.severity = DiagnosticSeverity::Warning;
    return result;
}

QList<CodeSymbol> GoLanguagePlugin::documentSymbols(const QString &documentText) const
{
    using RuleLanguage::SymbolPattern;
    static const QList<SymbolPattern> patterns = {
        {QRegularExpression(R"(^func\s+\(\s*\w*\s*\*?\s*(?:\w+)(?:\[[^\]]*\])?\s*\)\s*([A-Za-z_]\w*))"),
         QStringLiteral("method"), false, false},
        {QRegularExpression(R"(^func\s+([A-Za-z_]\w*))"), QStringLiteral("function"), false, false},
        {QRegularExpression(R"(^type\s+([A-Za-z_]\w*)\s+struct\b)"), QStringLiteral("struct"), false, false},
        {QRegularExpression(R"(^type\s+([A-Za-z_]\w*)\s+interface\b)"), QStringLiteral("interface"), false, false},
        {QRegularExpression(R"(^type\s+([A-Za-z_]\w*))"), QStringLiteral("type"), false, false},
        {QRegularExpression(R"(^(?:const|var)\s+([A-Za-z_]\w*))"), QStringLiteral("constant"), false, false},
    };
    return RuleLanguage::braceSymbols(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true), patterns);
}

RunConfiguration GoLanguagePlugin::buildConfiguration(const QString &filePath) const
{
    const QString go = goExecutable();
    if (go.isEmpty()) return {};
    const QFileInfo info(filePath);
    if (inModule(filePath))
        return {go, {QStringLiteral("build"), QStringLiteral("-o"), outputPath(filePath), QStringLiteral(".")},
                info.absolutePath()};
    return {go, {QStringLiteral("build"), QStringLiteral("-o"), outputPath(filePath), info.fileName()},
            info.absolutePath()};
}

RunConfiguration GoLanguagePlugin::runBuiltConfiguration(const QString &filePath) const
{
    return {outputPath(filePath), {}, QFileInfo(filePath).absolutePath()};
}

QList<BuildProblem> GoLanguagePlugin::parseBuildOutput(const QString &output,
                                                       const QString &workingDirectory) const
{
    QList<BuildProblem> problems;
    static const QRegularExpression pattern(QStringLiteral(R"(^(?:\.[\\/])?(.+?\.go):(\d+):(?:(\d+):)?\s*(.*)$)"));
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const auto match = pattern.match(raw.trimmed());
        if (!match.hasMatch()) continue;
        BuildProblem problem;
        const QString file = match.captured(1);
        problem.filePath = QFileInfo(file).isAbsolute()
            ? QDir::cleanPath(file) : QDir::cleanPath(QDir(workingDirectory).filePath(file));
        problem.line = match.captured(2).toInt();
        problem.column = match.captured(3).toInt();
        problem.message = match.captured(4);
        problems.push_back(problem);
    }
    return problems;
}

QString GoLanguagePlugin::toolchainHelp() const
{
    return QStringLiteral("Go was not found. Install it from https://go.dev/dl and make sure the go tool is on your PATH.");
}

QString GoLanguagePlugin::environmentName() const
{
    return QObject::tr("Go workspace (GOPATH)");
}

RunConfiguration GoLanguagePlugin::createEnvironment(const QString &directory) const
{
    return EnvironmentHelp::toolCommand(goExecutable(), {QStringLiteral("version")}, directory);
}

QString GoLanguagePlugin::activationCommand(const QString &directory) const
{
    const QDir root(directory);
    return EnvironmentHelp::activationLine({{QStringLiteral("GOPATH"), root.filePath(QStringLiteral("gopath"))},
                                            {QStringLiteral("GOBIN"), root.filePath(QStringLiteral("bin"))},
                                            {QStringLiteral("GOCACHE"), root.filePath(QStringLiteral("cache"))}},
                                           {root.filePath(QStringLiteral("bin"))});
}

RunConfiguration GoLanguagePlugin::runInEnvironment(const QString &, const QString &) const
{
    return {};
}

QString GoLanguagePlugin::scratchFileName() const
{
    return QStringLiteral("main.go");
}

QString GoLanguagePlugin::scratchTemplate() const
{
    return QStringLiteral("package main\n\nimport \"fmt\"\n\nfunc main() {\n\tfmt.Println(\"Hello from a temporary Go workspace\")\n}\n");
}
