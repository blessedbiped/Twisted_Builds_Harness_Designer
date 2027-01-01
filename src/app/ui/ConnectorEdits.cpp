// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ConnectorEdits.h"

#include "schematic/WireLanes.h"

#include "Document.h"
#include "commands/EditOps.h"
#include "commands/UndoBatch.h"
#include "model/Contacts.h"
#include "model/Queries.h"

#include <QCoreApplication>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>

namespace tbh::app {

namespace {
// Translation context for this file (picked up by lupdate).
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::app::ConnectorEdits)
};
} // namespace

namespace {

} // namespace

bool confirmWireRemoval(QWidget *parent, const Harness &harness, const std::vector<QString> &wireIds,
                        const QString &action)
{
    if (wireIds.empty())
        return true;
    constexpr size_t kShown = 25;
    QStringList lines;
    for (size_t i = 0; i < wireIds.size() && i < kShown; ++i) {
        for (const Wire &w : harness.wires) {
            if (w.id == wireIds[i])
                lines << QStringLiteral("• ") + describeWire(harness, w);
        }
    }
    if (wireIds.size() > kShown)
        lines << Tr::tr("...and %n more", nullptr, int(wireIds.size() - kShown));

    QMessageBox box(QMessageBox::Warning, Tr::tr("Delete wires?"),
                    Tr::tr("%1 also deletes %n wire(s):", nullptr, int(wireIds.size())).arg(action),
                    QMessageBox::Ok | QMessageBox::Cancel, parent);
    box.setInformativeText(lines.join(QLatin1Char('\n')));
    box.setDefaultButton(QMessageBox::Cancel);
    box.button(QMessageBox::Ok)->setText(Tr::tr("Delete"));
    return box.exec() == QMessageBox::Ok;
}

void setPinoutLocked(Document *document, const QString &connectorId, bool locked)
{
    const Connector *current = document->model()->find<Connector>(connectorId);
    if (!current || current->pinoutLocked == locked)
        return;
    Connector updated = *current;
    updated.pinoutLocked = locked;
    document->undoStack()->push(new UpdateEntityCommand<Connector>(
        document->model(), std::move(updated), locked ? Tr::tr("Lock pinout") : Tr::tr("Unlock pinout")));
}

bool unlockPinoutToEdit(QWidget *parent, Document *document, const QString &connectorId)
{
    const Connector *connector = document->model()->find<Connector>(connectorId);
    if (!connector)
        return false;
    if (!connector->pinoutLocked)
        return true;
    QMessageBox box(QMessageBox::Question, Tr::tr("Pinout Is Locked"),
                    Tr::tr("The pin names and circuits of %1 are locked.").arg(connector->label),
                    QMessageBox::Yes | QMessageBox::Cancel, parent);
    box.setInformativeText(Tr::tr("Unlock them to change this connector in this harness, e.g. to name an auxiliary "
                                  "output for what it drives. Wires, terminals, seals and notes can be changed either way."));
    box.button(QMessageBox::Yes)->setText(Tr::tr("Unlock"));
    box.setDefaultButton(QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes)
        return false;
    setPinoutLocked(document, connectorId, false);
    return true;
}

bool setPins(QWidget *parent, Document *document, const QString &connectorId, std::vector<Pin> pins,
             const QString &undoText)
{
    HarnessModel *model = document->model();
    const Connector *connector = model->find<Connector>(connectorId);
    if (!connector || connector->pins == pins)
        return false;
    if (!unlockPinoutToEdit(parent, document, connectorId))
        return false;
    connector = model->find<Connector>(connectorId); // as unlocked
    const auto lost = wiresLostByPinChange(model->harness(), *connector, pins);
    if (!confirmWireRemoval(parent, model->harness(), lost, Tr::tr("Removing these pins")))
        return false;
    document->undoStack()->push(setConnectorPins(model, connectorId, std::move(pins), undoText).release());
    return true;
}

