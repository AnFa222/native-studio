#pragma once

#include "languageplugin.h"

#include <QList>
#include <QString>
#include <QStringList>

// A runnable project task: either defined in <project>/.nativestudio/tasks.json or detected from
// the project's build files (CMake, Make, Cargo, Go modules, npm scripts).
struct ProjectTask
{
    QString label;
    QString commandLine;          // run through the system shell
    QString workingDirectory;     // absolute
    QString group;                // "build", "run", "test" or empty
    QString source;               // "tasks.json", "CMake", "npm", ...
};

namespace ProjectTasks {

[[nodiscard]] QString configRelativePath();                       // ".nativestudio/tasks.json"
[[nodiscard]] QString configTemplate();                           // starter file contents
[[nodiscard]] QList<ProjectTask> discover(const QString &projectRoot, QString *configError = nullptr);

// Compiler/tool output → problems (GCC/Clang, MSVC, rustc, Go, TypeScript).
[[nodiscard]] QList<BuildProblem> parseProblems(const QString &output, const QString &workingDirectory);

}
