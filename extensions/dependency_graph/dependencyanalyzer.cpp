#include "dependencyanalyzer.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace DependencyAnalyzer {

namespace {

bool isCodeKind(const QString &kind)
{
    return kind == QLatin1String("function") || kind == QLatin1String("method")
        || kind == QLatin1String("class") || kind == QLatin1String("struct")
        || kind == QLatin1String("interface") || kind == QLatin1String("enum")
        || kind == QLatin1String("enum_class") || kind == QLatin1String("enum_struct")
        || kind == QLatin1String("union") || kind == QLatin1String("trait");
}

// Comments and string contents become spaces so names inside them are not counted.
QString blank(const QString &text, bool hashComments)
{
    QString out = text;
    const int n = static_cast<int>(text.size());
    int i = 0;
    while (i < n) {
        const QChar c = text.at(i);
        const QChar next = i + 1 < n ? text.at(i + 1) : QChar();
        if (!hashComments && c == QLatin1Char('/') && next == QLatin1Char('/')) {
            while (i < n && text.at(i) != QLatin1Char('\n')) out[i++] = QLatin1Char(' ');
        } else if (!hashComments && c == QLatin1Char('/') && next == QLatin1Char('*')) {
            while (i < n && !(text.at(i) == QLatin1Char('*') && i + 1 < n && text.at(i + 1) == QLatin1Char('/'))) {
                if (text.at(i) != QLatin1Char('\n')) out[i] = QLatin1Char(' ');
                ++i;
            }
            for (int k = 0; k < 2 && i < n; ++k) out[i++] = QLatin1Char(' ');
        } else if (hashComments && c == QLatin1Char('#')) {
            while (i < n && text.at(i) != QLatin1Char('\n')) out[i++] = QLatin1Char(' ');
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
            const QChar quote = c;
            const bool multiline = quote == QLatin1Char('`');
            ++i;
            while (i < n && text.at(i) != quote && (multiline || text.at(i) != QLatin1Char('\n'))) {
                if (text.at(i) == QLatin1Char('\\') && i + 1 < n && text.at(i + 1) != QLatin1Char('\n')) out[i++] = QLatin1Char(' ');
                if (i < n && text.at(i) != QLatin1Char('\n')) out[i] = QLatin1Char(' ');
                ++i;
            }
            if (i < n) ++i;
        } else {
            ++i;
        }
    }
    return out;
}


// Names mentioned on import/include/use lines (lower-cased words), taken from the raw text because
// the blanked copy has lost the string contents that hold module paths.
QSet<QString> importedNames(const QString &text)
{
    QSet<QString> names;
    static const QRegularExpression word(QStringLiteral(R"([A-Za-z_][A-Za-z0-9_]*)"));
    static const QRegularExpression starts(QStringLiteral(
        R"(^\s*(?:#\s*include|#\s*import|import|from|using|use|require|extern\s+crate|mod|export\b.*\bfrom|(?:const|let|var)\b.*=\s*require))"));
    bool inGoBlock = false;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        bool take = false;
        const QString trimmed = line.trimmed();
        if (inGoBlock) {
            if (trimmed.startsWith(QLatin1Char(')'))) inGoBlock = false;
            else take = true;
        } else if (trimmed.startsWith(QLatin1String("import (")) || trimmed == QLatin1String("import(")) {
            inGoBlock = true;
        } else if (starts.match(line).hasMatch()) {
            take = true;
        }
        if (!take) continue;
        for (auto it = word.globalMatch(line); it.hasNext();) names.insert(it.next().captured().toLower());
    }
    return names;
}
}

