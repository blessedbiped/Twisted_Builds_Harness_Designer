// SPDX-License-Identifier: GPL-3.0-or-later
#include "calc/PartFit.h"

#include "calc/Bundle.h"

#include "calc/WireLength.h"
#include "model/Library.h"
#include "model/Queries.h"

#include <QCoreApplication>
#include <QHash>

#include <cmath>
#include <numbers>

namespace tbh::calc {

namespace {

// Translation context for this file (picked up by lupdate).
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::calc::PartFit)
};

constexpr double kTolerance = 0.02;

Fit rangeFit(double value, std::optional<double> min, std::optional<double> max)
{
    if (!min && !max)
        return Fit::Unknown;
    if (min && value < *min * (1 - kTolerance))
        return Fit::TooSmall;
    if (max && value > *max * (1 + kTolerance))
        return Fit::TooLarge;
    return Fit::Fits;
}

std::optional<double> area(const std::optional<Gauge> &gauge)
{
    return gauge ? std::optional<double>(gaugeAreaMm2(*gauge)) : std::nullopt;
}

} // namespace

double gaugeAreaMm2(const Gauge &gauge)
{
    if (gauge.system == GaugeSystem::Mm2)
        return gauge.value;
    const double diameter = 0.127 * std::pow(92.0, (36.0 - gauge.value) / 39.0);
    return std::numbers::pi * diameter * diameter / 4.0;
}

Fit wireSizeFit(const PinPart &part, const Gauge &gauge)
{
    std::optional<double> min = area(part.wireMin);
    std::optional<double> max = area(part.wireMax);
    if (min && max && *min > *max)
        std::swap(min, max); // entered largest first, e.g. "14-16 AWG"
    return rangeFit(gaugeAreaMm2(gauge), min, max);
}

Fit insulationFit(const PinPart &part, double outerDiameterMm)
{
    return rangeFit(outerDiameterMm, part.insulationMinMm, part.insulationMaxMm);
}

Fit bootOpeningFit(const BootOpening &opening, double bundleMm)
{
    if (!opening.expandedMm && !opening.recoveredMm)
        return Fit::Unknown;
    // The bundle must lie between the recovered (smallest) and expanded (largest) diameters.
    if (opening.expandedMm && bundleMm > *opening.expandedMm * (1 + kTolerance))
        return Fit::TooSmall;
    if (opening.recoveredMm && bundleMm < *opening.recoveredMm * (1 - kTolerance))
        return Fit::TooLarge;
    return Fit::Fits;
}

namespace {

QString rangeText(const QString &min, const QString &max)
{
    if (!min.isEmpty() && !max.isEmpty())
        return Tr::tr("%1 to %2").arg(min, max);
    return min.isEmpty() ? Tr::tr("up to %1").arg(max) : Tr::tr("%1 or larger").arg(min);
}

QString sizeRangeText(const PinPart &part)
{
    std::optional<Gauge> min = part.wireMin;
    std::optional<Gauge> max = part.wireMax;
    if (min && max && gaugeAreaMm2(*min) > gaugeAreaMm2(*max))
        std::swap(min, max);
    return rangeText(min ? gaugeText(*min) : QString(), max ? gaugeText(*max) : QString());
}

QString millimeters(double value)
{
    return Tr::tr("%1 mm").arg(QString::number(value, 'g', 4));
}

QString diameterRangeText(const PinPart &part)
{
    return rangeText(part.insulationMinMm ? millimeters(*part.insulationMinMm) : QString(),
                     part.insulationMaxMm ? millimeters(*part.insulationMaxMm) : QString());
}

QString kindName(PinPartKind kind)
{
    switch (kind) {
    case PinPartKind::Seal:
        return Tr::tr("seal");
    case PinPartKind::Plug:
        return Tr::tr("plug");
    case PinPartKind::Terminal:
        break;
    }
    return Tr::tr("terminal");
}

QString wireName(const Wire &w)
{
    if (!w.circuitId.isEmpty())
        return w.circuitId;
    return w.name.isEmpty() ? Tr::tr("the wire") : w.name;
}

} // namespace

