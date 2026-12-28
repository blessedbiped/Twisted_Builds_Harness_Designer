// SPDX-License-Identifier: GPL-3.0-or-later
// A harness file from another computer whose parts differ from this one's library: the message,
// Edit > Parts in This Harness, library edits reaching the open harness, and the copy for sharing.
#include "Autosave.h"
#include "Document.h"
#include "LibraryStore.h"
#include "io/TbhFile.h"
#include "model/FileParts.h"
#include "ui/FilePartsDialog.h"
#include "ui/LibraryDialog.h"
#include "ui/MainWindow.h"
#include "ui/ShareCopyDialog.h"
#include "ui/theme/Theme.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace tbh;
using namespace tbh::app;
using namespace Qt::StringLiterals;

namespace {

ConnectorPart housing(const QString &number, const QString &description)
{
    ConnectorPart p;
    p.partNumber = number;
    p.description = description;
    p.manufacturer = u"Maker"_s;
    p.cavityLabels = {u"1"_s, u"2"_s};
    return p;
}

// Connectors with parts H1, H2 and H3, made on a computer whose library describes them as "designer".
QString designersFile(const QTemporaryDir &dir)
{
    Document a;
    Library library;
    Harness h;
    h.info.name = u"Sent"_s;
    for (int i = 1; i <= 3; ++i) {
        const QString number = u"H%1"_s.arg(i);
        library.connectorParts.push_back(housing(number, u"designer"_s));
        library.setPrice({PriceKind::Part, number, double(i), 1, {}});
        Connector c;
        c.id = number.toLower();
        c.label = u"J%1"_s.arg(i);
        c.partNumber = number;
        Pin pin;
        pin.id = c.id + u"-1"_s;
        pin.label = u"1"_s;
        c.pins = {pin};
        h.connectors.push_back(c);
    }
    a.model()->setUserLibrary(library);
    a.model()->reset(h);
    const QString path = dir.filePath(u"sent.tbh"_s);
    QString error;
    if (!a.saveAs(path, &error))
        qFatal("%s", qPrintable(error));
    return path;
}

// This computer: H1 and H2 otherwise, no H3.
void saveMyLibrary()
{
    Library mine;
    mine.connectorParts = {housing(u"H1"_s, u"mine"_s), housing(u"H2"_s, u"mine"_s)};
    QString error;
    QVERIFY2(libraryStore::saveUserLibrary(mine, &error), qPrintable(error));
}

QString described(const Library &library, const QString &number)
{
    const ConnectorPart *p = library.connectorPart(number);
    return p ? p->description : u"-"_s;
}

template<typename T, typename F> void onNextDialog(F act)
{
    QTimer::singleShot(0, [act] {
        auto *dialog = qobject_cast<T *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        act(dialog);
        if (dialog->isVisible()) // a check failed: do not wait for ever
            dialog->reject();
    });
}

} // namespace

