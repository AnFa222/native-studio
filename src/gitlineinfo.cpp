#include "gitlineinfo.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

GitLineInfo::GitLineInfo(QObject *parent) : QObject(parent) {}

GitLineInfo::~GitLineInfo()
{
    ++m_generation;
    for (const auto &process : std::as_const(m_processes)) {
        if (!process) continue;
        process->disconnect(this);
        process->kill();
        process->waitForFinished(500);
    }
}

void GitLineInfo::clear()
{
    ++m_generation;
    const bool had = m_hasBase;
    m_hasBase = false;
    m_baseText.clear();
    m_blame.clear();
    if (had) emit changed();
}

QProcess *GitLineInfo::run(const QStringList &arguments)
{
    static const QString git = QStandardPaths::findExecutable(QStringLiteral("git"));
    if (git.isEmpty()) return nullptr;
    auto *process = new QProcess(this);
    process->setWorkingDirectory(QFileInfo(m_path).absolutePath());
    process->setProgram(git);
    process->setArguments(arguments);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    process->setProcessEnvironment(environment);
    m_processes.push_back(process);
    connect(process, &QProcess::finished, process, &QObject::deleteLater);
    return process;
}

void GitLineInfo::setFile(const QString &path)
{
    ++m_generation;
    m_path = QFileInfo(path).absoluteFilePath();
    if (path.isEmpty() || !QFileInfo::exists(m_path)) { clear(); return; }
    const int generation = m_generation;
    const QString name = QFileInfo(m_path).fileName();
    QProcess *process = run({QStringLiteral("show"), QStringLiteral("HEAD:./") + name});
    if (!process) { clear(); return; }
    connect(process, &QProcess::finished, this, [this, process, generation](int code, QProcess::ExitStatus status) {
        if (generation != m_generation) return;
        if (status != QProcess::NormalExit || code != 0) { clear(); return; }
        QString text = QString::fromUtf8(process->readAllStandardOutput());
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        m_baseText = text;
        m_hasBase = true;
        m_blame.clear();
        emit changed();
        startBlame(generation);
    });
    connect(process, &QProcess::errorOccurred, this, [this, generation](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && generation == m_generation) clear();
    });
    process->start();
}

void GitLineInfo::startBlame(int generation)
{
    const QString name = QFileInfo(m_path).fileName();
    QProcess *process = run({QStringLiteral("blame"), QStringLiteral("--porcelain"), QStringLiteral("HEAD"),
                             QStringLiteral("--"), name});
    if (!process) return;
    connect(process, &QProcess::finished, this, [this, process, generation](int code, QProcess::ExitStatus status) {
        if (generation != m_generation || status != QProcess::NormalExit || code != 0) return;
        m_blame = parseBlame(process->readAllStandardOutput());
        emit changed();
    });
    process->start();
}

QStringList GitLineInfo::splitLines(const QString &text)
{
    QStringList lines = text.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();   // a final newline ends the last line
    return lines;
}

QString GitLineInfo::relativeTime(const QDateTime &time, const QDateTime &now)
{
    const qint64 seconds = time.secsTo(now);
    const auto plural = [](qint64 value, const char *unit) {
        return QStringLiteral("%1 %2%3 ago").arg(value).arg(QLatin1String(unit)).arg(value == 1 ? QString{} : QStringLiteral("s"));
    };
    if (seconds < 60) return QStringLiteral("just now");
    if (seconds < 3600) return plural(seconds / 60, "minute");
    if (seconds < 86400) return plural(seconds / 3600, "hour");
    if (seconds < 86400 * 30) return plural(seconds / 86400, "day");
    if (seconds < 86400 * 365) return plural(seconds / (86400 * 30), "month");
    return plural(seconds / (86400 * 365), "year");
}

QVector<GitLineInfo::BlameLine> GitLineInfo::parseBlame(const QByteArray &porcelain)
{
    QVector<BlameLine> lines;
    QHash<QString, BlameLine> commits;
    QString current;
    int finalLine = 0;
    for (const QByteArray &raw : porcelain.split('\n')) {
        if (raw.startsWith('\t')) {                      // the content line closes one blame entry
            if (finalLine > 0) {
                if (lines.size() < finalLine) lines.resize(finalLine);
                lines[finalLine - 1] = commits.value(current);
            }
            finalLine = 0;
            continue;
        }
        const QString line = QString::fromUtf8(raw);
        const QStringList parts = line.split(QLatin1Char(' '));
        const bool header = parts.size() >= 3 && parts.at(0).size() == 40
            && parts.at(0).indexOf(QRegularExpression(QStringLiteral("^[0-9a-f]+$"))) == 0;
        if (header) {
            current = parts.at(0);
            finalLine = parts.at(2).toInt();
            BlameLine &entry = commits[current];
            if (entry.commit.isEmpty()) entry.commit = current.left(8);
        } else if (line.startsWith(QLatin1String("author "))) {
            commits[current].author = line.mid(7);
        } else if (line.startsWith(QLatin1String("author-time "))) {
            commits[current].time = QDateTime::fromSecsSinceEpoch(line.mid(12).toLongLong());
        } else if (line.startsWith(QLatin1String("summary "))) {
            commits[current].summary = line.mid(8);
        }
    }
    return lines;
}
