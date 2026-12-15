#include "codeeditor.h"

#include <limits>

#include <QAbstractItemView>
#include <QCompleter>
#include <QFile>
#include <QFileInfo>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QStringConverter>
#include <QTextBlockUserData>
#include <QPlainTextDocumentLayout>
#include <QPainter>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStringListModel>
#include <QTextBlock>
#include <QTextStream>
#include <QToolTip>
#include <QSyntaxHighlighter>

namespace {
QChar closingCharacterFor(const QChar opening)
{
    switch (opening.unicode()) {
    case '(': return QLatin1Char(')');
    case '[': return QLatin1Char(']');
    case '{': return QLatin1Char('}');
    case '\'': return QLatin1Char('\'');
    case '"': return QLatin1Char('"');
    case '`': return QLatin1Char('`');
    default: return {};
    }
}

bool isClosingCharacter(const QChar character)
{
    return character == QLatin1Char(')') || character == QLatin1Char(']')
        || character == QLatin1Char('}') || character == QLatin1Char('\'')
        || character == QLatin1Char('"') || character == QLatin1Char('`');
}

class BlockData final : public QTextBlockUserData
{
public:
    bool breakpoint = false;
    bool folded = false;
    int hiddenLines = 0;   // how many following lines this fold hides
};

BlockData *blockData(const QTextBlock &block, bool create)
{
    auto *data = static_cast<BlockData *>(block.userData());
    if (!data && create) {
        data = new BlockData;
        QTextBlock mutableBlock = block;
        mutableBlock.setUserData(data);
    }
    return data;
}

bool hasBreakpoint(const QTextBlock &block)
{
    const auto *data = blockData(block, false);
    return data && data->breakpoint;
}

bool isFoldedBlock(const QTextBlock &block)
{
    const auto *data = blockData(block, false);
    return data && data->folded;
}

class LineNumberArea final : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor)
        : QWidget(editor), m_editor(editor)
    {
        setObjectName(QStringLiteral("lineNumberArea"));
        setCursor(Qt::PointingHandCursor);
        setToolTip(QObject::tr("Click to toggle a breakpoint"));
    }

    [[nodiscard]] QSize sizeHint() const override
    {
        return {m_editor->lineNumberAreaWidth(), 0};
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        m_editor->paintLineNumberArea(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_editor->handleGutterClick(event->position().toPoint());
            event->accept();
        } else {
            QWidget::mousePressEvent(event);
        }
    }

private:
    CodeEditor *m_editor;
};
}

CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent)
    , m_lineNumberArea(new LineNumberArea(this))
    , m_completer(new QCompleter(this))
    , m_completionModel(new QStringListModel(this))
{
    setObjectName(QStringLiteral("codeEditor"));
    reloadSettings();
    setPlaceholderText(tr("Start typing..."));

    m_completer->setModel(m_completionModel);
    m_completer->setWidget(this);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setFilterMode(Qt::MatchStartsWith);
    m_completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
    m_completer->setMaxVisibleItems(10);
    m_completer->popup()->setObjectName(QStringLiteral("completionPopup"));
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated),
            this, &CodeEditor::insertCompletion);
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::highlighted),
            this, &CodeEditor::useCompletionCandidate);

    connect(this, &QPlainTextEdit::blockCountChanged, this,
            [this] { updateLineNumberAreaWidth(); });
    connect(this, &QPlainTextEdit::updateRequest, this,
            &CodeEditor::updateLineNumberArea);
    connect(document(), &QTextDocument::contentsChange, this, [this](int position, int, int) {
        // Editing a folded region (or its first line) expands it so nothing is edited blindly.
        QTextBlock block = document()->findBlock(position);
        if (!block.isValid()) return;
        if (isFoldedBlock(block)) { unfoldBlock(block); return; }
        if (!block.isVisible()) {
            for (QTextBlock candidate = block.previous(); candidate.isValid(); candidate = candidate.previous())
                if (isFoldedBlock(candidate)) { unfoldBlock(candidate); break; }
        }
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        ensureCursorUnfolded();
        highlightCurrentLine();
        updateCompletionCandidate();
        const auto cursor = textCursor();
        emit cursorPositionDescriptionChanged(
            tr("Line %1, Column %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
    });
    connect(this, &QPlainTextEdit::textChanged, this, &CodeEditor::updateCompletionCandidate);

    updateLineNumberAreaWidth();
    highlightCurrentLine();
}

int CodeEditor::lineNumberAreaWidth() const
{
    if (!m_showLineNumbers) return 0;
    int digits = 1;
    for (int lines = qMax(1, blockCount()); lines >= 10; lines /= 10) ++digits;
    return 54 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void CodeEditor::reloadSettings()
{
    QSettings settings;
    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setFamily(settings.value(QStringLiteral("editor/fontFamily"),
                                         editorFont.family()).toString());
    editorFont.setPointSize(qBound(8, settings.value(QStringLiteral("editor/fontSize"), 11).toInt(),
                                   32));
    setFont(editorFont);
    m_tabSize = qBound(1, settings.value(QStringLiteral("editor/tabSize"), 4).toInt(), 16);
    m_insertSpaces = settings.value(QStringLiteral("editor/insertSpaces"), false).toBool();
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
    setLineWrapMode(settings.value(QStringLiteral("editor/wordWrap"), false).toBool()
        ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    m_autoClosePairs = settings.value(QStringLiteral("editor/autoClosePairs"), true).toBool();
    m_autoIndent = settings.value(QStringLiteral("editor/autoIndent"), true).toBool();
    m_showLineNumbers = settings.value(QStringLiteral("editor/lineNumbers"), true).toBool();
    m_lineNumberArea->setVisible(m_showLineNumbers);
    const bool light = settings.value(QStringLiteral("appearance/theme"),
                                      QStringLiteral("dark")).toString() == QStringLiteral("light");
    m_currentLineColor = QColor(light ? QStringLiteral("#eef4ff") : QStringLiteral("#172033"));
    m_gutterBackground = QColor(light ? QStringLiteral("#f3f4f6") : QStringLiteral("#090d13"));
    m_gutterBorder = QColor(light ? QStringLiteral("#d0d7de") : QStringLiteral("#21262d"));
    m_lineNumberColor = QColor(light ? QStringLiteral("#57606a") : QStringLiteral("#6e7681"));
    m_activeLineNumberColor = QColor(light ? QStringLiteral("#0969da") : QStringLiteral("#f0f6fc"));
    QPalette editorPalette = palette();
    editorPalette.setColor(QPalette::Base, QColor(light ? QStringLiteral("#ffffff")
                                                   : QStringLiteral("#0d1117")));
    editorPalette.setColor(QPalette::Text, QColor(light ? QStringLiteral("#24292f")
                                                   : QStringLiteral("#e6edf3")));
    setPalette(editorPalette);
    updateLineNumberAreaWidth();
    refreshExtraSelections();
    viewport()->update();
}

void CodeEditor::updateLineNumberAreaWidth()
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int verticalDelta)
{
    if (verticalDelta != 0) {
        m_lineNumberArea->scroll(0, verticalDelta);
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    }

    if (rect.contains(viewport()->rect())) updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect contents = contentsRect();
    m_lineNumberArea->setGeometry(contents.left(), contents.top(),
                                  lineNumberAreaWidth(), contents.height());
}

void CodeEditor::highlightCurrentLine()
{
    refreshExtraSelections();
}

void CodeEditor::refreshExtraSelections()
{
    QList<QTextEdit::ExtraSelection> selections;
    QTextEdit::ExtraSelection selection;
    selection.format.setBackground(m_currentLineColor);
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    selection.cursor = textCursor();
    selection.cursor.clearSelection();
    selections.push_back(selection);

    if (m_executionLine > 0) {
        const QTextBlock executing = document()->findBlockByNumber(m_executionLine - 1);
        if (executing.isValid()) {
            QTextEdit::ExtraSelection executionSelection;
            executionSelection.format.setBackground(QColor(245, 197, 66, 60));
            executionSelection.format.setProperty(QTextFormat::FullWidthSelection, true);
            executionSelection.cursor = QTextCursor(executing);
            selections.push_back(executionSelection);
        }
    }

    // Highlight the bracket pair next to the cursor.
    {
        const QTextDocument *doc = document();
        const int cursorPosition = textCursor().position();
        const auto bracketKind = [](QChar ch, bool &opening) -> QChar {
            switch (ch.unicode()) {
            case '(': opening = true; return QLatin1Char(')');
            case '[': opening = true; return QLatin1Char(']');
            case '{': opening = true; return QLatin1Char('}');
            case ')': opening = false; return QLatin1Char('(');
            case ']': opening = false; return QLatin1Char('[');
            case '}': opening = false; return QLatin1Char('{');
            default: return {};
            }
        };
        for (const int position : {cursorPosition, cursorPosition - 1}) {
            if (position < 0 || position >= doc->characterCount() - 1) continue;
            const QChar here = doc->characterAt(position);
            bool opening = false;
            const QChar partner = bracketKind(here, opening);
            if (partner.isNull()) continue;
            int depth = 0;
            int found = -1;
            const int step = opening ? 1 : -1;
            const int limit = 20000;
            for (int index = position, travelled = 0;
                 index >= 0 && index < doc->characterCount() - 1 && travelled < limit;
                 index += step, ++travelled) {
                const QChar ch = doc->characterAt(index);
                if (ch == here) {
                    ++depth;
                } else if (ch == partner && --depth == 0) {
                    found = index;
                    break;
                }
            }
            QColor color(found >= 0 ? QColor(109, 147, 255, 80) : QColor(248, 81, 73, 90));
            for (const int mark : {position, found}) {
                if (mark < 0) continue;
                QTextEdit::ExtraSelection bracketSelection;
                bracketSelection.format.setBackground(color);
                bracketSelection.cursor = QTextCursor(document());
                bracketSelection.cursor.setPosition(mark);
                bracketSelection.cursor.setPosition(mark + 1, QTextCursor::KeepAnchor);
                selections.push_back(bracketSelection);
            }
            break;
        }
    }

    for (const auto &problem : m_diagnostics) {
        const QTextBlock block = document()->findBlockByNumber(problem.line);
        if (!block.isValid()) continue;
        const int start = block.position() + qBound(0, problem.column, block.length() - 1);
        const int end = qMin(start + qMax(1, problem.length), block.position() + block.length() - 1);
        QTextEdit::ExtraSelection diagnosticSelection;
        diagnosticSelection.cursor = QTextCursor(document());
        diagnosticSelection.cursor.setPosition(start);
        diagnosticSelection.cursor.setPosition(qMax(start + 1, end), QTextCursor::KeepAnchor);
        diagnosticSelection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        diagnosticSelection.format.setUnderlineColor(
            problem.severity == DiagnosticSeverity::Error
                ? QColor(QStringLiteral("#f85149")) : QColor(QStringLiteral("#d29922")));
        diagnosticSelection.format.setToolTip(problem.message);
        selections.push_back(diagnosticSelection);
    }
    setExtraSelections(selections);
}

void CodeEditor::paintEvent(QPaintEvent *event)
{
    QPlainTextEdit::paintEvent(event);
    // A small "…" chip after folded lines, like other editors.
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
        if (!block.isVisible()) continue;
        const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
        if (geometry.top() > event->rect().bottom()) break;
        if (geometry.bottom() < event->rect().top() || !isFoldedBlock(block)) continue;
        QTextCursor end(block);
        end.movePosition(QTextCursor::EndOfBlock);
        const QRect caret = cursorRect(end);
        const QString chip = QStringLiteral("…");
        const int width = fontMetrics().horizontalAdvance(chip) + 12;
        const QRectF box(caret.right() + 8, caret.top() + 2, width, caret.height() - 4);
        QColor fill = m_lineNumberColor;
        fill.setAlpha(50);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, 4, 4);
        painter.setPen(m_lineNumberColor);
        painter.drawText(box, Qt::AlignCenter, chip);
    }
}

