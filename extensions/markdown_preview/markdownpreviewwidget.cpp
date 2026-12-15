#include "markdownpreviewwidget.h"

#include <QFileInfo>
#include <QPalette>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

MarkdownPreviewWidget::MarkdownPreviewWidget(QWidget *parent)
    : QWidget(parent), m_browser(new QTextBrowser(this)), m_timer(new QTimer(this))
{
    setObjectName(QStringLiteral("markdownPreview"));
    m_browser->setObjectName(QStringLiteral("markdownPreviewBrowser"));
    m_browser->setOpenExternalLinks(true);
    m_browser->setFrameShape(QFrame::NoFrame);
    const QPalette palette = m_browser->palette();
    const QString code = palette.color(QPalette::AlternateBase).name();
    const QString muted = palette.color(QPalette::Mid).name();
    m_browser->document()->setDefaultStyleSheet(QStringLiteral(
        "body { line-height: 150%; } "
        "pre { background-color: %1; } code { background-color: %1; font-family: Consolas, monospace; } "
        "blockquote { color: %2; } a { color: #3794ff; } th { background-color: %1; }").arg(code, muted));
    m_browser->document()->setDocumentMargin(18);
    m_browser->setPlaceholderText(tr("Open a Markdown file to preview it here."));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_browser);
    m_timer->setInterval(350);
    connect(m_timer, &QTimer::timeout, this, [this] { if (isVisible()) refresh(); });
    m_timer->start();
}

bool MarkdownPreviewWidget::isMarkdown(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("md") || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown") || suffix == QStringLiteral("mkd");
}

void MarkdownPreviewWidget::setProviders(std::function<QString()> text, std::function<QString()> path)
{
    m_text = std::move(text);
    m_pathProvider = std::move(path);
    refresh();
}

void MarkdownPreviewWidget::refresh()
{
    if (!m_text || !m_pathProvider) return;
    const QString path = m_pathProvider();
    // Keep showing the last Markdown file while another kind of file is active.
    if (!isMarkdown(path)) return;
    const QString text = m_text();
    if (path == m_renderedPath && text == m_lastText) return;
    const bool sameFile = path == m_renderedPath;
    const int scroll = sameFile ? m_browser->verticalScrollBar()->value() : 0;
    m_renderedPath = path;
    m_lastText = text;
    m_browser->setSearchPaths({QFileInfo(path).absolutePath()});
    m_browser->document()->setBaseUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath() + QLatin1Char('/')));
    m_browser->setMarkdown(text);
    m_browser->verticalScrollBar()->setValue(scroll);
}

QString MarkdownPreviewWidget::renderedPlainText() const
{
    return m_browser->toPlainText();
}
