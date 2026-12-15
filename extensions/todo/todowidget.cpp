#include "todowidget.h"

#include <QCheckBox>
#include <QDate>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <algorithm>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int RawRole = Qt::UserRole;
constexpr int RefRole = Qt::UserRole + 1;

QString decorated(const TodoTxt::Task &task)
{
    QString text = task.description;
    text.remove(QRegularExpression(QStringLiteral("\\s*\\b(ref|pri):\\S+")));
    if (!task.priority.isNull() && !task.done) text.prepend(QStringLiteral("(%1) ").arg(task.priority));
    return text.trimmed();
}
}

TodoWidget::TodoWidget(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("todoWidget"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    m_input = new QLineEdit(this);
    m_input->setObjectName(QStringLiteral("todoInput"));
    m_input->setPlaceholderText(tr("Add a task, press Enter"));
    m_input->setClearButtonEnabled(true);
    layout->addWidget(m_input);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("todoList"));
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setAlternatingRowColors(false);
    layout->addWidget(m_list, 1);

    auto *footer = new QHBoxLayout;
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("todoSummary"));
    m_hideDone = new QCheckBox(tr("Hide completed"), this);
    m_hideDone->setObjectName(QStringLiteral("todoHideDone"));
    footer->addWidget(m_summary, 1);
    footer->addWidget(m_hideDone);
    layout->addLayout(footer);

    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        addTask(m_input->text());
        m_input->clear();
    });
    connect(m_hideDone, &QCheckBox::toggled, this, [this] { rebuild(); });
    connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if (m_updating) return;
        const QString raw = item->data(RawRole).toString();
        const bool done = item->checkState() == Qt::Checked;
        apply([&](TodoTxt::File &file) { file.setDone(raw, done, QDate::currentDate()); });
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        const QString reference = item->data(RefRole).toString();
        const int colon = static_cast<int>(reference.lastIndexOf(QLatin1Char(':')));
        if (colon <= 0 || !m_host.reveal) return;
        bool ok = false;
        const int line = reference.mid(colon + 1).toInt(&ok);
        if (ok) m_host.reveal(m_host.absolutePath ? m_host.absolutePath(reference.left(colon)) : reference.left(colon), line);
    });
    connect(m_list, &QListWidget::customContextMenuRequested, this, &TodoWidget::showMenu);

    // The file can change under us (edited in a tab, by git, by another tool): look again now and then.
    m_poll = new QTimer(this);
    m_poll->setInterval(2000);
    connect(m_poll, &QTimer::timeout, this, [this] { if (isVisible()) reload(); });
    m_poll->start();
}

void TodoWidget::setHost(Host host)
{
    m_host = std::move(host);
    reload();
}

void TodoWidget::setProjectOpen(bool open)
{
    m_input->setEnabled(open);
    m_list->setEnabled(open);
    if (!open) {
        m_lastText.clear();
        m_list->clear();
        m_summary->setText(tr("Open a project to see its tasks."));
        m_open = 0;
        if (m_host.countChanged) m_host.countChanged(0);
    } else reload();
}

void TodoWidget::reload()
{
    if (!m_host.read) return;
    const QString text = m_host.read();
    if (text == m_lastText && m_list->count() > 0) return;
    m_lastText = text;
    rebuild();
}

void TodoWidget::rebuild()
{
    const TodoTxt::File file(m_lastText);
    const QList<TodoTxt::Task> tasks = file.tasks();
    m_updating = true;
    m_list->clear();
    int open = 0;
    QList<TodoTxt::Task> sorted = tasks;
    // Open tasks first, by priority (no priority last), then the finished ones; stable within a group.
    std::stable_sort(sorted.begin(), sorted.end(), [](const TodoTxt::Task &a, const TodoTxt::Task &b) {
        if (a.done != b.done) return !a.done;
        const QChar pa = a.priority.isNull() ? QChar(u'~') : a.priority;
        const QChar pb = b.priority.isNull() ? QChar(u'~') : b.priority;
        return pa < pb;
    });
    for (const TodoTxt::Task &task : sorted) {
        if (!task.done) ++open;
        if (task.done && m_hideDone->isChecked()) continue;
        auto *item = new QListWidgetItem(decorated(task), m_list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(task.done ? Qt::Checked : Qt::Unchecked);
        item->setData(RawRole, task.raw);
        item->setData(RefRole, task.reference());
        QStringList tip;
        if (task.created.isValid()) tip << tr("Added %1").arg(task.created.toString(Qt::ISODate));
        if (task.completed.isValid()) tip << tr("Done %1").arg(task.completed.toString(Qt::ISODate));
        if (task.due().isValid()) tip << tr("Due %1").arg(task.due().toString(Qt::ISODate));
        if (!task.reference().isEmpty()) tip << tr("Double-click to open %1").arg(task.reference());
        item->setToolTip(tip.join(QLatin1Char('\n')));
        QFont font = item->font();
        if (task.done) {
            font.setStrikeOut(true);
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        } else if (task.due().isValid() && task.due() < QDate::currentDate()) {
            item->setForeground(QColor(0xE5, 0x53, 0x4B));
        } else if (task.priority == QLatin1Char('A')) {
            font.setBold(true);
        }
        item->setFont(font);
    }
    m_updating = false;
    m_open = open;
    m_summary->setText(tr("%1 open, %2 done").arg(open).arg(file.taskCount() - open));
    if (tasks.isEmpty()) m_summary->setText(tr("No tasks yet. Type one above and press Enter."));
    if (m_host.countChanged) m_host.countChanged(open);
}

void TodoWidget::apply(const std::function<void(TodoTxt::File &)> &change)
{
    if (!m_host.read || !m_host.write) return;
    TodoTxt::File file(m_host.read());          // start from what is on disk right now
    change(file);
    const QString text = file.text();
    if (m_host.write(text)) m_lastText = text;
    rebuild();
}

void TodoWidget::addTask(const QString &description)
{
    if (description.trimmed().isEmpty()) return;
    apply([&](TodoTxt::File &file) { file.add(description, {}, QDate::currentDate()); });
}

void TodoWidget::showMenu(const QPoint &position)
{
    QListWidgetItem *item = m_list->itemAt(position);
    if (!item) return;
    const QString raw = item->data(RawRole).toString();
    const TodoTxt::Task task = TodoTxt::parseLine(raw);
    QMenu menu(this);
    if (!task.done) {
        QMenu *priority = menu.addMenu(tr("Priority"));
        for (const QChar level : {u'A', u'B', u'C'})
            priority->addAction(tr("(%1)").arg(level), this, [this, raw, level] {
                apply([&](TodoTxt::File &file) { file.setPriority(raw, level); });
            });
        priority->addAction(tr("None"), this, [this, raw] {
            apply([&](TodoTxt::File &file) { file.setPriority(raw, QChar()); });
        });
    }
    if (!task.reference().isEmpty())
        menu.addAction(tr("Go to %1").arg(task.reference()), this, [this, item] { emit m_list->itemDoubleClicked(item); });
    menu.addAction(tr("Delete"), this, [this, raw] {
        apply([&](TodoTxt::File &file) { file.remove(raw); });
    });
    menu.exec(m_list->viewport()->mapToGlobal(position));
}
