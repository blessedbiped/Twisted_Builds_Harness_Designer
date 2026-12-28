// SPDX-License-Identifier: GPL-3.0-or-later
// #44: the Parts Library stays open beside the harness (a dock, or a window of its own), with
// Save and Revert; edits not saved are never lost without asking.
#include "Autosave.h"
#include "Document.h"
#include "LibraryStore.h"
#include "Preferences.h"
#include "bom/BomView.h"
#include "io/HarnessJson.h"
#include "model/HarnessModel.h"
#include "ui/LibraryPanel.h"
#include "ui/LibraryPartsPages.h"
#include "ui/MainWindow.h"
#include "ui/theme/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace tbh;
using namespace tbh::app;
using namespace Qt::StringLiterals;

namespace {

Library startLibrary()
{
    Library library;
    library.wireTypes = {WireType{u"gxl"_s, u"GXL"_s, {}, true, {}}, WireType{u"txl"_s, u"TXL"_s, {}, true, {}}};
    for (const QString &number : {u"H1"_s, u"H2"_s, u"H3"_s}) {
        ConnectorPart p;
        p.partNumber = number;
        p.cavityLabels = {u"1"_s, u"2"_s};
        p.approximate = true;
        library.connectorParts.push_back(p);
    }
    return library;
}

Library onDisk()
{
    QFile file(libraryStore::userLibraryPath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return io::deserializeLibrary(file.readAll(), nullptr).value_or(Library{});
}

LibraryPanel *openLibrary(MainWindow &window)
{
    for (QAction *action : window.findChildren<QAction *>())
        if (action->text() == u"Parts &Library..."_s)
            action->trigger();
    return window.findChild<LibraryPanel *>();
}

QDockWidget *dockOf(MainWindow &window)
{
    return window.findChild<QDockWidget *>(u"libraryDock"_s);
}

QLineEdit *typeName(LibraryPanel *panel)
{
    for (QLineEdit *edit : panel->findChildren<QLineEdit *>())
        if (edit->accessibleName() == u"Wire type name"_s)
            return edit;
    return nullptr;
}

template<typename T> T *named(QWidget *root, const QString &name)
{
    for (T *w : root->findChildren<T *>())
        if (w->accessibleName() == name)
            return w;
    return nullptr;
}

// Answers the next message box; `asked` says that there was one.
void answer(QMessageBox::StandardButton button, bool *asked)
{
    QTimer::singleShot(0, [button, asked] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            *asked = true;
            if (QAbstractButton *b = box->button(button))
                b->click();
            else
                box->reject();
        }
    });
}

} // namespace

