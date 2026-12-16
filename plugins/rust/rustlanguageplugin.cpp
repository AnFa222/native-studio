#include "rustlanguageplugin.h"

#include <QDir>
#include "environmenthelp.h"
#include <QFileInfo>
#include <QStandardPaths>

namespace {
// Directory holding the nearest Cargo.toml at or above the file, or an empty string.
QString cargoRoot(const QString &filePath)
{
    QDir dir = QFileInfo(filePath).absoluteDir();
    for (int hops = 0; hops < 8; ++hops) {
        if (dir.exists(QStringLiteral("Cargo.toml"))) return dir.absolutePath();
        if (!dir.cdUp()) break;
    }
    return {};
}
QString cargoExecutable()
{
    QString path = QStandardPaths::findExecutable(QStringLiteral("cargo"));
    if (path.isEmpty()) {
        const QString home = QDir::homePath() + QStringLiteral("/.cargo/bin");
        path = QStandardPaths::findExecutable(QStringLiteral("cargo"), {home});
    }
    return path;
}
QString rustcExecutable()
{
    QString path = QStandardPaths::findExecutable(QStringLiteral("rustc"));
    if (path.isEmpty())
        path = QStandardPaths::findExecutable(QStringLiteral("rustc"), {QDir::homePath() + QStringLiteral("/.cargo/bin")});
    return path;
}
QString singleFileOutput(const QString &filePath)
{
    const QFileInfo info(filePath);
#ifdef Q_OS_WIN
    return info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral(".exe"));
#else
    return info.absoluteDir().filePath(info.completeBaseName());
#endif
}
}

