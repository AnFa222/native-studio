#pragma once

#include <stddef.h>
#include <stdint.h>

#define NS_EXTENSION_ABI_VERSION 1u
#define NS_EXTENSION_ENTRY_SYMBOL "ns_extension_entry"

#if defined(__cplusplus)
#define NS_EXTERN_C extern "C"
#else
#define NS_EXTERN_C
#endif

#if defined(_WIN32)
#define NS_EXTENSION_EXPORT NS_EXTERN_C __declspec(dllexport)
#else
#define NS_EXTENSION_EXPORT NS_EXTERN_C __attribute__((visibility("default")))
#endif

typedef struct NsStringView {
    const char *data;
    size_t size;
} NsStringView;

typedef void *NsExtensionHandle;

typedef enum NsLogLevel {
    NS_LOG_DEBUG = 0,
    NS_LOG_INFO = 1,
    NS_LOG_WARNING = 2,
    NS_LOG_ERROR = 3
} NsLogLevel;

typedef struct NsCommandContext {
    uint32_t struct_size;
    NsStringView active_file_path;
    NsStringView project_root;
    uint32_t document_modified;
} NsCommandContext;

typedef void (*NsCommandCallback)(void *user_data, const NsCommandContext *context);

#define NS_EVENT_DOCUMENT_WILL_SAVE 1u
/* Fired when a breakpoint is added or removed in an editor; active_file_path is that file. */
#define NS_EVENT_BREAKPOINTS_CHANGED 2u

/* Needs "editor.events". active_file_path is the file concerned; document_text its text (opened, saved,
 * changed). Changed fires about 400 ms after the last edit of the active document. */
#define NS_EVENT_DOCUMENT_OPENED 3u
#define NS_EVENT_DOCUMENT_SAVED 4u
#define NS_EVENT_DOCUMENT_CLOSED 5u
#define NS_EVENT_ACTIVE_DOCUMENT_CHANGED 6u
#define NS_EVENT_PROJECT_CHANGED 7u         /* project_root; empty when the project was closed */
#define NS_EVENT_DOCUMENT_CHANGED 8u

typedef struct NsEventContext {
    uint32_t struct_size;
    uint32_t event_type;
    NsStringView active_file_path;
    NsStringView document_text;
    NsStringView project_root;               /* added later: check struct_size before reading */
} NsEventContext;

typedef void (*NsEventCallback)(void *user_data, const NsEventContext *context);

typedef enum NsSettingType {
    NS_SETTING_BOOLEAN = 1,
    NS_SETTING_INTEGER = 2,
    NS_SETTING_TEXT = 3,
    NS_SETTING_CHOICE = 4
} NsSettingType;

typedef struct NsSettingChoice {
    uint32_t struct_size;
    NsStringView value;
    NsStringView label;
} NsSettingChoice;

typedef struct NsSettingSpec {
    uint32_t struct_size;
    NsStringView key;
    NsStringView label;
    NsStringView description;
    uint32_t type;
    NsStringView default_value;
    int64_t minimum;
    int64_t maximum;
    const NsSettingChoice *choices;
    size_t choice_count;
} NsSettingSpec;

typedef struct NsSettingsPageSpec {
    uint32_t struct_size;
    NsStringView title;
    NsStringView description;
    NsStringView keywords;
    const NsSettingSpec *settings;
    size_t setting_count;
} NsSettingsPageSpec;

typedef enum NsViewLocation {
    NS_VIEW_LOCATION_LEFT = 1,
    NS_VIEW_LOCATION_RIGHT = 2,
    NS_VIEW_LOCATION_BOTTOM = 3,
    NS_VIEW_LOCATION_EDITOR = 4   /* opens as a tab in the large editor area */
} NsViewLocation;

/*
 * Native view factories return a QWidget* as an opaque pointer. This optional API is intended
 * for extensions built against the same Qt major version and C++ runtime as Native Studio.
 * The host takes QObject ownership and destroys the view before unloading the extension.
 */
typedef void *(*NsCreateViewCallback)(void *user_data, void *native_parent,
                                      NsStringView project_root);
typedef void (*NsViewProjectChangedCallback)(void *user_data, void *native_view,
                                             NsStringView project_root);

typedef struct NsViewSpec {
    uint32_t struct_size;
    NsStringView id;
    NsStringView title;
    NsStringView dock_object_name;
    uint32_t default_location;
    NsCreateViewCallback create;
    NsViewProjectChangedCallback project_changed;
    void *user_data;
} NsViewSpec;

