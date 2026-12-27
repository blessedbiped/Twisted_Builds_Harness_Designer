// SPDX-License-Identifier: GPL-3.0-or-later
#include "SampleHarness.h"
#include "bom/Bom.h"
#include "bom/Cost.h"
#include "calc/Bundle.h"
#include "calc/Coax.h"
#include "io/HarnessJson.h"
#include "io/TbhFile.h"
#include "model/Assembly.h"
#include "model/Library.h"
#include "model/Queries.h"

#include <QTemporaryDir>
#include <QTest>

using namespace tbh;
using namespace tbh::calc;
using namespace tbh::testing;

namespace {

// sample() with w1 (ecu 1 - sensor 1) as the center of coax CX1, an RG-58 whose shield "sh"
// lands on ecu 4 and sensor 2, both shell pins. w4 and w5, which used those pins, are gone.
Harness coaxSample()
{
    Harness h = sample();
    std::erase_if(h.wires, [](const Wire &w) { return w.id == u"w4"_s || w.id == u"w5"_s; });
    h.wires.push_back(wire(u"sh"_s, PinRef{u"ecu"_s, u"ecu4"_s}, PinRef{u"sensor"_s, u"sensor2"_s}));
    h.connectors[0].pins[0].contact = h.connectors[1].pins[0].contact = PinContact::Included;
    h.connectors[0].pins[3].contact = h.connectors[1].pins[1].contact = PinContact::Shell;
    Cable c = cable(u"cx"_s, u"CX1"_s, {u"w1"_s});
    c.coax = true;
    c.twisted = false;
    c.source = CableSource::Bought;
    c.partNumber = u"rg-58"_s; // any case
    c.shieldWireId = u"sh"_s;
    h.cables = {c};
    return h;
}

Library coaxLibrary()
{
    Library library;
    CoaxPart part;
    part.partNumber = u"RG-58"_s;
    part.impedanceOhm = 50;
    part.outerDiameterMm = 5.0;
    part.centerGauge = Gauge{20, GaugeSystem::Awg};
    library.coaxParts = {part};
    return library;
}

QStringList messages(const Harness &h, const Library &library, Problem::Kind kind)
{
    std::vector<Problem> problems;
    addCoaxProblems(h, library, problems);
    QStringList out;
    for (const Problem &p : problems)
        if (p.kind == kind)
            out << p.itemId + u": "_s + p.message;
    return out;
}

} // namespace

class TestCoax : public QObject
{
    Q_OBJECT

private slots:
    void savesAndLoads()
    {
        Harness h = coaxSample();
        h.cables[0].impedanceOhm = 50;
        Library library = coaxLibrary();
        ConnectorPart sma;
        sma.partNumber = u"SMA-1"_s;
        sma.impedanceOhm = 50;
        sma.coaxCables = {u"RG-58"_s, u"RG-174"_s};
        library.connectorParts = {sma};
        QString error;
        const auto read = io::deserializeLibrary(io::serializeLibrary(library), &error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(*read, library);
        QTemporaryDir dir;
        const QString file = dir.filePath(u"coax.tbh"_s);
        QVERIFY2(io::writeTbhFile(file, h, &error), qPrintable(error));
        const auto back = io::readTbhFile(file, &error);
        QVERIFY2(back, qPrintable(error));
        QCOMPARE(back->cables, h.cables);
        QCOMPARE(back->connectors[0].pins, h.connectors[0].pins);
        // Only the coax a harness uses travels with it.
        library.coaxParts.push_back(CoaxPart{u"RG-6"_s, {}, {}, 75, {}, {}, false, {}});
        const Library used = usedLibraryEntries(h, library);
        QCOMPARE(used.coaxParts.size(), size_t(1));
        QCOMPARE(used.coaxParts[0].partNumber, u"RG-58"_s);
    }

    // One bare wire is no cable; one shielded wire is; a coax has one wire and is never twisted.
    void oneConductor()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"x.tbh"_s);
        auto loads = [&](const Harness &h) {
            QString error;
            return io::writeTbhFile(file, h, &error) && io::readTbhFile(file, &error).has_value();
        };
        Harness h = coaxSample();
        QVERIFY(loads(h));
        h.cables[0].twisted = true;
        QVERIFY(!loads(h));
        h = coaxSample();
        h.cables[0].wireIds.push_back(u"w2"_s);
        QVERIFY(!loads(h));
        h = coaxSample();
        h.cables[0].coax = false; // a shielded wire
        QVERIFY(loads(h));
        h.cables[0].shieldWireId.clear();
        QVERIFY(!loads(h));

