// SPDX-License-Identifier: GPL-3.0-or-later
#include "../core/SampleHarness.h"
#include "Autosave.h"
#include "Document.h"
#include "LibraryStore.h"
#include "Preferences.h"
#include "SelectionModel.h"
#include "bom/PinoutView.h"
#include "bom/WireColorDelegate.h"
#include "commands/EditOps.h"
#include "commands/EntityCommands.h"
#include "io/TbhFile.h"
#include "model/Queries.h"
#include "ui/PartImage.h"
#include "schematic/SchematicItems.h"
#include "schematic/SchematicScene.h"
#include "schematic/SchematicView.h"
#include "ui/MainWindow.h"
#include "ui/PageWindow.h"
#include "ui/PictureField.h"
#include "ui/theme/Theme.h"

#include <QApplication>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QMenu>
#include <QPushButton>
#include <QDir>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

using namespace tbh;
using namespace tbh::app;
using namespace tbh::testing;
using namespace Qt::StringLiterals;

namespace {

QByteArray png()
{
    QImage image(300, 160, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setPen(QPen(Qt::black, 4));
    p.drawRoundedRect(20, 20, 260, 120, 16, 16);
    for (int i = 0; i < 5; ++i)
        p.drawEllipse(QPoint(60 + i * 45, 80), 14, 14);
    p.end();
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

// The BOM sample (ECU pin 5 is an empty cavity plug) and a pin 6 with nothing on it.
Harness pinoutSample()
{
    Harness h = bomSample();
    h.connectors[0].pins[0].circuitText = u"5V REF"_s;
    h.connectors[0].pins.push_back(tbh::Pin{u"ecu6"_s, u"6"_s, {}, {}, {}, false, {}, {}});
    h.schematic.placements[u"ecu"_s] = SchematicPlacement{QPointF(0, 0), false, 0, {}};
    h.schematic.placements[u"sensor"_s] = SchematicPlacement{QPointF(600, 0), false, 0, {}};
    h.schematic.placements[u"lamp"_s] = SchematicPlacement{QPointF(600, 300), false, 0, {}};
    h.schematic.placements[u"sp"_s] = SchematicPlacement{QPointF(300, 400), false, 0, {}};
    return h;
}

Library pinoutLibrary()
{
    Library library = bomLibrary();
    ConnectorPart part;
    part.partNumber = u"ECU-PN"_s;
    part.manufacturer = u"Maker"_s;
    part.viewImage = png();
    library.connectorParts = {part};
    return library;
}

struct Fixture
{
    Document document;
    SelectionModel selection{document.model()};
    PinoutView view{&document, &selection};
    QTableWidget *table = view.findChild<QTableWidget *>();
    QListWidget *list = view.findChild<QListWidget *>();

    Fixture()
    {
        document.model()->setUserLibrary(pinoutLibrary());
        document.model()->reset(pinoutSample());
        QTest::qWait(1); // refreshed once the edits are in
    }
    QString text(int row, PinoutView::Column column) const { return table->item(row, column)->text(); }
    QString label(const QString &name) const { return view.findChild<QLabel *>(name)->text(); }
};

} // namespace

class TestPinoutView : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_pinoutview"_s);
    }
    void init()
    {
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
    }
    void cleanupTestCase() { QSettings().clear(); }

