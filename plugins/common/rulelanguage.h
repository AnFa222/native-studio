#pragma once

#include "languageplugin.h"

#include <QList>
#include <QObject>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

// Shared, table-driven base for the lightweight web/markup language plugins (JSON, HTML, CSS,
// JavaScript, Markdown). Each plugin only supplies a LanguageSpec plus optional overrides.

struct HighlightRule
{
    QString pattern;
    QString kind;      // keyword, type, string, number, comment, function, constant, tag, attribute,
                       // property, heading, strong, emphasis, code, link, quote, punctuation
    int group = 0;     // capture group to colour (0 = whole match)
};

struct MultilineRule
{
    QString start;
    QString end;
    QString kind;
};

struct LanguageSpec
{
    QString name;
    QStringList extensions;
    QList<HighlightRule> rules;
    QList<MultilineRule> multiline;
    QStringList completions;
    CommentSyntax comment;
    QString indentOpeners;          // a trailing one of these characters indents the next line
    bool respectStrings = false;    // do not open a multiline rule inside quotes / after a line comment
    QString lineComment;
};

class RuleHighlighter final : public QSyntaxHighlighter
{
public:
    RuleHighlighter(QTextDocument *document, const LanguageSpec &spec);

protected:
    void highlightBlock(const QString &text) override;

private:
    struct CompiledRule
    {
        QRegularExpression regex;
        QTextCharFormat format;
        int group = 0;
    };
    [[nodiscard]] int insideQuotesOrComment(const QString &text, int position) const;

    QList<CompiledRule> m_rules;
    QList<MultilineRule> m_multiline;
    QList<QTextCharFormat> m_multilineFormats;
    bool m_respectStrings = false;
    QString m_lineComment;
};

class RuleLanguagePlugin : public QObject, public LanguagePlugin, public LanguageIndentationProvider,
                           public LanguageSymbolProvider, public LanguageCommentProvider
{
public:
    [[nodiscard]] QString languageName() const override { return spec().name; }
    [[nodiscard]] QStringList fileExtensions() const override { return spec().extensions; }
    QSyntaxHighlighter *createHighlighter(QTextDocument *document) override;
    [[nodiscard]] QStringList completionItems(const QString &) const override { return spec().completions; }
    [[nodiscard]] int indentationDeltaAfterLine(const QString &lineText) const override;
    [[nodiscard]] CommentSyntax commentSyntax() const override { return spec().comment; }

protected:
    [[nodiscard]] virtual const LanguageSpec &spec() const = 0;
};

namespace RuleLanguage {

// Position (0-based line/column) of a character offset.
struct Location { int line = 0; int column = 0; };
[[nodiscard]] Location locate(const QString &text, qsizetype offset);

// Replaces comments (and optionally strings) with spaces, keeping offsets and newlines intact.
// Strings are always skipped over (so "//" inside a string is not a comment); they are only blanked
// when blankStrings is true.
[[nodiscard]] QString blankCommentsAndStrings(const QString &text, bool lineComments,
                                              bool blockComments, bool singleQuotes, bool backticks,
                                              bool blankStrings = true);

// Reports unmatched/mismatched (), [] and {} in code that has already been blanked.
[[nodiscard]] QList<CodeDiagnostic> bracketDiagnostics(const QString &blanked);

// Brace-depth based symbol scanner shared by C-like languages. Patterns are tried in order per line.
struct SymbolPattern
{
    QRegularExpression regex;      // capture group 1 is the symbol name
    QString kind;
    bool container = false;        // opens a scope whose direct children may be `insideContainer`
    bool insideContainer = false;  // only reported directly inside a container
};
[[nodiscard]] QList<CodeSymbol> braceSymbols(const QString &blanked, const QList<SymbolPattern> &patterns);

// Depth from an indentation stack: each symbol nests under the nearest earlier, less indented one.
class IndentDepth
{
public:
    int depthFor(int indent);
private:
    QList<int> m_stack;
};

}
