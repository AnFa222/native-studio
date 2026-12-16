#include "mainwindow.h"
#include "projecttasks.h"
#include "quickfixes.h"
#include "symbolranges.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QJsonObject>
#include "updatechecker.h"

#include "codeeditor.h"
#include "extensionmanager.h"
#include "extensionmanagerdialog.h"
#include "extensionstoredialog.h"
#include "keybindingsdialog.h"
#include "languagemanager.h"
#include "pluginmanagerdialog.h"
#include "projectexplorer.h"
#include "projectsearchwidget.h"
#include "quickopendialog.h"
#include "settingsdialog.h"
#include "terminalwidget.h"
#include "textreplace.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCheckBox>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QScrollArea>
#include <QFontDatabase>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QRegularExpression>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMimeData>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QProcess>
#include <QTemporaryDir>
#include <QDirIterator>
#include <QStyledItemDelegate>
#include <QSet>
#include <QActionGroup>
#include <QListWidget>
#include <QDialog>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QStatusBar>
#include <QSettings>
#include <QSplitter>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>
#include <limits>

namespace {
// Virtual environments can contain read-only files, which QTemporaryDir refuses to delete.
void removeTreeForced(const QString &path)
{
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        QFile::setPermissions(it.filePath(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    QDir(path).removeRecursively();
}

// A shell whose working directory is inside the folder keeps it locked for a moment after it is told to leave.
void removeTreeWithRetries(const QString &path, QObject *context, int attemptsLeft = 20)
{
    removeTreeForced(path);
    if (!QFileInfo::exists(path) || attemptsLeft <= 0) return;
    QTimer::singleShot(500, context, [path, context, attemptsLeft] { removeTreeWithRetries(path, context, attemptsLeft - 1); });
}

// Folders left by an earlier run that could not delete them (a crash, a locked folder).
void removeStaleTemporaryEnvironments()
{
    const QDir temp = QDir::temp();
    for (const QFileInfo &info : temp.entryInfoList({QStringLiteral("NativeStudioEnv-*")}, QDir::Dirs | QDir::NoDotAndDotDot))
        if (info.lastModified().secsTo(QDateTime::currentDateTime()) > 3600) removeTreeForced(info.absoluteFilePath());
}

constexpr auto editorTabMimeType = "application/x-native-studio-editor-tab";


QString buildStyleSheet(bool light)
{
    QHash<QString, QString> t;
    if (light) {
        t = {{"bg", "#ffffff"}, {"surface", "#f7f8fa"}, {"elevated", "#ffffff"},
             {"terminal", "#f2f4f7"}, {"border", "#e4e7ec"}, {"borderStrong", "#d0d5dd"},
             {"text", "#344054"}, {"textStrong", "#101828"}, {"muted", "#667085"},
             {"dim", "#98a2b3"}, {"accent", "#3b6cf6"}, {"accentSoft", "#e8efff"},
             {"accentText", "#2c55c9"}, {"hover", "#eef1f5"}, {"pressed", "#e4e7ec"},
             {"danger", "#d92d3a"}, {"dangerSoft", "#fde8ea"}, {"success", "#1f9d6b"},
             {"successHover", "#178a5b"}, {"selection", "#cfe0ff"}, {"onAccent", "#ffffff"},
             {"scroll", "#d0d5dd"}, {"scrollHover", "#b4bcc8"}};
    } else {
        t = {{"bg", "#0f1115"}, {"surface", "#14171c"}, {"elevated", "#1b1f26"},
             {"terminal", "#0b0d10"}, {"border", "#242932"}, {"borderStrong", "#323946"},
             {"text", "#c9cfd9"}, {"textStrong", "#f2f4f8"}, {"muted", "#8a93a3"},
             {"dim", "#5d6676"}, {"accent", "#6d93ff"}, {"accentSoft", "#1f2a47"},
             {"accentText", "#8fb0ff"}, {"hover", "#1d222a"}, {"pressed", "#262c37"},
             {"danger", "#f0616d"}, {"dangerSoft", "#3a1d22"}, {"success", "#2fae7d"},
             {"successHover", "#3cc590"}, {"selection", "#27407a"}, {"onAccent", "#ffffff"},
             {"scroll", "#2b313c"}, {"scrollHover", "#3a4250"}};
    }
    QString qss = QStringLiteral(R"QSS(
        QMainWindow, QDialog { background: $bg$; color: $text$; }
        QMainWindow::separator { background: $bg$; width: 4px; height: 4px; }
        QMainWindow::separator:hover { background: $accent$; }

        QMenuBar { background: $surface$; color: $text$; border: 0; border-bottom: 1px solid $border$; padding: 3px 8px; }
        QMenuBar::item { background: transparent; padding: 6px 11px; margin: 0 1px; border-radius: 6px; }
        QMenuBar::item:selected { background: $hover$; color: $textStrong$; }
        QMenu { background: $elevated$; color: $text$; border: 1px solid $borderStrong$; border-radius: 10px; padding: 6px; }
        QMenu::item { padding: 7px 30px 7px 14px; margin: 1px 0; border-radius: 6px; }
        QMenu::item:selected { background: $accentSoft$; color: $textStrong$; }
        QMenu::item:disabled { color: $dim$; background: transparent; }
        QMenu::separator { height: 1px; background: $border$; margin: 6px 8px; }

        QToolBar { background: $surface$; color: $text$; border: 0; border-bottom: 1px solid $border$; padding: 2px 8px; spacing: 2px; }
        QToolBar QToolButton { padding: 3px 9px; }
        QStatusBar { background: $surface$; color: $muted$; border: 0; border-top: 1px solid $border$; }
        QStatusBar::item { border: 0; }
        QStatusBar QLabel { color: $muted$; padding: 0 8px; background: transparent; }
        QStatusBar QToolButton { color: $muted$; padding: 0 8px; border: 0; border-radius: 0; background: transparent; }
        QStatusBar QToolButton:hover { background: $hover$; color: $textStrong$; }
        QWidget#breadcrumbBar { background: $surface$; border-bottom: 1px solid $border$; }
        QLabel#breadcrumbLabel { color: $muted$; font-size: 12px; }
        QLabel#breadcrumbLabel a { color: $muted$; }
        QDialog#commandPalette { background: $elevated$; border: 1px solid $borderStrong$; border-radius: 12px; }
        QDialog#commandPalette QLineEdit { border: 0; border-bottom: 1px solid $border$; border-radius: 0; padding: 12px 14px; font-size: 14px; background: transparent; }
        QDialog#commandPalette QListWidget { border: 0; background: transparent; padding: 4px; }
        QDialog#commandPalette QListWidget::item { padding: 7px 10px; border-radius: 6px; }
        QDialog#commandPalette QListWidget::item:selected { background: $accentSoft$; color: $textStrong$; }

        QDockWidget { color: $text$; }
        QDockWidget::title { background: $surface$; color: $muted$; padding: 9px 12px; font-size: 11px; border-bottom: 1px solid $border$; }
        QDockWidget#projectExplorerDock QWidget { background: $surface$; }
        QDockWidget#terminalDock QWidget { background: $terminal$; }
        QDockWidget QWidget#nativeDockTitleBar { background: $surface$; border: 0; border-bottom: 1px solid $border$; }
        QDockWidget QLabel#nativeDockTitle { color: $muted$; background: transparent; font-size: 11px; font-weight: 700; }
        QDockWidget QWidget#nativeDockTitleBar QToolButton { min-width: 22px; max-width: 22px; min-height: 22px; max-height: 22px; padding: 0; color: $muted$; background: transparent; font-size: 12px; font-weight: 400; border-radius: 6px; }
        QDockWidget QWidget#nativeDockTitleBar QToolButton:hover { background: $hover$; color: $textStrong$; }
        QDockWidget QWidget#nativeDockTitleBar QToolButton#dockCloseButton:hover { background: $dangerSoft$; color: $danger$; }
        QLabel#workspaceLabel { color: $accentText$; font-size: 11px; font-weight: 700; }

        QToolButton { color: $text$; background: transparent; border: 0; border-radius: 6px; }
        QToolButton:hover { background: $hover$; color: $textStrong$; }
        QToolButton:pressed { background: $pressed$; }
        QToolButton[accent="true"] { background: $success$; color: $onAccent$; }
        QToolButton[accent="true"]:hover { background: $successHover$; }
        QToolButton[danger="true"] { background: $danger$; color: $onAccent$; }
        QToolButton[danger="true"]:hover { background: $danger$; }
        QLabel#gitAccountStatus, QLabel#gitSectionLabel { color: $muted$; font-size: 10px; font-weight: 700; }
        QToolButton#editorTabCloseButton { color: $dim$; background: transparent; border: 0; border-radius: 4px; padding: 0; font-size: 15px; font-weight: 400; }
        QToolButton#editorTabCloseButton:hover { color: $textStrong$; background: $pressed$; }
        QToolButton#editorTabCloseButton:pressed { color: $textStrong$; background: $borderStrong$; }

        QWidget#editorEmptyState { background: $bg$; }
        QLabel#editorEmptyTitle { color: $textStrong$; font-size: 20px; font-weight: 600; }
        QLabel#editorEmptyDescription { color: $muted$; }
        QWidget#editorEmptyState QPushButton { color: $accentText$; background: transparent; border: 0; padding: 4px 10px; }
        QWidget#editorEmptyState QPushButton:hover { color: $accent$; text-decoration: underline; }
        QFrame#findReplaceBar { background: $elevated$; border: 1px solid $borderStrong$; border-radius: 10px; }
        QFrame#findReplaceBar QLineEdit { background: $bg$; }
        QFrame#findReplaceBar QToolButton { min-width: 24px; min-height: 24px; }
        QDockWidget#terminalDock QToolButton#terminateTerminalButton { background: $danger$; border: 0; border-radius: 4px; padding: 0; }
        QDockWidget#terminalDock QToolButton#terminateTerminalButton:hover { background: $danger$; }
        QDockWidget#terminalDock QToolButton#terminateTerminalButton:disabled { background: $dangerSoft$; }

        QPlainTextEdit#codeEditor { background: $bg$; color: $textStrong$; border: 0; selection-background-color: $selection$; selection-color: $textStrong$; padding: 6px 0 0 8px; }
        QPlainTextEdit#terminalOutput { background: $terminal$; color: $textStrong$; border: 0; selection-background-color: $selection$; selection-color: $textStrong$; padding: 8px 12px; }
        QLineEdit, QComboBox, QSpinBox, QListWidget { background: $bg$; color: $textStrong$; border: 1px solid $borderStrong$; border-radius: 7px; padding: 6px 9px; selection-background-color: $selection$; selection-color: $textStrong$; }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid $accent$; }
        QLineEdit#terminalInput { background: $terminal$; color: $accentText$; border-color: $border$; }

        QDialog#pluginExplorer, QDialog#settingsDialog { background: $bg$; color: $text$; }
        QLabel#settingsHeading, QLabel[settingsHeading="true"], QLabel#pluginExplorerHeading { color: $textStrong$; font-size: 16px; font-weight: 700; }
        QLabel#pluginExplorerDescription { color: $muted$; }
        QLabel#pluginExplorerStatus { color: $muted$; padding: 2px; }
        QTableWidget, QTreeWidget { background: $bg$; alternate-background-color: $surface$; color: $text$; border: 1px solid $border$; border-radius: 8px; gridline-color: $border$; selection-background-color: $accentSoft$; selection-color: $textStrong$; }
        QTableWidget#pluginTable::item { padding: 7px; }
        QTreeWidget#problemsTree { background: $bg$; alternate-background-color: $surface$; color: $text$; border: 0; border-radius: 0; outline: 0; selection-background-color: $accentSoft$; selection-color: $textStrong$; }
        QTreeWidget#problemsTree::item { padding: 6px; }
        QAbstractItemView#completionPopup { background: $elevated$; color: $text$; border: 1px solid $borderStrong$; border-radius: 8px; selection-background-color: $accentSoft$; selection-color: $textStrong$; }
        QToolTip { background: $elevated$; color: $textStrong$; border: 1px solid $borderStrong$; border-radius: 6px; padding: 6px 8px; }
        QHeaderView::section { background: $surface$; color: $muted$; border: 0; border-right: 1px solid $border$; border-bottom: 1px solid $border$; padding: 8px; font-weight: 600; }

        QPushButton { background: $elevated$; color: $text$; border: 1px solid $borderStrong$; border-radius: 7px; padding: 7px 14px; }
        QPushButton:hover { background: $hover$; color: $textStrong$; }
        QPushButton:pressed { background: $pressed$; }
        QPushButton:disabled { color: $dim$; background: $surface$; border-color: $border$; }
        QPushButton[accent="true"] { background: $accent$; color: $onAccent$; border-color: $accent$; font-weight: 600; }
        QPushButton[accent="true"]:hover { background: $accent$; }
        QPushButton[accent="true"]:disabled { background: $accentSoft$; color: $dim$; border-color: $accentSoft$; }

        QTreeView { background: $surface$; color: $text$; border: 0; outline: 0; selection-background-color: $accentSoft$; selection-color: $textStrong$; }
        QTreeView::item { height: 26px; border: 0; border-radius: 6px; margin: 0 6px; }
        QTreeView::item:hover:!selected { background: $hover$; color: $textStrong$; }
        QTreeView::item:selected { background: $accentSoft$; color: $textStrong$; }

        QTabWidget::pane { background: $bg$; border: 0; }
        QTabBar { background: $surface$; qproperty-drawBase: 0; }
        QTabBar::tab { background: transparent; color: $muted$; padding: 7px 14px; margin: 4px 1px 0 1px; border: 0; border-top-left-radius: 7px; border-top-right-radius: 7px; }
        QTabBar::tab:hover { background: $hover$; color: $textStrong$; }
        QTabBar::tab:selected { background: $bg$; color: $textStrong$; }
        QTabBar::tab:top:selected { border-bottom: 2px solid $accent$; }
        QTabBar::tab:bottom { margin: 0 1px 4px 1px; border-radius: 0; border-bottom-left-radius: 7px; border-bottom-right-radius: 7px; }
        QTabBar::tab:bottom:selected { border-top: 2px solid $accent$; }

        QScrollBar:vertical { background: transparent; width: 12px; margin: 0; }
        QScrollBar::handle:vertical { background: $scroll$; min-height: 30px; border-radius: 4px; margin: 2px 2px; }
        QScrollBar::handle:vertical:hover { background: $scrollHover$; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        QScrollBar:horizontal { background: transparent; height: 12px; margin: 0; }
        QScrollBar::handle:horizontal { background: $scroll$; min-width: 30px; border-radius: 4px; margin: 2px 2px; }
        QScrollBar::handle:horizontal:hover { background: $scrollHover$; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
        QScrollArea#extensionViewScroller { background: transparent; border: 0; }
    )QSS");
    for (auto it = t.cbegin(); it != t.cend(); ++it)
        qss.replace(QLatin1Char('$') + it.key() + QLatin1Char('$'), it.value());
    return qss;
}

class DockDropOverlay final : public QWidget
{
public:
    explicit DockDropOverlay(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("dockDropOverlay"));
        // Purely visual: dragging uses a plain Qt mouse grab, not native drag and drop.
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        hide();
    }

    void setPreview(const QRect &preview)
    {
        if (preview == m_preview) return;
        m_preview = preview;
        update();
    }
    [[nodiscard]] QRect preview() const { return m_preview; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_preview.isValid()) return;
        QPainter painter(this);
        painter.setPen(QPen(QColor(88, 166, 255), 2));
        painter.setBrush(QColor(31, 111, 235, 70));
        painter.drawRoundedRect(m_preview.adjusted(1, 1, -2, -2), 5, 5);
    }

private:
    QRect m_preview;
};

class DockTitleBar final : public QWidget
{
public:
    using BeginHandler = std::function<void(QDockWidget *)>;
    using MoveHandler = std::function<void(QDockWidget *, const QPoint &)>;
    using FinishHandler = std::function<void(QDockWidget *, const QPoint &, bool)>;

    DockTitleBar(QDockWidget *dock, BeginHandler beginHandler, MoveHandler moveHandler,
                 FinishHandler finishHandler)
        : QWidget(dock), m_dock(dock), m_beginHandler(std::move(beginHandler)),
          m_moveHandler(std::move(moveHandler)), m_finishHandler(std::move(finishHandler))
    {
        setObjectName(QStringLiteral("nativeDockTitleBar"));
        setCursor(Qt::SizeAllCursor);
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(10, 5, 5, 5);
        layout->setSpacing(4);
        m_title = new QLabel(dock->windowTitle(), this);
        m_title->setObjectName(QStringLiteral("nativeDockTitle"));
        m_title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(m_title, 1);

        m_expandButton = new QToolButton(this);
        m_expandButton->setObjectName(QStringLiteral("dockExpandButton"));
        m_expandButton->setAutoRaise(true);
        m_expandButton->setText(QStringLiteral("\u2922"));
        m_expandButton->setToolTip(tr("Open in editor area (large view)"));
        m_expandButton->setCursor(Qt::ArrowCursor);
        m_expandButton->setVisible(false);
        layout->addWidget(m_expandButton);

        auto *floatButton = new QToolButton(this);
        floatButton->setObjectName(QStringLiteral("dockFloatButton"));
        floatButton->setAutoRaise(true);
        floatButton->setText(QStringLiteral("\u2750"));
        floatButton->setToolTip(tr("Float or restore panel"));
        floatButton->setCursor(Qt::ArrowCursor);
        layout->addWidget(floatButton);

        auto *closeButton = new QToolButton(this);
        closeButton->setObjectName(QStringLiteral("dockCloseButton"));
        closeButton->setAutoRaise(true);
        closeButton->setText(QStringLiteral("\u2715"));
        closeButton->setToolTip(tr("Close panel"));
        closeButton->setCursor(Qt::ArrowCursor);
        layout->addWidget(closeButton);

        connect(dock, &QDockWidget::windowTitleChanged, m_title, &QLabel::setText);
        connect(closeButton, &QToolButton::clicked, dock, &QDockWidget::close);
        connect(floatButton, &QToolButton::clicked, this, [dock] {
            dock->setFloating(!dock->isFloating());
            dock->show();
        });
    }

public:
    void setExpandHandler(std::function<void()> handler)
    {
        connect(m_expandButton, &QToolButton::clicked, this, std::move(handler));
        m_expandButton->setVisible(true);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_pressPosition = event->position().toPoint();
            m_pressed = true;
            // Accept so Qt grabs the mouse for this bar and delivers the following moves here.
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!m_pressed || !(event->buttons() & Qt::LeftButton)) {
            QWidget::mouseMoveEvent(event);
            return;
        }
        if (!m_dragging) {
            if ((event->position().toPoint() - m_pressPosition).manhattanLength()
                < QApplication::startDragDistance()) return;
            m_dragging = true;
            grabMouse();
            grabKeyboard();
            if (m_beginHandler) m_beginHandler(m_dock);
        }
        if (m_moveHandler) m_moveHandler(m_dock, event->globalPosition().toPoint());
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && m_pressed) {
            const bool wasDragging = m_dragging;
            endDrag(event->globalPosition().toPoint(), false, wasDragging);
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (m_dragging && event->key() == Qt::Key_Escape) {
            endDrag(QCursor::pos(), true, true);
            return;
        }
        QWidget::keyPressEvent(event);
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        QWidget::focusOutEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dock->setFloating(!m_dock->isFloating());
            m_dock->show();
        }
        QWidget::mouseDoubleClickEvent(event);
    }

private:
    QDockWidget *m_dock = nullptr;
    QLabel *m_title = nullptr;
    void endDrag(const QPoint &globalPosition, bool cancelled, bool wasDragging)
    {
        m_pressed = false;
        m_dragging = false;
        releaseMouse();
        releaseKeyboard();
        if (!wasDragging || !m_finishHandler) return;
        // Change Qt's dock layout only after this mouse event has fully unwound.
        FinishHandler finish = m_finishHandler;
        QPointer<QDockWidget> dock(m_dock);
        QTimer::singleShot(0, qApp, [finish, dock, globalPosition, cancelled] {
            if (dock) finish(dock, globalPosition, cancelled);
        });
    }

    QToolButton *m_expandButton = nullptr;
    QPoint m_pressPosition;
    bool m_pressed = false;
    bool m_dragging = false;
    BeginHandler m_beginHandler;
    MoveHandler m_moveHandler;
    FinishHandler m_finishHandler;
};

class FileTabBar final : public QTabBar
{
public:
    using PathProvider = std::function<QString(int)>;
    using DropHandler = std::function<void(const QString &)>;
    void setPathProvider(PathProvider provider) { m_pathProvider = std::move(provider); }
    void setDropHandler(DropHandler handler)
    {
        m_dropHandler = std::move(handler);
        setAcceptDrops(true);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_pressPosition = event->position().toPoint();
        QTabBar::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if ((event->buttons() & Qt::LeftButton) && !rect().contains(event->position().toPoint())
            && (event->position().toPoint() - m_pressPosition).manhattanLength()
                >= QApplication::startDragDistance()) {
            const int index = tabAt(m_pressPosition);
            const QString path = m_pathProvider ? m_pathProvider(index) : QString{};
            if (!path.isEmpty()) {
                auto *mime = new QMimeData;
                mime->setUrls({QUrl::fromLocalFile(path)});
                mime->setData(editorTabMimeType, path.toUtf8());
                auto *drag = new QDrag(this);
                drag->setMimeData(mime);
                drag->exec(Qt::CopyAction);
                return;
            }
        }
        QTabBar::mouseMoveEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasFormat(editorTabMimeType)) event->acceptProposedAction();
        else QTabBar::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event->mimeData()->hasFormat(editorTabMimeType) && m_dropHandler) {
            m_dropHandler(QString::fromUtf8(event->mimeData()->data(editorTabMimeType)));
            event->acceptProposedAction();
            return;
        }
        QTabBar::dropEvent(event);
    }

private:
    QPoint m_pressPosition;
    PathProvider m_pathProvider;
    DropHandler m_dropHandler;
};

class FileTabWidget final : public QTabWidget
{
public:
    explicit FileTabWidget(QWidget *parent = nullptr) : QTabWidget(parent)
    {
        setTabBar(new FileTabBar);
        setAcceptDrops(true);
        m_emptyState = new QWidget(this);
        m_emptyState->setObjectName(QStringLiteral("editorEmptyState"));
        auto *layout = new QVBoxLayout(m_emptyState);
        layout->setContentsMargins(24, 24, 24, 24);
        layout->setSpacing(10);
        auto *title = new QLabel(tr("No file is open"), m_emptyState);
        title->setObjectName(QStringLiteral("editorEmptyTitle"));
        auto *description = new QLabel(tr("Open a file or create a new one to start editing."),
                                       m_emptyState);
        description->setObjectName(QStringLiteral("editorEmptyDescription"));
        m_newFile = new QPushButton(tr("New File"), m_emptyState);
        m_openFile = new QPushButton(tr("Open File"), m_emptyState);
        m_openFolder = new QPushButton(tr("Open Folder"), m_emptyState);
        for (QPushButton *button : {m_newFile, m_openFile, m_openFolder}) {
            button->setFlat(true);
            button->setCursor(Qt::PointingHandCursor);
            button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
        }
        layout->addStretch();
        layout->addWidget(title, 0, Qt::AlignHCenter);
        layout->addWidget(description, 0, Qt::AlignHCenter);
        layout->addSpacing(6);
        layout->addWidget(m_newFile, 0, Qt::AlignHCenter);
        layout->addWidget(m_openFile, 0, Qt::AlignHCenter);
        layout->addWidget(m_openFolder, 0, Qt::AlignHCenter);
        layout->addStretch();
        updateEmptyState();
    }
    FileTabBar *fileTabBar() const { return static_cast<FileTabBar *>(tabBar()); }
    void setDropHandler(FileTabBar::DropHandler handler)
    {
        m_dropHandler = std::move(handler);
        fileTabBar()->setDropHandler(m_dropHandler);
    }
    void setEmptyActions(std::function<void()> newFile, std::function<void()> openFile,
                         std::function<void()> openFolder)
    {
        connect(m_newFile, &QPushButton::clicked, this, std::move(newFile));
        connect(m_openFile, &QPushButton::clicked, this, std::move(openFile));
        connect(m_openFolder, &QPushButton::clicked, this, std::move(openFolder));
    }

protected:
    void tabInserted(int index) override
    {
        QTabWidget::tabInserted(index);
        updateEmptyState();
    }

