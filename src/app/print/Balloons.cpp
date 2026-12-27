// SPDX-License-Identifier: GPL-3.0-or-later
#include "print/Balloons.h"

#include "bom/BomCsv.h"
#include "calc/WireLength.h"
#include "layout/LayoutItems.h"
#include "layout/LayoutScene.h"
#include "model/HarnessModel.h"
#include "ui/NoteItem.h"

#include <QFont>
#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace tbh::app::balloons {

namespace {

const QColor kInk(0x1d, 0x20, 0x24);

constexpr int kPerLine = 6; // numbers on one line of a balloon

QFont balloonFont()
{
    QFont font;
    font.setPixelSize(int(std::lround(8.0 * 1200 / 72))); // 8 pt on the 1/1200 in sheet
    font.setBold(true);
    return font;
}

// A balloon's outline: everything within `corner` of `core`, a point for a circle.
struct Shape
{
    QRectF core;
    qreal corner = 0;
    QRectF box() const { return core.adjusted(-corner, -corner, corner, corner); }
};

// The outline for these numbers, round (0, 0).
Shape shapeOf(const std::vector<int> &numbers, qreal radius)
{
    if (numbers.size() < 2)
        return {QRectF(0, 0, 0, 0), radius};
    const QStringList lines = balloonText(numbers);
    const QFontMetricsF metrics(balloonFont());
    qreal width = 0;
    for (const QString &line : lines)
        width = std::max(width, metrics.horizontalAdvance(line));
    width = std::max(width + radius * 0.9, radius * 2);
    const qreal height = radius * 1.5 + qreal(lines.size() - 1) * metrics.height();
    const qreal corner = radius * 0.5;
    return {QRectF(-width / 2 + corner, -height / 2 + corner, width - 2 * corner, height - 2 * corner), corner};
}

Shape shapeOf(const Balloon &balloon, qreal radius)
{
    Shape shape = shapeOf(balloon.numbers, radius);
    shape.core.translate(balloon.box.center());
    return shape;
}

// The leader, from inside the outline: a wide box has it leave from the side nearest the item.
QLineF leaderOf(const Shape &shape, const QPointF &anchor)
{
    return QLineF(QPointF(std::clamp(anchor.x(), shape.core.left(), shape.core.right()),
                          std::clamp(anchor.y(), shape.core.top(), shape.core.bottom())),
                  anchor);
}

// The point of `box` nearest to `from` on its edge (or `from` itself inside a point box).
QPointF edgePoint(const QRectF &box, const QPointF &from)
{
    if (box.width() <= 0 && box.height() <= 0)
        return box.center();
    return QPointF(std::clamp(from.x(), box.left(), box.right()), std::clamp(from.y(), box.top(), box.bottom()));
}

qreal distance(const QPointF &p, const QRectF &box)
{
    const QPointF nearest(std::clamp(p.x(), box.left(), box.right()), std::clamp(p.y(), box.top(), box.bottom()));
    return QLineF(p, nearest).length();
}

qreal distance(const QPointF &p, const QLineF &line)
{
    const QPointF along = line.p2() - line.p1();
    const qreal length2 = QPointF::dotProduct(along, along);
    const qreal t = length2 > 0 ? std::clamp(QPointF::dotProduct(p - line.p1(), along) / length2, 0.0, 1.0) : 0.0;
    return QLineF(p, line.p1() + along * t).length();
}

bool crosses(const QLineF &line, const QRectF &box)
{
    if (!QRectF(line.p1(), line.p2()).normalized().adjusted(-1, -1, 1, 1).intersects(box))
        return false;
    for (const QLineF &diagonal : {QLineF(box.topLeft(), box.bottomRight()), QLineF(box.topRight(), box.bottomLeft())})
        if (line.intersects(diagonal, nullptr) == QLineF::BoundedIntersection)
            return true;
    return false;
}

qreal distance(const QRectF &a, const QRectF &b)
{
    return std::hypot(std::max({0.0, b.left() - a.right(), a.left() - b.right()}),
                      std::max({0.0, b.top() - a.bottom(), a.top() - b.bottom()}));
}

qreal distance(const QRectF &box, const QLineF &line)
{
    if (crosses(line, box))
        return 0;
    qreal nearest = std::min(distance(line.p1(), box), distance(line.p2(), box));
    for (const QPointF &corner : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()})
        nearest = std::min(nearest, distance(corner, line));
    return nearest;
}

} // namespace

