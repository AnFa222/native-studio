#include "projectsearchwidget.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
constexpr int PathRole = Qt::UserRole;
constexpr int LineRole = Qt::UserRole + 1;
constexpr int ColumnRole = Qt::UserRole + 2;
constexpr int MatchLimit = 10000;

QToolButton *optionButton(QWidget *parent, const QString &text, const QString &tip, const char *name)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(QString::fromLatin1(name));
    button->setText(text);
    button->setToolTip(tip);
    button->setCheckable(true);
    button->setAutoRaise(true);
    button->setMinimumWidth(30);
    return button;
}

bool skippedPath(const QString &relative)
{
    static const QStringList skipped{QStringLiteral(".git/"), QStringLiteral("node_modules/"),
                                     QStringLiteral(".vs/")};
    for (const QString &prefix : skipped)
        if (relative.startsWith(prefix, Qt::CaseInsensitive)
            || relative.contains(QLatin1Char('/') + prefix, Qt::CaseInsensitive)) return true;
    return false;
}
}

ProjectSearchWidget::ProjectSearchWidget(QWidget *parent)
    : QWidget(parent), m_search(new QLineEdit(this)), m_replace(new QLineEdit(this))
    , m_searchButton(new QPushButton(tr("Search"), this))
    , m_replaceButton(new QPushButton(tr("Replace All"), this))
    , m_summary(new QLabel(this))
    , m_results(new QTreeWidget(this)), m_timer(new QTimer(this))
{
    setObjectName(QStringLiteral("projectSearchWidget"));
    m_search->setObjectName(QStringLiteral("projectSearchText"));
    m_replace->setObjectName(QStringLiteral("projectReplaceText"));
    m_results->setObjectName(QStringLiteral("projectSearchResults"));
    m_summary->setObjectName(QStringLiteral("projectSearchSummary"));
    m_search->setPlaceholderText(tr("Search in files"));
    m_replace->setPlaceholderText(tr("Replace with"));
    m_caseButton = optionButton(this, QStringLiteral("Aa"), tr("Match Case"), "searchMatchCase");
    m_wordButton = optionButton(this, QStringLiteral("ab"), tr("Whole Word"), "searchWholeWord");
    m_regexButton = optionButton(this, QStringLiteral(".*"), tr("Use Regular Expression"), "searchRegex");
    m_results->setHeaderLabels({tr("File"), tr("Line"), tr("Match")});
    m_results->setRootIsDecorated(true);
    m_results->setContextMenuPolicy(Qt::CustomContextMenu);
    m_results->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_results->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    auto *searchRow = new QHBoxLayout;
    searchRow->addWidget(m_search, 3);
    searchRow->addWidget(m_caseButton);
    searchRow->addWidget(m_wordButton);
    searchRow->addWidget(m_regexButton);
    searchRow->addWidget(m_searchButton);
    auto *replaceRow = new QHBoxLayout;
    replaceRow->addWidget(m_replace, 3);
    replaceRow->addWidget(m_replaceButton);
    replaceRow->addStretch(1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addLayout(searchRow);
    layout->addLayout(replaceRow);
    layout->addWidget(m_summary);
    layout->addWidget(m_results, 1);
    m_timer->setInterval(0);

    connect(m_searchButton, &QPushButton::clicked, this, &ProjectSearchWidget::startSearch);
    connect(m_search, &QLineEdit::returnPressed, this, &ProjectSearchWidget::startSearch);
    for (QToolButton *button : {m_caseButton, m_wordButton, m_regexButton})
        connect(button, &QToolButton::toggled, this, &ProjectSearchWidget::startSearch);
    connect(m_replaceButton, &QPushButton::clicked, this, &ProjectSearchWidget::replaceAll);
    connect(m_timer, &QTimer::timeout, this, &ProjectSearchWidget::scanBatch);
    connect(m_results, &QTreeWidget::customContextMenuRequested, this,
            &ProjectSearchWidget::showResultsMenu);
    connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        if (!item || item->childCount() > 0) return;
        emit resultActivated(item->data(0, PathRole).toString(),
                             item->data(0, LineRole).toInt(),
                             item->data(0, ColumnRole).toInt());
    });
}

void ProjectSearchWidget::setRootPath(const QString &path) { m_rootPath = path; }
void ProjectSearchWidget::focusSearch() { m_search->setFocus(); m_search->selectAll(); }
void ProjectSearchWidget::setReplaceApplier(ReplaceApplier applier) { m_applier = std::move(applier); }

void ProjectSearchWidget::startSearch()
{
    m_timer->stop();
    m_iterator.reset();
    m_results->clear();
    m_groups.clear();
    m_matchCount = 0;
    m_options.text = m_search->text();
    m_options.caseSensitive = m_caseButton->isChecked();
    m_options.wholeWord = m_wordButton->isChecked();
    m_options.regex = m_regexButton->isChecked();
    if (m_rootPath.isEmpty() || m_options.text.isEmpty()) { m_summary->clear(); return; }
    QString error;
    m_regex = m_options.toRegex(&error);
    if (!m_regex.isValid()) {
        m_summary->setText(tr("Invalid regular expression: %1").arg(error));
        return;
    }
    m_summary->setText(tr("Searching…"));
    m_iterator = std::make_unique<QDirIterator>(m_rootPath, QDir::Files | QDir::NoDotAndDotDot,
                                                QDirIterator::Subdirectories);
    m_timer->start();
}

