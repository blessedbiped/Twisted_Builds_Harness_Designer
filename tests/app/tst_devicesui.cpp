// SPDX-License-Identifier: GPL-3.0-or-later
// #31: the built-in devices themselves, the dialog that adds them, and locking in the editors.
#include "Document.h"
#include "LibraryStore.h"
#include "PartWarnings.h"
#include "SelectionModel.h"
#include "io/HarnessJson.h"
#include "schematic/SchematicItems.h"
#include "schematic/SchematicScene.h"
#include "schematic/SchematicView.h"
#include "ui/ConnectorEdits.h"
#include "ui/DeviceDialog.h"
#include "ui/PartImage.h"
#include "ui/properties/ConnectorPanel.h"

#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>

using namespace tbh;
using namespace tbh::app;
using namespace Qt::StringLiterals;

namespace {

const Device *byId(const QString &id)
{
    for (const Device &d : libraryStore::builtInDevices())
        if (d.id == id)
            return &d;
    return nullptr;
}

// Presses `button` in the next message box.
void answer(QMessageBox::StandardButton button)
{
    QTimer::singleShot(0, qApp, [button] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(button)->click();
    });
}

} // namespace

class TestDevicesUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_devicesui"_s);
        QSettings().clear();
    }

    // Every file in resources/device-library is right, has its own id, and can be used and saved.
    void everyDevice()
    {
        QStringList problems;
        const std::vector<Device> &devices = libraryStore::builtInDevices(&problems);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
        QVERIFY(devices.size() >= 51); // those the library started with
        QSet<QString> ids;
        Harness h;
        for (const Device &d : devices) {
            QVERIFY2(!ids.contains(d.id), qPrintable(d.id));
            ids.insert(d.id);
            QVERIFY2(QFile::exists(u":/device-library/%1.json"_s.arg(d.id)), qPrintable(d.id)); // named after it
            QVERIFY2(d.sourceUrl.startsWith(u"https://"_s), qPrintable(d.id));
            for (size_t i = 0; i < d.plugs.size(); ++i) {
                h.connectors.push_back(deviceConnector(d, i));
                if (d.plugs[i].face)
                    QVERIFY2(!partImage::size(h.connectors.back().picture).isEmpty(), qPrintable(d.id));
            }
        }
        QString error;
        const auto read = io::deserializeHarness(io::serializeHarness(h), &error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->connectors, h.connectors);
    }

    // Plug A of the M150 as MoTeC's datasheet has it, and the order in the list.
    void spotCheck()
    {
        const Device *m150 = byId(u"motec-m150"_s);
        QVERIFY(m150);
        QCOMPARE(m150->plugs.size(), size_t(4));
        QCOMPARE(m150->plugs[0].pins[27].label, u"A28"_s);
        QCOMPARE(m150->plugs[0].pins[27].circuit, u"CAN 3 high"_s);
        QCOMPARE(m150->plugs[1].pins[12].circuit, u"Battery positive"_s); // B13
    }

    void dialog()
    {
        DeviceDialog dialog(libraryStore::builtInDevices());
        QVERIFY(dialog.device()); // the first one
        auto *search = dialog.findChild<QLineEdit *>();
        search->setText(u"ic-7"_s);
        QCOMPARE(dialog.device(), byId(u"haltech-ic-7"_s));
        QCOMPARE(dialog.plugs(), std::vector<size_t>{0});
        // Later firmware names pin A26 (row 25).
        auto *pins = dialog.findChild<QTableWidget *>();
        QCOMPARE(pins->rowCount(), 34);
        QCOMPARE(pins->item(25, 1)->text(), QString());
        QComboBox *firmware = nullptr;
        for (QComboBox *combo : dialog.findChildren<QComboBox *>())
            if (combo->findData(u"Phase One"_s) >= 0)
                firmware = combo;
        QVERIFY(firmware);
        firmware->setCurrentIndex(1);
        QCOMPARE(dialog.firmware(), u"Phase One"_s);
        QCOMPARE(pins->item(25, 1)->text(), u"DPO 1"_s);

        // Another device starts over: every plug ticked, no firmware.
        search->setText(u"m150"_s);
        QCOMPARE(dialog.device(), byId(u"motec-m150"_s));
        QCOMPARE(dialog.firmware(), QString());
        QCOMPARE(dialog.plugs().size(), size_t(4));
        auto *plugs = dialog.findChild<QListWidget *>();
        auto *add = dialog.findChild<QPushButton *>();
        for (QPushButton *button : dialog.findChildren<QPushButton *>())
            if (button->isDefault())
                add = button;
        for (int i = 0; i < 4; ++i)
            plugs->item(i)->setCheckState(Qt::Unchecked);
        QVERIFY(!add->isEnabled());
        plugs->item(2)->setCheckState(Qt::Checked);
        QCOMPARE(dialog.plugs(), std::vector<size_t>{2});
        QVERIFY(add->isEnabled());

        search->setText(u"no such thing"_s);
        QVERIFY(!dialog.device());
        QVERIFY(!add->isEnabled());
        search->clear();
        QVERIFY(dialog.device());
    }

    // Two plugs at a time, in one undo step, clear of each other and of what is there.
    void addToSheet()
    {
        Document document;
        SelectionModel selection(document.model());
        SchematicView view(&document, &selection);
        view.resize(900, 700);
        view.show();
        const Device *m150 = byId(u"motec-m150"_s);
        view.addDevice(*m150, {0, 2}, {});
        const Harness &h = document.model()->harness();
        QCOMPARE(h.connectors.size(), size_t(2));
        QCOMPARE(selection.selection().connectors.size(), 2);
        QCOMPARE(h.connectors[0].label, u"M150 A"_s);
        QCOMPARE(h.connectors[1].label, u"M150 C"_s);
        QCOMPARE(document.undoStack()->count(), 1);

        view.addDevice(*m150, {0}, {}); // a second one
        QCOMPARE(h.connectors.size(), size_t(3));
        QVERIFY(h.connectors[2].label != h.connectors[0].label);
        QVERIFY(h.connectors[2].pinoutLocked);
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = i + 1; j < 3; ++j)
                QVERIFY(!view.schematicScene()->connectorItem(h.connectors[i].id)->sceneBoundingRect().intersects(
                    view.schematicScene()->connectorItem(h.connectors[j].id)->sceneBoundingRect()));
        document.undoStack()->undo();
        document.undoStack()->undo();
        QVERIFY(h.connectors.empty());
    }

    void lockedInProperties()
    {
        Document document;
        Harness h;
        h.connectors = {deviceConnector(*byId(u"motec-m150"_s), 1)};
        document.model()->reset(h);
        const QString id = h.connectors[0].id;
        ConnectorPanel panel(&document);
        panel.setConnector(id);
        PinTableModel pins(&document);
        pins.setConnector(id);
        auto connector = [&]() -> const Connector & { return document.model()->harness().connectors[0]; };

        const QModelIndex label = pins.index(0, PinTableModel::Label), circuit = pins.index(0, PinTableModel::Circuit),
                          terminal = pins.index(0, PinTableModel::Terminal);
        QVERIFY(!(pins.flags(label) & Qt::ItemIsEditable));
        QVERIFY(!(pins.flags(circuit) & Qt::ItemIsEditable));
        QVERIFY(pins.flags(terminal) & Qt::ItemIsEditable);
        // Pasted over all three: only the terminal takes it.
        pins.setCellTexts({{label, u"X"_s}, {circuit, u"Boost"_s}, {terminal, u"T-1"_s}});
        QCOMPARE(connector().pins[0].label, u"B1"_s);
        QCOMPARE(connector().pins[0].circuitText, u"Half bridge output 9"_s);
        QCOMPARE(connector().pins[0].terminalPartNumber, u"T-1"_s);

        auto *lock = panel.findChild<QPushButton *>(u"pinoutLock"_s);
        auto *count = panel.findChild<QSpinBox *>();
        for (QSpinBox *box : panel.findChildren<QSpinBox *>())
            if (box->value() == 26)
                count = box;
        QVERIFY(!count->isEnabled());
        lock->click();
        QVERIFY(!connector().pinoutLocked);
        QVERIFY(count->isEnabled());
        QVERIFY(pins.setCellTexts({{circuit, u"Boost control"_s}}));
        QCOMPARE(connector().pins[0].circuitText, u"Boost control"_s);
        lock->click();
        QVERIFY(connector().pinoutLocked);
        QCOMPARE(connector().pins[0].circuitText, u"Boost control"_s);
        document.undoStack()->undo();
        QVERIFY(!connector().pinoutLocked);
    }

    void asksBeforeChangingPins()
    {
        Document document;
        Harness h;
        h.connectors = {deviceConnector(*byId(u"motec-m150"_s), 1)};
        document.model()->reset(h);
        const QString id = h.connectors[0].id;
        auto connector = [&]() -> const Connector & { return document.model()->harness().connectors[0]; };
        answer(QMessageBox::Cancel);
        QVERIFY(!changePinCount(nullptr, &document, id, 27));
        QCOMPARE(connector().pins.size(), size_t(26));
        QVERIFY(connector().pinoutLocked);
        answer(QMessageBox::Yes);
        QVERIFY(changePinCount(nullptr, &document, id, 27));
        QCOMPARE(connector().pins.size(), size_t(27));
        QVERIFY(!connector().pinoutLocked);
    }

    void screenshots()
    {
        const QString dir = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (dir.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        DeviceDialog dialog(libraryStore::builtInDevices());
        dialog.show();
        for (const auto &[search, file] : {std::pair{u"nexus"_s, u"device-nexus"_s}, {u"ic-7"_s, u"device-ic7"_s},
                                           {u"bussmann"_s, u"device-bussmann"_s}}) {
            dialog.findChild<QLineEdit *>()->setText(search);
            QTest::qWait(50);
            QVERIFY(dialog.grab().save(dir + u'/' + file + u".png"_s));
        }
        Document document;
        SelectionModel selection(document.model());
        SchematicView view(&document, &selection);
        view.resize(1300, 900);
        view.show();
        view.addDevice(*byId(u"haltech-nexus-r5"_s), {0, 1}, {});
        ConnectorPanel panel(&document);
        panel.setConnector(document.model()->harness().connectors[0].id);
        panel.resize(460, 900);
        panel.show();
        QTest::qWait(50);
        QVERIFY(view.grab().save(dir + u"/device-schematic.png"_s));
        QVERIFY(panel.grab().save(dir + u"/device-properties.png"_s));
        panel.hide(); // gives up the focus while the panel is whole
    }
};

QTEST_MAIN(TestDevicesUi)
#include "tst_devicesui.moc"
