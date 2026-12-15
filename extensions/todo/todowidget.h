#pragma once

#include "todotxt.h"

#include <QWidget>

#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTimer;

// The TODO panel: the tasks of the project's todo.txt, with a box to add one. Everything the panel shows
// comes from that file and every change is written straight back to it.
class TodoWidget : public QWidget
{
    Q_OBJECT
public:
    struct Host
    {
        std::function<QString()> read;                       // text of todo.txt ("" when missing)
        std::function<bool(const QString &)> write;
        std::function<void(const QString &, int)> reveal;    // open path:line
        std::function<QString(const QString &)> absolutePath;
        std::function<void(int open)> countChanged;
    };

    explicit TodoWidget(QWidget *parent = nullptr);
    void setHost(Host host);
    void setProjectOpen(bool open);
    void reload();
    [[nodiscard]] int openCount() const { return m_open; }
    void addTask(const QString &description);

private:
    void rebuild();
    void apply(const std::function<void(TodoTxt::File &)> &change);
    void showMenu(const QPoint &position);

    Host m_host;
    QLineEdit *m_input = nullptr;
    QCheckBox *m_hideDone = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_summary = nullptr;
    QTimer *m_poll = nullptr;
    QString m_lastText;
    bool m_updating = false;
    int m_open = 0;
};
