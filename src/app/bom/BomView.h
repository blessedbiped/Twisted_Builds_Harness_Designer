// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Preferences.h"
#include "bom/Bom.h"
#include "bom/Cost.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QTableWidget;
class QTabWidget;

namespace tbh::app {

class CheckBoxDelegate;
class Document;
class IdentDelegate;
class WireColorDelegate;

// The BOM tab: generated live from the model, one table per section, editable "other
// items" rows, and CSV export.
class BomView : public QWidget
{
    Q_OBJECT

public:
    explicit BomView(Document *document, QWidget *parent = nullptr);

    const bom::Bom &currentBom() const { return m_bom; }
    enum CostColumn { CostItem, CostCategory, CostPart, CostDescription, CostQuantity, CostUnit, CostPrice, CostCost,
                      CostDate, CostNote, CostColumnCount };
    bool writeCostCsv(const QString &path, QString *error) const;
    void exportCsv();
    // Writes the export without dialogs, in `units` (the harness's own if empty). `perSection`: `path` is a directory and files are
    // named "<base>-<section>.csv"; otherwise `path` is the file.
    bool writeCsv(const QString &path, bool perSection, const QString &baseName, QString *error,
                  std::optional<Units> units = {}) const;
    // Unticks every wire on the cut list; `confirm` asks first.
    void clearCutMarks(bool confirm = true);
    // Re-reads the preferences the tables use (wire color display, text size).
    void applyPreferences();
    // The printed cut list's columns (PdfExportOptions::cutListColumns) from the Cut List tab:
    // in the tab's order if the user moved columns, without the columns they hid; empty when
    // the tab's columns are as they come (the printed default).
    QStringList cutListPrintColumns() const;

    // #32: the units the Cut List tab shows, prints and exports its lengths in, e.g. mm for a
    // cutting machine: the harness's own unless the user picked others there (remembered).
    Units cutListUnits() const;
    void setCutListUnits(std::optional<Units> units);
    // The wire cut list as CSV, in cutting order and in cutListUnits().
    bool writeCutListCsv(const QString &path, QString *error) const;

    // Which text size preference this view uses: the main window's BOM, or a BOM in a window
    // of its own. Default: main window.
    enum class TextSizeSetting { MainWindow, OwnWindow };
    TextSizeSetting textSizeSetting() const { return m_textSizeSetting; }
    void setTextSizeSetting(TextSizeSetting setting);
    // Point size the tables are drawn at now.
    int textPointSize() const;
    // Draws the tables at `points` (0 = the application's font size) and saves it to this
    // view's preference. The Text size drop-down on the tab does this.
    void setTextPointSize(int points);
    // The next size on the drop-down's list, larger (steps > 0) or smaller. Ctrl+wheel over a
    // table, and View > Zoom In / Out while the BOM is shown.
    void zoomText(int steps);
    // Back to the application's font size (View > Zoom to Fit while the BOM is shown).
    void resetTextSize();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    // A price typed on the Cost tab, for the parts library; `price` empty: taken out.
    void priceEdited(tbh::PriceKind kind, const QString &key, std::optional<double> price);
    void wireActivated(const QString &wireId);
    // The Cut List tab's Print... and Export PDF... buttons; the main window asks for the
    // printer or file.
    void printCutListRequested();
    void exportCutListRequested();

private:
    void scheduleRefresh();
    void refreshCost();
    void exportCostCsv();
    void exportCutListCsv();
    // The BOM with every length, and the rounding of cut lengths, in `units`.
    bom::Bom bomIn(Units units) const;
    QString exportBaseName() const;
    // #33: goes to the next line marked with a warning, on its tab, and says what it lacks.
    void showNextFlagged();
    int tabOf(const QTableWidget *table) const;
    struct FlaggedRow
    {
        QTableWidget *table;
        int row;
        int column; // the marked cell
    };
    std::vector<FlaggedRow> m_flagged;
    int m_shownFlagged = -1;
    void refresh();
    // Cut List tab: check boxes, faded rows and length-changed flags from the cut marks,
    // and the summary line.
    void applyCutMarks();
    void setWireCut(int row, bool cut);
    // Row `row` of `table` in the wire's color (tinted rows) or plain, per the preference.
    void colorRow(QTableWidget *table, int row, int colorColumn, bool faded);
    // Fonts, row heights and column widths for the current text size.
    void applyTextSize();
    // The saved size for this view (0 = default).
    int savedTextSize() const;
    std::vector<QTableWidget *> tables() const;
    void commitExtra(int row);
    void addExtra();
    void removeExtra();

    Document *m_document;
    bom::Bom m_bom;
    bool m_pending = false;
    bool m_filling = false;
    QLabel *m_summary;
    QLabel *m_cutSummary;
    QComboBox *m_cutUnits;
    QComboBox *m_textSize;
    QTableWidget *m_wires;
    QTableWidget *m_cutList;
    QTableWidget *m_supplied; // #16: pre-made wires, not cut (hidden when none)
    QTableWidget *m_spliceCoverings; // Phase 12: pieces over splices (hidden when none)
    QTableWidget *m_cables;
    QTableWidget *m_sleeving;
    QTableWidget *m_parts;
    QTableWidget *m_extras;
    QTableWidget *m_tools; // #27: as the Suggested Tooling sheet
    QTableWidget *m_cost; // #7: the cost sheet
    QLabel *m_costSummary;
    bom::CostSheet m_costSheet; // m_cost's rows
    QTabWidget *m_tabs;
    WireColorDelegate *m_colorDelegate;
    IdentDelegate *m_identDelegate;
    CheckBoxDelegate *m_checkDelegate;
    preferences::WireColorDisplay m_colorDisplay;
    TextSizeSetting m_textSizeSetting = TextSizeSetting::MainWindow;
    int m_wheelRemainder = 0; // angle delta not yet turned into a step (touchpads)
};

} // namespace tbh::app
