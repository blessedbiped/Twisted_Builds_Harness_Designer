// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/HelpDialog.h"
#include "ui/theme/Theme.h"

#include "LibraryStore.h"
#include "print/PdfExport.h"

#include <QMainWindow>
#include <QPageSize>

#include <array>
#include <memory>
#include <optional>

class QDockWidget;
class QFrame;
class QLabel;
class QPushButton;
class QLineEdit;
class QTabWidget;
class QMenu;
class QSplitter;
class QToolBar;
class QToolButton;
class QTreeWidget;

namespace tbh::app {

class Autosave;
class BomView;
class PinoutView;
class ProblemsPanel;
class PropertiesPanel;
class CanvasView;
class Document;
class LibraryPanel;
class Highlighter;
class LayoutEditor;
class PageWindow;
class SchematicView;
class SheetTabBar;
class SelectionModel;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Help > About: version, offline note, licence, and the mode / data folder (portable.h).
    static QString aboutText();
    // The View menu's choices the printout follows (bundle diameters, layout wires), from
    // the saved settings.
    static void applyViewSettings(PdfExportOptions &options);
    explicit MainWindow(Theme *theme, QWidget *parent = nullptr);
    ~MainWindow() override;

    // The main window's pages. Each can go in a window of its own (Window menu), e.g. on
    // another screen; closing that window puts the page back in its tab.
    enum class Page { Schematic, Layout, Pinouts, Bom };
    void setPageInOwnWindow(Page page, bool own);
    // The page's own window, or nullptr while it is a tab.
    PageWindow *pageWindow(Page page) const { return m_pageWindows[size_t(page)].get(); }

    // Opens without prompting (used for command-line arguments).
    bool openFile(const QString &path);
    // #32: every length of the harness in `units`, as one undo step.
    void convertUnits(Units units);

protected:
    // Opens files the system hands to the app (double-clicking a .tbh file on macOS
    // sends a QFileOpenEvent instead of a command-line argument).
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void createMenus();
    void createDocks();

    void newFile();
    void openWithDialog();
    bool save();
    bool saveAs();
    bool saveTo(const QString &path);
    // Asks for a page size and file name, then writes the printable build package or the
    // cut list sheets alone.
    void exportPdf(PrintContent content = PrintContent::BuildPackage,
                   PdfExportOptions::Only only = PdfExportOptions::Only::Package);
    // Prints the build package or the cut list through the system print dialog.
    void printSheets(PrintContent content, PdfExportOptions::Only only = PdfExportOptions::Only::Package);
    // Phase 9 E: the sheet on screen (the layout, or the schematic sheet shown) alone.
    void exportCurrentSheet(PdfExportOptions::Only only);
    void printCurrentSheet(PdfExportOptions::Only only);
    // The view clicked last: the layout or the schematic.
    PdfExportOptions::Only currentSheetKind() const;
    QString currentSheetName(PdfExportOptions::Only only) const;
    // Page size picked for printing (and last used), in landscape.
    // Offers to save unsaved changes. Returns false if the user cancels.
    bool maybeSave();

    void addRecentFile(const QString &path);
    void rebuildRecentMenu();
    void refreshProjectTree();
    void showSelectionInProject(); // selects the selected connector in the project tree
    void updateTitle();
    void showAbout();
    void showSelectionStatus();
    // #44: Edit > Parts Library, a panel in a dock beside Project that also goes in a window of
    // its own. Made when first shown.
    void editLibrary();
    void createLibraryPanel();
    // The panel shows m_libraries, under any edits not saved yet.
    void refreshLibraryPanel();
    void writeLibraryPanel(); // Save was clicked
    void revertLibraryPanel();
    // Asks about unsaved library edits. False: the user wants to go on editing (never when
    // `canCancel` is off).
    bool settleLibraryEdits(bool canCancel = true);
    // Uses these from now on.
    void useLibraries(libraryStore::LoadedLibraries libraries);
    // Edit > Parts in This Harness: the file's parts beside the user's library.
    void showFileParts();
    void saveSharedCopy();
    // Saves the library that is edited; false, with a message, when it cannot.
    bool saveLibrary(const Library &library);
    // A price typed on the BOM's Cost tab: saved to the parts library that is edited.
    void savePrice(PriceKind kind, const QString &key, std::optional<double> price);
    // Reads every parts library again (personal + Preferences folders, libraryStore::
    // loadLibraries()) and uses them merged. Warnings about skipped folders are shown, after
    // the window is up when `deferWarnings` (at startup).
    void reloadLibraries(bool deferWarnings = false);
    // #13: asks for a name and saves the schematic selection as an assembly in the library
    // under Preferences > Save my edits to; inserts one from any library or a .tbh file.
    void saveSelectionAsAssembly();
    void saveSelectionAsDevice(); // #31
    void insertAssembly();
    void addBuiltInConnector(); // #31
    void saveSelectionAsPremade(); // #16
    void showHelp(HelpDialog::Page page);
    // Offers unsaved work from sessions that ended unexpectedly. `quietIfNone` skips the
    // "nothing to recover" message (used at startup).
    void offerRecovery(bool quietIfNone);
    // The editor menu actions and zoom act on: the current tab, or in split view the canvas
    // that last had focus.
    bool layoutActive() const;
    CanvasView *currentCanvas() const;
    // Shows the schematic or layout editor (`m_schematic` or `m_layout`) in either view mode.
    void showEditor(QWidget *editor);
    // Puts the schematic and layout side by side (or stacked) in one tab, or back in their own tabs.
    void setSplitView(bool on);
    void setSplitStacked(bool stacked);
    // Gives the schematic and layout half of the split each.
    void equalizeSplit();
    // Outlines the toolbar and split view buttons. The colors come from the palette when
    // applied, so this runs again when the theme changes.
    void styleButtons();
    void syncToolbars();
    // Shows/hides, places and sizes the panels (and toolbars) as they were when the
    // application last closed; with Preferences > always show panels, shows all panels.
    void restorePanels();
    void savePanels();
    // Gives the Project panel back its width when the library leaves it.
    void libraryDockLeft();