    void tabRemoved(int index) override
    {
        QTabWidget::tabRemoved(index);
        updateEmptyState();
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QTabWidget::resizeEvent(event);
        m_emptyState->setGeometry(rect());
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasFormat(editorTabMimeType)) event->acceptProposedAction();
        else QTabWidget::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event->mimeData()->hasFormat(editorTabMimeType) && m_dropHandler) {
            m_dropHandler(QString::fromUtf8(event->mimeData()->data(editorTabMimeType)));
            event->acceptProposedAction();
            return;
        }
        QTabWidget::dropEvent(event);
    }

private:
    void updateEmptyState()
    {
        const bool empty = count() == 0;
        tabBar()->setVisible(!empty);
        m_emptyState->setVisible(empty);
        if (empty) m_emptyState->raise();
    }

    FileTabBar::DropHandler m_dropHandler;
    QWidget *m_emptyState = nullptr;
    QPushButton *m_newFile = nullptr;
    QPushButton *m_openFile = nullptr;
    QPushButton *m_openFolder = nullptr;
};
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_tabs(new FileTabWidget(this))
    , m_activeTabs(m_tabs)
    , m_editorSplitter(new QSplitter(Qt::Horizontal, this))
    , m_projectExplorer(new ProjectExplorer(this))
    , m_languageManager(new LanguageManager(this))
    , m_terminal(new TerminalWidget(this))
    , m_terminalTabs(new QTabWidget(this))
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(tr("Native Studio"));
    resize(1200, 760);
    setAcceptDrops(true);
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks
                   | QMainWindow::AllowTabbedDocks);

    m_tabs->setObjectName(QStringLiteral("editorTabs"));
    configureEditorGroup(m_tabs);
    m_editorSplitter->setObjectName(QStringLiteral("editorSplitter"));
    m_editorSplitter->addWidget(m_tabs);
    m_editorSplitter->installEventFilter(this);
    {
        auto *central = new QWidget(this);
        central->setObjectName(QStringLiteral("editorArea"));
        auto *centralLayout = new QVBoxLayout(central);
        centralLayout->setContentsMargins(0, 0, 0, 0);
        centralLayout->setSpacing(0);
        m_breadcrumbBar = new QWidget(central);
        m_breadcrumbBar->setObjectName(QStringLiteral("breadcrumbBar"));
        m_breadcrumbBar->setAttribute(Qt::WA_StyledBackground, true);
        auto *crumbLayout = new QHBoxLayout(m_breadcrumbBar);
        crumbLayout->setContentsMargins(12, 3, 12, 3);
        m_breadcrumbLabel = new QLabel(m_breadcrumbBar);
        m_breadcrumbLabel->setObjectName(QStringLiteral("breadcrumbLabel"));
        m_breadcrumbLabel->setTextFormat(Qt::RichText);
        m_breadcrumbLabel->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
        crumbLayout->addWidget(m_breadcrumbLabel, 1);
        m_breadcrumbBar->setVisible(false);
        centralLayout->addWidget(m_breadcrumbBar);
        centralLayout->addWidget(m_editorSplitter, 1);
        setCentralWidget(central);
        m_breadcrumbTimer = new QTimer(this);
        m_breadcrumbTimer->setSingleShot(true);
        m_breadcrumbTimer->setInterval(250);
        connect(m_breadcrumbTimer, &QTimer::timeout, this, [this] {
            m_breadcrumbRevision = -1;
            updateBreadcrumbs();
        });
        connect(m_breadcrumbLabel, &QLabel::linkActivated, this, [this](const QString &link) {
            if (!link.startsWith(QStringLiteral("line:"))) return;
            if (auto *editor = currentEditor()) {
                revealExtensionLocation(editor->filePath(), link.mid(5).toInt());
            }
        });
    }

    m_dockDropOverlay = new DockDropOverlay(this);

    connect(m_projectExplorer, &ProjectExplorer::fileActivated, this, &MainWindow::openFile);
    connect(m_projectExplorer, &ProjectExplorer::openFolderRequested, this, &MainWindow::chooseProject);
    connect(m_projectExplorer, &ProjectExplorer::closeFolderRequested, this, &MainWindow::closeProject);

    m_projectExplorerDock = new QDockWidget(tr("EXPLORER"), this);
    m_projectExplorerDock->setObjectName(QStringLiteral("projectExplorerDock"));
    m_projectExplorerDock->toggleViewAction()->setObjectName(QStringLiteral("toggleExplorerAction"));
    m_projectExplorerDock->toggleViewAction()->setText(tr("Explorer"));
    m_projectExplorerDock->setWidget(m_projectExplorer);
    m_projectExplorerDock->setMinimumWidth(260);
    configureDockWidget(m_projectExplorerDock);
    addDockWidget(Qt::LeftDockWidgetArea, m_projectExplorerDock);

    m_terminalDock = new QDockWidget(tr("TERMINAL"), this);
    m_terminalDock->setObjectName(QStringLiteral("terminalDock"));
    m_terminalTabs->setObjectName(QStringLiteral("terminalTabs"));
    m_terminalTabs->setDocumentMode(true);
    m_terminalTabs->setTabsClosable(false);
    m_terminalTabs->addTab(m_terminal, tr("Terminal 1"));
    m_terminalTerminateButton = new QToolButton(m_terminalTabs);
    m_terminalTerminateButton->setObjectName(QStringLiteral("terminateTerminalButton"));
    m_terminalTerminateButton->setText({});
    m_terminalTerminateButton->setToolTip(tr("Terminate the running program or shell"));
    m_terminalTerminateButton->setAccessibleName(tr("Terminate"));
    m_terminalTerminateButton->setFocusPolicy(Qt::NoFocus);
    m_terminalTerminateButton->setCursor(Qt::PointingHandCursor);
    m_terminalTerminateButton->setFixedSize(12, 12);
    m_terminalTerminateButton->setEnabled(false);
    m_terminalTabs->setCornerWidget(m_terminalTerminateButton, Qt::TopRightCorner);
    connect(m_terminalTerminateButton, &QToolButton::clicked, this, [this] {
        if (m_terminal) m_terminal->terminateActiveProcess();
    });
    connectTerminal(m_terminal);
    connect(m_terminalTabs, &QTabWidget::currentChanged, this, [this](int index) {
        if (auto *terminal = qobject_cast<TerminalWidget *>(m_terminalTabs->widget(index)))
            m_terminal = terminal;
        m_terminalTerminateButton->setEnabled(m_terminal && m_terminal->canTerminate());
    });
    m_terminalDock->setWidget(m_terminalTabs);
    m_terminalDock->setMinimumHeight(160);
    configureDockWidget(m_terminalDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_terminalDock);

    m_problemsTree = new QTreeWidget(this);
    m_problemsTree->setObjectName(QStringLiteral("problemsTree"));
    m_problemsTree->setColumnCount(3);
    m_problemsTree->setHeaderLabels({tr("Severity"), tr("Location"), tr("Message")});
    m_problemsTree->setRootIsDecorated(false);
    m_problemsTree->setAlternatingRowColors(true);
    m_problemsTree->header()->setStretchLastSection(true);
    m_problemsTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_problemsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_problemsDock = new QDockWidget(tr("PROBLEMS"), this);
    m_problemsDock->setObjectName(QStringLiteral("problemsDock"));
    m_problemsDock->setWidget(m_problemsTree);
    m_problemsDock->setMinimumHeight(140);
    configureDockWidget(m_problemsDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_problemsDock);
    tabifyDockWidget(m_terminalDock, m_problemsDock);
    m_problemsDock->hide();
    m_outputView = new QPlainTextEdit(this);
    m_outputView->setObjectName(QStringLiteral("buildOutput"));
    m_outputView->setReadOnly(true);
    m_outputView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_outputView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_outputDock = new QDockWidget(tr("OUTPUT"), this);
    m_outputDock->setObjectName(QStringLiteral("outputDock"));
    m_outputDock->setWidget(m_outputView);
    m_outputDock->setMinimumHeight(140);
    configureDockWidget(m_outputDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_outputDock);
    tabifyDockWidget(m_problemsDock, m_outputDock);
    m_outputDock->hide();
    m_problemsTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_problemsTree, &QWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        auto *item = m_problemsTree->itemAt(position);
        if (!item || item->childCount() > 0) return;
        QMenu menu(this);
        QAction *fix = menu.addAction(tr("Quick Fix…"));
        if (menu.exec(m_problemsTree->viewport()->mapToGlobal(position)) != fix) return;
        const QString path = item->data(0, Qt::UserRole).toString();
        if (path.isEmpty()) return;
        openFile(path);
        if (auto *editor = currentEditor())
            showQuickFixes(editor, qMax(0, item->data(1, Qt::UserRole).toInt()));
    });
    connect(m_problemsTree, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item) {
        if (!item || item->childCount() > 0) return;
        const QString path = item->data(0, Qt::UserRole).toString();
        if (!path.isEmpty()) openFile(path);
        auto *editor = currentEditor();
        if (!editor) return;
        const QTextBlock block = editor->document()->findBlockByNumber(
            item->data(1, Qt::UserRole).toInt());
        if (!block.isValid()) return;
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + item->data(2, Qt::UserRole).toInt());
        editor->setTextCursor(cursor);
        editor->setFocus();
    });

    m_outlineTree = new QTreeWidget(this);
    m_outlineTree->setObjectName(QStringLiteral("outlineTree"));
    m_outlineTree->setHeaderLabels({tr("Symbol"), tr("Kind")});
    m_outlineDock = new QDockWidget(tr("OUTLINE"), this);
    m_outlineDock->setObjectName(QStringLiteral("outlineDock"));
    m_outlineDock->setWidget(m_outlineTree);
    configureDockWidget(m_outlineDock);
    addDockWidget(Qt::RightDockWidgetArea, m_outlineDock);
    m_outlineDock->hide();
    connect(m_outlineTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        auto *editor = currentEditor();
        if (!editor || !item) return;
        const QTextBlock block = editor->document()->findBlockByNumber(
            item->data(0, Qt::UserRole).toInt());
        if (!block.isValid()) return;
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + item->data(1, Qt::UserRole).toInt());
        editor->setTextCursor(cursor);
        editor->setFocus();
    });

    createActions();
    createFindBar();
    applyStoredKeybindings();
    applyTheme();
    m_extensionManager = new ExtensionManager(this, m_extensionsMenu, this);
    connect(m_extensionManager, &ExtensionManager::editorDecorationsChanged, this,
            &MainWindow::applyExtensionDecorations);
    connect(this, &MainWindow::breakpointsChanged,
            m_extensionManager, &ExtensionManager::notifyBreakpointsChanged);
    m_cursorStatus = new QLabel(this);
    m_cursorStatus->setObjectName(QStringLiteral("cursorStatus"));
    statusBar()->addPermanentWidget(m_cursorStatus);
    const auto makeStatusButton = [this](const char *name, const QString &tip) {
        auto *button = new QToolButton(this);
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoRaise(true);
        button->setToolTip(tip);
        button->setCursor(Qt::PointingHandCursor);
        button->setVisible(false);
        statusBar()->addPermanentWidget(button);
        return button;
    };
    m_indentStatus = makeStatusButton("statusIndentation", tr("Select Indentation"));
    m_encodingStatus = makeStatusButton("statusEncoding", tr("Select File Encoding"));
    m_eolStatus = makeStatusButton("statusLineEnding", tr("Select End of Line Sequence"));
    m_languageStatus = makeStatusButton("statusLanguage", tr("Language"));
    m_updatesButton = makeStatusButton("statusUpdates", tr("Plugin and extension updates are available"));
    connect(m_updatesButton, &QToolButton::clicked, this, [this] {
        QMenu menu(this);
        QAction *plugins = menu.addAction(tr("Update plugins…"));
        QAction *extensions = menu.addAction(tr("Update extensions…"));
        const QAction *chosen = menu.exec(QCursor::pos());
        if (chosen == plugins) managePlugins();
        else if (chosen == extensions) showExtensionStore();
    });
    QTimer::singleShot(8000, this, [this] {
        QSettings settings;
        if (!settings.value(QStringLiteral("updates/autoCheck"), true).toBool()) return;
        const QString frequency = settings.value(QStringLiteral("updates/frequency"), QStringLiteral("daily")).toString();
        const qint64 hours = frequency == QLatin1String("startup") ? 0 : frequency == QLatin1String("weekly") ? 24 * 7 : 24;
        const QDateTime last = settings.value(QStringLiteral("updates/lastCheck")).toDateTime();
        if (last.isValid() && last.secsTo(QDateTime::currentDateTime()) < hours * 3600) return;
        checkForUpdates(false);
    });
    connect(m_indentStatus, &QToolButton::clicked, this, &MainWindow::showIndentationMenu);
    connect(m_encodingStatus, &QToolButton::clicked, this, &MainWindow::showEncodingMenu);
    connect(m_eolStatus, &QToolButton::clicked, this, &MainWindow::showLineEndingMenu);
    connect(m_languageStatus, &QToolButton::clicked, this, &MainWindow::showLanguageMenu);
    connect(m_languageManager, &LanguageManager::pluginLoaded,
            this, [this] {
        refreshLanguageFeatures();
        rebuildLanguageStatusWidgets();
    });
    connect(m_languageManager, &LanguageManager::loadingFinished, this, [this](int) {
        m_languageLoadingDone = true;
        updateStartupStatus();
    });
    connect(m_extensionManager, &ExtensionManager::loadingFinished, this, [this](int) {
        m_extensionLoadingDone = true;
        restoreSavedExtensionViews();
        updateStartupStatus();
    });
    statusBar()->showMessage(tr("Ready — loading language support and extensions…"));
    addEditor();
}

MainWindow::~MainWindow()
{
    if (m_tempEnvProcess) m_tempEnvProcess->kill();
    if (m_tempEnvDir) {
        const QString root = m_tempEnvDir->path();
        m_tempEnvDir->setAutoRemove(false);
        removeTreeForced(root);
    }
    m_tempEnvDir.reset();
    if (m_extensionManager) m_extensionManager->shutdown();
}

QTabWidget *MainWindow::editorTabs() const { return m_tabs; }
QTreeView *MainWindow::projectTree() const { return m_projectExplorer->treeView(); }
ProjectExplorer *MainWindow::projectExplorer() const { return m_projectExplorer; }
LanguageManager *MainWindow::languageManager() const { return m_languageManager; }
ExtensionManager *MainWindow::extensionManager() const { return m_extensionManager; }
TerminalWidget *MainWindow::terminal() const { return m_terminal; }
void MainWindow::restoreSessionDeferred() { QTimer::singleShot(0, this, &MainWindow::restoreSession); }
bool MainWindow::restoreWindowLayout()
{
    QSettings settings;
    if (!settings.contains(QStringLiteral("window/geometry"))) return false;
    const bool restored = restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    m_savedWindowState = settings.value(QStringLiteral("window/stateV2")).toByteArray();
    restoreState(m_savedWindowState);
    // Saved extension panels are re-opened whenever a previous window layout exists.
    m_windowLayoutRestored = true;
    return restored;
}

void MainWindow::startDeferredServices()
{
    if (m_servicesStarted) return;
    m_servicesStarted = true;
    m_terminal->startDeferred();
    m_languageManager->loadDefaultPluginsAsync();
    m_extensionManager->loadDefaultExtensionsAsync();
}

void MainWindow::loadServicesNow()
{
    if (m_servicesStarted) return;
    m_servicesStarted = true;
    m_terminal->startDeferred();
    m_languageManager->loadDefaultPlugins();
    m_extensionManager->loadDefaultExtensions();
    m_languageLoadingDone = true;
    m_extensionLoadingDone = true;
    restoreSavedExtensionViews();
    updateStartupStatus();
}

void MainWindow::restoreSavedExtensionViews()
{
    if (!m_extensionLoadingDone || !m_windowLayoutRestored) return;
    const QStringList visibleViews = QSettings().value(
        QStringLiteral("window/visibleExtensionViews")).toStringList();
    QList<QDockWidget *> restoredDocks;
    for (const QString &viewId : visibleViews) {
        if (!showExtensionView(viewId)) continue;
        for (QDockWidget *dock : findChildren<QDockWidget *>())
            if (dock->property("extensionViewId").toString() == viewId)
                restoredDocks.push_back(dock);
    }
    for (QDockWidget *dock : restoredDocks) dock->show();
    // Bring back the tab that was in front, instead of whichever view was added last.
    for (const QString &name : QSettings().value(QStringLiteral("window/frontDocks")).toStringList())
        if (QDockWidget *dock = findChild<QDockWidget *>(name); dock && !dock->isHidden()) dock->raise();
}

void MainWindow::updateStartupStatus()
{
    if (!m_languageLoadingDone || !m_extensionLoadingDone) return;
    statusBar()->showMessage(tr("Ready — %1 language plugin(s), %2 native extension(s) loaded")
                                 .arg(m_languageManager->languages().size())
                                 .arg(m_extensionManager->loadedExtensions().size()), 3000);
    emit servicesLoaded();
}

QString MainWindow::activeFilePath() const
{
    const auto *editor = currentEditor();
    return editor ? editor->filePath() : QString{};
}
QString MainWindow::projectDirectory() const { return m_projectDirectory; }
bool MainWindow::activeDocumentModified() const
{
    const auto *editor = currentEditor();
    return editor && editor->document()->isModified();
}
QString MainWindow::activeDocumentText() const
{
    const auto *editor = currentEditor();
    return editor ? editor->toPlainText() : QString{};
}
void MainWindow::showExtensionMessage(const QString &message, int timeoutMs)
{
    statusBar()->showMessage(message, qMax(0, timeoutMs));
}
bool MainWindow::insertExtensionText(const QString &text)
{
    auto *editor = currentEditor();
    if (!editor) return false;
    QTextCursor cursor = editor->textCursor();
    cursor.insertText(text);
    editor->setTextCursor(cursor);
    editor->setFocus();
    return true;
}
bool MainWindow::replaceExtensionDocument(const QString &text)
{
    auto *editor = currentEditor();
    if (!editor) return false;
    // Replace only what differs, line by line, through a separate cursor: the editor's own cursor and
    // scroll position stay where they were (formatting on save must not jump to the end of the file).
    const QString incoming = QString(text).replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    const QString current = editor->toPlainText();
    if (current == incoming) return true;
    const QStringList oldLines = current.split(QLatin1Char('\n'));
    const QStringList newLines = incoming.split(QLatin1Char('\n'));
    QTextDocument *document = editor->document();
    const int savedLine = editor->textCursor().blockNumber();
    const int savedColumn = editor->textCursor().positionInBlock();
    const int savedPosition = editor->textCursor().position();
    int spanStart = 0;
    int spanEnd = 0;
    QTextCursor edit(document);
    edit.beginEditBlock();
    if (oldLines.size() == newLines.size()) {
        for (int line = static_cast<int>(oldLines.size()) - 1; line >= 0; --line) {      // bottom-up keeps positions valid
            const QString &before = oldLines.at(line);
            const QString &after = newLines.at(line);
            if (before == after) continue;
            int prefix = 0;
            const int limit = static_cast<int>(qMin(before.size(), after.size()));
            while (prefix < limit && before.at(prefix) == after.at(prefix)) ++prefix;
            int suffix = 0;
            while (suffix < limit - prefix && before.at(before.size() - 1 - suffix) == after.at(after.size() - 1 - suffix)) ++suffix;
            const int start = document->findBlockByNumber(line).position() + prefix;
            edit.setPosition(start);
            edit.setPosition(start + static_cast<int>(before.size()) - prefix - suffix, QTextCursor::KeepAnchor);
            edit.insertText(after.mid(prefix, static_cast<int>(after.size()) - prefix - suffix));
        }
    } else {
        // Line count changed: replace the span that differs (starting at a line start) and, if the cursor
        // was inside it, put the cursor back on the same line and column.
        int prefix = 0;
        const int limit = static_cast<int>(qMin(current.size(), incoming.size()));
        while (prefix < limit && current.at(prefix) == incoming.at(prefix)) ++prefix;
        while (prefix > 0 && current.at(prefix - 1) != QLatin1Char('\n')) --prefix;
        int suffix = 0;
        while (suffix < limit - prefix
               && current.at(current.size() - 1 - suffix) == incoming.at(incoming.size() - 1 - suffix)) ++suffix;
        spanStart = prefix;
        spanEnd = static_cast<int>(current.size()) - suffix;
        edit.setPosition(prefix);
        edit.setPosition(spanEnd, QTextCursor::KeepAnchor);
        edit.insertText(incoming.mid(prefix, static_cast<int>(incoming.size()) - prefix - suffix));
    }
    edit.endEditBlock();
    if (oldLines.size() != newLines.size() && savedPosition > spanStart && savedPosition < spanEnd) {
        const QTextBlock block = document->findBlockByNumber(qMin(savedLine, document->blockCount() - 1));
        QTextCursor restored(block);
        restored.setPosition(block.position() + qMin(savedColumn, block.length() - 1));
        editor->setTextCursor(restored);
    }
    return true;
}

bool MainWindow::revealExtensionLocation(const QString &path, int line)
{
    if (path.isEmpty() || line < 1) return false;
    openFile(path);
    auto *editor = currentEditor();
    if (!editor) return false;
    QTextBlock block = editor->document()->findBlockByNumber(line - 1);
    if (!block.isValid()) return false;
    QTextCursor cursor(block);
    editor->setTextCursor(cursor);
    editor->ensureCursorVisible();
    editor->setFocus();
    return true;
}
bool MainWindow::runExtensionProcess(const QString &program, const QStringList &arguments,
                                     const QString &workingDirectory)
{
    if (program.trimmed().isEmpty()) return false;
    m_terminalDock->show();
    m_terminalDock->raise();
    m_terminal->executeProgram(program, arguments,
        workingDirectory.isEmpty() ? m_projectDirectory : workingDirectory);
    return true;
}