void CodeEditor::paintLineNumberArea(QPaintEvent *event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), m_gutterBackground);
    painter.setPen(m_gutterBorder);
    painter.drawLine(m_lineNumberArea->width() - 1, event->rect().top(),
                     m_lineNumberArea->width() - 1, event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int currentBlock = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            bool hasError = false;
            bool hasWarning = false;
            for (const auto &problem : m_diagnostics) {
                if (problem.line != blockNumber) continue;
                hasError |= problem.severity == DiagnosticSeverity::Error;
                hasWarning |= problem.severity == DiagnosticSeverity::Warning;
            }
            if (hasBreakpoint(block)) {
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#e5484d")));
                const int size = qMin(11, fontMetrics().height() - 4);
                painter.drawEllipse(QRectF(5, top + (fontMetrics().height() - size) / 2.0,
                                           size, size));
                painter.setRenderHint(QPainter::Antialiasing, false);
            }
            if (m_executionLine == blockNumber + 1) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#f5c542")));
                const qreal middle = top + fontMetrics().height() / 2.0;
                const QPointF arrow[3] = {{4, middle - 5}, {4, middle + 5}, {14, middle}};
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.drawPolygon(arrow, 3);
                painter.setRenderHint(QPainter::Antialiasing, false);
            }
            painter.setPen(hasError ? QColor(QStringLiteral("#f85149"))
                           : hasWarning ? QColor(QStringLiteral("#d29922"))
                           : blockNumber == currentBlock ? m_activeLineNumberColor
                                                         : m_lineNumberColor);
            painter.drawText(0, top, m_lineNumberArea->width() - 22,
                             fontMetrics().height(), Qt::AlignRight,
                             QString::number(blockNumber + 1));
            if (isFoldStart(block) || isFoldedBlock(block)) {
                const int cx = m_lineNumberArea->width() - 12;
                const int cy = top + fontMetrics().height() / 2;
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(Qt::NoPen);
                painter.setBrush(blockNumber == currentBlock ? m_activeLineNumberColor : m_lineNumberColor);
                if (isFoldedBlock(block)) {
                    const QPointF arrow[3] = {{cx - 2.5, cy - 4.0}, {cx - 2.5, cy + 4.0}, {cx + 3.5, cy}};
                    painter.drawPolygon(arrow, 3);
                } else {
                    const QPointF arrow[3] = {{cx - 4.0, cy - 2.5}, {cx + 4.0, cy - 2.5}, {cx, cy + 3.5}};
                    painter.drawPolygon(arrow, 3);
                }
                painter.setRenderHint(QPainter::Antialiasing, false);
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::setCompletionItems(const QStringList &items)
{
    QStringList normalized = items;
    normalized.removeDuplicates();
    normalized.sort(Qt::CaseInsensitive);
    if (normalized == m_completionModel->stringList()) {
        updateCompletionCandidate();
        return;
    }

    // Background plugin analysis also refreshes document symbols. Replacing a
    // QCompleter model while its popup is open closes the active session, so
    // keep the stable vocabulary until the user accepts, dismisses, or leaves
    // the current identifier. The next analysis pass will apply fresh symbols.
    if (m_completer->popup()->isVisible() && !currentWordPrefix().isEmpty()) return;

    m_completionModel->setStringList(normalized);
    updateCompletionCandidate();
}

void CodeEditor::setDiagnostics(const QList<CodeDiagnostic> &diagnostics)
{
    m_diagnostics = diagnostics;
    refreshExtraSelections();
    m_lineNumberArea->update();
    viewport()->update();
}

const QList<CodeDiagnostic> &CodeEditor::diagnostics() const
{
    return m_diagnostics;
}

bool CodeEditor::completionPopupVisible() const
{
    return m_completer->popup()->isVisible();
}

void CodeEditor::setIndentationDeltaProvider(std::function<int(const QString &)> provider)
{
    m_indentationDeltaProvider = std::move(provider);
}

bool CodeEditor::insertAutoIndentedNewLine()
{
    if (!m_autoIndent) return false;
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (cursor.hasSelection()) cursor.removeSelectedText();

    const QString lineBeforeCursor = cursor.block().text().left(cursor.positionInBlock());
    QString indentation;
    while (indentation.size() < lineBeforeCursor.size()) {
        const QChar character = lineBeforeCursor.at(indentation.size());
        if (character != QLatin1Char(' ') && character != QLatin1Char('\t')) break;
        indentation += character;
    }

    const int delta = m_indentationDeltaProvider
        ? qMax(0, m_indentationDeltaProvider(lineBeforeCursor)) : 0;
    const QString nestedIndent = indentation + QString(delta * m_tabSize, QLatin1Char(' '));
    const QString contents = toPlainText();
    const bool splitClosingBrace = delta > 0 && cursor.position() < contents.size()
        && contents.at(cursor.position()) == QLatin1Char('}');
    if (splitClosingBrace) {
        cursor.insertText(QLatin1Char('\n') + nestedIndent + QLatin1Char('\n') + indentation);
        cursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, indentation.size() + 1);
    } else {
        cursor.insertText(QLatin1Char('\n') + nestedIndent);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
    m_completer->popup()->hide();
    m_completionDismissed = false;
    updateCompletionCandidate();
    return true;
}

bool CodeEditor::deleteIndentationBack()
{
    if (!m_autoIndent) return false;
    QTextCursor cursor = textCursor();
    if (cursor.hasSelection() || cursor.positionInBlock() == 0) return false;

    const int column = cursor.positionInBlock();
    const QString beforeCursor = cursor.block().text().left(column);
    for (const QChar character : beforeCursor) {
        if (character != QLatin1Char(' ') && character != QLatin1Char('\t')) return false;
    }

    int removeCount = 1;
    if (beforeCursor.endsWith(QLatin1Char(' '))) {
        const int previousStop = ((column - 1) / m_tabSize) * m_tabSize;
        removeCount = column - previousStop;
        int availableSpaces = 0;
        while (availableSpaces < beforeCursor.size()
               && beforeCursor.at(beforeCursor.size() - 1 - availableSpaces) == QLatin1Char(' ')) {
            ++availableSpaces;
        }
        removeCount = qMin(removeCount, availableSpaces);
    }

    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, removeCount);
    cursor.removeSelectedText();
    cursor.endEditBlock();
    setTextCursor(cursor);
    return true;
}

