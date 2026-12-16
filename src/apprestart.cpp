#include "apprestart.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QProcess>
#include <algorithm>

namespace AppRestart {

bool restartApplication(QWidget *parent)
{
    if (QMessageBox::question(parent, QObject::tr("Restart Native Studio"),
            QObject::tr("Restart Native Studio now to apply the changes?\nYou will be asked about unsaved files.")) != QMessageBox::Yes)
        return false;
    const QString program = QCoreApplication::applicationFilePath();
    const QStringList arguments = QCoreApplication::arguments().mid(1);
    // Close dialogs first, then the main window: its close event saves the session and asks about unsaved files.
    QList<QWidget *> windows = QApplication::topLevelWidgets();
    std::stable_sort(windows.begin(), windows.end(), [](QWidget *a, QWidget *b) { return a->isModal() && !b->isModal(); });
    for (QWidget *window : windows)
        if (window->isVisible() && !window->close()) return false;     // a save prompt was cancelled
    QProcess::startDetached(program, arguments);
    QCoreApplication::quit();
    return true;
}

QPushButton *createRestartButton(QWidget *parent)
{
    auto *button = new QPushButton(QObject::tr("Restart Native Studio"), parent);
    button->setObjectName(QStringLiteral("restartNativeStudio"));
    button->setProperty("accent", true);
    button->setToolTip(QObject::tr("Changes are waiting for a restart."));
    button->hide();
    QObject::connect(button, &QPushButton::clicked, button, [button] { restartApplication(button->window()); });
    return button;
}

} // namespace AppRestart
