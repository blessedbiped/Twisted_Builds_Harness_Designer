// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bom/Bom.h"

#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QStringList>
#include <QTransform>

#include <vector>

class QPainter;

namespace tbh::app {

class LayoutScene;

// BOM balloons on the printed layout sheet (Phase 10 item 2, step 3). Page units are those of
// the sheets (1/1200 inch).
namespace balloons {

// Balloon size: about 7 mm across (D10-2-3).
constexpr qreal kRadius = 3.5 / 25.4 * 1200;

// One thing to point at: the item numbers of what is there, ascending, and its box on the page
// (a point for a spot on a segment).
struct Target {
    std::vector<int> numbers;
    QRectF box;
};

struct Balloon {
    std::vector<int> numbers;
    QRectF box;     // round the circle, or the rounded box of several numbers
    QPointF anchor; // the leader's end, on the item
};

// #12: what a balloon says, one string per line: "7", or "2, 3, 5" with a long list on several.
QStringList balloonText(const std::vector<int> &numbers);

// D10-2-5 (recommended answer): automatic placement. Each balloon goes as near its target as it
// can while clear of `obstacles`, of the other balloons and of the targets, inside `bounds`; if
// nothing on the page is clear, the spot that touches fewest. It also keeps leaders from
// crossing and circles off `lines` (the wire bundles) where that costs little distance.
std::vector<Balloon> placeBalloons(const std::vector<Target> &targets, const std::vector<QRectF> &obstacles,
                                   const QRectF &bounds, qreal radius = kRadius,
                                   const std::vector<QPolygonF> &lines = {});

// D10-2-3: a circle with the number in 8 pt bold (several numbers: one box with rounded corners,
// as wide as they need), and a thin leader line from it to a small dot on the item.
void paintBalloon(QPainter &painter, const Balloon &balloon, qreal radius = kRadius);

// Where each of `bom`'s places sits on `scene` (only those shown), through `toPage` (scene ->
// page), with the item boxes of the drawing as obstacles. LAMP-style connectors that are not
// placed in the layout have no balloon; all that is at one point shares one.
struct Layout {
    std::vector<Target> targets;
    std::vector<QRectF> obstacles;
    std::vector<QPolygonF> lines; // the segments
};
Layout layoutTargets(const LayoutScene &scene, const bom::Bom &bom, const QTransform &toPage);

// What scene.render(painter, target, source, Qt::KeepAspectRatio) does: scale to fit, the
// source's top-left corner on the target's.
QTransform renderTransform(const QRectF &source, const QRectF &target);

} // namespace balloons
} // namespace tbh::app
