#pragma once

#include "textreplace.h"

#include <QDirIterator>
#include <QWidget>

#include <functional>
#include <memory>

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class ProjectSearchWidget final : public QWidget
{
    Q_OBJECT

public:
    // Replaces matches in one file (onlyLine is 0-based, -1 = whole file); returns the match
    // count or -1 on failure. The window installs one that edits open documents in memory.
    using ReplaceApplier = std::function<int(const QString &path, const QRegularExpression &regex,
                                             const QString &replacement, int onlyLine,
                                             bool literal)>;

    explicit ProjectSearchWidget(QWidget *parent = nullptr);
    void setRootPath(const QString &path);
    void focusSearch();
    void setReplaceApplier(ReplaceApplier applier);

signals:
    void resultActivated(const QString &path, int line, int column);

private slots:
    void startSearch();
    void scanBatch();
    void replaceAll();

private:
    void addResult(const QString &path, int line, int column, const QString &preview);
    void showResultsMenu(const QPoint &position);
    int replaceInPaths(const QStringList &paths, int onlyLine);
    [[nodiscard]] QTreeWidgetItem *groupFor(const QString &path);
    void updateSummary();

    QString m_rootPath;
    SearchOptions m_options;
    QRegularExpression m_regex;
    QLineEdit *m_search = nullptr;
    QLineEdit *m_replace = nullptr;
    QToolButton *m_caseButton = nullptr;
    QToolButton *m_wordButton = nullptr;
    QToolButton *m_regexButton = nullptr;
    QPushButton *m_searchButton = nullptr;
    QPushButton *m_replaceButton = nullptr;
    QLabel *m_summary = nullptr;
    QTreeWidget *m_results = nullptr;
    QTimer *m_timer = nullptr;
    std::unique_ptr<QDirIterator> m_iterator;
    QHash<QString, QTreeWidgetItem *> m_groups;
    int m_matchCount = 0;
    ReplaceApplier m_applier;
};