QString CodeEditor::currentWordPrefix() const
{
    const QTextCursor cursor = textCursor();
    if (cursor.hasSelection()) return {};
    const QString line = cursor.block().text();
    const int end = cursor.positionInBlock();
    int start = end;
    while (start > 0) {
        const QChar character = line.at(start - 1);
        if (!character.isLetterOrNumber() && character != QLatin1Char('_')) break;
        --start;
    }
    return line.mid(start, end - start);
}

void CodeEditor::updateCompletionCandidate()
{
    m_completionCandidate.clear();
    const QString prefix = currentWordPrefix();
    if (prefix.isEmpty()) {
        m_completer->popup()->hide();
        return;
    }

    m_completer->setCompletionPrefix(prefix);
    if (m_completer->completionCount() > 0 && selectBestCompletion(prefix)) {
        useCompletionCandidate(m_completer->currentCompletion());
    }
}

void CodeEditor::showCompletionPopup()
{
    const QString prefix = currentWordPrefix();
    if (prefix.isEmpty()) {
        m_completer->setCompletionPrefix({});
    } else if (m_completer->completionPrefix() != prefix) {
        m_completer->setCompletionPrefix(prefix);
    }
    if (m_completer->completionCount() == 0) {
        m_completer->popup()->hide();
        return;
    }
    if (!selectBestCompletion(prefix)) {
        m_completer->popup()->hide();
        return;
    }
    m_completer->popup()->setCurrentIndex(m_completer->currentIndex());
    useCompletionCandidate(m_completer->currentCompletion());
    QRect area = cursorRect();
    area.setWidth(qMax(320, m_completer->popup()->sizeHintForColumn(0) + 36));
    m_completer->complete(area);
}

bool CodeEditor::selectBestCompletion(const QString &prefix)
{
    const int count = m_completer->completionCount();
    for (int row = 0; row < count; ++row) {
        if (!m_completer->setCurrentRow(row)) continue;
        const QString candidate = m_completer->currentCompletion();
        if (candidate.startsWith(prefix, Qt::CaseInsensitive)
            && candidate.size() > prefix.size()) return true;
    }
    return count > 0 && m_completer->setCurrentRow(0);
}

void CodeEditor::useCompletionCandidate(const QString &completion)
{
    m_completionCandidate = completion;
}

