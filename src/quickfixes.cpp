#include "quickfixes.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace QuickFixes {

QString standardHeaderFor(const QString &name)
{
    static const QHash<QString, QString> headers = [] {
        QHash<QString, QString> map;
        const auto add = [&map](const char *header, std::initializer_list<const char *> names) {
            for (const char *n : names) map.insert(QString::fromLatin1(n), QString::fromLatin1(header));
        };
        add("vector", {"vector"});
        add("string", {"string", "to_string", "stoi", "stol", "stod", "getline", "stoll", "stof"});
        add("iostream", {"cout", "cin", "cerr", "clog", "endl", "ostream", "istream"});
        add("map", {"map", "multimap"});
        add("unordered_map", {"unordered_map"});
        add("set", {"set", "multiset"});
        add("unordered_set", {"unordered_set"});
        add("algorithm", {"sort", "find", "find_if", "reverse", "min", "max", "swap", "count", "transform",
                          "unique", "lower_bound", "upper_bound", "binary_search", "for_each", "any_of",
                          "all_of", "none_of", "accumulate_"});
        add("numeric", {"accumulate", "iota", "gcd", "lcm", "partial_sum"});
        add("memory", {"unique_ptr", "shared_ptr", "make_unique", "make_shared", "weak_ptr"});
        add("functional", {"function", "bind", "ref", "cref", "greater", "less"});
        add("utility", {"pair", "move", "forward", "make_pair"});
        add("tuple", {"tuple", "make_tuple", "tie", "get"});
        add("optional", {"optional", "nullopt", "make_optional"});
        add("variant", {"variant", "visit", "holds_alternative"});
        add("array", {"array"});
        add("deque", {"deque"});
        add("list", {"list"});
        add("queue", {"queue", "priority_queue"});
        add("stack", {"stack"});
        add("sstream", {"stringstream", "ostringstream", "istringstream"});
        add("fstream", {"ifstream", "ofstream", "fstream"});
        add("iomanip", {"setw", "setprecision", "setfill", "fixed"});
        add("cmath", {"sqrt", "pow", "abs", "sin", "cos", "tan", "floor", "ceil", "fabs", "log", "exp"});
        add("cstdlib", {"exit", "malloc", "free", "rand", "srand", "atoi"});
        add("cstdio", {"printf", "scanf", "fopen", "fclose", "fprintf", "puts", "snprintf"});
        add("cstring", {"strlen", "strcpy", "strcmp", "memcpy", "memset", "strcat"});
        add("thread", {"thread", "this_thread"});
        add("mutex", {"mutex", "lock_guard", "unique_lock"});
        add("atomic", {"atomic"});
        add("chrono", {"chrono"});
        add("random", {"mt19937", "random_device", "uniform_int_distribution", "uniform_real_distribution"});
        add("stdexcept", {"runtime_error", "logic_error", "invalid_argument", "out_of_range"});
        add("exception", {"exception"});
        add("string_view", {"string_view"});
        add("filesystem", {"filesystem"});
        add("cstdint", {"int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t"});
        return map;
    }();
    const QString header = headers.value(name);
    return header.isEmpty() ? QString{} : QStringLiteral("<%1>").arg(header);
}

