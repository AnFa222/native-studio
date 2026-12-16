#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtPlugin>

class QSyntaxHighlighter;
class QTextDocument;
class QWidget;

struct RunConfiguration
{
    QString program;
    QStringList arguments;
    QString workingDirectory;

    [[nodiscard]] bool isValid() const { return !program.isEmpty(); }
};

enum class DiagnosticSeverity
{
    Warning,
    Error
};

struct CodeDiagnostic
{
    int line = 0;
    int column = 0;
    int length = 1;
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    QString message;
};

struct CodeSymbol
{
    QString name;
    QString kind;
    int line = 0;
    int column = 0;
    int depth = 0;
};

class LanguagePlugin
{
public:
    virtual ~LanguagePlugin() = default;

    virtual void shutdown() {}

    [[nodiscard]] virtual QString languageName() const = 0;
    [[nodiscard]] virtual QStringList fileExtensions() const = 0;
    virtual QSyntaxHighlighter *createHighlighter(QTextDocument *document) = 0;
    [[nodiscard]] virtual QStringList completionItems(const QString &documentText) const
    {
        Q_UNUSED(documentText)
        return {};
    }
    [[nodiscard]] virtual QList<CodeDiagnostic> diagnostics(const QString &documentText) const
    {
        Q_UNUSED(documentText)
        return {};
    }
    [[nodiscard]] virtual RunConfiguration runConfiguration(const QString &filePath) const
    {
        Q_UNUSED(filePath)
        return {};
    }
};

#define LanguagePlugin_iid "dev.nativestudio.LanguagePlugin/3.0"
Q_DECLARE_INTERFACE(LanguagePlugin, LanguagePlugin_iid)

class LanguageStatusProvider
{
public:
    virtual ~LanguageStatusProvider() = default;
    virtual QWidget *createStatusWidget(QWidget *parent) = 0;
};

#define LanguageStatusProvider_iid "dev.nativestudio.LanguageStatusProvider/1.0"
Q_DECLARE_INTERFACE(LanguageStatusProvider, LanguageStatusProvider_iid)

class LanguageSettingsProvider
{
public:
    virtual ~LanguageSettingsProvider() = default;
    [[nodiscard]] virtual QString settingsTitle() const = 0;
    [[nodiscard]] virtual QStringList settingsKeywords() const { return {}; }
    virtual QWidget *createSettingsWidget(QWidget *parent) = 0;
};

#define LanguageSettingsProvider_iid "dev.nativestudio.LanguageSettingsProvider/1.0"
Q_DECLARE_INTERFACE(LanguageSettingsProvider, LanguageSettingsProvider_iid)

class LanguageIndentationProvider
{
public:
    virtual ~LanguageIndentationProvider() = default;
    [[nodiscard]] virtual int indentationDeltaAfterLine(const QString &lineText) const = 0;
};

#define LanguageIndentationProvider_iid "dev.nativestudio.LanguageIndentationProvider/1.0"
Q_DECLARE_INTERFACE(LanguageIndentationProvider, LanguageIndentationProvider_iid)

class LanguageSymbolProvider
{
public:
    virtual ~LanguageSymbolProvider() = default;
    [[nodiscard]] virtual QList<CodeSymbol> documentSymbols(const QString &documentText) const = 0;
};

#define LanguageSymbolProvider_iid "dev.nativestudio.LanguageSymbolProvider/1.0"
Q_DECLARE_INTERFACE(LanguageSymbolProvider, LanguageSymbolProvider_iid)

struct BuildProblem
{
    QString filePath;
    int line = 0;    // 1-based; 0 when the compiler gave no location
    int column = 0;  // 1-based
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    QString message;
};

/*
 * Optional capability for compiled languages. The host runs buildConfiguration(), shows the
 * raw output, turns parseBuildOutput() results into Problems, and - when the build succeeds -
 * launches runBuiltConfiguration() in the integrated terminal.
 */
class LanguageBuildProvider
{
public:
    virtual ~LanguageBuildProvider() = default;
    // Invalid when no toolchain is available; toolchainHelp() then explains how to fix it.
    [[nodiscard]] virtual RunConfiguration buildConfiguration(const QString &filePath) const = 0;
    [[nodiscard]] virtual RunConfiguration runBuiltConfiguration(const QString &filePath) const = 0;
    [[nodiscard]] virtual QList<BuildProblem> parseBuildOutput(
        const QString &output, const QString &workingDirectory) const = 0;
    [[nodiscard]] virtual QString toolchainHelp() const = 0;
};

#define LanguageBuildProvider_iid "dev.nativestudio.LanguageBuildProvider/1.0"
Q_DECLARE_INTERFACE(LanguageBuildProvider, LanguageBuildProvider_iid)

struct CommentSyntax
{
    QString line;        // e.g. "//" or "#"
    QString blockStart;  // e.g. "/*" or "<!--" (used when the language has no line comment)
    QString blockEnd;
    [[nodiscard]] bool isValid() const { return !line.isEmpty() || !blockStart.isEmpty(); }
};

class LanguageCommentProvider
{
public:
    virtual ~LanguageCommentProvider() = default;
    [[nodiscard]] virtual CommentSyntax commentSyntax() const = 0;
};

#define LanguageCommentProvider_iid "dev.nativestudio.LanguageCommentProvider/1.0"
Q_DECLARE_INTERFACE(LanguageCommentProvider, LanguageCommentProvider_iid)

/*
 * Optional capability: a throwaway environment for running this language's code (a Python virtual
 * environment, for instance). The host creates it in a temporary folder with createEnvironment(),
 * activates it in the terminal, runs files with runInEnvironment() and deletes the folder afterwards.
 * A plugin that does not implement this simply leaves "New Temporary Environment" disabled.
 */
class LanguageEnvironmentProvider
{
public:
    virtual ~LanguageEnvironmentProvider() = default;
    [[nodiscard]] virtual QString environmentName() const = 0;                       // "Python virtual environment"
    // The command that builds the environment in `directory`; invalid when the tooling is missing.
    [[nodiscard]] virtual RunConfiguration createEnvironment(const QString &directory) const = 0;
    // One line for the terminal that activates it.
    [[nodiscard]] virtual QString activationCommand(const QString &directory) const = 0;
    [[nodiscard]] virtual RunConfiguration runInEnvironment(const QString &filePath,
                                                            const QString &directory) const = 0;
};

#define LanguageEnvironmentProvider_iid "dev.nativestudio.LanguageEnvironmentProvider/1.0"
Q_DECLARE_INTERFACE(LanguageEnvironmentProvider, LanguageEnvironmentProvider_iid)

/*
 * Optional capability for temporary workspaces: the file a new scratch workspace of this language
 * starts with. Without it the host creates an empty "main.<extension>".
 */
class LanguageScratchProvider
{
public:
    virtual ~LanguageScratchProvider() = default;
    [[nodiscard]] virtual QString scratchFileName() const = 0;      // e.g. "main.py"
    [[nodiscard]] virtual QString scratchTemplate() const = 0;      // the starter text
};

#define LanguageScratchProvider_iid "dev.nativestudio.LanguageScratchProvider/1.0"
Q_DECLARE_INTERFACE(LanguageScratchProvider, LanguageScratchProvider_iid)