    // #41: a connector's part, picture and pins, as the printed pinout lists them.
    void showsAConnector()
    {
        Fixture f;
        // ECU, SENSOR, LAMP, then splice S1 (it has wires).
        QCOMPARE(f.list->count(), 4);
        QCOMPARE(f.view.currentItemId(), u"ecu"_s);
        // Pins: ECU 6 (4 wired) + SENSOR 2 + LAMP 1 = 9, 7 of them wired.
        const QString summary = f.label(u"pinoutSummary"_s);
        QVERIFY2(summary.contains(u'3') && summary.contains(u'1') && summary.contains(u"7 of 9"_s), qPrintable(summary));
        QCOMPARE(f.label(u"pinoutTitle"_s), u"ECU"_s);
        const QString part = f.label(u"pinoutPart"_s);
        QVERIFY2(part.startsWith(u"ECU-PN — Maker — ECU header"_s), qPrintable(part));
        QVERIFY(f.view.findChild<PictureView *>()->isVisibleTo(&f.view));

        QCOMPARE(f.table->rowCount(), 6);
        QCOMPARE(f.text(0, PinoutView::Pin), u"1"_s);
        QCOMPARE(f.text(0, PinoutView::Circuit), u"5V REF"_s);
        QCOMPARE(f.text(0, PinoutView::Color), u"RED/WHT"_s);
        QCOMPARE(f.table->item(0, PinoutView::Color)->data(kWireBaseColorRole).toString(), u"RED"_s);
        QCOMPARE(f.text(0, PinoutView::Gauge), u"18 AWG"_s);
        QCOMPARE(f.text(0, PinoutView::GoesTo), u"SENSOR : 1"_s);
        QCOMPARE(f.text(0, PinoutView::Terminal), u"T-1"_s);
        QCOMPARE(f.text(0, PinoutView::Seal), u"S-1"_s);

        // Nothing wired: grayed out, "N/A" for the circuit; the plug is named.
        const QColor gray = f.view.palette().color(QPalette::Disabled, QPalette::Text);
        QCOMPARE(f.text(4, PinoutView::Circuit), u"N/A"_s);
        QVERIFY(f.text(4, PinoutView::GoesTo).contains(u"PLUG-1"_s));
        QCOMPARE(f.text(5, PinoutView::Circuit), u"N/A"_s);
        QCOMPARE(f.text(5, PinoutView::GoesTo), u"N/A"_s);
        QCOMPARE(f.table->item(5, PinoutView::Pin)->foreground().color(), gray);
        QVERIFY(f.table->item(0, PinoutView::Pin)->foreground().color() != gray);
        // Read-only, and every column can be dragged.
        QCOMPARE(f.table->editTriggers(), QAbstractItemView::NoEditTriggers);
        for (int c = 0; c < PinoutView::ColumnCount; ++c)
            QCOMPARE(f.table->horizontalHeader()->sectionResizeMode(c), QHeaderView::Interactive);

        // The splice: no pins, no picture.
        f.view.setCurrentItem(u"sp"_s);
        QCOMPARE(f.label(u"pinoutTitle"_s), u"S1"_s);
        QCOMPARE(f.table->rowCount(), 2); // w2, w3
        QVERIFY(!f.view.findChild<PictureView *>()->isVisibleTo(&f.view));
    }

    // Edits on the schematic show at once, on the connector that was open.
    void followsTheSchematic()
    {
        Fixture f;
        f.view.setCurrentItem(u"sensor"_s);
        Connector sensor = *f.document.model()->find<Connector>(u"sensor"_s);
        sensor.pins[1].circuitText = u"SIG RTN"_s;
        f.document.undoStack()->push(updateConnector(f.document.model(), sensor, {}).release());
        QTRY_COMPARE(f.text(1, PinoutView::Circuit), u"SIG RTN"_s);
        QCOMPARE(f.view.currentItemId(), u"sensor"_s);
        // The wire taken off pin 1 (its text was empty).
        f.document.undoStack()->push(new RemoveEntityCommand<tbh::Wire>(f.document.model(), u"w1"_s, u"Delete wire"_s));
        QTRY_COMPARE(f.text(0, PinoutView::Circuit), u"N/A"_s);
        f.document.undoStack()->undo();
        QTRY_COMPARE(f.text(0, PinoutView::GoesTo), u"ECU : 1"_s);
        // Picked in another view.
        Selection s;
        s.connectors.insert(u"lamp"_s);
        f.selection.setSelection(s);
        QCOMPARE(f.label(u"pinoutTitle"_s), u"LAMP"_s);
        // A new, empty harness.
        f.document.model()->reset(Harness());
        QTRY_COMPARE(f.list->count(), 0);
        QCOMPARE(f.table->rowCount(), 0);
        QVERIFY(f.view.currentItemId().isEmpty());
    }

