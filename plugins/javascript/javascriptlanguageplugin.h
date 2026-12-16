#pragma once

#include "rulelanguage.h"

class JavaScriptLanguagePlugin final : public RuleLanguagePlugin, public LanguageEnvironmentProvider, public LanguageScratchProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "javascriptplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider
                 LanguageEnvironmentProvider LanguageScratchProvider)

public:
    [[nodiscard]] QString environmentName() const override;
    [[nodiscard]] RunConfiguration createEnvironment(const QString &directory) const override;
    [[nodiscard]] QString activationCommand(const QString &directory) const override;
    [[nodiscard]] RunConfiguration runInEnvironment(const QString &filePath, const QString &directory) const override;
    [[nodiscard]] QString scratchFileName() const override;
    [[nodiscard]] QString scratchTemplate() const override;
    [[nodiscard]] QList<CodeDiagnostic> diagnostics(const QString &documentText) const override;
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;
    [[nodiscard]] RunConfiguration runConfiguration(const QString &filePath) const override;

protected:
    [[nodiscard]] const LanguageSpec &spec() const override;
};
