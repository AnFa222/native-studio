#pragma once

#include "gdbmi.h"

#include <QHash>
#include <QMap>
#include <QWidget>

#include <functional>

class QLabel;
class QPlainTextEdit;
class QProcess;
class QToolButton;
class QTreeWidget;

class CppDebuggerWidget final : public QWidget
{
    Q_OBJECT

public:
    enum class State { Idle, Building, Starting, Running, Paused };

    explicit CppDebuggerWidget(QWidget *parent = nullptr);
    ~CppDebuggerWidget() override;

    void setPathProvider(std::function<QString()> provider);
    void setGdbPathProvider(std::function<QString()> provider);
    void setLocationRevealer(std::function<void(const QString &, int)> revealer);
    void setBreakpointBackend(std::function<QList<int>(const QString &)> getter,
                              std::function<void(const QString &, int)> executionLine);
    void setSourcePath(const QString &path);

    [[nodiscard]] State state() const { return m_state; }
    [[nodiscard]] QString statusText() const;

    // Toolchain discovery, exposed for tests and the settings hint.
    [[nodiscard]] static QString findCompiler(bool forC);
    [[nodiscard]] static QString findGdb(const QString &configured, const QString &compiler);

public slots:
    void startDebugging();
    void stopDebugging();
    void continueDebugging();
    void stepInto();
    void stepOver();
    void stepOut();
    void refreshBreakpoints();

private:
    using Handler = std::function<void(const GdbMi::Record &)>;

    void launchGdb(const QString &executable);
    void sendCommand(const QString &command, Handler handler = {});
    void consumeOutput();
    void handleRecord(const GdbMi::Record &record);
    void handleStopped(const QVariantMap &results);
    void refreshFrames();
    void refreshVariables();
    void applyBreakpointDiff();
    void sessionEnded(const QString &message);
    void shutdownGdb(int killAfterMs);
    void setState(State state, const QString &status);
    void appendOutput(const QString &text);
    void resume(const char *command);
    void showFrame(int level);

    State m_state = State::Idle;
    QString m_source;
    QString m_executable;
    int m_token = 0;
    QHash<int, Handler> m_handlers;
    QMap<int, int> m_breakpointNumbers;       // source line -> gdb breakpoint number
    bool m_breakpointsDirty = false;
    bool m_stopRequested = false;
    QByteArray m_buffer;

    std::function<QString()> m_pathProvider;
    std::function<QString()> m_gdbProvider;
    std::function<void(const QString &, int)> m_locationRevealer;
    std::function<QList<int>(const QString &)> m_breakpointGetter;
    std::function<void(const QString &, int)> m_executionLineSetter;

    QLabel *m_fileLabel = nullptr;
    QLabel *m_status = nullptr;
    QTreeWidget *m_variables = nullptr;
    QTreeWidget *m_stack = nullptr;
    QPlainTextEdit *m_output = nullptr;
    QToolButton *m_start = nullptr;
    QToolButton *m_continue = nullptr;
    QToolButton *m_stepInto = nullptr;
    QToolButton *m_stepOver = nullptr;
    QToolButton *m_stepOut = nullptr;
    QToolButton *m_stop = nullptr;
    QProcess *m_build = nullptr;
    QProcess *m_gdb = nullptr;
};
