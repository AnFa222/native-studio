#include "dependencygraphwidget.h"

#include <algorithm>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QSet>
#include <QFontMetrics>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <QResizeEvent>
#include <QScrollBar>
#include <QAbstractItemView>
#include <QSignalBlocker>
#include <QTimer>
#include <QWheelEvent>

#include <cmath>

namespace {

constexpr int kNodeHeight = 50;
constexpr int kRowGap = 16;
constexpr int kColumnGap = 110;

QColor kindColor(const QString &kind)
{
    if (kind == QLatin1String("class")) return QColor(QStringLiteral("#8957e5"));
    if (kind == QLatin1String("struct")) return QColor(QStringLiteral("#6e40c9"));
    if (kind == QLatin1String("interface")) return QColor(QStringLiteral("#bf8700"));
    if (kind == QLatin1String("enum")) return QColor(QStringLiteral("#bf3989"));
    if (kind == QLatin1String("method")) return QColor(QStringLiteral("#1b7c83"));
    return QColor(QStringLiteral("#0969da"));   // function
}

class EdgeItem;

class NodeItem final : public QGraphicsRectItem
{
public:
    NodeItem(const QRectF &rect, int id, QColor color, bool focus)
        : QGraphicsRectItem(rect), m_id(id), m_color(std::move(color)), m_focus(focus)
    {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
        setZValue(2);
    }
    void setTexts(QString title, QString subtitle)
    {
        m_title = std::move(title);
        m_subtitle = std::move(subtitle);
    }
    void addEdge(EdgeItem *edge) { m_edges.push_back(edge); }
    std::function<void(int)> onClick;
    std::function<void(int)> onOpen;
    std::function<bool()> wasDragged;
    std::function<void(int)> onContext;

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);
        QColor fill = m_color;
        if (m_hover) fill = fill.lighter(118);
        painter->setPen(QPen(m_focus ? QColor(QStringLiteral("#f0f6fc")) : fill.darker(130), m_focus ? 3 : 1.2));
        painter->setBrush(fill);
        painter->drawRoundedRect(rect(), 9, 9);
        QFont titleFont = painter->font();
        titleFont.setBold(true);
        titleFont.setPointSizeF(10.5);
        painter->setFont(titleFont);
        painter->setPen(Qt::white);
        const QRectF inner = rect().adjusted(10, 5, -10, -5);
        painter->drawText(QRectF(inner.left(), inner.top(), inner.width(), 22), Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(titleFont).elidedText(m_title, Qt::ElideRight, int(inner.width())));
        QFont subFont = painter->font();
        subFont.setBold(false);
        subFont.setPointSizeF(8.5);
        painter->setFont(subFont);
        painter->setPen(QColor(255, 255, 255, 205));
        painter->drawText(QRectF(inner.left(), inner.top() + 23, inner.width(), 18), Qt::AlignVCenter | Qt::AlignLeft,
                          QFontMetrics(subFont).elidedText(m_subtitle, Qt::ElideMiddle, int(inner.width())));
    }

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent *) override { setHover(true); }
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *) override { setHover(false); }
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) event->accept();
        else event->ignore();
    }
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
    {
        // A drag that started on a node pans the view; only a real click reveals the symbol.
        if (m_skipRelease) { m_skipRelease = false; return; }     // the release ending a double-click
        if (event->button() == Qt::LeftButton && !(wasDragged && wasDragged()) && onClick) onClick(m_id);
        else if (event->button() == Qt::RightButton && onContext) onContext(m_id);
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onOpen) {
            m_skipRelease = true;
            event->accept();
            onOpen(m_id);
        }
    }
    void setHover(bool hover);

private:
    int m_id;
    QColor m_color;
    bool m_focus;
    bool m_hover = false;
    bool m_skipRelease = false;
    QString m_title;
    QString m_subtitle;
    QList<EdgeItem *> m_edges;
};

