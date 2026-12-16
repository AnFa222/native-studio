#pragma once

#include "rulelanguage.h"

class RustLanguagePlugin final : public RuleLanguagePlugin, public LanguageBuildProvider, public LanguageEnvironmentProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "rustplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider
                 LanguageBuildProvider LanguageEnvironmentProvider)

public:
    [[nodiscard]] QString environmentName() const override;
    [[nodiscard]] RunConfiguration createEnvironment(const QString &directory) const override;
    [[nodiscard]] QString activationCommand(const QString &directory) const override;
    [[nodiscard]] RunConfiguration runInEnvironment(const QString &filePath, const QString &directory) const override;
    [[nodiscard]] QList<CodeDiagnostic> diagnostics(const QString &documentText) const override;
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;
    [[nodiscard]] RunConfiguration buildConfiguration(const QString &filePath) const override;
    [[nodiscard]] RunConfiguration runBuiltConfiguration(const QString &filePath) const override;
    [[nodiscard]] QList<BuildProblem> parseBuildOutput(const QString &output,
                                                       const QString &workingDirectory) const override;
    [[nodiscard]] QString toolchainHelp() const override;

protected:
    [[nodiscard]] const LanguageSpec &spec() const override;
};
