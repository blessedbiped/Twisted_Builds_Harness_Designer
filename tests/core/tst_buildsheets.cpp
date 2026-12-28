// SPDX-License-Identifier: GPL-3.0-or-later
#include "SampleHarness.h"
#include "bom/BuildSheets.h"
#include "io/HarnessJson.h"
#include "model/Fragment.h"

#include <QTest>

using namespace tbh;
using namespace tbh::bom;
using namespace tbh::testing;

namespace {

CutLine line(const QString &name, double gauge, GaugeSystem system, const QString &base,
             const QString &stripe = {})
{
    CutLine c;
    c.name = name;
    c.gauge = Gauge{gauge, system};
    c.baseColor = base;
    c.stripeColor = stripe;
    return c;
}

QStringList names(const std::vector<CutLine> &lines)
{
    QStringList out;
    for (const CutLine &c : lines)
        out << (c.name.isEmpty() ? u"-"_s : c.name);
    return out;
}

} // namespace

class TestBuildSheets : public QObject
{
    Q_OBJECT

private slots:
    void cuttingOrder()
    {
        const std::vector<CutLine> input = {
            line(u"W10"_s, 20, GaugeSystem::Awg, u"BLK"_s),
            line(u"M1"_s, 1.5, GaugeSystem::Mm2, u"BLK"_s),
            line({}, 20, GaugeSystem::Awg, u"blk"_s),
            line(u"W3"_s, 20, GaugeSystem::Awg, u"BLK"_s, u"WHT"_s),
            line(u"W2"_s, 20, GaugeSystem::Awg, u"BLK"_s),
            line(u"W1"_s, 18, GaugeSystem::Awg, u"RED"_s),
            line(u"M2"_s, 2.5, GaugeSystem::Mm2, u"BLK"_s),
        };
        // Hand-sorted:
        //   18 AWG (thickest AWG): W1
        //   20 AWG BLK, no stripe: W2 < W10 (natural order), unnamed last ("blk" = "BLK")
        //   20 AWG BLK/WHT: W3
        //   mm2 after AWG, thickest first: 2.5 (M2), then 1.5 (M1)
        const QStringList expected = {u"W1"_s, u"W2"_s, u"W10"_s, u"-"_s, u"W3"_s, u"M2"_s, u"M1"_s};
        QCOMPARE(names(cutListInCuttingOrder(input)), expected);
    }

    void cuttingOrderNaturalNames()
    {
        // Same gauge and color, so only the names decide the order.
        std::vector<CutLine> input;
        for (const QString &name : {u"W02"_s, u"a10"_s, u"A2-10"_s, u"W1"_s, u"A2-9"_s,
                                    u"A1"_s, u"A2"_s, u"b"_s, u"A"_s})
            input.push_back(line(name, 20, GaugeSystem::Awg, u"BLK"_s));
        // Hand-sorted: letters case-insensitive ("a10" = "A10"), digit runs as numbers,
        // leading zeros ignored ("W02" = 2 > "W1"), a prefix before longer names:
        //   A < A1 < A2 < A2-9 < A2-10 < a10 < b < W1 < W02
        const QStringList expected = {u"A"_s, u"A1"_s, u"A2"_s, u"A2-9"_s, u"A2-10"_s,
                                      u"a10"_s, u"b"_s, u"W1"_s, u"W02"_s};
        QCOMPARE(names(cutListInCuttingOrder(input)), expected);
    }

    void cuttingOrderKeepsTies()
    {
        CutLine a = line({}, 20, GaugeSystem::Awg, u"BLK"_s);
        a.wireId = u"first"_s;
        CutLine b = a;
        b.wireId = u"second"_s;
        const auto sorted = cutListInCuttingOrder({a, b});
        QCOMPARE(sorted[0].wireId, u"first"_s);
        QCOMPARE(sorted[1].wireId, u"second"_s);
    }