const LanguageSpec &RustLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("Rust");
        s.extensions = {QStringLiteral("rs")};
        const QStringList keywords{"as", "async", "await", "break", "const", "continue", "crate", "dyn", "else",
            "enum", "extern", "fn", "for", "if", "impl", "in", "let", "loop", "match", "mod", "move", "mut",
            "pub", "ref", "return", "self", "Self", "static", "struct", "super", "trait", "type", "unsafe",
            "use", "where", "while"};
        const QStringList types{"i8", "i16", "i32", "i64", "i128", "isize", "u8", "u16", "u32", "u64", "u128",
            "usize", "f32", "f64", "bool", "char", "str", "String", "Vec", "Option", "Result", "Box", "Rc",
            "Arc", "HashMap", "HashSet", "BTreeMap", "Some", "None", "Ok", "Err"};
        s.rules = {
            {QStringLiteral(R"(\b[a-z_][a-z0-9_]*(?=\s*(?:::<[^>]*>)?\())"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(\b[A-Z][A-Za-z0-9_]*\b)"), QStringLiteral("type"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(keywords.join(QLatin1Char('|'))), QStringLiteral("keyword"), 0},
            {QStringLiteral("\\b(?:%1)\\b").arg(types.join(QLatin1Char('|'))), QStringLiteral("type"), 0},
            {QStringLiteral(R"(\b(?:true|false)\b)"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(\b[A-Za-z_][A-Za-z0-9_]*!)"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(#!?\[[^\]]*\])"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"('[a-z_][a-z0-9_]*\b(?!'))"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(\b(?:0x[0-9a-fA-F_]+|0b[01_]+|0o[0-7_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?(?:[iuf](?:8|16|32|64|128|size))?)\b)"),
             QStringLiteral("number"), 0},
            {QStringLiteral(R"("(?:\\.|[^"\\])*")"), QStringLiteral("string"), 0},
            {QStringLiteral(R"('(?:\\.|[^'\\])')"), QStringLiteral("string"), 0},
            {QStringLiteral(R"(//.*$)"), QStringLiteral("comment"), 0},
        };
        s.multiline = {{QStringLiteral("/*"), QStringLiteral("*/"), QStringLiteral("comment")}};
        s.respectStrings = true;
        s.lineComment = QStringLiteral("//");
        s.completions = keywords + types + QStringList{"println!", "format!", "vec!", "panic!", "assert!", "assert_eq!"};
        s.comment = {QStringLiteral("//"), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{[(");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> RustLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    // Lifetimes ('a) and char literals share the quote character: blank char literals ('{', '\n')
    // up front, then only double-quoted strings need skipping.
    static const QRegularExpression charLiteral(QStringLiteral(R"('(?:\\[^'\n]+|[^'\\\n])')"));
    QString code = documentText;
    for (auto it = charLiteral.globalMatch(documentText); it.hasNext();) {
        const auto match = it.next();
        code.replace(match.capturedStart(), match.capturedLength(), QString(match.capturedLength(), QLatin1Char(' ')));
    }
    QList<CodeDiagnostic> result = RuleLanguage::bracketDiagnostics(
        RuleLanguage::blankCommentsAndStrings(code, true, true, false, false));
    for (CodeDiagnostic &diagnostic : result) diagnostic.severity = DiagnosticSeverity::Warning;
    return result;
}

QList<CodeSymbol> RustLanguagePlugin::documentSymbols(const QString &documentText) const
{
    using RuleLanguage::SymbolPattern;
    static const QString vis = QStringLiteral(R"(^\s*(?:pub(?:\([^)]*\))?\s+)?)");
    static const QList<SymbolPattern> patterns = {
        {QRegularExpression(vis + R"(mod\s+([A-Za-z_]\w*))"), QStringLiteral("namespace"), true, false},
        {QRegularExpression(vis + R"(struct\s+([A-Za-z_]\w*))"), QStringLiteral("struct"), true, false},
        {QRegularExpression(vis + R"(enum\s+([A-Za-z_]\w*))"), QStringLiteral("enum"), true, false},
        {QRegularExpression(vis + R"((?:unsafe\s+)?trait\s+([A-Za-z_]\w*))"), QStringLiteral("interface"), true, false},
        {QRegularExpression(R"(^\s*(?:unsafe\s+)?impl(?:<[^>]*>)?\s+(?:[\w:<>,\s&']+\s+for\s+)?([A-Za-z_][\w:]*))"),
         QStringLiteral("class"), true, false},
        {QRegularExpression(vis + R"((?:const\s+)?(?:async\s+)?(?:unsafe\s+)?(?:extern\s+"[^"]*"\s+)?fn\s+([A-Za-z_]\w*))"),
         QStringLiteral("function"), false, false},
        {QRegularExpression(vis + R"((?:const|static)\s+([A-Z_][A-Z0-9_]*)\s*:)"), QStringLiteral("constant"), false, false},
        {QRegularExpression(vis + R"(type\s+([A-Za-z_]\w*))"), QStringLiteral("type"), false, false},
    };
    QList<CodeSymbol> symbols = RuleLanguage::braceSymbols(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, false, false), patterns);
    // fns directly inside impl/trait blocks are methods.
    for (int i = 0; i < symbols.size(); ++i) {
        if (symbols[i].kind != QLatin1String("function") || symbols[i].depth == 0) continue;
        for (int j = i - 1; j >= 0; --j) {
            if (symbols[j].depth < symbols[i].depth) {
                if (symbols[j].kind == QLatin1String("class") || symbols[j].kind == QLatin1String("interface"))
                    symbols[i].kind = QStringLiteral("method");
                break;
            }
        }
    }
    return symbols;
}

RunConfiguration RustLanguagePlugin::buildConfiguration(const QString &filePath) const
{
    const QString root = cargoRoot(filePath);
    if (!root.isEmpty()) {
        const QString cargo = cargoExecutable();
        if (cargo.isEmpty()) return {};
        return {cargo, {QStringLiteral("build"), QStringLiteral("--color"), QStringLiteral("never")}, root};
    }
    const QString rustc = rustcExecutable();
    if (rustc.isEmpty()) return {};
    return {rustc, {QStringLiteral("--color"), QStringLiteral("never"), QFileInfo(filePath).fileName(),
                    QStringLiteral("-o"), singleFileOutput(filePath)},
            QFileInfo(filePath).absolutePath()};
}

RunConfiguration RustLanguagePlugin::runBuiltConfiguration(const QString &filePath) const
{
    const QString root = cargoRoot(filePath);
    if (!root.isEmpty()) {
        const QString cargo = cargoExecutable();
        return {cargo, {QStringLiteral("run"), QStringLiteral("--color"), QStringLiteral("never")}, root};
    }
    return {singleFileOutput(filePath), {}, QFileInfo(filePath).absolutePath()};
}

QList<BuildProblem> RustLanguagePlugin::parseBuildOutput(const QString &output,
                                                         const QString &workingDirectory) const
{
    // rustc/cargo print "error[E0425]: message" followed by " --> src/main.rs:3:5".
    QList<BuildProblem> problems;
    static const QRegularExpression headline(QStringLiteral(R"(^(error|warning)(?:\[[A-Z0-9]+\])?:\s*(.*)$)"));
    static const QRegularExpression location(QStringLiteral(R"(^\s*-->\s*(.+?):(\d+):(\d+)\s*$)"));
    BuildProblem pending;
    bool havePending = false;
    const auto flush = [&] {
        if (havePending && !pending.message.startsWith(QLatin1String("aborting due to"))
            && !pending.message.contains(QLatin1String("warning emitted"))
            && !pending.message.contains(QLatin1String("warnings emitted")))
            problems.push_back(pending);
        havePending = false;
        pending = {};
    };
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        auto match = headline.match(line);
        if (match.hasMatch() && !raw.startsWith(QLatin1Char(' '))) {
            flush();
            pending.severity = match.captured(1) == QLatin1String("warning")
                ? DiagnosticSeverity::Warning : DiagnosticSeverity::Error;
            pending.message = match.captured(2);
            havePending = true;
            continue;
        }
        match = location.match(raw);
        if (match.hasMatch() && havePending && pending.line == 0) {
            const QString file = match.captured(1);
            pending.filePath = QFileInfo(file).isAbsolute()
                ? QDir::cleanPath(file) : QDir::cleanPath(QDir(workingDirectory).filePath(file));
            pending.line = match.captured(2).toInt();
            pending.column = match.captured(3).toInt();
        }
    }
    flush();
    return problems;
}

QString RustLanguagePlugin::toolchainHelp() const
{
    return QStringLiteral("Rust was not found. Install it from https://rustup.rs and make sure cargo and "
                          "rustc are on your PATH (or in ~/.cargo/bin).");
}

QString RustLanguagePlugin::environmentName() const
{
    return QObject::tr("Cargo workspace (target and install folders)");
}

RunConfiguration RustLanguagePlugin::createEnvironment(const QString &directory) const
{
    return EnvironmentHelp::toolCommand(cargoExecutable(), {QStringLiteral("--version")}, directory);
}

QString RustLanguagePlugin::activationCommand(const QString &directory) const
{
    const QDir root(directory);
    return EnvironmentHelp::activationLine({{QStringLiteral("CARGO_TARGET_DIR"), root.filePath(QStringLiteral("target"))},
                                            {QStringLiteral("CARGO_INSTALL_ROOT"), directory}},
                                           {root.filePath(QStringLiteral("bin"))});
}

RunConfiguration RustLanguagePlugin::runInEnvironment(const QString &, const QString &) const
{
    return {};
}

QString RustLanguagePlugin::scratchFileName() const
{
    return QStringLiteral("main.rs");
}

QString RustLanguagePlugin::scratchTemplate() const
{
    return QStringLiteral("fn main() {\n    println!(\"Hello from a temporary Rust workspace\");\n}\n");
}
