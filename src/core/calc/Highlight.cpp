// SPDX-License-Identifier: GPL-3.0-or-later
#include "calc/Highlight.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace tbh::calc {

QString pinKey(const QString &connectorId, const QString &pinId)
{
    return connectorId + QLatin1Char('/') + pinId;
}

HighlightSet relatedItems(const Harness &harness, const LayoutGraph &graph, const HighlightSeed &seed)
{
    HighlightSet set;
    set.connectors = seed.connectors;
    set.pins = seed.pins;
    set.splices = seed.splices;
    set.freeEnds = seed.freeEnds;
    // A selected cable stands for its wires (not their circuits: a cable is a physical part,
    // like a segment). A wire in a cable no longer brings the rest of the cable: the wire's
    // own circuit is what matters.
    QSet<QString> cableWires;
    for (const Cable &c : harness.cables) {
        if (!seed.cables.contains(c.id))
            continue;
        for (const QString &id : c.wireIds)
            cableWires.insert(id);
        if (c.shielded())
            cableWires.insert(c.shieldWireId);
    }
    set.wires = seed.wires + cableWires;
    set.layoutNodes = seed.layoutNodes;
    set.layoutSegments = seed.layoutSegments;

    // Connectors whose selection is narrowed to pins.
    QSet<QString> pinnedConnectors;
    for (const QString &key : seed.pins)
        pinnedConnectors.insert(key.section(QLatin1Char('/'), 0, 0));

    // What seeded layout nodes stand for; branch points contribute their segments.
    QSet<QString> nodeRefs;
    QSet<QString> seedSegments = seed.layoutSegments;
    for (const LayoutNode &n : harness.layoutNodes) {
        if (!seed.layoutNodes.contains(n.id))
            continue;
        for (const QString &id : n.sharedRefIds)
            nodeRefs.insert(id);
        if (!n.refId.isEmpty())
            nodeRefs.insert(n.refId);
        else
            for (const LayoutSegment &s : harness.layoutSegments)
                if (s.nodeA == n.id || s.nodeB == n.id)
                    seedSegments.insert(s.id);
    }

    auto endTouchesSeed = [&](const Wire &w, bool endB) {
        const WireEnd &end = endB ? w.endB : w.endA;
        const QString key = endKey(w, endB);
        if (nodeRefs.contains(key))
            return true;
        if (const auto *pin = std::get_if<PinRef>(&end)) {
            if (pinnedConnectors.contains(pin->connectorId))
                return seed.pins.contains(pinKey(pin->connectorId, pin->pinId));
            return seed.connectors.contains(pin->connectorId);
        }
        if (const auto *splice = std::get_if<SpliceRef>(&end))
            return seed.splices.contains(splice->spliceId);
        return seed.freeEnds.contains(std::get<FreeEndRef>(end).freeEndId);
    };

    QHash<QString, QString> nodeByRef;
    QHash<QString, std::pair<QString, QString>> segmentNodes;
    for (const LayoutNode &n : harness.layoutNodes)
    {
        if (!n.refId.isEmpty())
            nodeByRef.insert(n.refId, n.id);
        for (const QString &id : n.sharedRefIds)
            nodeByRef.insert(id, n.id);
    }
    for (const LayoutSegment &s : harness.layoutSegments)
        segmentNodes.insert(s.id, {s.nodeA, s.nodeB});

    // Where a wire end is joined to other wires: a splice, a pin (several wires crimped into
    // one terminal) or a free end (one eyelet or flying lead). Different pins, eyelets
    // (ground ones too) and the two ends of a cut are not joined.
    auto junction = [&](const Wire &w, bool endB) -> QString {
        const WireEnd &end = endB ? w.endB : w.endA;
        if (const auto *pin = std::get_if<PinRef>(&end))
            return u"pin:"_s + pinKey(pin->connectorId, pin->pinId);
        if (const auto *splice = std::get_if<SpliceRef>(&end))
            return u"splice:"_s + splice->spliceId;
        return u"free:"_s + std::get<FreeEndRef>(end).freeEndId;
    };
    QHash<QString, QList<int>> wiresAt; // junction -> indexes into harness.wires
    for (int i = 0; i < int(harness.wires.size()); ++i) {
        for (bool endB : {false, true})
            wiresAt[junction(harness.wires[size_t(i)], endB)].append(i);
    }

    // Electrical seeds (selected wires, and wires on selected connectors, pins, splices, free
    // ends or the layout nodes standing for them) bring their whole circuits: every wire
    // reachable through splices and shared terminals.
    QSet<QString> related;
    QList<int> queue;
    for (int i = 0; i < int(harness.wires.size()); ++i) {
        const Wire &w = harness.wires[size_t(i)];
        if (seed.wires.contains(w.id) || endTouchesSeed(w, false) || endTouchesSeed(w, true)) {
            related.insert(w.id);
            queue.append(i);
        }
    }
    while (!queue.isEmpty()) {
        const Wire &w = harness.wires[size_t(queue.takeLast())];
        for (bool endB : {false, true}) {
            for (int next : wiresAt.value(junction(w, endB))) {
                const Wire &other = harness.wires[size_t(next)];
                if (!related.contains(other.id)) {
                    related.insert(other.id);
                    queue.append(next);
                }
            }
        }
    }
    related += cableWires;

    for (const Wire &w : harness.wires) {
        const Route route = graph.route(w);
        // Wires through selected segments (a physical bundle) are related, their circuits not.
        bool isRelated = related.contains(w.id);
        if (!isRelated) {
            for (const QString &segment : route.segmentIds) {
                if (seedSegments.contains(segment)) {
                    isRelated = true;
                    break;
                }
            }
        }
        if (!isRelated)
            continue;

        set.wires.insert(w.id);
        for (bool endB : {false, true}) {
            const WireEnd &end = endB ? w.endB : w.endA;
            if (const auto *pin = std::get_if<PinRef>(&end)) {
                set.connectors.insert(pin->connectorId);
                set.pins.insert(pinKey(pin->connectorId, pin->pinId));
            } else if (const auto *splice = std::get_if<SpliceRef>(&end)) {
                set.splices.insert(splice->spliceId);
            } else {
                set.freeEnds.insert(std::get<FreeEndRef>(end).freeEndId);
            }
            const QString node = nodeByRef.value(endKey(w, endB));
            if (!node.isEmpty())
                set.layoutNodes.insert(node);
        }
        if (route.status == RouteStatus::Ok) {
            for (const QString &segment : route.segmentIds) {
                set.layoutSegments.insert(segment);
                const auto nodes = segmentNodes.value(segment);
                set.layoutNodes.insert(nodes.first);
                set.layoutNodes.insert(nodes.second);
            }
        }
    }
    set.cables = seed.cables;
    for (const Cable &c : harness.cables) {
        if (std::any_of(c.wireIds.begin(), c.wireIds.end(), [&](const QString &id) { return set.wires.contains(id); }))
            set.cables.insert(c.id);
    }
    // Seeded segments' own nodes.
    for (const QString &segment : std::as_const(seedSegments)) {
        if (segmentNodes.contains(segment)) {
            set.layoutSegments.insert(segment);
            set.layoutNodes.insert(segmentNodes.value(segment).first);
            set.layoutNodes.insert(segmentNodes.value(segment).second);
        }
    }
    return set;
}

} // namespace tbh::calc
