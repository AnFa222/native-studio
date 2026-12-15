#include "jsonlanguageplugin.h"

#include <QJsonDocument>
#include <QJsonParseError>

const LanguageSpec &JsonLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("JSON");
        s.extensions = {QStringLiteral("json"), QStringLiteral("jsonc"), QStringLiteral("webmanifest"),
                        QStringLiteral("geojson")};
        s.rules = {
            {QStringLiteral(R"("(?:\\.|[^"\\])*")"), QStringLiteral("string"), 0},
            {QStringLiteral(R"(("(?:\\.|[^"\\])*")\s*:)"), QStringLiteral("property"), 1},
            {QStringLiteral(R"(-?\b\d+(?:\.\d+)?(?:[eE][+-]?\d+)?\b)"), QStringLiteral("number"), 0},
            {QStringLiteral(R"(\b(?:true|false|null)\b)"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(//.*$)"), QStringLiteral("comment"), 0},
        };
        s.multiline = {{QStringLiteral("/*"), QStringLiteral("*/"), QStringLiteral("comment")}};
        s.completions = {QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("null")};
        s.comment = {QStringLiteral("//"), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{[");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> JsonLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.trimmed().isEmpty() || documentText.size() > 4 * 1024 * 1024) return {};
    // Comments are tolerated (JSONC); only real syntax errors are reported.
    const QByteArray bytes = RuleLanguage::blankCommentsAndStrings(
        documentText, true, true, false, false, false).toUtf8();
    QJsonParseError error;
    QJsonDocument::fromJson(bytes, &error);
    if (error.error == QJsonParseError::NoError) return {};
    // QJsonParseError::offset counts UTF-8 bytes; convert to a character offset.
    const qsizetype offset = QString::fromUtf8(bytes.left(error.offset)).size();
    const auto where = RuleLanguage::locate(documentText, offset);
    return {{where.line, where.column, 1, DiagnosticSeverity::Error, error.errorString()}};
}

QList<CodeSymbol> JsonLanguagePlugin::documentSymbols(const QString &documentText) const
{
    QList<CodeSymbol> symbols;
    static const QRegularExpression key(QStringLiteral(R"re(^(\s*)"((?:\\.|[^"\\])*)"\s*:\s*(.*)$)re"));
    RuleLanguage::IndentDepth depths;
    const QStringList lines = documentText.split(QLatin1Char('\n'));
    for (int line = 0; line < lines.size(); ++line) {
        const auto match = key.match(lines.at(line));
        if (!match.hasMatch()) continue;
        const QString value = match.captured(3).trimmed();
        const bool container = value.startsWith(QLatin1Char('{')) || value.startsWith(QLatin1Char('['));
        const int depth = depths.depthFor(static_cast<int>(match.captured(1).size()));
        if (depth > 2 && !container) continue;
        symbols.push_back({match.captured(2), container ? QStringLiteral("object") : QStringLiteral("key"),
                           line, static_cast<int>(match.capturedStart(2)), depth});
    }
    return symbols;
}