namespace {

QString lineText(const QStringList &lines, int line)
{
    return line >= 0 && line < lines.size() ? lines.at(line) : QString{};
}

QString closerFor(QChar opener)
{
    switch (opener.unicode()) {
    case '(': return QStringLiteral(")");
    case '[': return QStringLiteral("]");
    case '{': return QStringLiteral("}");
    default: return {};
    }
}

// Column just after the last non-space character that is not part of a trailing // comment.
int endOfCode(const QString &text)
{
    int end = text.size();
    const int comment = text.indexOf(QStringLiteral("//"));
    if (comment >= 0 && !text.left(comment).contains(QLatin1Char('"'))) end = comment;
    while (end > 0 && text.at(end - 1).isSpace()) --end;
    return end;
}

Fix includeFix(const QStringList &lines, const QString &header)
{
    // After the last #include in the leading preamble, else after #pragma once / the first line.
    int insertAfter = -1;
    bool pragma = false;
    for (int i = 0; i < lines.size() && i < 200; ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith(QStringLiteral("#include"))) insertAfter = i;
        else if (trimmed.startsWith(QStringLiteral("#pragma once")) && insertAfter < 0) { insertAfter = i; pragma = true; }
        else if (insertAfter >= 0 && !trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))
                 && !trimmed.startsWith(QStringLiteral("//")) && !trimmed.startsWith(QStringLiteral("/*")))
            break;
    }
    Fix fix;
    fix.title = QStringLiteral("Add #include %1").arg(header);
    const QString line = QStringLiteral("#include %1").arg(header);
    if (insertAfter < 0) {
        fix.edits.push_back({0, 0, 0, line + QLatin1Char('\n')});
    } else {
        const int column = lineText(lines, insertAfter).size();
        fix.edits.push_back({insertAfter, column, 0, (pragma ? QStringLiteral("\n\n") : QStringLiteral("\n")) + line});
    }
    return fix;
}

}