    // A photo added here or on the schematic: one per connector, undoable, and in the file.
    void connectorPhoto()
    {
        Fixture f;
        // The clipboard takes a wide picture, unlike the library's.
        QImage photo(1600, 200, QImage::Format_RGB32);
        photo.fill(Qt::darkGreen);
        QGuiApplication::clipboard()->setImage(photo);
        auto *button = f.view.findChild<QPushButton *>(u"pinoutAddPicture"_s);
        auto *picture = f.view.findChild<PictureView *>();
        auto trigger = [&](int index) {
            emit button->menu()->aboutToShow();
            const QAction *action = button->menu()->actions().at(index);
            const bool enabled = action->isEnabled();
            button->menu()->actions().at(index)->trigger();
            return enabled;
        };
        enum { Choose, Paste, Remove };
        // LAMP: no part number and no picture yet.
        f.view.setCurrentItem(u"lamp"_s);
        QVERIFY(button->isVisibleTo(&f.view) && !picture->isVisibleTo(&f.view));
        QCOMPARE(button->text(), u"Add Picture"_s);
        QVERIFY(!trigger(Remove));
        QVERIFY(trigger(Paste));
        QTRY_VERIFY(picture->isVisibleTo(&f.view));
        QCOMPARE(button->text(), u"Change Picture"_s);
        const QByteArray added = f.document.model()->find<Connector>(u"lamp"_s)->picture;
        QCOMPARE(partImage::size(added), QSizeF(1200, 150)); // made smaller: 1200 on the longer side
        // It prints with the connector views, after the library's of the ECU.
        const auto views = bom::connectorViews(f.document.model()->harness(), f.document.model()->library());
        QCOMPARE(views.size(), size_t(2));
        QCOMPARE(views[1].connectors, QStringList{u"LAMP"_s});
        // In the file, for someone with an empty library.
        QTemporaryDir dir;
        QString error;
        QVERIFY2(f.document.saveAs(dir.filePath(u"photo.tbh"_s), &error), qPrintable(error));
        Document other;
        QVERIFY2(other.open(dir.filePath(u"photo.tbh"_s), &error), qPrintable(error));
        const Harness &h = other.model()->harness();
        QCOMPARE(connectorPicture(h, other.model()->library(), *other.model()->find<Connector>(u"lamp"_s)), added);
        QCOMPARE(connectorPicture(h, other.model()->library(), *other.model()->find<Connector>(u"ecu"_s)), png());
        QVERIFY(trigger(Remove));
        QTRY_VERIFY(!picture->isVisibleTo(&f.view));
        f.document.undoStack()->undo();
        QTRY_VERIFY(picture->isVisibleTo(&f.view));
        // A photo replaces the library's; taken out, that one is back.
        f.view.setCurrentItem(u"ecu"_s);
        QVERIFY(!trigger(Remove));
        QVERIFY(trigger(Paste));
        QCOMPARE(f.document.model()->find<Connector>(u"ecu"_s)->picture, added);
        QTRY_COMPARE(button->text(), u"Change Picture"_s);
        QVERIFY(trigger(Remove));
        QTRY_VERIFY(picture->isVisibleTo(&f.view));
        f.view.setCurrentItem(u"sp"_s);
        QVERIFY(!button->isVisibleTo(&f.view));
    }

