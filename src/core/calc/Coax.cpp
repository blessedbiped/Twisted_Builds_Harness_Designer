// SPDX-License-Identifier: GPL-3.0-or-later
#include "calc/Coax.h"

#include "model/Contacts.h"

#include <QCoreApplication>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>

namespace tbh::calc {

namespace {

class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::calc)
};

QString ohms(double value)
{
    return QString::number(value) + QStringLiteral(" \u03a9");
}

} // namespace

const CoaxPart *coaxPart(const Library &library, const Cable &cable)
{
    return cable.coax ? library.coaxPart(cable.partNumber) : nullptr;
}

std::optional<double> cableJacketMm(const Library &library, const Cable &cable)
{
    if (cable.source != CableSource::Bought)
        return std::nullopt;
    if (cable.jacketOdMm)
        return cable.jacketOdMm;
    const CoaxPart *part = coaxPart(library, cable);
    return part ? part->outerDiameterMm : std::nullopt;
}

std::optional<double> cableImpedanceOhm(const Library &library, const Cable &cable)
{
    if (!cable.coax)
        return std::nullopt;
    if (cable.impedanceOhm)
        return cable.impedanceOhm;
    const CoaxPart *part = coaxPart(library, cable);
    return part ? part->impedanceOhm : std::nullopt;
}

QString coaxName(const Library &library, const Cable &cable)
{
    if (const QString number = cable.partNumber.trimmed(); !number.isEmpty())
        return number;
    const std::optional<double> impedance = cableImpedanceOhm(library, cable);
    return impedance ? Tr::tr("Coax %1").arg(ohms(*impedance)) : Tr::tr("Coax");
}

void addCoaxProblems(const Harness &harness, const Library &library, std::vector<Problem> &problems)
{
    if (harness.cables.empty())
        return;
    QHash<QString, const Wire *> wires;
    for (const Wire &w : harness.wires)
        wires.insert(w.id, &w);
    QHash<QString, const Connector *> connectors;
    for (const Connector &c : harness.connectors)
        connectors.insert(c.id, &c);
    QHash<QString, const FreeEnd *> freeEnds;
    for (const FreeEnd &f : harness.freeEnds)
        freeEnds.insert(f.id, &f);
    auto isBare = [&](const WireEnd &end) {
        const auto *free = std::get_if<FreeEndRef>(&end);
        const FreeEnd *item = free ? freeEnds.value(free->freeEndId) : nullptr;
        return item && item->kind == FreeEndKind::Bare;
    };
    auto connectorAt = [&](const WireEnd &end) -> const Connector * {
        const auto *pin = std::get_if<PinRef>(&end);
        return pin ? connectors.value(pin->connectorId) : nullptr;
    };
    for (const Cable &cable : harness.cables) {
        const QString name = cable.label.isEmpty() ? Tr::tr("(unlabeled)") : cable.label;
        auto add = [&](Problem::Kind kind, const QString &message) { problems.push_back({kind, cable.id, message, {}, {}}); };
        const Wire *shield = wires.value(cable.shieldWireId);
        const Wire *center = cable.wireIds.empty() ? nullptr : wires.value(cable.wireIds.front());
        if (!center || center->factory)
            continue;
        const bool nowhere = shield && isBare(shield->endA) && isBare(shield->endB);
        if (nowhere)
            add(Problem::Kind::ShieldNotConnected, Tr::tr("The shield of cable %1 is not connected at either end.").arg(name));
        if (!cable.coax)
            continue;
        if (!shield)
            add(Problem::Kind::ShieldNotConnected, Tr::tr("Coax %1 has no shield drawn.").arg(name));
        for (const WireEnd *end : {&center->endA, &center->endB}) {
            const Connector *c = connectorAt(*end);
            if (!c)
                continue;
            const QString label = c->label.isEmpty() ? Tr::tr("(unlabeled)") : c->label;
            // Where it should land: this contact's shield line, else the connector's shell.
            const QString shell = shieldPinFor(*c, std::get<PinRef>(*end).pinId);
            const auto shellPin = std::find_if(c->pins.begin(), c->pins.end(), [&](const Pin &p) { return p.id == shell; });
            const bool hasShell = shellPin != c->pins.end();
            const bool landed = shield && std::ranges::any_of(std::array{&shield->endA, &shield->endB}, [&](const WireEnd *e) {
                const auto *pin = std::get_if<PinRef>(e);
                if (!pin || pin->connectorId != c->id)
                    return false;
                // Any pin will do, but not a line of another coax's contact.
                const auto at = std::find_if(c->pins.begin(), c->pins.end(), [&](const Pin &p) { return p.id == pin->pinId; });
                return !hasShell || shellPin->line.isEmpty() || pin->pinId == shell || at == c->pins.end() || at->line.isEmpty();
            });
            if (hasShell && shield && !landed && !nowhere)
                add(Problem::Kind::ShieldNotConnected,
                    Tr::tr("The shield of coax %1 is not connected at %2.").arg(name, label));
            const ConnectorPart *housing = library.connectorPart(c->partNumber);
            if (!housing)
                continue;
            const std::optional<double> impedance = cableImpedanceOhm(library, cable);
            if (impedance && housing->impedanceOhm && std::abs(*impedance - *housing->impedanceOhm) > 0.5)
                add(Problem::Kind::CoaxMismatch, Tr::tr("%1 is a %2 connector; coax %3 is %4.")
                                                     .arg(label, ohms(*housing->impedanceOhm), name, ohms(*impedance)));
            const QString number = cable.partNumber.trimmed();
            if (!number.isEmpty() && !housing->coaxCables.isEmpty()
                && !housing->coaxCables.contains(number, Qt::CaseInsensitive))
                add(Problem::Kind::CoaxMismatch, Tr::tr("%1: connector %2 is made for %3, not for coax %4 (%5).")
                                                     .arg(label, housing->partNumber,
                                                          housing->coaxCables.join(QStringLiteral(", ")), name, number));
        }
    }
}

} // namespace tbh::calc
