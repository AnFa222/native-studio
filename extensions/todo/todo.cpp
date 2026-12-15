#include "extension_api.h"
#include "todowidget.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>

#include <cstddef>
#include <functional>

namespace {
template <size_t Size>
constexpr NsStringView view(const char (&text)[Size]) { return {text, Size - 1}; }
NsStringView viewOf(const QByteArray &bytes) { return {bytes.constData(), static_cast<size_t>(bytes.size())}; }

const NsHostApi *hostApi = nullptr;
NsExtensionHandle extensionHandle = nullptr;
QString projectRoot;
QPointer<TodoWidget> todoWidget;
QSet<QString> markedFiles;

QByteArray fetch(const std::function<size_t(char *, size_t)> &call)
{
    const size_t required = call(nullptr, 0);
    if (required == 0) return {};
    QByteArray data(qsizetype(required), Qt::Uninitialized);
    if (call(data.data(), required) != required) return {};
    return data;
}

QString setting(const QString &key, const QString &fallback)
{
    if (!hostApi || !hostApi->get_extension_setting || !extensionHandle) return fallback;
    const QByteArray name = key.toUtf8();
    const size_t required = hostApi->get_extension_setting(hostApi->host_context, extensionHandle, viewOf(name), nullptr, 0);
    if (required == 0) return fallback;
    QByteArray value(qsizetype(required), Qt::Uninitialized);
    hostApi->get_extension_setting(hostApi->host_context, extensionHandle, viewOf(name), value.data(), required);
    return QString::fromUtf8(value);
}

bool settingOn(const QString &key, bool fallback)
{
    return setting(key, fallback ? QStringLiteral("true") : QStringLiteral("false")) == QLatin1String("true");
}

QString todoFileName()
{
    const QString name = setting(QStringLiteral("file_name"), QStringLiteral("todo.txt")).trimmed();
    return name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) ? QStringLiteral("todo.txt") : name;
}

QString todoPath() { return projectRoot.isEmpty() ? QString{} : QDir(projectRoot).filePath(todoFileName()); }

QString readTodo()
{
    const QString path = todoPath();
    if (path.isEmpty()) return {};
    const QByteArray utf8 = path.toUtf8();
    return QString::fromUtf8(fetch([&](char *b, size_t c) {
        return hostApi->read_project_file(hostApi->host_context, viewOf(utf8), b, c);
    }));
}

bool writeTodo(const QString &text)
{
    const QString path = todoPath();
    if (path.isEmpty()) return false;
    const QByteArray p = path.toUtf8();
    const QByteArray t = text.toUtf8();
    return hostApi->write_project_file(hostApi->host_context, viewOf(p), viewOf(t)) != 0;
}

void updateStatus(int open)
{
    if (!hostApi->set_status_item) return;
    const QByteArray text = projectRoot.isEmpty() ? QByteArray() : QStringLiteral("TODO: %1").arg(open).toUtf8();
    const QByteArray tip = QStringLiteral("%1 open task(s) in %2. Click to open the list.").arg(open).arg(todoFileName()).toUtf8();
    hostApi->set_status_item(hostApi->host_context, extensionHandle, view("todo.count"), viewOf(text), viewOf(tip),
                             view("dev.nativestudio.todo.show"));
}

void refreshStatus()
{
    int open = 0;
    for (const TodoTxt::Task &task : TodoTxt::File(readTodo()).tasks()) open += task.done ? 0 : 1;
    updateStatus(open);
}

QString relativePath(const QString &path)
{
    if (projectRoot.isEmpty()) return path;
    const QString relative = QDir(projectRoot).relativeFilePath(path);
    return relative.startsWith(QLatin1String("..")) ? path : relative;
}

// TODO / FIXME / HACK comments of a document, as gutter marks.
void markComments(const QString &path, const QString &text)
{
    if (path.isEmpty()) return;
    const QByteArray utf8Path = path.toUtf8();
    const bool enabled = settingOn(QStringLiteral("mark_comments"), true);
    QList<NsEditorDecoration> marks;
    QList<QByteArray> tips;
    if (enabled && hostApi->set_editor_decorations) {
        static const QRegularExpression pattern(QStringLiteral("(?://|#|--|/\\*|;|<!--)\\s*(TODO|FIXME|HACK|XXX)\\b[:\\s]*(.*)"));
        int line = 0;
        for (const QString &content : text.split(QLatin1Char('\n'))) {
            ++line;
            const auto match = pattern.match(content);
            if (!match.hasMatch()) continue;
            tips.push_back(QStringLiteral("%1: %2").arg(match.captured(1), match.captured(2).trimmed()).toUtf8());
            NsEditorDecoration mark{};
            mark.struct_size = sizeof(mark);
            mark.kind = NS_DECORATION_GUTTER_BAR;
            mark.line = uint32_t(line);
            mark.color = match.captured(1) == QLatin1String("FIXME") ? 0xFFE5534Bu : 0xFFE0A526u;
            marks.push_back(mark);
            if (marks.size() >= 500) break;
        }
        for (qsizetype i = 0; i < marks.size(); ++i) marks[i].tooltip = viewOf(tips[i]);
    }
    if (marks.isEmpty() && !markedFiles.contains(path)) return;
    hostApi->set_editor_decorations(hostApi->host_context, extensionHandle, viewOf(utf8Path), marks.constData(), size_t(marks.size()));
    if (marks.isEmpty()) markedFiles.remove(path); else markedFiles.insert(path);
}

