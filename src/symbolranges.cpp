#include "symbolranges.h"

#include <QStringList>

namespace SymbolRanges {

namespace {

// Replaces comments and string/char literal contents with spaces (offsets and newlines kept).
QString blank(const QString &text)
{
    QString out = text;
    const int n = static_cast<int>(text.size());
    int i = 0;
    while (i < n) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('/')) {
            while (i < n && text.at(i) != QLatin1Char('\n')) out[i++] = QLatin1Char(' ');
        } else if (c == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('*')) {
            out[i++] = QLatin1Char(' ');
            out[i++] = QLatin1Char(' ');
            while (i < n && !(text.at(i) == QLatin1Char('*') && i + 1 < n && text.at(i + 1) == QLatin1Char('/'))) {
                if (text.at(i) != QLatin1Char('\n')) out[i] = QLatin1Char(' ');
                ++i;
            }
            if (i < n) { out[i++] = QLatin1Char(' '); if (i < n) out[i++] = QLatin1Char(' '); }
        } else if (c == QLatin1Char('"') || c == QLatin1Char('`')) {
            ++i;
            while (i < n && text.at(i) != c && (c == QLatin1Char('`') || text.at(i) != QLatin1Char('\n'))) {
                if (text.at(i) == QLatin1Char('\\') && i + 1 < n && text.at(i + 1) != QLatin1Char('\n')) out[i++] = QLatin1Char(' ');
                if (i < n && text.at(i) != QLatin1Char('\n')) out[i] = QLatin1Char(' ');
                ++i;
            }
            if (i < n) ++i;
        } else if (c == QLatin1Char('\'')) {
            // Char literal ('x', '\n', '{'); a lone quote (lifetime, apostrophe) is left alone.
            int end = -1;
            if (i + 2 < n && text.at(i + 1) != QLatin1Char('\\') && text.at(i + 2) == QLatin1Char('\'')) end = i + 2;
            else if (i + 3 < n && text.at(i + 1) == QLatin1Char('\\') && text.at(i + 3) == QLatin1Char('\'')) end = i + 3;
            if (end > 0) { for (int k = i + 1; k < end; ++k) out[k] = QLatin1Char(' '); i = end + 1; }
            else ++i;
        } else {
            ++i;
        }
    }
    return out;
}

int indentOf(const QString &line)
{
    int n = 0;
    while (n < line.size() && (line.at(n) == QLatin1Char(' ') || line.at(n) == QLatin1Char('\t'))) n += line.at(n) == QLatin1Char('\t') ? 4 : 1;
    return n;
}

}

bool isCodeKind(const QString &kind)
{
    static const QStringList kinds{QStringLiteral("function"), QStringLiteral("method"), QStringLiteral("class"),
                                   QStringLiteral("struct"), QStringLiteral("interface"), QStringLiteral("enum"),
                                   QStringLiteral("enum_class"), QStringLiteral("enum_struct"), QStringLiteral("union"), QStringLiteral("def")};
    return kinds.contains(kind);
}

QList<int> endLines(const QString &text, const QList<CodeSymbol> &symbols)
{
    QList<int> result;
    const QString code = blank(text);
    const QStringList lines = code.split(QLatin1Char('\n'));
    const int lineCount = static_cast<int>(lines.size());
    for (const CodeSymbol &symbol : symbols) {
        const int start = qBound(0, symbol.line, qMax(0, lineCount - 1));
        int end = start;
        // Python-like: the header ends in ':' and the body is the more indented lines below.
        const QString header = lines.at(start).trimmed();
        if (header.endsWith(QLatin1Char(':')) && !header.contains(QLatin1Char('{'))) {
            const int base = indentOf(lines.at(start));
            int last = start;
            for (int line = start + 1; line < lineCount; ++line) {
                const QString trimmed = lines.at(line).trimmed();
                if (trimmed.isEmpty()) continue;
                if (indentOf(lines.at(line)) <= base) break;
                last = line;
            }
            result.push_back(last);
            continue;
        }
        // C-like: find the opening brace of the body, then its match. A ';' first means no body.
        int parens = 0;
        int openLine = -1;
        int openColumn = -1;
        for (int line = start; line < lineCount && line < start + 12 && openLine < 0; ++line) {
            const QString &lineText = lines.at(line);
            for (int column = (line == start ? qMax(0, symbol.column) : 0); column < lineText.size(); ++column) {
                const QChar ch = lineText.at(column);
                if (ch == QLatin1Char('(')) ++parens;
                else if (ch == QLatin1Char(')')) parens = qMax(0, parens - 1);
                else if (ch == QLatin1Char(';') && parens == 0) { openLine = -2; break; }
                else if (ch == QLatin1Char('{') && parens == 0) { openLine = line; openColumn = column; break; }
            }
            if (openLine == -2) break;
        }
        if (openLine >= 0) {
            int depth = 0;
            end = lineCount - 1;
            bool done = false;
            for (int line = openLine; line < lineCount && !done; ++line) {
                const QString &lineText = lines.at(line);
                for (int column = (line == openLine ? openColumn : 0); column < lineText.size(); ++column) {
                    if (lineText.at(column) == QLatin1Char('{')) ++depth;
                    else if (lineText.at(column) == QLatin1Char('}') && --depth == 0) { end = line; done = true; break; }
                }
            }
        }
        result.push_back(end);
    }
    return result;
}

}
