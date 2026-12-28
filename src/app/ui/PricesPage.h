// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "model/Harness.h"

#include <QWidget>

class QCheckBox;
class QLineEdit;
class QTableWidget;

namespace tbh::app {

// The parts library's Prices tab (#7): every part, wire gauge and sleeving size with a blank to
// type what it costs. Prices stay in the library; only a copy saved for sharing carries them.
class PricesPage : public QWidget
{
    Q_OBJECT

public:
    enum Column { Kind, Name, Description, Price, Per, MinQuantity, Date, ColumnCount };

    explicit PricesPage(QWidget *parent = nullptr);

    // Lists `library`'s entries, then prices of things it does not hold (a splice, a cable).
    void load(const Library &library);
    // As edited.
    const std::vector<PartPrice> &prices() const { return m_library.prices; }

private:
    void addRow(PriceKind kind, const QString &key, const QString &kindText, const QString &name, const QString &description);
    void showPrice(int row);
    void commit(int row, int column);
    void applyFilter();

    Library m_library; // only its prices change here
    bool m_filling = false;
    QLineEdit *m_filter;
    QCheckBox *m_blankOnly;
    QTableWidget *m_table;
};

// Text in a price box: empty gives `price` no value; false when it is not a price.
bool readPrice(const QString &text, std::optional<double> *price);

} // namespace tbh::app