    void connectorPinouts()
    {
        Harness h = bomSample();
        h.connectors[0].pins[0].circuitText = u"5V REF"_s;
        const auto tables = pinoutTables(h);
        // ECU, SENSOR, LAMP, then splice S1 (it has wires).
        QCOMPARE(tables.size(), size_t(4));

        const PinoutTable &ecu = tables[0];
        QCOMPARE(ecu.title, u"ECU"_s);
        QCOMPARE(ecu.partNumber, u"ECU-PN"_s);
        QCOMPARE(ecu.description, u"ECU header"_s);
        // Pins 1-4 have one wire each; pin 5 is an empty cavity plug.
        QCOMPARE(ecu.rows.size(), size_t(5));
        QCOMPARE(ecu.rows[0].pin, u"1"_s);
        QCOMPARE(ecu.rows[0].circuit, u"5V REF"_s);
        QCOMPARE(ecu.rows[0].wireId, u"w1"_s);
        QCOMPARE(ecu.rows[0].baseColor, u"RED"_s);
        QCOMPARE(ecu.rows[0].stripeColor, u"WHT"_s);
        QCOMPARE(ecu.rows[0].gauge, (Gauge{18, GaugeSystem::Awg}));
        QCOMPARE(ecu.rows[0].otherEnd, u"SENSOR : 1"_s);
        QCOMPARE(ecu.rows[1].otherEnd, u"S1"_s);         // w2 goes to the splice
        QCOMPARE(ecu.rows[2].otherEnd, u"SENSOR : 2"_s); // w4
        QCOMPARE(ecu.rows[3].otherEnd, u"LAMP : 1"_s);   // w5
        QCOMPARE(ecu.rows[4].pin, u"5"_s);
        QVERIFY(ecu.rows[4].wireId.isEmpty());
        QVERIFY(ecu.rows[4].cavityPlug);

        // w4 runs from ECU pin 3 (end A) to SENSOR pin 2 (end B).
        QCOMPARE(tables[1].title, u"SENSOR"_s);
        QCOMPARE(tables[1].rows[1].otherEnd, u"ECU : 3"_s);
    }

    // #39: each wired cavity names its contact and seal; an end crimped in a pre-made part says so.
    void pinoutContacts()
    {
        Harness h = bomSample();
        std::vector<Pin> &pins = h.connectors[0].pins; // ECU: w1, w2, w4, w5, then an empty plug
        for (Pin &p : pins)
            p.terminalPartNumber = p.sealPartNumber = QString();
        pins[0].terminalPartNumber = u" T-16 "_s;
        pins[0].sealPartNumber = u"S-16"_s;
        pins[1].terminalPartNumber = u"T-20"_s;
        pins[2].contact = PinContact::Shell;
        pins[4].terminalPartNumber = u"T-UNUSED"_s; // no wire: nothing to crimp
        pins[4].sealPartNumber = u"S-PLUG"_s;       // but its plug takes a seal
        h.wires[0].premade = PremadeTag{u"PT-1"_s, u"i1"_s}; // w1 starts at ECU 1
        h.wires[0].crimpA = QString();
        const std::vector<PinoutRow> rows = pinoutTables(h)[0].rows;
        QCOMPARE(rows[0].terminalPartNumber, u"T-16"_s);
        QCOMPARE(rows[0].sealPartNumber, u"S-16"_s);
        QVERIFY(rows[0].crimped);
        QCOMPARE(rows[1].terminalPartNumber, u"T-20"_s);
        QVERIFY(!rows[1].crimped && rows[1].sealPartNumber.isEmpty());
        QCOMPARE(rows[2].contact, PinContact::Shell);
        QCOMPARE(rows[4].terminalPartNumber, QString());
        QCOMPARE(rows[4].sealPartNumber, u"S-PLUG"_s);
    }

    // Pinout rows name the cables a wire is in, and mark a shield.
    void pinoutCables()
    {
        Harness h = sample();
        Cable cb = cable(u"cb"_s, u"TP"_s, {u"w1"_s, u"w4"_s});
        cb.shieldWireId = u"w2"_s;
        h.cables = {cb};
        const auto tables = pinoutTables(h);
        const PinoutTable &ecu = tables[0];
        QCOMPARE(ecu.rows[0].cables, QStringList{u"TP"_s}); // ecu1: w1
        QVERIFY(!ecu.rows[0].shield);
        QCOMPARE(ecu.rows[1].cables, QStringList{u"TP"_s}); // ecu2: w2, the shield
        QVERIFY(ecu.rows[1].shield);
        QVERIFY(ecu.rows[3].cables.isEmpty()); // ecu4: w5
    }

    void splicePinouts()
    {
        const auto tables = pinoutTables(bomSample());
        const PinoutTable &splice = tables[3];
        QCOMPARE(splice.title, u"S1"_s);
        QCOMPARE(splice.partNumber, u"SPL-1"_s);
        QCOMPARE(splice.rows.size(), size_t(2));
        QVERIFY(splice.rows[0].pin.isEmpty());
        QCOMPARE(splice.rows[0].wireId, u"w2"_s);
        QCOMPARE(splice.rows[0].otherEnd, u"ECU : 2"_s);       // w2 ends B at the splice
        QCOMPARE(splice.rows[1].wireId, u"w3"_s);
        QCOMPARE(splice.rows[1].otherEnd, u"Ring terminal"_s); // w3 ends A at the splice
    }

