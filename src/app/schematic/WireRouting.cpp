// SPDX-License-Identifier: GPL-3.0-or-later
#include "schematic/WireRouting.h"

#include <QLineF>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>

namespace tbh::app {
namespace {

using Points = std::vector<QPointF>;
constexpr qreal kTolerance = 0.001;

bool clear(QPointF p, QPointF q, const std::vector<QRectF> &obstacles)
{
    return std::none_of(obstacles.begin(), obstacles.end(),
                        [&](const QRectF &rect) { return segmentCrossesRect(p, q, rect); });
}

bool clear(const Points &points, const std::vector<QRectF> &obstacles)
{
    for (size_t i = 1; i < points.size(); ++i) {
        if (!clear(points[i - 1], points[i], obstacles))
            return false;
    }
    return true;
}

bool inside(QPointF p, const std::vector<QRectF> &obstacles)
{
    return std::any_of(obstacles.begin(), obstacles.end(), [&](const QRectF &rect) {
        return rect.adjusted(kTolerance, kTolerance, -kTolerance, -kTolerance).contains(p);
    });
}

// Drops repeated points and points in the middle of a straight leg.
Points compact(const Points &points)
{
    Points result;
    for (const QPointF &p : points) {
        if (!result.empty() && QLineF(result.back(), p).length() < kTolerance)
            continue;
        if (result.size() >= 2) {
            const QPointF u = result.back() - result[result.size() - 2];
            const QPointF v = p - result.back();
            if (std::abs(u.x() * v.y() - u.y() * v.x()) < kTolerance && QPointF::dotProduct(u, v) > 0)
                result.pop_back();
        }
        result.push_back(p);
    }
    return result;
}

// Shortest path of horizontal and vertical legs from `from` to `to` that stays out of every
// obstacle, over the grid of lines through the obstacles' edges and the two ends (A*). Among
// paths of one length it prefers fewer turns. Empty when there is none.
Points detour(QPointF from, QPointF to, const std::vector<QRectF> &obstacles)
{
    if (inside(from, obstacles) || inside(to, obstacles))
        return {};
    std::vector<qreal> xs{from.x(), to.x()};
    std::vector<qreal> ys{from.y(), to.y()};
    for (const QRectF &rect : obstacles) {
        xs.insert(xs.end(), {rect.left(), rect.right()});
        ys.insert(ys.end(), {rect.top(), rect.bottom()});
    }
    for (auto *axis : {&xs, &ys}) {
        std::sort(axis->begin(), axis->end());
        axis->erase(std::unique(axis->begin(), axis->end()), axis->end());
    }
    const size_t width = xs.size();
    const size_t count = width * ys.size();
    const auto indexOf = [&](QPointF p) {
        return size_t(std::lower_bound(ys.begin(), ys.end(), p.y()) - ys.begin()) * width
               + size_t(std::lower_bound(xs.begin(), xs.end(), p.x()) - xs.begin());
    };
    const auto pointOf = [&](size_t i) { return QPointF(xs[i % width], ys[i / width]); };
    // Grid edges inside an obstacle, worked out once: every obstacle edge is a grid line, so
    // a grid edge is either wholly inside an obstacle or wholly outside it. blockedRight[n]:
    // the edge from node n to the node right of it; blockedDown[n]: to the node below it.
    std::vector<char> blockedRight(count, 0);
    std::vector<char> blockedDown(count, 0);
    const auto at = [](const std::vector<qreal> &axis, qreal value) {
        return size_t(std::lower_bound(axis.begin(), axis.end(), value) - axis.begin());
    };
    for (const QRectF &rect : obstacles) {
        const size_t left = at(xs, rect.left()), right = at(xs, rect.right());
        const size_t top = at(ys, rect.top()), bottom = at(ys, rect.bottom());
        for (size_t row = top; row <= bottom; ++row) {
            for (size_t column = left; column <= right; ++column) {
                const size_t node = row * width + column;
                if (row > top && row < bottom && column < right)
                    blockedRight[node] = 1; // a horizontal line through the inside
                if (column > left && column < right && row < bottom)
                    blockedDown[node] = 1;  // a vertical line through the inside
            }
        }
    }
    const auto edgeBlocked = [&](size_t node, size_t direction) {
        switch (direction) {
        case 0: return blockedRight[node - 1] != 0; // left
        case 1: return blockedRight[node] != 0;     // right
        case 2: return blockedDown[node - width] != 0; // up
        default: return blockedDown[node] != 0;     // down
        }
    };
    // A state is a grid point plus the direction it was entered from (0-3, 4 = start), so a
    // turn can cost a little extra.
    constexpr qreal kTurnCost = 1.0;
    const size_t states = count * 5;
    const size_t start = indexOf(from) * 5 + 4;
    const size_t goal = indexOf(to);
    std::vector<qreal> cost(states, std::numeric_limits<qreal>::infinity());
    std::vector<size_t> previous(states, states);
    using Visit = std::pair<qreal, size_t>;
    std::priority_queue<Visit, std::vector<Visit>, std::greater<Visit>> pending;
    cost[start] = 0;
    pending.emplace((to - from).manhattanLength(), start);
    while (!pending.empty()) {
        const auto [estimate, state] = pending.top();
        pending.pop();
        const size_t node = state / 5;
        const size_t heading = state % 5;
        const QPointF here = pointOf(node);
        if (estimate > cost[state] + (to - here).manhattanLength() + kTolerance)
            continue; // a cheaper way here was found after this was queued
        if (node == goal) {
            Points points;
            for (size_t s = state; s != states; s = previous[s])
                points.push_back(pointOf(s / 5));
            std::reverse(points.begin(), points.end());
            return compact(points);
        }
        const size_t x = node % width;
        const std::array<size_t, 4> next{x > 0 ? node - 1 : count, x + 1 < width ? node + 1 : count,
                                         node >= width ? node - width : count,
                                         node + width < count ? node + width : count};
        for (size_t direction = 0; direction < 4; ++direction) {
            const size_t toNode = next[direction];
            if (toNode == count)
                continue;
            const QPointF there = pointOf(toNode);
            const qreal turn = (heading != 4 && heading != direction) ? kTurnCost : 0;
            const qreal through = cost[state] + (there - here).manhattanLength() + turn;
            const size_t nextState = toNode * 5 + direction;
            if (through >= cost[nextState] || edgeBlocked(node, direction))
                continue;
            cost[nextState] = through;
            previous[nextState] = state;
            pending.emplace(through + (to - there).manhattanLength(), nextState);
        }
    }
    return {};
}

} // namespace

bool segmentCrossesRect(QPointF p, QPointF q, const QRectF &rect)
{
    // Clip the segment against the inside of the rect (Liang-Barsky); its edges stay usable.
    const QRectF in = rect.adjusted(kTolerance, kTolerance, -kTolerance, -kTolerance);
    if (in.isEmpty())
        return false;
    qreal first = 0;
    qreal last = 1;
    const auto clip = [&](qreal origin, qreal delta, qreal low, qreal high) {
        if (std::abs(delta) < 1e-12)
            return origin > low && origin < high;
        const qreal toLow = (low - origin) / delta;
        const qreal toHigh = (high - origin) / delta;
        const qreal enter = std::min(toLow, toHigh);
        const qreal leave = std::max(toLow, toHigh);
        first = std::max(first, enter);
        last = std::min(last, leave);
        return first < last;
    };
    return clip(p.x(), q.x() - p.x(), in.left(), in.right()) && clip(p.y(), q.y() - p.y(), in.top(), in.bottom());
}

bool pathCrossesRects(const QPainterPath &path, const std::vector<QRectF> &rects)
{
    for (const QPolygonF &polygon : path.toSubpathPolygons()) {
        for (qsizetype i = 1; i < polygon.size(); ++i) {
            if (!clear(polygon[i - 1], polygon[i], rects))
                return true;
        }
    }
    return false;
}

SchematicRoute routeSchematicWire(QPointF a, QPointF outA, QPointF outB, QPointF b, SchematicRouteStyle style,
                                  std::optional<qreal> runX, const std::vector<QRectF> &obstacles)
{
    const qreal run = runX.value_or((outA.x() + outB.x()) / 2);
    const Points usual{a, outA, QPointF(run, outA.y()), QPointF(run, outB.y()), outB, b};
    if (style == SchematicRouteStyle::Direct) {
        const Points straight{a, outA, outB, b};
        if (clear(straight, obstacles))
            return {straight};
    } else if (clear(usual, obstacles)) {
        return {usual};
    }
    Points around = detour(outA, outB, obstacles);
    if (around.empty() || !clear(a, outA, obstacles) || !clear(outB, b, obstacles))
        return {style == SchematicRouteStyle::Direct ? Points{a, outA, outB, b} : usual, false, true};
    around.insert(around.begin(), a);
    around.push_back(b);
    return {compact(around), true, false};
}

QPainterPath chamferedPath(const std::vector<QPointF> &points, qreal cut)
{
    std::vector<QPointF> p;
    for (const QPointF &point : points) {
        if (p.empty() || QLineF(p.back(), point).length() > 1e-6)
            p.push_back(point);
    }
    QPainterPath path(p.empty() ? QPointF() : p.front());
    for (size_t i = 1; i + 1 < p.size(); ++i) {
        const QLineF in(p[i - 1], p[i]);
        const QLineF out(p[i], p[i + 1]);
        const QPointF dirIn = (p[i] - p[i - 1]) / in.length();
        const QPointF dirOut = (p[i + 1] - p[i]) / out.length();
        if (std::abs(dirIn.x() * dirOut.y() - dirIn.y() * dirOut.x()) < 1e-6) { // straight on
            path.lineTo(p[i]);
            continue;
        }
        const qreal d = std::min({cut, in.length() / 2, out.length() / 2});
        path.lineTo(p[i] - dirIn * d);
        path.lineTo(p[i] + dirOut * d);
    }
    if (p.size() > 1)
        path.lineTo(p.back());
    return path;
}

} // namespace tbh::app
