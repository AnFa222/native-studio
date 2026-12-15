#include "projecttasks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace ProjectTasks {

QString configRelativePath() { return QStringLiteral(".nativestudio/tasks.json"); }

QString configTemplate()
{
    return QStringLiteral(
        "{\n"
        "    \"tasks\": [\n"
        "        {\n"
        "            \"label\": \"Build project\",\n"
        "            \"command\": \"make\",\n"
        "            \"cwd\": \".\",\n"
        "            \"group\": \"build\"\n"
        "        },\n"
        "        {\n"
        "            \"label\": \"Run tests\",\n"
        "            \"command\": \"make test\",\n"
        "            \"group\": \"test\"\n"
        "        }\n"
        "    ]\n"
        "}\n");
}

namespace {

QString resolveDirectory(const QString &root, const QString &relative)
{
    if (relative.isEmpty() || relative == QLatin1String(".")) return QDir::cleanPath(root);
    return QFileInfo(relative).isAbsolute() ? QDir::cleanPath(relative)
                                            : QDir::cleanPath(QDir(root).filePath(relative));
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QByteArray data = file.readAll();
    if (data.startsWith("\xEF\xBB\xBF")) data.remove(0, 3);
    return data;
}

void addDetected(QList<ProjectTask> &tasks, const QString &root, const QString &label,
                 const QString &command, const QString &group, const QString &source)
{
    tasks.push_back({label, command, root, group, source});
}

}

QList<ProjectTask> discover(const QString &projectRoot, QString *configError)
{
    QList<ProjectTask> tasks;
    if (projectRoot.isEmpty()) return tasks;
    const QDir root(projectRoot);

    // 1. Explicit tasks come first so they win over detected ones.
    const QString configPath = root.filePath(configRelativePath());
    if (QFileInfo::exists(configPath)) {
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(readFile(configPath), &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) {
            if (configError)
                *configError = QStringLiteral("tasks.json: %1").arg(
                    error.error != QJsonParseError::NoError ? error.errorString()
                                                            : QStringLiteral("expected an object with a \"tasks\" array"));
        } else {
            for (const auto &value : document.object().value(QStringLiteral("tasks")).toArray()) {
                const auto object = value.toObject();
                QString command = object.value(QStringLiteral("command")).toString().trimmed();
                if (command.isEmpty()) continue;
                for (const auto &arg : object.value(QStringLiteral("args")).toArray()) {
                    const QString text = arg.toString();
                    command += QLatin1Char(' ') + (text.contains(QLatin1Char(' ')) ? QLatin1Char('"') + text + QLatin1Char('"') : text);
                }
                const QString label = object.value(QStringLiteral("label")).toString(command);
                tasks.push_back({label, command,
                                 resolveDirectory(projectRoot, object.value(QStringLiteral("cwd")).toString()),
                                 object.value(QStringLiteral("group")).toString().toLower(),
                                 QStringLiteral("tasks.json")});
            }
        }
    }

    // 2. Detected tasks.
    if (root.exists(QStringLiteral("CMakeLists.txt"))) {
        addDetected(tasks, projectRoot, QStringLiteral("CMake: Configure"),
                    QStringLiteral("cmake -S . -B build"), {}, QStringLiteral("CMake"));
        addDetected(tasks, projectRoot, QStringLiteral("CMake: Build"),
                    QStringLiteral("cmake --build build --parallel"), QStringLiteral("build"), QStringLiteral("CMake"));
        addDetected(tasks, projectRoot, QStringLiteral("CMake: Test"),
                    QStringLiteral("ctest --test-dir build --output-on-failure"), QStringLiteral("test"), QStringLiteral("CMake"));
    }
    if (root.exists(QStringLiteral("Makefile")) || root.exists(QStringLiteral("makefile"))) {
        addDetected(tasks, projectRoot, QStringLiteral("make"), QStringLiteral("make"),
                    QStringLiteral("build"), QStringLiteral("Make"));
        addDetected(tasks, projectRoot, QStringLiteral("make clean"), QStringLiteral("make clean"), {}, QStringLiteral("Make"));
    }
    if (root.exists(QStringLiteral("Cargo.toml"))) {
        addDetected(tasks, projectRoot, QStringLiteral("cargo build"), QStringLiteral("cargo build"), QStringLiteral("build"), QStringLiteral("Cargo"));
        addDetected(tasks, projectRoot, QStringLiteral("cargo run"), QStringLiteral("cargo run"), QStringLiteral("run"), QStringLiteral("Cargo"));
        addDetected(tasks, projectRoot, QStringLiteral("cargo test"), QStringLiteral("cargo test"), QStringLiteral("test"), QStringLiteral("Cargo"));
    }
    if (root.exists(QStringLiteral("go.mod"))) {
        addDetected(tasks, projectRoot, QStringLiteral("go build"), QStringLiteral("go build ./..."), QStringLiteral("build"), QStringLiteral("Go"));
        addDetected(tasks, projectRoot, QStringLiteral("go run"), QStringLiteral("go run ."), QStringLiteral("run"), QStringLiteral("Go"));
        addDetected(tasks, projectRoot, QStringLiteral("go test"), QStringLiteral("go test ./..."), QStringLiteral("test"), QStringLiteral("Go"));
    }
    if (root.exists(QStringLiteral("package.json"))) {
        const auto package = QJsonDocument::fromJson(readFile(root.filePath(QStringLiteral("package.json")))).object();
        const auto scripts = package.value(QStringLiteral("scripts")).toObject();
        for (auto it = scripts.begin(); it != scripts.end(); ++it) {
            const QString name = it.key();
            const QString group = name == QLatin1String("build") ? QStringLiteral("build")
                : name == QLatin1String("test") ? QStringLiteral("test")
                : (name == QLatin1String("start") || name == QLatin1String("dev")) ? QStringLiteral("run") : QString();
            addDetected(tasks, projectRoot, QStringLiteral("npm run %1").arg(name),
                        QStringLiteral("npm run %1").arg(name), group, QStringLiteral("npm"));
        }
    }
    return tasks;
}