typedef enum NsFileDecorationKind {
    NS_FILE_DECORATION_MODIFIED = 1,
    NS_FILE_DECORATION_ADDED = 2,
    NS_FILE_DECORATION_DELETED = 3,
    NS_FILE_DECORATION_UNTRACKED = 4,
    NS_FILE_DECORATION_CONFLICT = 5
} NsFileDecorationKind;

typedef struct NsFileDecoration {
    uint32_t struct_size;
    NsStringView path;
    NsStringView label;
    uint32_t kind;
} NsFileDecoration;

/* Marks on an editor, set per file with set_editor_decorations ("editor.decorate"). Lines and columns are
 * 1-based. color is 0xAARRGGBB. */
typedef enum NsEditorDecorationKind {
    NS_DECORATION_GUTTER_BAR = 1,      /* coloured bar at the left of the line number */
    NS_DECORATION_LINE_BACKGROUND = 2, /* tint over the whole line (use a low alpha) */
    NS_DECORATION_INLINE_TEXT = 3,     /* dim text after the end of the line; `text` */
    NS_DECORATION_UNDERLINE = 4        /* wavy line from (line, column) to (end_line, end_column); `tooltip` on hover */
} NsEditorDecorationKind;

typedef struct NsEditorDecoration {
    uint32_t struct_size;
    uint32_t kind;
    uint32_t line;
    uint32_t column;
    uint32_t end_line;                 /* 0 = same line */
    uint32_t end_column;               /* exclusive; 0 = end of line */
    uint32_t color;
    NsStringView text;
    NsStringView tooltip;
} NsEditorDecoration;

/* Language-style features an extension can provide ("editor.providers"). The callback writes its answer
 * into buffer (when large enough) and returns the byte size needed; 0 = no answer.
 *   COMPLETION: items separated by '\n'.      HOVER: plain text.
 *   DEFINITION: "path<TAB>line<TAB>column" (1-based).                                                */
#define NS_PROVIDER_COMPLETION 1u
#define NS_PROVIDER_HOVER 2u
#define NS_PROVIDER_DEFINITION 3u

typedef struct NsProviderRequest {
    uint32_t struct_size;
    NsStringView path;
    NsStringView document_text;
    uint32_t line;                     /* 1-based cursor / hover position */
    uint32_t column;
    NsStringView word;                 /* identifier under that position (or being typed) */
} NsProviderRequest;

typedef size_t (*NsProviderCallback)(void *user_data, const NsProviderRequest *request,
                                     char *buffer, size_t capacity);

typedef struct NsCommandSpec {
    uint32_t struct_size;
    NsStringView id;
    NsStringView title;
    NsStringView category;
    NsStringView default_shortcut;
    NsCommandCallback callback;
    void *user_data;
} NsCommandSpec;

