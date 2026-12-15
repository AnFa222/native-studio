#pragma once

#include <QList>
#include <QString>

class QTextDocument;

// Automatic fixes for diagnostics and compiler errors. Positions are 0-based.
namespace QuickFixes {

struct TextEdit
{
    int line = 0;
    int column = 0;
    int length = 0;     // characters to remove at (line, column)
    QString text;       // text to insert there
};

struct Fix
{
    QString title;
    QList<TextEdit> edits;
};

// Fixes for one diagnostic. `column`/`length` locate the problem; `documentText` is the full file.
[[nodiscard]] QList<Fix> forDiagnostic(const QString &filePath, const QString &message,
                                       int line, int column, int length, const QString &documentText);

// Applies every edit as a single undo step. Returns false if an edit points outside the document.
bool apply(QTextDocument *document, const Fix &fix);

// The header that declares a standard library name (e.g. "vector" → "<vector>"), or an empty string.
[[nodiscard]] QString standardHeaderFor(const QString &name);

}
