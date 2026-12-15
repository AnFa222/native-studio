#include "extension_api.h"
#include "dependencygraphwidget.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>

#include <cstddef>

namespace {
template <size_t Size>
constexpr NsStringView view(const char (&text)[Size]) { return {text, Size - 1}; }
NsStringView viewOf(const QByteArray &bytes) { return {bytes.constData(), static_cast<size_t>(bytes.size())}; }

const NsHostApi *hostApi = nullptr;
NsExtensionHandle extensionHandle = nullptr;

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
QPointer<DependencyGraphWidget> graphWidget;

QByteArray fetch(const std::function<size_t(char *, size_t)> &call)
{
    const size_t required = call(nullptr, 0);
    if (required == 0) return {};
    QByteArray data(qsizetype(required), Qt::Uninitialized);
    if (call(data.data(), required) != required) return {};
    return data;
}

DependencyGraphWidget::Host makeHost()
{
    DependencyGraphWidget::Host host;
    host.projectFiles = [] {
        const QByteArray json = fetch([](char *b, size_t c) { return hostApi->list_project_files(hostApi->host_context, b, c); });
        QStringList files;
        for (const auto &value : QJsonDocument::fromJson(json).array()) files.push_back(value.toString());
        return files;
    };
    host.readFile = [](const QString &path) {
        const QByteArray utf8 = path.toUtf8();
        return QString::fromUtf8(fetch([&](char *b, size_t c) {
            return hostApi->read_project_file(hostApi->host_context, viewOf(utf8), b, c);
        }));
    };
    host.symbolsJson = [](const QString &path) {
        const QByteArray utf8 = path.toUtf8();
        return fetch([&](char *b, size_t c) {
            return hostApi->get_document_symbols(hostApi->host_context, viewOf(utf8), b, c);
        });
    };
    host.activePath = [] {
        return QString::fromUtf8(fetch([](char *b, size_t c) { return hostApi->get_active_document_path(hostApi->host_context, b, c); }));
    };
    host.cursor = [](int *line, int *column) {
        uint32_t l = 0;
        uint32_t c = 0;
        if (!hostApi->get_active_cursor(hostApi->host_context, &l, &c)) return false;
        *line = int(l);
        *column = int(c);
        return true;
    };
    host.reveal = [](const QString &path, int line) {
        const QByteArray utf8 = path.toUtf8();
        hostApi->reveal_file_line(hostApi->host_context, viewOf(utf8), uint32_t(line));
    };
    host.setting = [](const QString &key, const QString &fallback) { return setting(key, fallback); };
    host.message = [](const QString &text) {
        const QByteArray utf8 = text.toUtf8();
        hostApi->show_message(hostApi->host_context, viewOf(utf8), 3500);
    };
    return host;
}

void *createView(void *, void *nativeParent, NsStringView)
{
    auto *widget = new DependencyGraphWidget(static_cast<QWidget *>(nativeParent));
    widget->setHost(makeHost());
    graphWidget = widget;
    return widget;
}

void projectChanged(void *, void *, NsStringView) {}

void showGraph(void *, const NsCommandContext *)
{
    hostApi->show_view(hostApi->host_context, view("dependency.graph"));
    if (graphWidget) graphWidget->focusOnCursor();
}

int32_t activate(void *, const NsHostApi *host, NsExtensionHandle extension)
{
    extensionHandle = extension;
    const size_t requiredSize = offsetof(NsHostApi, read_project_file) + sizeof(host->read_project_file);
    if (!host || host->abi_version != NS_EXTENSION_ABI_VERSION || host->struct_size < requiredSize
        || !host->register_command || !host->register_view || !host->show_view || !host->show_message
        || !host->get_active_document_path || !host->get_active_cursor || !host->get_document_symbols
        || !host->list_project_files || !host->read_project_file || !host->reveal_file_line
        || !host->register_settings_page || !host->get_extension_setting) return -1;
    hostApi = host;
    const NsCommandSpec command{
        sizeof(NsCommandSpec), view("dev.nativestudio.dependency_graph.show"),
        view("Show Dependency Graph"), view("Navigate"), view("Ctrl+Alt+G"), &showGraph, nullptr
    };
    const NsViewSpec graphView{
        sizeof(NsViewSpec), view("dependency.graph"), view("DEPENDENCY GRAPH"),
        view("dependencyGraphDock"), NS_VIEW_LOCATION_EDITOR, &createView, &projectChanged, nullptr
    };
    // Off by default. Deeper graphs can freeze the window and use a lot of memory on big projects.
    const NsSettingSpec settings[]{
        {sizeof(NsSettingSpec), view("unsafe_deep_graphs"), view("\xE2\x9A\xA0 Allow deeper graphs (unsafe)"),
         view("UNSAFE: lifts the depth limit of 6 and the 120-node limit. Large depths on big projects can make "
              "Native Studio slow or unresponsive and use a lot of memory. Takes effect the next time a graph is shown."),
         NS_SETTING_BOOLEAN, view("false"), 0, 0, nullptr, 0},
        {sizeof(NsSettingSpec), view("unsafe_max_depth"), view("\xE2\x9A\xA0 Maximum depth (unsafe mode)"),
         view("Highest depth offered while unsafe mode is on (7 to 50). Only used when the setting above is enabled."),
         NS_SETTING_INTEGER, view("12"), 7, 50, nullptr, 0},
        {sizeof(NsSettingSpec), view("unsafe_max_nodes"), view("\xE2\x9A\xA0 Maximum nodes drawn (unsafe mode)"),
         view("Most symbols drawn in one graph while unsafe mode is on (121 to 5000). Only used when unsafe mode is enabled."),
         NS_SETTING_INTEGER, view("600"), 121, 5000, nullptr, 0},
        {sizeof(NsSettingSpec), view("imports_only"), view("Imports only"),
         view("Start with \"Imports only\" on: a symbol can only use symbols in its own file or in files it "
              "imports or includes. Turn off to link across any file in the project (more links, more false ones)."),
         NS_SETTING_BOOLEAN, view("true"), 0, 0, nullptr, 0}
    };
    const NsSettingsPageSpec settingsPage{
        sizeof(NsSettingsPageSpec), view("Dependency Graph"),
        view("Limits for the Dependency Graph view."),
        view("dependency graph depth nodes unsafe limit imports"), settings, 4
    };
    if (!host->register_settings_page(host->host_context, extension, &settingsPage)) return -1;
    return host->register_view(host->host_context, extension, &graphView)
        && host->register_command(host->host_context, extension, &command) ? 0 : -1;
}

void deactivate(void *)
{
    hostApi = nullptr;
    extensionHandle = nullptr;
}

const NsExtensionDescriptor descriptor{
    sizeof(NsExtensionDescriptor), NS_EXTENSION_ABI_VERSION,
    view("dev.nativestudio.dependency_graph"), view("Dependency Graph"),
    view("1.0.6"), nullptr, &activate, &deactivate
};
}

NS_EXTENSION_EXPORT const NsExtensionDescriptor *ns_extension_entry(void)
{
    return &descriptor;
}