bool MainWindow::showExtensionView(const QString &viewId)
{
    for (QDockWidget *dock : findChildren<QDockWidget *>()) {
        if (dock->property("extensionViewId").toString() != viewId) continue;
        // A view living in an editor tab is brought forward there, not as its hidden dock.
        for (auto it = m_dockedInEditor.cbegin(); it != m_dockedInEditor.cend(); ++it) {
            if (it.value() != dock) continue;
            for (QTabWidget *tabs : editorGroups()) {
                const int index = tabs->indexOf(it.key());
                if (index < 0) continue;
                tabs->setCurrentIndex(index);
                return true;
            }
        }
        // A view that opens in the editor area by default goes back there when it is opened again
        // after its tab was closed (it is hidden then); a dock the user placed on purpose stays put.
        ExtensionViewInfo existing;
        const bool editorDefault = m_extensionManager->viewInfo(viewId, &existing)
            && existing.defaultLocation == NS_VIEW_LOCATION_EDITOR;
        const bool wasHidden = dock->isHidden();
        dock->show();
        dock->raise();
        if (editorDefault && wasHidden) moveDockToEditor(dock);
        return true;
    }
    ExtensionViewInfo info;
    if (!m_extensionManager->viewInfo(viewId, &info)) return false;
    auto *dock = new QDockWidget(info.title, this);
    dock->setObjectName(info.dockObjectName);
    dock->setProperty("extensionViewId", viewId);
    configureDockWidget(dock);
    QWidget *view = m_extensionManager->createView(viewId, dock, m_projectDirectory);
    if (!view) {
        delete dock;
        return false;
    }
    // Extension views can demand a lot of height. Scroll instead of forcing the whole
    // window (and any stacked sidebar) to grow past the screen.
    auto *scroller = new QScrollArea(dock);
    scroller->setObjectName(QStringLiteral("extensionViewScroller"));
    scroller->setFrameShape(QFrame::NoFrame);
    scroller->setWidgetResizable(true);
    scroller->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroller->setMinimumSize(200, 120);
    scroller->setWidget(view);
    dock->setWidget(scroller);
    Qt::DockWidgetArea area = Qt::LeftDockWidgetArea;
    if (info.defaultLocation == NS_VIEW_LOCATION_RIGHT) area = Qt::RightDockWidgetArea;
    else if (info.defaultLocation == NS_VIEW_LOCATION_BOTTOM) area = Qt::BottomDockWidgetArea;
    // Do not use restoreDockWidget()/restoreState() for extension docks: Qt frees invalid
    // memory when a saved layout stacks them. Placement is stored by the IDE instead.
    // Views that default to the editor area always start there; a remembered side placement only
    // applies to views that default to a side or bottom dock.
    const QStringList saved = info.defaultLocation == NS_VIEW_LOCATION_EDITOR ? QStringList{}
        : QSettings().value(QStringLiteral("window/extensionPlacement/") + viewId).toStringList();
    bool placed = false;
    if (saved.size() == 4 && saved.at(3) == QStringLiteral("docked")) {
        const auto savedArea = static_cast<Qt::DockWidgetArea>(saved.at(0).toInt());
        if (savedArea == Qt::LeftDockWidgetArea || savedArea == Qt::RightDockWidgetArea
            || savedArea == Qt::BottomDockWidgetArea) {
            addDockWidget(savedArea, dock);
            QDockWidget *anchor = findChild<QDockWidget *>(saved.at(1));
            if (anchor && anchor != dock && !anchor->isFloating()
                && dockWidgetArea(anchor) == savedArea) {
                if (saved.at(2) == QStringLiteral("tab"))
                    tabifyDockWidget(anchor, dock);
                else if (saved.at(2) == QStringLiteral("above"))
                    splitDockWidget(dock, anchor, Qt::Vertical);
                else
                    splitDockWidget(anchor, dock, Qt::Vertical);
            }
            placed = true;
        }
    }
    if (!placed) addDockWidget(area, dock);
    dock->show();
    dock->raise();
    if (!placed && info.defaultLocation == NS_VIEW_LOCATION_EDITOR) moveDockToEditor(dock);
    return true;
}

void MainWindow::configureDockWidget(QDockWidget *dock)
{
    if (!dock) return;
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);
    // Native QDockWidget movement can re-enter the Windows move loop while extensions
    // rebuild their views. All movement is instead handled by DockTitleBar's Qt drag.
    dock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetFloatable);
    auto *titleBar = new DockTitleBar(
        dock,
        [this](QDockWidget *dragged) { beginDockDrag(dragged); },
        [this](QDockWidget *dragged, const QPoint &globalPosition) {
            updateDockDrag(dragged, globalPosition);
        },
        [this](QDockWidget *dragged, const QPoint &globalPosition, bool cancelled) {
            finishDockDrag(dragged, globalPosition, cancelled);
        });
    if (dock->objectName() != QStringLiteral("projectExplorerDock"))
        titleBar->setExpandHandler([this, dock] { moveDockToEditor(dock); });
    dock->setTitleBarWidget(titleBar);
}

void MainWindow::moveDockToEditor(QDockWidget *dock)
{
    QWidget *widget = dock ? dock->widget() : nullptr;
    if (!widget || m_dockedInEditor.contains(widget)) return;
    auto *placeholder = new QLabel(tr("Shown in the editor area — close that tab to bring it back."));
    placeholder->setAlignment(Qt::AlignCenter);
    placeholder->setWordWrap(true);
    dock->setWidget(placeholder);
    widget->setParent(nullptr);
    QTabWidget *tabs = m_activeTabs ? m_activeTabs : m_tabs;
    const int index = tabs->addTab(widget, dock->windowTitle());
    installTabCloseButton(tabs, index);
    m_dockedInEditor.insert(widget, dock);
    tabs->setCurrentIndex(index);
    dock->hide();
}

bool MainWindow::restoreDockedView(QWidget *widget)
{
    const auto it = m_dockedInEditor.find(widget);
    if (it == m_dockedInEditor.end()) return false;
    QDockWidget *dock = it.value();
    m_dockedInEditor.erase(it);
    // Closing the tab closes the view: it goes back into its (hidden) dock and stays closed until
    // it is opened again from its menu or command, instead of popping up wherever it was docked.
    if (dock) dock->setWidget(widget);
    return true;
}

void MainWindow::beginDockDrag(QDockWidget *dock)
{
    if (!dock || !m_dockDropOverlay) return;
    m_draggedDock = dock;
    m_dockDragOffset = QCursor::pos() - dock->mapToGlobal(QPoint());
    auto *overlay = static_cast<DockDropOverlay *>(m_dockDropOverlay);
    overlay->setPreview({});
    overlay->setGeometry(rect());
    overlay->show();
    overlay->raise();
}

void MainWindow::updateDockDrag(QDockWidget *dock, const QPoint &globalPosition)
{
    if (!dock || dock != m_draggedDock || !m_dockDropOverlay) return;
    if (dock->isFloating()) dock->move(globalPosition - m_dockDragOffset);
    const QPoint local = mapFromGlobal(globalPosition);
    auto *overlay = static_cast<DockDropOverlay *>(m_dockDropOverlay);
    overlay->setGeometry(rect());
    overlay->raise();
    overlay->setPreview(rect().contains(local) ? dockDropGeometry(local) : QRect{});
}

void MainWindow::finishDockDrag(QDockWidget *dock, const QPoint &globalPosition, bool cancelled)
{
    auto *overlay = static_cast<DockDropOverlay *>(m_dockDropOverlay);
    const bool hasZone = overlay && overlay->preview().isValid();
    if (overlay) {
        overlay->setPreview({});
        overlay->hide();
    }
    m_draggedDock = nullptr;
    if (!dock || cancelled) return;
    const QPoint local = mapFromGlobal(globalPosition);
    if (hasZone && rect().contains(local)) {
        placeDockWidget(dock, local);
    } else if (!rect().contains(local) && !dock->isFloating()) {
        dock->setFloating(true);
        dock->move(globalPosition - QPoint(qMax(40, dock->width() / 2), 18));
        dock->show();
        dock->raise();
    }
}

QDockWidget *MainWindow::dockAt(const QPoint &position, QDockWidget *exclude) const
{
    QDockWidget *target = nullptr;
    int smallestArea = std::numeric_limits<int>::max();
    for (QDockWidget *candidate : findChildren<QDockWidget *>()) {
        if (candidate == exclude || candidate->isFloating() || !candidate->isVisible()) continue;
        if (dockWidgetArea(candidate) == Qt::NoDockWidgetArea) continue;
        const QRect candidateRect(candidate->mapTo(
            const_cast<MainWindow *>(this), QPoint()), candidate->size());
        if (!candidateRect.contains(position)) continue;
        const int area = candidateRect.width() * candidateRect.height();
        if (area < smallestArea) {
            target = candidate;
            smallestArea = area;
        }
    }
    return target;
}

QRect MainWindow::dockDropGeometry(const QPoint &position) const
{
    QDockWidget *target = dockAt(position, m_draggedDock);
    if (target) {
        const QRect targetRect(target->mapTo(const_cast<MainWindow *>(this), QPoint()),
                               target->size());
        // Middle of a panel: join it as a tab. Thin top/bottom bands: stack above/below.
        const int band = qMax(24, targetRect.height() / 5);
        if (position.y() < targetRect.top() + band)
            return QRect(targetRect.left(), targetRect.top(), targetRect.width(), band);
        if (position.y() >= targetRect.bottom() - band)
            return QRect(targetRect.left(), targetRect.bottom() - band + 1,
                         targetRect.width(), band);
        return targetRect.adjusted(2, 2, -2, -2);
    }

    const int edge = qMax(90, width() / 6);
    if (position.x() <= edge) return QRect(0, menuBar()->height(), edge, height());
    if (position.x() >= width() - edge)
        return QRect(width() - edge, menuBar()->height(), edge, height());
    const int bottomEdge = qMax(90, height() / 6);
    if (position.y() >= height() - bottomEdge)
        return QRect(0, height() - bottomEdge, width(), bottomEdge);
    // Middle of the window: open the panel as a large tab in the editor area.
    const QRect editorArea(m_editorSplitter->mapTo(const_cast<MainWindow *>(this), QPoint()),
                           m_editorSplitter->size());
    return editorArea.contains(position) ? editorArea.adjusted(2, 2, -2, -2) : QRect{};
}

bool MainWindow::placeDockWidget(QDockWidget *dock, const QPoint &position)
{
    if (!dock) return false;
    QDockWidget *target = dockAt(position, dock);
    if (target) {
        const Qt::DockWidgetArea area = dockWidgetArea(target);
        const QRect targetRect(target->mapTo(this, QPoint()), target->size());
        const int band = qMax(24, targetRect.height() / 5);
        const bool above = position.y() < targetRect.top() + band;
        const bool below = position.y() >= targetRect.bottom() - band;
        addDockWidget(area, dock);
        if (above) splitDockWidget(dock, target, Qt::Vertical);
        else if (below) splitDockWidget(target, dock, Qt::Vertical);
        else tabifyDockWidget(target, dock);
    } else if (position.x() <= qMax(90, width() / 6)) {
        addDockWidget(Qt::LeftDockWidgetArea, dock);
    } else if (position.x() >= width() - qMax(90, width() / 6)) {
        addDockWidget(Qt::RightDockWidgetArea, dock);
    } else if (position.y() >= height() - qMax(90, height() / 6)) {
        addDockWidget(Qt::BottomDockWidgetArea, dock);
    } else if (QRect(m_editorSplitter->mapTo(this, QPoint()), m_editorSplitter->size()).contains(position)
               && dock->objectName() != QStringLiteral("projectExplorerDock")) {
        moveDockToEditor(dock);
        return true;
    } else {
        return false;
    }
    dock->show();
    dock->raise();
    return true;
}

void MainWindow::setExtensionFileDecorations(
    const QString &extensionId, const QList<ExplorerFileDecoration> &decorations)
{
    m_projectExplorer->setFileDecorations(extensionId, decorations);
}

