#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Builds a project-wide "who uses whom" index from per-file symbol lists (as reported by the
// language plugins, with end lines) plus the file text. Language independent: a symbol uses
// another when the other's name appears as an identifier inside its body.
namespace DependencyAnalyzer {

struct Symbol
{
    int id = -1;
    QString name;
    QString kind;
    QString file;
    int line = 0;       // 1-based
    int endLine = 0;    // 1-based, inclusive
    int depth = 0;
};

struct SourceFile
{
    QString path;
    QString text;
    QByteArray symbolsJson;     // the host's get_document_symbols output for this file
};

struct Index
{
    QList<Symbol> symbols;
    QHash<int, QList<int>> uses;      // symbol -> symbols it uses
    QHash<int, QList<int>> usedBy;    // symbol -> symbols that use it
    int linkCount = 0;
    int fileCount = 0;
};

[[nodiscard]] Index build(const QList<SourceFile> &files);

// Innermost function/method/class containing the line (1-based), or -1.
[[nodiscard]] int symbolAt(const Index &index, const QString &file, int line);

enum class Direction { Both, Uses, UsedBy };

struct Node
{
    int id = -1;
    int layer = 0;      // 0 = focus, +n = n steps of "uses", -n = n steps of "used by"
};

struct Edge
{
    int from = -1;      // the user
    int to = -1;        // the used
};

struct Graph
{
    int focus = -1;
    QList<Node> nodes;
    QList<Edge> edges;
    bool truncated = false;
};

[[nodiscard]] Graph subgraph(const Index &index, int focus, int depth, Direction direction,
                             int maxNodes = 120);

}
