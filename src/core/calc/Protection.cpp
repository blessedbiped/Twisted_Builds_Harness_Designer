// SPDX-License-Identifier: GPL-3.0-or-later
#include "calc/Protection.h"

#include <algorithm>

namespace tbh::calc {

namespace {
constexpr double kAllowanceMm = 0.5;
}

CoveredSpan protectionSpan(const ProtectionLayer &layer, double segmentLengthMm)
{
    if (!layer.fromNodeB) {
        const double start = layer.offsetMm;
        return {start, layer.lengthMm ? start + *layer.lengthMm : segmentLengthMm};
    }
    const double end = segmentLengthMm - layer.offsetMm;
    return {layer.lengthMm ? end - *layer.lengthMm : 0.0, end};
}

bool spanFits(const CoveredSpan &span, double segmentLengthMm)
{
    return span.lengthMm() > 0 && span.startMm >= -kAllowanceMm && span.endMm <= segmentLengthMm + kAllowanceMm;
}

double protectionCutLengthMm(const ProtectionLayer &layer, double segmentLengthMm)
{
    if (layer.cutLengthMm)
        return std::max(0.0, *layer.cutLengthMm);
    return std::max(0.0, protectionSpan(layer, segmentLengthMm).lengthMm());
}

SleevingFit checkProtectionLayer(const ProtectionLayer &layer, const Sleeving &sleeving, double bundleMm,
                                 double marginPercent)
{
    return checkSleeving(sleeving, layer.underMm.value_or(bundleMm), marginPercent);
}

} // namespace tbh::calc