bool setContactLines(QWidget *parent, Document *document, const PinRef &pin, const QStringList &lines)
{
    HarnessModel *model = document->model();
    const Connector *connector = model->find<Connector>(pin.connectorId);
    if (!connector)
        return false;
    const Connector before = *connector;
    const auto at = std::find_if(before.pins.begin(), before.pins.end(), [&](const Pin &p) { return p.id == pin.pinId; });
    if (at == before.pins.end())
        return false;
    std::vector<Pin> pins = withContactLines(before.pins, size_t(at - before.pins.begin()), lines);
    if (pins == before.pins)
        return false;
    if (before.pinoutLocked) {
        if (!unlockPinoutToEdit(parent, document, before.id))
            return false;
        return setContactLines(parent, document, pin, lines);
    }
    if (pins.size() > size_t(kMaxPins)) {
        QMessageBox::warning(parent, Tr::tr("Lines in This Contact"),
                             Tr::tr("A connector can have at most %1 pins, counting every line.").arg(kMaxPins));
        return false;
    }
    if (!confirmWireRemoval(parent, model->harness(), wiresLostByPinChange(model->harness(), before, pins),
                            Tr::tr("Removing these lines")))
        return false;
    UndoBatch batch(document->undoStack(), Tr::tr("Set lines in contact"));
    batch.push(setConnectorPins(model, before.id, std::move(pins), Tr::tr("Set lines in contact")));
    batch.push(settleNewLines(model, before));
    return true;
}

bool changePinCount(QWidget *parent, Document *document, const QString &connectorId, int count)
{
    const Connector *connector = document->model()->find<Connector>(connectorId);
    if (!connector)
        return false;
    return setPins(parent, document, connectorId, resizedPins(connector->pins, count),
                   Tr::tr("Change pin count"));
}

bool confirmItemRemoval(QWidget *parent, Document *document, const Selection &selection)
{
    HarnessModel *model = document->model();
    // Explicitly selected wires need no confirmation; wires removed as a side effect do.
    std::vector<QString> implicit;
    for (const QString &id : wiresRemovedWith(model->harness(), selection.connectors, selection.splices, selection.freeEnds, {})) {
        if (!selection.wires.contains(id))
            implicit.push_back(id);
    }
    return confirmWireRemoval(parent, model->harness(), implicit, Tr::tr("Deleting the selection"));
}

} // namespace tbh::app

namespace tbh::app {

bool checkPinConnections(QWidget *parent, Document *document, const PinConnections &connections,
                         QStringList *unknown)
{
    HarnessModel *model = document->model();
    QStringList missing;
    std::vector<QString> removed;
    for (const auto &[pin, text] : connections) {
        const PinConnectionPlan plan = planPinConnections(model->harness(), pin, text);
        missing << plan.unknown;
        removed.insert(removed.end(), plan.removals.begin(), plan.removals.end());
    }
    if (!missing.isEmpty()) {
        missing.removeDuplicates();
        if (unknown)
            *unknown = missing;
        return false;
    }
    return confirmWireRemoval(parent, model->harness(), removed, Tr::tr("Changing these connections"));
}

void applyPinConnections(Document *document, const PinConnections &connections, UndoBatch &batch)
{
    HarnessModel *model = document->model();
    QStringList added; // for their lanes (#14), laid out together at the end
    for (const auto &[pin, text] : connections) {
        // Planned again on the current state: an earlier pin may have wired this one already.
        const PinConnectionPlan plan = planPinConnections(model->harness(), pin, text);
        for (const PinConnectionPlan::Move &move : plan.moves)
            batch.push(setWireEnd(model, move.wireId, move.endB, move.end));
        if (!plan.removals.empty()) {
            const QSet<QString> ids(plan.removals.begin(), plan.removals.end());
            batch.push(removeItems(model, {}, {}, {}, ids));
        }
        const SchematicPlacement *home = model->placement(pin.connectorId);
        for (const WireEnd &end : plan.adds) {
            const WireStyle &style = document->wireStyle();
            Wire wire;
            wire.id = newId();
            wire.endA = pin;
            wire.endB = end;
            wire.baseColor = style.baseColor;
            wire.stripeColor = style.stripeColor;
            wire.gauge = style.gauge;
            wire.wireTypeId = style.wireTypeId;
            SchematicPlacement drawnOn;
            drawnOn.sheetId = home ? home->sheetId : QString();
            const QString sheetKey = Schematic::wireSheetKey(wire.id);
            added << wire.id;
            batch.push(addWire(model, std::move(wire), {{sheetKey, drawnOn}}, Tr::tr("Add wire")));
        }
    }
    batch.push(newWireLanes(model, added, Tr::tr("Add wire")));
}

} // namespace tbh::app
