#include "dependencygraphwidget.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QMap>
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
#include <QSpinBox>
#include <QVBoxLayout>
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
        if (event->button() == Qt::LeftButton) { event->accept(); if (onClick) onClick(m_id); }
    }
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && onOpen) onOpen(m_id);
    }
    void setHover(bool hover);

private:
    int m_id;
    QColor m_color;
    bool m_focus;
    bool m_hover = false;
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
        setPen(QPen(on ? QColor(QStringLiteral("#f2cc60")) : m_color, on ? 2.6 : 1.4));
        m_highlight = on;
        setZValue(on ? 3 : 1);
        update();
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
    QPolygonF m_arrow;
    QColor m_color;
    bool m_highlight = false;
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

protected:
    void wheelEvent(QWheelEvent *event) override
    {
        const double factor = event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15;
        const double next = transform().m11() * factor;
        if (next < 0.15 || next > 4.0) return;
        scale(factor, factor);
    }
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
    , m_depth(new QSpinBox(this))
    , m_back(new QPushButton(QStringLiteral("‹ Back"), this))
    , m_scene(new QGraphicsScene(this))
    , m_view(new GraphView(m_scene, this))
{
    setObjectName(QStringLiteral("dependencyGraphWidget"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    auto *bar = new QHBoxLayout;
    m_title->setObjectName(QStringLiteral("dependencyGraphTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_direction->setObjectName(QStringLiteral("dependencyGraphDirection"));
    m_direction->addItem(tr("Uses and used by"), int(DependencyAnalyzer::Direction::Both));
    m_direction->addItem(tr("Uses (dependencies)"), int(DependencyAnalyzer::Direction::Uses));
    m_direction->addItem(tr("Used by (dependants)"), int(DependencyAnalyzer::Direction::UsedBy));
    m_depth->setObjectName(QStringLiteral("dependencyGraphDepth"));
    m_depth->setRange(1, 6);
    m_depth->setValue(2);
    m_depth->setPrefix(tr("Depth "));
    m_back->setObjectName(QStringLiteral("dependencyGraphBack"));
    m_back->setEnabled(false);
    auto *refresh = new QPushButton(tr("Refresh"), this);
    refresh->setObjectName(QStringLiteral("dependencyGraphRefresh"));
    auto *exportButton = new QPushButton(tr("Export PNG…"), this);
    exportButton->setObjectName(QStringLiteral("dependencyGraphExport"));
    bar->addWidget(m_back);
    bar->addWidget(m_title, 1);
    bar->addWidget(m_direction);
    bar->addWidget(m_depth);
    bar->addWidget(refresh);
    bar->addWidget(exportButton);
    layout->addLayout(bar);
    m_view->setObjectName(QStringLiteral("dependencyGraphView"));
    m_view->setRenderHint(QPainter::Antialiasing, true);
    m_view->setDragMode(QGraphicsView::ScrollHandDrag);
    m_view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    m_view->setFrameShape(QFrame::NoFrame);
    layout->addWidget(m_view, 1);
    m_status->setObjectName(QStringLiteral("dependencyGraphStatus"));
    layout->addWidget(m_status);

    connect(m_direction, &QComboBox::currentIndexChanged, this, [this] { redraw(); });
    connect(m_depth, &QSpinBox::valueChanged, this, [this] { redraw(); });
    connect(m_back, &QPushButton::clicked, this, [this] { goBack(); });
    connect(refresh, &QPushButton::clicked, this, [this] {
        const QString file = m_focus >= 0 ? m_index.symbols.at(m_focus).file : QString{};
        const QString name = m_focus >= 0 ? m_index.symbols.at(m_focus).name : QString{};
        rebuildIndex();
        for (const auto &symbol : m_index.symbols)
            if (symbol.file == file && symbol.name == name) { focusOnSymbol(symbol.id); return; }
        redraw();
    });
    connect(exportButton, &QPushButton::clicked, this, [this] { exportImage(); });
    showEmpty(tr("Put the cursor inside a function, method or class and run “Show Dependency Graph” (Ctrl+Alt+G)."));
}

void DependencyGraphWidget::showEmpty(const QString &text)
{
    m_scene->clear();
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
    QStringList paths = m_host.projectFiles();
    // The active file may live outside the scanned set (or have unsaved edits): always include it.
    const QString active = m_host.activePath ? m_host.activePath() : QString{};
    if (!active.isEmpty() && !paths.contains(active)) paths.push_back(active);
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
    m_index = DependencyAnalyzer::build(files);
    m_status->setText(tr("%1 symbols, %2 links in %3 files").arg(m_index.symbols.size()).arg(m_index.linkCount).arg(files.size()));
}

void DependencyGraphWidget::focusOnCursor()
{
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
    const auto graph = DependencyAnalyzer::subgraph(m_index, m_focus, m_depth->value(), direction);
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
            item->onClick = [this](int target) {
                const auto &s = m_index.symbols.at(target);
                if (m_host.reveal) m_host.reveal(s.file, s.line);
            };
            item->onOpen = [this](int target) { focusOnSymbol(target); };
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
    }

    m_shownNodes = static_cast<int>(graph.nodes.size());
    m_shownEdges = static_cast<int>(graph.edges.size());
    m_scene->setSceneRect(m_scene->itemsBoundingRect().adjusted(-60, -60, 60, 60));
    m_view->resetTransform();
    m_view->fitInView(m_scene->sceneRect(), Qt::KeepAspectRatio);
    if (m_view->transform().m11() > 1.0) m_view->resetTransform();
    m_view->centerOn(items.value(m_focus));
    m_status->setText(tr("%1 symbols, %2 links in project  ·  showing %3 nodes, %4 links%5")
                          .arg(m_index.symbols.size()).arg(m_index.linkCount).arg(m_shownNodes).arg(m_shownEdges)
                          .arg(graph.truncated ? tr("  (truncated)") : QString{}));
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