void CodeEditor::insertCompletion(const QString &completion)
{
    if (m_completer->widget() != this) return;
    const QString prefix = currentWordPrefix();
    QTextCursor cursor = textCursor();
    if (completion.startsWith(prefix, Qt::CaseInsensitive)) {
        cursor.insertText(completion.mid(prefix.size()));
    } else {
        cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, prefix.size());
        cursor.insertText(completion);
    }
    setTextCursor(cursor);
    m_completer->popup()->hide();
    m_completionDismissed = false;
    updateCompletionCandidate();
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    const bool acceptKey = event->key() == Qt::Key_Tab
        || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (acceptKey && !m_completionDismissed && m_completer->popup()->isVisible()) {
        const QString completion = m_completionCandidate;
        if (!completion.isEmpty()) insertCompletion(completion);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Backtab) {
        outdentSelection();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier
        && textCursor().hasSelection()
        && document()->findBlock(textCursor().selectionStart())
            != document()->findBlock(textCursor().selectionEnd())) {
        indentSelection();
        event->accept();
        return;
    }
    if (m_insertSpaces && event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier
        && !textCursor().hasSelection()) {
        QTextCursor cursor = textCursor();
        const int column = cursor.positionInBlock();
        cursor.insertText(QString(m_tabSize - column % m_tabSize, QLatin1Char(' ')));
        setTextCursor(cursor);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Space && event->modifiers().testFlag(Qt::ControlModifier)) {
        m_completionDismissed = false;
        updateCompletionCandidate();
        showCompletionPopup();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && m_completer->popup()->isVisible()) {
        m_completer->popup()->hide();
        m_completionDismissed = true;
        m_completionCandidate.clear();
        event->accept();
        return;
    }

    const bool hasCommandModifier = event->modifiers().testFlag(Qt::ControlModifier)
        || event->modifiers().testFlag(Qt::AltModifier)
        || event->modifiers().testFlag(Qt::MetaModifier);
    if (!hasCommandModifier
        && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && insertAutoIndentedNewLine()) {
        event->accept();
        return;
    }
    if (!hasCommandModifier && event->key() == Qt::Key_Backspace
        && deleteIndentationBack()) {
        m_completer->popup()->hide();
        m_completionDismissed = false;
        updateCompletionCandidate();
        event->accept();
        return;
    }
    if (m_autoClosePairs && !hasCommandModifier && event->text().size() == 1) {
        const QChar typed = event->text().front();
        QTextCursor cursor = textCursor();
        const QString contents = toPlainText();
        const bool closingAhead = !cursor.hasSelection()
            && cursor.position() < contents.size()
            && contents.at(cursor.position()) == typed;
        if (isClosingCharacter(typed) && closingAhead) {
            cursor.movePosition(QTextCursor::Right);
            setTextCursor(cursor);
            m_completer->popup()->hide();
            updateCompletionCandidate();
            event->accept();
            return;
        }

        const QChar closing = closingCharacterFor(typed);
        if (!closing.isNull()) {
            const int selectionStart = cursor.selectionStart();
            const QString selected = cursor.selectedText();
            cursor.beginEditBlock();
            cursor.insertText(QString(typed) + selected + QString(closing));
            cursor.endEditBlock();
            if (selected.isEmpty()) {
                cursor.movePosition(QTextCursor::Left);
            } else {
                cursor.setPosition(selectionStart + 1);
                cursor.setPosition(selectionStart + 1 + selected.size(), QTextCursor::KeepAnchor);
            }
            setTextCursor(cursor);
            m_completer->popup()->hide();
            m_completionDismissed = false;
            updateCompletionCandidate();
            event->accept();
            return;
        }
    }

    QPlainTextEdit::keyPressEvent(event);
    const bool deletionKey = event->key() == Qt::Key_Backspace
        || event->key() == Qt::Key_Delete;
    if (!event->text().isEmpty() || deletionKey) {
        m_completionDismissed = false;
    }
    updateCompletionCandidate();
    if (!m_completionDismissed && !currentWordPrefix().isEmpty()) {
        const bool typedIdentifier = !event->text().isEmpty()
            && (event->text().front().isLetterOrNumber()
                || event->text().front() == QLatin1Char('_'));
        if (typedIdentifier || deletionKey) showCompletionPopup();
    }
}

const CodeDiagnostic *CodeEditor::diagnosticAt(int documentPosition) const
{
    for (const auto &problem : m_diagnostics) {
        const QTextBlock block = document()->findBlockByNumber(problem.line);
        if (!block.isValid()) continue;
        const int start = block.position() + problem.column;
        if (documentPosition >= start && documentPosition <= start + qMax(1, problem.length))
            return &problem;
    }
    return nullptr;
}

bool CodeEditor::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const auto *problem = diagnosticAt(cursorForPosition(help->pos()).position());
        if (problem) {
            QToolTip::showText(help->globalPos(), problem->message, this);
            return true;
        }
        QToolTip::hideText();
    }
    return QPlainTextEdit::event(event);
}

QString CodeEditor::filePath() const
{
    return m_filePath;
}

void CodeEditor::setFilePath(const QString &path)
{
    m_filePath = QFileInfo(path).absoluteFilePath();
}

bool CodeEditor::loadFromFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    const QByteArray bytes = file.readAll();
    TextEncoding encoding = TextEncoding::Utf8;
    QString text;
    if (bytes.startsWith("\xEF\xBB\xBF")) {
        encoding = TextEncoding::Utf8Bom;
        text = QString::fromUtf8(bytes.mid(3));
    } else if (bytes.startsWith("\xFF\xFE")) {
        encoding = TextEncoding::Utf16Le;
        QStringDecoder decoder(QStringConverter::Utf16LE);
        text = decoder(bytes.mid(2));
    } else {
        text = QString::fromUtf8(bytes);
    }
    m_encoding = encoding;
    m_lineEnding = text.contains(QStringLiteral("\r\n")) ? LineEnding::CrLf
                 : text.contains(QLatin1Char('\n')) ? LineEnding::Lf : m_lineEnding;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    setPlainText(text);
    setFilePath(path);
    document()->setModified(false);
    emit documentFormatChanged();
    return true;
}

bool CodeEditor::saveToFile(const QString &path, QString *error)
{
    const QString destination = path.isEmpty() ? m_filePath : QFileInfo(path).absoluteFilePath();
    if (destination.isEmpty()) {
        if (error) {
            *error = tr("No destination file was selected.");
        }
        return false;
    }

    QSaveFile file(destination);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    QString text = toPlainText();
    if (m_lineEnding == LineEnding::CrLf) text.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    QByteArray bytes;
    if (m_encoding == TextEncoding::Utf16Le) {
        QStringEncoder encoder(QStringConverter::Utf16LE, QStringConverter::Flag::WriteBom);
        bytes = encoder(text);
    } else {
        if (m_encoding == TextEncoding::Utf8Bom) bytes.append("\xEF\xBB\xBF");
        bytes.append(text.toUtf8());
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    setFilePath(destination);
    document()->setModified(false);
    return true;
}

void CodeEditor::setLineEnding(LineEnding ending)
{
    if (m_lineEnding == ending) return;
    m_lineEnding = ending;
    document()->setModified(true);
    emit documentFormatChanged();
}

void CodeEditor::setTextEncoding(TextEncoding encoding)
{
    if (m_encoding == encoding) return;
    m_encoding = encoding;
    document()->setModified(true);
    emit documentFormatChanged();
}

void CodeEditor::setIndentation(bool insertSpaces, int size)
{
    m_insertSpaces = insertSpaces;
    m_tabSize = qBound(1, size, 16);
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * m_tabSize);
    emit documentFormatChanged();
}

