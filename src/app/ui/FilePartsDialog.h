// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "model/FileParts.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QTableWidget;

namespace tbh::app {

// The parts the open harness file carries, beside the user's own library: those that differ,
// side by side, and those the library has not got, each with what to do about it.
class FilePartsDialog : public QDialog
{
    Q_OBJECT

public:
    // `parts`: fileParts(). `user`: every library merged, for the numbers copies get.
    // `priceCount`: prices in the file.
    FilePartsDialog(const std::vector<FilePart> &parts, const Library &user, int priceCount, Units units,
                    QWidget *parent = nullptr);

    // One per part given, in that order; for applyFilePartActions().
    std::vector<FilePartAction> actions() const;
    bool savePrices() const;

private:
    // A choice for every row that has it.
    void setAll(bool differing, FilePartAction action);

    size_t m_count;
    std::vector<size_t> m_rows; // the part each table row shows
    std::vector<QComboBox *> m_choices; // by row
    std::vector<bool> m_differs;        // by row
    QTableWidget *m_table;
    QCheckBox *m_prices;
};

} // namespace tbh::app