QStringList balloonText(const std::vector<int> &numbers)
{
    const int count = int(numbers.size());
    const int lines = (count + kPerLine - 1) / kPerLine;
    QStringList out;
    for (int i = 0, line = 0; line < lines; ++line) {
        QStringList part;
        for (const int end = i + (count - i + lines - line - 1) / (lines - line); i < end; ++i) // even lines
            part << QString::number(numbers[size_t(i)]);
        out << part.join(QStringLiteral(", ")) + (i < count ? QStringLiteral(",") : QString());
    }
    return out;
}

std::vector<Balloon> placeBalloons(const std::vector<Target> &targets, const std::vector<QRectF> &obstacles,
                                   const QRectF &bounds, qreal radius, const std::vector<QPolygonF> &lines)
{
    const qreal gap = radius * 0.3; // around a balloon
    std::vector<QRectF> taken = obstacles;
    for (const Target &t : targets)
        if (!t.box.isEmpty())
            taken.push_back(t.box);
    // The drawn lines in pieces with their boxes, to skip far ones quickly.
    std::vector<QLineF> pieces;
    for (const QPolygonF &line : lines)
        for (qsizetype i = 1; i < line.size(); ++i)
            pieces.emplace_back(line[i - 1], line[i]);

    std::vector<Shape> shapes; // round (0, 0)
    for (const Target &t : targets)
        shapes.push_back(shapeOf(t.numbers, radius));
    struct Placed
    {
        Shape shape;
        QLineF leader;
    };
    std::vector<std::optional<Placed>> placed(targets.size());
    // What a balloon there costs. Covering something, another balloon or the edge of the page
    // costs more than any distance; leaders that cross each other or run under a balloon, and
    // balloons on a wire bundle, are only avoided where a spot nearby is better.
    constexpr qreal kCovers = 1e7;
    // Stops counting at `limit`: that spot has lost.
    auto cost = [&](size_t self, const Shape &shape, const QLineF &leader, qreal limit) {
        const QPointF anchor = leader.p2();
        qreal total = leader.length();
        if (!bounds.contains(shape.box()))
            total += 100 * kCovers;
        for (const QRectF &r : taken) {
            if (distance(shape.core, r) < shape.corner + gap)
                total += kCovers;
            else if (!r.contains(anchor) && crosses(leader, r))
                total += radius * 2;
            if (total >= limit)
                return total;
        }
        for (size_t i = 0; i < placed.size(); ++i) {
            if (i == self || !placed[i])
                continue;
            const QLineF &other = placed[i]->leader;
            const Shape &otherShape = placed[i]->shape;
            if (distance(shape.core, otherShape.core) < shape.corner + otherShape.corner + gap)
                total += kCovers;
            // How far one's leader stays off the other's outline: behind it, whose line is it?
            const qreal off = std::min(distance(shape.core, other) - shape.corner,
                                       distance(otherShape.core, leader) - otherShape.corner);
            if (off < gap)
                total += radius * (off < 0 ? 60 : 8);
            else if (leader.intersects(other, nullptr) == QLineF::BoundedIntersection
                     && QLineF(anchor, other.p2()).length() > 1) // not two balloons on one spot
                total += radius * 6;
            if (total >= limit)
                return total;
        }
        for (const QLineF &piece : pieces)
            if (distance(shape.core, piece) < shape.corner)
                total += radius * 5;
        return total;
    };
    const qreal furthest = std::hypot(bounds.width(), bounds.height());
    // Placed in turn, then again with all the others in place: the first ones could not know what
    // comes near them.
    bool moved = true;
    for (int pass = 0; moved && pass < 6; ++pass) {
        moved = false;
        for (size_t i = 0; i < targets.size(); ++i) {
            const Target &t = targets[i];
            Placed best;
            qreal bestCost = std::numeric_limits<qreal>::max();
            // Out from the item in rings; a ring further out than the best cost cannot win.
            for (qreal out = shapes[i].corner + 2 * gap; out < furthest && out < bestCost; out += radius / 2) {
                for (int step = 0; step < 24; ++step) {
                    // Up-right first (the usual drawing habit), then alternately to both sides.
                    const int side = (step + 1) / 2 * (step % 2 ? 1 : -1);
                    const qreal angle = (45 + side * 15) * std::numbers::pi / 180;
                    const QPointF d(std::cos(angle), -std::sin(angle));
                    const qreal reach = std::abs(d.x()) * t.box.width() / 2 + std::abs(d.y()) * t.box.height() / 2;
                    const QRectF &core = shapes[i].core;
                    const qreal half = std::abs(d.x()) * core.width() / 2 + std::abs(d.y()) * core.height() / 2;
                    const Shape shape{core.translated(t.box.center() + d * (reach + half + out)), shapes[i].corner};
                    const QLineF leader = leaderOf(shape, edgePoint(t.box, shape.core.center()));
                    const qreal c = cost(i, shape, leader, bestCost) + std::abs(side) * radius * 0.02;
                    if (c < bestCost) {
                        bestCost = c;
                        best = {shape, leader};
                    }
                }
            }
            moved = moved || !placed[i] || placed[i]->shape.core != best.shape.core;
            placed[i] = best;
        }
    }
    std::vector<Balloon> result;
    for (size_t i = 0; i < placed.size(); ++i)
        result.push_back({targets[i].numbers, placed[i]->shape.box(), placed[i]->leader.p2()});
    return result;
}