void ProjectSearchWidget::scanBatch()
{
    constexpr int batchSize = 35;
    int count = 0;
    while (count++ < batchSize && m_iterator && m_iterator->hasNext()) {
        const QString path = m_iterator->next();
        const QString relative = QDir(m_rootPath).relativeFilePath(path);
        if (skippedPath(relative) || QFileInfo(path).size() > 5 * 1024 * 1024) continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QByteArray bytes = file.readAll();
        if (bytes.contains('\0')) continue;
        const QStringList lines = QString::fromUtf8(bytes).split(QLatin1Char('\n'));
        for (int line = 0; line < lines.size(); ++line) {
            QString text = lines.at(line);
            if (text.endsWith(QLatin1Char('\r'))) text.chop(1);
            auto matches = m_regex.globalMatch(text);
            while (matches.hasNext()) {
                const auto match = matches.next();
                if (match.capturedLength() == 0) continue;
                addResult(path, line, int(match.capturedStart()), text.trimmed());
                if (!m_iterator) return;
            }
        }
    }
    if (!m_iterator || !m_iterator->hasNext()) {
        m_timer->stop();
        updateSummary();
    }
}

QTreeWidgetItem *ProjectSearchWidget::groupFor(const QString &path)
{
    if (auto *existing = m_groups.value(path)) return existing;
    auto *group = new QTreeWidgetItem(m_results);
    group->setText(0, QDir::toNativeSeparators(QDir(m_rootPath).relativeFilePath(path)));
    group->setData(0, PathRole, path);
    group->setFirstColumnSpanned(true);
    m_groups.insert(path, group);
    return group;
}

void ProjectSearchWidget::addResult(const QString &path, int line, int column, const QString &preview)
{
    if (m_matchCount >= MatchLimit) {
        m_timer->stop();
        m_iterator.reset();
        updateSummary();
        return;
    }
    ++m_matchCount;
    auto *group = groupFor(path);
    auto *item = new QTreeWidgetItem(group);
    item->setText(1, QString::number(line + 1));
    item->setText(2, preview.left(240));
    item->setData(0, PathRole, path);
    item->setData(0, LineRole, line);
    item->setData(0, ColumnRole, column);
    group->setText(0, tr("%1  (%2)").arg(QDir::toNativeSeparators(
        QDir(m_rootPath).relativeFilePath(path))).arg(group->childCount()));
}

void ProjectSearchWidget::updateSummary()
{
    m_summary->setText(m_matchCount == 0 ? tr("No results")
        : tr("%1 result(s) in %2 file(s)%3").arg(m_matchCount).arg(m_groups.size())
              .arg(m_matchCount >= MatchLimit ? tr(" — limit reached") : QString{}));
}

int ProjectSearchWidget::replaceInPaths(const QStringList &paths, int onlyLine)
{
    const QString replacement = m_replace->text();
    const bool literal = !m_options.regex;
    int total = 0;
    for (const QString &path : paths) {
        const int replaced = m_applier ? m_applier(path, m_regex, replacement, onlyLine, literal)
                                       : TextReplace::replaceInFile(path, m_regex, replacement, onlyLine, literal);
        if (replaced > 0) total += replaced;
    }
    return total;
}

void ProjectSearchWidget::replaceAll()
{
    if (m_options.text.isEmpty() || m_matchCount == 0 || !m_regex.isValid()) return;
    const QStringList paths = m_groups.keys();
    if (QMessageBox::question(this, tr("Replace in Files"),
            tr("Replace %1 occurrence(s) in %2 file(s)?\n\nOpen files are changed in the editor "
               "(undoable, not saved); other files are written to disk.")
                .arg(m_matchCount).arg(paths.size()),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    const int replaced = replaceInPaths(paths, -1);
    startSearch();
    m_summary->setText(tr("Replaced %1 occurrence(s)").arg(replaced));
}

void ProjectSearchWidget::showResultsMenu(const QPoint &position)
{
    auto *item = m_results->itemAt(position);
    if (!item || m_options.text.isEmpty()) return;
    const QString path = item->data(0, PathRole).toString();
    const bool isGroup = item->childCount() > 0 || item->parent() == nullptr;
    QMenu menu(this);
    menu.addAction(isGroup ? tr("Replace in This File") : tr("Replace on This Line"), this,
                   [this, path, item, isGroup] {
        const int line = isGroup ? -1 : item->data(0, LineRole).toInt();
        const int replaced = replaceInPaths({path}, line);
        startSearch();
        m_summary->setText(tr("Replaced %1 occurrence(s)").arg(replaced));
    });
    menu.exec(m_results->viewport()->mapToGlobal(position));
}
