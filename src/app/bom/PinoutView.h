// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Preferences.h"
#include "bom/BuildSheets.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace tbh::app {

class Document;
class IdentDelegate;
class PictureView;
class SelectionModel;
class WireColorDelegate;

// The Pinouts tab (#41): pick a connector (or splice) and see its picture, part and every pin
// with its wire, as the printed pinout sheets list them. Read-only: it shows what the schematic
// says and follows every edit there. Only the connector's picture is added here.
class PinoutView : public QWidget
{
    Q_OBJECT

public:
    enum Column { Pin, Circuit, Wire, CircuitId, Color, Gauge, Cable, GoesTo, Terminal, Seal, Idents, Notes,
                  ColumnCount };

    PinoutView(Document *document, SelectionModel *selection, QWidget *parent = nullptr);

    // The connector or splice shown; empty if the harness has none.
    QString currentItemId() const;
    void setCurrentItem(const QString &id);

    // Re-reads the preferences the table uses (wire color display).
    void applyPreferences();

    // In a window of its own the tab has a text size of its own, as the BOM does.
    void setOwnWindow(bool own);
    int textPointSize() const;
    // 0 = the application's font size. Saved.
    void setTextPointSize(int points);
    void zoomText(int steps);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    // A row was double-clicked: show it on the schematic. `pinId` is empty for a splice, `wireId`
    // for a pin without a wire.
    void rowActivated(const QString &itemId, const QString &pinId, const QString &wireId);

private:
    void scheduleRefresh();
    void refresh();
    void showTable();
    void followSelection();
    void applyTextSize();
    int savedTextSize() const;

    Document *m_document;
    SelectionModel *m_selection;
    std::vector<bom::PinoutTable> m_tables; // one per list row
    bool m_pending = false;
    bool m_ownWindow = false;
    int m_wheelRemainder = 0;
    preferences::WireColorDisplay m_colorDisplay;
    QLabel *m_summary;
    QComboBox *m_textSize;
    QListWidget *m_list;
    QLabel *m_title;
    QLabel *m_part;
    PictureView *m_picture;
    QPushButton *m_addPicture;
    QTableWidget *m_table;
    QLabel *m_notes;
    WireColorDelegate *m_colorDelegate;
    IdentDelegate *m_identDelegate;
};

} // namespace tbh::app