QList<BuildProblem> parseProblems(const QString &output, const QString &workingDirectory)
{
    QList<BuildProblem> problems;
    static const QRegularExpression gnu(QStringLiteral(
        R"(^(.+?):(\d+):(?:(\d+):)?\s*(warning|error|fatal error|note):\s*(.*)$)"));
    static const QRegularExpression msvc(QStringLiteral(
        R"(^(.+?)\((\d+)(?:,(\d+))?\)\s*:\s*(warning|error|fatal error)\s+[A-Za-z]*\d+:\s*(.*)$)"));
    static const QRegularExpression rustHead(QStringLiteral(R"(^(error|warning)(?:\[[A-Z0-9]+\])?:\s*(.*)$)"));
    static const QRegularExpression rustWhere(QStringLiteral(R"(^\s*-->\s*(.+?):(\d+):(\d+)\s*$)"));
    static const QRegularExpression goStyle(QStringLiteral(R"(^(?:\.[\\/])?(.+?\.go):(\d+):(\d+):\s*(.*)$)"));
    const auto resolve = [&](const QString &file) {
        return QFileInfo(file).isAbsolute() ? QDir::cleanPath(file)
                                            : QDir::cleanPath(QDir(workingDirectory).filePath(file));
    };

    QString rustMessage;
    DiagnosticSeverity rustSeverity = DiagnosticSeverity::Error;
    for (const QString &raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        auto match = gnu.match(line);
        if (!match.hasMatch()) match = msvc.match(line);
        if (match.hasMatch() && match.captured(4) != QLatin1String("note")) {
            BuildProblem problem;
            problem.filePath = resolve(match.captured(1));
            problem.line = match.captured(2).toInt();
            problem.column = match.captured(3).toInt();
            problem.severity = match.captured(4) == QLatin1String("warning")
                ? DiagnosticSeverity::Warning : DiagnosticSeverity::Error;
            problem.message = match.captured(5);
            problems.push_back(problem);
            continue;
        }
        if (match.hasMatch()) continue;   // notes are not problems
        match = rustHead.match(raw);
        if (match.hasMatch() && !raw.startsWith(QLatin1Char(' '))) {
            rustSeverity = match.captured(1) == QLatin1String("warning")
                ? DiagnosticSeverity::Warning : DiagnosticSeverity::Error;
            rustMessage = match.captured(2);
            continue;
        }
        match = rustWhere.match(raw);
        if (match.hasMatch() && !rustMessage.isEmpty()) {
            problems.push_back({resolve(match.captured(1)), match.captured(2).toInt(),
                                match.captured(3).toInt(), rustSeverity, rustMessage});
            rustMessage.clear();
            continue;
        }
        match = goStyle.match(line);
        if (match.hasMatch()) {
            problems.push_back({resolve(match.captured(1)), match.captured(2).toInt(),
                                match.captured(3).toInt(), DiagnosticSeverity::Error, match.captured(4)});
        }
    }
    return problems;
}

}
