#pragma once

#include "languageplugin.h"

#include <QList>
#include <QString>

// Language plugins report where a symbol starts; this derives where it ends, so features such as
// the dependency graph can look inside a symbol's body. It works from the text alone (brace
// matching for C-like languages, indentation for Python-like ones), so it covers every plugin,
// including ones installed before this existed.
namespace SymbolRanges {

// Returns, for each symbol (same order), the 0-based line of its last line. A symbol without a
// body (declaration, heading, key) ends on its own line.
[[nodiscard]] QList<int> endLines(const QString &text, const QList<CodeSymbol> &symbols);

// Kinds that can take part in a dependency graph.
[[nodiscard]] bool isCodeKind(const QString &kind);

}
