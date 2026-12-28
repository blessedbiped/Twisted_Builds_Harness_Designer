// SPDX-License-Identifier: GPL-3.0-or-later
// #34: contacts that carry several lines in one cavity: how they are set up, counted, checked,
// printed and saved.
#include "bom/Bom.h"
#include "bom/BuildSheets.h"
#include "calc/Coax.h"
#include "calc/PartFit.h"
#include "io/HarnessJson.h"
#include "io/PartsCsv.h"
#include "model/Contacts.h"
#include "model/Library.h"
#include "model/Queries.h"

#include <QTest>

using namespace tbh;
using tbh::calc::Problem;
using namespace Qt::StringLiterals;

namespace {

Pin pin(const QString &id, const QString &label)
{
    Pin p;
    p.id = id;
    p.label = label;
    return p;
}

Wire wire(const QString &id, const QString &pinA, const QString &pinB, double awg = 26)
{
    Wire w;
    w.id = id;
    w.name = id;
    w.endA = PinRef{u"j1"_s, pinA};
    w.endB = PinRef{u"j2"_s, pinB};
    w.gauge = {awg, GaugeSystem::Awg};
    w.lengthOverrideMm = 100;
    return w;
}

// J1: cavities 4, 5 and 6; 5 takes the coax contact X12 (center p5, shield s5) with seal SX, 4 and 6
// ordinary contacts T. J2: plain pins a to e. Coax CX1 on cavity 5, a wire each on 4 and 6.
Harness coaxInCavity()
{
    Harness h;
    Connector j1, j2;
    j1.id = u"j1"_s;
    j1.label = u"J1"_s;
    j1.partNumber = u"H"_s;
    j1.pins = {pin(u"p4"_s, u"4"_s), pin(u"p5"_s, u"5"_s), pin(u"p6"_s, u"6"_s)};
    j1.pins[0].terminalPartNumber = j1.pins[2].terminalPartNumber = u"T"_s;
    j1.pins[1].terminalPartNumber = u"X12"_s;
    j1.pins[1].sealPartNumber = u"SX"_s;
    j1.pins = withContactLines(j1.pins, 1, coaxContactLines());
    j1.pins[2].id = u"s5"_s;
    j2.id = u"j2"_s;
    j2.label = u"J2"_s;
    for (const QString &name : {u"a"_s, u"b"_s, u"c"_s, u"d"_s, u"e"_s})
        j2.pins.push_back(pin(name, name));
    h.connectors = {j1, j2};
    h.wires = {wire(u"w4"_s, u"p4"_s, u"a"_s), wire(u"center"_s, u"p5"_s, u"b"_s), wire(u"shield"_s, u"s5"_s, u"c"_s),
               wire(u"w6"_s, u"p6"_s, u"d"_s)};
    Cable c;
    c.id = u"cx"_s;
    c.label = u"CX1"_s;
    c.wireIds = {u"center"_s};
    c.shieldWireId = u"shield"_s;
    c.coax = true;
    c.twisted = false;
    c.source = CableSource::Bought;
    c.partNumber = u"RG174"_s;
    c.jacketOdMm = 2.8;
    h.cables = {c};
    return h;
}

QStringList names(const std::vector<Pin> &pins)
{
    QStringList out;
    for (const Pin &p : pins)
        out << pinName(p);
    return out;
}

QStringList partLines(const Harness &h, const Library &library = {})
{
    QStringList out;
    for (const bom::PartLine &l : bom::buildBom(h, library).parts)
        if (l.category == bom::PartCategory::Terminal || l.category == bom::PartCategory::Seal)
            out << u"%1 x%2 %3"_s.arg(l.partNumber).arg(l.quantity).arg(l.references.join(u"; "_s));
    return out;
}

QStringList partProblems(const Harness &h, const Library &library)
{
    std::vector<Problem> problems;
    calc::addPartProblems(h, library, problems);
    QStringList out;
    for (const Problem &p : problems)
        out << p.message;
    return out;
}

} // namespace