class TestLibraryPanel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_librarypanel"_s);
    }

    void init()
    {
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
        QFile::remove(libraryStore::userLibraryPath());
        QSettings().setValue(u"library/seedEntriesOffered"_s, libraryStore::seedEntryKeys(libraryStore::defaultLibrary()));
        QVERIFY(libraryStore::saveUserLibrary(startLibrary(), nullptr));
    }

    void cleanup()
    {
        QSettings().clear();
        QFile::remove(libraryStore::userLibraryPath());
    }

    void saveAndRevert()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        auto *model = window.findChild<Document *>()->model();
        QVERIFY(!window.findChild<LibraryPanel *>() && dockOf(window)->isHidden());
        LibraryPanel *panel = openLibrary(window);
        QVERIFY(panel);
        QVERIFY(!dockOf(window)->isHidden() && !dockOf(window)->isFloating());
        auto *save = panel->findChild<QPushButton *>(u"saveLibrary"_s);
        auto *revert = panel->findChild<QPushButton *>(u"revertLibrary"_s);
        QVERIFY(!panel->isModified() && !save->isEnabled() && !revert->isEnabled());

        QTest::keyClicks(typeName(panel), u" mine"_s);
        QTRY_VERIFY(save->isEnabled() && revert->isEnabled());
        QCOMPARE(dockOf(window)->windowTitle(), u"Parts Library (not saved)"_s);
        QCOMPARE(model->library().wireType(u"gxl"_s)->name, u"GXL"_s); // nothing yet
        save->click();
        QCOMPARE(model->library().wireType(u"gxl"_s)->name, u"GXL mine"_s); // the harness has it
        QVERIFY(!model->library().wireType(u"gxl"_s)->approximate);
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL mine"_s);
        QVERIFY(!dockOf(window)->isHidden());
        QVERIFY(!panel->isModified() && !save->isEnabled());
        QCOMPARE(dockOf(window)->windowTitle(), u"Parts Library"_s);

        // Saved again without another edit: still not approximate.
        QVERIFY(panel->save());
        QVERIFY(!onDisk().wireType(u"gxl"_s)->approximate && onDisk().wireType(u"txl"_s)->approximate);

        typeName(panel)->setText(u"oops"_s);
        QVERIFY(panel->isModified());
        bool asked = false;
        revert->setEnabled(true);
        answer(QMessageBox::Yes, &asked);
        revert->click();
        QVERIFY(asked);
        QCOMPARE(typeName(panel)->text(), u"GXL mine"_s);
        QVERIFY(!panel->isModified());
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL mine"_s);
    }

    // Save fills the tabs again: the user stays on the housing they were on.
    void saveKeepsThePlace()
    {
        Theme theme;
        MainWindow window(&theme);
        LibraryPanel *panel = openLibrary(window);
        auto *page = panel->findChild<ConnectorPartsPage *>();
        auto *list = page->findChild<QListWidget *>();
        list->setCurrentRow(1); // H2
        QLineEdit *description = nullptr;
        for (QLineEdit *edit : page->findChildren<QLineEdit *>())
            if (edit->accessibleName().contains(u"escription"_s))
                description = edit;
        QVERIFY(description);
        description->setText(u"two way"_s);
        QVERIFY(panel->isModified());
        QVERIFY(panel->save());
        QCOMPARE(list->currentRow(), 1);
        QCOMPARE(description->text(), u"two way"_s);
        QVERIFY(!list->item(1)->text().contains(u"approx"_s) && list->item(0)->text().contains(u"approx"_s));
    }

    // A price typed on the BOM goes to the same library: neither edit loses the other.
    void changedElsewhereWhileEditing()
    {
        Theme theme;
        MainWindow window(&theme);
        LibraryPanel *panel = openLibrary(window);
        typeName(panel)->setText(u"GXL mine"_s);
        auto *bom = window.findChild<BomView *>();
        emit bom->priceEdited(PriceKind::Part, u"H1"_s, 2.5);
        QCOMPARE(onDisk().price(PriceKind::Part, u"H1"_s)->price, 2.5);
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL"_s); // the panel's is not saved yet
        QVERIFY(panel->isModified());
        QCOMPARE(typeName(panel)->text(), u"GXL mine"_s);

        // Half typed (an empty name) when the next one comes: it waits, and is not lost.
        typeName(panel)->setFocus();
        QTest::keyClick(typeName(panel), Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(typeName(panel), Qt::Key_Delete);
        QCOMPARE(typeName(panel)->text(), QString());
        emit bom->priceEdited(PriceKind::Part, u"H2"_s, 4.0);
        QVERIFY(panel->isModified());
        QCOMPARE(typeName(panel)->text(), QString());
        typeName(panel)->setText(u"GXL again"_s);
        QVERIFY(panel->save());
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL again"_s);
        QCOMPARE(onDisk().price(PriceKind::Part, u"H1"_s)->price, 2.5);
        QCOMPARE(onDisk().price(PriceKind::Part, u"H2"_s)->price, 4.0);
        QVERIFY(!panel->isModified());
        QVERIFY(onDisk().wireType(u"txl"_s)->approximate && onDisk().connectorPart(u"H1"_s)->approximate);
    }

    // Closing the panel or the program with unsaved edits asks first.
    void closingAsks()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        LibraryPanel *panel = openLibrary(window);
        QDockWidget *dock = dockOf(window);
        typeName(panel)->setText(u"GXL mine"_s);
        bool asked = false;
        answer(QMessageBox::Cancel, &asked);
        dock->close();
        QVERIFY(asked && !dock->isHidden());
        QCOMPARE(typeName(panel)->text(), u"GXL mine"_s);

        asked = false;
        answer(QMessageBox::Cancel, &asked);
        QVERIFY(!window.close());
        QVERIFY(asked && window.isVisible());

        asked = false;
        answer(QMessageBox::Save, &asked);
        dock->close();
        QVERIFY(asked && dock->isHidden());
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL mine"_s);

        openLibrary(window);
        typeName(panel)->setText(u"oops"_s);
        asked = false;
        answer(QMessageBox::Discard, &asked);
        QVERIFY(window.close());
        QVERIFY(asked);
        QCOMPARE(onDisk().wireType(u"gxl"_s)->name, u"GXL mine"_s);
    }

    // Beside Project, or in a window of its own; the same again after a restart.
    void whereItIs()
    {
        Theme theme;

        {
            MainWindow window(&theme);
            window.resize(1600, 900);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto *project = window.findChild<QDockWidget *>(u"projectDock"_s);
            const int width = project->width();
            openLibrary(window);
            QTest::qWait(20);
            QVERIFY(window.tabifiedDockWidgets(project).contains(dockOf(window)));
            QTRY_VERIFY(dockOf(window)->width() >= 500);
            if (const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR"); !out.isEmpty())
                window.grab().save(out + u"/library-docked.png"_s);
            for (QTabWidget *tabs : window.findChild<LibraryPanel *>()->findChildren<QTabWidget *>())
                tabs->setCurrentIndex(2);
            dockOf(window)->close();
            QTest::qWait(20);
            QTRY_VERIFY(std::abs(project->width() - width) < 20);
            openLibrary(window);
            QTRY_VERIFY(dockOf(window)->width() >= 500); // wide again
            dockOf(window)->setFloating(true);
            QTest::qWait(20);
            QTRY_VERIFY(dockOf(window)->isWindow() && dockOf(window)->width() >= 1000);
            QTRY_VERIFY(std::abs(project->width() - width) < 20);
            if (const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR"); !out.isEmpty())
                dockOf(window)->grab().save(out + u"/library-window.png"_s);
            QVERIFY(window.close());
        }
        {
            MainWindow window(&theme);
            window.show();
            QTest::qWait(20);
            QVERIFY(!dockOf(window)->isHidden() && dockOf(window)->isFloating());
            QVERIFY(window.findChild<LibraryPanel *>()); // filled, though not opened from the menu
            dockOf(window)->close();
            QVERIFY(window.close());
        }
        preferences::setAlwaysShowPanels(true);
        {
            MainWindow window(&theme);
            window.show();
            QVERIFY(dockOf(window)->isHidden());
        }
    }

    // Settings saved by a version that had no such panel.
    void settingsFromBefore()
    {
        Theme theme;
        {
            QMainWindow old;
            for (const char *name : {"projectDock", "propertiesDock", "problemsDock"}) {
                auto *dock = new QDockWidget(QLatin1StringView(name), &old);
                dock->setObjectName(QLatin1StringView(name));
                old.addDockWidget(name == QLatin1StringView("propertiesDock") ? Qt::RightDockWidgetArea : Qt::LeftDockWidgetArea, dock);
            }
            QSettings().setValue(u"view/windowState"_s, old.saveState(1));
        }
        MainWindow window(&theme);
        window.resize(1600, 900);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(dockOf(window)->isHidden());
        openLibrary(window);
        QTest::qWait(20);
        QVERIFY(dockOf(window)->isVisible() && !dockOf(window)->isFloating());
        QVERIFY(window.tabifiedDockWidgets(window.findChild<QDockWidget *>(u"projectDock"_s)).contains(dockOf(window)));
    }

    // The library folder goes away: the edits are used and can be saved later, or taken back.
    void folderGoneThenReverted()
    {
        QTemporaryDir dir;
        const QString team = dir.filePath(u"team"_s), away = dir.filePath(u"away"_s);
        QVERIFY(QDir().mkpath(team));
        QVERIFY(libraryStore::saveWritableLibrary(team, startLibrary(), nullptr));
        QVERIFY(libraryStore::saveUserLibrary({}, nullptr));
        libraryStore::setLibraryFolders({team});
        libraryStore::setWritableLibraryFolder(team);
        Theme theme;
        MainWindow window(&theme);
        auto *model = window.findChild<Document *>()->model();
        LibraryPanel *panel = openLibrary(window);
        QVERIFY(QDir().rename(team, away));
        typeName(panel)->setText(u"GXL mine"_s);
        bool asked = false;
        answer(QMessageBox::Ok, &asked);
        QVERIFY(panel->save());
        QVERIFY(asked && panel->isModified());
        QCOMPARE(model->library().wireType(u"gxl"_s)->name, u"GXL mine"_s);
        auto *revert = panel->findChild<QPushButton *>(u"revertLibrary"_s);
        QVERIFY(revert->isEnabled());
        answer(QMessageBox::Yes, &asked);
        revert->click();
        QCOMPARE(model->library().wireType(u"gxl"_s)->name, u"GXL"_s);
        QCOMPARE(typeName(panel)->text(), u"GXL"_s);
        QVERIFY(!panel->isModified());

        // Back again: saved there.
        typeName(panel)->setText(u"GXL two"_s);
        answer(QMessageBox::Ok, &asked);
        QVERIFY(panel->save());
        QVERIFY(QDir().rename(away, team));
        QVERIFY(panel->save());
        QVERIFY(!panel->isModified());
        QFile file(team + u"/library.json"_s);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(io::deserializeLibrary(file.readAll(), nullptr)->wireType(u"gxl"_s)->name, u"GXL two"_s);
    }
};

QTEST_MAIN(TestLibraryPanel)
#include "tst_librarypanel.moc"
