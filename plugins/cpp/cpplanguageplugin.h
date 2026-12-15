#pragma once

#include "languageplugin.h"

#include <QObject>

class CppLanguagePlugin final : public QObject, public LanguagePlugin,
                                public LanguageIndentationProvider, public LanguageSymbolProvider,
                                public LanguageCommentProvider,
                                public LanguageBuildProvider, public LanguageSettingsProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID LanguagePlugin_iid FILE "cppplugin.json")
    Q_INTERFACES(LanguagePlugin LanguageIndentationProvider LanguageSymbolProvider LanguageCommentProvider
                 LanguageBuildProvider LanguageSettingsProvider)

public:
    [[nodiscard]] QString languageName() const override;
    [[nodiscard]] QStringList fileExtensions() const override;
    QSyntaxHighlighter *createHighlighter(QTextDocument *document) override;
    [[nodiscard]] QStringList completionItems(const QString &documentText) const override;
    [[nodiscard]] QList<CodeDiagnostic> diagnostics(const QString &documentText) const override;
    [[nodiscard]] int indentationDeltaAfterLine(const QString &lineText) const override;
    [[nodiscard]] QList<CodeSymbol> documentSymbols(const QString &documentText) const override;
    [[nodiscard]] CommentSyntax commentSyntax() const override;
    [[nodiscard]] RunConfiguration runConfiguration(const QString &filePath) const override;

    [[nodiscard]] RunConfiguration buildConfiguration(const QString &filePath) const override;
    [[nodiscard]] RunConfiguration runBuiltConfiguration(const QString &filePath) const override;
    [[nodiscard]] QList<BuildProblem> parseBuildOutput(
        const QString &output, const QString &workingDirectory) const override;
    [[nodiscard]] QString toolchainHelp() const override;

    [[nodiscard]] QString settingsTitle() const override;
    [[nodiscard]] QStringList settingsKeywords() const override;
    QWidget *createSettingsWidget(QWidget *parent) override;
};