        // A shielded pair that loses a wire is a shielded wire, a plain pair is no cable.
        h = sample();
        h.cables = {cable(u"a"_s, u"A"_s, {u"w1"_s, u"gone"_s}), cable(u"b"_s, u"B"_s, {u"w2"_s, u"gone"_s})};
        h.cables[1].shieldWireId = u"w3"_s;
        pruneCables(h);
        QCOMPARE(h.cables.size(), size_t(1));
        QCOMPARE(h.cables[0].id, u"b"_s);
        QVERIFY(!h.cables[0].twisted);
    }

    // w1 is cut 810 mm: 750 + 20 ends + 38.5 loop = 808.5, up to a multiple of 5 (tst_wirelength).
    // The coax is that long, once; no wire is bought for its center or shield. Waste 0 % here.
    void countedAsCoax()
    {
        Harness h = coaxSample();
        h.settings.wasteFactorWirePercent = 0;
        Library library = coaxLibrary();
        library.setPrice(PartPrice{PriceKind::Cable, u"rg-58"_s, 2.0, 1000, {}});
        const bom::Bom bom = bom::buildBom(h, library);
        QCOMPARE(bom.cables.size(), size_t(1));
        QCOMPARE(bom.cables[0].kind, bom::CableLine::Kind::Coax);
        QCOMPARE(bom.cables[0].pieces, 1);
        QCOMPARE(bom.cables[0].lengthMm, 810.0);
        QCOMPARE(bom.cables[0].references, QStringList{u"CX1"_s});
        QStringList cut;
        for (const bom::CutLine &line : bom.cutList) {
            cut << line.wireId;
            QCOMPARE(line.coax, line.wireId == u"w1"_s);
            if (line.coax)
                QCOMPARE(line.wireTypeName, u"rg-58"_s);
        }
        QCOMPARE(cut, (QStringList{u"w1"_s, u"w2"_s, u"w3"_s})); // no line for the shield
        int wires = 0;
        for (const bom::WireLine &line : bom.wires)
            wires += line.pieces;
        QCOMPARE(wires, 2); // w2 and w3
        // Terminals: ecu 2 only (w2). The coax pins come with their connectors.
        int terminals = 0;
        for (const bom::PartLine &line : bom.parts)
            if (line.category == bom::PartCategory::Terminal)
                terminals += line.quantity;
        QCOMPARE(terminals, 1);
        h.connectors[0].pins[0].terminalPartNumber = u"CENTER-1"_s; // unless one is named
        const bom::Bom named = bom::buildBom(h, library);
        QVERIFY(std::any_of(named.parts.begin(), named.parts.end(),
                            [](const bom::PartLine &p) { return p.partNumber == u"CENTER-1"_s; }));
    }

    // A coax lead bought as one part: the length typed on the center is the shield's too, and
    // placing it orders the lead, not coax by length as well.
    void savedAsPremade()
    {
        Harness lead = coaxSample();
        std::erase_if(lead.wires, [](const Wire &w) { return w.id != u"w1"_s && w.id != u"sh"_s; });
        std::erase_if(lead.connectors, [](const Connector &c) { return c.id != u"ecu"_s && c.id != u"sensor"_s; });
        lead.splices.clear();
        lead.freeEnds.clear();
        lead.layoutNodes.clear();
        lead.layoutSegments.clear();
        QVERIFY(premadeProblem(lead, u"SMA-36"_s).contains(u"length"_s)); // none typed yet
        lead.wires[0].lengthOverrideMm = 914.4;                           // 36 in, on w1 only
        QCOMPARE(premadeProblem(lead, u"SMA-36"_s), QString());
        makePremade(lead, PremadeKind::Pigtail, u"SMA-36"_s, {}, PremadeIncludes{true, true, true, true, true});
        QCOMPARE(lead.wires[1].id, u"sh"_s);
        QCOMPARE(lead.wires[1].lengthOverrideMm, std::optional(914.4));
        Library library = coaxLibrary();
        library.setPrice(PartPrice{PriceKind::Cable, u"rg-58"_s, 2.0, 1000, {}});
        QCOMPARE(bom::buildBom(lead, library).cables.size(), size_t(1)); // built here: bought by length
        prepareAssembly(lead, Harness{});
        const bom::Bom placed = bom::buildBom(lead, library);
        QCOMPARE(placed.cables.size(), size_t(0));
        QCOMPARE(placed.cutList.size(), size_t(0));
        QCOMPARE(placed.supplied.size(), size_t(1)); // the center, for the whole coax
        QCOMPARE(placed.parts.size(), size_t(1));
        QCOMPARE(placed.parts[0].partNumber, u"SMA-36"_s);
        // Shield braid put over its leads afterwards is bought.
        for (Wire &w : lead.wires)
            if (w.id == lead.cables[0].shieldWireId)
                w.premade = {};
        QCOMPARE(bom::buildBom(lead, library).cables.size(), size_t(1));
        // Other wires still need a length of their own, also in a shielded pair.
        Harness pair = coaxSample();
        pair.wires[0].lengthOverrideMm = 914.4;
        pair.cables[0].coax = false;
        pair.cables[0].wireIds = {u"w1"_s, u"w2"_s};
        std::erase_if(pair.wires, [](const Wire &w) { return w.id == u"w3"_s; });
        for (Wire &w : pair.wires)
            if (w.id == u"w2"_s)
                w.lengthOverrideMm = 914.4;
        QVERIFY(!premadeProblem(pair, u"P-1"_s).isEmpty());
    }

    // One jacket of 5 mm, whatever the wires inside: d = sqrt(5 * 5 / k), k the packing factor.
    void bundleUsesTheJacket()
    {
        Harness h = coaxSample();
        h.settings.packingFactor = 1.0;
        const Library library = coaxLibrary();
        BundleDiameter d = bundleDiameter(h, library, {u"w1"_s, u"sh"_s});
        QCOMPARE(d.diameterMm, 5.0);
        QCOMPARE(d.wireCount, 1);
        h.cables[0].jacketOdMm = 6.0; // typed on the cable: that
        QCOMPARE(bundleDiameter(h, library, {u"w1"_s, u"sh"_s}).diameterMm, 6.0);
        // Size not known: the center as a wire, and still nothing for the shield.
        h.cables[0].jacketOdMm.reset();
        QCOMPARE(bundleDiameter(h, {}, {u"w1"_s, u"sh"_s}).wireCount, 1);
    }

    void shieldProblems()
    {
        const Library library = coaxLibrary();
        const auto kind = Problem::Kind::ShieldNotConnected;
        Harness h = coaxSample();
        QCOMPARE(messages(h, library, kind), QStringList());
        // Trimmed back at the sensor, which has a shell.
        h.freeEnds.push_back(FreeEnd{u"b1"_s, FreeEndKind::Bare, {}, {}, {}});
        Wire &shield = h.wires.back();
        shield.endB = FreeEndRef{u"b1"_s};
        QCOMPARE(messages(h, library, kind), QStringList{u"cx: The shield of coax CX1 is not connected at SENSOR."_s});
        // The bare end is not placed in the layout: nothing to report for that.
        for (const Problem &p : findProblems(h, library))
            QVERIFY2(p.kind != Problem::Kind::UnroutedWire || p.itemId != u"sh"_s, qPrintable(p.message));
        // No shell there: landing it at one end is a choice.
        h.connectors[1].pins[1].contact = PinContact::Separate;
        QCOMPARE(messages(h, library, kind), QStringList());
        h.freeEnds.push_back(FreeEnd{u"b2"_s, FreeEndKind::Bare, {}, {}, {}});
        h.wires.back().endA = FreeEndRef{u"b2"_s};
        QCOMPARE(messages(h, library, kind),
                 QStringList{u"cx: The shield of cable CX1 is not connected at either end."_s});
        h.cables[0].shieldWireId.clear();
        QCOMPARE(messages(h, library, kind), QStringList{u"cx: Coax CX1 has no shield drawn."_s});
    }

    void connectorMismatch()
    {
        const auto kind = Problem::Kind::CoaxMismatch;
        Harness h = coaxSample();
        h.connectors[0].partNumber = u"BNC-75"_s;
        Library library = coaxLibrary();
        ConnectorPart bnc;
        bnc.partNumber = u"BNC-75"_s;
        library.connectorParts = {bnc};
        QCOMPARE(messages(h, library, kind), QStringList()); // nothing known
        library.connectorParts[0].impedanceOhm = 75;
        library.connectorParts[0].coaxCables = {u"RG-59"_s};
        QCOMPARE(messages(h, library, kind),
                 (QStringList{u"cx: ECU is a 75 \u03a9 connector; coax CX1 is 50 \u03a9."_s,
                              u"cx: ECU: connector BNC-75 is made for RG-59, not for coax CX1 (rg-58)."_s}));
        library.connectorParts[0].coaxCables = {u"RG-59"_s, u"RG-58"_s};
        library.connectorParts[0].impedanceOhm = 50;
        QCOMPARE(messages(h, library, kind), QStringList());
    }
};

QTEST_GUILESS_MAIN(TestCoax)
#include "tst_coax.moc"
