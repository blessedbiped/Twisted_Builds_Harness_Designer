// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/SampleHarness.h"
#include "Document.h"
#include "Translations.h"
#include "bom/BomView.h"
#include "ui/Format.h"
#include "commands/EntityCommands.h"

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>

using namespace tbh;
using namespace tbh::app;
using namespace tbh::testing;

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QPushButton *buttonNamed(QWidget *root, const QString &text)
{
    for (auto *b : root->findChildren<QPushButton *>()) {
        if (b->text() == text)
            return b;
    }
    return nullptr;
}

} // namespace

class TestBomView : public QObject
{
    Q_OBJECT

private slots:
    void tablesFollowTheModel()
    {
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        Harness h = bomSample();
        h.info.units = Units::Millimeters;
        document.model()->reset(h);
        BomView view(&document);
        QTRY_COMPARE(view.currentBom().wires.size(), size_t(2));
        auto *wires = view.findChild<QTableWidget *>(u"wireTable"_s);
        QCOMPARE(wires->rowCount(), 2);
        QCOMPARE(view.findChild<QTableWidget *>(u"cutListTable"_s)->rowCount(), 5);
        QCOMPARE(wires->item(0, 5)->text(), formatLength(1333.5, Units::Millimeters));
        QVERIFY(view.findChild<QLabel *>()->text().contains(u"4"_s)); // 4 flagged lines

        // A gauge edit regroups live.
        Wire w2 = *document.model()->find<Wire>(u"w2"_s);
        w2.gauge = Gauge{16, GaugeSystem::Awg};
        document.undoStack()->push(new UpdateEntityCommand<Wire>(document.model(), w2, u"gauge"_s));
        QTRY_COMPARE(view.currentBom().wires.size(), size_t(3));
    }

    void extrasAreUndoable()
    {
        Document document;
        BomView view(&document);
        buttonNamed(&view, u"Add Item"_s)->click();
        QCOMPARE(document.model()->harness().bomExtras.size(), size_t(1));
        QTableWidget *extras = view.findChild<QTableWidget *>(u"extrasTable"_s);
        QTRY_COMPARE(extras->rowCount(), 1);
        extras->item(0, 2)->setText(u"3.5"_s); // quantity
        QCOMPARE(document.model()->harness().bomExtras[0].quantity, 3.5);
        extras->item(0, 2)->setText(u"lots"_s); // invalid: ignored
        QCOMPARE(document.model()->harness().bomExtras[0].quantity, 3.5);
        document.undoStack()->undo();
        QCOMPARE(document.model()->harness().bomExtras[0].quantity, 1.0);
        document.undoStack()->undo();
        QVERIFY(document.model()->harness().bomExtras.empty());
    }

    // M5 acceptance: a complete harness exports a BOM whose wire and sleeving totals
    // match the hand-calculated fixtures (tests/core/tst_bom.cpp).
    void exportMatchesFixtures()
    {
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        Harness h = bomSample();
        h.info.units = Units::Millimeters;
        document.model()->reset(h);
        BomView view(&document);
        QTRY_COMPARE(view.currentBom().wires.size(), size_t(2));

        QTemporaryDir dir;
        QString error;
        const QString combined = dir.filePath(u"bom.csv"_s);
        QVERIFY2(view.writeCsv(combined, false, u"x"_s, &error), qPrintable(error));
        const QByteArray data = readFile(combined);
        QVERIFY(data.startsWith("\xEF\xBB\xBF")); // UTF-8 BOM for spreadsheets
        const QString text = QString::fromUtf8(data.mid(3));
        QVERIFY(text.contains(u"RED,WHT,18 AWG,,2,1270,1333.5,0\r\n"_s));
        QVERIFY(text.contains(u"BLK,,20 AWG,,3,1105,1160.3,1\r\n"_s));
        QVERIFY(text.contains(u"PET,1/4 in,2,750,787.5\r\n"_s));
        QVERIFY(text.contains(u"Shrink,3/8 in,1,120,126\r\n"_s));

        QVERIFY2(view.writeCsv(dir.path(), true, u"harness"_s, &error), qPrintable(error));
        for (const char *section : {"wires", "cut-list", "sleeving", "parts", "other-items"})
            QVERIFY2(QFile::exists(dir.filePath(u"harness-%1.csv"_s.arg(QLatin1StringView(section)))), section);

        QVERIFY(!view.writeCsv(dir.filePath(u"no/such/dir/x.csv"_s), false, u"x"_s, &error));
        QVERIFY(!error.isEmpty());
    }

