#pragma once

#include "rulelanguage.h"

class HtmlLanguagePlugin final : public RuleLanguagePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "htmlplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider)

public:
    [[nodiscard]] int indentationDeltaAfterLine(const QString &lineText) const override;
    [[nodiscard]] QList<CodeDiagnostic> diagnostics(const QString &documentText) const override;
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;

protected:
    [[nodiscard]] const LanguageSpec &spec() const override;
};