class TestContacts : public QObject
{
    Q_OBJECT

private slots:
    void settingLines()
    {
        std::vector<Pin> pins{pin(u"a"_s, u"1"_s), pin(u"b"_s, u"12"_s), pin(u"c"_s, u"13"_s)};
        pins[1].terminalPartNumber = u"X"_s;
        pins[1].notes = u"note"_s;
        pins = withContactLines(pins, 1, coaxContactLines());
        QCOMPARE(names(pins), (QStringList{u"1"_s, u"12 Center"_s, u"12 Shield"_s, u"13"_s}));
        QCOMPARE(pins[1].id, u"b"_s); // the wire on it stays on the center
        QCOMPARE(pins[1].terminalPartNumber, u"X"_s);
        QVERIFY(pins[2].terminalPartNumber.isEmpty() && pins[2].contact == PinContact::Shell);
        QCOMPARE(cavityCount(pins), 3);
        QCOMPARE(cavityAt(pins, 2), (PinSpan{1, 2}));
        QCOMPARE(cavityIndex(pins, 3), 2);
        const QString shield = pins[2].id;

        // Eight lines and a shield: the center becomes line 1, the shield stays the shield.
        QString error;
        const QStringList eight = *parseContactLines(u"1-8, Shield"_s, &error);
        QCOMPARE(eight.size(), 9);
        pins = withContactLines(pins, 2, eight); // from any line of it
        QCOMPARE(pins.size(), size_t(11));       // 1, nine lines, 13
        QCOMPARE(cavityCount(pins), 3);
        QCOMPARE(pins[1].id, u"b"_s);
        QCOMPARE(pins[9].id, shield);
        QCOMPARE(pinName(pins[9]), u"12 Shield"_s);
        QCOMPARE(pins[1].terminalPartNumber, u"X"_s);

        // Not only eight: as many as it has.
        QCOMPARE(withContactLines(pins, 1, *parseContactLines(u"1-40, Shield"_s, &error)).size(), size_t(43));

        setCavityLabel(pins, 4, u"A"_s);
        QCOMPARE(pinName(pins[1]), u"A 1"_s);
        QCOMPARE(pinName(pins[9]), u"A Shield"_s);
        setCavityLabels(pins, {u"x"_s, u"y"_s, u"z"_s});
        QCOMPARE(pinName(pins[8]), u"y 8"_s);
        QCOMPARE(pinName(pins[10]), u"z"_s);

        // Back to an ordinary pin.
        pins = withContactLines(pins, 5, {});
        QCOMPARE(names(pins), (QStringList{u"x"_s, u"y"_s, u"z"_s}));
        QCOMPARE(pins[1].id, u"b"_s);
        QCOMPARE(pins[1].notes, u"note"_s);
        QVERIFY(!pins[1].sameContact && pins[1].contact == PinContact::Separate);

        // Two in a row stay two.
        pins = withContactLines(withContactLines(pins, 0, coaxContactLines()), 2, coaxContactLines());
        QCOMPARE(cavityCount(pins), 3);
        QCOMPARE(cavityAt(pins, 3), (PinSpan{2, 2}));
    }

    void typedLines()
    {
        QString error;
        QCOMPARE(parseContactLines(u" "_s, &error), QStringList());
        QCOMPARE(parseContactLines(u"Center, Shield"_s, &error), coaxContactLines());
        QVERIFY(!parseContactLines(u"Center"_s, &error));
        QVERIFY(!parseContactLines(u"1-3, 2"_s, &error));
        QCOMPARE(error, u"Line 2 is listed twice."_s);
        QVERIFY(isShieldLine(u"SHIELD"_s) && !isShieldLine(u"Center"_s));
    }