QList<Fix> forDiagnostic(const QString &filePath, const QString &message,
                         int line, int column, int length, const QString &documentText)
{
    QList<Fix> fixes;
    const QStringList lines = documentText.split(QLatin1Char('\n'));
    const QString text = lineText(lines, line);
    const bool isCpp = [&] {
        const QString suffix = QFileInfo(filePath).suffix().toLower();
        return QStringList{"c", "cc", "cpp", "cxx", "h", "hh", "hpp", "hxx"}.contains(suffix);
    }();

    // --- brackets
    static const QRegularExpression unclosed(QStringLiteral(R"(^Unclosed '(.)'$)"));
    static const QRegularExpression unmatched(QStringLiteral(R"(^Unmatched (?:closing )?'(.)'$)"));
    auto match = unclosed.match(message);
    if (match.hasMatch()) {
        const QString closer = closerFor(match.captured(1).at(0));
        if (!closer.isEmpty()) {
            if (match.captured(1) != QLatin1String("{"))
                fixes.push_back({QStringLiteral("Insert '%1' at end of line").arg(closer),
                                 {{line, endOfCode(text), 0, closer}}});
            const int lastLine = lines.size() - 1;
            fixes.push_back({QStringLiteral("Insert '%1' at end of file").arg(closer),
                             {{lastLine, int(lineText(lines, lastLine).size()), 0,
                               (lineText(lines, lastLine).isEmpty() ? QString{} : QStringLiteral("\n")) + closer}}});
        }
    }
    match = unmatched.match(message);
    if (match.hasMatch() && column >= 0 && column < text.size() && text.at(column) == match.captured(1).at(0))
        fixes.push_back({QStringLiteral("Remove extra '%1'").arg(match.captured(1)), {{line, column, 1, {}}}});

    // --- missing semicolon (our own diagnostic, and GCC/Clang's "expected ';' before ...")
    if (message.startsWith(QStringLiteral("Expected ';'"))) {
        fixes.push_back({QStringLiteral("Insert ';'"), {{line, endOfCode(text), 0, QStringLiteral(";")}}});
    } else if (message.startsWith(QStringLiteral("expected ';'")) || message.startsWith(QStringLiteral("expected ‘;’"))) {
        // The compiler reports the next token; the semicolon belongs after the previous code line.
        int target = line - 1;
        while (target >= 0 && lineText(lines, target).trimmed().isEmpty()) --target;
        if (message.contains(QStringLiteral("before")) && target >= 0 && column > 0)
            fixes.push_back({QStringLiteral("Insert ';'"),
                             {{target, endOfCode(lineText(lines, target)), 0, QStringLiteral(";")}}});
        else
            fixes.push_back({QStringLiteral("Insert ';'"), {{line, endOfCode(text), 0, QStringLiteral(";")}}});
    }

    // --- C++ preprocessor
    if (message.contains(QStringLiteral("missing #endif"))) {
        const int lastLine = lines.size() - 1;
        fixes.push_back({QStringLiteral("Add #endif at end of file"),
                         {{lastLine, int(lineText(lines, lastLine).size()), 0,
                           (lineText(lines, lastLine).isEmpty() ? QString{} : QStringLiteral("\n")) + QStringLiteral("#endif")}}});
    }

    // --- HTML
    static const QRegularExpression neverClosed(QStringLiteral(R"(^<([\w:-]+)> is never closed$)"));
    static const QRegularExpression unexpectedClose(QStringLiteral(R"(^Unexpected closing tag </([\w:-]+)>$)"));
    match = neverClosed.match(message);
    if (match.hasMatch()) {
        const int lastLine = lines.size() - 1;
        fixes.push_back({QStringLiteral("Insert </%1> at end of file").arg(match.captured(1)),
                         {{lastLine, int(lineText(lines, lastLine).size()), 0,
                           (lineText(lines, lastLine).isEmpty() ? QString{} : QStringLiteral("\n"))
                               + QStringLiteral("</%1>").arg(match.captured(1))}}});
    }
    match = unexpectedClose.match(message);
    if (match.hasMatch() && length > 1)
        fixes.push_back({QStringLiteral("Remove </%1>").arg(match.captured(1)), {{line, column, length, {}}}});

    // --- GCC/Clang: undeclared names
    static const QRegularExpression notDeclared(QStringLiteral(
        R"(^(?:‘|')(?:std::)?(\w+)(?:’|') was not declared in this scope(?:; did you mean (?:‘|')(\w+)(?:’|')\?)?)"));
    static const QRegularExpression notMember(QStringLiteral(
        R"(^(?:‘|')(?:std::)?(\w+)(?:’|') is not a member of (?:‘|')std(?:’|'))"));
    static const QRegularExpression notType(QStringLiteral(
        R"(^(?:‘|')(\w+)(?:’|') in namespace (?:‘|')std(?:’|') does not name a type)"));
    static const QRegularExpression undeclared(QStringLiteral(
        R"(^use of undeclared identifier (?:‘|')(\w+)(?:’|'))"));
    QString name;
    QString suggestion;
    for (const QRegularExpression *pattern : {&notDeclared, &notMember, &notType, &undeclared}) {
        const auto m = pattern->match(message);
        if (m.hasMatch()) {
            name = m.captured(1);
            if (pattern == &notDeclared) suggestion = m.captured(2);
            break;
        }
    }
    if (!name.isEmpty() && isCpp) {
        const QString header = standardHeaderFor(name);
        bool already = false;
        if (!header.isEmpty()) {
            for (const QString &l : lines) {
                const QString t = l.trimmed();
                if (t.startsWith(QStringLiteral("#include")) && t.contains(header)) { already = true; break; }
            }
            if (!already) fixes.push_back(includeFix(lines, header));
        }
        if (!suggestion.isEmpty() && column >= 0 && text.mid(column, name.size()) == name)
            fixes.push_back({QStringLiteral("Change '%1' to '%2'").arg(name, suggestion),
                             {{line, column, static_cast<int>(name.size()), suggestion}}});
    }
    return fixes;
}

bool apply(QTextDocument *document, const Fix &fix)
{
    if (!document || fix.edits.isEmpty()) return false;
    QList<TextEdit> edits = fix.edits;
    std::sort(edits.begin(), edits.end(), [](const TextEdit &a, const TextEdit &b) {
        return a.line != b.line ? a.line > b.line : a.column > b.column;
    });
    for (const TextEdit &edit : edits) {
        const QTextBlock block = document->findBlockByNumber(edit.line);
        if (!block.isValid() || edit.column < 0 || edit.column > block.length() - 1) return false;
    }
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    for (const TextEdit &edit : edits) {
        const QTextBlock block = document->findBlockByNumber(edit.line);
        cursor.setPosition(block.position() + edit.column);
        if (edit.length > 0)
            cursor.setPosition(qMin(block.position() + block.length() - 1, block.position() + edit.column + edit.length),
                               QTextCursor::KeepAnchor);
        cursor.insertText(edit.text);
    }
    cursor.endEditBlock();
    return true;
}

}