void CodeEditor::toggleBreakpoint(int line)
{
    const QTextBlock block = document()->findBlockByNumber(line - 1);
    if (!block.isValid()) return;
    setBreakpoint(line, !hasBreakpoint(block));
}

void CodeEditor::setBreakpoint(int line, bool enabled)
{
    QTextBlock block = document()->findBlockByNumber(line - 1);
    if (!block.isValid() || hasBreakpoint(block) == enabled) return;
    blockData(block, true)->breakpoint = enabled;
    m_lineNumberArea->update();
    emit breakpointsChanged();
}

QList<int> CodeEditor::breakpoints() const
{
    QList<int> lines;
    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next())
        if (hasBreakpoint(block)) lines.push_back(block.blockNumber() + 1);
    return lines;
}

void CodeEditor::setExecutionLine(int line)
{
    if (m_executionLine == line) return;
    m_executionLine = qMax(0, line);
    refreshExtraSelections();
    m_lineNumberArea->update();
    if (m_executionLine > 0) {
        QTextCursor cursor(document()->findBlockByNumber(m_executionLine - 1));
        if (!cursor.isNull()) {
            setTextCursor(cursor);
            centerCursor();
        }
    }
}

int CodeEditor::executionLine() const
{
    return m_executionLine;
}

void CodeEditor::handleGutterClick(const QPoint &position)
{
    const QTextCursor cursor = cursorForPosition(QPoint(0, qMax(0, position.y())));
    if (position.x() >= m_lineNumberArea->width() - 22) {
        const QTextBlock block = cursor.block();
        if (isFoldStart(block) || isFoldedBlock(block)) {
            toggleFoldAtLine(cursor.blockNumber() + 1);
            return;
        }
    }
    toggleBreakpoint(cursor.blockNumber() + 1);
}

QString CodeEditor::wordAtPosition(const QPoint &viewportPosition) const
{
    QTextCursor cursor = cursorForPosition(viewportPosition);
    cursor.select(QTextCursor::WordUnderCursor);
    const QString word = cursor.selectedText();
    static const QRegularExpression identifier(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_]*$)"));
    return identifier.match(word).hasMatch() ? word : QString{};
}

void CodeEditor::requestDefinitionAtCursor()
{
    QTextCursor cursor = textCursor();
    if (!cursor.hasSelection()) cursor.select(QTextCursor::WordUnderCursor);
    const QString word = cursor.selectedText().trimmed();
    if (!word.isEmpty()) emit definitionRequested(word);
}

void CodeEditor::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
        const QString word = wordAtPosition(event->position().toPoint());
        if (!word.isEmpty()) {
            event->accept();
            emit definitionRequested(word);
            return;
        }
    }
    QPlainTextEdit::mouseReleaseEvent(event);
}

void CodeEditor::mouseMoveEvent(QMouseEvent *event)
{
    const bool linkHover = event->modifiers().testFlag(Qt::ControlModifier)
        && !wordAtPosition(event->position().toPoint()).isEmpty();
    viewport()->setCursor(linkHover ? Qt::PointingHandCursor : Qt::IBeamCursor);
    QPlainTextEdit::mouseMoveEvent(event);
}

void CodeEditor::setSyntaxHighlighter(QSyntaxHighlighter *highlighter)
{
    if (m_highlighter == highlighter) return;
    delete m_highlighter;
    m_highlighter = highlighter;
}

int CodeEditor::blockIndentColumns(const QTextBlock &block) const
{
    const QString text = block.text();
    int columns = 0;
    for (const QChar ch : text) {
        if (ch == QLatin1Char(' ')) ++columns;
        else if (ch == QLatin1Char('\t')) columns += m_tabSize - columns % m_tabSize;
        else break;
    }
    return columns;
}

bool CodeEditor::isFoldStart(const QTextBlock &block) const
{
    if (!block.isValid() || block.text().trimmed().isEmpty()) return false;
    const int indent = blockIndentColumns(block);
    for (QTextBlock next = block.next(); next.isValid(); next = next.next()) {
        if (next.text().trimmed().isEmpty()) continue;
        return blockIndentColumns(next) > indent;
    }
    return false;
}

int CodeEditor::foldEndBlock(const QTextBlock &start) const
{
    if (!isFoldStart(start)) return -1;
    const int indent = blockIndentColumns(start);
    int last = -1;
    for (QTextBlock next = start.next(); next.isValid(); next = next.next()) {
        if (next.text().trimmed().isEmpty()) continue;
        if (blockIndentColumns(next) <= indent) break;
        last = next.blockNumber();
    }
    return last;
}

void CodeEditor::refreshAfterFold(int firstBlock, int lastBlock)
{
    const QTextBlock first = document()->findBlockByNumber(firstBlock);
    const QTextBlock last = document()->findBlockByNumber(lastBlock);
    if (first.isValid() && last.isValid())
        document()->markContentsDirty(first.position(), last.position() + last.length() - first.position());
    if (auto *layout = qobject_cast<QPlainTextDocumentLayout *>(document()->documentLayout()))
        layout->requestUpdate();
    viewport()->update();
    m_lineNumberArea->update();
}

