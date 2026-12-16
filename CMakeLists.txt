cmake_minimum_required(VERSION 3.24)
if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()

project(NativeStudio VERSION 0.28.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)

qt_standard_project_setup()

add_library(nativeide_core STATIC
    src/codeeditor.cpp
    src/codeeditor.h
    src/extension_api.h
    src/extensiondecoration.h
    src/extensionmanager.cpp
    src/extensionmanager.h
    src/extensionmanagerdialog.cpp
    src/extensionmanagerdialog.h
    src/extensionstoredialog.cpp
    src/extensionstoredialog.h
    src/keybindingsdialog.cpp
    src/keybindingsdialog.h
    src/languagemanager.cpp
    src/languagemanager.h
    src/languageplugin.h
    src/mainwindow.cpp
    src/mainwindow.h
    src/pluginmanagerdialog.cpp
    src/pluginmanagerdialog.h
    src/projectexplorer.cpp
    src/projectexplorer.h
    src/projectsearchwidget.cpp
    src/projectsearchwidget.h
    src/quickopendialog.cpp
    src/releasecatalog.cpp
    src/releasecatalog.h
    src/quickopendialog.h
    src/settingsdialog.cpp
    src/settingsdialog.h
    src/apprestart.cpp
    src/apprestart.h
    src/terminalwidget.cpp
    src/projecttasks.cpp
    src/gitlineinfo.cpp
    src/gitlineinfo.h
    src/linediff.cpp
    src/linediff.h
    src/symbolranges.cpp
    src/symbolranges.h
    src/settingsbackup.cpp
    src/settingsbackup.h
    src/updatechecker.cpp
    src/updatechecker.h
    src/quickfixes.cpp
    src/quickfixes.h
    src/projecttasks.h
    src/textreplace.cpp
    src/textreplace.h
    src/terminalwidget.h
)

