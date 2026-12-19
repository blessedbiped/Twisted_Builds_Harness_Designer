// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/SampleHarness.h"
#include "Autosave.h"
#include "Document.h"
#include "Translations.h"
#include "bom/BomView.h"
#include "bom/CheckBoxDelegate.h"
#include "bom/WireColorDelegate.h"
#include "ui/MainWindow.h"
#include "ui/theme/Theme.h"
#include "ui/WireColors.h"
#include "ui/Format.h"
#include "commands/EntityCommands.h"

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QAction>
#include <QApplication>
#include <QHeaderView>
#include <QMenuBar>
#include <QSettings>
#include <QStandardPaths>
#include <QWheelEvent>
#include <QStyleOptionViewItem>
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
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_bomview"_s);
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
    }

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

    void wireColorHelpers()
    {
        // RED (214, 39, 40) on white: 0.45 * 214 + 0.55 * 255 = 236.55 -> 237;
        // 0.45 * 39 + 140.25 = 157.8 -> 158; 0.45 * 40 + 140.25 = 158.25 -> 158.
        QCOMPARE(wireRowTint(wireColor(u"RED"_s), Qt::white), QColor(237, 158, 158));
        // Relative luminance of (237, 158, 158) is about 0.45 > 0.179: black text.
        QCOMPARE(readableTextOn(QColor(237, 158, 158)), QColor(Qt::black));
        // BLK (26) on white: 0.45 * 26 + 140.25 = 151.95 -> 152 gray, luminance 0.31: black.
        QCOMPARE(wireRowTint(wireColor(u"BLK"_s), Qt::white), QColor(152, 152, 152));
        QCOMPARE(readableTextOn(QColor(152, 152, 152)), QColor(Qt::black));
        // BLU (31, 95, 214) on a dark theme base (43): 0.45 * 31 + 0.55 * 43 = 37.6 -> 38;
        // 42.75 + 23.65 = 66.4 -> 66; 96.3 + 23.65 = 119.95 -> 120. Luminance 0.057: white.
        QCOMPARE(wireRowTint(wireColor(u"BLU"_s), QColor(43, 43, 43)), QColor(38, 66, 120));
        QCOMPARE(readableTextOn(QColor(38, 66, 120)), QColor(Qt::white));
    }

    void wireColorDisplayFollowsThePreference()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        preferences::setWireColorDisplay(preferences::WireColorDisplay::Swatch);
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        document.model()->reset(bomSample());
        BomView view(&document);
        auto *wires = view.findChild<QTableWidget *>(u"wireTable"_s);
        auto *cut = view.findChild<QTableWidget *>(u"cutListTable"_s);
        auto *delegate = qobject_cast<WireColorDelegate *>(cut->itemDelegateForColumn(6));
        QVERIFY(delegate);
        QCOMPARE(wires->itemDelegateForColumn(0), delegate);

        // Swatch (default): the color cells carry both colors; rows are not tinted.
        int redRow = -1;
        for (int r = 0; r < cut->rowCount(); ++r) {
            if (cut->item(r, 6)->text() == u"RED/WHT"_s)
                redRow = r;
        }
        QVERIFY(redRow >= 0);
        QCOMPARE(cut->item(redRow, 6)->data(kWireBaseColorRole).toString(), u"RED"_s);
        QCOMPARE(cut->item(redRow, 6)->data(kWireStripeColorRole).toString(), u"WHT"_s);
        QVERIFY(delegate->swatchesShown());
        QVERIFY(!cut->item(redRow, 3)->data(Qt::BackgroundRole).isValid());
        QStyleOptionViewItem option;
        option.initFrom(cut);
        const QModelIndex redColor = cut->model()->index(redRow, 6);
        const int withSwatch = delegate->sizeHint(option, redColor).width();

        // Tinted rows: every cell of the row in the wire's tint, text readable on it.
        preferences::setWireColorDisplay(preferences::WireColorDisplay::TintedRows);
        view.applyPreferences();
        const QColor tint = wireRowTint(wireColor(u"RED"_s), view.palette().color(QPalette::Base));
        for (int column = 0; column < cut->columnCount(); ++column) {
            QCOMPARE(cut->item(redRow, column)->background().color(), tint);
            QCOMPARE(cut->item(redRow, column)->foreground().color(), readableTextOn(tint));
        }
        QCOMPARE(wires->item(0, 2)->data(Qt::BackgroundRole).isValid(), true);
        // A cut wire drops its tint and fades.
        cut->item(redRow, 0)->setCheckState(Qt::Checked);
        QVERIFY(!cut->item(redRow, 3)->data(Qt::BackgroundRole).isValid());
        QCOMPARE(cut->item(redRow, 3)->foreground().color(), view.palette().color(QPalette::Disabled, QPalette::Text));
        cut->item(redRow, 0)->setCheckState(Qt::Unchecked);
        QCOMPARE(cut->item(redRow, 3)->background().color(), tint);

        // Text only: no swatch (narrower cell), no tint.
        preferences::setWireColorDisplay(preferences::WireColorDisplay::Off);
        view.applyPreferences();
        QVERIFY(!delegate->swatchesShown());
        QVERIFY(!cut->item(redRow, 3)->data(Qt::BackgroundRole).isValid());
        QVERIFY(delegate->sizeHint(option, redColor).width() < withSwatch);
        preferences::setWireColorDisplay(preferences::WireColorDisplay::Swatch);
    }

    void textSizeIsSavedPerWindow()
    {
        QSettings().clear();
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        document.model()->reset(bomSample());
        BomView view(&document);
        auto *cut = view.findChild<QTableWidget *>(u"cutListTable"_s);
        auto *extras = view.findChild<QTableWidget *>(u"extrasTable"_s);
        const int appSize = QApplication::font().pointSize();
        QVERIFY(appSize > 0);
        QCOMPARE(view.textPointSize(), appSize);
        QCOMPARE(preferences::bomTextSize(), 0);

        // Three points larger: every table, its header and row height, and the saved value.
        view.zoomText(3);
        QCOMPARE(view.textPointSize(), appSize + 3);
        QCOMPARE(preferences::bomTextSize(), appSize + 3);
        QFont expected = QApplication::font();
        expected.setPointSize(appSize + 3);
        for (QTableWidget *table : view.findChildren<QTableWidget *>()) {
            QCOMPARE(table->font().pointSize(), appSize + 3);
            QCOMPARE(table->horizontalHeader()->font().pointSize(), appSize + 3);
            QCOMPARE(table->verticalHeader()->defaultSectionSize(), QFontMetrics(expected).height() + 8);
        }
        QCOMPARE(extras->font().pointSize(), appSize + 3);
        QCOMPARE(view.findChild<QLabel *>(u"cutSummary"_s)->font().pointSize(), appSize + 3);

        // Kept in range.
        view.zoomText(100);
        QCOMPARE(view.textPointSize(), preferences::kMaxBomTextSize);
        view.zoomText(-100);
        QCOMPARE(view.textPointSize(), preferences::kMinBomTextSize);

        // A BOM in its own window has its own size; the main window's stays.
        view.zoomText(10 - preferences::kMinBomTextSize); // 10 pt in the main window
        view.setTextSizeSetting(BomView::TextSizeSetting::OwnWindow);
        QCOMPARE(view.textPointSize(), appSize);
        view.zoomText(8);
        QCOMPARE(preferences::bomWindowTextSize(), appSize + 8);
        QCOMPARE(preferences::bomTextSize(), 10);
        QCOMPARE(cut->font().pointSize(), appSize + 8);
        view.setTextSizeSetting(BomView::TextSizeSetting::MainWindow);
        QCOMPARE(cut->font().pointSize(), 10);

        // Ctrl+wheel: a point per notch (120); smaller touchpad deltas add up; no Ctrl, no zoom.
        auto wheel = [&](int delta, Qt::KeyboardModifiers modifiers) {
            const QPointF at(20, 20);
            QWheelEvent event(at, cut->viewport()->mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton,
                              modifiers, Qt::NoScrollPhase, false);
            QApplication::sendEvent(cut->viewport(), &event);
        };
        wheel(120, Qt::ControlModifier);
        QCOMPARE(view.textPointSize(), 11);
        wheel(60, Qt::ControlModifier);
        QCOMPARE(view.textPointSize(), 11);
        wheel(60, Qt::ControlModifier);
        QCOMPARE(view.textPointSize(), 12);
        wheel(-240, Qt::ControlModifier);
        QCOMPARE(view.textPointSize(), 10);
        wheel(120, Qt::NoModifier);
        QCOMPARE(view.textPointSize(), 10);

        // A new view picks the saved size up; reset goes back to the application's size.
        BomView again(&document);
        QCOMPARE(again.findChild<QTableWidget *>(u"cutListTable"_s)->font().pointSize(), 10);
        view.resetTextSize();
        QCOMPARE(preferences::bomTextSize(), 0);
        QCOMPARE(cut->font().pointSize(), appSize);
    }

    void cutBoxGrowsAndTheWholeCellTicks()
    {
        // 0.9 of the font height, at least 13 px: 30 -> 27, 10 -> 13 (9 is too small).
        QCOMPARE(CheckBoxDelegate::boxSize(30), 27);
        QCOMPARE(CheckBoxDelegate::boxSize(10), 13);

        QSettings().clear();
        Document document;
        document.model()->setUserLibrary(bomLibrary());
        document.model()->reset(bomSample());
        BomView view(&document);
        view.resize(1100, 500);
        auto *tabs = view.findChild<QTabWidget *>();
        tabs->setCurrentIndex(1);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        auto *cut = view.findChild<QTableWidget *>(u"cutListTable"_s);
        QVERIFY(qobject_cast<CheckBoxDelegate *>(cut->itemDelegateForColumn(0)));
        const QString wireId = cut->item(0, 0)->data(Qt::UserRole).toString();

        // A click near the cell's edge, away from the box, ticks; another unticks.
        const QRect cell = cut->visualItemRect(cut->item(0, 0));
        const QPoint edge(cell.right() - 2, cell.center().y());
        QTest::mouseClick(cut->viewport(), Qt::LeftButton, {}, edge);
        QVERIFY(document.model()->cutMark(wireId));
        QTest::mouseClick(cut->viewport(), Qt::LeftButton, {}, edge);
        QVERIFY(!document.model()->cutMark(wireId));
        // Clicking another column does not tick.
        QTest::mouseClick(cut->viewport(), Qt::LeftButton, {}, cut->visualItemRect(cut->item(0, 3)).center());
        QVERIFY(!document.model()->cutMark(wireId));
        // Space on the current cell ticks.
        cut->setCurrentCell(0, 0);
        cut->setFocus();
        QTest::keyClick(cut, Qt::Key_Space);
        QVERIFY(document.model()->cutMark(wireId));
    }

    void viewZoomSizesBomTextWhileTheBomIsShown()
    {
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
        Theme theme;
        MainWindow window(&theme);
        auto *bom = window.findChild<BomView *>();
        auto *tabs = window.findChild<QTabWidget *>();
        QVERIFY(bom && tabs);
        auto action = [&](const QString &text) {
            for (QAction *a : window.findChildren<QAction *>()) {
                if (a->text() == text)
                    return a;
            }
            return static_cast<QAction *>(nullptr);
        };
        QAction *zoomIn = action(u"Zoom &In"_s);
        QVERIFY(zoomIn);
        QVERIFY(zoomIn->shortcuts().contains(QKeySequence(Qt::CTRL | Qt::Key_Equal)));
        const int appSize = bom->textPointSize();

        // On a canvas tab the BOM text is left alone.
        tabs->setCurrentIndex(0);
        zoomIn->trigger();
        QCOMPARE(bom->textPointSize(), appSize);

        tabs->setCurrentWidget(bom);
        zoomIn->trigger();
        zoomIn->trigger();
        QCOMPARE(bom->textPointSize(), appSize + 2);
        action(u"Zoom &Out"_s)->trigger();
        QCOMPARE(bom->textPointSize(), appSize + 1);
        action(u"Zoom to &Fit"_s)->trigger();
        QCOMPARE(bom->textPointSize(), appSize);
        QCOMPARE(preferences::bomTextSize(), 0);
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
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        preferences::setWireColorDisplay(preferences::WireColorDisplay::TintedRows);
        view.applyPreferences();
        QTest::qWait(20);
        view.grab().save(out + u"/bom-cut-list-tinted.png"_s);
        tabs->setCurrentIndex(0);
        QTest::qWait(20);
        view.grab().save(out + u"/bom-wire-tinted.png"_s);
        // Bench-distance text: 20 pt, cut list, tinted.
        tabs->setCurrentIndex(1);
        view.zoomText(20 - view.textPointSize());
        view.resize(1600, 700);
        QTest::qWait(20);
        view.grab().save(out + u"/bom-cut-list-20pt.png"_s);
        view.resetTextSize();
        preferences::setWireColorDisplay(preferences::WireColorDisplay::Swatch);
    }
};

QTEST_MAIN(TestBomView)
#include "tst_bomview.moc"
