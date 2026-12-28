// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/FilePartsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

namespace tbh::app {

namespace {
enum Column { TypeColumn, PartColumn, FileColumn, MineColumn, ActionColumn, ColumnCount };
} // namespace

FilePartsDialog::FilePartsDialog(const std::vector<FilePart> &parts, const Library &user, int priceCount, Units units,
                                 QWidget *parent)
    : QDialog(parent)
    , m_count(parts.size())
    , m_table(new QTableWidget(0, ColumnCount, this))
    , m_prices(new QCheckBox(tr("Also save the %n price(s) in this file to my library", nullptr, priceCount), this))
{
    setWindowTitle(tr("Parts in This Harness"));
    resize(1000, 560);
    int same = 0, differing = 0, missing = 0;
    for (const FilePart &part : parts)
        ++(!part.mine ? missing : part.same ? same : differing);

    auto *intro = new QLabel(this);
    intro->setObjectName(QStringLiteral("filePartsIntro"));
    intro->setWordWrap(true);
    intro->setText(tr("This harness uses the parts in its own file, so it looks the same on every computer. Here you can "
                      "take them into your library.")
                   + QStringLiteral("<br><b>") + tr("%n part(s) differ from yours", nullptr, differing)
                   + QStringLiteral("</b>, ") + tr("%n are not in your library", nullptr, missing) + QStringLiteral(", ")
                   + tr("%n are the same (not listed)", nullptr, same) + u'.');

    m_table->setObjectName(QStringLiteral("filePartsTable"));
    m_table->setAccessibleName(tr("Parts in this harness"));
    m_table->setHorizontalHeaderLabels({tr("Type"), tr("Part"), tr("In this file"), tr("In my library"), tr("What to do")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->hide();
    m_table->setWordWrap(true);

    auto addRow = [&](size_t index) {
        const FilePart &part = parts[index];
        QStringList file, mine;
        if (part.mine) {
            for (const EntryDifference &d : entryDifferences(part.file, *part.mine, units)) {
                const QString none = tr("(none)");
                file << tr("%1: %2").arg(d.field, d.file.isEmpty() ? none : d.file);
                mine << tr("%1: %2").arg(d.field, d.mine.isEmpty() ? none : d.mine);
            }
            if (!part.savedAs.isEmpty())
                mine << tr("The file's is saved as %1").arg(part.savedAs);
        } else {
            // Everything the file says about it, against an entry that says nothing.
            const LibraryEntry blank = std::visit([](const auto &p) -> LibraryEntry { return std::decay_t<decltype(p)>{}; },
                                                  part.file);
            for (const EntryDifference &d : entryDifferences(part.file, blank, units))
                if (!d.file.isEmpty() && file.size() < 4)
                    file << tr("%1: %2").arg(d.field, d.file);
            mine << tr("Not in my library");
        }
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        const QString texts[] = {entryTypeName(part.file), entryName(part.file), file.join(u'\n'), mine.join(u'\n')};
        for (int column = 0; column < ActionColumn; ++column) {
            auto *item = new QTableWidgetItem(texts[column]);
            item->setToolTip(texts[column]);
            item->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
            m_table->setItem(row, column, item);
        }
        auto *choice = new QComboBox(m_table);
        choice->setAccessibleName(tr("What to do with %1").arg(entryName(part.file)));
        if (part.mine) {
            choice->addItem(tr("Use the file's here only"), int(FilePartAction::Leave));
            choice->addItem(tr("Use mine in this harness"), int(FilePartAction::UseMine));
            if (part.savedAs.isEmpty())
                choice->addItem(tr("Keep both: save it as %1").arg(entryName(numberedCopy(part.file, user).entry)),
                                int(FilePartAction::KeepBoth));
            choice->addItem(tr("Overwrite mine with the file's"), int(FilePartAction::Overwrite));
        } else {
            choice->addItem(tr("Use it here only"), int(FilePartAction::Leave));
            choice->addItem(tr("Add to my library"), int(FilePartAction::Add));
        }
        m_table->setCellWidget(row, ActionColumn, choice);
        m_rows.push_back(index);
        m_choices.push_back(choice);
        m_differs.push_back(part.mine.has_value());
    };
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].differs())
            addRow(i);
    for (size_t i = 0; i < parts.size(); ++i)
        if (!parts[i].mine)
            addRow(i);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->resizeColumnToContents(TypeColumn);
    m_table->resizeColumnToContents(PartColumn);
    m_table->setColumnWidth(FileColumn, 240);
    m_table->setColumnWidth(MineColumn, 240);
    int widest = 0;
    for (const QComboBox *choice : m_choices)
        widest = std::max(widest, choice->sizeHint().width());
    m_table->setColumnWidth(ActionColumn, widest + 4);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->resizeRowsToContents();

    auto *all = new QHBoxLayout;
    auto addAll = [&](const QString &label, const QString &name, bool forDiffering,
                      const std::vector<std::pair<QString, FilePartAction>> &choices) {
        auto *combo = new QComboBox(this);
        combo->setObjectName(name);
        auto *text = new QLabel(label, this);
        text->setBuddy(combo);
        combo->addItem(tr("Choose for each"));
        for (const auto &[choice, action] : choices)
            combo->addItem(choice, int(action));
        connect(combo, &QComboBox::activated, this, [this, combo, forDiffering](int index) {
            if (index > 0)
                setAll(forDiffering, FilePartAction(combo->itemData(index).toInt()));
        });
        // One changed by itself: no longer the same for all.
        for (size_t row = 0; row < m_choices.size(); ++row)
            if (m_differs[row] == forDiffering)
                connect(m_choices[row], &QComboBox::activated, combo, [combo] { combo->setCurrentIndex(0); });
        all->addWidget(text);
        all->addWidget(combo);
        const bool any = forDiffering ? differing > 0 : missing > 0;
        text->setVisible(any);
        combo->setVisible(any);
    };
    addAll(tr("All that &differ:"), QStringLiteral("allDiffering"), true,
           {{tr("Use the file's here only"), FilePartAction::Leave},
            {tr("Use mine in this harness"), FilePartAction::UseMine},
            {tr("Keep both: save as (1), (2)..."), FilePartAction::KeepBoth},
            {tr("Overwrite mine with the file's"), FilePartAction::Overwrite}});
    addAll(tr("All not in my &library:"), QStringLiteral("allMissing"), false,
           {{tr("Use here only"), FilePartAction::Leave}, {tr("Add to my library"), FilePartAction::Add}});
    all->addStretch();

    m_prices->setObjectName(QStringLiteral("saveFilePrices"));
    m_prices->setVisible(priceCount > 0);
    m_prices->setToolTip(tr("They take the place of your prices for the same parts. A price has no currency: check that "
                            "the sender uses yours."));
    auto *note = new QLabel(tr("A numbered copy such as DT04-2P (1) prints with that number on a BOM where you use it. "
                               "Undo takes back a change to this harness, not one to your library."),
                            this);
    note->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_table, 1);
    layout->addLayout(all);
    layout->addWidget(m_prices);
    layout->addWidget(note);
    layout->addWidget(buttons);
}

std::vector<FilePartAction> FilePartsDialog::actions() const
{
    std::vector<FilePartAction> actions(m_count, FilePartAction::Leave);
    for (size_t row = 0; row < m_rows.size(); ++row)
        actions[m_rows[row]] = FilePartAction(m_choices[row]->currentData().toInt());
    return actions;
}

bool FilePartsDialog::savePrices() const
{
    return m_prices->isChecked();
}

void FilePartsDialog::setAll(bool differing, FilePartAction action)
{
    for (size_t row = 0; row < m_choices.size(); ++row) {
        if (m_differs[row] != differing)
            continue;
        // One already saved as a numbered copy has no "keep both": it stays as it is here.
        const int index = m_choices[row]->findData(int(action));
        m_choices[row]->setCurrentIndex(std::max(index, 0));
    }
}

} // namespace tbh::app
