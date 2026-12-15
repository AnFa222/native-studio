#pragma once

#include <QString>
#include <QWidget>

#include <functional>

class QTextBrowser;
class QTimer;

class MarkdownPreviewWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit MarkdownPreviewWidget(QWidget *parent = nullptr);
    void setProviders(std::function<QString()> text, std::function<QString()> path);
    // Re-reads the active document now (also driven by a timer while the view is visible).
    void refresh();
    [[nodiscard]] QString renderedPath() const { return m_renderedPath; }
    [[nodiscard]] QString renderedPlainText() const;

private:
    [[nodiscard]] static bool isMarkdown(const QString &path);

    QTextBrowser *m_browser = nullptr;
    QTimer *m_timer = nullptr;
    std::function<QString()> m_text;
    std::function<QString()> m_pathProvider;
    QString m_lastText;
    QString m_renderedPath;
};
