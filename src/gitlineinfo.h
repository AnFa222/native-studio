#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVector>

class QProcess;

// Reads, for one file, what git knows: the committed text (HEAD) and who last changed each committed
// line. Runs `git` in the background; the editor uses it for gutter markers and inline blame.
class GitLineInfo final : public QObject
{
    Q_OBJECT

public:
    struct BlameLine
    {
        QString author;
        QString summary;
        QString commit;      // short hash
        QDateTime time;
    };

    explicit GitLineInfo(QObject *parent = nullptr);
    ~GitLineInfo() override;

    void setFile(const QString &path);       // re-reads (also call after saving)
    void clear();
    [[nodiscard]] bool hasBase() const { return m_hasBase; }
    [[nodiscard]] const QString &baseText() const { return m_baseText; }
    [[nodiscard]] const QVector<BlameLine> &blame() const { return m_blame; }   // index = committed line (0-based)

    [[nodiscard]] static QStringList splitLines(const QString &text);
    [[nodiscard]] static QString relativeTime(const QDateTime &time, const QDateTime &now = QDateTime::currentDateTime());
    [[nodiscard]] static QVector<BlameLine> parseBlame(const QByteArray &porcelain);

signals:
    void changed();

private:
    void startBlame(int generation);
    [[nodiscard]] QProcess *run(const QStringList &arguments);

    QString m_path;
    QString m_baseText;
    bool m_hasBase = false;
    QVector<BlameLine> m_blame;
    int m_generation = 0;
    QList<QPointer<QProcess>> m_processes;
};
