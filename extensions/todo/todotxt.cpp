#include "todotxt.h"

#include <QRegularExpression>

namespace TodoTxt {

namespace {
bool isDate(const QString &word)
{
    static const QRegularExpression pattern(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
    return pattern.match(word).hasMatch() && QDate::fromString(word, Qt::ISODate).isValid();
}
}

Task parseLine(const QString &line)
{
    Task task;
    task.raw = line;
    QString rest = line.trimmed();
    if (rest.startsWith(QLatin1String("x ")) || rest == QLatin1String("x")) {
        task.done = true;
        rest = rest.mid(1).trimmed();
        // Completion date, then (optionally) the creation date.
        const QString first = rest.section(QLatin1Char(' '), 0, 0);
        if (isDate(first)) {
            task.completed = QDate::fromString(first, Qt::ISODate);
            rest = rest.mid(first.size()).trimmed();
            const QString second = rest.section(QLatin1Char(' '), 0, 0);
            if (isDate(second)) {
                task.created = QDate::fromString(second, Qt::ISODate);
                rest = rest.mid(second.size()).trimmed();
            }
        }
    } else {
        static const QRegularExpression priority(QStringLiteral("^\\(([A-Z])\\)\\s+"));
        const auto match = priority.match(rest);
        if (match.hasMatch()) {
            task.priority = match.captured(1).at(0);
            rest = rest.mid(match.capturedLength());
        }
        const QString first = rest.section(QLatin1Char(' '), 0, 0);
        if (isDate(first)) {
            task.created = QDate::fromString(first, Qt::ISODate);
            rest = rest.mid(first.size()).trimmed();
        }
    }
    task.description = rest;
    for (const QString &word : rest.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (word.size() > 1 && word.startsWith(QLatin1Char('+'))) task.projects.push_back(word.mid(1));
        else if (word.size() > 1 && word.startsWith(QLatin1Char('@'))) task.contexts.push_back(word.mid(1));
        else {
            const int colon = static_cast<int>(word.indexOf(QLatin1Char(':')));
            if (colon > 0 && colon < word.size() - 1 && !word.contains(QStringLiteral("://")))
                task.tags.insert(word.left(colon), word.mid(colon + 1));
        }
    }
    if (task.done && task.priority.isNull() && task.tags.value(QStringLiteral("pri")).size() == 1)
        task.priority = task.tags.value(QStringLiteral("pri")).at(0);
    return task;
}

QString formatLine(const Task &task)
{
    QStringList parts;
    if (task.done) {
        parts << QStringLiteral("x");
        if (task.completed.isValid()) parts << task.completed.toString(Qt::ISODate);
        if (task.created.isValid()) parts << task.created.toString(Qt::ISODate);
    } else {
        if (!task.priority.isNull()) parts << QStringLiteral("(%1)").arg(task.priority);
        if (task.created.isValid()) parts << task.created.toString(Qt::ISODate);
    }
    parts << task.description;
    return parts.join(QLatin1Char(' '));
}

File::File(const QString &text)
{
    m_crlf = text.contains(QStringLiteral("\r\n"));
    QString normalized = text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    m_lines = normalized.split(QLatin1Char('\n'));
    while (!m_lines.isEmpty() && m_lines.last().trimmed().isEmpty()) m_lines.removeLast();
}

QList<Task> File::tasks() const
{
    QList<Task> result;
    for (const QString &line : m_lines)
        if (!line.trimmed().isEmpty()) result.push_back(parseLine(line));
    return result;
}

int File::taskCount() const
{
    int count = 0;
    for (const QString &line : m_lines) count += line.trimmed().isEmpty() ? 0 : 1;
    return count;
}

QString File::text() const
{
    if (m_lines.isEmpty()) return {};
    return m_lines.join(m_crlf ? QStringLiteral("\r\n") : QStringLiteral("\n"))
         + (m_crlf ? QStringLiteral("\r\n") : QStringLiteral("\n"));
}

int File::indexOf(const QString &rawLine) const
{
    for (int index = 0; index < m_lines.size(); ++index)
        if (m_lines.at(index) == rawLine) return index;
    return -1;
}

void File::add(const QString &description, QChar priority, const QDate &created)
{
    Task task;
    task.description = description.simplified();
    task.priority = priority;
    task.created = created;
    // A priority typed inside the text, "(B) write docs", is taken as the priority.
    if (priority.isNull()) {
        const Task typed = parseLine(task.description);
        if (!typed.priority.isNull() || typed.created.isValid()) {
            typed.priority.isNull() ? void() : void(task.priority = typed.priority);
            if (typed.created.isValid()) task.created = typed.created;
            task.description = typed.description;
        }
    }
    if (task.description.isEmpty()) return;
    m_lines.push_back(formatLine(task));
}

bool File::setDone(const QString &rawLine, bool done, const QDate &today)
{
    const int index = indexOf(rawLine);
    if (index < 0) return false;
    Task task = parseLine(m_lines.at(index));
    if (task.done == done) return true;
    if (done) {
        task.done = true;
        task.completed = today;
        if (!task.priority.isNull()) {                         // todo.txt: keep the priority as a tag
            task.description += QStringLiteral(" pri:%1").arg(task.priority);
            task.priority = QChar();
        }
    } else {
        task.done = false;
        task.completed = QDate();
        const QString pri = task.tags.value(QStringLiteral("pri"));
        if (pri.size() == 1 && pri.at(0).isUpper()) {
            task.priority = pri.at(0);
            task.description.remove(QStringLiteral(" pri:%1").arg(pri));
            task.description = task.description.trimmed();
        }
    }
    m_lines[index] = formatLine(task);
    return true;
}

bool File::setPriority(const QString &rawLine, QChar priority)
{
    const int index = indexOf(rawLine);
    if (index < 0) return false;
    Task task = parseLine(m_lines.at(index));
    if (task.done) return false;
    task.priority = priority;
    m_lines[index] = formatLine(task);
    return true;
}

bool File::remove(const QString &rawLine)
{
    const int index = indexOf(rawLine);
    if (index < 0) return false;
    m_lines.removeAt(index);
    return true;
}

bool File::replace(const QString &rawLine, const QString &newLine)
{
    const int index = indexOf(rawLine);
    if (index < 0 || newLine.trimmed().isEmpty()) return false;
    m_lines[index] = newLine.trimmed();
    return true;
}

} // namespace TodoTxt