class TestSharing : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_sharing"_s);
    }

    void init()
    {
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
        QFile::remove(libraryStore::userLibraryPath());
        QSettings().setValue(u"library/seedEntriesOffered"_s, libraryStore::seedEntryKeys(libraryStore::defaultLibrary()));
        saveMyLibrary();
    }

    void cleanupTestCase() { QFile::remove(libraryStore::userLibraryPath()); }

    void theFileIsUsedAndReviewed()
    {
        QTemporaryDir dir;
        const QString path = designersFile(dir);
        Theme theme;
        MainWindow window(&theme);
        auto *document = window.findChild<Document *>();
        auto *bar = window.findChild<QFrame *>(u"partsBar"_s);
        QVERIFY(bar->isHidden());
        QVERIFY(window.openFile(path));
        QVERIFY(!bar->isHidden());
        QVERIFY(!document->isModified());
        HarnessModel *model = document->model();
        for (const QString &number : {u"H1"_s, u"H2"_s, u"H3"_s})
            QCOMPARE(described(model->library(), number), u"designer"_s);

        // Cancel changes nothing.
        auto *review = window.findChild<QPushButton *>(u"reviewFileParts"_s);
        onNextDialog<FilePartsDialog>([](FilePartsDialog *d) { d->reject(); });
        review->click();
        QVERIFY(!bar->isHidden() && !document->isModified());

        // H1: mine; H2: both; H3: added.
        onNextDialog<FilePartsDialog>([](FilePartsDialog *d) {
            auto *table = d->findChild<QTableWidget *>(u"filePartsTable"_s);
            QCOMPARE(table->rowCount(), 3);
            auto choose = [&](int row, FilePartAction action) {
                auto *combo = qobject_cast<QComboBox *>(table->cellWidget(row, 4));
                QVERIFY(combo->findData(int(action)) >= 0);
                combo->setCurrentIndex(combo->findData(int(action)));
            };
            QCOMPARE(table->item(0, 2)->text(), u"Description: designer"_s);
            QCOMPARE(table->item(0, 3)->text(), u"Description: mine"_s);
            QVERIFY(qobject_cast<QComboBox *>(table->cellWidget(1, 4))->itemText(2).contains(u"H2 (1)"_s));
            choose(0, FilePartAction::UseMine);
            choose(1, FilePartAction::KeepBoth);
            choose(2, FilePartAction::Add);
            QVERIFY(d->findChild<QCheckBox *>(u"saveFilePrices"_s)->isHidden()); // none in the file
            d->accept();
        });
        review->click();
        QVERIFY(bar->isHidden());
        QCOMPARE(described(model->library(), u"H1"_s), u"mine"_s);
        QCOMPARE(described(model->library(), u"H2"_s), u"designer"_s);
        const Library saved = libraryStore::loadUserLibrary(nullptr);
        QCOMPARE(described(saved, u"H1"_s), u"mine"_s);
        QCOMPARE(described(saved, u"H2"_s), u"mine"_s);
        QCOMPARE(described(saved, u"H2 (1)"_s), u"designer"_s);
        QCOMPARE(described(saved, u"H3"_s), u"designer"_s);
        QVERIFY(document->isModified());
        document->undoStack()->undo(); // the harness, not the library
        QCOMPARE(described(model->library(), u"H1"_s), u"designer"_s);
        QCOMPARE(described(libraryStore::loadUserLibrary(nullptr), u"H3"_s), u"designer"_s);

        // Next time only H1 is new to say: H2 is known as H2 (1).
        QVERIFY(window.openFile(path));
        QVERIFY(!bar->isHidden());
        onNextDialog<FilePartsDialog>([](FilePartsDialog *d) {
            auto *all = d->findChild<QComboBox *>(u"allDiffering"_s);
            const int overwrite = all->findData(int(FilePartAction::Overwrite));
            all->setCurrentIndex(overwrite);
            emit all->activated(overwrite);
            d->accept();
        });
        window.findChild<QAction *>(u"filePartsAction"_s)->trigger();
        QCOMPARE(described(libraryStore::loadUserLibrary(nullptr), u"H1"_s), u"designer"_s);
        QCOMPARE(described(libraryStore::loadUserLibrary(nullptr), u"H2"_s), u"designer"_s);
        QVERIFY(!document->isModified());
        QVERIFY(window.openFile(path));
        QVERIFY(bar->isHidden());
        document->undoStack()->setClean();
    }

    // A part corrected in the library while a harness that has it is open: the harness gets it.
    void libraryEditReachesTheOpenHarness()
    {
        QTemporaryDir dir;
        Theme theme;
        MainWindow window(&theme);
        auto *document = window.findChild<Document *>();
        QVERIFY(window.openFile(designersFile(dir)));
        auto edit = [&](const QString &text) {
            QAction *action = nullptr;
            for (QAction *a : window.findChildren<QAction *>())
                if (a->text() == u"Parts &Library..."_s)
                    action = a;
            QVERIFY(action);
            onNextDialog<LibraryDialog>([text](LibraryDialog *d) {
                if (!text.isEmpty()) {
                    QString summary;
                    QVERIFY2(d->importPartsCsv("Type,Part number,Cavities,Description\nconnector,H1,1-2," + text.toUtf8() + "\n", &summary),
                             qPrintable(summary));
                }
                d->accept();
            });
            action->trigger();
        };
        edit({}); // looked at only
        QVERIFY(!document->isModified());
        QCOMPARE(described(document->model()->library(), u"H1"_s), u"designer"_s);
        edit(u"corrected"_s);
        QCOMPARE(described(document->model()->library(), u"H1"_s), u"corrected"_s);
        QCOMPARE(described(document->model()->library(), u"H2"_s), u"designer"_s);
        QVERIFY(document->isModified());
        document->undoStack()->setClean();
    }

    // The copy has the prices only when asked, and never touches the harness that is open.
    void copyForSharing()
    {
        QTemporaryDir dir;
        const QString path = designersFile(dir);
        QString error;
        QVERIFY(io::readTbhFile(path, &error)->library.prices.empty());
        {
            ShareCopyDialog dialog(3, 2);
            QVERIFY(!dialog.options().prices && dialog.options().notes && dialog.options().pictures);
            dialog.findChild<QCheckBox *>(u"sharePrices"_s)->setChecked(true);
            dialog.findChild<QCheckBox *>(u"shareNotes"_s)->setChecked(false);
            QVERIFY(dialog.options().prices);
            dialog.accept();
        }
        ShareCopyDialog again(3, 2);
        QVERIFY(!again.options().prices && !again.options().notes); // prices off every time

        Document document;
        QVERIFY(document.open(path, &error));
        Library priced;
        priced.setPrice({PriceKind::Part, u"H1"_s, 7, 1, {}});
        document.model()->setUserLibrary(priced);
        bom::SharedCopyOptions options;
        options.prices = true;
        const QString copy = dir.filePath(u"copy.tbh"_s);
        QVERIFY2(document.saveSharedCopy(copy, options, &error), qPrintable(error));
        QCOMPARE(document.filePath(), path);
        const auto read = io::readTbhFile(copy, &error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->library.prices.size(), size_t(1));
        QCOMPARE(read->library.prices[0].price, 7.0);

        // Its reader sees them, may keep them, and an ordinary save leaves them out.
        Theme theme;
        MainWindow window(&theme);
        QVERIFY(window.openFile(copy));
        auto *reader = window.findChild<Document *>();
        QCOMPARE(reader->model()->library().price(PriceKind::Part, u"H1"_s)->price, 7.0);
        QVERIFY(!libraryStore::loadUserLibrary(nullptr).price(PriceKind::Part, u"H1"_s));
        onNextDialog<FilePartsDialog>([](FilePartsDialog *d) {
            d->findChild<QCheckBox *>(u"saveFilePrices"_s)->setChecked(true);
            d->accept();
        });
        window.findChild<QAction *>(u"filePartsAction"_s)->trigger();
        QCOMPARE(libraryStore::loadUserLibrary(nullptr).price(PriceKind::Part, u"H1"_s)->price, 7.0);
        QVERIFY(reader->saveAs(copy, &error));
        QVERIFY(io::readTbhFile(copy, &error)->library.prices.empty());
    }

    // Optional: TBH_SCREENSHOT_DIR.
    void screenshot()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        QTemporaryDir dir;
        Theme theme;
        MainWindow window(&theme);
        window.resize(1300, 700);
        window.show();
        QVERIFY(window.openFile(designersFile(dir)));
        QTest::qWait(50);
        window.grab().save(out + u"/parts-bar.png"_s);
        const HarnessModel *model = window.findChild<Document *>()->model();
        FilePartsDialog dialog(fileParts(model->harness(), model->library(), model->userLibrary()), model->userLibrary(), 2,
                               Units::Inches);
        dialog.show();
        QTest::qWait(50);
        dialog.grab().save(out + u"/file-parts.png"_s);
        ShareCopyDialog share(3, 2);
        share.show();
        QTest::qWait(50);
        share.grab().save(out + u"/share.png"_s);
    }
};

QTEST_MAIN(TestSharing)
#include "tst_sharing.moc"
