#pragma once

#include "languageplugin.h"

#include <QColor>
#include <QPlainTextEdit>

#include <functional>

class QCompleter;
class QEvent;
class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QStringListModel;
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
    void handleGutterClick(int y);

    // Per-document format shown in the status bar.
    [[nodiscard]] LineEnding lineEnding() const { return m_lineEnding; }
    void setLineEnding(LineEnding ending);
    [[nodiscard]] TextEncoding textEncoding() const { return m_encoding; }
    void setTextEncoding(TextEncoding encoding);
    [[nodiscard]] bool insertSpaces() const { return m_insertSpaces; }
    [[nodiscard]] int tabSize() const { return m_tabSize; }
    void setIndentation(bool insertSpaces, int size);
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
    void resizeEvent(QResizeEvent *event) override;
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
    bool deleteIndentationBack();

    QString m_filePath;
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
    QColor m_currentLineColor;
    QColor m_gutterBackground;
    QColor m_gutterBorder;
    QColor m_lineNumberColor;
    QColor m_activeLineNumberColor;
    QList<CodeDiagnostic> m_diagnostics;
};
