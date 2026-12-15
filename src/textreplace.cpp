#include "textreplace.h"

#include <QFile>
#include <QSaveFile>
#include <QStringList>

QRegularExpression SearchOptions::toRegex(QString *error) const
{
    QString pattern = regex ? text : QRegularExpression::escape(text);
    if (wholeWord) pattern = QStringLiteral("\\b(?:") + pattern + QStringLiteral(")\\b");
    QRegularExpression expression(pattern,
        caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
    if (!expression.isValid() && error) *error = expression.errorString();
    return expression;
}

namespace TextReplace {

namespace {
QString replaceMatches(const QString &text, const QRegularExpression &regex,
                       const QString &replacement, bool literal, int *matches)
{
    *matches = 0;
    QString result = text;
    auto it = regex.globalMatch(text);
    while (it.hasNext()) { it.next(); ++*matches; }
    if (*matches == 0) return result;
    if (!literal) {
        result.replace(regex, replacement);
        return result;
    }
    result.clear();
    qsizetype last = 0;
    auto again = regex.globalMatch(text);
    while (again.hasNext()) {
        const auto match = again.next();
        result += text.mid(last, match.capturedStart() - last) + replacement;
        last = match.capturedEnd();
    }
    result += text.mid(last);
    return result;
}
}

QString apply(const QString &text, const QRegularExpression &regex, const QString &replacement,
              int onlyLine, int *count, bool literal)
{
    int replaced = 0;
    QString result;
    if (onlyLine < 0) {
        result = replaceMatches(text, regex, replacement, literal, &replaced);
    } else {
        QStringList lines = text.split(QLatin1Char('\n'));
        if (onlyLine < lines.size()) lines[onlyLine] = replaceMatches(lines.at(onlyLine), regex,
                                                                        replacement, literal, &replaced);
        result = lines.join(QLatin1Char('\n'));
    }
    if (count) *count = replaced;
    return result;
}

int replaceInFile(const QString &path, const QRegularExpression &regex,
                  const QString &replacement, int onlyLine, bool literal)
{
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) return -1;
    const QByteArray bytes = input.readAll();
    input.close();
    if (bytes.contains('\0') || bytes.startsWith("\xFF\xFE") || bytes.startsWith("\xFE\xFF")) return -1;
    const bool bom = bytes.startsWith("\xEF\xBB\xBF");
    const QString text = QString::fromUtf8(bom ? bytes.mid(3) : bytes);
    int count = 0;
    const QString updated = apply(text, regex, replacement, onlyLine, &count, literal);
    if (count == 0) return 0;
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) return -1;
    if (bom) output.write("\xEF\xBB\xBF");
    output.write(updated.toUtf8());
    return output.commit() ? count : -1;
}

}
