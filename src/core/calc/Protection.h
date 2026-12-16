// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Protection layers: extra sleeving over part or all of a layout segment.

#include "calc/Bundle.h"
#include "model/Harness.h"

namespace tbh::calc {

// Where a layer sits along its segment, in mm from the segment's nodeA.
struct CoveredSpan
{
    double startMm = 0.0;
    double endMm = 0.0;
    double lengthMm() const { return endMm - startMm; }
};

// From nodeA: offset to offset + length (to the segment's end without a length). From nodeB
// the same measured back from the far end. Not clamped: see spanFits.
CoveredSpan protectionSpan(const ProtectionLayer &layer, double segmentLengthMm);
// The span has a length and lies within the segment (0.5 mm allowance for rounding).
bool spanFits(const CoveredSpan &span, double segmentLengthMm);

// Length to cut before waste: the manual cut length, else the covered length (never below 0).
double protectionCutLengthMm(const ProtectionLayer &layer, double segmentLengthMm);

// The layer's sleeving over its underlay: the measured diameter under it, else the bundle.
SleevingFit checkProtectionLayer(const ProtectionLayer &layer, const Sleeving &sleeving, double bundleMm,
                                 double marginPercent);

} // namespace tbh::calc