Index build(const QList<SourceFile> &files, const Options &options)
{
    Index index;
    index.fileCount = static_cast<int>(files.size());
    // Symbols per file, remembering each file's blanked lines.
    QSet<QString> seenSymbols;
    QList<QStringList> fileLines;
    QList<QList<int>> fileSymbols;
    for (const SourceFile &file : files) {
        const QString suffix = file.path.section(QLatin1Char('.'), -1).toLower();
        const bool hash = suffix == QLatin1String("py") || suffix == QLatin1String("pyw") || suffix == QLatin1String("pyi")
            || suffix == QLatin1String("rb") || suffix == QLatin1String("sh");
        fileLines.push_back(blank(file.text, hash).split(QLatin1Char('\n')));
        QList<int> ids;
        const auto array = QJsonDocument::fromJson(file.symbolsJson).array();
        for (const auto &value : array) {
            const auto object = value.toObject();
            const QString kind = object.value(QStringLiteral("kind")).toString();
            if (!isCodeKind(kind)) continue;
            Symbol symbol;
            symbol.id = static_cast<int>(index.symbols.size());
            symbol.name = object.value(QStringLiteral("name")).toString();
            symbol.kind = kind;
            symbol.file = file.path;
            symbol.line = object.value(QStringLiteral("line")).toInt();
            symbol.endLine = qMax(symbol.line, object.value(QStringLiteral("endLine")).toInt());
            symbol.depth = object.value(QStringLiteral("depth")).toInt();
            if (symbol.name.isEmpty() || symbol.line < 1) continue;
            // The same definition reached through two spellings of its path counts once.
            const QString key = QDir::cleanPath(file.path).toLower() + QLatin1Char('|') + symbol.name
                + QLatin1Char('|') + QString::number(symbol.line);
            if (seenSymbols.contains(key)) continue;
            seenSymbols.insert(key);
            ids.push_back(symbol.id);
            index.symbols.push_back(symbol);
        }
        fileSymbols.push_back(ids);
    }

    QHash<QString, QList<int>> byName;
    // Qualified names (Circle::area, pkg.Class) are matched by their last component.
    const auto matchKey = [](QString name) {
        const int scope = static_cast<int>(name.lastIndexOf(QLatin1String("::")));
        if (scope >= 0) name = name.mid(scope + 2);
        const int dot = static_cast<int>(name.lastIndexOf(QLatin1Char('.')));
        return dot >= 0 ? name.mid(dot + 1) : name;
    };
    for (const Symbol &symbol : std::as_const(index.symbols)) byName[matchKey(symbol.name)].push_back(symbol.id);

    // Files a file may use: itself, what it imports/includes (by file name), same-folder Go files.
    QList<QSet<QString>> importTokens;
    QList<QString> stems;
    QList<QString> folders;
    for (const SourceFile &file : files) {
        const QFileInfo info(file.path);
        stems.push_back(info.completeBaseName().toLower());
        folders.push_back(QDir::cleanPath(info.absolutePath()).toLower());
        importTokens.push_back(importedNames(file.text));
    }
    QHash<QString, int> fileOfPath;       // normalised path -> index in `files`
    for (int f = 0; f < files.size(); ++f)
        fileOfPath.insert(QDir::cleanPath(files.at(f).path).toLower(), f);
    const auto fileIndex = [&fileOfPath](const QString &path) {
        return fileOfPath.value(QDir::cleanPath(path).toLower(), -1);
    };
    const auto mayUse = [&](int fromFile, int toFile) {
        if (!options.importedOnly || fromFile == toFile || fromFile < 0 || toFile < 0) return true;
        if (importTokens.at(fromFile).contains(stems.at(toFile))) return true;
        const QString from = files.at(fromFile).path.toLower();
        return from.endsWith(QLatin1String(".go")) && files.at(toFile).path.toLower().endsWith(QLatin1String(".go"))
            && folders.at(fromFile) == folders.at(toFile);
    };
    const auto isMember = [](const Symbol &symbol) {
        return symbol.kind == QLatin1String("method") || symbol.name.contains(QLatin1String("::"))
            || symbol.name.contains(QLatin1Char('.')) || symbol.depth > 0;
    };
    const auto isCallable = [](const Symbol &symbol) {
        return symbol.kind == QLatin1String("function") || symbol.kind == QLatin1String("method");
    };

    static const QRegularExpression identifier(QStringLiteral(R"([A-Za-z_][A-Za-z0-9_]*)"));
    for (int f = 0; f < files.size(); ++f) {
        const QStringList &lines = fileLines.at(f);
        for (const int id : fileSymbols.at(f)) {
            const Symbol &symbol = index.symbols.at(id);
            QSet<int> targets;
            const int last = qMin(symbol.endLine, static_cast<int>(lines.size()));
            for (int line = symbol.line - 1; line < last; ++line) {
                const QString &text = lines.at(line);
                for (auto it = identifier.globalMatch(text); it.hasNext();) {
                    const auto match = it.next();
                    const auto candidates = byName.constFind(match.captured());
                    if (candidates == byName.constEnd()) continue;
                    // How the name is written: `obj.name`, `p->name`, `A::name` and `name(...)`.
                    int before = static_cast<int>(match.capturedStart()) - 1;
                    while (before >= 0 && text.at(before).isSpace()) --before;
                    const bool qualified = before >= 0
                        && (text.at(before) == QLatin1Char('.')
                            || (before >= 1 && text.at(before) == QLatin1Char('>') && text.at(before - 1) == QLatin1Char('-'))
                            || (before >= 1 && text.at(before) == QLatin1Char(':') && text.at(before - 1) == QLatin1Char(':')));
                    int after = static_cast<int>(match.capturedEnd());
                    while (after < text.size() && text.at(after).isSpace()) ++after;
                    // `name(` or a template call `name<T>(`.
                    bool isCall = after < text.size() && text.at(after) == QLatin1Char('(');
                    if (!isCall && after < text.size() && text.at(after) == QLatin1Char('<')) {
                        const int close = static_cast<int>(text.indexOf(QLatin1Char('>'), after));
                        isCall = close > 0 && close + 1 < text.size() && text.at(close + 1) == QLatin1Char('(');
                    }
                    QList<int> usable;
                    for (const int target : *candidates) {
                        if (target == id) continue;
                        const Symbol &other = index.symbols.at(target);
                        // A class does not "use" the members declared inside it (plugins do not always
                        // report nesting, so this is decided by line ranges).
                        if (other.file == symbol.file && other.line > symbol.line && other.endLine <= symbol.endLine) continue;
                        if (options.callsOnly && isCallable(other) && !isCall) continue;
                        if (!mayUse(f, fileIndex(other.file))) continue;
                        usable.push_back(target);
                    }
                    if (usable.isEmpty()) continue;
                    // `x.name(` is a member call: prefer members when there are any.
                    if (qualified) {
                        QList<int> members;
                        for (const int target : usable)
                            if (isMember(index.symbols.at(target))) members.push_back(target);
                        if (!members.isEmpty()) usable = members;
                    }
                    // Prefer definitions in the same file; skip names too ambiguous to trust.
                    QList<int> sameFile;
                    for (const int target : usable)
                        if (index.symbols.at(target).file == symbol.file) sameFile.push_back(target);
                    const QList<int> &chosen = !sameFile.isEmpty() ? sameFile : usable;
                    if (chosen.size() > 4) continue;
                    for (const int target : chosen) targets.insert(target);
                }
            }
            QList<int> sorted = targets.values();
            std::sort(sorted.begin(), sorted.end());
            for (const int target : std::as_const(sorted)) {
                index.uses[id].push_back(target);
                index.usedBy[target].push_back(id);
                ++index.linkCount;
            }
        }
    }
    return index;
}

