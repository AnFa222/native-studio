#include "rulelanguage.h"

#include <QColor>
#include <QFont>
#include <QSettings>

namespace {

QTextCharFormat formatFor(const QString &kind, bool light)
{
    QTextCharFormat format;
    const auto color = [&](const char *dark, const char *lightColor) {
        format.setForeground(QColor(QString::fromLatin1(light ? lightColor : dark)));
    };
    if (kind == QStringLiteral("keyword")) { color("#c586c0", "#8250df"); format.setFontWeight(QFont::DemiBold); }
    else if (kind == QStringLiteral("type")) color("#4ec9b0", "#1f6f78");
    else if (kind == QStringLiteral("string")) color("#ce9178", "#a40e26");
    else if (kind == QStringLiteral("number")) color("#b5cea8", "#116329");
    else if (kind == QStringLiteral("comment")) { color("#6a9955", "#1a7f37"); format.setFontItalic(true); }
    else if (kind == QStringLiteral("function")) color("#dcdcaa", "#9a6700");
    else if (kind == QStringLiteral("constant")) color("#569cd6", "#0969da");
    else if (kind == QStringLiteral("tag")) color("#569cd6", "#0969da");
    else if (kind == QStringLiteral("attribute") || kind == QStringLiteral("property")) color("#9cdcfe", "#0550ae");
    else if (kind == QStringLiteral("heading")) { color("#569cd6", "#0969da"); format.setFontWeight(QFont::Bold); }
    else if (kind == QStringLiteral("strong")) format.setFontWeight(QFont::Bold);
    else if (kind == QStringLiteral("emphasis")) format.setFontItalic(true);
    else if (kind == QStringLiteral("code")) color("#ce9178", "#a40e26");
    else if (kind == QStringLiteral("link")) { color("#3794ff", "#0969da"); format.setFontUnderline(true); }
    else if (kind == QStringLiteral("quote")) { color("#6a9955", "#57606a"); format.setFontItalic(true); }
    else if (kind == QStringLiteral("punctuation")) color("#808080", "#6e7781");
    return format;
}

}

RuleHighlighter::RuleHighlighter(QTextDocument *document, const LanguageSpec &spec)
    : QSyntaxHighlighter(document), m_multiline(spec.multiline)
    , m_respectStrings(spec.respectStrings), m_lineComment(spec.lineComment)
{
    const bool light = QSettings().value(QStringLiteral("appearance/theme"),
                                         QStringLiteral("dark")).toString() == QStringLiteral("light");
    for (const HighlightRule &rule : spec.rules) {
        CompiledRule compiled;
        compiled.regex = QRegularExpression(rule.pattern);
        compiled.format = formatFor(rule.kind, light);
        compiled.group = rule.group;
        if (compiled.regex.isValid()) m_rules.push_back(compiled);
    }
    for (const MultilineRule &rule : m_multiline) m_multilineFormats.push_back(formatFor(rule.kind, light));
}

int RuleHighlighter::insideQuotesOrComment(const QString &text, int position) const
{
    QChar quote;
    for (int index = 0; index < position; ++index) {
        const QChar ch = text.at(index);
        if (!quote.isNull()) {
            if (ch == QLatin1Char('\\')) ++index;
            else if (ch == quote) quote = QChar();
            continue;
        }
        if (ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch == QLatin1Char('`')) { quote = ch; continue; }
        if (!m_lineComment.isEmpty() && text.mid(index, m_lineComment.size()) == m_lineComment) return 2;
    }
    return quote.isNull() ? 0 : 1;
}

void RuleHighlighter::highlightBlock(const QString &text)
{
    setCurrentBlockState(0);
    for (const CompiledRule &rule : std::as_const(m_rules)) {
        auto matches = rule.regex.globalMatch(text);
        while (matches.hasNext()) {
            const auto match = matches.next();
            const int start = match.capturedStart(rule.group);
            const int length = match.capturedLength(rule.group);
            if (start >= 0 && length > 0) setFormat(start, length, rule.format);
        }
    }
    if (m_multiline.isEmpty()) return;

    int position = 0;
    const int previous = previousBlockState();
    if (previous > 0 && previous <= m_multiline.size()) {
        const MultilineRule &rule = m_multiline.at(previous - 1);
        const int end = text.indexOf(rule.end);
        if (end < 0) {
            setFormat(0, text.size(), m_multilineFormats.at(previous - 1));
            setCurrentBlockState(previous);
            return;
        }
        position = end + rule.end.size();
        setFormat(0, position, m_multilineFormats.at(previous - 1));
    }
    while (position < text.size()) {
        int best = -1;
        int bestIndex = -1;
        for (int index = 0; index < m_multiline.size(); ++index) {
            int at = text.indexOf(m_multiline.at(index).start, position);
            while (at >= 0 && m_respectStrings) {
                const int where = insideQuotesOrComment(text, at);
                if (where == 0) break;
                at = where == 2 ? -1 : text.indexOf(m_multiline.at(index).start, at + 1);
            }
            if (at >= 0 && (best < 0 || at < best)) { best = at; bestIndex = index; }
        }
        if (best < 0) break;
        const MultilineRule &rule = m_multiline.at(bestIndex);
        const int end = text.indexOf(rule.end, best + rule.start.size());
        if (end < 0) {
            setFormat(best, text.size() - best, m_multilineFormats.at(bestIndex));
            setCurrentBlockState(bestIndex + 1);
            return;
        }
        const int length = end + rule.end.size() - best;
        setFormat(best, length, m_multilineFormats.at(bestIndex));
        position = best + length;
    }
}

