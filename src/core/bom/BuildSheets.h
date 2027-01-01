// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Rows for the printed build package: the cut list in the order wires are cut, and one
// pinout table per connector and splice.

#include "bom/Bom.h"

namespace tbh::bom {

// The cut list sorted for cutting, so wire from one spool is cut in one go:
//   1. gauge: AWG before mm2, thickest first (AWG low to high, mm2 high to low);
//   2. base color, then stripe (no stripe first), ignoring case;
//   3. wire name in natural order ("W2" before "W10"); unnamed wires last.
// Ties keep their original order.
std::vector<CutLine> cutListInCuttingOrder(std::vector<CutLine> lines);

// One wire end at a connector pin or splice. A pin without wires has one row with an
// empty wireId.
struct PinoutRow
{
    QString pin;     // pinName(); empty for splices
    QString circuit; // pin circuit text
    bool cavityPlug = false;
    QString plugPartNumber;
    // #39: what to crimp on, and the seal, for this wire end; a cavity plug's seal. Empty for
    // splices and pins without wires.
    QString terminalPartNumber;
    QString sealPartNumber;
    PinContact contact = PinContact::Separate;
    // #34: another line of the contact on the row(s) above, which name its terminal and seal.
    bool sameContact = false;
    bool crimped = false; // the end came crimped in a pre-made part
    QString wireId;  // empty: nothing on this pin
    QString circuitId;
    QString wireName;
    QString baseColor;
    QString stripeColor;
    Gauge gauge;
    QString otherEnd; // describeWireEnd() of the wire's other end
    QStringList cables; // labels of the cables the wire is in
    bool shield = false; // the wire is a cable's shield
    QString idents;      // #29: the markers on this end of the wire, as digits
    QString notes;       // the pin's notes (pin table Notes), trimmed
    QString pinId;       // empty for splices
    QString makerColor;  // #31: Pin::makerColor; shown on screen, not printed
};

struct PinoutTable
{
    QString title;       // connector or splice label
    QString partNumber;
    QString description; // connector description, or "Splice"
    std::vector<PinoutRow> rows;
    QString backshellPartNumber; // connectors
    QString strainReliefPartNumber;
    QString bootPartNumber;
    QString notes; // the connector's notes (Properties > Notes), trimmed
    // #16: the housing came with a pre-made part: its part number ("" on a share-safe copy
    // with part numbers hidden; then premade is still true).
    bool premade = false;
    QString premadePartNumber;
    QString itemId;      // the connector or splice
    bool splice = false;
    // #45, connectors, set by printedPinoutTables(): the cavities listed, of how many, and the
    // left out ones that do have wires, as text ("5, 7-9").
    int cavities = 0;
    int cavitiesShown = 0;
    QString wiredLeftOut;
};

// Connectors (every pin, in pin order; each pin's wires in model order), then splices that
// have wires. A wire with both ends on the same item has a row for each end. Factory wires
// are left out; a factory connector lists only its pins with other wires, and none at all
// without them.
std::vector<PinoutTable> pinoutTables(const Harness &harness);
// #45: the same as printed: of each connector only the pins it prints (Connector::printedPins). A
// contact with several lines is listed whole or not at all.
std::vector<PinoutTable> printedPinoutTables(const Harness &harness);

// Suggested tooling (#27): one line per terminal, seal or cavity plug to buy (as the BOM
// counts them: not what comes with a pre-made part, nor factory parts) whose library entry
// names a tool, in BOM order.
struct ToolingLine
{
    QString partNumber;
    QString description; // from the library
    PinPart::Tools tools;
};
std::vector<ToolingLine> toolingLines(const Harness &harness, const Library &library);
std::vector<ToolingLine> toolingLines(const Bom &bom, const Library &library);

// The connector pictures (#28, connectorPicture()) that belong with the pinouts: each once per
// part number, in connector order, with the connectors that use it. Connectors without a
// picture, and factory ones no add-on wire goes to, are left out.
struct ConnectorView
{
    QString partNumber; // may be empty
    QByteArray picture;
    int scale = 100; // percent, from the library (ConnectorPart::viewImageScale)
    QStringList connectors; // labels
};
std::vector<ConnectorView> connectorViews(const Harness &harness, const Library &library);

} // namespace tbh::bom
