// SPDX-License-Identifier: GPL-3.0-or-later
#include "model/HarnessModel.h"

#include <QSignalSpy>
#include <QTest>

using namespace tbh;
using namespace Qt::StringLiterals;

class TestHarnessModel : public QObject
{
    Q_OBJECT

private slots:
    void resetReplacesHarness()
    {
        HarnessModel model;
        QSignalSpy spy(&model, &HarnessModel::harnessReset);
        Harness h;
        h.info.name = u"A"_s;
        model.reset(h);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(model.harness().info.name, u"A"_s);
    }

    void setInfoEmitsOnlyOnChange()
    {
        HarnessModel model;
        QSignalSpy spy(&model, &HarnessModel::infoChanged);
        HarnessInfo info;
        info.name = u"B"_s;
        model.setInfo(info);
        QCOMPARE(spy.count(), 1);
        model.setInfo(info);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(model.harness().info.name, u"B"_s);
    }

    void cutMarksEmitOnlyOnChange()
    {
        HarnessModel model;
        QSignalSpy spy(&model, &HarnessModel::cutMarksChanged);
        model.setCutMark(u"w1"_s, CutMark{u"w1"_s, 100.0});
        model.setCutMark(u"w2"_s, CutMark{u"w2"_s, std::nullopt});
        QCOMPARE(spy.count(), 2);
        model.setCutMark(u"w1"_s, CutMark{u"w1"_s, 100.0}); // same
        model.setCutMark(u"w3"_s, std::nullopt);             // not marked
        QCOMPARE(spy.count(), 2);
        QCOMPARE(model.cutMark(u"w1"_s)->cutMm, std::optional(100.0));
        QVERIFY(!model.cutMark(u"w3"_s));

        model.setCutMark(u"w1"_s, CutMark{u"w1"_s, 120.0}); // replaced in place
        QCOMPARE(model.harness().cutMarks,
                 (std::vector<CutMark>{CutMark{u"w1"_s, 120.0}, CutMark{u"w2"_s, std::nullopt}}));
        model.setCutMark(u"w1"_s, std::nullopt);
        QCOMPARE(model.harness().cutMarks.size(), size_t(1));
        QCOMPARE(spy.count(), 4);
        model.clearCutMarks();
        model.clearCutMarks();
        QVERIFY(model.harness().cutMarks.empty());
        QCOMPARE(spy.count(), 5);
    }

    void unitsSymbols()
    {
        QCOMPARE(unitsSymbol(Units::Inches), u"in"_s);
        QCOMPARE(unitsSymbol(Units::Millimeters), u"mm"_s);
        QCOMPARE(unitsSymbol(Units::Centimeters), u"cm"_s);
        for (Units u : {Units::Inches, Units::Millimeters, Units::Centimeters})
            QCOMPARE(unitsFromSymbol(unitsSymbol(u)), std::optional<Units>(u));
        QVERIFY(!unitsFromSymbol(u"ft"_s));
        QCOMPARE(HarnessInfo().units, Units::Inches);
    }

    void newIdIsUniqueUuid()
    {
        const QString a = newId();
        QCOMPARE(a.size(), 36);
        QVERIFY(a != newId());
    }
};

QTEST_GUILESS_MAIN(TestHarnessModel)
#include "tst_harnessmodel.moc"
