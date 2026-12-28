// SPDX-License-Identifier: GPL-3.0-or-later
// #34: setting up a contact with several lines: from the pin table, the schematic and the library.
#include "Document.h"
#include "Preferences.h"
#include "bom/PinoutView.h"
#include "commands/EditOps.h"
#include "io/HarnessJson.h"
#include "model/Contacts.h"
#include "model/Queries.h"
#include "SelectionModel.h"
#include "schematic/SchematicItems.h"
#include "schematic/SchematicScene.h"
#include "schematic/SchematicView.h"
#include "ui/ConnectorEdits.h"
#include "ui/LibraryPartsPages.h"
#include "ui/properties/ConnectorPanel.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

using namespace tbh;
using namespace tbh::app;
using namespace Qt::StringLiterals;

namespace {

Connector connector(const QString &id, const QString &label, int pins)
{
    Connector c;
    c.id = id;
    c.label = label;
    for (int i = 1; i <= pins; ++i) {
        Pin p;
        p.id = id + QString::number(i);
        p.label = QString::number(i);
        c.pins.push_back(p);
    }
    return c;
}

// J1 with 12 pins and J2 with 4; a wire from J1 pin 7 to J2 pin 1.
Harness harness()
{
    Harness h;
    h.connectors = {connector(u"a"_s, u"J1"_s, 12), connector(u"b"_s, u"J2"_s, 4)};
    Wire w;
    w.id = u"w"_s;
    w.name = u"Antenna"_s;
    w.endA = PinRef{u"a"_s, u"a7"_s};
    w.endB = PinRef{u"b"_s, u"b1"_s};
    w.gauge = {26, GaugeSystem::Awg};
    w.lengthOverrideMm = 300;
    h.wires = {w};
    h.schematic.placements[u"a"_s] = {};
    h.schematic.placements[u"b"_s].position = QPointF(700, 0);
    return h;
}

Library library()
{
    PinPart coax, eight;
    coax.partNumber = u"COAX12"_s;
    coax.lines = coaxContactLines();
    eight.partNumber = u"OCTO"_s;
    QString error;
    eight.lines = *parseContactLines(u"1-8, Shield"_s, &error);
    Library l;
    l.pinParts = {coax, eight};
    return l;
}

} // namespace

class TestContactsUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_contactsui"_s);
        QSettings().clear();
    }

    // A contact typed in the pin table brings its lines; one undo takes it all back.
    void pinTable()
    {
        Document doc;
        doc.model()->setUserLibrary(library());
        Harness start = harness();
        start.schematic.placements[u"a"_s].shownPins[start.schematic.sheets.front().id] = {u"a7"_s};
        doc.model()->reset(start);
        // A coax whose shield is still loose at J1, made before the contact was picked.
        doc.undoStack()->push(makeShieldedWire(doc.model(), u"w"_s, true, {}, {}, {}, nullptr).release());
        QCOMPARE(doc.model()->harness().freeEnds.size(), size_t(2));
        const Harness before = doc.model()->harness();
        PinTableModel table(&doc);
        table.setConnector(u"a"_s);
        auto cell = [&](int row, int column) { return table.index(row, column); };
        QVERIFY(table.setCellTexts({{cell(6, PinTableModel::Terminal), u"COAX12"_s}, {cell(9, PinTableModel::Terminal), u"OCTO"_s}}));
        const Harness &h = doc.model()->harness();
        const Connector &c = *doc.model()->find<Connector>(u"a"_s);
        // 12 cavities; one more row for the coax contact, eight more for the other.
        QCOMPARE(table.rowCount(), 21);
        QCOMPARE(cavityCount(c.pins), 12);
        QCOMPARE(table.data(cell(6, PinTableModel::Label), Qt::DisplayRole), u"7 Center"_s);
        QCOMPARE(table.data(cell(7, PinTableModel::Label), Qt::DisplayRole), u"7 Shield"_s);
        QCOMPARE(table.data(cell(10, PinTableModel::Label), Qt::DisplayRole), u"10 1"_s);
        QCOMPARE(table.data(cell(20, PinTableModel::Label), Qt::DisplayRole), u"12"_s);
        // The shield landed; J2 has none, so that end is loose still. Both lines show on the sheet.
        QCOMPARE(h.freeEnds.size(), size_t(1));
        const Wire &shield = *doc.model()->find<Wire>(h.cables[0].shieldWireId);
        QCOMPARE(describeWireEnd(h, shield.endA), u"J1 : 7 Shield"_s);
        QCOMPARE(doc.model()->placement(u"a"_s)->shownPins.begin()->second, (QStringList{u"a7"_s, c.pins[7].id}));
        QString error;
        QVERIFY2(io::deserializeHarness(io::serializeHarness(h), &error), qPrintable(error));

        // The shield's row shows the contact but cannot change it, and neither can be plugged.
        QCOMPARE(table.data(cell(7, PinTableModel::Terminal), Qt::DisplayRole), u"COAX12"_s);
        QVERIFY(!table.flags(cell(7, PinTableModel::Terminal)).testFlag(Qt::ItemIsEditable));
        QVERIFY(!table.flags(cell(6, PinTableModel::Plug)).testFlag(Qt::ItemIsUserCheckable));
        table.setCellTexts({{cell(7, PinTableModel::Terminal), u"X"_s}, {cell(6, PinTableModel::Plug), u"1"_s}});
        QCOMPARE(c.pins[6].terminalPartNumber, u"COAX12"_s);
        QVERIFY(!c.pins[6].isCavityPlug && c.pins[7].terminalPartNumber.isEmpty());
        // Renaming either line renames the cavity.
        QVERIFY(table.setData(cell(7, PinTableModel::Label), u"B7"_s, Qt::EditRole));
        QCOMPARE(pinName(c.pins[6]), u"B7 Center"_s);
        doc.undoStack()->undo();
        doc.undoStack()->undo();
        QCOMPARE(doc.model()->harness(), before);
    }

    void pinCountIsInCavities()
    {
        Document doc;
        doc.model()->reset(harness());
        QVERIFY(setContactLines(nullptr, &doc, {u"a"_s, u"a12"_s}, coaxContactLines()));
        const Connector &c = *doc.model()->find<Connector>(u"a"_s);
        QCOMPARE(c.pins.size(), size_t(13));
        QVERIFY(changePinCount(nullptr, &doc, u"a"_s, 13));
        QCOMPARE(pinName(c.pins.back()), u"13"_s);
        QVERIFY(changePinCount(nullptr, &doc, u"a"_s, 11)); // 12 goes with both its lines
        QCOMPARE(pinName(c.pins.back()), u"11"_s);
        QCOMPARE(c.pins.size(), size_t(11));
    }

    // A coax made after the contact lands by itself; going back to one line asks about the shield.
    void coaxOnAContact()
    {
        Document doc;
        doc.model()->reset(harness());
        QVERIFY(setContactLines(nullptr, &doc, {u"a"_s, u"a7"_s}, coaxContactLines()));
        doc.undoStack()->push(makeShieldedWire(doc.model(), u"w"_s, true, {}, {}, {}, nullptr).release());
        const Harness &h = doc.model()->harness();
        QCOMPARE(describeWireEnd(h, doc.model()->find<Wire>(h.cables[0].shieldWireId)->endA), u"J1 : 7 Shield"_s);
        for (const bool agree : {false, true}) {
            QTimer::singleShot(0, [agree] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->button(agree ? QMessageBox::Ok : QMessageBox::Cancel)->click();
            });
            QCOMPARE(setContactLines(nullptr, &doc, {u"a"_s, u"a7"_s}, {}), agree);
            QCOMPARE(h.wires.size(), size_t(agree ? 1 : 2));
        }
        QCOMPARE(doc.model()->find<Connector>(u"a"_s)->pins, harness().connectors[0].pins);
        QString error;
        QVERIFY2(io::deserializeHarness(io::serializeHarness(h), &error), qPrintable(error));
    }

    // A cable of several wires that all end in one contact: its shield lands there too.
    void pairsInOneContact()
    {
        Document doc;
        doc.model()->reset(harness());
        QString error;
        QVERIFY(setContactLines(nullptr, &doc, {u"a"_s, u"a7"_s}, *parseContactLines(u"1-8, Shield"_s, &error)));
        const Connector c = *doc.model()->find<Connector>(u"a"_s);
        Wire second = *doc.model()->find<Wire>(u"w"_s);
        second.id = u"w2"_s;
        second.endA = PinRef{u"a"_s, c.pins[7].id}; // line 2
        second.endB = PinRef{u"b"_s, u"b2"_s};
        doc.undoStack()->push(addWire(doc.model(), second, {}, u"add"_s).release());
        QString cable;
        doc.undoStack()->push(makeCable(doc.model(), {u"w"_s, u"w2"_s}, u"TP1"_s, &cable).release());
        QString shield;
        doc.undoStack()->push(addShieldWire(doc.model(), cable, {}, {}, {}, &shield).release());
        const Harness &h = doc.model()->harness();
        QCOMPARE(describeWireEnd(h, doc.model()->find<Wire>(shield)->endA), u"J1 : 7 Shield"_s);
        QVERIFY(std::holds_alternative<FreeEndRef>(doc.model()->find<Wire>(shield)->endB));
    }

    // Right-click a pin > Lines in This Contact, and Pin Contact > Included for the whole contact.
    void rightClickMenu()
    {
        Document doc;
        doc.model()->reset(harness());
        SelectionModel selection(doc.model());
        SchematicView view(&doc, &selection);
        view.resize(1000, 700);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        const Connector &c = *doc.model()->find<Connector>(u"a"_s);
        // Opens the menu on J1's row and picks an entry of one of its submenus.
        auto pick = [&](int row, const QString &submenu, const QString &entry) {
            const auto *item = view.schematicScene()->connectorItem(u"a"_s);
            const QPoint at = view.mapFromScene(item->mapToScene(item->labelCellRect(row).center()));
            bool found = false;
            QTimer::singleShot(0, [&] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (!menu)
                    return;
                for (QAction *a : menu->actions()) {
                    if (!a->menu() || !a->text().remove(u'&').contains(submenu))
                        continue;
                    for (QAction *b : a->menu()->actions())
                        if (b->text().remove(u'&') == entry && b->isEnabled()) {
                            found = true;
                            b->trigger();
                        }
                }
                menu->close();
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, at, view.viewport()->mapToGlobal(at));
            QApplication::sendEvent(view.viewport(), &event);
            QTest::qWait(10); // the edit runs once the menu has closed
            return found;
        };
        QVERIFY(pick(2, u"Lines in This Contact"_s, u"Coax: Center and Shield"_s));
        QCOMPARE(c.pins.size(), size_t(13));
        QCOMPARE(pinName(c.pins[3]), u"3 Shield"_s);
        QVERIFY(pick(3, u"Contact"_s, u"Included with the Connector"_s));
        QCOMPARE(c.pins[2].contact, PinContact::Included); // set from the shield's row
        QCOMPARE(c.pins[3].contact, PinContact::Shell);
        QVERIFY(!pick(3, u"Contact"_s, u"Shell, for Shields"_s));
        // Typed, 24 lines: no limit of eight.
        QTimer::singleShot(30, [] {
            auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->setTextValue(u"1-24, Shield"_s);
            dialog->accept();
        });
        QVERIFY(pick(5, u"Lines in This Contact"_s, u"Other..."_s));
        QTRY_COMPARE(c.pins.size(), size_t(37)); // 13 and 24 more
        QCOMPARE(pinName(c.pins[5]), u"5 1"_s);
        QCOMPARE(pinName(c.pins[29]), u"5 Shield"_s);
        QVERIFY(pick(6, u"Lines in This Contact"_s, u"One"_s));
        QCOMPARE(c.pins.size(), size_t(13));
    }

    void libraryColumn()
    {
        PinPartsPage page;
        page.load(library().pinParts);
        auto *table = page.findChild<QTableWidget *>();
        QCOMPARE(table->item(1, PinPartsPage::Lines)->text(), u"1-8, Shield"_s);
        std::vector<PinPart> parts;
        QString error;
        QVERIFY2(page.store(&parts, &error), qPrintable(error));
        QCOMPARE(parts, library().pinParts);
        table->item(1, PinPartsPage::Lines)->setText(u"1"_s);
        QVERIFY(!page.store(&parts, &error));
        QVERIFY2(error.startsWith(u"OCTO, lines:"_s), qPrintable(error));
    }

    // Optional: TBH_SCREENSHOT_DIR.
    void screenshot()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        Document doc;
        doc.model()->setUserLibrary(library());
        doc.model()->reset(harness());
        PinTableModel table(&doc);
        table.setConnector(u"a"_s);
        table.setCellTexts({{table.index(6, PinTableModel::Terminal), u"COAX12"_s},
                            {table.index(7, PinTableModel::Terminal), u"COAX12"_s},
                            {table.index(9, PinTableModel::Terminal), u"OCTO"_s}});
        doc.undoStack()->push(makeShieldedWire(doc.model(), u"w"_s, true, {}, QPointF(620, 120), {}, nullptr).release());
        SelectionModel sceneSelection(doc.model());
        SchematicScene scene(doc.model(), &sceneSelection);
        const QRectF area = scene.itemsBoundingRect().adjusted(-20, -20, 20, 20);
        QImage image((area.size() * 1.5).toSize(), QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        scene.render(&painter, {}, area);
        painter.end();
        image.save(out + u"/contacts.png"_s);
        SelectionModel selection(doc.model());
        PinoutView pinouts(&doc, &selection);
        pinouts.resize(1200, 640);
        pinouts.show();
        QTest::qWait(50);
        pinouts.grab().save(out + u"/contacts-pinout.png"_s);
    }
};

QTEST_MAIN(TestContactsUi)
#include "tst_contactsui.moc"
