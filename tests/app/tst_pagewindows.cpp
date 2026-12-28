// SPDX-License-Identifier: GPL-3.0-or-later
#include "Autosave.h"
#include "Preferences.h"
#include "bom/BomView.h"
#include "ui/MainWindow.h"
#include "ui/PageWindow.h"
#include "ui/theme/Theme.h"

#include <QAction>
#include <QDir>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTest>
#include <QToolBar>

using namespace tbh;
using namespace tbh::app;
using namespace Qt::StringLiterals;
using Page = MainWindow::Page;

namespace {

QAction *actionNamed(QWidget *root, const QString &text)
{
    for (QAction *action : root->findChildren<QAction *>()) {
        if (action->text() == text)
            return action;
    }
    return nullptr;
}

QStringList tabTitles(QTabWidget *tabs)
{
    QStringList titles;
    for (int i = 0; i < tabs->count(); ++i)
        titles << tabs->tabText(i);
    return titles;
}

// Runs the deleteLater() of windows that were closed.
void deleteClosedWindows()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

} // namespace

class TestPageWindows : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"tbh-tests"_s);
        QCoreApplication::setApplicationName(u"tst_pagewindows"_s);
    }

    void init()
    {
        QSettings().clear();
        QDir(Autosave::recoveryDirectory()).removeRecursively();
    }

    void bomGoesToItsOwnWindowAndBack()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        auto *tabs = window.findChild<QTabWidget *>();
        auto *bom = window.findChild<BomView *>();
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic"_s, u"Layout"_s, u"Pinouts"_s, u"BOM"_s}));

        QAction *own = actionNamed(&window, u"&BOM in Its Own Window"_s);
        QVERIFY(own);
        own->trigger();
        QPointer<PageWindow> page = window.pageWindow(Page::Bom);
        QVERIFY(page);
        QVERIFY(page->isVisible());
        QCOMPARE(bom->window(), page.data());
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic"_s, u"Layout"_s, u"Pinouts"_s}));
        QCOMPARE(bom->textSizeSetting(), BomView::TextSizeSetting::OwnWindow);
        QVERIFY(page->windowTitle().startsWith(u"BOM - "_s));
        // The main window's menus are there too (macOS uses its one global menu bar).
#ifndef Q_OS_MACOS
        QCOMPARE(page->menuBar()->actions(), window.menuBar()->actions());