void CodeEditor::foldBlock(QTextBlock start)
{
    const int end = foldEndBlock(start);
    if (end < 0) return;
    auto *foldData = blockData(start, true);
    foldData->folded = true;
    foldData->hiddenLines = end - start.blockNumber();
    for (QTextBlock block = start.next(); block.isValid() && block.blockNumber() <= end; block = block.next())
        block.setVisible(false);
    refreshAfterFold(start.blockNumber(), end);
    // Keep the cursor on a visible line.
    if (!textCursor().block().isVisible()) setTextCursor(QTextCursor(start));
}

void CodeEditor::unfoldBlock(QTextBlock start)
{
    auto *data = blockData(start, false);
    if (!data || !data->folded) return;
    data->folded = false;
    const int end = start.blockNumber() + data->hiddenLines;
    data->hiddenLines = 0;
    for (QTextBlock block = start.next(); block.isValid() && block.blockNumber() <= end;) {
        block.setVisible(true);
        if (isFoldedBlock(block)) {
            const int inner = block.blockNumber() + blockData(block, false)->hiddenLines;
            while (block.isValid() && block.blockNumber() <= inner) block = block.next();
        } else {
            block = block.next();
        }
    }
    refreshAfterFold(start.blockNumber(), qMax(start.blockNumber(), end));
}

void CodeEditor::ensureCursorUnfolded()
{
    const QTextBlock current = textCursor().block();
    if (current.isVisible()) return;
    for (QTextBlock block = current.previous(); block.isValid(); block = block.previous())
        if (isFoldedBlock(block)
            && block.blockNumber() + blockData(block, false)->hiddenLines >= current.blockNumber()) {
            unfoldBlock(block);
            if (current.isVisible()) return;
        }
}

void CodeEditor::toggleFoldAtLine(int line)
{
    const QTextBlock block = document()->findBlockByNumber(line - 1);
    if (!block.isValid()) return;
    if (isFoldedBlock(block)) unfoldBlock(block);
    else foldBlock(block);
}

bool CodeEditor::isFolded(int line) const
{
    return isFoldedBlock(document()->findBlockByNumber(line - 1));
}

void CodeEditor::foldAtCursor()
{
    QTextBlock block = textCursor().block();
    if (!isFoldStart(block) || isFoldedBlock(block)) {
        const int indent = blockIndentColumns(block);
        QTextBlock found;
        for (QTextBlock candidate = block.previous(); candidate.isValid(); candidate = candidate.previous()) {
            if (candidate.text().trimmed().isEmpty() || !candidate.isVisible()) continue;
            if (blockIndentColumns(candidate) < indent && isFoldStart(candidate)
                && foldEndBlock(candidate) >= block.blockNumber()) { found = candidate; break; }
        }
        if (found.isValid()) block = found;
    }
    if (isFoldStart(block) && !isFoldedBlock(block)) foldBlock(block);
}

void CodeEditor::unfoldAtCursor()
{
    const QTextBlock block = textCursor().block();
    if (isFoldedBlock(block)) unfoldBlock(block);
}

void CodeEditor::foldAll()
{
    for (QTextBlock block = document()->begin(); block.isValid();) {
        if (block.isVisible() && isFoldStart(block) && !isFoldedBlock(block)) {
            const int end = foldEndBlock(block);
            foldBlock(block);
            block = document()->findBlockByNumber(qMax(end, block.blockNumber()) + 1);
        } else {
            block = block.next();
        }
    }
}

void CodeEditor::unfoldAll()
{
    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        if (auto *data = blockData(block, false)) data->folded = false;
        block.setVisible(true);
    }
    refreshAfterFold(0, document()->blockCount() - 1);
}

QPair<int, int> CodeEditor::selectedBlockRange() const
{
    const QTextCursor cursor = textCursor();
    const QTextBlock first = document()->findBlock(cursor.selectionStart());
    QTextBlock last = document()->findBlock(cursor.selectionEnd());
    if (cursor.hasSelection() && last.position() == cursor.selectionEnd() && last != first)
        last = last.previous();
    return {first.blockNumber(), last.blockNumber()};
}

void CodeEditor::moveLines(int direction)
{
    const auto range = selectedBlockRange();
    QTextDocument *doc = document();
    const QTextBlock first = doc->findBlockByNumber(range.first);
    const QTextBlock last = doc->findBlockByNumber(range.second);
    const QTextBlock neighbour = direction < 0 ? first.previous() : last.next();
    if (!neighbour.isValid()) return;

    QTextCursor selection = textCursor();
    const int anchor = selection.anchor();
    const int position = selection.position();
    const QString neighbourText = neighbour.text();
    QTextCursor edit(doc);
    edit.beginEditBlock();
    int delta;
    if (direction < 0) {
        // Re-insert the line above after the block, then remove the original.
        edit.setPosition(last.position() + last.length() - 1);
        edit.insertText(QLatin1Char('\n') + neighbourText);
        edit.setPosition(neighbour.position());
        edit.setPosition(first.position(), QTextCursor::KeepAnchor);
        edit.removeSelectedText();
        delta = -(neighbourText.size() + 1);
    } else {
        const int neighbourNumber = neighbour.blockNumber();
        edit.setPosition(first.position());
        edit.insertText(neighbourText + QLatin1Char('\n'));
        const QTextBlock moved = doc->findBlockByNumber(neighbourNumber + 1);
        edit.setPosition(moved.position() - 1);
        edit.setPosition(moved.position() + moved.length() - 1, QTextCursor::KeepAnchor);
        edit.removeSelectedText();
        delta = neighbourText.size() + 1;
    }
    edit.endEditBlock();
    QTextCursor restored(doc);
    restored.setPosition(anchor + delta);
    restored.setPosition(position + delta, QTextCursor::KeepAnchor);
    setTextCursor(restored);
}

