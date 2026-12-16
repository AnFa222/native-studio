#pragma once

#include <QPushButton>
#include <QWidget>

namespace AppRestart {

// Asks, closes every window (which saves the session and offers to save open files), then starts a new
// copy of Native Studio. Returns false when the user said no or a file's save prompt was cancelled.
bool restartApplication(QWidget *parent);

// A "Restart Native Studio" button for dialogs that stage changes needing a restart. Hidden until shown.
QPushButton *createRestartButton(QWidget *parent);

} // namespace AppRestart