void addPartProblems(const Harness &harness, const Library &library, std::vector<Problem> &problems)
{
    QHash<QString, std::vector<const Wire *>> wiresAt; // "connectorId/pinId" or free end id
    for (const Wire &w : harness.wires) {
        for (const WireEnd *end : {&w.endA, &w.endB}) {
            if (const auto *pin = std::get_if<PinRef>(end))
                wiresAt[pin->connectorId + u'/' + pin->pinId].push_back(&w);
            else if (const auto *free = std::get_if<FreeEndRef>(end))
                wiresAt[free->freeEndId].push_back(&w);
        }
    }
    // Where the finding is: the connector's pin (empty for a free end) and its part.
    QString pinId;
    std::optional<PinPartKind> partKind;
    auto report = [&](const QString &itemId, const QString &message) {
        problems.push_back({Problem::Kind::PartMismatch, itemId, message, pinId, partKind});
    };
    auto checkSize = [&](const QString &itemId, const QString &where, const PinPart &part,
                         const std::vector<const Wire *> &wires) {
        if (wires.empty())
            return;
        Gauge gauge = wires.front()->gauge;
        if (wires.size() > 1) {
            double total = 0;
            for (const Wire *w : wires)
                total += gaugeAreaMm2(w->gauge);
            gauge = Gauge{std::round(total * 100) / 100, GaugeSystem::Mm2};
        }
        const Fit fit = wireSizeFit(part, gauge);
        if (fit != Fit::TooSmall && fit != Fit::TooLarge)
            return;
        report(itemId, wires.size() == 1
                           ? Tr::tr("%1: terminal %2 takes %3; its wire %4 is %5.")
                                 .arg(where, part.partNumber, sizeRangeText(part), wireName(*wires.front()),
                                      gaugeText(gauge))
                           : Tr::tr("%1: terminal %2 takes %3; its wires total %4.")
                                 .arg(where, part.partNumber, sizeRangeText(part), gaugeText(gauge)));
    };
    auto checkInsulation = [&](const QString &itemId, const QString &where, const PinPart &part,
                               const std::vector<const Wire *> &wires) {
        if (wires.size() != 1)
            return;
        const WireType *type = library.wireType(wires.front()->wireTypeId);
        const std::optional<double> od = type ? type->outerDiameterMm(wires.front()->gauge) : std::nullopt;
        if (!od)
            return;
        const Fit fit = insulationFit(part, *od);
        if (fit == Fit::TooSmall || fit == Fit::TooLarge)
            report(itemId, Tr::tr("%1: %2 %3 takes insulation %4; wire %5 is %6.")
                               .arg(where, kindName(part.kind), part.partNumber, diameterRangeText(part),
                                    wireName(*wires.front()), millimeters(*od)));
    };

    for (const Connector &c : harness.connectors) {
        const ConnectorPart *housing = library.connectorPart(c.partNumber);
        for (size_t pinIndex = 0; pinIndex < c.pins.size(); ++pinIndex) {
            const Pin &pin = c.pins[pinIndex];
            const QString where = describeWireEnd(harness, PinRef{c.id, pin.id});
            const std::vector<const Wire *> wires = wiresAt.value(c.id + u'/' + pin.id);
            const QString cavitySize = housing ? housing->cavitySizeFor(pin.label, int(pinIndex)) : QString();
            for (const auto &[kind, number] : {std::pair{PinPartKind::Terminal, &pin.terminalPartNumber},
                                               std::pair{PinPartKind::Seal, &pin.sealPartNumber},
                                               std::pair{PinPartKind::Plug, &pin.plugPartNumber}}) {
                const QString partNumber = number->trimmed();
                // A plug part number left on an open cavity (older files) is not fitted.
                if (partNumber.isEmpty() || (kind == PinPartKind::Plug && !pin.isCavityPlug))
                    continue;
                pinId = pin.id;
                partKind = kind;
                if (housing && !housing->parts(kind).contains(partNumber))
                    report(c.id, Tr::tr("%1: %2 %3 is not listed for housing %4.")
                                     .arg(where, kindName(kind), partNumber, housing->partNumber));
                const PinPart *part = library.pinPart(kind, partNumber);
                if (!part)
                    continue;
                if (!contactSizesMatch(part->contactSize, cavitySize))
                    report(c.id, Tr::tr("%1: %2 %3 is size %4; cavity %5 of housing %6 takes size %7.")
                                     .arg(where, kindName(kind), partNumber, part->contactSize, pin.label,
                                          housing->partNumber, cavitySize));
                if (kind == PinPartKind::Terminal)
                    checkSize(c.id, where, *part, wires);
                if (kind != PinPartKind::Plug)
                    checkInsulation(c.id, where, *part, wires);
            }
        }
    }
    pinId.clear();
    partKind.reset();
    for (const Connector &c : harness.connectors) {
        const BootPart *boot = library.bootPart(c.bootPartNumber);
        if (!boot || c.factory)
            continue;
        const QString where = c.label.isEmpty() ? Tr::tr("A connector") : c.label;
        if (!boot->connectors.isEmpty() && !c.partNumber.trimmed().isEmpty()
            && !boot->connectors.contains(c.partNumber.trimmed()))
            report(c.id, Tr::tr("%1: boot %2 is not listed for housing %3.").arg(where, boot->partNumber,
                                                                                    c.partNumber.trimmed()));
        const bool connectorBoot = boot->kind == BootKind::Straight || boot->kind == BootKind::Angle45
                                   || boot->kind == BootKind::Angle90;
        if (!connectorBoot || boot->openings.size() < 2)
            continue;
        std::vector<QString> wireIds;
        for (const Wire &w : harness.wires) {
            const auto *a = std::get_if<PinRef>(&w.endA);
            const auto *b = std::get_if<PinRef>(&w.endB);
            if ((a && a->connectorId == c.id) || (b && b->connectorId == c.id))
                wireIds.push_back(w.id);
        }
        if (wireIds.empty())
            continue;
        const double bundleMm = bundleDiameter(harness, library, wireIds).diameterMm;
        const BootOpening &opening = boot->openings.back();
        switch (bootOpeningFit(opening, bundleMm)) {
        case Fit::TooSmall:
            report(c.id, Tr::tr("%1: boot %2 opening %3 opens to %4; its wires are about %5 across.")
                             .arg(where, boot->partNumber, opening.label, millimeters(*opening.expandedMm),
                                  millimeters(bundleMm)));
            break;
        case Fit::TooLarge:
            report(c.id, Tr::tr("%1: boot %2 opening %3 shrinks to %4, so it will not grip its wires "
                                "(about %5 across).")
                             .arg(where, boot->partNumber, opening.label, millimeters(*opening.recoveredMm),
                                  millimeters(bundleMm)));
            break;
        case Fit::Unknown:
        case Fit::Fits:
            break;
        }
    }
    partKind = PinPartKind::Terminal;
    for (const FreeEnd &f : harness.freeEnds) {
        if (const PinPart *part = library.pinPart(PinPartKind::Terminal, f.terminalPartNumber))
            checkSize(f.id, describeFreeEnd(f), *part, wiresAt.value(f.id));
    }
}

} // namespace tbh::calc