void onEvent(void *, const NsEventContext *context)
{
    if (!context) return;
    if (context->event_type == NS_EVENT_PROJECT_CHANGED) {
        if (context->struct_size >= offsetof(NsEventContext, project_root) + sizeof(context->project_root))
            projectRoot = QString::fromUtf8(context->project_root.data, qsizetype(context->project_root.size));
        markedFiles.clear();
        if (todoWidget) todoWidget->setProjectOpen(!projectRoot.isEmpty());
        refreshStatus();
        return;
    }
    if (context->event_type == NS_EVENT_DOCUMENT_CLOSED) return;
    const QString path = QString::fromUtf8(context->active_file_path.data, qsizetype(context->active_file_path.size));
    const QString text = QString::fromUtf8(context->document_text.data, qsizetype(context->document_text.size));
    if (QFileInfo(path).fileName() == todoFileName()) {
        refreshStatus();                                    // the list itself was edited or saved
        if (todoWidget) todoWidget->reload();
        return;
    }
    if (context->event_type == NS_EVENT_ACTIVE_DOCUMENT_CHANGED && text.isEmpty()) return;
    markComments(path, text);
}

void *createView(void *, void *nativeParent, NsStringView root)
{
    if (root.data && root.size) projectRoot = QString::fromUtf8(root.data, qsizetype(root.size));
    auto *widget = new TodoWidget(static_cast<QWidget *>(nativeParent));
    TodoWidget::Host host;
    host.read = [] { return readTodo(); };
    host.write = [](const QString &text) { return writeTodo(text); };
    host.reveal = [](const QString &path, int line) {
        const QByteArray utf8 = path.toUtf8();
        hostApi->reveal_file_line(hostApi->host_context, viewOf(utf8), uint32_t(line));
    };
    host.absolutePath = [](const QString &relative) {
        return QFileInfo(relative).isAbsolute() || projectRoot.isEmpty() ? relative : QDir(projectRoot).filePath(relative);
    };
    host.countChanged = [](int open) { updateStatus(open); };
    widget->setHost(host);
    widget->setProjectOpen(!projectRoot.isEmpty());
    todoWidget = widget;
    return widget;
}

void projectChanged(void *, void *, NsStringView root)
{
    projectRoot = QString::fromUtf8(root.data, qsizetype(root.size));
    if (todoWidget) todoWidget->setProjectOpen(!projectRoot.isEmpty());
    refreshStatus();
}

void showTodo(void *, const NsCommandContext *)
{
    hostApi->show_view(hostApi->host_context, view("todo.list"));
    if (todoWidget) todoWidget->reload();
}

// Adds a task that points at the line the cursor is on: "<text> ref:path/to/file.cpp:42".
void addForLine(void *, const NsCommandContext *)
{
    if (projectRoot.isEmpty()) {
        hostApi->show_message(hostApi->host_context, view("Open a project first."), 3000);
        return;
    }
    const QString path = QString::fromUtf8(fetch([](char *b, size_t c) { return hostApi->get_active_document_path(hostApi->host_context, b, c); }));
    uint32_t line = 0;
    uint32_t column = 0;
    if (path.isEmpty() || !hostApi->get_active_cursor(hostApi->host_context, &line, &column) || line == 0) {
        hostApi->show_message(hostApi->host_context, view("Place the cursor in a file first."), 3000);
        return;
    }
    const QString text = QString::fromUtf8(fetch([](char *b, size_t c) { return hostApi->get_active_document_text(hostApi->host_context, b, c); }));
    const QStringList lines = text.split(QLatin1Char('\n'));
    QString content = line <= uint32_t(lines.size()) ? lines.at(int(line) - 1).trimmed() : QString{};
    static const QRegularExpression comment(QStringLiteral("(?://|#|--|/\\*|;|<!--)\\s*(?:TODO|FIXME|HACK|XXX)\\b[:\\s]*(.*)"));
    const auto match = comment.match(content);
    if (match.hasMatch() && !match.captured(1).trimmed().isEmpty()) content = match.captured(1).trimmed();
    content = content.left(80).simplified();
    if (content.isEmpty()) content = QStringLiteral("Look at %1").arg(QFileInfo(path).fileName());
    const QString task = QStringLiteral("%1 ref:%2:%3").arg(content, relativePath(path)).arg(line);
    TodoTxt::File file(readTodo());
    file.add(task, {}, settingOn(QStringLiteral("add_date"), true) ? QDate::currentDate() : QDate());
    if (!writeTodo(file.text())) {
        hostApi->show_message(hostApi->host_context, view("Could not write the todo file."), 3000);
        return;
    }
    if (todoWidget) todoWidget->reload();
    refreshStatus();
    const QByteArray message = QStringLiteral("Added to %1").arg(todoFileName()).toUtf8();
    hostApi->show_message(hostApi->host_context, viewOf(message), 2500);
}

