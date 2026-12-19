// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Highlight set (PROJECT_PLAN.md 8.4): everything related to a selection, in both views.

#include "calc/WireLength.h"

#include <QSet>

namespace tbh::calc {

// What the user selected. Pins are "connectorId/pinId"; when a connector has selected
// pins, only those pins seed the set (not the whole connector).
struct HighlightSeed
{
    QSet<QString> connectors;
    QSet<QString> pins;
    QSet<QString> splices;
    QSet<QString> freeEnds;
    QSet<QString> wires;
    QSet<QString> layoutNodes;
    QSet<QString> layoutSegments;
    QSet<QString> cables;
};

struct HighlightSet
{
    QSet<QString> connectors;
    QSet<QString> pins; // "connectorId/pinId" of related wire ends
    QSet<QString> splices;
    QSet<QString> wires;
    QSet<QString> freeEnds;
    QSet<QString> layoutNodes;
    QSet<QString> layoutSegments;
    QSet<QString> cables; // cables with a related wire
};

QString pinKey(const QString &connectorId, const QString &pinId);

// Related wires: the whole circuits of seeded wires and of wires on seeded connectors, pins,
// splices, free ends and the layout nodes standing for them, i.e. every wire reachable
// through splices and through terminals several wires share (a pin, an eyelet). Circuits
// stop at connector pins, free ends and cuts; ground eyelets are not joined. Also, without
// following their circuits: wires routed through seeded segments (for a seeded branch point:
// through its segments) and the wires of seeded cables. A wire in a cable does not bring the
// cable's other wires. Then everything those wires touch: their end items and pins, and the
// layout segments and nodes of their routes. Seeds are always included. `cables` lists the
// cables with a related wire (each lane is dimmed or not by its own wire).
HighlightSet relatedItems(const Harness &harness, const LayoutGraph &graph, const HighlightSeed &seed);

} // namespace tbh::calc
