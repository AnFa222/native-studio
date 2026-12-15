#pragma once

#include "rulelanguage.h"

class MarkdownLanguagePlugin final : public RuleLanguagePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "markdownplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider)

public:
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;

protected:
    [[nodiscard]] const LanguageSpec &spec() const override;
};
