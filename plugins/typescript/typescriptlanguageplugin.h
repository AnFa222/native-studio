#pragma once

#include "rulelanguage.h"

class TypeScriptLanguagePlugin final : public RuleLanguagePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "typescriptplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider)

public:
    [[nodiscard]] QList<CodeDiagnostic> diagnostics(const QString &documentText) const override;
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;
    [[nodiscard]] RunConfiguration runConfiguration(const QString &filePath) const override;

protected:
    [[nodiscard]] const LanguageSpec &spec() const override;
};