    QWidget *pageWidget(Page page) const;
    QString pageTitle(Page page) const;
    // Back from its own window into its tab. `deferDelete`: delete the window later (it may
    // be in the middle of handling the event that asked for this).
    void returnPage(Page page, bool deferDelete);
    void insertPageTab(Page page);
    // The page the user is working in: the active page window's page, else the current tab
    // (the splitter in split view).
    QWidget *activePage() const;
    // Window menu: which pages are out, and per window the screen and full screen.
    void rebuildWindowMenu();
    // Which pages are in their own windows, where and how big, for the next start; restored
    // only when that screen is still connected.
    void savePageWindows();
    void restorePageWindows();

    Theme *m_theme;
    Document *m_document;
    // The parts libraries as last read (reloadLibraries()): the writable one is what Edit >
    // Parts Library edits and saves.
    libraryStore::LoadedLibraries m_libraries;
    SelectionModel *m_selection;
    SchematicView *m_schematic = nullptr;
    QWidget *m_schematicPage = nullptr; // sheet tabs + m_schematic
    SheetTabBar *m_sheetTabs = nullptr;
    LayoutEditor *m_layout = nullptr;
    PinoutView *m_pinouts = nullptr;
    BomView *m_bom = nullptr;
    QDockWidget *m_projectDock = nullptr;
    QDockWidget *m_libraryDock = nullptr;
    LibraryPanel *m_libraryPanel = nullptr; // null until first shown
    int m_projectWidth = 0;                 // without the library beside it
    bool m_panelsRestored = false;
    ProblemsPanel *m_problems = nullptr; // refreshed when Preferences change what is checked
    Highlighter *m_highlighter = nullptr;
    Autosave *m_autosave = nullptr;
    QLabel *m_autosaveStatus = nullptr; // "Autosaved 12:03" in the status bar
    QTabWidget *m_tabs = nullptr;
    // #32: over the pages when a file opens in other units than the user's preference.
    QWidget *createPartsBar();
    // Shows the bar if parts of the harness differ from the user's, unless they already have a
    // numbered copy of the file's; hides it when none do.
    void offerFileParts();
    // The open harness uses what the user just changed in their library, `before` to `after`.
    void useLibraryEdits(const Library &before, const Library &after);
    QWidget *createUnitsBar();
    void offerUnits();
    QFrame *m_partsBar = nullptr; // parts of the opened file differ from the user's library
    QLabel *m_partsText = nullptr;
    QFrame *m_unitsBar = nullptr;
    QLabel *m_unitsText = nullptr;
    QPushButton *m_unitsConvert = nullptr;
    QSplitter *m_splitter = nullptr;
    QAction *m_splitAction = nullptr;
    QToolButton *m_splitButton = nullptr;
    CanvasView *m_lastCanvas = nullptr;
    QToolBar *m_schematicBar = nullptr;
    QToolBar *m_layoutBar = nullptr;
    QLineEdit *m_find = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_viewMenu = nullptr;
    QTreeWidget *m_projectTree = nullptr;
    PropertiesPanel *m_properties = nullptr;
    QString m_wireStatus; // the status bar text for the selected wire, see showSelectionStatus()
    QMenu *m_windowMenu = nullptr;
    std::array<QAction *, 4> m_pageActions{};
    std::array<std::unique_ptr<PageWindow>, 4> m_pageWindows;
};

} // namespace tbh::app
