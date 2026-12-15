#include "extension_api.h"
#include "markdownpreviewwidget.h"

#include <QByteArray>
#include <QFileInfo>

#include <cstddef>

namespace {
template <size_t Size>
constexpr NsStringView view(const char (&text)[Size]) { return {text, Size - 1}; }

const NsHostApi *hostApi = nullptr;

QString activeDocumentPath()
{
    if (!hostApi || !hostApi->get_active_document_path) return {};
    const size_t required = hostApi->get_active_document_path(hostApi->host_context, nullptr, 0);
    if (required == 0) return {};
    QByteArray path(qsizetype(required), Qt::Uninitialized);
    hostApi->get_active_document_path(hostApi->host_context, path.data(), required);
    return QString::fromUtf8(path);
}

QString activeDocumentText()
{
    if (!hostApi || !hostApi->get_active_document_text) return {};
    const size_t required = hostApi->get_active_document_text(hostApi->host_context, nullptr, 0);
    if (required == 0) return {};
    QByteArray text(qsizetype(required), Qt::Uninitialized);
    hostApi->get_active_document_text(hostApi->host_context, text.data(), required);
    return QString::fromUtf8(text);
}

void *createPreview(void *, void *nativeParent, NsStringView)
{
    auto *widget = new MarkdownPreviewWidget(static_cast<QWidget *>(nativeParent));
    widget->setProviders(&activeDocumentText, &activeDocumentPath);
    return widget;
}

void projectChanged(void *, void *, NsStringView) {}

void openPreview(void *, const NsCommandContext *)
{
    const QString suffix = QFileInfo(activeDocumentPath()).suffix().toLower();
    if (suffix != QStringLiteral("md") && suffix != QStringLiteral("markdown")
        && suffix != QStringLiteral("mdown") && suffix != QStringLiteral("mkd"))
        hostApi->show_message(hostApi->host_context,
            view("Open a Markdown file to see it in the preview."), 3000);
    hostApi->show_view(hostApi->host_context, view("markdown.preview"));
}

int32_t activate(void *, const NsHostApi *host, NsExtensionHandle extension)
{
    const size_t requiredSize = offsetof(NsHostApi, get_active_document_path)
        + sizeof(host->get_active_document_path);
    if (!host || host->abi_version != NS_EXTENSION_ABI_VERSION || host->struct_size < requiredSize
        || !host->register_command || !host->register_view || !host->show_view
        || !host->get_active_document_text || !host->get_active_document_path) return -1;
    hostApi = host;
    const NsCommandSpec command{
        sizeof(NsCommandSpec), view("dev.nativestudio.markdown_preview.open"),
        view("Open Markdown Preview"), view("Markdown"), view("Ctrl+Shift+V"),
        &openPreview, nullptr
    };
    const NsViewSpec previewView{
        sizeof(NsViewSpec), view("markdown.preview"), view("MARKDOWN PREVIEW"),
        view("markdownPreviewDock"), NS_VIEW_LOCATION_RIGHT,
        &createPreview, &projectChanged, nullptr
    };
    return host->register_view(host->host_context, extension, &previewView)
        && host->register_command(host->host_context, extension, &command) ? 0 : -1;
}

void deactivate(void *)
{
    hostApi = nullptr;
}

const NsExtensionDescriptor descriptor{
    sizeof(NsExtensionDescriptor), NS_EXTENSION_ABI_VERSION,
    view("dev.nativestudio.markdown_preview"), view("Markdown Preview"),
    view("1.0.0"), nullptr, &activate, &deactivate
};
}

NS_EXTENSION_EXPORT const NsExtensionDescriptor *ns_extension_entry(void)
{
    return &descriptor;
}
