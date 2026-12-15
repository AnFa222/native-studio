#pragma once

#include <QColor>
#include <QDialog>
#include <QList>

#include <functional>

class ExtensionManager;
class LanguageManager;
class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;

class SettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    SettingsDialog(LanguageManager *languages, ExtensionManager *extensions,
                   QWidget *parent = nullptr);

signals:
    void checkForUpdatesRequested();

protected:
    void accept() override;

private slots:
    void filterSettings(const QString &query);
    void restoreDefaults();

private:
    void addPage(const QString &title, const QStringList &keywords, QWidget *page);
    static void updateColorButton(QPushButton *button, const QColor &color);

    LanguageManager *m_languages = nullptr;
    ExtensionManager *m_extensions = nullptr;
    QListWidget *m_categories = nullptr;
    QStackedWidget *m_pages = nullptr;
    QComboBox *m_theme = nullptr;
    QSpinBox *m_uiFontSize = nullptr;
    QFontComboBox *m_editorFont = nullptr;
    QSpinBox *m_editorFontSize = nullptr;
    QSpinBox *m_tabSize = nullptr;
    QCheckBox *m_wordWrap = nullptr;
    QCheckBox *m_autoClosePairs = nullptr;
    QCheckBox *m_autoIndent = nullptr;
    QCheckBox *m_lineNumbers = nullptr;
    QCheckBox *m_autoSave = nullptr;
    QSpinBox *m_autoSaveDelay = nullptr;
    QCheckBox *m_insertSpaces = nullptr;
    QCheckBox *m_minimap = nullptr;
    QCheckBox *m_gitMarkers = nullptr;
    QCheckBox *m_inlineBlame = nullptr;
    QCheckBox *m_breadcrumbs = nullptr;
    QCheckBox *m_folding = nullptr;
    QCheckBox *m_bracketMatching = nullptr;
    QCheckBox *m_multiCursor = nullptr;
    QCheckBox *m_tasksSaveFirst = nullptr;
    QCheckBox *m_tasksShowOutput = nullptr;
    QCheckBox *m_tasksShowProblems = nullptr;
    QCheckBox *m_updatesAuto = nullptr;
    QComboBox *m_updatesFrequency = nullptr;
    QFontComboBox *m_terminalFont = nullptr;
    QSpinBox *m_terminalFontSize = nullptr;
    QCheckBox *m_terminalFollowTheme = nullptr;
    QPushButton *m_terminalForegroundButton = nullptr;
    QPushButton *m_terminalBackgroundButton = nullptr;
    QColor m_terminalForeground;
    QColor m_terminalBackground;
    QList<std::function<void()>> m_extensionSettingsApply;
    QList<std::function<void()>> m_extensionSettingsRestore;
};