    void factoryItemsAreLeftOut()
    {
        // An add-on to a factory harness: SENSOR and LAMP are factory connectors, and only
        // w4 (ECU 3 to SENSOR 2) is built. w1, w2, w3 and w5 are factory wires.
        Harness h = bomSample();
        h.connectors[1].factory = true;
        h.connectors[1].backshellPartNumber = u"BS-1"_s;
        h.connectors[2].factory = true;
        for (Wire &w : h.wires)
            w.factory = w.id != u"w4"_s;
        const auto tables = pinoutTables(h);
        // ECU, then SENSOR with its one add-on wire; LAMP and splice S1 have no built wires.
        QCOMPARE(tables.size(), size_t(2));

        const PinoutTable &ecu = tables[0];
        QCOMPARE(ecu.rows.size(), size_t(5)); // every pin of a connector being built
        QVERIFY(ecu.rows[0].wireId.isEmpty()); // w1 is a factory wire
        QCOMPARE(ecu.rows[2].wireId, u"w4"_s);
        QVERIFY(ecu.rows[3].wireId.isEmpty()); // w5

        const PinoutTable &sensor = tables[1];
        QCOMPARE(sensor.title, u"SENSOR"_s);
        QCOMPARE(sensor.rows.size(), size_t(1)); // pin 1 has only a factory wire
        QCOMPARE(sensor.rows[0].pin, u"2"_s);
        QCOMPARE(sensor.rows[0].otherEnd, u"ECU : 3"_s);
        QVERIFY(sensor.backshellPartNumber.isEmpty()); // already fitted
    }

    // #45: ECU has wires on pins 1-4 and a cavity plug in 5; pins 6-9 are added empty, 8 with a note.
    void printedPins()
    {
        Harness h = bomSample();
        Connector &ecu = h.connectors[0];
        for (int i = 6; i <= 9; ++i) {
            Pin p;
            p.id = u"ecu%1"_s.arg(i);
            p.label = QString::number(i);
            p.circuitText = u"SPARE"_s; // a name alone is not in use
            ecu.pins.push_back(p);
        }
        ecu.pins[7].notes = u"Leave free"_s;
        auto pins = [&] {
            QStringList list;
            const PinoutTable table = printedPinoutTables(h)[0];
            for (const PinoutRow &r : table.rows)
                list << r.pin;
            return list.join(u',');
        };
        QCOMPARE(pins(), u"1,2,3,4,5,8"_s); // in use, without asking
        QCOMPARE(printedPinoutTables(h)[0].cavities, 9);
        QCOMPARE(printedPinoutTables(h)[0].cavitiesShown, 6);
        QVERIFY(printedPinoutTables(h)[0].wiredLeftOut.isEmpty());
        QCOMPARE(pinoutTables(h)[0].rows.size(), size_t(9)); // the Pinouts tab: every pin
        ecu.printedPins = PrintedPins::All;
        QCOMPARE(pins(), u"1,2,3,4,5,6,7,8,9"_s);
        ecu.printedPins = PrintedPins::Chosen;
        ecu.printPinIds = {u"ecu9"_s, u"ecu1"_s, u"gone"_s};
        QCOMPARE(pins(), u"1,9"_s);
        QCOMPARE(printedPinoutTables(h)[0].wiredLeftOut, u"2-4"_s);
        QCOMPARE(printedPinoutTables(h).back().rows.size(), pinoutTables(h).back().rows.size()); // a splice

        // Kept in the file, and by a copy, whose pins have ids of their own.
        QString error;
        const auto read = io::deserializeHarness(io::serializeHarness(h), &error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->connectors[0].printedPins, PrintedPins::Chosen);
        QCOMPARE(read->connectors[0].printPinIds, ecu.printPinIds);
        assignNewIds(h);
        QCOMPARE(pins(), u"1,9"_s);
    }

    void splicesWithoutWiresAreLeftOut()
    {
        Harness h = sample();
        h.wires.clear();
        const auto tables = pinoutTables(h);
        QCOMPARE(tables.size(), size_t(3)); // the three connectors only
        QCOMPARE(tables[2].rows.size(), size_t(1)); // LAMP: its one pin, no wire
    }
};

QTEST_GUILESS_MAIN(TestBuildSheets)
#include "tst_buildsheets.moc"