class EdgeItem final : public QGraphicsPathItem
{
public:
    EdgeItem(const QPainterPath &path, QPolygonF arrow, QColor color)
        : QGraphicsPathItem(path), m_arrow(std::move(arrow)), m_color(std::move(color))
    {
        setZValue(1);
        setPen(QPen(m_color, 1.4));
    }
    void setHighlighted(bool on)
    {
        m_hover = on;
        applyStyle();
    }
    // Part of the path shown for a right-clicked node: stays lit while the mouse moves around.
    void setPinned(bool on)
    {
        m_pinned = on;
        applyStyle();
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);
        QGraphicsPathItem::paint(painter, option, widget);
        painter->setPen(Qt::NoPen);
        painter->setBrush(m_highlight ? QColor(QStringLiteral("#f2cc60")) : m_color);
        painter->drawPolygon(m_arrow);
    }

private:
    void applyStyle()
    {
        m_highlight = m_hover || m_pinned;
        setPen(QPen(m_highlight ? QColor(QStringLiteral("#f2cc60")) : m_color, m_highlight ? 2.6 : 1.4));
        setZValue(m_highlight ? 3 : 1);
        update();
    }

    QPolygonF m_arrow;
    QColor m_color;
    bool m_highlight = false;
    bool m_hover = false;
    bool m_pinned = false;
};

void NodeItem::setHover(bool hover)
{
    m_hover = hover;
    for (EdgeItem *edge : std::as_const(m_edges)) edge->setHighlighted(hover);
    update();
}

class GraphView final : public QGraphicsView
{
public:
    using QGraphicsView::QGraphicsView;
    std::function<void()> onUserZoom;
    std::function<void()> onResized;
    double minScale = 0.03;      // lowest zoom-out; lowered for graphs that fit below it
    std::function<void()> onBackgroundRightClick;

    [[nodiscard]] bool dragged() const { return m_dragged; }

    void zoomBy(double factor, const QPoint &anchor)
    {
        const double next = transform().m11() * factor;
        // Zooming in is only capped at the top and zooming out only at the bottom: a big graph is
        // fitted far below the usual minimum, and it must still be possible to zoom in from there.
        if (factor > 1.0 ? next > 8.0 : next < minScale) return;
        const QPointF before = mapToScene(anchor);
        scale(factor, factor);
        const QPointF after = mapToScene(anchor);
        translate(after.x() - before.x(), after.y() - before.y());   // keep the point under the cursor
        if (onUserZoom) onUserZoom();
    }
    void zoomBy(double factor) { zoomBy(factor, viewport()->rect().center()); }

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        const int delta = event->angleDelta().y();
        if (delta == 0) { event->ignore(); return; }
        zoomBy(std::pow(1.0015, delta), event->position().toPoint());
        event->accept();
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        m_dragged = false;
        if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
            m_pressed = true;
            m_pressPosition = event->pos();
            m_last = event->pos();
        }
        QGraphicsView::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_pressed) {
            if (!m_dragged && (event->pos() - m_pressPosition).manhattanLength() > 5) {
                m_dragged = true;
                viewport()->setCursor(Qt::ClosedHandCursor);
            }
            if (m_dragged) {
                // The scene rect is padded, so panning works at any zoom, fitted or not.
                const QPoint delta = event->pos() - m_last;
                horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
                verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
                m_last = event->pos();
                if (onUserZoom) onUserZoom();
                event->accept();
                return;
            }
        }
        QGraphicsView::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        const bool wasDrag = m_dragged;
        m_pressed = false;
        viewport()->unsetCursor();
        QGraphicsView::mouseReleaseEvent(event);   // nodes decide on a click using dragged()
        if (event->button() == Qt::RightButton && !wasDrag && !itemAt(event->pos()) && onBackgroundRightClick)
            onBackgroundRightClick();
        if (wasDrag) QTimer::singleShot(0, this, [this] { m_dragged = false; });
        else m_dragged = false;
    }
    void resizeEvent(QResizeEvent *event) override
    {
        QGraphicsView::resizeEvent(event);
        if (onResized) onResized();
    }

private:
    bool m_pressed = false;
    bool m_dragged = false;
    QPoint m_pressPosition;
    QPoint m_last;
};

QString shortFile(const QString &path)
{
    return QFileInfo(path).fileName();
}

}

