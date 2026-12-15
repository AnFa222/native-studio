#pragma once

#include <QChar>
#include <QDate>
#include <QMap>
#include <QString>
#include <QStringList>

// The todo.txt format (http://todotxt.org): one task per line,
//   (A) 2026-12-15 Call Mom +family @phone due:2026-12-20
//   x 2026-12-16 2026-12-15 Call Mom +family @phone
// "x " marks a finished task (then the completion date, then the creation date), "(A)" is a priority,
// +name a project, @name a context and key:value an extra tag. Any editor or app that reads todo.txt can
// read the file; lines this code does not change are kept exactly as written.
namespace TodoTxt {

struct Task
{
    bool done = false;
    QChar priority;                  // 'A'..'Z', null when none
    QDate created;
    QDate completed;
    QString description;             // everything after the marks and dates (projects, contexts and tags included)
    QStringList projects;            // without the "+"
    QStringList contexts;            // without the "@"
    QMap<QString, QString> tags;     // key:value (a "pri:A" tag keeps the priority of a finished task)
    QString raw;                     // the line as written

    [[nodiscard]] QDate due() const { return QDate::fromString(tags.value(QStringLiteral("due")), Qt::ISODate); }
    [[nodiscard]] QString reference() const { return tags.value(QStringLiteral("ref")); }   // "path/to/file.cpp:42"
};

[[nodiscard]] Task parseLine(const QString &line);
[[nodiscard]] QString formatLine(const Task &task);

// A whole todo.txt. Keeps blank lines and the file's line ending; tasks() are the non-blank lines.
class File
{
public:
    File() = default;
    explicit File(const QString &text);

    [[nodiscard]] QList<Task> tasks() const;
    [[nodiscard]] QString text() const;                     // with the original line ending and a final newline
    [[nodiscard]] int taskCount() const;

    // The operations find a task by its raw line (so they still work after the file changed on disk) and
    // return false when it is gone.
    void add(const QString &description, QChar priority = {}, const QDate &created = {});
    bool setDone(const QString &rawLine, bool done, const QDate &today);
    bool setPriority(const QString &rawLine, QChar priority);
    bool remove(const QString &rawLine);
    bool replace(const QString &rawLine, const QString &newLine);

private:
    [[nodiscard]] int indexOf(const QString &rawLine) const;
    QStringList m_lines;
    bool m_crlf = false;
};

} // namespace TodoTxt
