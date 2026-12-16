#include "javascriptlanguageplugin.h"

#include "environmenthelp.h"
#include <QFileInfo>
#include <QStandardPaths>

const LanguageSpec &JavaScriptLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("JavaScript");
        s.extensions = {QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"),
                        QStringLiteral("jsx")};
        const QStringList keywords{"async", "await", "break", "case", "catch", "class", "const", "continue",
            "debugger", "default", "delete", "do", "else", "export", "extends", "finally", "for", "from",
            "function", "if", "import", "in", "instanceof", "let", "new", "of", "return", "static",
            "super", "switch", "throw", "try", "typeof", "var", "void", "while", "with", "yield", "get", "set"};
        const QStringList constants{"true", "false", "null", "undefined", "NaN", "Infinity", "this"};
        const QStringList globals{"console", "document", "window", "Promise", "Array", "Object", "JSON",
            "Math", "Map", "Set", "String", "Number", "Boolean", "Date", "RegExp", "Error", "Symbol",
            "require", "module", "process", "setTimeout", "setInterval", "fetch", "parseInt", "parseFloat"};
        s.rules = {
            {QStringLiteral(R"(\b[A-Za-z_$][\w$]*(?=\s*\())"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(\b[A-Z][A-Za-z0-9_$]*\b)"), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(keywords.join(QLatin1Char('|'))), QStringLiteral("keyword"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(constants.join(QLatin1Char('|'))), QStringLiteral("constant"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(globals.join(QLatin1Char('|'))), QStringLiteral("type"), 0},
            {QStringLiteral(R"(\b(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|\d[\d_]*(?:\.\d+)?(?:[eE][+-]?\d+)?n?)\b)"),
             QStringLiteral("number"), 0},
            {QStringLiteral(R"("(?:\\.|[^"\\])*")"), QStringLiteral("string"), 0},
            {QStringLiteral(R"('(?:\\.|[^'\\])*')"), QStringLiteral("string"), 0},
            {QStringLiteral(R"(//.*$)"), QStringLiteral("comment"), 0},
        };
        s.multiline = {{QStringLiteral("/*"), QStringLiteral("*/"), QStringLiteral("comment")},
                       {QStringLiteral("`"), QStringLiteral("`"), QStringLiteral("string")}};
        s.respectStrings = true;
        s.lineComment = QStringLiteral("//");
        s.completions = keywords + constants + globals;
        s.comment = {QStringLiteral("//"), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{[(");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> JavaScriptLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    // Regex literals and JSX can legitimately look unbalanced, so these are warnings.
    QList<CodeDiagnostic> result = RuleLanguage::bracketDiagnostics(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true));
    for (CodeDiagnostic &diagnostic : result) diagnostic.severity = DiagnosticSeverity::Warning;
    return result;
}

QList<CodeSymbol> JavaScriptLanguagePlugin::documentSymbols(const QString &documentText) const
{
    static const QRegularExpression functionPattern(QStringLiteral(
        R"(^\s*(?:export\s+)?(?:default\s+)?(?:async\s+)?function\s*\*?\s*([A-Za-z_$][\w$]*))"));
    static const QRegularExpression classPattern(QStringLiteral(
        R"(^\s*(?:export\s+)?(?:default\s+)?class\s+([A-Za-z_$][\w$]*))"));
    static const QRegularExpression arrowPattern(QStringLiteral(
        R"(^\s*(?:export\s+)?(?:const|let|var)\s+([A-Za-z_$][\w$]*)\s*=\s*(?:async\s*)?(?:function\b|\([^)]*\)\s*=>|[A-Za-z_$][\w$]*\s*=>))"));
    static const QRegularExpression methodPattern(QStringLiteral(
        R"(^\s*(?:static\s+)?(?:async\s+)?(?:get\s+|set\s+)?(#?[A-Za-z_$][\w$]*)\s*\([^)]*\)\s*\{)"));
    static const QStringList notMethods{"if", "for", "while", "switch", "catch", "function", "return", "with"};

    QList<CodeSymbol> symbols;
    const QString code = RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true);
    const QStringList lines = code.split(QLatin1Char('\n'));
    int depth = 0;
    QList<int> classDepths;
    for (int line = 0; line < lines.size(); ++line) {
        const QString &text = lines.at(line);
        while (!classDepths.isEmpty() && depth <= classDepths.back()) classDepths.removeLast();
        auto match = classPattern.match(text);
        if (match.hasMatch()) {
            symbols.push_back({match.captured(1), QStringLiteral("class"), line,
                               static_cast<int>(match.capturedStart(1)), depth});
            if (text.contains(QLatin1Char('{'))) classDepths.push_back(depth);
            else classDepths.push_back(depth);   // brace is on a following line
        } else if ((match = functionPattern.match(text)).hasMatch()
                   || (match = arrowPattern.match(text)).hasMatch()) {
            symbols.push_back({match.captured(1), QStringLiteral("function"), line,
                               static_cast<int>(match.capturedStart(1)), depth});
        } else if (!classDepths.isEmpty() && depth == classDepths.back() + 1
                   && (match = methodPattern.match(text)).hasMatch()
                   && !notMethods.contains(match.captured(1))) {
            symbols.push_back({match.captured(1), QStringLiteral("method"), line,
                               static_cast<int>(match.capturedStart(1)), depth});
        }
        for (const QChar ch : text) {
            if (ch == QLatin1Char('{')) ++depth;
            else if (ch == QLatin1Char('}')) depth = qMax(0, depth - 1);
        }
    }
    return symbols;
}

RunConfiguration JavaScriptLanguagePlugin::runConfiguration(const QString &filePath) const
{
    const QString node = QStandardPaths::findExecutable(QStringLiteral("node"));
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    if (node.isEmpty() || suffix == QStringLiteral("jsx")) return {};
    return {node, {QFileInfo(filePath).fileName()}, QFileInfo(filePath).absolutePath()};
}

QString JavaScriptLanguagePlugin::environmentName() const
{
    return QObject::tr("npm project (node_modules)");
}

RunConfiguration JavaScriptLanguagePlugin::createEnvironment(const QString &directory) const
{
    return EnvironmentHelp::toolCommand(QStringLiteral("npm"), {QStringLiteral("init"), QStringLiteral("-y")}, directory);
}

QString JavaScriptLanguagePlugin::activationCommand(const QString &directory) const
{
    const QString modules = QDir(directory).filePath(QStringLiteral("node_modules"));
    return EnvironmentHelp::activationLine({{QStringLiteral("NODE_PATH"), modules}}, {modules + QStringLiteral("/.bin")});
}

RunConfiguration JavaScriptLanguagePlugin::runInEnvironment(const QString &, const QString &) const
{
    return {};   // runs with the normal runner; the terminal has the environment's node_modules on its path
}

QString JavaScriptLanguagePlugin::scratchFileName() const
{
    return QStringLiteral("main.js");
}

QString JavaScriptLanguagePlugin::scratchTemplate() const
{
    return QStringLiteral("console.log(\"Hello from a temporary JavaScript workspace\");\n");
}
