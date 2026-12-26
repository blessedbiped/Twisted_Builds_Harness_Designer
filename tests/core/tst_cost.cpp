// SPDX-License-Identifier: GPL-3.0-or-later
// The cost sheet and the library's prices (#7).
#include "SampleHarness.h"
#include "bom/Cost.h"
#include "io/HarnessJson.h"
#include "model/Library.h"

#include <QTest>

using namespace tbh;
using namespace tbh::bom;
using namespace tbh::testing;

namespace {

const CostLine *lineFor(const CostSheet &sheet, const QString &key)
{
    for (const CostLine &line : sheet.lines)
        if (line.key == key)
            return &line;
    return nullptr;
}

} // namespace

class TestCost : public QObject
{
    Q_OBJECT

private slots:
    /* bomSample(): terminals T-1 x3 and T-2 x2, seal S-1 x2, plug PLUG-1 x1, sleeving pet-6
       750 mm, one roll item TAPE x2. No waste here (settings at 0 %).                       */
    void linesAndTotal()
    {
        Harness h = bomSample();
        h.settings.wasteFactorWirePercent = 0;
        h.settings.wasteFactorSleevingPercent = 0;
        Library library = bomLibrary();
        library.setPrice({PriceKind::Part, u"T-1"_s, 0.115, 100, u"2026-12-01"_s});
        library.setPrice({PriceKind::Part, u"T-2"_s, 0.2, 1, {}});
        library.setPrice({PriceKind::Sleeving, u"pet-6"_s, 1.30, 1, {}}); // per meter
        library.setPrice({PriceKind::Part, u"TAPE"_s, 7.25, 1, {}});
        const CostSheet sheet = costSheet(buildBom(h, library), library);
        const CostLine *t1 = lineFor(sheet, u"T-1"_s);
        QVERIFY(t1);
        QCOMPARE(t1->quantity, 3.0);
        QCOMPARE(*t1->cost, 0.35); // 3 x 0.115 = 0.345, to the cent 0.35
        QCOMPARE(t1->minQuantity, 100);
        QCOMPARE(t1->priceDate, u"2026-12-01"_s);
        QVERIFY(!costNote(*t1).isEmpty()); // 3 bought at the price for 100
        QCOMPARE(*lineFor(sheet, u"T-2"_s)->cost, 0.4); // 2 x 0.20
        const CostLine *braid = lineFor(sheet, u"pet-6"_s);
        QVERIFY(braid && braid->perLength);
        QCOMPARE(braid->quantity, 750.0);
        QCOMPARE(*braid->cost, 0.98); // 0.75 m x 1.30 = 0.975
        QCOMPARE(*lineFor(sheet, u"TAPE"_s)->cost, 14.5); // 2 x 7.25
        // 0.35 + 0.40 + 0.98 + 14.50 = 16.23; every other line has no price and is counted.
        QCOMPARE(sheet.total, 16.23);
        QCOMPARE(sheet.withoutPrice, int(sheet.lines.size()) - 4);
        QVERIFY(!sheet.complete());
        QVERIFY(!costMissingText(sheet).isEmpty());
        QVERIFY(!lineFor(sheet, u"S-1"_s)->cost); // not counted as free

        const std::vector<QStringList> rows = costRows(sheet, Units::Inches);
        QCOMPARE(rows.size(), sheet.lines.size() + 1);
        QCOMPARE(rows.front().size(), 10);
        const QString csv = costToCsv(sheet, Units::Inches, u"$"_s);
        QVERIFY(csv.contains(u"Cost ($)"_s));
        QVERIFY(csv.contains(u"16.23"_s));
    }

    void wireIncludesWaste()
    {
        Harness h = sample();
        h.wires = {h.wires[3]}; // w4, 1000 mm by hand
        h.wires[0].wireTypeId = u"txl"_s;
        h.wires[0].gauge = Gauge{18, GaugeSystem::Awg};
        h.wires[0].baseColor = u"RED"_s;
        h.settings.wasteFactorWirePercent = 10;
        Library library;
        library.setPrice({PriceKind::Wire, wirePriceKey(u"txl"_s, h.wires[0].gauge), 0.5, 1, {}});
        const CostSheet sheet = costSheet(buildBom(h, library), library);
        const CostLine *wire = lineFor(sheet, u"txl|18 AWG"_s);
        QVERIFY(wire);
        QCOMPARE(wire->quantity, 1100.0); // 1000 + 10 %
        QCOMPARE(*wire->cost, 0.55);      // 1.1 m x 0.50
    }

