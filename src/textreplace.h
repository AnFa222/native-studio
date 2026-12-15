#pragma once

#include <QRegularExpression>
#include <QString>

struct SearchOptions
{
    QString text;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool regex = false;

    // Compiles the options; returns an invalid expression (and sets *error) on bad regex input.
    [[nodiscard]] QRegularExpression toRegex(QString *error = nullptr) const;
};

namespace TextReplace {

// Replaces matches in text (optionally only on one 0-based line, -1 = all). Returns the new text.
// With literal = false the replacement may use \1..\9 back-references; with literal = true it is
// inserted exactly as written.
[[nodiscard]] QString apply(const QString &text, const QRegularExpression &regex,
                            const QString &replacement, int onlyLine, int *count, bool literal = false);

// Rewrites a file on disk, keeping its BOM and line endings. UTF-16 and binary files are skipped.
// Returns the number of replaced matches, or -1 when the file could not be updated.
int replaceInFile(const QString &path, const QRegularExpression &regex,
                  const QString &replacement, int onlyLine, bool literal = false);

}
