#include "markdownlanguageplugin.h"

const LanguageSpec &MarkdownLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("Markdown");
        s.extensions = {QStringLiteral("md"), QStringLiteral("markdown"), QStringLiteral("mdown"),
                        QStringLiteral("mkd")};
        s.rules = {
            {QStringLiteral(R"(^\s*(?:[-*+]|\d+[.)])\s)"), QStringLiteral("keyword"), 0},
            {QStringLiteral(R"(^\s*>.*$)"), QStringLiteral("quote"), 0},
            {QStringLiteral(R"(^(?:-{3,}|\*{3,}|_{3,})\s*$)"), QStringLiteral("punctuation"), 0},
            {QStringLiteral(R"((?<![*\w])\*[^*\n]+\*(?!\*)|(?<![_\w])_[^_\n]+_(?![_\w]))"),
             QStringLiteral("emphasis"), 0},
            {QStringLiteral(R"(\*\*[^*\n]+\*\*|__[^_\n]+__)"), QStringLiteral("strong"), 0},
            {QStringLiteral(R"(`[^`\n]+`)"), QStringLiteral("code"), 0},
            {QStringLiteral(R"(!?\[[^\]\n]*\]\([^)\n]*\)|<https?://[^>\s]+>)"), QStringLiteral("link"), 0},
            {QStringLiteral(R"(^#{1,6}\s.*$)"), QStringLiteral("heading"), 0},
        };
        s.multiline = {{QStringLiteral("```"), QStringLiteral("```"), QStringLiteral("code")},
                       {QStringLiteral("<!--"), QStringLiteral("-->"), QStringLiteral("comment")}};
        s.comment = {QString(), QStringLiteral("<!--"), QStringLiteral("-->")};
        return s;
    }();
    return value;
}

QList<CodeSymbol> MarkdownLanguagePlugin::documentSymbols(const QString &documentText) const
{
    static const QRegularExpression heading(QStringLiteral(R"(^(#{1,6})\s+(.*?)\s*#*\s*$)"));
    QList<CodeSymbol> symbols;
    bool fenced = false;
    const QStringList lines = documentText.split(QLatin1Char('\n'));
    for (int line = 0; line < lines.size(); ++line) {
        const QString text = lines.at(line);
        if (text.trimmed().startsWith(QStringLiteral("```")) || text.trimmed().startsWith(QStringLiteral("~~~"))) {
            fenced = !fenced;
            continue;
        }
        if (fenced) continue;
        const auto match = heading.match(text);
        if (match.hasMatch() && !match.captured(2).isEmpty())
            symbols.push_back({match.captured(2), QStringLiteral("h%1").arg(match.captured(1).size()), line,
                               static_cast<int>(match.capturedStart(2)),
                               static_cast<int>(match.captured(1).size()) - 1});
    }
    return symbols;
}
