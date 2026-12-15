#include "gdbmi.h"

#include <QVariantList>

namespace {

class Parser
{
public:
    explicit Parser(const QString &text) : m_text(text) {}

    [[nodiscard]] bool atEnd() const { return m_pos >= m_text.size(); }
    [[nodiscard]] QChar peek() const { return atEnd() ? QChar() : m_text.at(m_pos); }
    void skip() { ++m_pos; }

    QString readCString()
    {
        QByteArray bytes;
        if (peek() != QLatin1Char('"')) return {};
        skip();
        while (!atEnd() && peek() != QLatin1Char('"')) {
            QChar ch = m_text.at(m_pos++);
            if (ch != QLatin1Char('\\') || atEnd()) {
                bytes += QString(ch).toUtf8();
                continue;
            }
            ch = m_text.at(m_pos++);
            switch (ch.unicode()) {
            case 'n': bytes += '\n'; break;
            case 't': bytes += '\t'; break;
            case 'r': bytes += '\r'; break;
            case 'a': bytes += '\a'; break;
            case 'b': bytes += '\b'; break;
            case 'f': bytes += '\f'; break;
            case 'v': bytes += '\v'; break;
            case 'e': bytes += '\x1b'; break;
            case '"': bytes += '"'; break;
            case '\\': bytes += '\\'; break;
            case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': {
                int value = ch.unicode() - '0';
                for (int digits = 1; digits < 3 && !atEnd() && peek() >= QLatin1Char('0')
                                     && peek() <= QLatin1Char('7'); ++digits)
                    value = value * 8 + (m_text.at(m_pos++).unicode() - '0');
                bytes += char(value);
                break;
            }
            default: bytes += QString(ch).toUtf8(); break;
            }
        }
        if (peek() == QLatin1Char('"')) skip();
        return QString::fromUtf8(bytes);
    }

    QString readName()
    {
        const int start = m_pos;
        while (!atEnd() && peek() != QLatin1Char('=') && peek() != QLatin1Char(',')
               && peek() != QLatin1Char('}') && peek() != QLatin1Char(']')) ++m_pos;
        return m_text.mid(start, m_pos - start);
    }

    QVariant readValue()
    {
        const QChar ch = peek();
        if (ch == QLatin1Char('"')) return readCString();
        if (ch == QLatin1Char('{')) {
            skip();
            QVariantMap map;
            while (!atEnd() && peek() != QLatin1Char('}')) {
                readResultInto(map);
                if (peek() == QLatin1Char(',')) skip();
            }
            if (peek() == QLatin1Char('}')) skip();
            return map;
        }
        if (ch == QLatin1Char('[')) {
            skip();
            QVariantList list;
            while (!atEnd() && peek() != QLatin1Char(']')) {
                const QChar next = peek();
                if (next == QLatin1Char('"') || next == QLatin1Char('{') || next == QLatin1Char('[')) {
                    list.push_back(readValue());
                } else {
                    QVariantMap single;
                    readResultInto(single);
                    list.push_back(single);
                }
                if (peek() == QLatin1Char(',')) skip();
            }
            if (peek() == QLatin1Char(']')) skip();
            return list;
        }
        return QVariant();
    }

    void readResultInto(QVariantMap &map)
    {
        const QString name = readName();
        if (peek() != QLatin1Char('=')) return;
        skip();
        const QVariant value = readValue();
        if (map.contains(name)) {
            // Repeated keys (for example several "frame" entries) collapse into a list.
            QVariant existing = map.value(name);
            QVariantList list = existing.typeId() == QMetaType::QVariantList ? existing.toList()
                                                                              : QVariantList{existing};
            list.push_back(value);
            map[name] = list;
        } else {
            map.insert(name, value);
        }
    }

    QVariantMap readResults()
    {
        QVariantMap map;
        while (!atEnd()) {
            if (peek() == QLatin1Char(',')) { skip(); continue; }
            const int before = m_pos;
            readResultInto(map);
            if (m_pos == before) break;
        }
        return map;
    }

    QString readClass()
    {
        const int start = m_pos;
        while (!atEnd() && peek() != QLatin1Char(',')) ++m_pos;
        return m_text.mid(start, m_pos - start);
    }

private:
    QString m_text;
    int m_pos = 0;
};

}

namespace GdbMi {

Record parseLine(const QString &rawLine)
{
    Record record;
    QString line = rawLine;
    while (line.endsWith(QLatin1Char('\r')) || line.endsWith(QLatin1Char('\n'))) line.chop(1);
    if (line == QStringLiteral("(gdb)") || line == QStringLiteral("(gdb) ")) {
        record.kind = Record::Kind::Prompt;
        return record;
    }
    int index = 0;
    while (index < line.size() && line.at(index).isDigit()) ++index;
    if (index > 0 && index < line.size()) record.token = line.left(index).toInt();
    else index = 0;
    const QChar marker = index < line.size() ? line.at(index) : QChar();
    const QString rest = line.mid(index + 1);
    switch (marker.unicode()) {
    case '^': case '*': case '=': {
        record.kind = marker == QLatin1Char('^') ? Record::Kind::Result
                    : marker == QLatin1Char('*') ? Record::Kind::Exec : Record::Kind::Notify;
        Parser parser(rest);
        record.klass = parser.readClass();
        record.results = parser.readResults();
        return record;
    }
    case '~': case '@': case '&': {
        record.kind = marker == QLatin1Char('~') ? Record::Kind::Console
                    : marker == QLatin1Char('@') ? Record::Kind::Target : Record::Kind::Log;
        Parser parser(rest);
        record.text = parser.readCString();
        return record;
    }
    default:
        record.kind = Record::Kind::Other;
        record.token = -1;
        record.text = line;
        return record;
    }
}

QVariant lookup(const QVariantMap &map, const QString &path)
{
    QVariant current = map;
    for (const QString &part : path.split(QLatin1Char('.'))) {
        if (current.typeId() != QMetaType::QVariantMap) return {};
        current = current.toMap().value(part);
    }
    return current;
}

}