void CodeEditor::duplicateLines()
{
    const auto range = selectedBlockRange();
    QTextDocument *doc = document();
    const QTextBlock first = doc->findBlockByNumber(range.first);
    const QTextBlock last = doc->findBlockByNumber(range.second);
    QString text;
    for (QTextBlock block = first; block.isValid() && block.blockNumber() <= range.second; block = block.next())
        text += block.text() + (block.blockNumber() < range.second ? QStringLiteral("\n") : QString());
    QTextCursor edit(doc);
    edit.beginEditBlock();
    edit.setPosition(last.position() + last.length() - 1);
    const int start = edit.position() + 1;
    edit.insertText(QLatin1Char('\n') + text);
    edit.endEditBlock();
    QTextCursor restored(doc);
    restored.setPosition(start);
    restored.setPosition(start + text.size(), QTextCursor::KeepAnchor);
    setTextCursor(restored);
}

void CodeEditor::deleteLines()
{
    const auto range = selectedBlockRange();
    QTextDocument *doc = document();
    const QTextBlock first = doc->findBlockByNumber(range.first);
    const QTextBlock last = doc->findBlockByNumber(range.second);
    QTextCursor edit(doc);
    edit.beginEditBlock();
    if (last.next().isValid()) {
        edit.setPosition(first.position());
        edit.setPosition(last.next().position(), QTextCursor::KeepAnchor);
    } else if (first.previous().isValid()) {
        edit.setPosition(first.previous().position() + first.previous().length() - 1);
        edit.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    } else {
        edit.setPosition(first.position());
        edit.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    }
    edit.removeSelectedText();
    edit.endEditBlock();
}

void CodeEditor::setCommentSyntaxProvider(std::function<CommentSyntax()> provider)
{
    m_commentProvider = std::move(provider);
}

void CodeEditor::toggleComment()
{
    const CommentSyntax syntax = m_commentProvider ? m_commentProvider() : CommentSyntax{};
    if (!syntax.isValid()) return;
    const auto range = selectedBlockRange();
    QTextDocument *doc = document();
    const bool lineStyle = !syntax.line.isEmpty();
    const QString open = lineStyle ? syntax.line : syntax.blockStart;
    const QString close = lineStyle ? QString{} : syntax.blockEnd;

    bool allCommented = true;
    bool anyText = false;
    int minIndent = std::numeric_limits<int>::max();
    for (QTextBlock block = doc->findBlockByNumber(range.first);
         block.isValid() && block.blockNumber() <= range.second; block = block.next()) {
        const QString trimmed = block.text().trimmed();
        if (trimmed.isEmpty()) continue;
        anyText = true;
        minIndent = qMin(minIndent, int(block.text().indexOf(trimmed.front())));
        if (!trimmed.startsWith(open) || (!close.isEmpty() && !trimmed.endsWith(close)))
            allCommented = false;
    }
    if (!anyText) return;
    QTextCursor edit(doc);
    edit.beginEditBlock();
    for (QTextBlock block = doc->findBlockByNumber(range.first);
         block.isValid() && block.blockNumber() <= range.second; block = block.next()) {
        const QString text = block.text();
        if (text.trimmed().isEmpty()) continue;
        const int indent = text.indexOf(text.trimmed().front());
        if (allCommented) {
            int start = block.position() + indent;
            int removeLength = open.size() + (text.mid(indent + open.size(), 1) == QStringLiteral(" ") ? 1 : 0);
            edit.setPosition(start);
            edit.setPosition(start + removeLength, QTextCursor::KeepAnchor);
            edit.removeSelectedText();
            if (!close.isEmpty()) {
                const QString updated = block.text();
                int endAt = updated.lastIndexOf(close);
                if (endAt >= 0) {
                    int from = block.position() + endAt;
                    int len = close.size();
                    if (endAt > 0 && updated.at(endAt - 1) == QLatin1Char(' ')) { --from; ++len; }
                    edit.setPosition(from);
                    edit.setPosition(from + len, QTextCursor::KeepAnchor);
                    edit.removeSelectedText();
                }
            }
        } else {
            edit.setPosition(block.position() + (lineStyle ? minIndent : indent));
            edit.insertText(open + QLatin1Char(' '));
            if (!close.isEmpty()) {
                edit.setPosition(block.position() + block.length() - 1);
                edit.insertText(QLatin1Char(' ') + close);
            }
        }
    }
    edit.endEditBlock();
}

void CodeEditor::indentSelection()
{
    const auto range = selectedBlockRange();
    const QString unit = m_insertSpaces ? QString(m_tabSize, QLatin1Char(' ')) : QStringLiteral("\t");
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (int number = range.first; number <= range.second; ++number) {
        const QTextBlock block = document()->findBlockByNumber(number);
        if (block.text().isEmpty()) continue;
        edit.setPosition(block.position());
        edit.insertText(unit);
    }
    edit.endEditBlock();
}

void CodeEditor::outdentSelection()
{
    const auto range = selectedBlockRange();
    QTextCursor edit(document());
    edit.beginEditBlock();
    for (int number = range.first; number <= range.second; ++number) {
        const QTextBlock block = document()->findBlockByNumber(number);
        const QString text = block.text();
        int remove = 0;
        if (text.startsWith(QLatin1Char('\t'))) {
            remove = 1;
        } else {
            while (remove < m_tabSize && remove < text.size() && text.at(remove) == QLatin1Char(' ')) ++remove;
        }
        if (remove == 0) continue;
        edit.setPosition(block.position());
        edit.setPosition(block.position() + remove, QTextCursor::KeepAnchor);
        edit.removeSelectedText();
    }
    edit.endEditBlock();
}
