#pragma once

#include "dependencyanalyzer.h"

#include <QSet>
#include <QTimer>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QGraphicsItem;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QPushButton;

// Dock view showing what a function / method / class uses and what uses it.
class DependencyGraphWidget final : public QWidget
{
    Q_OBJECT

public:
    struct Host
    {
        std::function<QStringList()> projectFiles;
        std::function<QString(const QString &)> readFile;
        std::function<QByteArray(const QString &)> symbolsJson;
        std::function<QString()> activePath;
        std::function<bool(int *, int *)> cursor;
        std::function<void(const QString &, int)> reveal;
        std::function<void(const QString &)> message;
        std::function<QString(const QString &, const QString &)> setting;   // key, fallback
    };

    explicit DependencyGraphWidget(QWidget *parent = nullptr);

    void setHost(Host host);
    // Re-indexes the project and shows the graph for the symbol under the editor cursor.
    void focusOnCursor();
    void focusOnSymbol(int symbolId);
    void rebuildIndex();

    [[nodiscard]] const DependencyAnalyzer::Index &index() const { return m_index; }
    [[nodiscard]] int focusedSymbol() const { return m_focus; }
    [[nodiscard]] int shownNodes() const { return m_shownNodes; }
    [[nodiscard]] int shownEdges() const { return m_shownEdges; }

private:
    void redraw();
    void applyLimits();
    void reanalyze();
    void refresh();
    void fitGraph();
    void highlightPathTo(int symbolId);
    void goBack();
    void exportImage();
    void showEmpty(const QString &text);

    Host m_host;
    DependencyAnalyzer::Index m_index;
    QList<DependencyAnalyzer::SourceFile> m_files;     // kept so toggling the match mode need not re-read
    int m_focus = -1;
    int m_shownNodes = 0;
    int m_shownEdges = 0;
    bool m_autoFit = true;
    int m_maxDepth = 6;
    int m_maxNodes = 120;
    bool m_unsafe = false;
    struct EdgeRecord { int from; int to; QGraphicsItem *item; };
    QHash<int, QGraphicsItem *> m_nodeItems;
    QList<EdgeRecord> m_edgeItems;
    QHash<int, int> m_layerOf;
    int m_pathFocus = -1;
    int m_pendingReveal = -1;
    QTimer m_revealTimer;
    QList<int> m_history;
    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QComboBox *m_direction = nullptr;
    QComboBox *m_depth = nullptr;
    QCheckBox *m_importsOnly = nullptr;
    QPushButton *m_back = nullptr;
    QGraphicsScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
};
