#pragma once

#include "extensiondecoration.h"
#include "linediff.h"
#include "languageplugin.h"

#include <QColor>
#include <QPair>
#include <QPlainTextEdit>

#include <functional>
#include <QHash>

class MiniMap;
class QCompleter;
class QEvent;
class QKeyEvent;
class QTextBlock;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QStringListModel;
class GitLineInfo;
class QSyntaxHighlighter;
class QWidget;

class CodeEditor final : public QPlainTextEdit
{
    Q_OBJECT

public:
    enum class LineEnding { Lf, CrLf };
    enum class TextEncoding { Utf8, Utf8Bom, Utf16Le };

    explicit CodeEditor(QWidget *parent = nullptr);

    [[nodiscard]] QString filePath() const;
    void setFilePath(const QString &path);
    // Git: gutter markers (added / modified / deleted lines vs HEAD) and the author of the current line.
    [[nodiscard]] const LineDiff::Result &gitDiff() const { return m_diff; }
    [[nodiscard]] QString inlineBlameText() const;       // blame text for the cursor line, empty if none
    [[nodiscard]] bool gitMarkersEnabled() const { return m_gitMarkers; }
    // Marks put on this editor by extensions (gutter bars, line tints, text after a line, underlines).
    void setExtensionDecorations(const QList<ExtensionDecoration> &decorations);
    [[nodiscard]] const QList<ExtensionDecoration> &extensionDecorations() const { return m_extensionDecorations; }
    // Text for the hover tooltip (line and column are 1-based); empty = no tooltip.
    void setHoverProvider(std::function<QString(int line, int column, const QString &word)> provider);
    [[nodiscard]] bool loadFromFile(const QString &path, QString *error = nullptr);
    [[nodiscard]] bool saveToFile(const QString &path = {}, QString *error = nullptr);
    void setSyntaxHighlighter(QSyntaxHighlighter *highlighter);
    [[nodiscard]] int lineNumberAreaWidth() const;
    void paintLineNumberArea(QPaintEvent *event);
    void setCompletionItems(const QStringList &items);
    void setDiagnostics(const QList<CodeDiagnostic> &diagnostics);
    [[nodiscard]] const QList<CodeDiagnostic> &diagnostics() const;
    [[nodiscard]] bool completionPopupVisible() const;
    void reloadSettings();
    void setIndentationDeltaProvider(std::function<int(const QString &)> provider);

    // Gutter breakpoints and the debugger's current execution line (1-based lines).
    void toggleBreakpoint(int line);
    void setBreakpoint(int line, bool enabled);
    [[nodiscard]] QList<int> breakpoints() const;
    void setExecutionLine(int line);
    [[nodiscard]] int executionLine() const;
    void handleGutterClick(const QPoint &position);

    // Code folding (indentation based, works for braces and Python alike).
    void toggleFoldAtLine(int line);          // 1-based
    void foldAtCursor();
    void unfoldAtCursor();
    void foldAll();
    void unfoldAll();
    [[nodiscard]] bool isFolded(int line) const;

    // Line operations.
    void moveLines(int direction);            // -1 up, +1 down
    void duplicateLines();
    void deleteLines();
    void toggleComment();
    void indentSelection();
    void outdentSelection();
    void setCommentSyntaxProvider(std::function<CommentSyntax()> provider);

    // Per-document format shown in the status bar.
    [[nodiscard]] LineEnding lineEnding() const { return m_lineEnding; }
    void setLineEnding(LineEnding ending);
    [[nodiscard]] TextEncoding textEncoding() const { return m_encoding; }
    void setTextEncoding(TextEncoding encoding);
    [[nodiscard]] bool insertSpaces() const { return m_insertSpaces; }
    [[nodiscard]] int tabSize() const { return m_tabSize; }
    void setIndentation(bool insertSpaces, int size);
    // Multiple cursors (Ctrl+D, Ctrl+Alt+Up/Down, Alt+click). Typing, deleting and moving apply to all.
    void addNextOccurrence();
    void selectAllOccurrences();
    void addCursorVertically(int direction);     // -1 above, +1 below
    void addCursorAtPosition(int documentPosition);
    void clearExtraCursors();
    [[nodiscard]] int cursorCount() const { return static_cast<int>(m_extraCursors.size()) + 1; }
    [[nodiscard]] QList<QTextCursor> allCursors() const;

