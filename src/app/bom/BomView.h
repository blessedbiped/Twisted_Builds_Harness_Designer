// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Preferences.h"
#include "bom/Bom.h"

#include <QWidget>

class QLabel;
class QTableWidget;

namespace tbh::app {

class Document;
class WireColorDelegate;

// The BOM tab: generated live from the model, one table per section, editable "other
// items" rows, and CSV export.
class BomView : public QWidget
{
    Q_OBJECT

public:
    explicit BomView(Document *document, QWidget *parent = nullptr);

    const bom::Bom &currentBom() const { return m_bom; }
    void exportCsv();
    // Writes the export without dialogs. `perSection`: `path` is a directory and files are
    // named "<base>-<section>.csv"; otherwise `path` is the file.
    bool writeCsv(const QString &path, bool perSection, const QString &baseName, QString *error) const;
    // Unticks every wire on the cut list; `confirm` asks first.
    void clearCutMarks(bool confirm = true);
    // Re-reads the preferences the tables use (wire color display).
    void applyPreferences();

signals:
    void wireActivated(const QString &wireId);

private:
    void scheduleRefresh();
    void refresh();
    // Cut List tab: check boxes, faded rows and length-changed flags from the cut marks,
    // and the summary line.
    void applyCutMarks();
    void setWireCut(int row, bool cut);
    // Row `row` of `table` in the wire's color (tinted rows) or plain, per the preference.
    void colorRow(QTableWidget *table, int row, int colorColumn, bool faded);
    void commitExtra(int row);
    void addExtra();
    void removeExtra();

    Document *m_document;
    bom::Bom m_bom;
    bool m_pending = false;
    bool m_filling = false;
    QLabel *m_summary;
    QLabel *m_cutSummary;
    QTableWidget *m_wires;
    QTableWidget *m_cutList;
    QTableWidget *m_cables;
    QTableWidget *m_sleeving;
    QTableWidget *m_parts;
    QTableWidget *m_extras;
    WireColorDelegate *m_colorDelegate;
    preferences::WireColorDisplay m_colorDisplay;
};

} // namespace tbh::app
