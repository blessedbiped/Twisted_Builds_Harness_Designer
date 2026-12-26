// SPDX-License-Identifier: GPL-3.0-or-later
// The preview of a supplier's file (#7), and what reaches the parts library.
#include "io/SupplierCsv.h"
#include "ui/PricesPage.h"
#include "ui/LibraryDialog.h"
#include "ui/SupplierImportDialog.h"

#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QCheckBox>
#include <QTabWidget>
#include <QTest>

using namespace tbh;
using namespace tbh::app;
using namespace tbh::io;
using namespace Qt::StringLiterals;

namespace {

SupplierTable sample(const char *name)
{
    QFile file(QStringLiteral(TBH_TEST_DATA_DIR "/") + QString::fromLatin1(name));
    return file.open(QIODevice::ReadOnly) ? readSupplierTable(file.readAll()) : SupplierTable{};
}

QPushButton *importButton(const QDialog &dialog)
{
    for (QPushButton *b : dialog.findChildren<QPushButton *>())
        if (b->text() == u"Import"_s)
            return b;
    return nullptr;
}

using C = SupplierImportDialog::Column;

} // namespace

class TestSupplierImport : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_supplierimport"_s);
    }
    void init() { QSettings().clear(); }
    void cleanupTestCase() { QSettings().clear(); }

    void previewAndImport()
    {
        Library library;
        ConnectorPart mine;
        mine.partNumber = u"DT04-4P-E008"_s;
        mine.cavityLabels = {u"1"_s, u"2"_s, u"3"_s, u"4"_s};
        library.connectorParts = {mine};
        SupplierImportDialog dialog(sample("digikey-search.csv"), library);
        auto *table = dialog.findChild<QTableWidget *>(u"supplierParts"_s);
        QCOMPARE(table->rowCount(), 12);
        QCOMPARE(table->item(0, C::Result)->text(), u"New"_s);
        QCOMPARE(table->item(1, C::Result)->text(), u"Fills in manufacturer, description, family, contacts"_s);
        // The user's cavities are not offered for editing; a new housing's are.
        QVERIFY(!(table->item(1, C::Cavities)->flags() & Qt::ItemIsEditable));
        QVERIFY(table->item(0, C::Cavities)->flags() & Qt::ItemIsEditable);
        table->item(0, C::Cavities)->setText(u"A1-A3"_s);
        table->item(2, C::Import)->setCheckState(Qt::Unchecked);
        QCOMPARE(table->item(2, C::Result)->text(), u"Not imported"_s);
        table->item(3, C::Cavities)->setText(QString());
        QVERIFY(table->item(3, C::Result)->text().contains(u"cavities"_s));
        dialog.setType({4, 5}, SupplierPartType::Skip);
        QCOMPARE(table->item(5, C::Type)->text(), u"Skip"_s);
        // Changing a column keeps what was set by hand.
        dialog.setColumn(6, SupplierField::Ignore); // Description
        QCOMPARE(table->item(0, C::Cavities)->text(), u"A1-A3"_s);
        QCOMPARE(table->item(5, C::Type)->text(), u"Skip"_s);
        QCOMPARE(table->item(0, C::Description)->text(), u"Receptacle, Black"_s);
        // 12 less one filled, one unticked, one without cavities, two skipped: 7 new.
        QCOMPARE(dialog.findChild<QLabel *>(u"supplierStatus"_s)->text(), u"7 new, 1 filled in, 1 to fix, of 12 in the file."_s);
        dialog.accept();
        QCOMPARE(dialog.library().connectorParts.size(), size_t(8));
        QCOMPARE(dialog.library().connectorPart(u"DT04-3P-CE03"_s)->cavityLabels, (QStringList{u"A1"_s, u"A2"_s, u"A3"_s}));
        QVERIFY(!dialog.library().connectorPart(u"DT06-08SD-CE05"_s));

        // In the library dialog they stay approximate until edited.
        LibraryDialog parts(library);
        parts.takeSupplierParts(dialog.library(), dialog.imported());
        parts.accept();
        QCOMPARE(parts.result(), int(QDialog::Accepted));
        QCOMPARE(parts.library().connectorParts.size(), size_t(8));
        QVERIFY(parts.library().connectorPart(u"DT04-3P-CE03"_s)->approximate);
    }

    void pricesInThePreviewAndTheLibrary()
    {
        Library library;
        PinPart had;
        had.partNumber = u"X1"_s;
        library.pinParts = {had};
        library.setPrice({PriceKind::Part, u"X1"_s, 9.0, 1, {}});
        const SupplierTable table = readSupplierTable(
            "Mfr Part #,Description,Price,Min Qty\nX1,PIN CONTACT,0.25,500\nX2,PIN CONTACT,0.50,1\n");
        SupplierImportDialog dialog(table, library);
        auto *preview = dialog.findChild<QTableWidget *>(u"supplierParts"_s);
        QVERIFY(preview->item(0, C::Price)->text().contains(u"500"_s));
        QCOMPARE(dialog.library().price(PriceKind::Part, u"X1"_s)->price, 9.0);
        dialog.findChild<QCheckBox *>(u"updatePrices"_s)->setChecked(true);
        QCOMPARE(dialog.library().price(PriceKind::Part, u"X1"_s)->price, 0.25);
        QCOMPARE(dialog.library().price(PriceKind::Part, u"X2"_s)->price, 0.50);

        // On to the library's Prices tab, where they can be typed too.
        LibraryDialog parts(library);
        parts.takeSupplierParts(dialog.library(), dialog.imported());
        auto *prices = parts.findChild<QTableWidget *>(u"prices"_s);
        const auto rowOf = [&](const QString &number) {
            for (int r = 0; r < prices->rowCount(); ++r)
                if (prices->item(r, PricesPage::Name)->text() == number)
                    return r;
            return -1;
        };
        QVERIFY(rowOf(u"X2"_s) >= 0);
        QCOMPARE(prices->item(rowOf(u"X1"_s), PricesPage::MinQuantity)->text(), u"500"_s);
        prices->item(rowOf(u"X2"_s), PricesPage::Price)->setText(u"0.75"_s);
        prices->item(rowOf(u"X1"_s), PricesPage::Price)->setText(QString());
        parts.accept();
        QCOMPARE(parts.library().price(PriceKind::Part, u"X2"_s)->price, 0.75);
        QVERIFY(!parts.library().price(PriceKind::Part, u"X1"_s));
        if (const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR"); !out.isEmpty()) {
            LibraryDialog shown(parts.library());
            auto *tabs = shown.findChild<QTabWidget *>();
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i) == u"Prices"_s)
                    tabs->setCurrentIndex(i);
            shown.show();
            QTest::qWait(30);
            shown.grab().save(out + u"/library-prices.png"_s);
        }
    }

    void columnChoicesAreRemembered()
    {
        const SupplierTable table = readSupplierTable("Item,Maker,Text\nX1,Acme,HOUSING\nX2,Acme,HOUSING\n");
        {
            SupplierImportDialog dialog(table, {});
            QVERIFY(!importButton(dialog)->isEnabled());
            QVERIFY(dialog.findChild<QLabel *>(u"supplierStatus"_s)->text().contains(u"part number"_s));
            dialog.setColumn(0, SupplierField::PartNumber);
            dialog.setColumn(1, SupplierField::PartNumber); // moved: one column only
            QCOMPARE(qobject_cast<QComboBox *>(dialog.findChild<QTableWidget *>(u"supplierColumns"_s)->cellWidget(0, 2))->currentIndex(), 0);
            dialog.setColumn(0, SupplierField::PartNumber);
            dialog.setColumn(1, SupplierField::Manufacturer);
            dialog.setColumn(2, SupplierField::Description);
        }
        SupplierImportDialog again(table, {});
        auto *preview = again.findChild<QTableWidget *>(u"supplierParts"_s);
        QCOMPARE(preview->item(1, C::PartNumber)->text(), u"X2"_s);
        QCOMPARE(preview->item(1, C::Manufacturer)->text(), u"Acme"_s);
        QCOMPARE(preview->item(1, C::Type)->text(), u"Housing"_s);
        preview->item(1, C::Cavities)->setText(u"1-4"_s);
        QVERIFY(importButton(again)->isEnabled());
    }

    void screenshot()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        for (const char *name : {"digikey-search.csv", "mouser-search.csv"}) {
            SupplierImportDialog dialog(sample(name), {});
            dialog.show();
            QTest::qWait(30);
            dialog.grab().save(out + u"/import-"_s + QString::fromLatin1(name).section(u'-', 0, 0) + u".png"_s);
        }
    }
};

QTEST_MAIN(TestSupplierImport)
#include "tst_supplierimport.moc"