int symbolAt(const Index &index, const QString &file, int line)
{
    int best = -1;
    // The editor and the project scan can spell one file differently (separators, drive-letter case).
    const QString wanted = QDir::cleanPath(file).toLower();
    for (const Symbol &symbol : index.symbols) {
        if (line < symbol.line || line > symbol.endLine || QDir::cleanPath(symbol.file).toLower() != wanted) continue;
        // Innermost = the one that starts last (then the shortest).
        if (best < 0 || symbol.line > index.symbols.at(best).line
            || (symbol.line == index.symbols.at(best).line && symbol.endLine < index.symbols.at(best).endLine))
            best = symbol.id;
    }
    return best;
}

Graph subgraph(const Index &index, int focus, int depth, Direction direction, int maxNodes)
{
    Graph graph;
    if (focus < 0 || focus >= index.symbols.size()) return graph;
    graph.focus = focus;
    graph.nodes.push_back({focus, 0});
    QHash<int, int> layer{{focus, 0}};
    QSet<QPair<int, int>> seen;

    const auto expand = [&](bool forward) {
        QList<int> frontier{focus};
        for (int step = 1; step <= depth && !frontier.isEmpty(); ++step) {
            QList<int> next;
            for (const int node : std::as_const(frontier)) {
                const auto &neighbours = forward ? index.uses.value(node) : index.usedBy.value(node);
                for (const int other : neighbours) {
                    if (!layer.contains(other)) {
                        if (graph.nodes.size() >= maxNodes) { graph.truncated = true; continue; }
                        layer.insert(other, forward ? step : -step);
                        graph.nodes.push_back({other, forward ? step : -step});
                        next.push_back(other);
                    }
                    const QPair<int, int> edge = forward ? qMakePair(node, other) : qMakePair(other, node);
                    if (!seen.contains(edge)) {
                        seen.insert(edge);
                        graph.edges.push_back({edge.first, edge.second});
                    }
                }
            }
            frontier = next;
        }
    };
    if (direction != Direction::UsedBy) expand(true);
    if (direction != Direction::Uses) expand(false);
    return graph;
}

}