target_link_libraries(nativeide_core PUBLIC Qt6::Widgets Qt6::Network)
target_include_directories(nativeide_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(nativeide_core PRIVATE NATIVE_STUDIO_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(nativeide_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(nativeide_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

qt_add_executable(NativeStudio WIN32
    src/main.cpp
)
target_link_libraries(NativeStudio PRIVATE nativeide_core)

set_target_properties(NativeStudio PROPERTIES
    OUTPUT_NAME "Native Studio"
)

set(BUNDLED_EXTENSION_BUILD_DIR "${CMAKE_BINARY_DIR}/extensions/bundled")
set(STORE_EXTENSION_BUILD_DIR "${CMAKE_BINARY_DIR}/extensions/store")
file(MAKE_DIRECTORY "${BUNDLED_EXTENSION_BUILD_DIR}")
file(MAKE_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}")
file(REMOVE "${STORE_EXTENSION_BUILD_DIR}/native_python_variable_explorer.dll"
            "${STORE_EXTENSION_BUILD_DIR}/native_python_variable_explorer.so"
            "${STORE_EXTENSION_BUILD_DIR}/native_python_variable_explorer.dylib"
            "${STORE_EXTENSION_BUILD_DIR}/native_python_variable_explorer.json")
# Remove obsolete built-in artifacts when reconfiguring an existing build tree.
file(REMOVE "${BUNDLED_EXTENSION_BUILD_DIR}/native_hello.dll"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_hello.so"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_hello.dylib"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_hello.json"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_python_variable_explorer.dll"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_python_variable_explorer.so"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_python_variable_explorer.dylib"
            "${BUNDLED_EXTENSION_BUILD_DIR}/native_python_variable_explorer.json")

add_library(native_code_tidy_extension MODULE
    extensions/code_tidy/code_tidy_extension.cpp
    src/extension_api.h
)
target_include_directories(native_code_tidy_extension PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(native_code_tidy_extension PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_code_tidy"
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLED_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${BUNDLED_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${BUNDLED_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${BUNDLED_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/code_tidy/extension.json
               "${BUNDLED_EXTENSION_BUILD_DIR}/native_code_tidy.json" COPYONLY)

add_library(native_git_extension MODULE
    extensions/git/git_extension.cpp
    src/gitwidget.cpp
    src/gitwidget.h
    src/extension_api.h
)
target_include_directories(native_git_extension PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(native_git_extension PRIVATE Qt6::Widgets)
set_target_properties(native_git_extension PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_git"
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLED_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${BUNDLED_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${BUNDLED_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${BUNDLED_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/git/extension.json
               "${BUNDLED_EXTENSION_BUILD_DIR}/native_git.json" COPYONLY)

add_library(native_python_debugger MODULE
    extensions/python_variable_explorer/python_variable_explorer.cpp
    extensions/python_variable_explorer/variableexplorerwidget.cpp
    extensions/python_variable_explorer/variableexplorerwidget.h
    src/extension_api.h
)
target_include_directories(native_python_debugger PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(native_python_debugger PRIVATE Qt6::Widgets)
set_target_properties(native_python_debugger PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_python_debugger"
    LIBRARY_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/python_variable_explorer/extension.json
               "${STORE_EXTENSION_BUILD_DIR}/native_python_debugger.json" COPYONLY)

add_library(native_markdown_preview MODULE
    extensions/markdown_preview/markdown_preview.cpp
    extensions/markdown_preview/markdownpreviewwidget.cpp
    extensions/markdown_preview/markdownpreviewwidget.h
    src/extension_api.h
)
target_include_directories(native_markdown_preview PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(native_markdown_preview PRIVATE Qt6::Widgets)
set_target_properties(native_markdown_preview PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_markdown_preview"
    LIBRARY_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/markdown_preview/extension.json
               "${STORE_EXTENSION_BUILD_DIR}/native_markdown_preview.json" COPYONLY)

add_library(native_dependency_graph MODULE
    extensions/dependency_graph/dependency_graph.cpp
    extensions/dependency_graph/dependencyanalyzer.cpp
    extensions/dependency_graph/dependencyanalyzer.h
    extensions/dependency_graph/dependencygraphwidget.cpp
    extensions/dependency_graph/dependencygraphwidget.h
    src/extension_api.h
)
target_include_directories(native_dependency_graph PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(native_dependency_graph PRIVATE Qt6::Widgets)
set_target_properties(native_dependency_graph PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_dependency_graph"
    LIBRARY_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/dependency_graph/extension.json
               "${STORE_EXTENSION_BUILD_DIR}/native_dependency_graph.json" COPYONLY)

add_library(native_todo MODULE
    extensions/todo/todo.cpp
    extensions/todo/todotxt.cpp
    extensions/todo/todotxt.h
    extensions/todo/todowidget.cpp
    extensions/todo/todowidget.h
    src/extension_api.h
)
target_include_directories(native_todo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(native_todo PRIVATE Qt6::Widgets)
set_target_properties(native_todo PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_todo"
    LIBRARY_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/todo/extension.json
               "${STORE_EXTENSION_BUILD_DIR}/native_todo.json" COPYONLY)

add_library(native_cpp_debugger MODULE
    extensions/cpp_debugger/cpp_debugger.cpp
    extensions/cpp_debugger/cppdebuggerwidget.cpp
    extensions/cpp_debugger/cppdebuggerwidget.h
    extensions/cpp_debugger/gdbmi.cpp
    extensions/cpp_debugger/gdbmi.h
    src/extension_api.h
)
target_include_directories(native_cpp_debugger PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/extensions/cpp_debugger"
)
target_link_libraries(native_cpp_debugger PRIVATE Qt6::Widgets)
set_target_properties(native_cpp_debugger PROPERTIES
    PREFIX ""
    OUTPUT_NAME "native_cpp_debugger"
    LIBRARY_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${STORE_EXTENSION_BUILD_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${STORE_EXTENSION_BUILD_DIR}"
)
configure_file(extensions/cpp_debugger/extension.json
               "${STORE_EXTENSION_BUILD_DIR}/native_cpp_debugger.json" COPYONLY)

foreach(extension_target IN ITEMS native_code_tidy_extension native_git_extension
                                  native_python_debugger native_markdown_preview native_cpp_debugger
                     native_dependency_graph native_todo)
    if(MSVC)
        target_compile_options(${extension_target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${extension_target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

qt_add_plugin(language_cpp MODULE
    CLASS_NAME CppLanguagePlugin
    plugins/cpp/cpplanguageplugin.cpp
    plugins/cpp/cpplanguageplugin.h
    plugins/cpp/cppplugin.json
    src/cpphighlighter.cpp
    src/cpphighlighter.h
    src/languageplugin.h
)
target_include_directories(language_cpp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(language_cpp PRIVATE Qt6::Widgets)
set_target_properties(language_cpp PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
)

qt_add_plugin(language_python MODULE
    CLASS_NAME PythonLanguagePlugin
    plugins/python/pythonlanguageplugin.cpp
    plugins/python/pythonlanguageplugin.h
    plugins/python/pythonhighlighter.cpp
    plugins/python/pythonhighlighter.h
    plugins/python/pythonplugin.json
    src/languageplugin.h
)
qt_add_resources(language_python "python_analyzer"
    PREFIX "/native_studio/python"
    BASE "plugins/python"
    FILES plugins/python/analyzer.py
)
target_include_directories(language_python PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/plugins/python"
)
target_link_libraries(language_python PRIVATE Qt6::Widgets)
set_target_properties(language_python PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
)

foreach(web_lang IN ITEMS json:Json html:Html css:Css javascript:JavaScript markdown:Markdown
                           typescript:TypeScript rust:Rust go:Go)
    string(REPLACE ":" ";" web_parts "${web_lang}")
    list(GET web_parts 0 web_dir)
    list(GET web_parts 1 web_class)
    string(TOLOWER "${web_class}" web_class_lower)
    set(web_target "language_${web_dir}")
    qt_add_plugin(${web_target} MODULE
        CLASS_NAME ${web_class}LanguagePlugin
        plugins/${web_dir}/${web_class_lower}languageplugin.cpp
        plugins/${web_dir}/${web_class_lower}languageplugin.h
        plugins/${web_dir}/${web_dir}plugin.json
        plugins/common/rulelanguage.cpp
        plugins/common/rulelanguage.h
        src/languageplugin.h
    )
    target_include_directories(${web_target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/common"
    )
    target_link_libraries(${web_target} PRIVATE Qt6::Widgets)
    set_target_properties(${web_target} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/languages"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/languages"
    )
    install(TARGETS ${web_target}
        LIBRARY DESTINATION bin/plugins/languages
        RUNTIME DESTINATION bin/plugins/languages
    )
endforeach()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    qt_add_executable(nativeide_tests
        tests/editor_tests.cpp
    )
    target_link_libraries(nativeide_tests PRIVATE nativeide_core Qt6::Test)
    add_dependencies(nativeide_tests native_code_tidy_extension native_git_extension
                     native_python_debugger native_markdown_preview native_cpp_debugger
                     native_dependency_graph native_todo)
    target_sources(nativeide_tests PRIVATE extensions/cpp_debugger/gdbmi.cpp extensions/cpp_debugger/gdbmi.h
        extensions/dependency_graph/dependencyanalyzer.cpp extensions/dependency_graph/dependencyanalyzer.h
        extensions/todo/todotxt.cpp extensions/todo/todotxt.h)
    target_include_directories(nativeide_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/extensions/cpp_debugger"
                               "${CMAKE_CURRENT_SOURCE_DIR}/extensions/dependency_graph"
                               "${CMAKE_CURRENT_SOURCE_DIR}/extensions/todo")
    add_test(NAME nativeide_tests COMMAND nativeide_tests)
    set_tests_properties(nativeide_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()

install(TARGETS NativeStudio
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)
install(TARGETS language_cpp
    LIBRARY DESTINATION bin/plugins/languages
    RUNTIME DESTINATION bin/plugins/languages
)
install(TARGETS language_python
    LIBRARY DESTINATION bin/plugins/languages
    RUNTIME DESTINATION bin/plugins/languages
)
install(TARGETS native_code_tidy_extension
    LIBRARY DESTINATION bin/extensions/bundled
    RUNTIME DESTINATION bin/extensions/bundled
)
install(FILES extensions/code_tidy/extension.json
        DESTINATION bin/extensions/bundled RENAME native_code_tidy.json)
install(TARGETS native_git_extension
    LIBRARY DESTINATION bin/extensions/bundled
    RUNTIME DESTINATION bin/extensions/bundled
)
install(FILES extensions/git/extension.json
        DESTINATION bin/extensions/bundled RENAME native_git.json)
install(FILES src/languageplugin.h src/extension_api.h src/EXTENSION_ABI.md DESTINATION sdk)
