#include "cppdebuggerwidget.h"
#include "extension_api.h"

#include <QByteArray>
#include <QFileInfo>
#include <QPointer>

#include <cstddef>

namespace {
template <size_t Size>
constexpr NsStringView view(const char (&text)[Size]) { return {text, Size - 1}; }

const NsHostApi *hostApi = nullptr;
NsExtensionHandle extensionHandle = nullptr;
QPointer<CppDebuggerWidget> activeView;
QString selectedFile;

QString activeDocumentPath()
{
    if (!hostApi || !hostApi->get_active_document_path) return {};
    const size_t required = hostApi->get_active_document_path(hostApi->host_context, nullptr, 0);
    if (required == 0) return {};
    QByteArray path(qsizetype(required), Qt::Uninitialized);
    hostApi->get_active_document_path(hostApi->host_context, path.data(), required);
    return QString::fromUtf8(path);
}

QString gdbSetting()
{
    if (!hostApi || !hostApi->get_extension_setting) return {};
    const NsStringView key = view("gdb_path");
    const size_t required = hostApi->get_extension_setting(hostApi->host_context, extensionHandle, key, nullptr, 0);
    if (required == 0) return {};
    QByteArray value(qsizetype(required), Qt::Uninitialized);
    hostApi->get_extension_setting(hostApi->host_context, extensionHandle, key, value.data(), required);
    return QString::fromUtf8(value);
}

void revealLocation(const QString &path, int line)
{
    if (!hostApi || !hostApi->reveal_file_line || path.isEmpty() || line < 1) return;
    const QByteArray encoded = path.toUtf8();
    hostApi->reveal_file_line(hostApi->host_context, {encoded.constData(), size_t(encoded.size())}, uint32_t(line));
}

bool hostHasBreakpointApi()
{
    if (!hostApi) return false;
    const size_t required = offsetof(NsHostApi, set_execution_line) + sizeof(hostApi->set_execution_line);
    return hostApi->struct_size >= required && hostApi->get_breakpoints && hostApi->set_execution_line;
}

QList<int> hostBreakpoints(const QString &path)
{
    const QByteArray encoded = path.toUtf8();
    const NsStringView pathView{encoded.constData(), size_t(encoded.size())};
    const size_t count = hostApi->get_breakpoints(hostApi->host_context, pathView, nullptr, 0);
    QList<int> lines;
    if (count == 0) return lines;
    QList<uint32_t> buffer(qsizetype(count), 0);
    const size_t filled = hostApi->get_breakpoints(hostApi->host_context, pathView, buffer.data(), count);
    for (size_t index = 0; index < qMin(count, filled); ++index) lines.push_back(int(buffer.at(qsizetype(index))));
    return lines;
}

void hostSetExecutionLine(const QString &path, int line)
{
    const QByteArray encoded = path.toUtf8();
    hostApi->set_execution_line(hostApi->host_context, {encoded.constData(), size_t(encoded.size())}, uint32_t(line));
}

void breakpointsChanged(void *, const NsEventContext *)
{
    if (activeView) activeView->refreshBreakpoints();
}

void *createDebuggerView(void *, void *nativeParent, NsStringView)
{
    auto *widget = new CppDebuggerWidget(static_cast<QWidget *>(nativeParent));
    activeView = widget;
    widget->setPathProvider(&activeDocumentPath);
    widget->setGdbPathProvider(&gdbSetting);
    widget->setLocationRevealer(&revealLocation);
    if (hostHasBreakpointApi()) widget->setBreakpointBackend(&hostBreakpoints, &hostSetExecutionLine);
    if (!selectedFile.isEmpty()) widget->setSourcePath(selectedFile);
    return widget;
}

void projectChanged(void *, void *, NsStringView) {}

bool isDebuggable(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return QFileInfo(path).isFile() && (suffix == QStringLiteral("c") || suffix == QStringLiteral("cc")
        || suffix == QStringLiteral("cpp") || suffix == QStringLiteral("cxx") || suffix == QStringLiteral("c++"));
}

void debugCurrentFile(void *, const NsCommandContext *context)
{
    selectedFile.clear();
    if (context && context->active_file_path.data && context->active_file_path.size > 0)
        selectedFile = QString::fromUtf8(context->active_file_path.data, qsizetype(context->active_file_path.size));
    if (!isDebuggable(selectedFile)) {
        hostApi->show_message(hostApi->host_context, view("Open and save a C or C++ file before debugging."), 3500);
        return;
    }
    if (!hostApi->show_view(hostApi->host_context, view("cpp.debugger"))) return;
    if (activeView) {
        activeView->setSourcePath(selectedFile);
        activeView->startDebugging();
    }
}

int32_t activate(void *, const NsHostApi *host, NsExtensionHandle extension)
{
    const size_t requiredSize = offsetof(NsHostApi, reveal_file_line) + sizeof(host->reveal_file_line);
    if (!host || host->abi_version != NS_EXTENSION_ABI_VERSION || host->struct_size < requiredSize
        || !host->register_command || !host->register_view || !host->show_view
        || !host->get_active_document_path || !host->reveal_file_line) return -1;
    hostApi = host;
    extensionHandle = extension;
    const NsSettingSpec settings[]{
        {sizeof(NsSettingSpec), view("gdb_path"), view("GDB executable"),
         view("Executable name or absolute path of gdb. Left as 'gdb', it is also looked up next to the C++ compiler."),
         NS_SETTING_TEXT, view("gdb"), 0, 0, nullptr, 0}
    };
    const NsSettingsPageSpec settingsPage{
        sizeof(NsSettingsPageSpec), view("C++ Debugger"),
        view("Configure GDB for debugging C and C++ files."),
        view("gdb debugger c++ cpp breakpoints"), settings, 1
    };
    const NsCommandSpec command{
        sizeof(NsCommandSpec), view("dev.nativestudio.cpp_debugger.debug"),
        view("Debug Current C++ File"), view("C++"), view("Ctrl+Shift+F5"), &debugCurrentFile, nullptr
    };
    const NsViewSpec debuggerView{
        sizeof(NsViewSpec), view("cpp.debugger"), view("C++ DEBUGGER"),
        view("cppDebuggerDock"), NS_VIEW_LOCATION_RIGHT, &createDebuggerView, &projectChanged, nullptr
    };
    if (hostHasBreakpointApi() && host->register_event_listener)
        host->register_event_listener(host->host_context, extension, NS_EVENT_BREAKPOINTS_CHANGED,
                                      &breakpointsChanged, nullptr);
    if (host->register_settings_page
        && !host->register_settings_page(host->host_context, extension, &settingsPage)) return -1;
    return host->register_view(host->host_context, extension, &debuggerView)
        && host->register_command(host->host_context, extension, &command) ? 0 : -1;
}

void deactivate(void *)
{
    activeView.clear();
    hostApi = nullptr;
}

const NsExtensionDescriptor descriptor{
    sizeof(NsExtensionDescriptor), NS_EXTENSION_ABI_VERSION,
    view("dev.nativestudio.cpp_debugger"), view("C++ Debugger (GDB)"),
    view("1.0.0"), nullptr, &activate, &deactivate
};
}

NS_EXTENSION_EXPORT const NsExtensionDescriptor *ns_extension_entry(void)
{
    return &descriptor;
}