    void cutMarksTickOffWires()
    {
        QStandardPaths::setTestModeEnabled(true);
        installTranslators(*QCoreApplication::instance()); // English plural forms
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        document.model()->reset(bomSample());
        BomView view(&document);
        auto *cut = view.findChild<QTableWidget *>(u"cutListTable"_s);
        auto *summary = view.findChild<QLabel *>(u"cutSummary"_s);
        QCOMPARE(cut->rowCount(), 5);
        QCOMPARE(cut->horizontalHeaderItem(0)->text(), u"Cut"_s);
        QCOMPARE(summary->text(), u"0 of 5 wires cut."_s);
        // Opens in cutting order: # runs 1..5 down the table.
        for (int r = 0; r < 5; ++r)
            QCOMPARE(cut->item(r, 1)->text(), QString::number(r + 1));
        QVERIFY(!document.isModified());

        // Ticking a routed wire stores its cut length; not on the undo stack.
        int routed = -1;
        for (int r = 0; r < 5 && routed < 0; ++r) {
            if (!cut->item(r, 10)->text().isEmpty())
                routed = r;
        }
        QVERIFY(routed >= 0);
        const QString wireId = cut->item(routed, 0)->data(Qt::UserRole).toString();
        const double lengthMm = cut->item(routed, 10)->data(Qt::UserRole).toDouble();
        cut->item(routed, 0)->setCheckState(Qt::Checked);
        QVERIFY(document.model()->cutMark(wireId));
        QCOMPARE(document.model()->cutMark(wireId)->cutMm, std::optional(lengthMm));
        QVERIFY(document.isModified());
        QCOMPARE(document.undoStack()->count(), 0);
        QCOMPARE(summary->text(), u"1 of 5 wires cut."_s);

        // Saved with the harness; reopening keeps it and is not modified.
        QTemporaryDir dir;
        const QString file = dir.filePath(u"marks.tbh"_s);
        QString error;
        QVERIFY2(document.saveAs(file, &error), qPrintable(error));
        QVERIFY(!document.isModified());
        Document reopened;
        reopened.model()->setUserLibrary(bomLibrary());
        QVERIFY2(reopened.open(file, &error), qPrintable(error));
        QVERIFY(!reopened.isModified());
        BomView reopenedView(&reopened);
        auto *reopenedCut = reopenedView.findChild<QTableWidget *>(u"cutListTable"_s);
        int checked = 0;
        for (int r = 0; r < 5; ++r) {
            if (reopenedCut->item(r, 0)->checkState() == Qt::Checked) {
                ++checked;
                QCOMPARE(reopenedCut->item(r, 0)->data(Qt::UserRole).toString(), wireId);
            }
        }
        QCOMPARE(checked, 1);

        // Changing the wire's length afterwards flags it with the old length.
        Wire w = *document.model()->find<Wire>(wireId);
        w.lengthOverrideMm = lengthMm + 100.0;
        document.undoStack()->push(new UpdateEntityCommand<Wire>(document.model(), w, u"length"_s));
        const Units units = document.model()->harness().info.units;
        QTRY_VERIFY(summary->text().contains(u"changed length"_s));
        int flagged = 0;
        for (int r = 0; r < 5; ++r) {
            QTableWidgetItem *done = cut->item(r, 0);
            if (done->data(Qt::UserRole).toString() == wireId) {
                QVERIFY(!done->icon().isNull());
                QCOMPARE(done->toolTip(), u"Length changed since it was cut: was %1."_s.arg(formatLength(lengthMm, units)));
                ++flagged;
            }
        }
        QCOMPARE(flagged, 1);
        // Undoing the length edit leaves the mark alone and clears the flag.
        document.undoStack()->undo();
        QTRY_VERIFY(!summary->text().contains(u"changed length"_s));
        QVERIFY(document.model()->cutMark(wireId));

        // Unticking and clearing.
        for (int r = 0; r < 5; ++r)
            cut->item(r, 0)->setCheckState(Qt::Checked);
        QCOMPARE(document.model()->harness().cutMarks.size(), size_t(5));
        QCOMPARE(summary->text(), u"5 of 5 wires cut."_s);
        cut->item(0, 0)->setCheckState(Qt::Unchecked);
        QCOMPARE(document.model()->harness().cutMarks.size(), size_t(4));
        view.clearCutMarks(false);
        QVERIFY(document.model()->harness().cutMarks.empty());
        QCOMPARE(summary->text(), u"0 of 5 wires cut."_s);
        QCOMPARE(document.undoStack()->count(), 1); // only the (undone) length edit
    }

    void screenshot()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        document.model()->reset(bomSample());
        BomView view(&document);
        view.resize(1100, 500);
        view.show();
        QTest::qWait(20);
        view.grab().save(out + u"/m5-bom-wire.png"_s);
        auto *tabs = view.findChild<QTabWidget *>();
        tabs->setCurrentIndex(3);
        QTest::qWait(20);
        view.grab().save(out + u"/m5-bom-parts.png"_s);
        // Cut list with two wires ticked off.
        auto *cut = view.findChild<QTableWidget *>(u"cutListTable"_s);
        cut->item(0, 0)->setCheckState(Qt::Checked);
        cut->item(1, 0)->setCheckState(Qt::Checked);
        tabs->setCurrentIndex(1);
        QTest::qWait(20);
        view.grab().save(out + u"/bom-cut-list.png"_s);
    }
};

QTEST_MAIN(TestBomView)
#include "tst_bomview.moc"
