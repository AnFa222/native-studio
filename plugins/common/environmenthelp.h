#pragma once

#include "languageplugin.h"

#include <QDir>
#include <QStandardPaths>

// Small helpers the language plugins share for LanguageEnvironmentProvider.
namespace EnvironmentHelp {

// One terminal line that sets variables and puts folders in front of PATH (cmd.exe on Windows, sh elsewhere).
inline QString activationLine(const QList<QPair<QString, QString>> &variables, const QStringList &pathFolders)
{
    QStringList parts;
#ifdef Q_OS_WIN
    for (const auto &variable : variables)
        parts << QStringLiteral("set \"%1=%2\"").arg(variable.first, QDir::toNativeSeparators(variable.second));
    if (!pathFolders.isEmpty()) {
        QStringList native;
        for (const QString &folder : pathFolders) native << QDir::toNativeSeparators(folder);
        parts << QStringLiteral("set \"PATH=%1;%PATH%\"").arg(native.join(QLatin1Char(';')));
    }
    return parts.join(QStringLiteral(" && "));
#else
    QStringList names;
    for (const auto &variable : variables) {
        parts << QStringLiteral("%1=\"%2\"").arg(variable.first, variable.second);
        names << variable.first;
    }
    if (!pathFolders.isEmpty()) {
        parts << QStringLiteral("PATH=\"%1:$PATH\"").arg(pathFolders.join(QLatin1Char(':')));
        names << QStringLiteral("PATH");
    }
    parts << QStringLiteral("export %1").arg(names.join(QLatin1Char(' ')));
    return parts.join(QStringLiteral("; "));
#endif
}

// "<tool> <arguments>" run inside the (already created) environment folder; invalid when the tool is missing.
inline RunConfiguration toolCommand(const QString &tool, const QStringList &arguments, const QString &directory,
                                    const QStringList &extraSearchFolders = {})
{
    RunConfiguration configuration;
    QString path = QStandardPaths::findExecutable(tool);
    if (path.isEmpty() && !extraSearchFolders.isEmpty()) path = QStandardPaths::findExecutable(tool, extraSearchFolders);
    if (path.isEmpty()) return configuration;
    configuration.program = path;
    configuration.arguments = arguments;
    configuration.workingDirectory = directory;
    return configuration;
}

} // namespace EnvironmentHelp