typedef struct NsHostApi {
    uint32_t struct_size;
    uint32_t abi_version;
    void *host_context;

    int32_t (*register_command)(void *host_context, NsExtensionHandle extension,
                                const NsCommandSpec *command);
    void (*show_message)(void *host_context, NsStringView message, uint32_t timeout_ms);
    void (*log)(void *host_context, NsLogLevel level, NsStringView message);
    int32_t (*open_file)(void *host_context, NsStringView path);
    int32_t (*insert_text)(void *host_context, NsStringView text);
    int32_t (*replace_document_text)(void *host_context, NsStringView text);
    int32_t (*run_process)(void *host_context, NsStringView program,
                           const NsStringView *arguments, size_t argument_count,
                           NsStringView working_directory);
    int32_t (*register_event_listener)(void *host_context, NsExtensionHandle extension,
                                       uint32_t event_type, NsEventCallback callback,
                                       void *user_data);
    size_t (*get_active_document_text)(void *host_context, char *buffer, size_t capacity);
    int32_t (*register_settings_page)(void *host_context, NsExtensionHandle extension,
                                      const NsSettingsPageSpec *page);
    size_t (*get_extension_setting)(void *host_context, NsExtensionHandle extension,
                                    NsStringView key, char *buffer, size_t capacity);
    int32_t (*show_view)(void *host_context, NsStringView view_id);
    int32_t (*register_view)(void *host_context, NsExtensionHandle extension,
                             const NsViewSpec *view);
    int32_t (*set_file_decorations)(void *host_context, NsExtensionHandle extension,
                                    const NsFileDecoration *decorations,
                                    size_t decoration_count);
    size_t (*get_active_document_path)(void *host_context, char *buffer, size_t capacity);
    int32_t (*reveal_file_line)(void *host_context, NsStringView path, uint32_t line);
    /* Requires the "editor.debug" permission. Lines are 1-based. */
    size_t (*get_breakpoints)(void *host_context, NsStringView path, uint32_t *lines,
                              size_t capacity);
    int32_t (*set_breakpoint)(void *host_context, NsStringView path, uint32_t line,
                              uint32_t enabled);
    /* Marks the line a paused debugger is stopped on. line == 0 clears the marker. */
    int32_t (*set_execution_line)(void *host_context, NsStringView path, uint32_t line);
    /* Requires "editor.read". 1-based cursor of the active editor; returns 0 when there is none. */
    int32_t (*get_active_cursor)(void *host_context, uint32_t *line, uint32_t *column);
    /*
     * Requires "editor.read". Symbols the language plugins report for a file (empty path = the
     * active editor), as a UTF-8 JSON array of
     *   {"name", "kind", "line", "column", "endLine", "depth"}   (lines 1-based, endLine inclusive).
     * Returns the byte size needed; the buffer is only written when it is large enough.
     */
    size_t (*get_document_symbols)(void *host_context, NsStringView path, char *buffer,
                                   size_t capacity);
    /* Requires "filesystem.read". JSON array of absolute paths of the project's source files
     * (those a language plugin supports; build and dependency folders are skipped). */
    size_t (*list_project_files)(void *host_context, char *buffer, size_t capacity);
    /* Requires "filesystem.read". Text of a project file (the editor's unsaved text if it is open).
     * Files outside the project are refused. Returns the byte size needed, 0 on failure. */
    size_t (*read_project_file)(void *host_context, NsStringView path, char *buffer,
                                size_t capacity);

    /* ---- added in Native Studio 0.26: check struct_size before using these ---- */

    /* "editor.decorate": replaces everything this extension marked in `path` (count 0 clears). */
    int32_t (*set_editor_decorations)(void *host_context, NsExtensionHandle extension, NsStringView path,
                                      const NsEditorDecoration *decorations, size_t count);
    /* "ui.menus": adds an item to a top-level menu by title (created when missing) that runs one of this
     * extension's own commands. */
    int32_t (*add_menu_action)(void *host_context, NsExtensionHandle extension, NsStringView menu,
                               NsStringView title, NsStringView command_id);
    /* Reserved: formerly add_toolbar_action, removed (there is no extension tool bar). Always NULL; the slot
     * stays so extensions built for 0.26.0 keep finding the later functions where they expect them. */
    void *reserved_toolbar;
    /* "ui.statusbar": a clickable item in the status bar; empty text removes it. command_id may be empty. */
    int32_t (*set_status_item)(void *host_context, NsExtensionHandle extension, NsStringView id,
                               NsStringView text, NsStringView tooltip, NsStringView command_id);
    /* "filesystem.write": writes a file inside the open project (folders are created). An open, unmodified
     * editor shows the new text. Paths outside the project are refused. */
    int32_t (*write_project_file)(void *host_context, NsStringView path, NsStringView text);
    /* "editor.providers" (also lets the extension see document text): one provider per kind. */
    int32_t (*register_provider)(void *host_context, NsExtensionHandle extension, uint32_t kind,
                                 NsProviderCallback callback, void *user_data);
    /* "terminal.write": types a line into the terminal and runs it. */
    int32_t (*terminal_send)(void *host_context, NsStringView line);
    /* "terminal.read": the terminal's recent output (last ~64 KB). Returns the byte size needed. */
    size_t (*terminal_read)(void *host_context, char *buffer, size_t capacity);

    /* ---- added in Native Studio 0.28 ---- */

    /* "ui.editoractions": adds a button to the end of the editor tab bar (the strip with the open files,
     * at its right edge, as in VS Code) that runs one of this extension's commands. `title` is the button
     * text (keep it to a symbol or a short word); the button is shown for every editor group. */
    int32_t (*add_editor_action)(void *host_context, NsExtensionHandle extension, NsStringView title,
                                 NsStringView tooltip, NsStringView command_id);
} NsHostApi;

typedef int32_t (*NsActivateCallback)(void *extension_context, const NsHostApi *host,
                                      NsExtensionHandle extension);
typedef void (*NsDeactivateCallback)(void *extension_context);

typedef struct NsExtensionDescriptor {
    uint32_t struct_size;
    uint32_t abi_version;
    NsStringView id;
    NsStringView name;
    NsStringView version;
    void *extension_context;
    NsActivateCallback activate;
    NsDeactivateCallback deactivate;
} NsExtensionDescriptor;

typedef const NsExtensionDescriptor *(*NsExtensionEntryFunction)(void);