DependencyGraphWidget::DependencyGraphWidget(QWidget *parent)
    : QWidget(parent)
    , m_title(new QLabel(this))
    , m_status(new QLabel(this))
    , m_direction(new QComboBox(this))
    , m_depth(new QComboBox(this))
    , m_importsOnly(new QCheckBox(tr("Imports only"), this))
    , m_back(new QPushButton(QStringLiteral("‹ Back"), this))
    , m_scene(new QGraphicsScene(this))
    , m_view(new GraphView(m_scene, this))
{
    setObjectName(QStringLiteral("dependencyGraphWidget"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    auto *bar = new QHBoxLayout;
    m_revealTimer.setSingleShot(true);
    connect(&m_revealTimer, &QTimer::timeout, this, [this] {
        if (m_pendingReveal < 0 || m_pendingReveal >= m_index.symbols.size()) return;
        const auto &target = m_index.symbols.at(m_pendingReveal);
        m_pendingReveal = -1;
        if (m_host.reveal) m_host.reveal(target.file, target.line);
    });
    m_title->setObjectName(QStringLiteral("dependencyGraphTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_direction->setObjectName(QStringLiteral("dependencyGraphDirection"));
    m_direction->addItem(tr("Uses and used by"), int(DependencyAnalyzer::Direction::Both));
    m_direction->addItem(tr("Uses (dependencies)"), int(DependencyAnalyzer::Direction::Uses));
    m_direction->addItem(tr("Used by (dependants)"), int(DependencyAnalyzer::Direction::UsedBy));
    m_depth->setObjectName(QStringLiteral("dependencyGraphDepth"));
    // A drop-down rather than a spin box: the spin box's arrow buttons were hidden under its text
    // field by the application stylesheet.
    for (int depth = 1; depth <= 6; ++depth) m_depth->addItem(tr("Depth %1").arg(depth), depth);
    m_depth->setCurrentIndex(1);
    m_back->setObjectName(QStringLiteral("dependencyGraphBack"));
    m_back->setEnabled(false);
    auto *refreshButton = new QPushButton(tr("Refresh"), this);
    refreshButton->setObjectName(QStringLiteral("dependencyGraphRefresh"));
    auto *exportButton = new QPushButton(tr("Export PNG…"), this);
    exportButton->setObjectName(QStringLiteral("dependencyGraphExport"));
    const auto makeZoomButton = [this](const QString &text, const QString &name, const QString &tip) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setToolTip(tip);
        button->setFixedWidth(text.size() > 1 ? 52 : 34);
        return button;
    };
    auto *zoomOut = makeZoomButton(QStringLiteral("−"), QStringLiteral("dependencyGraphZoomOut"), tr("Zoom out (mouse wheel)"));
    auto *zoomIn = makeZoomButton(QStringLiteral("+"), QStringLiteral("dependencyGraphZoomIn"), tr("Zoom in (mouse wheel)"));
    auto *fitButton = makeZoomButton(tr("Fit"), QStringLiteral("dependencyGraphFit"), tr("Fit the whole graph in the view"));
    bar->addWidget(m_back);
    bar->addWidget(m_title, 1);
    bar->addWidget(zoomOut);
    bar->addWidget(zoomIn);
    bar->addWidget(fitButton);
    bar->addWidget(m_direction);
    m_importsOnly->setObjectName(QStringLiteral("dependencyGraphImportsOnly"));
    m_importsOnly->setChecked(true);
    m_importsOnly->setToolTip(tr("On: a symbol can only use symbols in its own file or in files it imports or includes.\n"
                                 "Off: any file in the project can be linked (finds more, but also more false links)."));
    bar->addWidget(m_importsOnly);
    bar->addWidget(m_depth);
    bar->addWidget(refreshButton);
    bar->addWidget(exportButton);
    layout->addLayout(bar);
    m_view->setObjectName(QStringLiteral("dependencyGraphView"));
    m_view->setRenderHint(QPainter::Antialiasing, true);
    m_view->setDragMode(QGraphicsView::NoDrag);
    m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_view->setTransformationAnchor(QGraphicsView::NoAnchor);
    m_view->setResizeAnchor(QGraphicsView::NoAnchor);
    m_view->setFrameShape(QFrame::NoFrame);
    layout->addWidget(m_view, 1);
    m_status->setObjectName(QStringLiteral("dependencyGraphStatus"));
    layout->addWidget(m_status);

    auto *graphView = static_cast<GraphView *>(m_view);
    graphView->onUserZoom = [this] { m_autoFit = false; };
    graphView->onResized = [this] { if (m_autoFit) fitGraph(); };
    graphView->onBackgroundRightClick = [this] { highlightPathTo(-1); };
    connect(zoomOut, &QPushButton::clicked, this, [graphView] { graphView->zoomBy(1 / 1.25); });
    connect(zoomIn, &QPushButton::clicked, this, [graphView] { graphView->zoomBy(1.25); });
    connect(fitButton, &QPushButton::clicked, this, [this] { m_autoFit = true; fitGraph(); });
    connect(m_direction, &QComboBox::currentIndexChanged, this, [this] { redraw(); });
    connect(m_depth, &QComboBox::currentIndexChanged, this, [this] { redraw(); });
    connect(m_importsOnly, &QCheckBox::toggled, this, [this] { reanalyze(); });

    connect(m_back, &QPushButton::clicked, this, [this] { goBack(); });
    connect(refreshButton, &QPushButton::clicked, this, [this] { refresh(); });
    connect(exportButton, &QPushButton::clicked, this, [this] { exportImage(); });
    showEmpty(tr("Put the cursor inside a function, method or class and run “Show Dependency Graph” (Ctrl+Alt+G)."));
}

void DependencyGraphWidget::showEmpty(const QString &text)
{
    m_scene->clear();
    m_focus = -1;                       // nothing is focused while the empty message shows
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_title->setText(QString{});
    auto *item = m_scene->addText(text);
    item->setDefaultTextColor(palette().color(QPalette::PlaceholderText));
    m_scene->setSceneRect(item->boundingRect().adjusted(-20, -20, 20, 20));
    m_shownNodes = m_shownEdges = 0;
}

void DependencyGraphWidget::rebuildIndex()
{
    if (!m_host.projectFiles || !m_host.readFile || !m_host.symbolsJson) return;
    m_status->setText(tr("Indexing project…"));
    QCoreApplication::processEvents();
    // The same file can be spelled differently (separators, drive-letter case): index each once.
    const auto keyOf = [](const QString &path) {
        QString key = QDir::cleanPath(path);
#ifdef Q_OS_WIN
        key = key.toLower();
#endif
        return key;
    };
    QStringList paths;
    QSet<QString> seen;
    const QString active = m_host.activePath ? m_host.activePath() : QString{};
    // The active file may live outside the scanned set (or have unsaved edits): always include it,
    // spelled as the editor spells it so the cursor lookup matches.
    if (!active.isEmpty()) {
        paths.push_back(active);
        seen.insert(keyOf(active));
    }
    for (const QString &path : m_host.projectFiles()) {
        if (seen.contains(keyOf(path))) continue;
        seen.insert(keyOf(path));
        paths.push_back(path);
    }
    QList<DependencyAnalyzer::SourceFile> files;
    int counter = 0;
    for (const QString &path : std::as_const(paths)) {
        DependencyAnalyzer::SourceFile file;
        file.path = path;
        file.text = m_host.readFile(path);
        if (file.text.isEmpty()) continue;
        file.symbolsJson = m_host.symbolsJson(path);
        if (file.symbolsJson.isEmpty()) continue;
        files.push_back(std::move(file));
        if (++counter % 25 == 0) QCoreApplication::processEvents();
    }
    m_files = files;
    DependencyAnalyzer::Options options;
    options.importedOnly = m_importsOnly->isChecked();
    m_index = DependencyAnalyzer::build(m_files, options);
    m_status->setText(tr("%1 symbols, %2 links in %3 files").arg(m_index.symbols.size()).arg(m_index.linkCount).arg(files.size()));
}

void DependencyGraphWidget::focusOnCursor()
{
    applyLimits();
    rebuildIndex();
    const QString path = m_host.activePath ? m_host.activePath() : QString{};
    int line = 0;
    int column = 0;
    if (path.isEmpty() || !m_host.cursor || !m_host.cursor(&line, &column)) {
        showEmpty(tr("Open a source file and place the cursor inside a function or class."));
        return;
    }
    const int id = DependencyAnalyzer::symbolAt(m_index, path, line);
    if (id < 0) {
        showEmpty(tr("No function or class at the cursor (line %1 of %2).").arg(line).arg(shortFile(path)));
        if (m_host.message) m_host.message(tr("The cursor is not inside a function, method or class."));
        return;
    }
    m_history.clear();
    m_back->setEnabled(false);
    focusOnSymbol(id);
}

void DependencyGraphWidget::focusOnSymbol(int symbolId)
{
    if (symbolId < 0 || symbolId >= m_index.symbols.size()) return;
    if (m_focus >= 0 && m_focus != symbolId) m_history.push_back(m_focus);
    m_back->setEnabled(!m_history.isEmpty());
    m_focus = symbolId;
    redraw();
}

void DependencyGraphWidget::goBack()
{
    if (m_history.isEmpty()) return;
    m_focus = m_history.takeLast();
    m_back->setEnabled(!m_history.isEmpty());
    redraw();
}

void DependencyGraphWidget::redraw()
{
    if (m_focus < 0 || m_focus >= m_index.symbols.size()) return;
    const auto direction = static_cast<DependencyAnalyzer::Direction>(m_direction->currentData().toInt());
    applyLimits();
    const auto graph = DependencyAnalyzer::subgraph(m_index, m_focus, m_depth->currentData().toInt(), direction, m_maxNodes);
    m_scene->clear();
    const auto &focusSymbol = m_index.symbols.at(m_focus);
    m_title->setText(tr("%1 %2  —  %3:%4").arg(focusSymbol.kind, focusSymbol.name, shortFile(focusSymbol.file)).arg(focusSymbol.line));

    // Columns by layer, rows sorted by file then line.
    QMap<int, QList<int>> columns;
    for (const auto &node : graph.nodes) columns[node.layer].push_back(node.id);
    for (auto &column : columns)
        std::sort(column.begin(), column.end(), [this](int a, int b) {
            const auto &x = m_index.symbols.at(a);
            const auto &y = m_index.symbols.at(b);
            return x.file != y.file ? x.file < y.file : x.line < y.line;
        });
    const QFont font = QApplication::font();
    int nodeWidth = 150;
    QFont measure = font;
    measure.setBold(true);
    measure.setPointSizeF(10.5);
    for (const auto &node : graph.nodes)
        nodeWidth = qMax(nodeWidth, qMin(280, QFontMetrics(measure).horizontalAdvance(m_index.symbols.at(node.id).name) + 30));

    QHash<int, NodeItem *> items;
    QHash<int, int> layerOf;
    m_pathFocus = -1;
    m_nodeItems.clear();
    m_edgeItems.clear();
    m_layerOf.clear();
    for (const auto &node : graph.nodes) layerOf.insert(node.id, node.layer);
    for (auto it = columns.cbegin(); it != columns.cend(); ++it) {
        const int count = static_cast<int>(it.value().size());
        for (int row = 0; row < count; ++row) {
            const int id = it.value().at(row);
            const auto &symbol = m_index.symbols.at(id);
            const qreal x = it.key() * (nodeWidth + kColumnGap);
            const qreal y = (row - (count - 1) / 2.0) * (kNodeHeight + kRowGap);
            auto *item = new NodeItem(QRectF(0, 0, nodeWidth, kNodeHeight), id, kindColor(symbol.kind), id == m_focus);
            item->setPos(x, y);
            item->setTexts(symbol.name, QStringLiteral("%1 · %2:%3").arg(symbol.kind, shortFile(symbol.file)).arg(symbol.line));
            item->setToolTip(QStringLiteral("%1 %2\n%3:%4–%5\nClick: show in editor · Double-click: center graph here")
                                 .arg(symbol.kind, symbol.name, QDir::toNativeSeparators(symbol.file)).arg(symbol.line).arg(symbol.endLine));
            // A single click shows the symbol in the editor, but only once it is clear that no second
            // click follows: revealing at once would leave this tab and swallow the double-click.
            item->onClick = [this](int target) {
                m_pendingReveal = target;
                m_revealTimer.start(QApplication::doubleClickInterval() + 40);
            };
            // Double-click re-centres the graph. Deferred, because it rebuilds the scene and the
            // clicked node is still handling this very event.
            item->onOpen = [this](int target) {
                m_revealTimer.stop();
                QTimer::singleShot(0, this, [this, target] { focusOnSymbol(target); });
            };
            item->onContext = [this](int target) { highlightPathTo(m_pathFocus == target ? -1 : target); };
            item->wasDragged = [this] { return static_cast<GraphView *>(m_view)->dragged(); };
            m_scene->addItem(item);
            items.insert(id, item);
        }
    }

    QColor edgeColor = palette().color(QPalette::Text);
    edgeColor.setAlpha(150);
    for (const auto &edge : graph.edges) {
        NodeItem *from = items.value(edge.from);
        NodeItem *to = items.value(edge.to);
        if (!from || !to) continue;
        const int fromLayer = layerOf.value(edge.from);
        const int toLayer = layerOf.value(edge.to);
        QPointF a;
        QPointF b;
        const QRectF fromRect = from->sceneBoundingRect();
        const QRectF toRect = to->sceneBoundingRect();
        qreal bend = 0.45;
        if (fromLayer < toLayer) { a = QPointF(fromRect.right(), fromRect.center().y()); b = QPointF(toRect.left(), toRect.center().y()); }
        else if (fromLayer > toLayer) { a = QPointF(fromRect.left(), fromRect.center().y()); b = QPointF(toRect.right(), toRect.center().y()); }
        else { a = QPointF(fromRect.right(), fromRect.center().y()); b = QPointF(toRect.right(), toRect.center().y()); bend = 0; }
        QPainterPath path(a);
        if (bend > 0) {
            const qreal dx = std::abs(b.x() - a.x()) * bend;
            const qreal sign = b.x() >= a.x() ? 1 : -1;
            path.cubicTo(a.x() + sign * dx, a.y(), b.x() - sign * dx, b.y(), b.x(), b.y());
        } else {
            path.cubicTo(a.x() + 70, a.y(), b.x() + 70, b.y(), b.x(), b.y());
        }
        // Arrow head at the used end, following the curve's last tangent.
        const QPointF tail = path.pointAtPercent(0.97);
        const QPointF tip = b;
        const qreal angle = std::atan2(tip.y() - tail.y(), tip.x() - tail.x());
        QPolygonF arrow;
        arrow << tip << tip - QPointF(std::cos(angle - 0.45) * 10, std::sin(angle - 0.45) * 10)
              << tip - QPointF(std::cos(angle + 0.45) * 10, std::sin(angle + 0.45) * 10);
        auto *edgeItem = new EdgeItem(path, arrow, edgeColor);
        m_scene->addItem(edgeItem);
        from->addEdge(edgeItem);
        to->addEdge(edgeItem);
        m_edgeItems.push_back({edge.from, edge.to, edgeItem});
    }
    for (auto it = items.cbegin(); it != items.cend(); ++it) m_nodeItems.insert(it.key(), it.value());
    m_layerOf = layerOf;

    m_shownNodes = static_cast<int>(graph.nodes.size());
    m_shownEdges = static_cast<int>(graph.edges.size());
    m_autoFit = true;
    fitGraph();
    m_status->setText(tr("%1 symbols, %2 links in project  ·  showing %3 nodes, %4 links%5%6")
                          .arg(m_index.symbols.size()).arg(m_index.linkCount).arg(m_shownNodes).arg(m_shownEdges)
                          .arg(graph.truncated ? tr("  (truncated)") : QString{},
                               m_unsafe ? tr("  ·  ⚠ unsafe limits on") : QString{}));
}

void DependencyGraphWidget::exportImage()
{
    if (m_scene->items().isEmpty()) return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Dependency Graph"),
                                                      QStringLiteral("dependency-graph.png"), tr("PNG image (*.png)"));
    if (path.isEmpty()) return;
    const QRectF rect = m_scene->itemsBoundingRect().adjusted(-30, -30, 30, 30);
    QImage image(rect.size().toSize() * 2, QImage::Format_ARGB32);
    image.fill(palette().color(QPalette::Base));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    m_scene->render(&painter, QRectF(), rect);
    painter.end();
    image.save(path);
}

void DependencyGraphWidget::fitGraph()
{
    if (m_scene->items().isEmpty()) return;
    const QRectF content = m_scene->itemsBoundingRect().adjusted(-60, -60, 60, 60);
    // Generous padding keeps panning possible whatever the zoom; fitting uses the content only.
    m_scene->setSceneRect(content.adjusted(-content.width() * 2, -content.height() * 2,
                                           content.width() * 2, content.height() * 2));
    m_view->resetTransform();
    m_view->fitInView(content, Qt::KeepAspectRatio);
    // Allow zooming out a bit further than the fitted view, however small that is.
    static_cast<GraphView *>(m_view)->minScale = qMin(0.03, m_view->transform().m11() * 0.5);
    // Small graphs are not blown up past 1.5x.
    if (m_view->transform().m11() > 1.5) {
        m_view->resetTransform();
        m_view->scale(1.5, 1.5);
        m_view->centerOn(content.center());
    }
}

// Right-click: everything fades except the clicked node and the chain of connections that leads
// from it back to the root (the symbol the graph is centred on). -1 clears it.
void DependencyGraphWidget::highlightPathTo(int symbolId)
{
    m_pathFocus = symbolId;
    const auto setAll = [this](double nodeOpacity) {
        for (QGraphicsItem *item : std::as_const(m_nodeItems)) item->setOpacity(nodeOpacity);
        for (const auto &edge : std::as_const(m_edgeItems)) {
            edge.item->setOpacity(nodeOpacity);
            static_cast<EdgeItem *>(edge.item)->setPinned(false);
        }
    };
    if (symbolId < 0 || !m_nodeItems.contains(symbolId)) {
        m_pathFocus = -1;
        setAll(1.0);
        return;
    }
    setAll(0.12);
    // Walk from the node towards the root: every step goes to a neighbour on the same side that is
    // strictly closer to the centre, so only real chains toward the root are lit.
    QSet<int> nodes{symbolId};
    QSet<int> reached;
    QList<int> frontier{symbolId};
    const auto sideOf = [this](int id) { return m_layerOf.value(id); };
    while (!frontier.isEmpty()) {
        const int current = frontier.takeFirst();
        if (reached.contains(current)) continue;
        reached.insert(current);
        for (const auto &edge : std::as_const(m_edgeItems)) {
            int other = -1;
            if (edge.from == current) other = edge.to;
            else if (edge.to == current) other = edge.from;
            else continue;
            const int here = sideOf(current);
            const int there = sideOf(other);
            const bool closer = qAbs(there) < qAbs(here) && (there == 0 || (there > 0) == (here > 0));
            if (!closer) continue;
            nodes.insert(other);
            edge.item->setOpacity(1.0);
            static_cast<EdgeItem *>(edge.item)->setPinned(true);
            frontier.push_back(other);
        }
    }
    for (const int id : std::as_const(nodes)) m_nodeItems.value(id)->setOpacity(1.0);
}

// Reads the limits from the settings. Depths above the normal 6 (and node counts above 120) only
// exist when the user has switched on "Allow deeper graphs (unsafe)".
void DependencyGraphWidget::applyLimits()
{
    const auto value = [this](const QString &key, const QString &fallback) {
        return m_host.setting ? m_host.setting(key, fallback) : fallback;
    };
    const QString flag = value(QStringLiteral("unsafe_deep_graphs"), QStringLiteral("false")).trimmed().toLower();
    m_unsafe = flag == QLatin1String("true") || flag == QLatin1String("1") || flag == QLatin1String("yes")
        || flag == QLatin1String("on");
    m_maxDepth = m_unsafe ? qBound(7, value(QStringLiteral("unsafe_max_depth"), QStringLiteral("12")).toInt(), 50) : 6;
    m_maxNodes = m_unsafe ? qBound(121, value(QStringLiteral("unsafe_max_nodes"), QStringLiteral("600")).toInt(), 5000) : 120;
    if (m_depth->count() == m_maxDepth) return;
    const int current = m_depth->currentData().isValid() ? m_depth->currentData().toInt() : 2;
    const QSignalBlocker blocker(m_depth);
    m_depth->clear();
    for (int depth = 1; depth <= m_maxDepth; ++depth)
        m_depth->addItem(depth > 6 ? tr("⚠ Depth %1").arg(depth) : tr("Depth %1").arg(depth), depth);
    m_depth->setCurrentIndex(qMin(current, m_maxDepth) - 1);
    // Let the pop-up list be as wide as its longest entry instead of eliding it to the box width.
    int widest = 0;
    for (int i = 0; i < m_depth->count(); ++i) widest = qMax(widest, m_depth->fontMetrics().horizontalAdvance(m_depth->itemText(i)));
    m_depth->view()->setMinimumWidth(widest + 48);
    m_depth->setMinimumContentsLength(9);
}

void DependencyGraphWidget::setHost(Host host)
{
    m_host = std::move(host);
    // The setting only chooses the starting state; the check box can still be flipped per session.
    if (m_host.setting) {
        const QString value = m_host.setting(QStringLiteral("imports_only"), QStringLiteral("true")).trimmed().toLower();
        const QSignalBlocker blocker(m_importsOnly);
        m_importsOnly->setChecked(!(value == QLatin1String("false") || value == QLatin1String("0")
                                    || value == QLatin1String("no") || value == QLatin1String("off")));
    }
    applyLimits();
}

// Re-runs the analysis on the files already read (the match mode changed) and keeps the focus.
void DependencyGraphWidget::reanalyze()
{
    if (m_files.isEmpty()) return;
    QString file;
    QString name;
    int line = 0;
    if (m_focus >= 0 && m_focus < m_index.symbols.size()) {
        file = m_index.symbols.at(m_focus).file;
        name = m_index.symbols.at(m_focus).name;
        line = m_index.symbols.at(m_focus).line;
    }
    DependencyAnalyzer::Options options;
    options.importedOnly = m_importsOnly->isChecked();
    m_index = DependencyAnalyzer::build(m_files, options);
    m_focus = -1;
    for (const auto &symbol : m_index.symbols)
        if (symbol.file == file && symbol.name == name && symbol.line == line) { m_focus = symbol.id; break; }
    m_history.clear();
    m_back->setEnabled(false);
    if (m_focus >= 0) redraw();
    else m_status->setText(tr("%1 symbols, %2 links in %3 files").arg(m_index.symbols.size()).arg(m_index.linkCount).arg(m_files.size()));
}

// Refresh: re-reads the project and goes to the function or class under the editor cursor as it is
// now. If the cursor is not inside one, the graph stays on what it showed (found again by name).
void DependencyGraphWidget::refresh()
{
    QString file;
    QString name;
    int line = 0;
    if (m_focus >= 0 && m_focus < m_index.symbols.size()) {
        file = m_index.symbols.at(m_focus).file;
        name = m_index.symbols.at(m_focus).name;
        line = m_index.symbols.at(m_focus).line;
    }
    applyLimits();
    rebuildIndex();
    const QString path = m_host.activePath ? m_host.activePath() : QString{};
    int cursorLine = 0;
    int cursorColumn = 0;
    if (!path.isEmpty() && m_host.cursor && m_host.cursor(&cursorLine, &cursorColumn)) {
        const int id = DependencyAnalyzer::symbolAt(m_index, path, cursorLine);
        if (id >= 0) {
            m_history.clear();
            m_back->setEnabled(false);
            m_focus = -1;               // a fresh start: Back should not return to the old symbol
            focusOnSymbol(id);
            return;
        }
    }
    for (const auto &symbol : m_index.symbols) {
        if (symbol.file == file && symbol.name == name && symbol.line == line) { focusOnSymbol(symbol.id); return; }
    }
    if (m_focus >= 0 && m_focus < m_index.symbols.size()) redraw();
    else showEmpty(tr("Open a source file and place the cursor inside a function or class, then press Refresh."));
}