    void everythingPricedIsComplete()
    {
        const Harness h = bomSample();
        Library library = bomLibrary();
        const CostSheet first = costSheet(buildBom(h, library), library);
        QCOMPARE(first.total, 0.0);
        for (const CostLine &line : first.lines)
            if (!line.key.isEmpty())
                library.setPrice({line.kind, line.key, 1.0, 1, {}});
        const CostSheet sheet = costSheet(buildBom(h, library), library);
        double sum = 0;
        int blank = 0;
        for (const CostLine &line : sheet.lines) {
            QCOMPARE(line.price.has_value(), !line.key.isEmpty());
            sum += line.cost.value_or(0);
            blank += line.key.isEmpty();
        }
        QVERIFY(std::abs(sheet.total - sum) < 1e-6);
        QCOMPARE(sheet.withoutPrice, blank);
    }

    void lengthsAndText()
    {
        QCOMPARE(priceLengthUnit(Units::Inches), u"ft"_s);
        QCOMPARE(priceLengthUnit(Units::Millimeters), u"m"_s);
        // $0.10 a foot: 0.10 / 0.3048 m = 0.328084 a meter, and back.
        QVERIFY(std::abs(pricePerMeter(0.10, Units::Inches) - 0.328084) < 1e-6);
        QVERIFY(std::abs(pricePerShownLength(pricePerMeter(0.10, Units::Inches), Units::Inches) - 0.10) < 1e-12);
        QCOMPARE(pricePerMeter(0.10, Units::Centimeters), 0.10);
        QCOMPARE(unitPriceText(1.5), u"1.50"_s);
        QCOMPARE(unitPriceText(0.2244), u"0.2244"_s);
        QCOMPARE(moneyText(1234.5, QLocale(QLocale::English, QLocale::UnitedStates)), u"1,234.50"_s);
    }

    void pricesAsText_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<double>("price"); // -1: none
        QTest::newRow("dollar") << u"$1.66"_s << 1.66;
        QTest::newRow("plain") << u"0.22443"_s << 0.22443;
        QTest::newRow("thousands") << u"1,234.50"_s << 1234.5;
        QTest::newRow("euro") << u"1,66 €"_s << 1.66;
        QTest::newRow("ambiguous") << u"1,234"_s << -1.0;
        QTest::newRow("empty") << QString() << -1.0;
        QTest::newRow("words") << u"Quote"_s << -1.0;
        QTest::newRow("code") << u"USD 1.66"_s << 1.66;
        QTest::newRow("a guess") << u"about 3"_s << -1.0;
        QTest::newRow("negative") << u"-2"_s << -1.0;
    }
    void pricesAsText()
    {
        QFETCH(QString, text);
        QFETCH(double, price);
        QCOMPARE(parsePrice(text).value_or(-1.0), price);
    }

    void keptInTheLibrary()
    {
        Library library = bomLibrary();
        library.setPrice({PriceKind::Part, u"T-1"_s, 0.21, 16000, u"2026-12-01"_s});
        library.setPrice({PriceKind::Wire, u"txl|18 AWG"_s, 0.5, 1, {}});
        library.setPrice({PriceKind::Item, u"Assembly"_s, 60, 1, {}});
        QString error;
        const auto read = io::deserializeLibrary(io::serializeLibrary(library), &error);
        QVERIFY2(read, qPrintable(error));
        QVERIFY(*read == library);
        // The user's own price wins; prices they lack come along.
        Library other;
        other.setPrice({PriceKind::Part, u"T-1"_s, 9.99, 1, {}});
        other.setPrice({PriceKind::Part, u"T-2"_s, 0.2, 1, {}});
        const Library merged = mergeLibraries(library, other);
        QCOMPARE(merged.price(PriceKind::Part, u"T-1"_s)->price, 0.21);
        QCOMPARE(merged.price(PriceKind::Part, u"T-2"_s)->price, 0.2);
        library.clearPrice(PriceKind::Part, u"T-1"_s);
        QVERIFY(!library.price(PriceKind::Part, u"T-1"_s));
    }

    // A harness goes to customers and other shops: what the user pays never goes with it.
    void neverInAHarnessFile()
    {
        const Harness h = bomSample();
        Library library = bomLibrary();
        for (const CostLine &line : costSheet(buildBom(h, library), library).lines)
            if (!line.key.isEmpty())
                library.setPrice({line.kind, line.key, 1.0, 1, {}});
        QVERIFY(!library.prices.empty());
        QVERIFY(usedLibraryEntries(h, library).prices.empty());
    }
};

QTEST_GUILESS_MAIN(TestCost)
#include "tst_cost.moc"
