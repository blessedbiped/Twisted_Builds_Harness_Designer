// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Schematic wire routes that keep out of connector boxes. The search over the grid of
// obstacle edges is adapted from the intuitivetuningllc fork (WireRouting.cpp).

#include "model/Harness.h"

#include <QPainterPath>
#include <QPointF>
#include <QRectF>

#include <optional>
#include <vector>

namespace tbh::app {

struct SchematicRoute
{
    std::vector<QPointF> points; // from end A to end B
    bool detoured = false;       // went around an obstacle: no single vertical run to drag
    bool blocked = false;        // no clear route was found; `points` is the usual route anyway
};

// Route from `a` to `b` (the tips of the wire's leads) leaving through `outA` and `outB`, the
// points a short way straight out of each end. With `style` Square or Angle45 the route is
// the usual one: out of both ends, then along a vertical run at `runX` (halfway between
// `outA` and `outB` when empty). Direct goes straight from `outA` to `outB`. When that
// crosses one of `obstacles`, the shortest path of horizontal and vertical legs around them
// is taken instead (detoured); when there is none, the usual route is returned as blocked.
SchematicRoute routeSchematicWire(QPointF a, QPointF outA, QPointF outB, QPointF b, SchematicRouteStyle style,
                                  std::optional<qreal> runX, const std::vector<QRectF> &obstacles);

// Whether the segment from `p` to `q` passes through the inside of `rect` (running along an
// edge does not count).
bool segmentCrossesRect(QPointF p, QPointF q, const QRectF &rect);
bool pathCrossesRects(const QPainterPath &path, const std::vector<QRectF> &rects);

// Polyline through `points` with each corner cut off at 45 degrees, by up to `cut` along each
// leg (less where a leg is shorter than twice that).
QPainterPath chamferedPath(const std::vector<QPointF> &points, qreal cut);

} // namespace tbh::app