void paintBalloon(QPainter &painter, const Balloon &balloon, qreal radius)
{
    painter.save();
    const qreal line = radius * 0.06; // about 0.5 pt at 7 mm
    painter.setPen(QPen(kInk, line));
    // Leader: from the balloon's edge to the item, with a small dot there.
    const Shape shape = shapeOf(balloon, radius);
    const QLineF toAnchor = leaderOf(shape, balloon.anchor);
    if (toAnchor.length() > shape.corner) {
        QLineF leader = toAnchor;
        leader.setP1(toAnchor.pointAt(shape.corner / toAnchor.length()));
        painter.drawLine(leader);
        painter.setBrush(kInk);
        painter.drawEllipse(balloon.anchor, radius * 0.12, radius * 0.12);
    }
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(balloon.box, shape.corner, shape.corner);
    painter.setFont(balloonFont());
    const QStringList lines = balloonText(balloon.numbers);
    const qreal step = QFontMetricsF(balloonFont()).height();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const qreal down = (qreal(i) - qreal(lines.size() - 1) / 2) * step;
        painter.drawText(QRectF(balloon.box.left(), balloon.box.center().y() + down - step / 2, balloon.box.width(), step),
                         Qt::AlignCenter, lines[i]);
    }
    painter.restore();
}

Layout layoutTargets(const LayoutScene &scene, const bom::Bom &bom, const QTransform &toPage)
{
    Layout out;
    const Harness &harness = scene.model()->harness();
    const bom::ItemNumbers numbers = bom::itemNumbers(bom);
    auto pageBox = [&](const QGraphicsItem *item) { return toPage.mapRect(item->sceneBoundingRect()); };
    auto symbolBox = [&](const LayoutNodeItem *item) { return toPage.mapRect(item->mapRectToScene(item->symbolRect())); };
    auto spotOn = [&](const QString &segmentId, qreal at) -> std::optional<QRectF> {
        const LayoutSegmentItem *item = scene.segmentItem(segmentId);
        if (!item || !item->isVisible())
            return std::nullopt;
        const QPointF p = toPage.map(item->mapToScene(item->path().pointAtPercent(at)));
        return QRectF(p, QSizeF(0, 0));
    };
    // A caption along a slanted segment, in pieces: one box round all of it would keep balloons
    // off a lot of free paper.
    auto addCaption = [&](const QPolygonF &p) {
        if (p.size() < 4)
            return;
        const bool wide = QLineF(p[0], p[1]).length() >= QLineF(p[1], p[2]).length();
        const QLineF top = wide ? QLineF(p[0], p[1]) : QLineF(p[1], p[2]);
        const QLineF bottom = wide ? QLineF(p[3], p[2]) : QLineF(p[0], p[3]);
        const int count = std::max(1, int(std::ceil(top.length() / std::max(1.0, QLineF(top.p1(), bottom.p1()).length()))));
        for (int i = 0; i < count; ++i) {
            const qreal from = qreal(i) / count, to = qreal(i + 1) / count;
            out.obstacles.push_back(
                QPolygonF{top.pointAt(from), top.pointAt(to), bottom.pointAt(to), bottom.pointAt(from)}.boundingRect());
        }
    };
    // Obstacles: what the balloons must not cover (connector boxes, splice and end symbols,
    // labels and ties, segment captions).
    for (const LayoutNode &n : harness.layoutNodes)
        if (const LayoutNodeItem *item = scene.nodeItem(n.id); item && item->isVisible()) {
            out.obstacles.push_back(symbolBox(item));
            if (!item->label().isEmpty())
                out.obstacles.push_back(toPage.mapRect(item->mapRectToScene(item->labelRect())));
        }
    for (const LayoutAccessory &a : harness.accessories)
        if (const LayoutAccessoryItem *item = scene.accessoryItem(a.id); item && item->isVisible())
            out.obstacles.push_back(pageBox(item));
    for (const LayoutSegment &s : harness.layoutSegments)
        if (const LayoutSegmentItem *item = scene.segmentItem(s.id); item && item->isVisible())
            addCaption(toPage.map(item->mapToScene(item->labelPolygon())));
    for (const Note &n : harness.notes) // flag notes' squares, and notes written on the layout
        if (const NoteItem *item = scene.noteItem(n.id); item && item->isVisible() && !item->isFrame()) {
            for (const QRectF &box : item->boxes())
                out.obstacles.push_back(toPage.mapRect(item->mapRectToScene(box)));
            for (const QLineF &line : item->pointerLines())
                out.lines.push_back(QPolygonF{toPage.map(item->mapToScene(line.p1())), toPage.map(item->mapToScene(line.p2()))});
        }
    for (const LayoutSegment &s : harness.layoutSegments)
        if (const LayoutSegmentItem *item = scene.segmentItem(s.id); item && item->isVisible()) {
            QPolygonF line;
            const QPainterPath path = item->path();
            for (int i = 0; i <= 8; ++i)
                line << toPage.map(item->mapToScene(path.pointAtPercent(i / 8.0)));
            out.lines.push_back(line);
        }

    // Node of a connector / splice / free end (also one sharing a splice or end node).
    auto nodeOf = [&](const QString &refId) -> const LayoutNodeItem * {
        for (const LayoutNode &n : harness.layoutNodes) {
            const bool match = n.refId == refId
                               || std::find(n.sharedRefIds.begin(), n.sharedRefIds.end(), refId) != n.sharedRefIds.end();
            if (match)
                return scene.nodeItem(n.id);
        }
        return nullptr;
    };
    // A cable's balloon sits on the segment that carries most of its conductors.
    const calc::LayoutGraph graph(harness);
    const auto bySegment = calc::wiresBySegment(harness, graph);
    auto cableWires = [&](const QString &cableId) -> QStringList {
        for (const Cable &c : harness.cables)
            if (c.id == cableId)
                return QStringList(c.wireIds.begin(), c.wireIds.end());
        return {};
    };
    auto segmentOf = [&](const QStringList &wireIds) -> QString {
        QString best;
        size_t bestCount = 0;
        for (const LayoutSegment &s : harness.layoutSegments) {
            const auto wires = bySegment.value(s.id);
            const size_t count = size_t(std::count_if(wireIds.begin(), wireIds.end(), [&](const QString &w) {
                return std::find(wires.begin(), wires.end(), w) != wires.end();
            }));
            if (count > bestCount) {
                best = s.id;
                bestCount = count;
            }
        }
        return best;
    };

    for (const bom::ItemPlace &place : bom.places) {
        std::optional<QRectF> box;
        switch (place.kind) {
        case bom::ItemPlace::Kind::Connector:
        case bom::ItemPlace::Kind::Splice:
        case bom::ItemPlace::Kind::SpliceCovering:
        case bom::ItemPlace::Kind::FreeEnd:
            if (const LayoutNodeItem *item = nodeOf(place.id); item && item->isVisible())
                box = symbolBox(item);
            break;
        case bom::ItemPlace::Kind::Accessory:
            if (const LayoutAccessoryItem *item = scene.accessoryItem(place.id); item && item->isVisible())
                box = pageBox(item);
            break;
        case bom::ItemPlace::Kind::Cable:
            box = spotOn(segmentOf(cableWires(place.id)), 0.35); // off the middle, where a sleeve's balloon goes
            break;
        case bom::ItemPlace::Kind::PremadeWire:
            box = spotOn(segmentOf({place.id}), 0.65);
            break;
        case bom::ItemPlace::Kind::Sleeving:
            // The run's middle segment, at its middle.
            box = spotOn(place.segmentIds.value(place.segmentIds.size() / 2), 0.5);
            break;
        }
        const int number = bom::itemNumber(numbers, place);
        if (!box || number <= 0)
            continue;
        // #12: all that is at one spot (a connector and what goes in it, a splice and its
        // covering, splices side by side, layers of sleeving) is in one balloon.
        auto it = std::find_if(out.targets.begin(), out.targets.end(), [&](const Target &t) { return t.box == *box; });
        if (it == out.targets.end())
            it = out.targets.insert(it, Target{{}, *box});
        it->numbers.push_back(number);
    }
    for (Target &t : out.targets) {
        std::sort(t.numbers.begin(), t.numbers.end());
        t.numbers.erase(std::unique(t.numbers.begin(), t.numbers.end()), t.numbers.end());
    }
    return out;
}

QTransform renderTransform(const QRectF &source, const QRectF &target)
{
    if (source.isEmpty())
        return {};
    // As QGraphicsScene::render(): one scale for both axes, the source's top-left corner on
    // the target's (not centred).
    const qreal scale = std::min(target.width() / source.width(), target.height() / source.height());
    return QTransform::fromTranslate(-source.left(), -source.top()) * QTransform::fromScale(scale, scale)
           * QTransform::fromTranslate(target.left(), target.top());
}

} // namespace tbh::app::balloons
