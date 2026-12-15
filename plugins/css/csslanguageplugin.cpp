#include "csslanguageplugin.h"

const LanguageSpec &CssLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("CSS");
        s.extensions = {QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less")};
        s.rules = {
            {QStringLiteral(R"(\.[A-Za-z_-][\w-]*)"), QStringLiteral("type"), 0},
            {QStringLiteral(R"(#[A-Za-z_][\w-]*)"), QStringLiteral("function"), 0},
            {QStringLiteral(R"(:{1,2}[A-Za-z-]+)"), QStringLiteral("keyword"), 0},
            {QStringLiteral(R"(@[A-Za-z-]+)"), QStringLiteral("keyword"), 0},
            {QStringLiteral(R"([A-Za-z-]+(?=\s*:(?:[^{]*(?:;|$))))"), QStringLiteral("property"), 0},
            {QStringLiteral(R"(--[\w-]+|\$[\w-]+)"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(-?\b\d*\.?\d+(?:px|em|rem|%|vh|vw|vmin|vmax|ch|s|ms|deg|fr|pt|cm|mm|in)?\b)"),
             QStringLiteral("number"), 0},
            {QStringLiteral(R"((?<=[:\s,(])#[0-9a-fA-F]{3,8}\b(?=[;\s,)]|$))"), QStringLiteral("number"), 0},
            {QStringLiteral(R"("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')"), QStringLiteral("string"), 0},
            {QStringLiteral(R"(//.*$)"), QStringLiteral("comment"), 0},
        };
        s.multiline = {{QStringLiteral("/*"), QStringLiteral("*/"), QStringLiteral("comment")}};
        s.completions = {"align-items", "animation", "background", "background-color", "border",
            "border-radius", "box-shadow", "color", "cursor", "display", "flex", "flex-direction",
            "font-family", "font-size", "font-weight", "gap", "grid", "grid-template-columns", "height",
            "justify-content", "line-height", "margin", "max-width", "min-height", "opacity", "overflow",
            "padding", "position", "text-align", "transform", "transition", "width", "z-index",
            "@media", "@keyframes", "@import", "@font-face", "!important"};
        s.comment = {QString(), QStringLiteral("/*"), QStringLiteral("*/")};
        s.indentOpeners = QStringLiteral("{");
        return s;
    }();
    return value;
}

QList<CodeDiagnostic> CssLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    // SCSS/Less allow // comments; plain CSS does not, but treating them as comments only avoids noise.
    return RuleLanguage::bracketDiagnostics(
        RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, false));
}

QList<CodeSymbol> CssLanguagePlugin::documentSymbols(const QString &documentText) const
{
    QList<CodeSymbol> symbols;
    const QStringList lines = RuleLanguage::blankCommentsAndStrings(documentText, true, true, true, false)
                                  .split(QLatin1Char('\n'));
    const QStringList original = documentText.split(QLatin1Char('\n'));
    int depth = 0;
    for (int line = 0; line < lines.size(); ++line) {
        const QString &text = lines.at(line);
        const int brace = text.indexOf(QLatin1Char('{'));
        if (brace > 0 && depth <= 2) {
            const QString selector = original.value(line).left(brace).simplified();
            // Declarations such as "a: { ... }" nested maps are not selectors; skip property: value pairs.
            if (!selector.isEmpty() && !selector.endsWith(QLatin1Char(':'))) {
                const bool atRule = selector.startsWith(QLatin1Char('@'));
                symbols.push_back({selector, atRule ? QStringLiteral("at-rule") : QStringLiteral("rule"),
                                   line, static_cast<int>(original.value(line).indexOf(selector.left(1))),
                                   depth});
            }
        }
        for (const QChar ch : text) {
            if (ch == QLatin1Char('{')) ++depth;
            else if (ch == QLatin1Char('}')) depth = qMax(0, depth - 1);
        }
    }
    return symbols;
}
