#pragma once

#include <QString>
#include <QVariantMap>

// Minimal parser for GDB/MI (machine interface) output lines.
namespace GdbMi {

struct Record
{
    enum class Kind { Result, Exec, Notify, Console, Target, Log, Prompt, Other };

    Kind kind = Kind::Other;
    int token = -1;          // -1 when the line carried no token
    QString klass;           // done, running, stopped, error, ...
    QVariantMap results;     // the "key=value" payload; tuples become maps, lists become lists
    QString text;            // decoded stream text (~ @ &) or the raw line for Kind::Other
};

[[nodiscard]] Record parseLine(const QString &line);

// Reads a possibly nested value from `results` using "a.b" style keys; empty when missing.
[[nodiscard]] QVariant lookup(const QVariantMap &map, const QString &path);

}
