#include "typescriptlanguageplugin.h"

#include "environmenthelp.h"
#include <QFileInfo>
#include <QStandardPaths>

const LanguageSpec &TypeScriptLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("TypeScript");
        s.extensions = {QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("mts"), QStringLiteral("cts")};
        const QStringList keywords{"abstract", "as", "async", "await", "break", "case", "catch", "class",
            "const", "continue", "declare", "default", "delete", "do", "else", "enum", "export", "extends",
            "finally", "for", "from", "function", "get", "if", "implements", "import", "in", "infer",
            "instanceof", "interface", "is", "keyof", "let", "module", "namespace", "new", "of", "override",
            "private", "protected", "public", "readonly", "return", "satisfies", "set", "static", "super",
            "switch", "throw", "try", "type", "typeof", "var", "void", "while", "with", "yield"};
        const QStringList types{"any", "boolean", "never", "number", "object", "string", "symbol",
            "unknown", "bigint", "Array", "Promise", "Record", "Partial", "Required", "Readonly", "Pick",
            "Omit", "Map", "Set", "Date", "Error", "RegExp", "JSON", "Math", "console", "window", "document"};
        const QStringList constants{"true", "false", "null", "undefined", "NaN", "Infinity", "this"};
        s.rules = {
            {QStringLiteral(R"(\b[A-Za-z_$][\w$]*(?=\s*[<(]))"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(\b[A-Z][A-Za-z0-9_$]*\b)"), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(keywords.join(QLatin1Char('|'))), QStringLiteral("keyword"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(types.join(QLatin1Char('|'))), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(constants.join(QLatin1Char('|'))), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(@[A-Za-z_$][\w$.]*)"), QStringLiteral("constant"), 0},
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
        s.completions = keywords + types + constants;
        s.comment = {QStringLiteral("//"), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{[(");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> TypeScriptLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    QList<CodeDiagnostic> result = RuleLanguage::bracketDiagnostics(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true));
    for (CodeDiagnostic &diagnostic : result) diagnostic.severity = DiagnosticSeverity::Warning;
    return result;
}

QList<CodeSymbol> TypeScriptLanguagePlugin::documentSymbols(const QString &documentText) const
{
    using RuleLanguage::SymbolPattern;
    static const QString modifiers = QStringLiteral(R"(^\s*(?:export\s+)?(?:default\s+)?(?:declare\s+)?(?:abstract\s+)?)");
    static const QList<SymbolPattern> patterns = {
        {QRegularExpression(modifiers + R"(class\s+([A-Za-z_$][\w$]*))"), QStringLiteral("class"), true, false},
        {QRegularExpression(modifiers + R"(interface\s+([A-Za-z_$][\w$]*))"), QStringLiteral("interface"), true, false},
        {QRegularExpression(modifiers + R"(enum\s+([A-Za-z_$][\w$]*))"), QStringLiteral("enum"), true, false},
        {QRegularExpression(modifiers + R"((?:namespace|module)\s+([A-Za-z_$][\w$.]*))"), QStringLiteral("namespace"), true, false},
        {QRegularExpression(modifiers + R"(type\s+([A-Za-z_$][\w$]*))"), QStringLiteral("type"), false, false},
        {QRegularExpression(modifiers + R"((?:async\s+)?function\s*\*?\s*([A-Za-z_$][\w$]*))"), QStringLiteral("function"), false, false},
        {QRegularExpression(modifiers + R"((?:const|let|var)\s+([A-Za-z_$][\w$]*)\s*(?::[^=]+)?=\s*(?:async\s*)?(?:function\b|\([^)]*\)\s*(?::[^=]+)?=>|[A-Za-z_$][\w$]*\s*=>))"), QStringLiteral("function"), false, false},
        {QRegularExpression(R"(^\s*(?:(?:public|private|protected|static|readonly|override|abstract|async)\s+)*(?:get\s+|set\s+)?(#?[A-Za-z_$][\w$]*)\s*(?:<[^>]*>)?\([^)]*\)\s*(?::[^{;]+)?\{)"),
         QStringLiteral("method"), false, true},
    };
    static const QStringList notMethods{"if", "for", "while", "switch", "catch", "function", "return", "with", "constructor_"};
    QList<CodeSymbol> all = RuleLanguage::braceSymbols(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, true), patterns);
    QList<CodeSymbol> result;
    for (const CodeSymbol &symbol : all)
        if (symbol.kind != QLatin1String("method") || !notMethods.contains(symbol.name)) result.push_back(symbol);
    return result;
}

RunConfiguration TypeScriptLanguagePlugin::runConfiguration(const QString &filePath) const
{
    const QFileInfo info(filePath);
    const QString dir = info.absolutePath();
    if (info.suffix().toLower() == QStringLiteral("tsx")) return {};
    const QString tsx = QStandardPaths::findExecutable(QStringLiteral("tsx"));
    if (!tsx.isEmpty()) return {tsx, {info.fileName()}, dir};
    const QString tsNode = QStandardPaths::findExecutable(QStringLiteral("ts-node"));
    if (!tsNode.isEmpty()) return {tsNode, {info.fileName()}, dir};
    const QString deno = QStandardPaths::findExecutable(QStringLiteral("deno"));
    if (!deno.isEmpty()) return {deno, {QStringLiteral("run"), info.fileName()}, dir};
    return {};
}

QString TypeScriptLanguagePlugin::environmentName() const
{
    return QObject::tr("npm project (node_modules)");
}

RunConfiguration TypeScriptLanguagePlugin::createEnvironment(const QString &directory) const
{
    return EnvironmentHelp::toolCommand(QStringLiteral("npm"), {QStringLiteral("init"), QStringLiteral("-y")}, directory);
}

QString TypeScriptLanguagePlugin::activationCommand(const QString &directory) const
{
    const QString modules = QDir(directory).filePath(QStringLiteral("node_modules"));
    return EnvironmentHelp::activationLine({{QStringLiteral("NODE_PATH"), modules}}, {modules + QStringLiteral("/.bin")});
}

RunConfiguration TypeScriptLanguagePlugin::runInEnvironment(const QString &, const QString &) const
{
    return {};   // runs with the normal runner; the terminal has the environment's node_modules on its path
}

QString TypeScriptLanguagePlugin::scratchFileName() const
{
    return QStringLiteral("main.ts");
}

QString TypeScriptLanguagePlugin::scratchTemplate() const
{
    return QStringLiteral("const message: string = \"Hello from a temporary TypeScript workspace\";\nconsole.log(message);\n");
}