#endif

        // While it is the active window, View > Zoom sizes the BOM's own-window text.
        page->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(page));
        const int before = bom->textPointSize();
        actionNamed(&window, u"Zoom &In"_s)->trigger();
        QVERIFY(bom->textPointSize() > before);
        QVERIFY(preferences::bomWindowTextSize() > 0);
        QCOMPARE(preferences::bomTextSize(), 0);

        // Closing the window puts the BOM back in its tab, with the main window's text size.
        page->close();
        QVERIFY(!window.pageWindow(Page::Bom));
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic"_s, u"Layout"_s, u"Pinouts"_s, u"BOM"_s}));
        QCOMPARE(tabs->currentWidget(), bom);
        QCOMPARE(bom->window(), &window);
        QCOMPARE(bom->textSizeSetting(), BomView::TextSizeSetting::MainWindow);
        QVERIFY(!own->isChecked());
        deleteClosedWindows();
        QVERIFY(!page);
    }

    void editorWindowsTakeToolbarsAndTurnSplitViewOff()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        auto *tabs = window.findChild<QTabWidget *>();
        auto *split = window.findChild<QAction *>(u"splitViewAction"_s);
        auto *schematicBar = window.findChild<QToolBar *>(u"schematicToolbar"_s);
        auto *layoutBar = window.findChild<QToolBar *>(u"layoutToolbar"_s);
        QVERIFY(split && schematicBar && layoutBar);
        split->setChecked(true);
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic + Layout"_s, u"Pinouts"_s, u"BOM"_s}));

        // The layout in its own window: split view off and unavailable, its toolbar goes along.
        window.setPageInOwnWindow(Page::Layout, true);
        PageWindow *layoutWindow = window.pageWindow(Page::Layout);
        QVERIFY(layoutWindow);
        QVERIFY(!split->isChecked());
        QVERIFY(!split->isEnabled());
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic"_s, u"Pinouts"_s, u"BOM"_s}));
        QCOMPARE(layoutBar->parentWidget(), layoutWindow);
        QVERIFY(layoutBar->isVisibleTo(layoutWindow));
        QCOMPARE(schematicBar->parentWidget(), &window);

        // Then the schematic: only the Pinouts and BOM tabs are left.
        window.setPageInOwnWindow(Page::Schematic, true);
        QCOMPARE(schematicBar->parentWidget(), window.pageWindow(Page::Schematic));
        QCOMPARE(tabTitles(tabs), (QStringList{u"Pinouts"_s, u"BOM"_s}));

        // Back in the order they belong in, whichever returns first.
        window.setPageInOwnWindow(Page::Layout, false);
        QCOMPARE(tabTitles(tabs), (QStringList{u"Layout"_s, u"Pinouts"_s, u"BOM"_s}));
        QCOMPARE(layoutBar->parentWidget(), &window);
        QVERIFY(!split->isEnabled()); // the schematic is still out
        window.setPageInOwnWindow(Page::Schematic, false);
        QCOMPARE(tabTitles(tabs), (QStringList{u"Schematic"_s, u"Layout"_s, u"Pinouts"_s, u"BOM"_s}));
        QCOMPARE(schematicBar->parentWidget(), &window);
        QVERIFY(split->isEnabled());
        // Toolbars in their usual order: schematic, then layout.
        tabs->setCurrentIndex(0);
        QVERIFY(schematicBar->isVisibleTo(&window));
        QVERIFY(!layoutBar->isVisibleTo(&window));
        deleteClosedWindows();
    }

    void windowMenuMovesBetweenScreens()
    {
        Theme theme;
        MainWindow window(&theme);
        window.show();
        window.setPageInOwnWindow(Page::Bom, true);
        QMenu *windowMenu = nullptr;
        for (QAction *top : window.menuBar()->actions()) {
            if (top->text() == u"&Window"_s)
                windowMenu = top->menu();
        }
        QVERIFY(windowMenu);
        emit windowMenu->aboutToShow();
        QMenu *bomMenu = nullptr;
        for (QAction *entry : windowMenu->actions()) {
            if (entry->text() == u"BOM Window"_s)
                bomMenu = entry->menu();
        }
        QVERIFY(bomMenu);
        // One entry per screen (the current one checked), then Full Screen and Back.
        const auto screens = QGuiApplication::screens();
        const auto entries = bomMenu->actions();
        QCOMPARE(entries.size(), screens.size() + 3); // + separator
        QVERIFY(entries[0]->text().startsWith(u"Screen 1: "_s));
        QCOMPARE(entries[screens.indexOf(window.pageWindow(Page::Bom)->screen())]->isChecked(), true);
        // Rebuilt each time it opens, not added again.
        emit windowMenu->aboutToShow();
        int bomMenus = 0;
        for (QAction *entry : windowMenu->actions())
            bomMenus += entry->text() == u"BOM Window"_s;
        QCOMPARE(bomMenus, 1);

        // Full screen from F11's action, and back.
        PageWindow *page = window.pageWindow(Page::Bom);
        page->fullScreenAction()->trigger();
        QTRY_VERIFY(page->isFullScreenMode());
        QVERIFY(page->fullScreenAction()->isChecked());
        page->setFullScreenMode(false);
        QTRY_VERIFY(!page->isFullScreenMode());
        page->moveToScreen(QGuiApplication::primaryScreen()); // already there: nothing happens
        QVERIFY(page->isVisible());

        // Back to Main Window.
        for (QAction *entry : windowMenu->actions()) {
            if (entry->text() == u"BOM Window"_s) {
                for (QAction *item : entry->menu()->actions()) {
                    if (item->text() == u"&Back to Main Window"_s)
                        item->trigger();
                }
            }
        }
        QVERIFY(!window.pageWindow(Page::Bom));
        deleteClosedWindows();
    }

    void windowsReopenWhereTheyWereLeft()
    {
        {
            Theme theme;
            MainWindow window(&theme);
            window.show();
            window.setPageInOwnWindow(Page::Bom, true);
            QVERIFY(window.close()); // nothing to save
            // Closing put the page home and remembered the window.
            QVERIFY(!window.pageWindow(Page::Bom));
        }
        QSettings settings;
        QVERIFY(settings.value(u"pageWindows/bom/open"_s).toBool());
        QCOMPARE(settings.value(u"pageWindows/bom/screen"_s).toString(), QGuiApplication::primaryScreen()->name());
        QVERIFY(!settings.value(u"pageWindows/schematic/open"_s).toBool());
        {
            Theme theme;
            MainWindow window(&theme);
            QTRY_VERIFY(window.pageWindow(Page::Bom));
            QVERIFY(!window.pageWindow(Page::Schematic));
            QVERIFY(actionNamed(&window, u"&BOM in Its Own Window"_s)->isChecked());
        }
        // Its screen is no longer connected: it stays a tab.
        settings.setValue(u"pageWindows/bom/screen"_s, u"no such screen"_s);
        {
            Theme theme;
            MainWindow window(&theme);
            QTest::qWait(50);
            QVERIFY(!window.pageWindow(Page::Bom));
        }
        // Closing the page window itself means "not next time".
        settings.setValue(u"pageWindows/bom/screen"_s, QGuiApplication::primaryScreen()->name());
        {
            Theme theme;
            MainWindow window(&theme);
            QTRY_VERIFY(window.pageWindow(Page::Bom));
            window.pageWindow(Page::Bom)->close();
            QVERIFY(!settings.value(u"pageWindows/bom/open"_s).toBool());
            deleteClosedWindows();
        }
    }

    void screenshots()
    {
        const QString out = qEnvironmentVariable("TBH_SCREENSHOT_DIR");
        if (out.isEmpty())
            QSKIP("TBH_SCREENSHOT_DIR not set");
        preferences::setBomWindowTextSize(20);
        Theme theme;
        MainWindow window(&theme);
        window.show();
        window.setPageInOwnWindow(Page::Bom, true);
        window.setPageInOwnWindow(Page::Layout, true);
        for (Page page : {Page::Bom, Page::Layout}) {
            PageWindow *pageWindow = window.pageWindow(page);
            pageWindow->resize(1300, 650);
            QTest::qWait(30);
            pageWindow->grab().save(out + (page == Page::Bom ? u"/page-window-bom.png"_s : u"/page-window-layout.png"_s));
        }
        QTest::qWait(30);
        window.grab().save(out + u"/page-window-main.png"_s);
    }

    void destroyingTheMainWindowWithPagesOut()
    {
        QPointer<PageWindow> schematic;
        {
            Theme theme;
            MainWindow window(&theme);
            window.setPageInOwnWindow(Page::Schematic, true);
            window.setPageInOwnWindow(Page::Bom, true);
            schematic = window.pageWindow(Page::Schematic);
            QVERIFY(schematic);
        }
        // The page went home and was deleted with the main window; the window itself too.
        QVERIFY(!schematic);
    }
};

QTEST_MAIN(TestPageWindows)
#include "tst_pagewindows.moc"