void MainWindow::createActions()
{
    auto *fileMenu = menuBar()->addMenu(tr("&File"));
    auto *editMenu = menuBar()->addMenu(tr("&Edit"));
    auto *projectMenu = menuBar()->addMenu(tr("&Project"));
    auto *terminalMenu = menuBar()->addMenu(tr("&Terminal"));
    auto *pluginsMenu = menuBar()->addMenu(tr("&Plugins"));
    m_extensionsMenu = menuBar()->addMenu(tr("&Extensions"));
    auto *runMenu = menuBar()->addMenu(tr("&Run"));
    auto *viewMenu = menuBar()->addMenu(tr("&View"));
    auto *settingsMenu = menuBar()->addMenu(tr("&Settings"));
    // No separate toolbar: every file action lives in the File / Project / Run menus.
    auto addAction = [fileMenu](const QString &text, const QKeySequence &shortcut,
                                const auto &receiver, auto slot) {
        auto *action = fileMenu->addAction(text, receiver, slot);
        action->setShortcut(shortcut);
        return action;
    };
    auto *newAction = addAction(tr("&New"), QKeySequence::New, this, &MainWindow::createFile);
    newAction->setObjectName(QStringLiteral("newFileAction"));
    auto *openAction = addAction(tr("&Open File..."), QKeySequence::Open, this, &MainWindow::chooseFile);
    openAction->setObjectName(QStringLiteral("openFileAction"));
    fileMenu->addSeparator();
    auto *saveAction = addAction(tr("&Save"), QKeySequence::Save,
                                 this, &MainWindow::saveCurrentFile);
    saveAction->setObjectName(QStringLiteral("saveFileAction"));
    auto *saveAsAction = addAction(tr("Save &As..."), QKeySequence::SaveAs, this, &MainWindow::saveCurrentFileAs);
    saveAsAction->setObjectName(QStringLiteral("saveFileAsAction"));
    m_runAction = new QAction(createRunIcon(), tr("Run Current File"), this);
    connect(m_runAction, &QAction::triggered, this, &MainWindow::runCurrentFile);
    m_runAction->setObjectName(QStringLiteral("runCurrentFileAction"));
    m_runAction->setToolTip(tr("Run Current File (Ctrl+F5)"));
    m_runAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F5));
    m_runAction->setVisible(false);
    fileMenu->addSeparator();
    // Always available: the submenu lists the languages whose plugins can make a throwaway environment.
    m_tempEnvMenu = fileMenu->addMenu(tr("New Temporary Environment"));
    m_tempEnvMenu->setObjectName(QStringLiteral("newTemporaryEnvironmentMenu"));
    connect(m_tempEnvMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildTemporaryEnvironmentMenu);
    rebuildTemporaryEnvironmentMenu();
    m_tempEnvDeleteAction = fileMenu->addAction(tr("Delete Temporary Environment"), this, &MainWindow::deleteTemporaryEnvironment);
    m_tempEnvDeleteAction->setObjectName(QStringLiteral("deleteTemporaryEnvironmentAction"));
    m_tempEnvDeleteAction->setEnabled(false);
    fileMenu->addSeparator();
    auto *exitAction = fileMenu->addAction(tr("E&xit"), this, &QWidget::close);
    exitAction->setShortcut(QKeySequence::Quit);

    auto *findAction = editMenu->addAction(tr("&Find…"), this, &MainWindow::showFind);
    findAction->setObjectName(QStringLiteral("findAction"));
    findAction->setShortcut(QKeySequence::Find);
    auto *replaceAction = editMenu->addAction(tr("Find and &Replace…"), this,
                                               &MainWindow::showReplace);
    replaceAction->setObjectName(QStringLiteral("replaceAction"));
    replaceAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));
    auto *findNextAction = editMenu->addAction(tr("Find Next"), this, &MainWindow::findNext);
    findNextAction->setObjectName(QStringLiteral("findNextAction"));
    findNextAction->setShortcut(QKeySequence::FindNext);
    auto *findPreviousAction = editMenu->addAction(tr("Find Previous"), this,
                                                   &MainWindow::findPrevious);
    findPreviousAction->setObjectName(QStringLiteral("findPreviousAction"));
    findPreviousAction->setShortcut(QKeySequence::FindPrevious);

    auto *openProjectAction = projectMenu->addAction(tr("&Open Folder..."), this, &MainWindow::chooseProject);
    openProjectAction->setObjectName(QStringLiteral("openProjectAction"));
    openProjectAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m_closeProjectAction = projectMenu->addAction(
        tr("Close Folder"), this, &MainWindow::closeProject);
    m_closeProjectAction->setObjectName(QStringLiteral("closeProjectAction"));
    m_closeProjectAction->setEnabled(false);
    auto *quickOpenAction = projectMenu->addAction(tr("Quick Open…"), this, &MainWindow::quickOpen);
    quickOpenAction->setObjectName(QStringLiteral("quickOpenAction"));
    quickOpenAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+P")));
    auto *searchAction = projectMenu->addAction(tr("Search in Files…"), this, &MainWindow::showProjectSearch);
    searchAction->setObjectName(QStringLiteral("projectSearchAction"));
    searchAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    pluginsMenu->addAction(tr("Plugin Explorer…"), this, &MainWindow::managePlugins);
    pluginsMenu->addAction(tr("Check for Updates…"), this, [this] { checkForUpdates(true); })
        ->setObjectName(QStringLiteral("checkForUpdatesAction"));
    pluginsMenu->addAction(tr("Rescan Language Plugins"), this, &MainWindow::reloadLanguagePlugins);
    auto *extensionStoreAction = m_extensionsMenu->addAction(
        tr("Extension Store…"), this, &MainWindow::showExtensionStore);
    extensionStoreAction->setObjectName(QStringLiteral("extensionStoreAction"));
    auto *manageExtensionsAction = m_extensionsMenu->addAction(
        tr("Manage Installed Extensions…"), this, &MainWindow::manageExtensions);
    manageExtensionsAction->setObjectName(QStringLiteral("manageExtensionsAction"));
    m_extensionsMenu->addSeparator();
    runMenu->addAction(m_runAction);
    // Run lives at the end of the editor tab bar, like the other editor actions (see addEditorTitleAction).
    addEditorTitleAction(m_runAction);
    m_buildAction = runMenu->addAction(tr("Build Current File"), this, &MainWindow::buildCurrentFile);
    m_buildAction->setObjectName(QStringLiteral("buildCurrentFileAction"));
    m_buildAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+B")));
    m_buildAction->setEnabled(false);
    runMenu->addSeparator();
    auto *runTaskAction = runMenu->addAction(tr("Run Task…"), this, &MainWindow::runProjectTask);
    runTaskAction->setObjectName(QStringLiteral("runTaskAction"));
    runTaskAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+T")));
    m_terminateTaskAction = runMenu->addAction(tr("Terminate Running Task"), this, &MainWindow::terminateTask);
    m_terminateTaskAction->setObjectName(QStringLiteral("terminateTaskAction"));
    m_terminateTaskAction->setEnabled(false);
    runMenu->addAction(tr("Configure Tasks…"), this, &MainWindow::configureTasks)
        ->setObjectName(QStringLiteral("configureTasksAction"));
    viewMenu->addAction(m_projectExplorerDock->toggleViewAction());
    viewMenu->addAction(m_terminalDock->toggleViewAction());
    viewMenu->addAction(m_problemsDock->toggleViewAction());
    viewMenu->addAction(m_outlineDock->toggleViewAction());
    m_splitEditorAction = viewMenu->addAction(tr("Split Editor Right"));
    m_splitEditorAction->setObjectName(QStringLiteral("splitEditorAction"));
    m_splitEditorAction->setCheckable(true);
    m_splitEditorAction->setChecked(m_secondaryTabs != nullptr);
    m_splitEditorAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+\\")));
    connect(m_splitEditorAction, &QAction::toggled, this, &MainWindow::setEditorSplit);
    viewMenu->addSeparator();
    // Quick switches for the Git decorations in the editor (the same settings as Settings > Text Editor).
    const auto gitToggle = [this, viewMenu](const QString &text, const char *name, const QString &key, bool fallback) {
        QAction *action = viewMenu->addAction(text);
        action->setObjectName(QString::fromLatin1(name));
        action->setCheckable(true);
        action->setChecked(QSettings().value(key, fallback).toBool());
        connect(action, &QAction::toggled, this, [this, key](bool on) {
            QSettings().setValue(key, on);
            for (QTabWidget *tabs : editorGroups())
                for (int index = 0; index < tabs->count(); ++index)
                    if (auto *editor = editorAt(tabs, index)) editor->reloadSettings();
        });
        return action;
    };
    m_gitMarkersAction = gitToggle(tr("Git Change Markers"), "toggleGitMarkersAction",
                                   QStringLiteral("extensions/settings/dev.nativestudio.git/change_markers"), true);
    m_gitMarkersAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+M")));
    m_gitBlameAction = gitToggle(tr("Git Blame on Current Line"), "toggleGitBlameAction",
                                 QStringLiteral("extensions/settings/dev.nativestudio.git/inline_blame"), false);
    m_gitBlameAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+B")));
    viewMenu->addSeparator();
    auto *paletteAction = viewMenu->addAction(tr("Command Palette…"), this,
                                              &MainWindow::showCommandPalette);
    paletteAction->setObjectName(QStringLiteral("commandPaletteAction"));
    paletteAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    auto *resetLayoutAction = viewMenu->addAction(tr("Reset Layout"), this, &MainWindow::resetLayout);
    resetLayoutAction->setObjectName(QStringLiteral("resetLayoutAction"));
    editMenu->addSeparator();
    const auto editorAction = [this, editMenu](const QString &text, const char *name,
                                               const QList<QKeySequence> &keys,
                                               std::function<void(CodeEditor *)> work) {
        QAction *action = editMenu->addAction(text, this, [this, work] {
            if (auto *editor = currentEditor()) work(editor);
        });
        action->setObjectName(QString::fromLatin1(name));
        action->setShortcuts(keys);
        return action;
    };
    editorAction(tr("Quick Fix…"), "quickFixAction", {QKeySequence(QStringLiteral("Ctrl+."))},
                 [this](CodeEditor *e) { showQuickFixes(e, e->textCursor().blockNumber()); });
    editMenu->addSeparator();
    editorAction(tr("Add Next Occurrence"), "addNextOccurrenceAction", {QKeySequence(QStringLiteral("Ctrl+D"))},
                 [](CodeEditor *e) { e->addNextOccurrence(); });
    editorAction(tr("Select All Occurrences"), "selectAllOccurrencesAction",
                 {QKeySequence(QStringLiteral("Ctrl+Shift+L"))}, [](CodeEditor *e) { e->selectAllOccurrences(); });
    editorAction(tr("Add Cursor Above"), "addCursorAboveAction", {QKeySequence(QStringLiteral("Ctrl+Alt+Up"))},
                 [](CodeEditor *e) { e->addCursorVertically(-1); });
    editorAction(tr("Add Cursor Below"), "addCursorBelowAction", {QKeySequence(QStringLiteral("Ctrl+Alt+Down"))},
                 [](CodeEditor *e) { e->addCursorVertically(1); });
    editMenu->addSeparator();
    editorAction(tr("Move Line Up"), "moveLineUpAction", {QKeySequence(QStringLiteral("Alt+Up"))},
                 [](CodeEditor *e) { e->moveLines(-1); });
    editorAction(tr("Move Line Down"), "moveLineDownAction", {QKeySequence(QStringLiteral("Alt+Down"))},
                 [](CodeEditor *e) { e->moveLines(1); });
    editorAction(tr("Duplicate Line"), "duplicateLineAction",
                 {QKeySequence(QStringLiteral("Shift+Alt+Down"))}, [](CodeEditor *e) { e->duplicateLines(); });
    editorAction(tr("Delete Line"), "deleteLineAction", {QKeySequence(QStringLiteral("Ctrl+Shift+K"))},
                 [](CodeEditor *e) { e->deleteLines(); });
    editorAction(tr("Toggle Line Comment"), "toggleCommentAction", {QKeySequence(QStringLiteral("Ctrl+/"))},
                 [](CodeEditor *e) { e->toggleComment(); });
    editorAction(tr("Indent Selection"), "indentSelectionAction", {QKeySequence(QStringLiteral("Ctrl+]"))},
                 [](CodeEditor *e) { e->indentSelection(); });
    editorAction(tr("Outdent Selection"), "outdentSelectionAction", {QKeySequence(QStringLiteral("Ctrl+["))},
                 [](CodeEditor *e) { e->outdentSelection(); });
    editMenu->addSeparator();
    editorAction(tr("Fold"), "foldAction",
                 {QKeySequence(QStringLiteral("Ctrl+Shift+[")), QKeySequence(QStringLiteral("Ctrl+Shift+{"))},
                 [](CodeEditor *e) { e->foldAtCursor(); });
    editorAction(tr("Unfold"), "unfoldAction",
                 {QKeySequence(QStringLiteral("Ctrl+Shift+]")), QKeySequence(QStringLiteral("Ctrl+Shift+}"))},
                 [](CodeEditor *e) { e->unfoldAtCursor(); });
    editorAction(tr("Fold All"), "foldAllAction", {QKeySequence(QStringLiteral("Ctrl+K, Ctrl+0"))},
                 [](CodeEditor *e) { e->foldAll(); });
    editorAction(tr("Unfold All"), "unfoldAllAction", {QKeySequence(QStringLiteral("Ctrl+K, Ctrl+J"))},
                 [](CodeEditor *e) { e->unfoldAll(); });
    {
        auto *symbolFile = editMenu->addAction(tr("Go to Symbol in File…"), this,
                                               [this] { showSymbolPicker(false); });
        symbolFile->setObjectName(QStringLiteral("goToSymbolInFileAction"));
        symbolFile->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
        auto *symbolProject = editMenu->addAction(tr("Go to Symbol in Project…"), this,
                                                  [this] { showSymbolPicker(true); });
        symbolProject->setObjectName(QStringLiteral("goToSymbolInProjectAction"));
        symbolProject->setShortcut(QKeySequence(QStringLiteral("Ctrl+T")));
        auto *rename = editMenu->addAction(tr("Rename Symbol…"), this, &MainWindow::renameSymbol);
        rename->setObjectName(QStringLiteral("renameSymbolAction"));
        rename->setShortcut(QKeySequence(Qt::Key_F2));
    }
    auto *definitionAction = editMenu->addAction(tr("Go to Definition"), this, [this] {
        if (auto *editor = currentEditor()) editor->requestDefinitionAtCursor();
    });
    definitionAction->setObjectName(QStringLiteral("goToDefinitionAction"));
    definitionAction->setShortcut(QKeySequence(Qt::Key_F12));
    auto *newTerminalAction = terminalMenu->addAction(tr("New Terminal"), this, &MainWindow::newTerminal);
    newTerminalAction->setObjectName(QStringLiteral("newTerminalAction"));
    newTerminalAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+`")));
#ifdef Q_OS_WIN
    auto *powerShellAction = terminalMenu->addAction(tr("New PowerShell Terminal"),
                                                     this, &MainWindow::newPowerShellTerminal);
    powerShellAction->setObjectName(QStringLiteral("newPowerShellTerminalAction"));
#endif
    auto *preferencesAction = settingsMenu->addAction(tr("Preferences…"), this, [this] {
        SettingsDialog dialog(m_languageManager, m_extensionManager, this);
        connect(&dialog, &SettingsDialog::checkForUpdatesRequested, this, [this] {
            QTimer::singleShot(0, this, [this] { checkForUpdates(true); });
        });
        // Importing settings closes the dialog without accepting, so always re-apply.
        dialog.exec();
        applySettings();
    });
    preferencesAction->setObjectName(QStringLiteral("preferencesAction"));
    auto *keybindingsAction = settingsMenu->addAction(tr("Keyboard Shortcuts…"),
                                                       this, &MainWindow::showKeybindings);
    keybindingsAction->setObjectName(QStringLiteral("keybindingsAction"));
    keybindingsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+K, Ctrl+S")));
}

void MainWindow::createFindBar()
{
    m_findBar = new QFrame(m_editorSplitter);
    m_findBar->setObjectName(QStringLiteral("findReplaceBar"));
    m_findBar->setFixedWidth(430);
    m_findBar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
    auto *panelLayout = new QVBoxLayout(m_findBar);
    panelLayout->setContentsMargins(7, 7, 7, 7);
    panelLayout->setSpacing(5);

    auto *findRow = new QHBoxLayout;
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(4);
    auto *toggleReplace = new QToolButton(m_findBar);
    toggleReplace->setObjectName(QStringLiteral("toggleReplaceButton"));
    toggleReplace->setText(QStringLiteral("›"));
    toggleReplace->setToolTip(tr("Toggle Replace"));
    toggleReplace->setCheckable(true);
    toggleReplace->setAutoRaise(true);
    m_findText = new QLineEdit(m_findBar);
    m_findText->setObjectName(QStringLiteral("findText"));
    m_findText->setPlaceholderText(tr("Find"));
    m_findText->setClearButtonEnabled(true);
    m_findCaseSensitive = new QToolButton(m_findBar);
    m_findCaseSensitive->setObjectName(QStringLiteral("findCaseSensitive"));
    m_findCaseSensitive->setText(tr("Aa"));
    m_findCaseSensitive->setToolTip(tr("Match Case"));
    m_findCaseSensitive->setCheckable(true);
    m_findCaseSensitive->setAutoRaise(true);
    const auto makeActionButton = [this](QAction *action, const QString &text,
                                         const QString &tooltip) {
        auto *button = new QToolButton(m_findBar);
        action->setText(text);
        action->setToolTip(tooltip);
        button->setDefaultAction(action);
        button->setAutoRaise(true);
        return button;
    };
    auto *previous = new QAction(this);
    previous->setObjectName(QStringLiteral("findPreviousButton"));
    connect(previous, &QAction::triggered, this, &MainWindow::findPrevious);
    auto *next = new QAction(this);
    next->setObjectName(QStringLiteral("findNextButton"));
    connect(next, &QAction::triggered, this, &MainWindow::findNext);
    auto *close = new QAction(this);
    close->setObjectName(QStringLiteral("closeFindButton"));
    connect(close, &QAction::triggered, m_findBar, &QWidget::hide);
    findRow->addWidget(toggleReplace);
    findRow->addWidget(m_findText, 1);
    findRow->addWidget(m_findCaseSensitive);
    findRow->addWidget(makeActionButton(previous, QStringLiteral("↑"), tr("Previous Match")));
    findRow->addWidget(makeActionButton(next, QStringLiteral("↓"), tr("Next Match")));
    findRow->addWidget(makeActionButton(close, QStringLiteral("×"), tr("Close")));
    panelLayout->addLayout(findRow);

    m_replaceRow = new QWidget(m_findBar);
    auto *replaceLayout = new QHBoxLayout(m_replaceRow);
    replaceLayout->setContentsMargins(25, 0, 0, 0);
    replaceLayout->setSpacing(4);
    m_replaceText = new QLineEdit(m_replaceRow);
    m_replaceText->setObjectName(QStringLiteral("replaceText"));
    m_replaceText->setPlaceholderText(tr("Replace"));
    m_replaceText->setClearButtonEnabled(true);
    auto *replace = new QAction(this);
    replace->setObjectName(QStringLiteral("replaceCurrentButton"));
    connect(replace, &QAction::triggered, this, &MainWindow::replaceCurrent);
    auto *replaceEvery = new QAction(this);
    replaceEvery->setObjectName(QStringLiteral("replaceAllButton"));
    connect(replaceEvery, &QAction::triggered, this, &MainWindow::replaceAll);
    replaceLayout->addWidget(m_replaceText, 1);
    replaceLayout->addWidget(makeActionButton(replace, QStringLiteral("↪"), tr("Replace")));
    replaceLayout->addWidget(makeActionButton(replaceEvery, QStringLiteral("⇉"), tr("Replace All")));
    panelLayout->addWidget(m_replaceRow);
    connect(toggleReplace, &QToolButton::toggled, this, [this, toggleReplace](bool visible) {
        toggleReplace->setText(visible ? QStringLiteral("⌄") : QStringLiteral("›"));
        setFindReplaceVisible(visible);
    });
    connect(m_findText, &QLineEdit::returnPressed, this, &MainWindow::findNext);
    connect(m_replaceText, &QLineEdit::returnPressed, this, &MainWindow::replaceCurrent);
    auto *escape = new QAction(m_findBar);
    escape->setShortcut(QKeySequence(Qt::Key_Escape));
    escape->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_findBar->addAction(escape);
    connect(escape, &QAction::triggered, m_findBar, &QWidget::hide);
    m_replaceRow->hide();
    m_findBar->hide();
}

void MainWindow::positionFindBar()
{
    if (!m_findBar || !m_editorSplitter) return;
    QTabWidget *tabs = m_activeTabs ? m_activeTabs : m_tabs;
    if (!tabs) return;
    const QPoint topRight = tabs->mapTo(m_editorSplitter, QPoint(tabs->width(), 0));
    const int x = qMax(8, topRight.x() - m_findBar->width() - 12);
    const int y = qMax(8, topRight.y() + (tabs->tabBar()->isVisible()
        ? tabs->tabBar()->height() + 6 : 12));
    m_findBar->adjustSize();
    m_findBar->move(x, y);
    m_findBar->raise();
}

void MainWindow::setFindReplaceVisible(bool visible)
{
    m_replaceRow->setVisible(visible);
    m_findBar->adjustSize();
    positionFindBar();
}

void MainWindow::showFind()
{
    if (!currentEditor()) return;
    if (auto *toggle = m_findBar->findChild<QToolButton *>(
            QStringLiteral("toggleReplaceButton"))) toggle->setChecked(false);
    m_findBar->show();
    setFindReplaceVisible(false);
    if (auto *editor = currentEditor(); editor && editor->textCursor().hasSelection())
        m_findText->setText(editor->textCursor().selectedText());
    positionFindBar();
    m_findText->selectAll();
    m_findText->setFocus();
}

void MainWindow::showReplace()
{
    showFind();
    if (!currentEditor()) return;
    if (auto *toggle = m_findBar->findChild<QToolButton *>(
            QStringLiteral("toggleReplaceButton"))) toggle->setChecked(true);
}

bool MainWindow::findText(bool backward)
{
    auto *editor = currentEditor();
    if (!editor || m_findText->text().isEmpty()) return false;
    QTextDocument::FindFlags flags;
    if (backward) flags |= QTextDocument::FindBackward;
    if (m_findCaseSensitive->isChecked()) flags |= QTextDocument::FindCaseSensitively;
    QTextCursor start = editor->textCursor();
    start.clearSelection();
    QTextCursor found = editor->document()->find(m_findText->text(), start, flags);
    if (found.isNull()) {
        QTextCursor wrap(editor->document());
        wrap.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        found = editor->document()->find(m_findText->text(), wrap, flags);
    }
    if (found.isNull()) {
        statusBar()->showMessage(tr("No matches for “%1”").arg(m_findText->text()), 2000);
        return false;
    }
    editor->setTextCursor(found);
    editor->ensureCursorVisible();
    return true;
}

void MainWindow::findNext() { findText(false); }
void MainWindow::findPrevious() { findText(true); }

void MainWindow::replaceCurrent()
{
    auto *editor = currentEditor();
    if (!editor) return;
    QTextCursor cursor = editor->textCursor();
    const Qt::CaseSensitivity sensitivity = m_findCaseSensitive->isChecked()
        ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (cursor.hasSelection()
        && cursor.selectedText().compare(m_findText->text(), sensitivity) == 0) {
        cursor.insertText(m_replaceText->text());
        editor->setTextCursor(cursor);
    }
    findNext();
}

void MainWindow::replaceAll()
{
    auto *editor = currentEditor();
    if (!editor || m_findText->text().isEmpty()) return;
    QTextDocument::FindFlags flags;
    if (m_findCaseSensitive->isChecked()) flags |= QTextDocument::FindCaseSensitively;
    QTextCursor transaction(editor->document());
    transaction.beginEditBlock();
    QTextCursor search(editor->document());
    int replacements = 0;
    while (true) {
        QTextCursor match = editor->document()->find(m_findText->text(), search, flags);
        if (match.isNull()) break;
        match.insertText(m_replaceText->text());
        search.setPosition(match.position());
        ++replacements;
    }
    transaction.endEditBlock();
    statusBar()->showMessage(tr("Replaced %1 occurrence(s)").arg(replacements), 2500);
}

void MainWindow::applyTheme()
{
    QSettings settings;
    QFont applicationFont = QApplication::font();
    applicationFont.setPointSize(qBound(8, settings.value(QStringLiteral("appearance/uiFontSize"),
                                                           applicationFont.pointSize()).toInt(), 20));
    QApplication::setFont(applicationFont);
    const bool light = settings.value(QStringLiteral("appearance/theme"),
                                      QStringLiteral("dark")).toString() == QStringLiteral("light");
    const QStringList preferredFonts{QStringLiteral("Segoe UI Variable Text"),
                                     QStringLiteral("Inter"), QStringLiteral("Segoe UI")};
    const QStringList installedFonts = QFontDatabase::families();
    for (const QString &family : preferredFonts) {
        if (installedFonts.contains(family)) {
            QFont modern = QApplication::font();
            modern.setFamily(family);
            QApplication::setFont(modern);
            break;
        }
    }
    QPalette palette;
    auto color = [light](const char *lightValue, const char *darkValue) {
        return QColor(QLatin1String(light ? lightValue : darkValue));
    };
    palette.setColor(QPalette::Window, color("#ffffff", "#0f1115"));
    palette.setColor(QPalette::WindowText, color("#344054", "#c9cfd9"));
    palette.setColor(QPalette::Base, color("#ffffff", "#0f1115"));
    palette.setColor(QPalette::AlternateBase, color("#f7f8fa", "#14171c"));
    palette.setColor(QPalette::Text, color("#101828", "#e6e9ef"));
    palette.setColor(QPalette::Button, color("#f7f8fa", "#1b1f26"));
    palette.setColor(QPalette::ButtonText, color("#344054", "#c9cfd9"));
    palette.setColor(QPalette::Highlight, color("#3b6cf6", "#3d63d6"));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::PlaceholderText, color("#98a2b3", "#5d6676"));
    QApplication::setPalette(palette);
    setStyleSheet(buildStyleSheet(light));
}

void MainWindow::applySettings()
{
    applyTheme();
    if (m_gitMarkersAction && m_gitBlameAction) {        // the menu mirrors Settings > Text Editor
        const QSignalBlocker markers(m_gitMarkersAction);
        const QSignalBlocker blame(m_gitBlameAction);
        m_gitMarkersAction->setChecked(QSettings().value(QStringLiteral("extensions/settings/dev.nativestudio.git/change_markers"), true).toBool());
        m_gitBlameAction->setChecked(QSettings().value(QStringLiteral("extensions/settings/dev.nativestudio.git/inline_blame"), false).toBool());
    }
    updateBreadcrumbs();
    m_terminal->reloadSettings();
    for (QTabWidget *tabs : editorGroups()) {
        for (int index = 0; index < tabs->count(); ++index) {
            if (auto *editor = editorAt(tabs, index)) {
                editor->reloadSettings();
                if (!editor->filePath().isEmpty()) {
                    editor->setSyntaxHighlighter(
                        m_languageManager->createHighlighter(editor->filePath(), editor->document()));
                }
            }
        }
    }
}

QList<QTabWidget *> MainWindow::editorGroups() const
{
    QList<QTabWidget *> groups{m_tabs};
    if (m_secondaryTabs) groups.push_back(m_secondaryTabs);
    return groups;
}

static void addToEditorActionBar(QToolBar *bar, QAction *action);

void MainWindow::configureEditorGroup(QTabWidget *tabs)
{
    tabs->setTabsClosable(false);
    tabs->setMovable(true);
    tabs->setDocumentMode(true);
    {   // The strip of buttons at the right end of the tab bar.
        auto *bar = new QToolBar(tabs);
        bar->setObjectName(QStringLiteral("editorActionBar"));
        bar->setMovable(false);
        bar->setIconSize(QSize(18, 18));
        bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bar->setStyleSheet(QStringLiteral(
            "QToolBar#editorActionBar { background: transparent; border: 0; padding: 0 6px; spacing: 2px; } "
            "QToolBar#editorActionBar QToolButton { padding: 2px 6px; border-radius: 4px; }"));
        for (const auto &action : m_editorTitleActions)
            if (action) addToEditorActionBar(bar, action);
        tabs->setCornerWidget(bar, Qt::TopRightCorner);
        m_editorActionBars.push_back(bar);
    }
    if (auto *fileTabs = dynamic_cast<FileTabWidget *>(tabs)) {
        fileTabs->fileTabBar()->setPathProvider([this, tabs](int index) {
            const auto *editor = editorAt(tabs, index);
            return editor ? editor->filePath() : QString{};
        });
        fileTabs->setDropHandler([this, tabs](const QString &path) {
            moveEditorToGroup(path, tabs);
        });
        fileTabs->setEmptyActions(
            [this, tabs] { m_activeTabs = tabs; createFile(); },
            [this, tabs] { m_activeTabs = tabs; chooseFile(); },
            [this, tabs] { m_activeTabs = tabs; chooseProject(); });
    }
    connect(tabs, &QTabWidget::currentChanged, this, [this, tabs] {
        scheduleSessionSave();
        if (m_extensionManager) {
            if (const auto *active = currentEditor())
                m_extensionManager->notifyEvent(NS_EVENT_ACTIVE_DOCUMENT_CHANGED, active->filePath(), {},
                                                m_projectDirectory);
        }
        if (tabs->currentIndex() >= 0) m_activeTabs = tabs;
        updateRunAction();
        updateProblems(currentEditor());
        updateOutline(currentEditor());
        updateLanguageStatusWidgets();
        updateFormatStatus();
        updateBreadcrumbs();
        if (m_findBar && m_findBar->isVisible()) positionFindBar();
    });
    connect(tabs->tabBar(), &QTabBar::tabBarClicked, this, [this, tabs] {
        m_activeTabs = tabs;
        updateFormatStatus();
    });
    connect(tabs, &QTabWidget::tabCloseRequested, this,
            [this, tabs](int index) { closeTabIn(tabs, index); });
}

CodeEditor *MainWindow::editorAt(QTabWidget *tabs, int index) const
{
    return tabs ? qobject_cast<CodeEditor *>(tabs->widget(index)) : nullptr;
}

void MainWindow::installTabCloseButton(QTabWidget *tabs, int index)
{
    auto *closeButton = new QToolButton(tabs->tabBar());
    closeButton->setObjectName(QStringLiteral("editorTabCloseButton"));
    closeButton->setText(QStringLiteral("\u00d7"));
    closeButton->setToolTip(tr("Close tab"));
    closeButton->setAccessibleName(tr("Close tab"));
    closeButton->setAutoRaise(true);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setFixedSize(18, 18);
    tabs->tabBar()->setTabButton(index, QTabBar::RightSide, closeButton);
    connect(closeButton, &QToolButton::clicked, this, [this, tabs, closeButton] {
        for (int tab = 0; tab < tabs->count(); ++tab) {
            if (tabs->tabBar()->tabButton(tab, QTabBar::RightSide) == closeButton) {
                closeTabIn(tabs, tab);
                return;
            }
        }
    });
}

CodeEditor *MainWindow::addEditor(const QString &title)
{
    QTabWidget *tabs = m_activeTabs ? m_activeTabs : m_tabs;
    auto *editor = new CodeEditor(tabs);
    editor->setAcceptDrops(false);
    editor->setCommentSyntaxProvider([this, editor] {
        return m_languageManager->commentSyntax(editor->filePath());
    });
    editor->setIndentationDeltaProvider([this, editor](const QString &lineText) {
        return m_languageManager->indentationDeltaAfterLine(editor->filePath(), lineText);
    });
    connectEditorToExtensions(editor);
    const int index = tabs->addTab(editor, title);
    installTabCloseButton(tabs, index);
    tabs->setCurrentIndex(index);
    connect(editor->document(), &QTextDocument::modificationChanged, this,
            [this, editor] { updateTabTitle(editor); });
    connect(editor, &CodeEditor::cursorPositionDescriptionChanged,
            m_cursorStatus, &QLabel::setText);
    connect(editor, &CodeEditor::cursorPositionChanged, this, [this, editor] {
        if (editor == currentEditor()) updateBreadcrumbs();
    });
    connect(editor->document(), &QTextDocument::contentsChanged, this, [this, editor] {
        if (editor == currentEditor() && m_breadcrumbTimer) m_breadcrumbTimer->start();
    });
    connect(editor, &CodeEditor::breakpointsChanged, this,
            [this, editor] { emit breakpointsChanged(editor->filePath()); });
    connect(editor, &CodeEditor::definitionRequested, this, &MainWindow::goToDefinition);
    connect(editor, &CodeEditor::documentFormatChanged, this, [this, editor] {
        if (editor == currentEditor()) updateFormatStatus();
    });
    auto *analysisTimer = new QTimer(editor);
    analysisTimer->setSingleShot(true);
    analysisTimer->setInterval(220);
    connect(editor, &QPlainTextEdit::textChanged, analysisTimer,
            [analysisTimer] { analysisTimer->start(); });
    connect(analysisTimer, &QTimer::timeout, this,
            [this, editor] { updateLanguageFeatures(editor); });
    auto *autoSaveTimer = new QTimer(editor);
    autoSaveTimer->setObjectName(QStringLiteral("autoSaveTimer"));
    autoSaveTimer->setSingleShot(true);
    connect(editor, &QPlainTextEdit::textChanged, autoSaveTimer, [editor, autoSaveTimer] {
        QSettings settings;
        if (!settings.value(QStringLiteral("editor/autoSave"), false).toBool()
            || editor->filePath().isEmpty()) {
            autoSaveTimer->stop();
            return;
        }
        autoSaveTimer->start(qBound(250,
            settings.value(QStringLiteral("editor/autoSaveDelayMs"), 1000).toInt(), 10000));
    });
    connect(autoSaveTimer, &QTimer::timeout, this, [this, editor] {
        if (editor == currentEditor() && editor->document()->isModified()
            && !editor->filePath().isEmpty()) saveEditor(editor);
    });
    editor->setFocus();
    updateRunAction();
    updateFormatStatus();
    return editor;
}

void MainWindow::createFile() { addEditor(); }

void MainWindow::chooseFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open File"), m_projectDirectory, tr("All Files (*)"));
    if (!path.isEmpty()) openFile(path);
}

void MainWindow::chooseProject()
{
    const QString directory = QFileDialog::getExistingDirectory(this, tr("Open Project"), m_projectDirectory);
    if (!directory.isEmpty()) openProject(directory);
}

void MainWindow::closeProject()
{
    if (m_projectDirectory.isEmpty()) return;
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (!confirmCloseEditor(editorAt(tabs, index))) return;

    for (QTabWidget *tabs : editorGroups()) {
        while (tabs->count() > 0) {
            QWidget *editor = tabs->widget(0);
            tabs->removeTab(0);
            if (restoreDockedView(editor)) continue;
            editor->deleteLater();
        }
    }
    if (m_secondaryTabs) {
        m_secondaryTabs->deleteLater();
        m_secondaryTabs = nullptr;
        updateSplitActionState();
    }
    m_activeTabs = m_tabs;
    m_projectDirectory.clear();
    m_projectExplorer->clearRootPath();
    if (m_projectSearch) m_projectSearch->setRootPath({});
    if (m_extensionManager) m_extensionManager->notifyProjectChanged({});
    if (m_closeProjectAction) m_closeProjectAction->setEnabled(false);
    if (m_findBar) m_findBar->hide();
    setWindowTitle(tr("Native Studio"));
    updateRunAction();
    updateProblems(nullptr);
    updateOutline(nullptr);
    if (m_cursorStatus) m_cursorStatus->clear();
    updateFormatStatus();
    updateLanguageStatusWidgets();
    statusBar()->showMessage(tr("Folder closed"), 2500);
}

void MainWindow::openProject(const QString &directory)
{
    const QFileInfo info(directory);
    if (!info.isDir()) return;
    m_projectDirectory = info.absoluteFilePath();
    m_projectExplorer->setRootPath(m_projectDirectory);
    for (int index = 0; index < m_terminalTabs->count(); ++index)
        if (auto *terminal = qobject_cast<TerminalWidget *>(m_terminalTabs->widget(index)))
            terminal->setWorkingDirectory(m_projectDirectory);
    if (m_projectSearch) m_projectSearch->setRootPath(m_projectDirectory);
    m_extensionManager->notifyProjectChanged(m_projectDirectory);
    if (m_closeProjectAction) m_closeProjectAction->setEnabled(true);
    setWindowTitle(tr("%1 — Native Studio").arg(info.fileName()));
    statusBar()->showMessage(tr("Opened project %1").arg(QDir::toNativeSeparators(m_projectDirectory)), 4000);
}

int MainWindow::findEditor(const QString &path) const
{
    const auto location = findEditorLocation(path);
    return location.first == m_tabs ? location.second : -1;
}

QPair<QTabWidget *, int> MainWindow::findEditorLocation(const QString &path) const
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    for (QTabWidget *tabs : editorGroups()) {
    for (int index = 0; index < tabs->count(); ++index) {
        const auto *editor = editorAt(tabs, index);
        if (editor && QFileInfo(editor->filePath()).canonicalFilePath() == canonical)
            return {tabs, index};
    }
    }
    return {nullptr, -1};
}

void MainWindow::openFile(const QString &path)
{
    const auto existing = findEditorLocation(path);
    if (existing.first) {
        m_activeTabs = existing.first;
        existing.first->setCurrentIndex(existing.second);
        return;
    }

    CodeEditor *editor = nullptr;
    QTabWidget *tabs = m_activeTabs ? m_activeTabs : m_tabs;
    if (tabs->count() == 1 && editorAt(tabs, 0) && editorAt(tabs, 0)->filePath().isEmpty()
        && !editorAt(tabs, 0)->document()->isModified() && editorAt(tabs, 0)->document()->isEmpty()) {
        editor = editorAt(tabs, 0);
    } else {
        editor = addEditor();
    }

    QString error;
    if (!editor->loadFromFile(path, &error)) {
        QMessageBox::critical(this, tr("Could Not Open File"), tr("%1\n\n%2").arg(path, error));
        if (editor->filePath().isEmpty() && editor->document()->isEmpty() && tabs->count() > 1) {
            tabs->removeTab(tabs->indexOf(editor));
            editor->deleteLater();
        }
        return;
    }
    editor->setSyntaxHighlighter(m_languageManager->createHighlighter(path, editor->document()));
    updateLanguageFeatures(editor);
    updateTabTitle(editor);
    updateRunAction();
    updateLanguageStatusWidgets();
    if (m_extensionManager) {
        editor->setExtensionDecorations(m_extensionManager->decorationsFor(editor->filePath()));
        m_extensionManager->notifyEvent(NS_EVENT_DOCUMENT_OPENED, editor->filePath(), editor->toPlainText(),
                                        m_projectDirectory);
    }
    statusBar()->showMessage(tr("%1 — %2")
                                 .arg(QDir::toNativeSeparators(path),
                                      m_languageManager->languageForFile(path)), 3000);
}

CodeEditor *MainWindow::currentEditor() const
{
    QTabWidget *tabs = m_activeTabs ? m_activeTabs : m_tabs;
    if (CodeEditor *editor = editorAt(tabs, tabs->currentIndex())) {
        m_lastEditor = editor;
        return editor;
    }
    // A dock view opened as a tab (dependency graph, preview...) is current: act on the last real editor.
    return m_lastEditor;
}
CodeEditor *MainWindow::editorAt(int index) const { return qobject_cast<CodeEditor *>(m_tabs->widget(index)); }

void MainWindow::updateTabTitle(CodeEditor *editor)
{
    QTabWidget *owner = nullptr;
    int index = -1;
    for (QTabWidget *tabs : editorGroups()) {
        index = tabs->indexOf(editor);
        if (index >= 0) { owner = tabs; break; }
    }
    if (!owner) return;
    QString title = editor->filePath().isEmpty() ? tr("Untitled") : QFileInfo(editor->filePath()).fileName();
    if (editor->document()->isModified()) title += QLatin1Char('*');
    owner->setTabText(index, title);
    owner->setTabToolTip(index, editor->filePath());
}

bool MainWindow::saveEditor(CodeEditor *editor, bool forceDialog)
{
    if (!editor) return false;
    QString path = editor->filePath();
    if (forceDialog || path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, tr("Save File"),
            path.isEmpty() ? m_projectDirectory + QStringLiteral("/untitled.txt") : path,
            tr("All Files (*)"));
        if (path.isEmpty()) return false;
    }
    for (QTabWidget *tabs : editorGroups()) {
        if (tabs->indexOf(editor) >= 0) {
            m_activeTabs = tabs;
            tabs->setCurrentWidget(editor);
            break;
        }
    }
    if (m_extensionManager) m_extensionManager->notifyDocumentWillSave();
    QString error;
    if (!editor->saveToFile(path, &error)) {
        QMessageBox::critical(this, tr("Could Not Save File"), tr("%1\n\n%2").arg(path, error));
        return false;
    }
    editor->setSyntaxHighlighter(m_languageManager->createHighlighter(path, editor->document()));
    updateLanguageFeatures(editor);
    updateTabTitle(editor);
    updateRunAction();
    updateLanguageStatusWidgets();
    editor->setExtensionDecorations(m_extensionManager ? m_extensionManager->decorationsFor(path)
                                                        : QList<ExtensionDecoration>{});
    if (m_extensionManager)
        m_extensionManager->notifyEvent(NS_EVENT_DOCUMENT_SAVED, path, editor->toPlainText(), m_projectDirectory);
    statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)), 3000);
    return true;
}

bool MainWindow::saveCurrentFile() { return saveEditor(currentEditor()); }
bool MainWindow::saveCurrentFileAs() { return saveEditor(currentEditor(), true); }

void MainWindow::reloadLanguagePlugins()
{
    const int loaded = m_languageManager->loadDefaultPlugins();
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            updateLanguageFeatures(editorAt(tabs, index));
    statusBar()->showMessage(tr("Loaded %1 new plugin(s); %2 language(s) available")
                                 .arg(loaded).arg(m_languageManager->languages().size()), 4000);
}

void MainWindow::refreshLanguageFeatures()
{
    for (QTabWidget *tabs : editorGroups()) {
    for (int index = 0; index < tabs->count(); ++index) {
        auto *editor = editorAt(tabs, index);
        if (!editor) continue;
        if (!editor->filePath().isEmpty()) {
            editor->setSyntaxHighlighter(
                m_languageManager->createHighlighter(editor->filePath(), editor->document()));
        }
        updateLanguageFeatures(editor);
    }
    }
    updateRunAction();
    updateLanguageStatusWidgets();
}

void MainWindow::rebuildLanguageStatusWidgets()
{
    for (const auto &item : m_languageStatusItems) {
        statusBar()->removeWidget(item.widget);
        item.widget->deleteLater();
    }
    m_languageStatusItems.clear();
    const auto widgets = m_languageManager->createStatusWidgets(statusBar());
    for (const auto &item : widgets) {
        statusBar()->insertWidget(0, item.widget);
        m_languageStatusItems.push_back({item.widget, item.extensions});
    }
    updateLanguageStatusWidgets();
}

void MainWindow::updateLanguageStatusWidgets()
{
    const auto *editor = currentEditor();
    const QString extension = editor
        ? QFileInfo(editor->filePath()).suffix().toLower() : QString{};
    for (const auto &item : m_languageStatusItems)
        item.widget->setVisible(!extension.isEmpty()
            && item.extensions.contains(extension, Qt::CaseInsensitive));
}

void MainWindow::updateLanguageFeatures(CodeEditor *editor)
{
    if (!editor) return;
    if (editor->filePath().isEmpty()) {
        editor->setCompletionItems({});
        editor->setDiagnostics({});
    } else {
        const QString source = editor->toPlainText();
        QStringList items = m_languageManager->completionItems(editor->filePath(), source);
        if (m_extensionManager) {
            const QTextCursor cursor = editor->textCursor();
            QString before = cursor.block().text().left(cursor.positionInBlock());
            static const QRegularExpression trailingWord(QStringLiteral("[A-Za-z_][A-Za-z0-9_]*$"));
            const auto match = trailingWord.match(before);
            items += m_extensionManager->providerCompletions(
                editor->filePath(), source, cursor.blockNumber() + 1, cursor.positionInBlock() + 1,
                match.hasMatch() ? match.captured() : QString{});
            items.removeDuplicates();
        }
        editor->setCompletionItems(items);
        editor->setDiagnostics(
            m_languageManager->diagnostics(editor->filePath(), source));
    }
    updateProblems(currentEditor());
    if (editor == currentEditor()) updateOutline(editor);
}

void MainWindow::updateProblems(CodeEditor *)
{
    if (!m_problemsTree || !m_problemsDock) return;
    m_problemsTree->clear();
    int errors = 0;
    int warnings = 0;
    for (QTabWidget *tabs : editorGroups()) {
    for (int tab = 0; tab < tabs->count(); ++tab) {
        auto *editor = editorAt(tabs, tab);
        if (!editor || editor->diagnostics().isEmpty()) continue;
        const QString path = editor->filePath();
        auto *fileItem = new QTreeWidgetItem(m_problemsTree);
        fileItem->setText(0, QFileInfo(path).fileName().isEmpty() ? tr("Untitled")
                                                                  : QFileInfo(path).fileName());
        fileItem->setFirstColumnSpanned(true);
        QTreeWidgetItem *errorGroup = nullptr;
        QTreeWidgetItem *warningGroup = nullptr;
        for (const auto &problem : editor->diagnostics()) {
            const bool isError = problem.severity == DiagnosticSeverity::Error;
            isError ? ++errors : ++warnings;
            QTreeWidgetItem *&severityGroup = isError ? errorGroup : warningGroup;
            if (!severityGroup) {
                severityGroup = new QTreeWidgetItem(fileItem);
                severityGroup->setText(0, isError ? tr("Errors") : tr("Warnings"));
                severityGroup->setFirstColumnSpanned(true);
            }
            auto *item = new QTreeWidgetItem(severityGroup);
            item->setText(0, isError ? tr("Error") : tr("Warning"));
            item->setText(1, tr("%1:%2").arg(problem.line + 1).arg(problem.column + 1));
            item->setText(2, problem.message);
            item->setData(0, Qt::UserRole, path);
            item->setData(1, Qt::UserRole, problem.line);
            item->setData(2, Qt::UserRole, problem.column);
            item->setForeground(0, isError ? QColor(QStringLiteral("#f85149"))
                                           : QColor(QStringLiteral("#d29922")));
        }
        fileItem->setExpanded(true);
        if (errorGroup) errorGroup->setExpanded(true);
        if (warningGroup) warningGroup->setExpanded(true);
    }
    }
    if (!m_buildProblems.isEmpty()) {
        auto *buildItem = new QTreeWidgetItem(m_problemsTree);
        buildItem->setText(0, tr("Build"));
        buildItem->setFirstColumnSpanned(true);
        for (const auto &problem : m_buildProblems) {
            const bool isError = problem.severity == DiagnosticSeverity::Error;
            isError ? ++errors : ++warnings;
            auto *item = new QTreeWidgetItem(buildItem);
            item->setText(0, isError ? tr("Error") : tr("Warning"));
            item->setText(1, problem.line > 0
                ? tr("%1:%2").arg(QFileInfo(problem.filePath).fileName()).arg(problem.line)
                : tr("—"));
            item->setText(2, problem.message);
            item->setToolTip(2, problem.message);
            item->setData(0, Qt::UserRole, problem.filePath);
            item->setData(1, Qt::UserRole, qMax(-1, problem.line - 1));
            item->setData(2, Qt::UserRole, qMax(0, problem.column - 1));
            item->setForeground(0, isError ? QColor(QStringLiteral("#f85149"))
                                           : QColor(QStringLiteral("#d29922")));
        }
        buildItem->setExpanded(true);
    }
    const int total = errors + warnings;
    m_problemsDock->setWindowTitle(total == 0 ? tr("PROBLEMS")
                                              : tr("PROBLEMS (%1)").arg(total));
    m_problemsTree->setToolTip(tr("%1 error(s), %2 warning(s)").arg(errors).arg(warnings));
}

void MainWindow::updateOutline(CodeEditor *editor)
{
    if (!m_outlineTree) return;
    m_outlineTree->clear();
    if (!editor || editor->filePath().isEmpty()) return;
    const auto symbols = m_languageManager->documentSymbols(editor->filePath(), editor->toPlainText());
    QList<QTreeWidgetItem *> parents;
    for (int index = 0; index < symbols.size(); ++index) {
        const auto &symbol = symbols.at(index);
        while (parents.size() > symbol.depth) parents.removeLast();
        QTreeWidgetItem *parent = parents.isEmpty() ? nullptr : parents.last();
        QTreeWidgetItem *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_outlineTree);
        item->setText(0, symbol.name);
        item->setText(1, symbol.kind);
        item->setData(0, Qt::UserRole, symbol.line);
        item->setData(1, Qt::UserRole, symbol.column);
        const bool container = (index + 1 < symbols.size() && symbols.at(index + 1).depth > symbol.depth)
            || symbol.kind == QStringLiteral("class") || symbol.kind == QStringLiteral("struct")
            || symbol.kind == QStringLiteral("namespace");
        if (container) {
            while (parents.size() < symbol.depth) parents.push_back(parent);
            parents.push_back(item);
        }
    }
    m_outlineTree->expandAll();
}

void MainWindow::managePlugins()
{
    PluginManagerDialog dialog(m_languageManager, this);
    dialog.exec();
}

void MainWindow::manageExtensions()
{
    ExtensionManagerDialog dialog(m_extensionManager, this);
    dialog.exec();
}

void MainWindow::showExtensionStore()
{
    ExtensionStoreDialog dialog(m_extensionManager, this);
    dialog.exec();
}

void MainWindow::quickOpen()
{
    if (m_projectDirectory.isEmpty()) { chooseProject(); return; }
    QuickOpenDialog dialog(m_projectDirectory, this);
    if (dialog.exec() == QDialog::Accepted && !dialog.selectedFile().isEmpty())
        openFile(dialog.selectedFile());
}

void MainWindow::showProjectSearch()
{
    if (m_projectDirectory.isEmpty()) { chooseProject(); if (m_projectDirectory.isEmpty()) return; }
    if (!m_searchDock) {
        m_projectSearch = new ProjectSearchWidget(this);
        m_searchDock = new QDockWidget(tr("SEARCH"), this);
        m_searchDock->setObjectName(QStringLiteral("searchDock"));
        m_searchDock->setWidget(m_projectSearch);
        configureDockWidget(m_searchDock);
        addDockWidget(Qt::BottomDockWidgetArea, m_searchDock);
        m_projectSearch->setReplaceApplier([this](const QString &path, const QRegularExpression &regex,
                                                  const QString &replacement, int onlyLine, bool literal) {
            return applyReplaceToPath(path, regex, replacement, onlyLine, literal);
        });
        connect(m_projectSearch, &ProjectSearchWidget::resultActivated, this,
                [this](const QString &path, int line, int column) {
            openFile(path);
            if (auto *editor = currentEditor()) {
                const QTextBlock block = editor->document()->findBlockByNumber(line);
                if (block.isValid()) {
                    QTextCursor cursor(block);
                    cursor.setPosition(block.position() + column);
                    editor->setTextCursor(cursor);
                    editor->setFocus();
                }
            }
        });
    }
    m_projectSearch->setRootPath(m_projectDirectory);
    m_searchDock->show();
    m_searchDock->raise();
    m_projectSearch->focusSearch();
}

void MainWindow::splitEditorRight()
{
    if (!m_secondaryTabs) {
        m_secondaryTabs = new FileTabWidget(m_editorSplitter);
        m_secondaryTabs->setObjectName(QStringLiteral("secondaryEditorTabs"));
        configureEditorGroup(m_secondaryTabs);
        m_editorSplitter->addWidget(m_secondaryTabs);
        m_editorSplitter->setSizes({1, 1});
        updateSplitActionState();
    }
    QTabWidget *source = m_activeTabs ? m_activeTabs : m_tabs;
    if (source == m_secondaryTabs || source->currentIndex() < 0) {
        m_activeTabs = m_secondaryTabs;
        if (m_secondaryTabs->count() == 0) addEditor();
        return;
    }
    const int sourceIndex = source->currentIndex();
    QWidget *widget = source->widget(sourceIndex);
    const QString title = source->tabText(sourceIndex);
    const QString tooltip = source->tabToolTip(sourceIndex);
    source->removeTab(sourceIndex);
    const int targetIndex = m_secondaryTabs->addTab(widget, title);
    m_secondaryTabs->setTabToolTip(targetIndex, tooltip);
    installTabCloseButton(m_secondaryTabs, targetIndex);
    m_secondaryTabs->setCurrentIndex(targetIndex);
    if (source->count() == 0) {
        m_activeTabs = source;
        addEditor();
    }
    m_activeTabs = m_secondaryTabs;
    widget->setFocus();
    updateSplitActionState();
}

void MainWindow::setEditorSplit(bool split)
{
    if (split == (m_secondaryTabs != nullptr)) {
        updateSplitActionState();
        return;
    }
    if (split) {
        splitEditorRight();
        return;
    }
    // Merge every tab of the right-hand group back into the main group, then remove it.
    QWidget *current = m_secondaryTabs->currentWidget();
    const bool secondaryWasActive = m_activeTabs == m_secondaryTabs;
    while (m_secondaryTabs->count() > 0) {
        QWidget *widget = m_secondaryTabs->widget(0);
        const QString title = m_secondaryTabs->tabText(0);
        const QString tooltip = m_secondaryTabs->tabToolTip(0);
        m_secondaryTabs->removeTab(0);
        const int index = m_tabs->addTab(widget, title);
        m_tabs->setTabToolTip(index, tooltip);
        installTabCloseButton(m_tabs, index);
    }
    QTabWidget *removed = m_secondaryTabs;
    m_secondaryTabs = nullptr;
    m_activeTabs = m_tabs;
    removed->hide();
    removed->deleteLater();
    if (secondaryWasActive && current) {
        const int index = m_tabs->indexOf(current);
        if (index >= 0) m_tabs->setCurrentIndex(index);
    }
    if (QWidget *widget = m_tabs->currentWidget()) widget->setFocus();
    updateSplitActionState();
}

void MainWindow::updateSplitActionState()
{
    if (!m_splitEditorAction) return;
    const QSignalBlocker blocker(m_splitEditorAction);
    m_splitEditorAction->setChecked(m_secondaryTabs != nullptr);
}

void MainWindow::showKeybindings()
{
    KeybindingsDialog dialog(findChildren<QAction *>(), this);
    dialog.exec();
}

void MainWindow::applyStoredKeybindings()
{
    QSettings settings;
    for (QAction *action : findChildren<QAction *>()) {
        if (!action || action->objectName().isEmpty()) continue;
        const QString key = QStringLiteral("keybindings/") + action->objectName();
        if (settings.contains(key))
            action->setShortcut(QKeySequence(settings.value(key).toString()));
    }
}

TerminalWidget *MainWindow::createTerminal(const QString &title, const QString &program,
                                           const QStringList &arguments)
{
    auto *terminal = new TerminalWidget(m_terminalTabs, program, arguments);
    terminal->setWorkingDirectory(m_projectDirectory.isEmpty() ? QDir::currentPath()
                                                                : m_projectDirectory);
    const int index = m_terminalTabs->addTab(terminal, title);
    connectTerminal(terminal);
    m_terminalTabs->setCurrentIndex(index);
    updateTerminalCloseButtons();
    m_terminal = terminal;
    if (m_servicesStarted) terminal->startDeferred();
    m_terminalDock->show();
    m_terminalDock->raise();
    return terminal;
}

void MainWindow::connectTerminal(TerminalWidget *terminal)
{
    connect(terminal, &TerminalWidget::terminateAvailabilityChanged, this,
            [this, terminal](bool available) {
        if (terminal == m_terminal) m_terminalTerminateButton->setEnabled(available);
    });
}

void MainWindow::updateTerminalCloseButtons()
{
    for (int index = 0; index < m_terminalTabs->count(); ++index) {
        QWidget *oldButton = m_terminalTabs->tabBar()->tabButton(index, QTabBar::RightSide);
        m_terminalTabs->tabBar()->setTabButton(index, QTabBar::RightSide, nullptr);
        if (oldButton) oldButton->deleteLater();
        if (m_terminalTabs->count() <= 1) continue;
        auto *button = new QToolButton(m_terminalTabs->tabBar());
        button->setObjectName(QStringLiteral("editorTabCloseButton"));
        button->setText(QStringLiteral("\u00d7"));
        button->setToolTip(tr("Close terminal"));
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedSize(18, 18);
        m_terminalTabs->tabBar()->setTabButton(index, QTabBar::RightSide, button);
        connect(button, &QToolButton::clicked, this, [this, button] {
            for (int tab = 0; tab < m_terminalTabs->count(); ++tab) {
                if (m_terminalTabs->tabBar()->tabButton(tab, QTabBar::RightSide) == button) {
                    closeTerminalTab(tab);
                    return;
                }
            }
        });
    }
}

void MainWindow::closeTerminalTab(int index)
{
    if (m_terminalTabs->count() <= 1 || index < 0 || index >= m_terminalTabs->count()) return;
    QWidget *widget = m_terminalTabs->widget(index);
    m_terminalTabs->removeTab(index);
    widget->deleteLater();
    updateTerminalCloseButtons();
}

void MainWindow::newTerminal()
{
    createTerminal(tr("Terminal %1").arg(m_terminalTabs->count() + 1));
}

void MainWindow::newPowerShellTerminal()
{
#ifdef Q_OS_WIN
    createTerminal(tr("PowerShell %1").arg(m_terminalTabs->count() + 1),
                   QStringLiteral("powershell.exe"), {QStringLiteral("-NoLogo")});
#else
    newTerminal();
#endif
}

void MainWindow::runCurrentFile()
{
    startBuild(true);
}

void MainWindow::buildCurrentFile()
{
    startBuild(false);
}

void MainWindow::runBuiltOrInterpreted(const QString &path)
{
    auto configuration = m_languageManager->runConfiguration(path);
    if (m_tempEnvDir && m_tempEnvLanguage == m_languageManager->languageForFile(path)) {
        if (auto *environment = m_languageManager->environmentProvider(path)) {
            const auto inside = environment->runInEnvironment(path, m_tempEnvDir->filePath(QStringLiteral("env")));
            if (inside.isValid()) configuration = inside;
        }
    }
    if (!configuration.isValid()) {
        QMessageBox::information(this, tr("Cannot Run File"),
            tr("The %1 plugin does not provide a runner for this file.")
                .arg(m_languageManager->languageForFile(path)));
        return;
    }
    m_terminalDock->show();
    m_terminalDock->raise();
    m_terminal->executeProgram(configuration.program, configuration.arguments,
                               configuration.workingDirectory);
}

void MainWindow::startBuild(bool thenRun)
{
    auto *editor = currentEditor();
    if (!editor) return;
    if (editor->filePath().isEmpty() || editor->document()->isModified()) {
        if (!saveEditor(editor)) return;
    }
    const QString path = editor->filePath();
    auto *builder = m_languageManager->buildProvider(path);
    if (!builder) {
        if (thenRun) runBuiltOrInterpreted(path);
        else statusBar()->showMessage(tr("This file type has no build step."), 3000);
        return;
    }
    if (m_buildProcess && m_buildProcess->state() != QProcess::NotRunning) {
        statusBar()->showMessage(tr("A build is already running."), 3000);
        return;
    }
    const RunConfiguration configuration = builder->buildConfiguration(path);
    if (!configuration.isValid()) {
        QMessageBox::information(this, tr("Cannot Build"), builder->toolchainHelp());
        return;
    }
    m_buildProblems.clear();
    updateProblems(currentEditor());
    m_outputView->clear();
    m_outputView->appendPlainText(QStringLiteral("> %1 %2").arg(
        QDir::toNativeSeparators(configuration.program), configuration.arguments.join(QLatin1Char(' '))));
    m_outputDock->show();
    m_outputDock->raise();
    statusBar()->showMessage(tr("Building %1…").arg(QFileInfo(path).fileName()));
    if (m_buildAction) m_buildAction->setEnabled(false);

    delete m_buildProcess;
    m_buildProcess = new QProcess(this);
    m_buildProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_buildProcess->setWorkingDirectory(configuration.workingDirectory);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PATH"),
        QFileInfo(configuration.program).absolutePath() + QDir::listSeparator()
        + environment.value(QStringLiteral("PATH")));
    m_buildProcess->setProcessEnvironment(environment);
    connect(m_buildProcess, &QProcess::readyRead, this, [this] {
        const QString text = QString::fromLocal8Bit(m_buildProcess->readAll());
        m_outputView->moveCursor(QTextCursor::End);
        m_outputView->insertPlainText(text);
    });
    connect(m_buildProcess, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        m_outputView->appendPlainText(tr("Could not start the compiler."));
        statusBar()->showMessage(tr("Build failed"), 4000);
        updateRunAction();
    });
    connect(m_buildProcess, &QProcess::finished, this,
            [this, path, thenRun, directory = configuration.workingDirectory](
                int exitCode, QProcess::ExitStatus status) {
        const bool ok = status == QProcess::NormalExit && exitCode == 0;
        if (auto *provider = m_languageManager->buildProvider(path))
            m_buildProblems = provider->parseBuildOutput(m_outputView->toPlainText(), directory);
        updateProblems(currentEditor());
        int errors = 0;
        int warnings = 0;
        for (const auto &problem : m_buildProblems)
            problem.severity == DiagnosticSeverity::Error ? ++errors : ++warnings;
        updateRunAction();
        if (!ok) {
            m_problemsDock->show();
            m_problemsDock->raise();
            m_outputView->appendPlainText(tr("\nBuild failed (exit code %1).").arg(exitCode));
            statusBar()->showMessage(tr("Build failed — %1 error(s), %2 warning(s)")
                                         .arg(errors).arg(warnings), 6000);
            return;
        }
        m_outputView->appendPlainText(tr("\nBuild succeeded."));
        statusBar()->showMessage(tr("Build succeeded — %1 warning(s)").arg(warnings), 4000);
        if (thenRun) {
            if (auto *provider = m_languageManager->buildProvider(path)) {
                const auto run = provider->runBuiltConfiguration(path);
                m_terminalDock->show();
                m_terminalDock->raise();
                m_terminal->executeProgram(run.program, run.arguments, run.workingDirectory);
            }
        }
    });
    m_buildProcess->start(configuration.program, configuration.arguments);
}

void MainWindow::updateTemporaryEnvironmentActions()
{
    if (m_tempEnvDeleteAction) m_tempEnvDeleteAction->setEnabled(m_tempEnvDir != nullptr);
    if (m_tempEnvMenu) m_tempEnvMenu->setEnabled(true);                 // always available; entries explain themselves
}

// One entry per language whose plugin supports temporary environments (the menu's arrow opens this list).
void MainWindow::rebuildTemporaryEnvironmentMenu()
{
    if (!m_tempEnvMenu) return;
    m_tempEnvMenu->clear();
    const bool busy = m_tempEnvDir != nullptr || (m_tempEnvProcess && m_tempEnvProcess->state() != QProcess::NotRunning);
    const auto providers = m_languageManager->environmentProviders();
    for (const auto &entry : providers) {
        const QString language = entry.first;
        LanguageEnvironmentProvider *provider = entry.second;
        auto *action = m_tempEnvMenu->addAction(language);
        action->setObjectName(QStringLiteral("newTemporaryEnvironment_%1").arg(language.toLower().remove(QLatin1Char(' '))));
        const bool toolsFound = provider->createEnvironment(QStringLiteral("x")).isValid();
        action->setEnabled(toolsFound && !busy);
        if (m_tempEnvDir) action->setToolTip(tr("A temporary environment is already active. Delete it first."));
        else if (!toolsFound) action->setToolTip(tr("The tools for a %1 are not installed.").arg(provider->environmentName()));
        else action->setToolTip(tr("Create a throwaway %1, activate it in the terminal and run files in it.")
                                    .arg(provider->environmentName()));
        action->setStatusTip(action->toolTip());
        connect(action, &QAction::triggered, this, [this, language] { createTemporaryEnvironment(language); });
    }
    if (providers.isEmpty()) {
        auto *none = m_tempEnvMenu->addAction(tr("No installed plugin supports temporary environments"));
        none->setObjectName(QStringLiteral("noTemporaryEnvironmentSupport"));
        none->setEnabled(false);
    }
}

void MainWindow::createTemporaryEnvironment(const QString &language)
{
    if (m_tempEnvDir) return;
    auto *provider = m_languageManager->environmentProviderForLanguage(language);
    if (!provider) {
        statusBar()->showMessage(tr("The %1 plugin does not support temporary environments.").arg(language), 4000);
        return;
    }
    removeStaleTemporaryEnvironments();
    auto directory = std::make_unique<QTemporaryDir>(QDir::temp().filePath(QStringLiteral("NativeStudioEnv-XXXXXX")));
    if (!directory->isValid()) {
        statusBar()->showMessage(tr("Could not create a temporary folder."), 4000);
        return;
    }
    const QString target = directory->filePath(QStringLiteral("env"));
    QDir().mkpath(target);
    const QString previousProject = m_projectDirectory;
    if (!previousProject.isEmpty()) {
        closeProject();                                       // may ask about unsaved files; cancelling stops here
        if (!m_projectDirectory.isEmpty()) return;
    }
    m_tempEnvPreviousProject = previousProject;
    RunConfiguration configuration = provider->createEnvironment(target);
    if (!configuration.isValid()) {
        statusBar()->showMessage(tr("The tools for a %1 are not installed.").arg(provider->environmentName()), 4000);
        return;
    }
    if (configuration.workingDirectory.isEmpty()) configuration.workingDirectory = target;
    m_tempEnvDir = std::move(directory);
    m_tempEnvLanguage = language;
    m_tempEnvProcess = new QProcess(this);
    m_tempEnvProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_tempEnvProcess->setWorkingDirectory(configuration.workingDirectory);
    statusBar()->showMessage(tr("Creating a temporary %1…").arg(provider->environmentName()));
    connect(m_tempEnvProcess, &QProcess::finished, this, [this, provider, target, language](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromLocal8Bit(m_tempEnvProcess->readAll());
        m_tempEnvProcess->deleteLater();
        m_tempEnvProcess = nullptr;
        if (code != 0 || status != QProcess::NormalExit) {
            m_tempEnvDir.reset();
            m_tempEnvLanguage.clear();
            QMessageBox::warning(this, tr("Temporary Environment"),
                tr("Could not create the environment:\n%1").arg(output.trimmed()));
        } else {
            m_tempEnvDir->setAutoRemove(true);
            // The workspace: a project folder in the temporary directory with a starter file, opened and ready to run.
            const QString workspace = m_tempEnvDir->filePath(QStringLiteral("workspace"));
            QDir().mkpath(workspace);
            QString fileName;
            QString starter;
            if (auto *scratch = m_languageManager->scratchProviderForLanguage(language)) {
                fileName = scratch->scratchFileName();
                starter = scratch->scratchTemplate();
            }
            if (fileName.isEmpty()) {
                const QStringList extensions = m_languageManager->extensionsForLanguage(language);
                fileName = QStringLiteral("main.%1").arg(extensions.isEmpty() ? QStringLiteral("txt") : extensions.first());
            }
            const QString starterPath = QDir(workspace).filePath(fileName);
            QFile starterFile(starterPath);
            if (starterFile.open(QIODevice::WriteOnly)) { starterFile.write(starter.toUtf8()); starterFile.close(); }
            openProject(workspace);
            openFile(starterPath);
            m_terminalDock->show();
            m_terminal->sendLine(provider->activationCommand(target));
            statusBar()->showMessage(tr("Temporary %1 ready: write code and press Run. Nothing is kept: File > Delete Temporary Environment (or closing Native Studio) removes it.")
                                         .arg(provider->environmentName()), 6000);
        }
        Q_UNUSED(language)
        updateTemporaryEnvironmentActions();
    });
    m_tempEnvProcess->start(configuration.program, configuration.arguments);
    updateTemporaryEnvironmentActions();
}

void MainWindow::deleteTemporaryEnvironment()
{
    if (m_tempEnvProcess) {
        m_tempEnvProcess->disconnect(this);
        m_tempEnvProcess->kill();
        m_tempEnvProcess->waitForFinished(2000);
        delete m_tempEnvProcess;
        m_tempEnvProcess = nullptr;
    }
    if (!m_tempEnvDir) return;
    const QString root = QDir::cleanPath(m_tempEnvDir->path());
    // Files in the temporary workspace are throwaway: close them without asking to save.
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index);
                editor && QDir::cleanPath(editor->filePath()).startsWith(root + QLatin1Char('/')))
                editor->document()->setModified(false);
    if (QDir::cleanPath(m_projectDirectory).startsWith(root + QLatin1Char('/'))) closeProject();
    // Move terminals out of the folder first, or Windows refuses to delete it.
    const QString leaveTo = (!m_tempEnvPreviousProject.isEmpty() && QFileInfo(m_tempEnvPreviousProject).isDir())
        ? m_tempEnvPreviousProject : QDir::homePath();
    for (int index = 0; index < m_terminalTabs->count(); ++index)
        if (auto *terminal = qobject_cast<TerminalWidget *>(m_terminalTabs->widget(index)))
            terminal->setWorkingDirectory(leaveTo);
    m_tempEnvDir->setAutoRemove(false);
    removeTreeWithRetries(root, this);
    m_tempEnvDir.reset();
    m_tempEnvLanguage.clear();
    const QString previous = std::exchange(m_tempEnvPreviousProject, QString{});
    if (!previous.isEmpty() && m_projectDirectory.isEmpty() && QFileInfo(previous).isDir()) openProject(previous);
    if (statusBar()) statusBar()->showMessage(tr("Temporary environment deleted."), 4000);
    updateTemporaryEnvironmentActions();
}

void MainWindow::updateRunAction()
{
    if (!m_runAction) return;
    const auto *editor = currentEditor();
    const bool supported = editor && !editor->filePath().isEmpty()
        && m_languageManager->runConfiguration(editor->filePath()).isValid();
    m_runAction->setVisible(supported);
    if (m_buildAction) {
        const bool buildable = editor && !editor->filePath().isEmpty()
            && m_languageManager->buildProvider(editor->filePath()) != nullptr
            && (!m_buildProcess || m_buildProcess->state() == QProcess::NotRunning);
        m_buildAction->setEnabled(buildable);
    }
}

QIcon MainWindow::createRunIcon()
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(QStringLiteral("#3fb950")));
    QPolygonF triangle;
    triangle << QPointF(9.0, 5.0) << QPointF(26.0, 16.0) << QPointF(9.0, 27.0);
    painter.drawPolygon(triangle);
    return QIcon(pixmap);
}

bool MainWindow::confirmCloseEditor(CodeEditor *editor)
{
    if (!editor || !editor->document()->isModified()) return true;
    const QString name = editor->filePath().isEmpty() ? tr("Untitled") : QFileInfo(editor->filePath()).fileName();
    const auto answer = QMessageBox::warning(this, tr("Unsaved Changes"),
        tr("Save changes to %1?").arg(name),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Cancel) return false;
    return answer == QMessageBox::Discard || saveEditor(editor);
}

void MainWindow::closeTab(int index)
{
    closeTabIn(m_tabs, index);
}

void MainWindow::closeTabIn(QTabWidget *tabs, int index)
{
    if (QWidget *docked = tabs->widget(index); docked && m_dockedInEditor.contains(docked)) {
        tabs->removeTab(index);
        restoreDockedView(docked);
        return;
    }
    auto *editor = editorAt(tabs, index);
    if (!confirmCloseEditor(editor)) return;
    if (m_extensionManager && !editor->filePath().isEmpty())
        m_extensionManager->notifyEvent(NS_EVENT_DOCUMENT_CLOSED, editor->filePath(), {}, m_projectDirectory);
    tabs->removeTab(index);
    editor->deleteLater();
    if (tabs->count() == 0) {
        m_activeTabs = tabs;
        if (m_findBar) m_findBar->hide();
        updateRunAction();
        updateProblems(nullptr);
        updateOutline(nullptr);
        if (m_cursorStatus) m_cursorStatus->clear();
    updateFormatStatus();
        updateLanguageStatusWidgets();
    }
}

void MainWindow::moveEditorToGroup(const QString &path, QTabWidget *destination)
{
    if (path.isEmpty() || !destination) return;
    const auto [source, sourceIndex] = findEditorLocation(path);
    if (!source || source == destination || sourceIndex < 0) return;
    auto *editor = editorAt(source, sourceIndex);
    if (!editor) return;

    const QString title = source->tabText(sourceIndex);
    const QString tooltip = source->tabToolTip(sourceIndex);
    if (QWidget *button = source->tabBar()->tabButton(sourceIndex, QTabBar::RightSide)) {
        source->tabBar()->setTabButton(sourceIndex, QTabBar::RightSide, nullptr);
        button->deleteLater();
    }
    source->removeTab(sourceIndex);
    const int destinationIndex = destination->addTab(editor, title);
    destination->setTabToolTip(destinationIndex, tooltip);
    installTabCloseButton(destination, destinationIndex);
    destination->setCurrentIndex(destinationIndex);

    m_activeTabs = destination;
    editor->setFocus();
    updateRunAction();
    updateProblems(editor);
    updateOutline(editor);
}

void MainWindow::saveSession()
{
    QVariantList documents;
    const auto groups = editorGroups();
    for (int group = 0; group < groups.size(); ++group) {
        QTabWidget *tabs = groups.at(group);
        if (tabs->count() == 0) {
            QVariantMap emptyGroup;
            emptyGroup.insert(QStringLiteral("group"), group);
            emptyGroup.insert(QStringLiteral("emptyGroup"), true);
            documents.push_back(emptyGroup);
            continue;
        }
        for (int index = 0; index < tabs->count(); ++index) {
            auto *editor = editorAt(tabs, index);
            if (!editor) continue;
            QVariantMap document;
            document.insert(QStringLiteral("path"), editor->filePath());
            document.insert(QStringLiteral("title"), tabs->tabText(index).remove(QLatin1Char('*')));
            document.insert(QStringLiteral("group"), group);
            document.insert(QStringLiteral("cursor"), editor->textCursor().position());
            document.insert(QStringLiteral("modified"), editor->document()->isModified());
            if (editor->filePath().isEmpty() || editor->document()->isModified())
                document.insert(QStringLiteral("text"), editor->toPlainText());
            documents.push_back(document);
        }
    }
    // The session lives in its own file: the registry copy silently stopped updating on some machines.
    QJsonObject root;
    root.insert(QStringLiteral("project"), m_projectDirectory);
    root.insert(QStringLiteral("documents"), QJsonArray::fromVariantList(documents));
    root.insert(QStringLiteral("activeGroup"), m_activeTabs == m_secondaryTabs ? 1 : 0);
    root.insert(QStringLiteral("primaryIndex"), m_tabs->currentIndex());
    root.insert(QStringLiteral("secondaryIndex"), m_secondaryTabs ? m_secondaryTabs->currentIndex() : -1);
    root.insert(QStringLiteral("editorSplitter"), QString::fromLatin1(m_editorSplitter->saveState().toBase64()));
    const QString path = sessionFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

QString MainWindow::sessionFilePath()
{
    // QSettings' own location, so redirected settings (tests) redirect the session too.
    const QSettings settings;
    const QString configured = settings.fileName();
    if (settings.format() == QSettings::IniFormat)
        return QFileInfo(configured).absolutePath() + QStringLiteral("/session-")
               + QCoreApplication::applicationName() + QStringLiteral(".json");
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/session.json");
}

void MainWindow::scheduleSessionSave()
{
    if (m_sessionAutosave && m_sessionSaveTimer) m_sessionSaveTimer->start();
}

void MainWindow::startSessionAutosave()
{
    if (m_sessionAutosave) return;
    m_sessionAutosave = true;
    m_sessionSaveTimer = new QTimer(this);
    m_sessionSaveTimer->setSingleShot(true);
    m_sessionSaveTimer->setInterval(1500);
    connect(m_sessionSaveTimer, &QTimer::timeout, this, [this] { saveSession(); });
    auto *periodic = new QTimer(this);       // also catches edits to unsaved documents
    periodic->setInterval(20000);
    connect(periodic, &QTimer::timeout, this, [this] { saveSession(); });
    periodic->start();
}

void MainWindow::restoreSession()
{
    QSettings settings;
    QString project = settings.value(QStringLiteral("session/project")).toString();
    QVariantList documents = settings.value(QStringLiteral("session/documents")).toList();
    int primaryIndex = settings.value(QStringLiteral("session/primaryIndex"), 0).toInt();
    int secondaryIndex = settings.value(QStringLiteral("session/secondaryIndex"), 0).toInt();
    int activeGroup = settings.value(QStringLiteral("session/activeGroup"), 0).toInt();
    QByteArray splitterState = settings.value(QStringLiteral("session/editorSplitter")).toByteArray();
    QFile sessionFile(sessionFilePath());
    if (sessionFile.open(QIODevice::ReadOnly)) {           // the file wins over the older registry copy
        const QJsonObject root = QJsonDocument::fromJson(sessionFile.readAll()).object();
        if (root.contains(QStringLiteral("documents"))) {
            project = root.value(QStringLiteral("project")).toString();
            documents = root.value(QStringLiteral("documents")).toArray().toVariantList();
            primaryIndex = root.value(QStringLiteral("primaryIndex")).toInt();
            secondaryIndex = root.value(QStringLiteral("secondaryIndex")).toInt();
            activeGroup = root.value(QStringLiteral("activeGroup")).toInt();
            splitterState = QByteArray::fromBase64(root.value(QStringLiteral("editorSplitter")).toString().toLatin1());
        }
    }
    if (QFileInfo(project).isDir()) openProject(project);
    m_pendingSessionDocuments = documents;
    if (m_pendingSessionDocuments.isEmpty()) { startSessionAutosave(); return; }
    while (m_tabs->count() > 0) {
        QWidget *widget = m_tabs->widget(0);
        m_tabs->removeTab(0);
        widget->deleteLater();
    }
    m_sessionDocumentIndex = 0;
    m_sessionPrimaryIndex = primaryIndex;
    m_sessionSecondaryIndex = secondaryIndex;
    m_sessionActiveGroup = activeGroup;
    m_sessionSplitterState = splitterState;
    restoreNextSessionDocument();
}

void MainWindow::restoreNextSessionDocument()
{
    if (m_sessionDocumentIndex >= m_pendingSessionDocuments.size()) {
        m_tabs->setCurrentIndex(m_sessionPrimaryIndex);
        if (m_secondaryTabs) m_secondaryTabs->setCurrentIndex(m_sessionSecondaryIndex);
        m_activeTabs = m_sessionActiveGroup == 1 && m_secondaryTabs ? m_secondaryTabs : m_tabs;
        m_editorSplitter->restoreState(m_sessionSplitterState);
        m_pendingSessionDocuments.clear();
        startSessionAutosave();
        return;
    }

    const QVariantMap document = m_pendingSessionDocuments.at(m_sessionDocumentIndex++).toMap();
    const int group = document.value(QStringLiteral("group")).toInt();
    if (group == 1 && !m_secondaryTabs) {
        m_secondaryTabs = new FileTabWidget(m_editorSplitter);
        m_secondaryTabs->setObjectName(QStringLiteral("secondaryEditorTabs"));
        configureEditorGroup(m_secondaryTabs);
        m_editorSplitter->addWidget(m_secondaryTabs);
        updateSplitActionState();
    }
    m_activeTabs = group == 1 && m_secondaryTabs ? m_secondaryTabs : m_tabs;
    if (document.value(QStringLiteral("emptyGroup")).toBool()) {
        QTimer::singleShot(0, this, &MainWindow::restoreNextSessionDocument);
        return;
    }
    auto *editor = addEditor(document.value(QStringLiteral("title"), tr("Untitled")).toString());
    const QString path = document.value(QStringLiteral("path")).toString();
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        QString error;
        if (editor->loadFromFile(path, &error))
            editor->setSyntaxHighlighter(m_languageManager->createHighlighter(path, editor->document()));
    }
    if (document.contains(QStringLiteral("text"))) {
        editor->setPlainText(document.value(QStringLiteral("text")).toString());
        editor->document()->setModified(document.value(QStringLiteral("modified")).toBool());
    }
    QTextCursor cursor = editor->textCursor();
    cursor.setPosition(qBound(0, document.value(QStringLiteral("cursor")).toInt(),
                              editor->document()->characterCount() - 1));
    editor->setTextCursor(cursor);
    updateTabTitle(editor);
    updateLanguageFeatures(editor);
    QTimer::singleShot(0, this, &MainWindow::restoreNextSessionDocument);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    deleteTemporaryEnvironment();
    saveSession();
    QSettings settings;
    QStringList frontDocks;            // the tab that is in front in each stack of tabbed docks (Explorer, Source Control...)
    QSet<QDockWidget *> stacked;       // docks that are in such a stack
    {
        const QList<QDockWidget *> docks = findChildren<QDockWidget *>();
        // Qt keeps one tab bar per stack and stores each dock in the tab's data.
        for (QTabBar *bar : findChildren<QTabBar *>()) {
            if (bar->count() < 2) continue;
            for (int tab = 0; tab < bar->count(); ++tab) {
                auto *dock = reinterpret_cast<QDockWidget *>(bar->tabData(tab).toULongLong());
                if (!docks.contains(dock)) continue;
                stacked.insert(dock);
                if (tab == bar->currentIndex()) frontDocks.push_back(dock->objectName());
            }
        }
    }
    QStringList visibleExtensionViews;
    for (QDockWidget *dock : findChildren<QDockWidget *>()) {
        const QString viewId = dock->property("extensionViewId").toString();
        // A view behind another tab is hidden by Qt but still open: keep it.
        if (!viewId.isEmpty() && (dock->isVisible() || stacked.contains(dock))) visibleExtensionViews.push_back(viewId);
    }
    // Qt's own saved layout crashes when it has to restore extension docks that were stacked
    // or moved, so extension docks are stored separately and kept out of saveState().
    QList<QDockWidget *> extensionDocks;
    for (QDockWidget *dock : findChildren<QDockWidget *>())
        if (!dock->property("extensionViewId").toString().isEmpty()) extensionDocks.push_back(dock);
    for (QDockWidget *dock : extensionDocks) {
        const QString key = QStringLiteral("window/extensionPlacement/")
                            + dock->property("extensionViewId").toString();
        QString anchor;
        bool above = false;
        const Qt::DockWidgetArea area = dockWidgetArea(dock);
        bool tabbed = false;
        if (!dock->isFloating() && area != Qt::NoDockWidgetArea) {
            for (QDockWidget *other : tabifiedDockWidgets(dock)) {
                if (!other->property("extensionViewId").toString().isEmpty()) continue;
                anchor = other->objectName();
                tabbed = true;
                break;
            }
        }
        if (!tabbed && !dock->isFloating() && area != Qt::NoDockWidgetArea) {
            int bestDistance = std::numeric_limits<int>::max();
            for (QDockWidget *other : findChildren<QDockWidget *>()) {
                if (other == dock || other->isFloating() || !other->isVisible()
                    || dockWidgetArea(other) != area
                    || !other->property("extensionViewId").toString().isEmpty())
                    continue;
                const int distance = qAbs(other->y() - dock->y());
                if (distance < bestDistance) {
                    bestDistance = distance;
                    anchor = other->objectName();
                    above = dock->y() < other->y();
                }
            }
        }
        settings.setValue(key, QStringList{QString::number(int(area)), anchor,
                                           tabbed ? QStringLiteral("tab")
                                                  : (above ? QStringLiteral("above")
                                                           : QStringLiteral("below")),
                                           dock->isFloating() ? QStringLiteral("floating")
                                                              : QStringLiteral("docked")});
        if (dock->isFloating())
            settings.setValue(key + QStringLiteral("Geometry"), dock->geometry());
    }
    for (QDockWidget *dock : extensionDocks) removeDockWidget(dock);
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/stateV2"), saveState());
    settings.setValue(QStringLiteral("window/visibleExtensionViews"), visibleExtensionViews);
    settings.setValue(QStringLiteral("window/frontDocks"), frontDocks);
    event->accept();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_editorSplitter && event->type() == QEvent::Resize
        && m_findBar && m_findBar->isVisible()) {
        QTimer::singleShot(0, this, &MainWindow::positionFindBar);
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
    else QMainWindow::dragEnterEvent(event);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    bool opened = false;
    for (const QUrl &url : event->mimeData()->urls()) {
        const QString path = url.toLocalFile();
        if (QFileInfo(path).isFile()) {
            openFile(path);
            opened = true;
        }
    }
    if (opened) event->acceptProposedAction();
    else QMainWindow::dropEvent(event);
}

namespace {
QString cleanActionText(QString text)
{
    text.remove(QLatin1Char('&'));
    text.remove(QStringLiteral("…"));
    text.remove(QStringLiteral("..."));
    return text.trimmed();
}

class PaletteDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyleOptionViewItem item = option;
        initStyleOption(&item, index);
        const QString label = item.text;
        item.text.clear();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
        const QString shortcut = index.data(Qt::UserRole + 1).toString();
        const QRect area = item.rect.adjusted(10, 0, -10, 0);
        painter->save();
        painter->setPen(item.palette.color(item.state & QStyle::State_Selected
                                               ? QPalette::HighlightedText : QPalette::Text));
        painter->drawText(area, Qt::AlignVCenter | Qt::AlignLeft, label);
        if (!shortcut.isEmpty()) {
            painter->setPen(item.palette.color(QPalette::PlaceholderText));
            painter->drawText(area, Qt::AlignVCenter | Qt::AlignRight, shortcut);
        }
        painter->restore();
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem &option,
                                 const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), 32));
        return size;
    }
};

class PaletteKeyFilter final : public QObject
{
public:
    PaletteKeyFilter(QListWidget *list, QObject *parent) : QObject(parent), m_list(list) {}

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() != QEvent::KeyPress) return false;
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key != Qt::Key_Down && key != Qt::Key_Up && key != Qt::Key_PageDown
            && key != Qt::Key_PageUp) return false;
        const int count = m_list->count();
        if (count == 0) return true;
        int row = m_list->currentRow();
        if (key == Qt::Key_Down) row = qMin(count - 1, row + 1);
        else if (key == Qt::Key_Up) row = qMax(0, row - 1);
        else if (key == Qt::Key_PageDown) row = qMin(count - 1, row + 8);
        else row = qMax(0, row - 8);
        m_list->setCurrentRow(row);
        return true;
    }

private:
    QListWidget *m_list;
};
}

void MainWindow::showCommandPalette()
{
    struct Entry
    {
        QPointer<QAction> action;
        QString label;
        QString shortcut;
    };
    QList<Entry> entries;
    QSet<QAction *> seen;
    std::function<void(QMenu *, const QString &)> collect =
        [&](QMenu *menu, const QString &prefix) {
        for (QAction *action : menu->actions()) {
            if (action->isSeparator()) continue;
            if (QMenu *submenu = action->menu()) {
                collect(submenu, prefix + cleanActionText(action->text()) + QStringLiteral(" › "));
                continue;
            }
            if (!action->isEnabled() || action->text().isEmpty() || seen.contains(action)) continue;
            seen.insert(action);
            entries.push_back({action, prefix + cleanActionText(action->text()),
                               action->shortcut().toString(QKeySequence::NativeText)});
        }
    };
    for (QAction *top : menuBar()->actions())
        if (QMenu *menu = top->menu()) collect(menu, cleanActionText(top->text()) + QStringLiteral(" › "));

    QDialog dialog(this, Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setObjectName(QStringLiteral("commandPalette"));
    dialog.setAttribute(Qt::WA_StyledBackground, true);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 6);
    layout->setSpacing(0);
    auto *input = new QLineEdit(&dialog);
    input->setObjectName(QStringLiteral("commandPaletteInput"));
    input->setPlaceholderText(tr("Type a command…"));
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("commandPaletteList"));
    list->setItemDelegate(new PaletteDelegate(list));
    list->setFrameShape(QFrame::NoFrame);
    list->setUniformItemSizes(true);
    layout->addWidget(input);
    layout->addWidget(list);
    dialog.resize(qBound(420, width() / 2, 640), 380);
    dialog.move(mapToGlobal(QPoint((width() - dialog.width()) / 2, 70)));
    input->installEventFilter(new PaletteKeyFilter(list, &dialog));

    const auto refill = [&entries, list](const QString &query) {
        list->clear();
        const QStringList tokens = query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        struct Scored { int index; int score; };
        QList<Scored> matches;
        for (int index = 0; index < entries.size(); ++index) {
            const QString label = entries.at(index).label.toLower();
            const QString name = label.mid(label.lastIndexOf(QStringLiteral("› ")) + 2);
            int score = 0;
            bool all = true;
            for (const QString &token : tokens) {
                const int at = name.indexOf(token);
                if (at >= 0) {
                    score += at == 0 ? 0 : 2;
                } else if (label.contains(token)) {
                    score += 6;
                } else {
                    all = false;
                    break;
                }
            }
            if (all) matches.push_back({index, score});
        }
        std::stable_sort(matches.begin(), matches.end(),
                         [](const Scored &a, const Scored &b) { return a.score < b.score; });
        for (const Scored &match : matches) {
            auto *item = new QListWidgetItem(entries.at(match.index).label, list);
            item->setData(Qt::UserRole, match.index);
            item->setData(Qt::UserRole + 1, entries.at(match.index).shortcut);
        }
        if (list->count() > 0) list->setCurrentRow(0);
    };
    connect(input, &QLineEdit::textChanged, &dialog, refill);
    connect(input, &QLineEdit::returnPressed, &dialog, [&dialog, list] {
        if (list->currentItem()) dialog.accept();
    });
    connect(list, &QListWidget::itemActivated, &dialog, [&dialog] { dialog.accept(); });
    connect(list, &QListWidget::itemClicked, &dialog, [&dialog] { dialog.accept(); });
    refill({});
    input->setFocus();

    if (dialog.exec() != QDialog::Accepted || !list->currentItem()) return;
    const int index = list->currentItem()->data(Qt::UserRole).toInt();
    QPointer<QAction> action = entries.value(index).action;
    if (action) QTimer::singleShot(0, this, [action] { if (action) action->trigger(); });
}

void MainWindow::resetLayout()
{
    QSettings settings;
    settings.remove(QStringLiteral("window/extensionPlacement"));
    settings.remove(QStringLiteral("window/stateV2"));

    const QList<QDockWidget *> docks = findChildren<QDockWidget *>();
    QSet<QDockWidget *> wasVisible;
    for (QDockWidget *dock : docks) {
        if (dock->isVisible()) wasVisible.insert(dock);
        dock->setFloating(false);
        removeDockWidget(dock);
    }
    addDockWidget(Qt::LeftDockWidgetArea, m_projectExplorerDock);
    addDockWidget(Qt::RightDockWidgetArea, m_outlineDock);
    addDockWidget(Qt::BottomDockWidgetArea, m_terminalDock);
    for (QDockWidget *dock : {m_problemsDock, m_outputDock, m_searchDock}) {
        if (!dock) continue;
        addDockWidget(Qt::BottomDockWidgetArea, dock);
        tabifyDockWidget(m_terminalDock, dock);
    }
    for (QDockWidget *dock : docks) {
        const QString viewId = dock->property("extensionViewId").toString();
        if (viewId.isEmpty()) continue;
        ExtensionViewInfo info;
        Qt::DockWidgetArea area = Qt::LeftDockWidgetArea;
        if (m_extensionManager && m_extensionManager->viewInfo(viewId, &info)) {
            if (info.defaultLocation == NS_VIEW_LOCATION_RIGHT) area = Qt::RightDockWidgetArea;
            else if (info.defaultLocation == NS_VIEW_LOCATION_BOTTOM) area = Qt::BottomDockWidgetArea;
        }
        addDockWidget(area, dock);
    }
    for (QDockWidget *dock : docks)
        if (wasVisible.contains(dock)) dock->show();
    if (wasVisible.contains(m_terminalDock)) m_terminalDock->raise();
    resizeDocks({m_projectExplorerDock}, {300}, Qt::Horizontal);
    resizeDocks({m_terminalDock}, {240}, Qt::Vertical);
    statusBar()->showMessage(tr("Layout reset"), 2500);
}

namespace {
QString normalizedPath(const QString &path)
{
    return path.isEmpty() ? QString{} : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}
}

QList<int> MainWindow::breakpointsForFile(const QString &path) const
{
    QSet<int> lines;
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index);
                editor && normalizedPath(editor->filePath()) == wanted)
                for (int line : editor->breakpoints()) lines.insert(line);
    QList<int> result(lines.begin(), lines.end());
    std::sort(result.begin(), result.end());
    return result;
}

bool MainWindow::setBreakpointForFile(const QString &path, int line, bool enabled)
{
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index);
                editor && normalizedPath(editor->filePath()) == wanted) {
                editor->setBreakpoint(line, enabled);
                return true;
            }
    return false;
}

bool MainWindow::setExecutionLineForFile(const QString &path, int line)
{
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index)) editor->setExecutionLine(0);
    if (line <= 0) return true;
    if (!revealExtensionLocation(path, line)) return false;
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index);
                editor && normalizedPath(editor->filePath()) == wanted) {
                editor->setExecutionLine(line);
                return true;
            }
    return false;
}

void MainWindow::goToDefinition(const QString &word)
{
    if (m_extensionManager) {
        if (auto *active = currentEditor(); active && !active->filePath().isEmpty()) {
            QString targetPath;
            int targetLine = 0;
            int targetColumn = 0;
            const QTextCursor cursor = active->textCursor();
            if (m_extensionManager->providerDefinition(active->filePath(), active->toPlainText(),
                    cursor.blockNumber() + 1, cursor.positionInBlock() + 1, word, &targetPath, &targetLine,
                    &targetColumn)) {
                revealExtensionLocation(targetPath, targetLine);
                return;
            }
        }
    }
    struct Hit
    {
        QString path;
        int line;
        QString name;
        QString kind;
    };
    QList<Hit> hits;
    const auto scan = [&](const QString &path, const QString &text) {
        for (const CodeSymbol &symbol : m_languageManager->documentSymbols(path, text)) {
            if (symbol.name != word && !symbol.name.endsWith(QStringLiteral("::") + word)) continue;
            const bool duplicate = std::any_of(hits.cbegin(), hits.cend(), [&](const Hit &hit) {
                return hit.path == path && hit.line == symbol.line + 1;
            });
            if (!duplicate) hits.push_back({path, symbol.line + 1, symbol.name, symbol.kind});
        }
    };

    QSet<QString> visited;
    auto *current = currentEditor();
    if (current && !current->filePath().isEmpty()) {
        visited.insert(normalizedPath(current->filePath()));
        scan(current->filePath(), current->toPlainText());
    }
    if (hits.isEmpty()) {
        for (QTabWidget *tabs : editorGroups())
            for (int index = 0; index < tabs->count(); ++index) {
                auto *editor = editorAt(tabs, index);
                if (!editor || editor->filePath().isEmpty()
                    || visited.contains(normalizedPath(editor->filePath()))) continue;
                visited.insert(normalizedPath(editor->filePath()));
                scan(editor->filePath(), editor->toPlainText());
            }
    }
    if (hits.isEmpty() && !m_projectDirectory.isEmpty()) {
        static const QStringList skipped{QStringLiteral(".git"), QStringLiteral("node_modules"),
            QStringLiteral("build"), QStringLiteral("work"), QStringLiteral("out"),
            QStringLiteral("dist"), QStringLiteral(".venv"), QStringLiteral("venv"),
            QStringLiteral("__pycache__")};
        QDirIterator iterator(m_projectDirectory, QDir::Files | QDir::NoSymLinks,
                              QDirIterator::Subdirectories);
        int budget = 4000;
        while (iterator.hasNext() && budget-- > 0) {
            const QString path = iterator.next();
            const QStringList parts = QDir(m_projectDirectory).relativeFilePath(path)
                                          .split(QLatin1Char('/'));
            bool skip = false;
            for (int i = 0; i + 1 < parts.size(); ++i)
                if (skipped.contains(parts.at(i), Qt::CaseInsensitive)) skip = true;
            if (skip || visited.contains(normalizedPath(path))
                || m_languageManager->languageForFile(path).isEmpty()
                || iterator.fileInfo().size() > 512 * 1024) continue;
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) continue;
            scan(path, QString::fromUtf8(file.readAll()));
        }
    }

    if (hits.isEmpty()) {
        statusBar()->showMessage(tr("No definition found for “%1”").arg(word), 3000);
        return;
    }
    if (hits.size() == 1) {
        revealExtensionLocation(hits.first().path, hits.first().line);
        return;
    }
    QMenu menu(this);
    for (const Hit &hit : hits) {
        const QString relative = m_projectDirectory.isEmpty()
            ? QFileInfo(hit.path).fileName() : QDir(m_projectDirectory).relativeFilePath(hit.path);
        QAction *action = menu.addAction(tr("%1 (%2) — %3:%4")
            .arg(hit.name, hit.kind, QDir::toNativeSeparators(relative)).arg(hit.line));
        action->setData(QVariantList{hit.path, hit.line});
    }
    if (QAction *chosen = menu.exec(QCursor::pos())) {
        const QVariantList data = chosen->data().toList();
        revealExtensionLocation(data.value(0).toString(), data.value(1).toInt());
    }
}

void MainWindow::updateFormatStatus()
{
    if (!m_indentStatus) return;
    auto *editor = currentEditor();
    for (QToolButton *button : {m_indentStatus, m_encodingStatus, m_eolStatus, m_languageStatus})
        button->setVisible(editor != nullptr);
    if (!editor) return;
    m_indentStatus->setText(editor->insertSpaces() ? tr("Spaces: %1").arg(editor->tabSize())
                                                   : tr("Tab Size: %1").arg(editor->tabSize()));
    switch (editor->textEncoding()) {
    case CodeEditor::TextEncoding::Utf8: m_encodingStatus->setText(QStringLiteral("UTF-8")); break;
    case CodeEditor::TextEncoding::Utf8Bom: m_encodingStatus->setText(QStringLiteral("UTF-8 BOM")); break;
    case CodeEditor::TextEncoding::Utf16Le: m_encodingStatus->setText(QStringLiteral("UTF-16 LE")); break;
    }
    m_eolStatus->setText(editor->lineEnding() == CodeEditor::LineEnding::CrLf
                             ? QStringLiteral("CRLF") : QStringLiteral("LF"));
    const QString language = editor->filePath().isEmpty()
        ? QString{} : m_languageManager->languageForFile(editor->filePath());
    m_languageStatus->setText(language.isEmpty() ? tr("Plain Text") : language);
}

namespace {
void popupAbove(QMenu &menu, QWidget *anchor)
{
    menu.exec(anchor->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
}
}

void MainWindow::showIndentationMenu()
{
    auto *editor = currentEditor();
    if (!editor) return;
    QMenu menu(this);
    auto *group = new QActionGroup(&menu);
    const auto add = [&](const QString &text, bool spaces, int size, bool checked) {
        QAction *action = menu.addAction(text);
        action->setCheckable(true);
        action->setChecked(checked);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [editor, spaces, size] {
            editor->setIndentation(spaces, size);
        });
    };
    menu.addSection(tr("Indent Using"));
    for (const int size : {2, 4, 8})
        add(tr("Spaces: %1").arg(size), true, size, editor->insertSpaces() && editor->tabSize() == size);
    for (const int size : {2, 4, 8})
        add(tr("Tabs (width %1)").arg(size), false, size, !editor->insertSpaces() && editor->tabSize() == size);
    popupAbove(menu, m_indentStatus);
}

void MainWindow::showEncodingMenu()
{
    auto *editor = currentEditor();
    if (!editor) return;
    QMenu menu(this);
    auto *group = new QActionGroup(&menu);
    menu.addSection(tr("Save with Encoding"));
    const auto add = [&](const QString &text, CodeEditor::TextEncoding encoding) {
        QAction *action = menu.addAction(text);
        action->setCheckable(true);
        action->setChecked(editor->textEncoding() == encoding);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [editor, encoding] {
            editor->setTextEncoding(encoding);
        });
    };
    add(QStringLiteral("UTF-8"), CodeEditor::TextEncoding::Utf8);
    add(tr("UTF-8 with BOM"), CodeEditor::TextEncoding::Utf8Bom);
    add(QStringLiteral("UTF-16 LE"), CodeEditor::TextEncoding::Utf16Le);
    popupAbove(menu, m_encodingStatus);
}

void MainWindow::showLineEndingMenu()
{
    auto *editor = currentEditor();
    if (!editor) return;
    QMenu menu(this);
    auto *group = new QActionGroup(&menu);
    menu.addSection(tr("End of Line Sequence"));
    const auto add = [&](const QString &text, CodeEditor::LineEnding ending) {
        QAction *action = menu.addAction(text);
        action->setCheckable(true);
        action->setChecked(editor->lineEnding() == ending);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [editor, ending] { editor->setLineEnding(ending); });
    };
    add(tr("LF (Unix)"), CodeEditor::LineEnding::Lf);
    add(tr("CRLF (Windows)"), CodeEditor::LineEnding::CrLf);
    popupAbove(menu, m_eolStatus);
}

void MainWindow::showLanguageMenu()
{
    auto *editor = currentEditor();
    if (!editor) return;
    QMenu menu(this);
    const QString language = m_languageManager->languageForFile(editor->filePath());
    menu.addAction(language.isEmpty() ? tr("Plain Text — no language plugin for this file")
                                      : tr("%1 (set by file extension)").arg(language))->setEnabled(false);
    menu.addSeparator();
    menu.addAction(tr("Manage Language Plugins…"), this, &MainWindow::managePlugins);
    popupAbove(menu, m_languageStatus);
}

QStringList MainWindow::projectSourceFiles(int budget) const
{
    QStringList files;
    if (m_projectDirectory.isEmpty()) return files;
    static const QStringList skipped{QStringLiteral(".git"), QStringLiteral("node_modules"),
        QStringLiteral("build"), QStringLiteral("work"), QStringLiteral("out"),
        QStringLiteral("dist"), QStringLiteral(".venv"), QStringLiteral("venv"),
        QStringLiteral("__pycache__")};
    QDirIterator iterator(m_projectDirectory, QDir::Files | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext() && budget-- > 0) {
        const QString path = iterator.next();
        const QStringList parts = QDir(m_projectDirectory).relativeFilePath(path).split(QLatin1Char('/'));
        bool skip = false;
        for (int i = 0; i + 1 < parts.size(); ++i)
            if (skipped.contains(parts.at(i), Qt::CaseInsensitive)) skip = true;
        if (skip || m_languageManager->languageForFile(path).isEmpty()
            || iterator.fileInfo().size() > 512 * 1024) continue;
        files.push_back(path);
    }
    return files;
}

int MainWindow::applyReplaceToPath(const QString &path, const QRegularExpression &regex,
                                   const QString &replacement, int onlyLine, bool literal)
{
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index) {
            auto *editor = editorAt(tabs, index);
            if (!editor || normalizedPath(editor->filePath()) != wanted) continue;
            int count = 0;
            const QString original = editor->toPlainText();
            const QString updated = TextReplace::apply(original, regex, replacement, onlyLine, &count, literal);
            if (count == 0 || updated == original) return 0;
            // Replace through the undo stack, keeping the cursor line roughly where it was.
            const int line = editor->textCursor().blockNumber();
            QTextCursor edit(editor->document());
            edit.beginEditBlock();
            edit.select(QTextCursor::Document);
            edit.insertText(updated);
            edit.endEditBlock();
            QTextCursor restored(editor->document()->findBlockByNumber(
                qMin(line, editor->document()->blockCount() - 1)));
            editor->setTextCursor(restored);
            return count;
        }
    return TextReplace::replaceInFile(path, regex, replacement, onlyLine, literal);
}

void MainWindow::showSymbolPicker(bool wholeProject)
{
    struct Entry { QString path; int line; QString name; QString kind; };
    QList<Entry> entries;
    QString title = tr("Go to Symbol in File");
    auto *editor = currentEditor();
    if (!wholeProject) {
        if (!editor || editor->filePath().isEmpty()) {
            statusBar()->showMessage(tr("Open a saved source file to list its symbols"), 3000);
            return;
        }
        for (const CodeSymbol &symbol : m_languageManager->documentSymbols(editor->filePath(),
                                                                          editor->toPlainText()))
            entries.push_back({editor->filePath(), symbol.line + 1, symbol.name, symbol.kind});
    } else {
        title = tr("Go to Symbol in Project");
        if (m_projectDirectory.isEmpty()) {
            statusBar()->showMessage(tr("Open a folder first"), 3000);
            return;
        }
        QSet<QString> open;
        for (QTabWidget *tabs : editorGroups())
            for (int index = 0; index < tabs->count(); ++index)
                if (auto *ed = editorAt(tabs, index); ed && !ed->filePath().isEmpty()) {
                    open.insert(normalizedPath(ed->filePath()));
                    for (const CodeSymbol &symbol : m_languageManager->documentSymbols(
                             ed->filePath(), ed->toPlainText()))
                        entries.push_back({ed->filePath(), symbol.line + 1, symbol.name, symbol.kind});
                }
        for (const QString &path : projectSourceFiles(4000)) {
            if (open.contains(normalizedPath(path))) continue;
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) continue;
            for (const CodeSymbol &symbol : m_languageManager->documentSymbols(
                     path, QString::fromUtf8(file.readAll())))
                entries.push_back({path, symbol.line + 1, symbol.name, symbol.kind});
        }
    }

    QDialog dialog(this, Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setObjectName(QStringLiteral("commandPalette"));
    dialog.setAttribute(Qt::WA_StyledBackground, true);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 6);
    layout->setSpacing(0);
    auto *input = new QLineEdit(&dialog);
    input->setObjectName(QStringLiteral("symbolPickerInput"));
    input->setPlaceholderText(title + QStringLiteral("…"));
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("symbolPickerList"));
    list->setFrameShape(QFrame::NoFrame);
    layout->addWidget(input);
    layout->addWidget(list);
    dialog.resize(qBound(420, width() / 2, 640), 380);
    dialog.move(mapToGlobal(QPoint((width() - dialog.width()) / 2, 70)));
    input->installEventFilter(new PaletteKeyFilter(list, &dialog));

    const auto refill = [&](const QString &query) {
        list->clear();
        const QString needle = query.trimmed().toLower();
        int shown = 0;
        for (int index = 0; index < entries.size() && shown < 300; ++index) {
            const Entry &entry = entries.at(index);
            if (!needle.isEmpty() && !entry.name.toLower().contains(needle)) continue;
            const QString where = wholeProject
                ? QStringLiteral("  —  %1:%2").arg(QDir::toNativeSeparators(
                      QDir(m_projectDirectory).relativeFilePath(entry.path))).arg(entry.line)
                : QStringLiteral("  —  %1").arg(entry.line);
            auto *item = new QListWidgetItem(
                QStringLiteral("%1   [%2]%3").arg(entry.name, entry.kind, where), list);
            item->setData(Qt::UserRole, index);
            ++shown;
        }
        if (list->count() > 0) list->setCurrentRow(0);
    };
    refill({});
    connect(input, &QLineEdit::textChanged, &dialog, refill);
    connect(list, &QListWidget::itemActivated, &dialog, [&dialog](QListWidgetItem *) { dialog.accept(); });
    connect(input, &QLineEdit::returnPressed, &dialog, [&dialog, list] {
        if (list->currentItem()) dialog.accept();
    });
    input->setFocus();
    if (dialog.exec() != QDialog::Accepted || !list->currentItem()) return;
    const Entry &chosen = entries.at(list->currentItem()->data(Qt::UserRole).toInt());
    revealExtensionLocation(chosen.path, chosen.line);
}

void MainWindow::renameSymbol()
{
    auto *editor = currentEditor();
    if (!editor || editor->filePath().isEmpty()) return;
    QTextCursor cursor = editor->textCursor();
    cursor.select(QTextCursor::WordUnderCursor);
    const QString oldName = cursor.selectedText();
    static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (!identifier.match(oldName).hasMatch()) {
        statusBar()->showMessage(tr("Place the cursor on an identifier to rename it"), 3000);
        return;
    }
    bool accepted = false;
    const QString newName = QInputDialog::getText(this, tr("Rename Symbol"),
        tr("Rename “%1” to:").arg(oldName), QLineEdit::Normal, oldName, &accepted).trimmed();
    if (!accepted || newName == oldName) return;
    if (!identifier.match(newName).hasMatch()) {
        QMessageBox::warning(this, tr("Rename Symbol"), tr("“%1” is not a valid identifier.").arg(newName));
        return;
    }
    SearchOptions options;
    options.text = oldName;
    options.caseSensitive = true;
    options.wholeWord = true;
    const QRegularExpression regex = options.toRegex();

    // Files to consider: the open documents plus (when a folder is open) the project's sources.
    QStringList files;
    QSet<QString> seen;
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *ed = editorAt(tabs, index); ed && !ed->filePath().isEmpty()
                && !seen.contains(normalizedPath(ed->filePath()))) {
                seen.insert(normalizedPath(ed->filePath()));
                files.push_back(ed->filePath());
            }
    for (const QString &path : projectSourceFiles(4000))
        if (!seen.contains(normalizedPath(path))) {
            seen.insert(normalizedPath(path));
            files.push_back(path);
        }

    QStringList affected;
    int occurrences = 0;
    for (const QString &path : files) {
        QString text;
        bool isOpen = false;
        for (QTabWidget *tabs : editorGroups())
            for (int index = 0; index < tabs->count(); ++index)
                if (auto *ed = editorAt(tabs, index);
                    ed && normalizedPath(ed->filePath()) == normalizedPath(path)) {
                    text = ed->toPlainText();
                    isOpen = true;
                }
        if (!isOpen) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) continue;
            const QByteArray bytes = file.readAll();
            if (bytes.contains('\0')) continue;
            text = QString::fromUtf8(bytes);
        }
        int count = 0;
        (void)TextReplace::apply(text, regex, newName, -1, &count, true);
        if (count > 0) { affected.push_back(path); occurrences += count; }
    }
    if (occurrences == 0) return;
    if (QMessageBox::question(this, tr("Rename Symbol"),
            tr("Rename “%1” to “%2” in %3 file(s) (%4 occurrence(s))?\n\nOpen files change in the "
               "editor (undoable, not saved); other files are written to disk. Matches are whole-word "
               "and case-sensitive, including in comments and strings.")
                .arg(oldName, newName).arg(affected.size()).arg(occurrences),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    int total = 0;
    for (const QString &path : affected) {
        const int replaced = applyReplaceToPath(path, regex, newName, -1, true);
        if (replaced > 0) total += replaced;
    }
    statusBar()->showMessage(tr("Renamed %1 occurrence(s) of “%2”").arg(total).arg(oldName), 5000);
}

void MainWindow::updateBreadcrumbs()
{
    if (!m_breadcrumbBar) return;
    auto *editor = currentEditor();
    if (!QSettings().value(QStringLiteral("editor/breadcrumbs"), true).toBool()) {
        m_breadcrumbBar->setVisible(false);
        return;
    }
    if (!editor || editor->filePath().isEmpty()) {
        m_breadcrumbBar->setVisible(false);
        return;
    }
    const int revision = editor->document()->revision();
    if (m_breadcrumbEditor != editor || m_breadcrumbRevision != revision) {
        if (m_breadcrumbEditor == editor && m_breadcrumbTimer->isActive()) {
            // Keep the stale symbol list while the user is still typing.
        } else {
            m_breadcrumbSymbols = m_languageManager->documentSymbols(editor->filePath(),
                                                                     editor->toPlainText());
            m_breadcrumbEditor = editor;
            m_breadcrumbRevision = revision;
        }
    }
    QString relative = m_projectDirectory.isEmpty() ? QFileInfo(editor->filePath()).fileName()
        : QDir(m_projectDirectory).relativeFilePath(editor->filePath());
    if (relative.startsWith(QStringLiteral(".."))) relative = QFileInfo(editor->filePath()).fileName();
    QStringList crumbs;
    for (const QString &part : relative.split(QLatin1Char('/'), Qt::SkipEmptyParts))
        crumbs.push_back(part.toHtmlEscaped());

    const int cursorLine = editor->textCursor().blockNumber();
    const auto indentOf = [](const QString &text) {
        int n = 0;
        while (n < text.size() && text.at(n).isSpace()) ++n;
        return n;
    };
    const QString cursorText = editor->textCursor().block().text();
    QList<CodeSymbol> chain;
    for (const CodeSymbol &symbol : std::as_const(m_breadcrumbSymbols)) {
        if (symbol.line > cursorLine) break;
        while (chain.size() > symbol.depth) chain.removeLast();
        chain.push_back(symbol);
    }
    for (int index = 0; index < chain.size(); ++index) {
        const CodeSymbol &symbol = chain.at(index);
        if (symbol.line == cursorLine || symbol.kind == QStringLiteral("namespace")) continue;
        const QTextBlock block = editor->document()->findBlockByNumber(symbol.line);
        const bool inside = !cursorText.trimmed().isEmpty()
            && indentOf(cursorText) > indentOf(block.text());
        if (!inside) { chain.erase(chain.begin() + index, chain.end()); break; }
    }
    for (const CodeSymbol &symbol : chain)
        crumbs.push_back(QStringLiteral("<a href=\"line:%1\" style=\"text-decoration:none\">%2</a>")
                             .arg(symbol.line + 1).arg(symbol.name.toHtmlEscaped()));
    m_breadcrumbLabel->setText(crumbs.join(QStringLiteral("  ›  ")));
    m_breadcrumbBar->setVisible(true);
}


int MainWindow::quickPick(const QString &title, const QStringList &items, const QString &placeholder)
{
    if (items.isEmpty()) return -1;
    QDialog dialog(this, Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setObjectName(QStringLiteral("commandPalette"));
    dialog.setAttribute(Qt::WA_StyledBackground, true);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 6);
    layout->setSpacing(0);
    auto *input = new QLineEdit(&dialog);
    input->setObjectName(QStringLiteral("quickPickInput"));
    input->setPlaceholderText(placeholder.isEmpty() ? title : placeholder);
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("quickPickList"));
    list->setFrameShape(QFrame::NoFrame);
    layout->addWidget(input);
    layout->addWidget(list);
    dialog.resize(qBound(420, width() / 2, 640), 340);
    dialog.move(mapToGlobal(QPoint((width() - dialog.width()) / 2, 70)));
    input->installEventFilter(new PaletteKeyFilter(list, &dialog));
    const auto refill = [&](const QString &query) {
        list->clear();
        const QString needle = query.trimmed().toLower();
        for (int index = 0; index < items.size(); ++index) {
            if (!needle.isEmpty() && !items.at(index).toLower().contains(needle)) continue;
            list->addItem(items.at(index));
            list->item(list->count() - 1)->setData(Qt::UserRole, index);
        }
        if (list->count() > 0) list->setCurrentRow(0);
    };
    refill({});
    connect(input, &QLineEdit::textChanged, &dialog, refill);
    connect(list, &QListWidget::itemActivated, &dialog, [&dialog](QListWidgetItem *) { dialog.accept(); });
    connect(input, &QLineEdit::returnPressed, &dialog, [&dialog, list] {
        if (list->currentItem()) dialog.accept();
    });
    input->setFocus();
    if (dialog.exec() != QDialog::Accepted || !list->currentItem()) return -1;
    return list->currentItem()->data(Qt::UserRole).toInt();
}

void MainWindow::runProjectTask()
{
    if (m_projectDirectory.isEmpty()) {
        statusBar()->showMessage(tr("Open a folder first to run its tasks"), 3000);
        return;
    }
    QString error;
    const QList<ProjectTask> tasks = ProjectTasks::discover(m_projectDirectory, &error);
    if (!error.isEmpty()) m_outputView->appendPlainText(error);
    if (tasks.isEmpty()) {
        QMessageBox::information(this, tr("No Tasks"),
            tr("No tasks were found. Native Studio detects CMake, Make, Cargo, Go and npm projects "
               "automatically, or you can define your own with Run → Configure Tasks…"));
        return;
    }
    QStringList labels;
    for (const ProjectTask &task : tasks)
        labels.push_back(QStringLiteral("%1   —   %2").arg(task.label, task.source));
    const int index = quickPick(tr("Run Task"), labels, tr("Select a task to run…"));
    if (index >= 0) startTask(tasks.at(index));
}

void MainWindow::configureTasks()
{
    if (m_projectDirectory.isEmpty()) {
        statusBar()->showMessage(tr("Open a folder first"), 3000);
        return;
    }
    const QString path = QDir(m_projectDirectory).filePath(ProjectTasks::configRelativePath());
    if (!QFileInfo::exists(path)) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::warning(this, tr("Configure Tasks"), tr("Could not create %1").arg(QDir::toNativeSeparators(path)));
            return;
        }
        file.write(ProjectTasks::configTemplate().toUtf8());
    }
    openFile(path);
}

void MainWindow::terminateTask()
{
    if (m_taskProcess && m_taskProcess->state() != QProcess::NotRunning) {
        m_taskProcess->kill();
        m_outputView->appendPlainText(tr("\nTask terminated."));
    }
}

void MainWindow::startTask(const ProjectTask &task)
{
    if (m_taskProcess && m_taskProcess->state() != QProcess::NotRunning) {
        statusBar()->showMessage(tr("A task is already running — terminate it first"), 4000);
        return;
    }
    QSettings taskSettings;
    // Save open files so the task sees the latest edits.
    if (taskSettings.value(QStringLiteral("tasks/saveBeforeRun"), true).toBool()) {
        for (QTabWidget *tabs : editorGroups())
            for (int index = 0; index < tabs->count(); ++index)
                if (auto *editor = editorAt(tabs, index); editor && !editor->filePath().isEmpty()
                    && editor->document()->isModified())
                    saveEditor(editor);
    }

    m_buildProblems.clear();
    updateProblems(currentEditor());
    m_outputView->clear();
    m_outputView->appendPlainText(QStringLiteral("> %1   (%2)").arg(
        task.commandLine, QDir::toNativeSeparators(task.workingDirectory)));
    if (taskSettings.value(QStringLiteral("tasks/showOutput"), true).toBool()) {
        m_outputDock->show();
        m_outputDock->raise();
    }
    statusBar()->showMessage(tr("Running task: %1…").arg(task.label));

    delete m_taskProcess;
    m_taskProcess = new QProcess(this);
    m_taskProcess->setProcessChannelMode(QProcess::MergedChannels);
    m_taskProcess->setWorkingDirectory(task.workingDirectory);
    connect(m_taskProcess, &QProcess::readyRead, this, [this] {
        const QString text = QString::fromLocal8Bit(m_taskProcess->readAll());
        m_outputView->moveCursor(QTextCursor::End);
        m_outputView->insertPlainText(text);
    });
    connect(m_taskProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        m_outputView->appendPlainText(tr("Could not start the shell."));
        if (m_terminateTaskAction) m_terminateTaskAction->setEnabled(false);
    });
    connect(m_taskProcess, &QProcess::finished, this,
            [this, label = task.label, directory = task.workingDirectory](int exitCode, QProcess::ExitStatus status) {
        if (m_terminateTaskAction) m_terminateTaskAction->setEnabled(false);
        m_buildProblems = ProjectTasks::parseProblems(m_outputView->toPlainText(), directory);
        updateProblems(currentEditor());
        const bool ok = status == QProcess::NormalExit && exitCode == 0;
        m_outputView->appendPlainText(ok ? tr("\nTask finished.")
                                         : tr("\nTask failed (exit code %1).").arg(exitCode));
        statusBar()->showMessage(ok ? tr("Task finished: %1").arg(label)
                                    : tr("Task failed: %1").arg(label), 5000);
        if (!ok && !m_buildProblems.isEmpty() && QSettings().value(QStringLiteral("tasks/showProblems"), true).toBool()) {
            m_problemsDock->show();
            m_problemsDock->raise();
        }
    });
    if (m_terminateTaskAction) m_terminateTaskAction->setEnabled(true);
#ifdef Q_OS_WIN
    m_taskProcess->setProgram(qEnvironmentVariable("ComSpec", QStringLiteral("cmd.exe")));
    m_taskProcess->setNativeArguments(QStringLiteral("/d /s /c \"%1\"").arg(task.commandLine));
#else
    m_taskProcess->setProgram(QStringLiteral("/bin/sh"));
    m_taskProcess->setArguments({QStringLiteral("-c"), task.commandLine});
#endif
    m_taskProcess->start();
}


void MainWindow::showQuickFixes(CodeEditor *editor, int line)
{
    if (!editor) return;
    const QString path = editor->filePath();
    const QString text = editor->toPlainText();
    QList<QuickFixes::Fix> fixes;
    const auto collect = [&](const QString &message, int column, int length) {
        for (const auto &fix : QuickFixes::forDiagnostic(path, message, line, column, length, text)) {
            bool duplicate = false;
            for (const auto &existing : fixes) duplicate = duplicate || existing.title == fix.title;
            if (!duplicate) fixes.push_back(fix);
        }
    };
    for (const CodeDiagnostic &diagnostic : editor->diagnostics())
        if (diagnostic.line == line) collect(diagnostic.message, diagnostic.column, diagnostic.length);
    const QString normalized = normalizedPath(path);
    for (const BuildProblem &problem : m_buildProblems)
        if (problem.line - 1 == line && normalizedPath(problem.filePath) == normalized)
            collect(problem.message, qMax(0, problem.column - 1), 1);
    if (fixes.isEmpty()) {
        statusBar()->showMessage(tr("No quick fixes available on line %1").arg(line + 1), 3000);
        return;
    }
    QStringList titles;
    for (const auto &fix : fixes) titles.push_back(fix.title);
    const int chosen = fixes.size() == 1 ? 0 : quickPick(tr("Quick Fix"), titles, tr("Select a fix…"));
    if (chosen < 0) return;
    if (QuickFixes::apply(editor->document(), fixes.at(chosen)))
        statusBar()->showMessage(tr("Applied: %1").arg(fixes.at(chosen).title), 3000);
}


void MainWindow::checkForUpdates(bool userInitiated)
{
    if (!m_updateChecker) {
        m_updateChecker = new UpdateChecker(m_languageManager, m_extensionManager, this);
        connect(m_updateChecker, &UpdateChecker::finished, this, [this](const UpdateSummary &summary) {
            if (summary.error.isEmpty())
                QSettings().setValue(QStringLiteral("updates/lastCheck"), QDateTime::currentDateTime());
            const bool manual = m_updateChecker->property("manual").toBool();
            if (!summary.error.isEmpty()) {
                if (manual) QMessageBox::warning(this, tr("Check for Updates"),
                                                 tr("Could not check for updates: %1").arg(summary.error));
                return;
            }
            m_updatesButton->setVisible(summary.count() > 0);
            if (summary.count() > 0) {
                m_updatesButton->setText(tr("⬆ %n update(s)", nullptr, summary.count()));
                m_updatesButton->setToolTip((summary.plugins + summary.extensions).join(QLatin1Char('\n')));
                statusBar()->showMessage(tr("%n plugin/extension update(s) available — click the status bar to install",
                                            nullptr, summary.count()), 8000);
            } else if (manual) {
                QMessageBox::information(this, tr("Check for Updates"), tr("Everything is up to date."));
            }
        });
    }
    if (m_updateChecker->isRunning()) return;
    m_updateChecker->setProperty("manual", userInitiated);
    m_updateChecker->check();
}


bool MainWindow::activeCursor(int *line, int *column) const
{
    const auto *editor = currentEditor();
    if (!editor || !line || !column) return false;
    *line = editor->textCursor().blockNumber() + 1;
    *column = editor->textCursor().positionInBlock() + 1;
    return true;
}

QString MainWindow::projectFileText(const QString &path) const
{
    if (path.isEmpty()) return {};
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index); editor && !editor->filePath().isEmpty()
                && normalizedPath(editor->filePath()) == wanted)
                return editor->toPlainText();
    if (m_projectDirectory.isEmpty()) return {};
    const QString root = QDir::cleanPath(QFileInfo(m_projectDirectory).canonicalFilePath());
    const QString canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty() || !(canonical == root || canonical.startsWith(root + QLatin1Char('/')))) return {};
    QFile file(canonical);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024) return {};
    return QString::fromUtf8(file.readAll());
}

QStringList MainWindow::projectFilesForExtension() const
{
    return projectSourceFiles(6000);
}

QJsonArray MainWindow::symbolsForExtension(const QString &path) const
{
    QString filePath = path;
    QString text;
    if (filePath.isEmpty()) {
        const auto *editor = currentEditor();
        if (!editor) return {};
        filePath = editor->filePath();
        text = editor->toPlainText();
    } else {
        text = projectFileText(filePath);
    }
    if (filePath.isEmpty() || text.isEmpty()) return {};
    const QList<CodeSymbol> symbols = m_languageManager->documentSymbols(filePath, text);
    const QList<int> ends = SymbolRanges::endLines(text, symbols);
    QJsonArray result;
    for (int i = 0; i < symbols.size(); ++i) {
        const CodeSymbol &symbol = symbols.at(i);
        // Python reports "def"/"async def"; extensions get the common vocabulary.
        const QString kind = symbol.kind.endsWith(QLatin1String("def")) ? QStringLiteral("function") : symbol.kind;
        result.push_back(QJsonObject{{QStringLiteral("name"), symbol.name}, {QStringLiteral("kind"), kind},
                                     {QStringLiteral("line"), symbol.line + 1}, {QStringLiteral("column"), symbol.column + 1},
                                     {QStringLiteral("endLine"), ends.at(i) + 1}, {QStringLiteral("depth"), symbol.depth}});
    }
    return result;
}

// ---- what extensions can contribute to the window ---------------------------------------------------

QObject *MainWindow::addExtensionMenuAction(const QString &menuTitle, const QString &title,
                                            std::function<void()> run)
{
    QMenu *target = nullptr;
    const auto plain = [](QString text) { return text.remove(QLatin1Char('&')).trimmed(); };
    for (QAction *action : menuBar()->actions())
        if (action->menu() && plain(action->text()).compare(plain(menuTitle), Qt::CaseInsensitive) == 0)
            target = action->menu();
    if (!target) target = menuBar()->addMenu(menuTitle);
    QAction *action = target->addAction(title);
    connect(action, &QAction::triggered, this, [run = std::move(run)] { run(); });
    return action;
}

// Run is just the green triangle (its tooltip names it); other buttons show their text.
static void addToEditorActionBar(QToolBar *bar, QAction *action)
{
    bar->addAction(action);
    if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(action))) {
        button->setToolButtonStyle(action->icon().isNull() ? Qt::ToolButtonTextOnly : Qt::ToolButtonIconOnly);
        button->setAutoRaise(true);
    }
}

void MainWindow::addEditorTitleAction(QAction *action)
{
    if (!action) return;
    m_editorTitleActions.push_back(action);
    for (const auto &bar : m_editorActionBars)
        if (bar) addToEditorActionBar(bar, action);
}

QObject *MainWindow::addExtensionEditorAction(const QString &title, const QString &tooltip, std::function<void()> run)
{
    auto *action = new QAction(title, this);
    action->setToolTip(tooltip.isEmpty() ? title : tooltip);
    connect(action, &QAction::triggered, this, [run = std::move(run)] { run(); });
    addEditorTitleAction(action);
    return action;
}

QObject *MainWindow::addExtensionStatusItem(const QString &text, const QString &tooltip,
                                            std::function<void()> run)
{
    auto *button = new QToolButton(this);
    button->setObjectName(QStringLiteral("extensionStatusItem"));
    button->setText(text);
    button->setToolTip(tooltip);
    button->setAutoRaise(true);
    connect(button, &QToolButton::clicked, this, [run = std::move(run)] { run(); });
    statusBar()->addPermanentWidget(button);
    return button;
}

bool MainWindow::writeExtensionProjectFile(const QString &path, const QString &text)
{
    if (path.isEmpty() || m_projectDirectory.isEmpty()) return false;
    const QString root = QDir::cleanPath(QFileInfo(m_projectDirectory).canonicalFilePath());
    const QFileInfo target(QFileInfo(path).isAbsolute() ? path : QDir(root).filePath(path));
    // The folder may not exist yet: check the nearest existing parent instead of the file itself.
    QDir existing(target.absolutePath());
    while (!existing.exists() && existing.cdUp()) {}
    const QString parent = QDir::cleanPath(existing.canonicalPath());
    if (!(parent == root || parent.startsWith(root + QLatin1Char('/')))) return false;
    if (target.fileName().isEmpty() || QDir::cleanPath(target.absoluteFilePath()).contains(QStringLiteral("/../"))) return false;
    if (text.size() > 16 * 1024 * 1024 || !QDir().mkpath(target.absolutePath())) return false;
    QSaveFile file(target.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) return false;
    const QString wanted = normalizedPath(target.absoluteFilePath());
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index); editor && !editor->filePath().isEmpty()
                && normalizedPath(editor->filePath()) == wanted && !editor->document()->isModified()) {
                const int line = editor->textCursor().blockNumber();
                QString error;
                if (editor->loadFromFile(target.absoluteFilePath(), &error)) {
                    editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(
                        qMin(line, editor->document()->blockCount() - 1))));
                    updateLanguageFeatures(editor);
                }
            }
    return true;
}

bool MainWindow::terminalSendLine(const QString &line)
{
    if (!m_terminal || line.contains(QLatin1Char('\n')) || line.contains(QLatin1Char('\r'))) return false;
    m_terminal->sendLine(line);
    return true;
}

QString MainWindow::terminalOutput() const
{
    return m_terminal ? m_terminal->outputText() : QString{};
}

void MainWindow::applyExtensionDecorations(const QString &path)
{
    if (!m_extensionManager || path.isEmpty()) return;
    const QString wanted = normalizedPath(path);
    for (QTabWidget *tabs : editorGroups())
        for (int index = 0; index < tabs->count(); ++index)
            if (auto *editor = editorAt(tabs, index); editor && !editor->filePath().isEmpty()
                && normalizedPath(editor->filePath()) == wanted)
                editor->setExtensionDecorations(m_extensionManager->decorationsFor(path));
}

void MainWindow::connectEditorToExtensions(CodeEditor *editor)
{
    editor->setHoverProvider([this, editor](int line, int column, const QString &word) {
        if (!m_extensionManager || editor->filePath().isEmpty()) return QString{};
        return m_extensionManager->providerHover(editor->filePath(), editor->toPlainText(), line, column, word);
    });
    if (!m_documentChangedTimer) {
        m_documentChangedTimer = new QTimer(this);
        m_documentChangedTimer->setSingleShot(true);
        m_documentChangedTimer->setInterval(400);
        connect(m_documentChangedTimer, &QTimer::timeout, this, [this] {
            auto *active = currentEditor();
            if (m_extensionManager && active && !active->filePath().isEmpty())
                m_extensionManager->notifyEvent(NS_EVENT_DOCUMENT_CHANGED, active->filePath(),
                                                active->toPlainText(), m_projectDirectory);
        });
    }
    connect(editor->document(), &QTextDocument::contentsChanged, m_documentChangedTimer,
            qOverload<>(&QTimer::start));
}
