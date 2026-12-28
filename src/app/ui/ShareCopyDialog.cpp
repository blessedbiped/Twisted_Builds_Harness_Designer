// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ShareCopyDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace tbh::app {

namespace {
constexpr auto kNotesKey = "share/notes";
constexpr auto kAuthorKey = "share/author";
constexpr auto kToolsKey = "share/tools";
constexpr auto kPicturesKey = "share/pictures";
} // namespace

ShareCopyDialog::ShareCopyDialog(int partCount, int priceCount, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Save Copy for Sharing"));
    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Saves a separate harness file to send to someone. Your own file stays as it is. The copy "
                                "carries the %n library part(s) this harness uses, not your whole library.",
                                nullptr, partCount),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    layout->addWidget(new QLabel(tr("Include:"), this));
    const QSettings settings;
    auto add = [&](const QString &text, const char *name, const char *key, const QString &toolTip) {
        auto *box = new QCheckBox(text, this);
        box->setObjectName(QLatin1StringView(name));
        box->setChecked(key && settings.value(QLatin1StringView(key), true).toBool());
        box->setToolTip(toolTip);
        layout->addWidget(box);
        return box;
    };
    m_prices = add(tr("&Prices (%1 found)").arg(priceCount), "sharePrices", nullptr,
                   tr("What the parts of this harness cost you, from your library. Off every time. A price has no "
                      "currency: tell the other person which one you use."));
    m_prices->setEnabled(priceCount > 0);
    m_notes = add(tr("&Notes"), "shareNotes", kNotesKey,
                  tr("Notes on the drawings and on connectors, pins, cables, labels and BOM items. Outlines and the "
                     "harness description stay."));
    m_author = add(tr("&Author and revision history"), "shareAuthor", kAuthorKey, tr("The current revision itself stays"));
    m_tools = add(tr("Crimp &tools"), "shareTools", kToolsKey, tr("The crimper, locator and other tools of each terminal"));
    m_pictures = add(tr("P&ictures"), "sharePictures", kPicturesKey,
                     tr("Connector photos and pictures in the layout, which then shows the plain connector symbol"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Save)->setText(tr("&Save Copy..."));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addStretch();
    layout->addWidget(buttons);
}

bom::SharedCopyOptions ShareCopyDialog::options() const
{
    return {m_prices->isChecked(), m_notes->isChecked(), m_author->isChecked(), m_tools->isChecked(), m_pictures->isChecked()};
}

void ShareCopyDialog::accept()
{
    QSettings settings;
    settings.setValue(QLatin1StringView(kNotesKey), m_notes->isChecked());
    settings.setValue(QLatin1StringView(kAuthorKey), m_author->isChecked());
    settings.setValue(QLatin1StringView(kToolsKey), m_tools->isChecked());
    settings.setValue(QLatin1StringView(kPicturesKey), m_pictures->isChecked());
    QDialog::accept();
}

} // namespace tbh::app