int32_t activate(void *, const NsHostApi *host, NsExtensionHandle extension)
{
    const size_t requiredSize = offsetof(NsHostApi, write_project_file) + sizeof(host->write_project_file);
    if (!host || host->abi_version != NS_EXTENSION_ABI_VERSION || host->struct_size < requiredSize
        || !host->register_command || !host->register_view || !host->show_view || !host->show_message
        || !host->get_active_document_path || !host->get_active_cursor || !host->get_active_document_text
        || !host->read_project_file || !host->reveal_file_line || !host->write_project_file
        || !host->register_settings_page || !host->get_extension_setting || !host->register_event_listener
        || !host->set_editor_decorations || !host->add_menu_action || !host->set_status_item) return -1;
    hostApi = host;
    extensionHandle = extension;
    const NsCommandSpec show{sizeof(NsCommandSpec), view("dev.nativestudio.todo.show"), view("Show Todo List"),
                             view("Todo"), view("Ctrl+Alt+T"), &showTodo, nullptr};
    const NsCommandSpec add{sizeof(NsCommandSpec), view("dev.nativestudio.todo.add_for_line"), view("Add Todo for This Line"),
                            view("Todo"), view("Ctrl+Alt+Shift+T"), &addForLine, nullptr};
    const NsViewSpec todoView{sizeof(NsViewSpec), view("todo.list"), view("TODO"), view("todoDock"),
                              NS_VIEW_LOCATION_RIGHT, &createView, &projectChanged, nullptr};
    const NsSettingSpec settings[]{
        {sizeof(NsSettingSpec), view("file_name"), view("Todo file"),
         view("Name of the todo.txt file in the project root."),
         NS_SETTING_TEXT, view("todo.txt"), 0, 0, nullptr, 0},
        {sizeof(NsSettingSpec), view("mark_comments"), view("Mark TODO comments"),
         view("Show a mark in the editor gutter next to TODO, FIXME, HACK and XXX comments."),
         NS_SETTING_BOOLEAN, view("true"), 0, 0, nullptr, 0},
        {sizeof(NsSettingSpec), view("add_date"), view("Add the date to new tasks"),
         view("Put today's date in front of tasks you add (the todo.txt creation date)."),
         NS_SETTING_BOOLEAN, view("true"), 0, 0, nullptr, 0}
    };
    const NsSettingsPageSpec page{sizeof(NsSettingsPageSpec), view("Todo"),
                                  view("Where tasks are kept and what is marked in the editor."),
                                  view("todo task list fixme comments todo.txt"), settings, 3};
    if (!host->register_settings_page(host->host_context, extension, &page)
        || !host->register_view(host->host_context, extension, &todoView)
        || !host->register_command(host->host_context, extension, &show)
        || !host->register_command(host->host_context, extension, &add)) return -1;
    host->add_menu_action(host->host_context, extension, view("Todo"), view("Show Todo List"), view("dev.nativestudio.todo.show"));
    host->add_menu_action(host->host_context, extension, view("Todo"), view("Add Todo for This Line"),
                          view("dev.nativestudio.todo.add_for_line"));
    if (host->add_toolbar_action)
        host->add_toolbar_action(host->host_context, extension, view("Todo"), view("Show the todo list"), view("dev.nativestudio.todo.show"));
    for (const uint32_t type : {NS_EVENT_DOCUMENT_OPENED, NS_EVENT_DOCUMENT_SAVED, NS_EVENT_ACTIVE_DOCUMENT_CHANGED,
                                NS_EVENT_DOCUMENT_CHANGED, NS_EVENT_PROJECT_CHANGED})
        host->register_event_listener(host->host_context, extension, type, &onEvent, nullptr);
    return 0;
}

void deactivate(void *)
{
    hostApi = nullptr;
    extensionHandle = nullptr;
}

const NsExtensionDescriptor descriptor{
    sizeof(NsExtensionDescriptor), NS_EXTENSION_ABI_VERSION,
    view("dev.nativestudio.todo"), view("Todo"), view("1.0.0"), nullptr, &activate, &deactivate
};
}

NS_EXTENSION_EXPORT const NsExtensionDescriptor *ns_extension_entry(void)
{
    return &descriptor;
}