    // One contact and one seal for the cavity, however many of its lines are wired.
    void countedOnce()
    {
        Harness h = coaxInCavity();
        // J1: T on 4 and 6, X12 and SX on 5. J2's four wired pins have no part number.
        const QStringList expected{u"T x2 J1 : 4, 6"_s, u"X12 x1 J1 : 5"_s, u" x4 J2 : a-d"_s, u"SX x1 J1 : 5"_s};
        QCOMPARE(partLines(h), expected);
        // Only the shield wired: still the contact. J2 has three wired pins then.
        std::erase_if(h.wires, [](const Wire &w) { return w.id == u"center"_s; });
        h.cables.clear();
        QCOMPARE(partLines(h)[1], u"X12 x1 J1 : 5"_s);
        // Nothing wired in it: none.
        std::erase_if(h.wires, [](const Wire &w) { return w.id == u"shield"_s; });
        QCOMPARE(partLines(h), (QStringList{u"T x2 J1 : 4, 6"_s, u" x2 J2 : a, d"_s}));
        // On a factory connector the add-on wires need theirs.
        h = coaxInCavity();
        h.connectors[0].factory = true;
        QCOMPARE(partLines(h), expected);
        // Without a part number it is one contact to find, not two: 1 on J1 and 4 on J2.
        h = coaxInCavity();
        h.connectors[0].pins[1].terminalPartNumber.clear();
        QCOMPARE(partLines(h)[1], u" x5 J1 : 5; J2 : a-d"_s);
        // Included with the connector: not bought.
        for (Pin &p : h.connectors[0].pins)
            if (p.id == u"p5"_s)
                p.contact = PinContact::Included;
        QCOMPARE(partLines(h)[1], u" x4 J2 : a-d"_s);
    }

    void pinoutRows()
    {
        Harness h = coaxInCavity();
        QStringList rows;
        const std::vector<bom::PinoutTable> tables = bom::pinoutTables(h);
        for (const bom::PinoutRow &r : tables[0].rows)
            rows << QStringList{r.pin, r.wireName, r.terminalPartNumber, r.sealPartNumber, r.sameContact ? u"same"_s : QString()}
                        .join(u'|');
        QCOMPARE(rows, (QStringList{u"4|w4|T||"_s, u"5 Center|center|X12|SX|"_s, u"5 Shield|shield|||same"_s, u"6|w6|T||"_s}));
        QCOMPARE(describeWireEnd(h, h.wires[2].endA), u"J1 : 5 Shield"_s);
        QCOMPARE(findWireEnd(h, u"J1:5 shield"_s), std::optional(h.wires[2].endA));
        QCOMPARE(findWireEnd(h, u"J1:5"_s), std::optional(h.wires[1].endA)); // the first line
        // The contact is named on its first row, wired or not; with no wire at all, nowhere.
        std::erase_if(h.wires, [](const Wire &w) { return w.id == u"center"_s; });
        h.cables.clear();
        QCOMPARE(bom::pinoutTables(h)[0].rows[1].terminalPartNumber, u"X12"_s);
        std::erase_if(h.wires, [](const Wire &w) { return w.id == u"shield"_s; });
        QVERIFY(bom::pinoutTables(h)[0].rows[1].terminalPartNumber.isEmpty());
        QVERIFY(!bom::pinoutTables(h)[0].rows[2].sameContact);
    }

    // #45: a contact prints whole: its terminal is named on its first line, wired or not.
    void printedWhole()
    {
        Harness h = coaxInCavity();
        std::erase_if(h.wires, [](const Wire &w) { return w.id != u"shield"_s; });
        h.cables.clear();
        const bom::PinoutTable table = bom::printedPinoutTables(h)[0];
        QCOMPARE(table.rows.size(), size_t(2));
        QCOMPARE(table.rows[0].pin, u"5 Center"_s);
        QCOMPARE(table.rows[0].terminalPartNumber, u"X12"_s);
        QCOMPARE(table.cavities, 3);
        QCOMPARE(table.cavitiesShown, 1);
    }

    void shownPins()
    {
        const Connector c = coaxInCavity().connectors[0];
        QString error;
        const QStringList all{u"p4"_s, u"p5"_s, u"s5"_s, u"p6"_s};
        QCOMPARE(parseShownPins(c, u"4-6"_s, &error), all);
        QCOMPARE(shownPinsText(c, all), u"4-6"_s);
        QCOMPARE(parseShownPins(c, u"5"_s, &error), (QStringList{u"p5"_s, u"s5"_s}));
        QCOMPARE(parseShownPins(c, u"5 shield"_s, &error), QStringList{u"s5"_s});
        QCOMPARE(shownPinsText(c, {u"p4"_s, u"s5"_s}), u"4, 5 Shield"_s);
    }

