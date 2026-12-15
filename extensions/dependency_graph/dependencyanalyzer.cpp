#include "dependencyanalyzer.h"

#include <QDir>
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

}

Index build(const QList<SourceFile> &files)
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
                    // The declaration line names the symbol itself; skip the symbol's own name there.
                    QList<int> usable;
                    for (const int target : *candidates) {
                        if (target == id) continue;
                        const Symbol &other = index.symbols.at(target);
                        // A class does not "use" the members declared inside it (plugins do not always
                        // report nesting, so this is decided by line ranges).
                        if (other.file == symbol.file && other.line > symbol.line && other.endLine <= symbol.endLine) continue;
                        usable.push_back(target);
                    }
                    if (usable.isEmpty()) continue;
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
    for (const Symbol &symbol : index.symbols) {
        if (symbol.file != file || line < symbol.line || line > symbol.endLine) continue;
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