    // Minimap support.
    [[nodiscard]] bool minimapVisible() const { return m_minimapEnabled; }
    [[nodiscard]] bool foldingEnabled() const { return m_foldingEnabled; }
    [[nodiscard]] QString wordAtPosition(const QPoint &viewportPosition) const;
    void requestDefinitionAtCursor();

signals:
    void cursorPositionDescriptionChanged(const QString &description);
    void breakpointsChanged();
    void definitionRequested(const QString &word);
    void documentFormatChanged();

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect &rect, int verticalDelta);
    void highlightCurrentLine();
    void refreshExtraSelections();
    void updateCompletionCandidate();
    void showCompletionPopup();
    void insertCompletion(const QString &completion);
    void useCompletionCandidate(const QString &completion);
    bool selectBestCompletion(const QString &prefix);
    [[nodiscard]] QString currentWordPrefix() const;
    [[nodiscard]] const CodeDiagnostic *diagnosticAt(int documentPosition) const;
    bool insertAutoIndentedNewLine();
    [[nodiscard]] int blockIndentColumns(const QTextBlock &block) const;
    [[nodiscard]] bool isFoldStart(const QTextBlock &block) const;
    [[nodiscard]] int foldEndBlock(const QTextBlock &start) const;   // block number, -1 if none
    void foldBlock(QTextBlock start);
    void unfoldBlock(QTextBlock start);
    void refreshAfterFold(int firstBlock, int lastBlock);
    void ensureCursorUnfolded();
    [[nodiscard]] QPair<int, int> selectedBlockRange() const;
    bool deleteIndentationBack();
    bool handleMultiCursorKey(QKeyEvent *event);
    void finishMultiCursorEdit(QList<QTextCursor> cursors, int primaryIndex);
    void emitCursorDescription();
    void layoutMiniMap();
    friend class MiniMap;

    void recomputeGitDiff();
    [[nodiscard]] int extensionInlineWidth(int blockNumber) const;
    QList<ExtensionDecoration> m_extensionDecorations;
    QHash<int, QList<int>> m_extensionByLine;                  // 0-based line -> indices into the list
    std::function<QString(int, int, const QString &)> m_hoverProvider;
    QString m_filePath;
    GitLineInfo *m_git = nullptr;
    LineDiff::Result m_diff;
    QTimer *m_diffTimer = nullptr;
    bool m_gitMarkers = true;
    bool m_inlineBlame = false;
    QSyntaxHighlighter *m_highlighter = nullptr;
    QWidget *m_lineNumberArea = nullptr;
    QCompleter *m_completer = nullptr;
    QStringListModel *m_completionModel = nullptr;
    QString m_completionCandidate;
    bool m_completionDismissed = false;
    bool m_autoClosePairs = true;
    bool m_autoIndent = true;
    bool m_insertSpaces = false;
    int m_executionLine = 0;
    LineEnding m_lineEnding =
#ifdef Q_OS_WIN
        LineEnding::CrLf;
#else
        LineEnding::Lf;
#endif
    TextEncoding m_encoding = TextEncoding::Utf8;
    bool m_showLineNumbers = true;
    int m_tabSize = 4;
    std::function<int(const QString &)> m_indentationDeltaProvider;
    std::function<CommentSyntax()> m_commentProvider;
    QColor m_currentLineColor;
    QColor m_gutterBackground;
    QColor m_gutterBorder;
    QColor m_lineNumberColor;
    QColor m_activeLineNumberColor;
    QList<CodeDiagnostic> m_diagnostics;
    QList<QTextCursor> m_extraCursors;
    MiniMap *m_miniMap = nullptr;
    bool m_minimapEnabled = true;
    bool m_foldingEnabled = true;
    bool m_bracketMatching = true;
    bool m_multiCursor = true;
};
