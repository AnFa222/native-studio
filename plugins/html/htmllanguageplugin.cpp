#include "htmllanguageplugin.h"

namespace {
const QStringList &voidElements()
{
    static const QStringList value{"area", "base", "br", "col", "embed", "hr", "img", "input", "link",
                                   "meta", "param", "source", "track", "wbr"};
    return value;
}
}

const LanguageSpec &HtmlLanguagePlugin::spec() const
{
    static const LanguageSpec value = [] {
        LanguageSpec s;
        s.name = QStringLiteral("HTML");
        s.extensions = {QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("xhtml"),
                        QStringLiteral("svg"), QStringLiteral("xml")};
        s.rules = {
            {QStringLiteral(R"(&#?\w+;)"), QStringLiteral("constant"), 0},
            {QStringLiteral(R"(</?[A-Za-z][\w:-]*|/?>)"), QStringLiteral("tag"), 0},
            {QStringLiteral(R"(<!DOCTYPE[^>]*>|<\?[^>]*\?>)"), QStringLiteral("keyword"), 0},
            {QStringLiteral(R"(\s([A-Za-z_:@][\w:.-]*)(?=\s*=))"), QStringLiteral("attribute"), 1},
            {QStringLiteral(R"("[^"]*"|'[^']*')"), QStringLiteral("string"), 0},
        };
        s.multiline = {{QStringLiteral("<!--"), QStringLiteral("-->"), QStringLiteral("comment")}};
        s.completions = {"a", "article", "aside", "body", "button", "canvas", "div", "footer", "form",
            "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "html", "img", "input", "label", "li",
            "link", "main", "meta", "nav", "ol", "option", "p", "script", "section", "select", "span",
            "style", "table", "tbody", "td", "textarea", "th", "thead", "title", "tr", "ul",
            "class", "id", "href", "src", "alt", "style", "type", "name", "value", "placeholder"};
        s.comment = {QString(), QStringLiteral("<!--"), QStringLiteral("-->")};
        return s;
    }();
    return value;
}

int HtmlLanguagePlugin::indentationDeltaAfterLine(const QString &lineText) const
{
    static const QRegularExpression opening(QStringLiteral(R"(^\s*<([A-Za-z][\w:-]*)(?:\s[^<>]*)?>\s*$)"));
    const auto match = opening.match(lineText);
    if (!match.hasMatch() || lineText.trimmed().endsWith(QStringLiteral("/>"))) return 0;
    return voidElements().contains(match.captured(1).toLower()) ? 0 : 1;
}

QList<CodeDiagnostic> HtmlLanguagePlugin::diagnostics(const QString &documentText) const
{
    if (documentText.size() > 2 * 1024 * 1024) return {};
    // XML-like documents (svg/xml) are validated the same way; the rules below only warn.
    QString code = documentText;
    static const QRegularExpression comment(QStringLiteral(R"(<!--.*?-->)"),
                                             QRegularExpression::DotMatchesEverythingOption);
    for (auto it = comment.globalMatch(documentText); it.hasNext();) {
        const auto match = it.next();
        for (qsizetype i = match.capturedStart(); i < match.capturedEnd(); ++i)
            if (code.at(i) != QLatin1Char('\n')) code[i] = QLatin1Char(' ');
    }
    static const QRegularExpression tag(QStringLiteral(R"(<(/?)([A-Za-z][\w:-]*)((?:"[^"]*"|'[^']*'|[^<>"'])*?)(/?)>)"));
    struct Open { QString name; qsizetype offset; };
    QList<Open> stack;
    QList<CodeDiagnostic> result;
    qsizetype searchFrom = 0;
    for (;;) {
        const auto match = tag.match(code, searchFrom);
        if (!match.hasMatch()) break;
        searchFrom = match.capturedEnd();
        const QString name = match.captured(2).toLower();
        const bool closing = !match.captured(1).isEmpty();
        const bool selfClosing = !match.captured(4).isEmpty();
        if (!closing && (name == QStringLiteral("script") || name == QStringLiteral("style"))
            && !selfClosing) {
            // Skip raw-text content up to the matching close tag.
            const qsizetype end = code.indexOf(QStringLiteral("</") + name, searchFrom, Qt::CaseInsensitive);
            stack.push_back({name, match.capturedStart()});
            searchFrom = end < 0 ? code.size() : end;
            continue;
        }
        if (!closing) {
            if (!selfClosing && !voidElements().contains(name)) stack.push_back({name, match.capturedStart()});
            continue;
        }
        if (voidElements().contains(name)) continue;
        const auto where = RuleLanguage::locate(documentText, match.capturedStart());
        int found = -1;
        for (int index = static_cast<int>(stack.size()) - 1; index >= 0; --index)
            if (stack.at(index).name == name) { found = index; break; }
        if (found < 0) {
            result.push_back({where.line, where.column, static_cast<int>(match.capturedLength()),
                              DiagnosticSeverity::Warning,
                              QStringLiteral("Unexpected closing tag </%1>").arg(name)});
            continue;
        }
        // Tags opened inside the one being closed were never closed.
        for (int index = static_cast<int>(stack.size()) - 1; index > found; --index) {
            const auto openWhere = RuleLanguage::locate(documentText, stack.at(index).offset);
            result.push_back({openWhere.line, openWhere.column, 1, DiagnosticSeverity::Warning,
                              QStringLiteral("<%1> is never closed").arg(stack.at(index).name)});
        }
        stack.resize(found);
    }
    for (const Open &open : stack) {
        const auto where = RuleLanguage::locate(documentText, open.offset);
        result.push_back({where.line, where.column, 1, DiagnosticSeverity::Warning,
                          QStringLiteral("<%1> is never closed").arg(open.name)});
    }
    return result;
}

QList<CodeSymbol> HtmlLanguagePlugin::documentSymbols(const QString &documentText) const
{
    static const QRegularExpression heading(QStringLiteral(R"(<(h[1-6])\b[^>]*>(.*?)(?:</h[1-6]>|$))"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression idTag(QStringLiteral(R"(<([A-Za-z][\w:-]*)\b[^>]*\bid\s*=\s*["']([^"']+)["'])"));
    QList<CodeSymbol> symbols;
    RuleLanguage::IndentDepth depths;
    const QStringList lines = documentText.split(QLatin1Char('\n'));
    for (int line = 0; line < lines.size(); ++line) {
        const QString &text = lines.at(line);
        int indent = 0;
        while (indent < text.size() && text.at(indent).isSpace()) ++indent;
        auto match = heading.match(text);
        if (match.hasMatch()) {
            const QString title = match.captured(2).remove(QRegularExpression(QStringLiteral("<[^>]*>"))).simplified();
            symbols.push_back({title.isEmpty() ? match.captured(1).toLower() : title,
                               match.captured(1).toLower(), line, static_cast<int>(match.capturedStart()),
                               depths.depthFor(indent)});
            continue;
        }
        match = idTag.match(text);
        if (match.hasMatch())
            symbols.push_back({QStringLiteral("#") + match.captured(2), match.captured(1).toLower(), line,
                               static_cast<int>(match.capturedStart()), depths.depthFor(indent)});
    }
    return symbols;
}