    void checks()
    {
        Harness h = coaxInCavity();
        ConnectorPart housing;
        housing.partNumber = u"H"_s;
        housing.cavityLabels = {u"x"_s, u"y"_s, u"z"_s}; // labeled otherwise: matched by cavity
        housing.cavitySizes = {u"20"_s, u"12"_s, u"20"_s};
        housing.terminals = {u"T"_s, u"X12"_s};
        housing.seals = {u"SX"_s};
        PinPart t, x;
        t.partNumber = u"T"_s;
        t.contactSize = u"20"_s;
        x.partNumber = u"X12"_s;
        x.contactSize = u"12"_s;
        x.lines = coaxContactLines();
        x.wireMin = Gauge{28, GaugeSystem::Awg};
        x.wireMax = Gauge{24, GaugeSystem::Awg};
        x.insulationMinMm = 2.5; // the cable's jacket, 2.8 mm
        x.insulationMaxMm = 3.0;
        Library l;
        l.connectorParts = {housing};
        l.pinParts = {t, x};
        // Cavity 6 is the third of the housing though its pin is the fourth. The shield's gauge
        // (say 10 AWG) is not crimped in the center.
        h.wires[2].gauge = {10, GaugeSystem::Awg};
        QCOMPARE(partProblems(h, l), QStringList());
        h.wires[1].gauge = {18, GaugeSystem::Awg};
        h.cables[0].jacketOdMm = 5;
        const QStringList bad = partProblems(h, l);
        QCOMPARE(bad.size(), 2);
        QVERIFY2(bad[0].startsWith(u"J1 : 5 Center: terminal X12 takes"_s), qPrintable(bad[0]));
        QVERIFY2(bad[1].contains(u"the jacket of cable CX1 is 5"_s), qPrintable(bad[1]));
        h = coaxInCavity();
        l.pinParts[1].lines = {u"1"_s, u"2"_s, u"3"_s};
        QCOMPARE(partProblems(h, l), QStringList{u"J1 : 5: terminal X12 has 3 lines (1-3); the pin is set up for 2."_s});
    }

    // Two coax in cavities next to each other: each shield belongs on its own contact.
    void shieldsLandOnTheirOwn()
    {
        Harness h = coaxInCavity();
        Connector &j1 = h.connectors[0];
        QCOMPARE(shieldPinFor(j1, u"p5"_s), u"s5"_s);
        QVERIFY(shieldPinFor(j1, u"p4"_s).isEmpty()); // not another contact's
        j1.pins = withContactLines(j1.pins, 3, coaxContactLines());
        const QString other = shieldPinFor(j1, u"p6"_s);
        QVERIFY(!other.isEmpty() && other != u"s5"_s);
        auto coaxProblems = [&] {
            std::vector<Problem> problems;
            calc::addCoaxProblems(h, {}, problems);
            return problems.size();
        };
        QCOMPARE(coaxProblems(), size_t(0));
        h.wires[2].endA = PinRef{u"j1"_s, other};
        QCOMPARE(coaxProblems(), size_t(1));
        h.wires[2].endA = PinRef{u"j1"_s, u"p4"_s}; // taken out to a pin on purpose
        QCOMPARE(coaxProblems(), size_t(0));
    }

    void savedAndImported()
    {
        Harness h = coaxInCavity();
        PinPart x;
        x.partNumber = u"X12"_s;
        x.lines = {u"1"_s, u"2"_s, u"Shield"_s};
        h.library.pinParts = {x};
        QString error;
        const auto read = io::deserializeHarness(io::serializeHarness(h), &error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->connectors[0].pins, h.connectors[0].pins);
        QCOMPARE(read->library.pinParts[0].lines, x.lines);

        const io::PartsCsv csv = io::readPartsCsv("Type,Part number,Lines\nterminal,A,\"1-8, Shield\"\nterminal,B,\n"
                                                  "terminal,C,Center\n");
        QCOMPARE(csv.pinParts.size(), size_t(2));
        QCOMPARE(csv.pinParts[0].lines.size(), 9);
        QVERIFY(csv.pinParts[1].lines.isEmpty());
        QCOMPARE(csv.problems.size(), 1);
        // A replaced part keeps its lines where the file has none.
        Library library;
        library.pinParts = {x};
        int added = 0, replaced = 0;
        io::mergeImportedParts(library, io::readPartsCsv("Type,Part number\nterminal,X12\n"), &added, &replaced, {});
        QCOMPARE(replaced, 1);
        QCOMPARE(library.pinParts[0].lines, x.lines);
    }
};

QTEST_GUILESS_MAIN(TestContacts)
#include "tst_contacts.moc"