    // Right-click a connector on the schematic > Connector Picture > Paste.
    void photoFromTheSchematic()
    {
        Fixture f;
        SchematicView schematic(&f.document, &f.selection);
        schematic.resize(1000, 700);
        schematic.show();
        QTest::qWait(1);
        QImage photo(300, 200, QImage::Format_RGB32);
        photo.fill(Qt::darkGreen);
        QGuiApplication::clipboard()->setImage(photo);
        const ConnectorItem *item = schematic.schematicScene()->connectorItem(u"lamp"_s);
        schematic.centerOn(item);
        const QPoint pos = schematic.mapFromScene(item->mapToScene(item->bodyRect().center()));
        bool found = false;
        QTimer::singleShot(0, &schematic, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return;
            for (QAction *action : menu->actions()) {
                if (action->text() == u"Connector Picture"_s) {
                    found = true;
                    action->menu()->actions().at(1)->trigger();
                }
            }
            menu->close();
        });
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos, schematic.viewport()->mapToGlobal(pos));
        QApplication::sendEvent(schematic.viewport(), &event);
        QVERIFY(found);
        QVERIFY(!f.document.model()->find<Connector>(u"lamp"_s)->picture.isEmpty());
        // The Pinouts tab shows the same one.
        f.view.setCurrentItem(u"lamp"_s);
        QTRY_VERIFY(f.view.findChild<PictureView *>()->isVisibleTo(&f.view));
    }

    // Connectors with one part number share the picture, in one undo step.
    void photoForAPartNumber()
    {
        Document document;
        Harness h;
        h.connectors = {connector(u"a"_s, 1), connector(u"b"_s, 1), connector(u"c"_s, 1)};
        h.connectors[0].partNumber = u"P"_s;
        h.connectors[1].partNumber = u"P "_s;
        document.model()->reset(h);
        auto pictured = [&] {
            QString ids;
            for (const Connector &c : document.model()->harness().connectors)
                ids += c.picture.isEmpty() ? u""_s : c.id;
            return ids;
        };
        document.undoStack()->push(setConnectorPicture(document.model(), u"b"_s, png()).release());
        QCOMPARE(pictured(), u"ab"_s);
        QVERIFY(!setConnectorPicture(document.model(), u"a"_s, png()));
        document.undoStack()->undo();
        QCOMPARE(pictured(), QString());
        document.undoStack()->push(setConnectorPicture(document.model(), u"c"_s, png()).release());
        QCOMPARE(pictured(), u"c"_s);
    }

    // Double-click: the wire on the schematic, on the sheet its pin is on.
    void doubleClickGoesToTheSchematic()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"pinouts.tbh"_s);
        Harness h = pinoutSample();
        h.schematic.sheets.push_back(SchematicSheet{u"second"_s, u"Second"_s, {}});
        QVERIFY(io::writeTbhFile(file, h, nullptr));
        Theme theme;
        MainWindow window(&theme);
        window.show();
        QVERIFY(window.openFile(file));
        auto *tabs = window.findChild<QTabWidget *>();
        auto *view = window.findChild<PinoutView *>();
        auto *schematic = window.findChild<SchematicView *>();
        auto *selection = window.findChild<SelectionModel *>();
        tabs->setCurrentWidget(view);
        QTRY_COMPARE(view->findChild<QListWidget *>()->count(), 4);
        schematic->schematicScene()->setCurrentSheet(u"second"_s);
        auto *table = view->findChild<QTableWidget *>();
        emit table->cellDoubleClicked(0, PinoutView::Circuit);
        QCOMPARE(tabs->currentIndex(), 0);
        QVERIFY(schematic->schematicScene()->currentSheet() != u"second"_s);
        QCOMPARE(selection->selection().wires, QSet<QString>{u"w1"_s});
        QVERIFY(schematic->schematicScene()->wireItem(u"w1"_s)->isSelected());
        // Nothing on the pin: its connector.
        tabs->setCurrentWidget(view);
        emit table->cellDoubleClicked(5, PinoutView::Pin);
        QCOMPARE(tabs->currentIndex(), 0);
        QVERIFY(selection->selection().wires.isEmpty());
        QCOMPARE(selection->selection().connectors, QSet<QString>{u"ecu"_s});
        // A splice.
        view->setCurrentItem(u"sp"_s);
        emit table->cellDoubleClicked(0, PinoutView::GoesTo);
        QCOMPARE(selection->selection().wires, QSet<QString>{u"w2"_s});
    }

    // In its own window, with a text size of its own; split view goes on without it.
    void ownWindow()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        auto *view = window.findChild<PinoutView *>();
        window.findChild<QAction *>(u"splitViewAction"_s)->setChecked(true);
        window.setPageInOwnWindow(MainWindow::Page::Pinouts, true);
        QVERIFY(window.findChild<QAction *>(u"splitViewAction"_s)->isChecked());
        QVERIFY(window.pageWindow(MainWindow::Page::Pinouts));
        view->setTextPointSize(20);
        QCOMPARE(view->textPointSize(), 20);
        QCOMPARE(preferences::pinoutTextSize(), 0);
        window.setPageInOwnWindow(MainWindow::Page::Pinouts, false);
        QVERIFY(view->textPointSize() != 20);
        auto *tabs = window.findChild<QTabWidget *>();
        QCOMPARE(tabs->currentWidget(), view);
        QCOMPARE(tabs->tabText(tabs->indexOf(view)), u"Pinouts"_s);
        QCOMPARE(preferences::pinoutWindowTextSize(), 20);
    }

    void screenshot()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        Fixture f;
        f.view.resize(1300, 520);
        f.view.show();
        QTest::qWait(50);
        f.view.grab().save(out + u"/pinouts.png"_s);
        f.view.setCurrentItem(u"lamp"_s);
        f.view.grab().save(out + u"/pinouts-no-picture.png"_s);
        f.view.setCurrentItem(u"ecu"_s);
        f.view.setTextPointSize(18);
        QTest::qWait(50);
        f.view.grab().save(out + u"/pinouts-large.png"_s);
    }
};

QTEST_MAIN(TestPinoutView)
#include "tst_pinoutview.moc"