QSyntaxHighlighter *RuleLanguagePlugin::createHighlighter(QTextDocument *document)
{
    return new RuleHighlighter(document, spec());
}

int RuleLanguagePlugin::indentationDeltaAfterLine(const QString &lineText) const
{
    const QString trimmed = lineText.trimmed();
    if (trimmed.isEmpty()) return 0;
    return spec().indentOpeners.contains(trimmed.back()) ? 1 : 0;
}

namespace RuleLanguage {

Location locate(const QString &text, qsizetype offset)
{
    Location location;
    const qsizetype end = qMin(offset, text.size());
    qsizetype lineStart = 0;
    for (qsizetype index = 0; index < end; ++index)
        if (text.at(index) == QLatin1Char('\n')) { ++location.line; lineStart = index + 1; }
    location.column = static_cast<int>(end - lineStart);
    return location;
}

QString blankCommentsAndStrings(const QString &text, bool lineComments, bool blockComments,
                                bool singleQuotes, bool backticks, bool blankStrings)
{
    QString result = text;
    const auto blank = [&result](qsizetype from, qsizetype to) {
        for (qsizetype index = from; index < to && index < result.size(); ++index)
            if (result.at(index) != QLatin1Char('\n')) result[index] = QLatin1Char(' ');
    };
    for (qsizetype index = 0; index < text.size();) {
        const QChar ch = text.at(index);
        const QChar next = index + 1 < text.size() ? text.at(index + 1) : QChar();
        if (lineComments && ch == QLatin1Char('/') && next == QLatin1Char('/')) {
            qsizetype end = text.indexOf(QLatin1Char('\n'), index);
            if (end < 0) end = text.size();
            blank(index, end);
            index = end;
        } else if (blockComments && ch == QLatin1Char('/') && next == QLatin1Char('*')) {
            qsizetype end = text.indexOf(QStringLiteral("*/"), index + 2);
            end = end < 0 ? text.size() : end + 2;
            blank(index, end);
            index = end;
        } else if (ch == QLatin1Char('"') || (singleQuotes && ch == QLatin1Char('\''))
                   || (backticks && ch == QLatin1Char('`'))) {
            qsizetype end = index + 1;
            while (end < text.size()) {
                if (text.at(end) == QLatin1Char('\\')) { end += 2; continue; }
                if (text.at(end) == ch) { ++end; break; }
                if (text.at(end) == QLatin1Char('\n') && ch != QLatin1Char('`')) break;   // unterminated
                ++end;
            }
            if (blankStrings) blank(index, end);
            index = end;
        } else {
            ++index;
        }
    }
    return result;
}

QList<CodeDiagnostic> bracketDiagnostics(const QString &blanked)
{
    struct Open { QChar ch; qsizetype offset; };
    QList<Open> stack;
    QList<CodeDiagnostic> result;
    const auto closerFor = [](QChar open) {
        return open == QLatin1Char('(') ? QLatin1Char(')') : open == QLatin1Char('[') ? QLatin1Char(']')
                                                                                       : QLatin1Char('}');
    };
    for (qsizetype index = 0; index < blanked.size(); ++index) {
        const QChar ch = blanked.at(index);
        if (ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{')) {
            stack.push_back({ch, index});
        } else if (ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}')) {
            const Location where = locate(blanked, index);
            if (stack.isEmpty()) {
                result.push_back({where.line, where.column, 1, DiagnosticSeverity::Error,
                                  QStringLiteral("Unmatched '%1'").arg(ch)});
            } else if (closerFor(stack.back().ch) != ch) {
                result.push_back({where.line, where.column, 1, DiagnosticSeverity::Error,
                                  QStringLiteral("Expected '%1' but found '%2'")
                                      .arg(closerFor(stack.back().ch)).arg(ch)});
                stack.removeLast();
            } else {
                stack.removeLast();
            }
        }
    }
    for (const Open &open : stack) {
        const Location where = locate(blanked, open.offset);
        result.push_back({where.line, where.column, 1, DiagnosticSeverity::Error,
                          QStringLiteral("Unclosed '%1'").arg(open.ch)});
    }
    return result;
}

QList<CodeSymbol> braceSymbols(const QString &blanked, const QList<SymbolPattern> &patterns)
{
    QList<CodeSymbol> symbols;
    const QStringList lines = blanked.split(QLatin1Char('\n'));
    int depth = 0;
    QList<int> containers;
    for (int line = 0; line < lines.size(); ++line) {
        const QString &text = lines.at(line);
        while (!containers.isEmpty() && depth <= containers.back()) containers.removeLast();
        for (const SymbolPattern &pattern : patterns) {
            if (pattern.insideContainer && (containers.isEmpty() || depth != containers.back() + 1)) continue;
            const auto match = pattern.regex.match(text);
            if (!match.hasMatch()) continue;
            symbols.push_back({match.captured(1), pattern.kind, line,
                               static_cast<int>(match.capturedStart(1)), depth});
            if (pattern.container) containers.push_back(depth);
            break;
        }
        for (const QChar ch : text) {
            if (ch == QLatin1Char('{')) ++depth;
            else if (ch == QLatin1Char('}')) depth = qMax(0, depth - 1);
        }
    }
    return symbols;
}

int IndentDepth::depthFor(int indent)
{
    while (!m_stack.isEmpty() && m_stack.back() >= indent) m_stack.removeLast();
    const int depth = static_cast<int>(m_stack.size());
    m_stack.push_back(indent);
    return depth;
}

}
