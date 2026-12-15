#pragma once

#include <QSet>
#include <QStringList>
#include <QVector>

// Line-level diff between a file's committed text and its current text, for the editor gutter.
namespace LineDiff {

enum class LineState : char { Unchanged = 0, Added, Modified };

struct Result
{
    QVector<LineState> states;   // one per current line (0-based)
    QVector<int> baseLine;       // matching committed line (0-based) for unchanged lines, else -1
    QSet<int> deletedBefore;     // committed lines were removed just before this current line (may equal the line count)
};

[[nodiscard]] Result compute(const QStringList &base, const QStringList &current);

} // namespace LineDiff
