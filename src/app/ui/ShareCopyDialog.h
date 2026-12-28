// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bom/SharedCopy.h"

#include <QDialog>

class QCheckBox;

namespace tbh::app {

// File > Save Copy for Sharing: what the copy carries. Remembered for the next one, except the
// prices, which are off each time.
class ShareCopyDialog : public QDialog
{
    Q_OBJECT

public:
    // `partCount`, `priceCount`: what the harness has to share.
    ShareCopyDialog(int partCount, int priceCount, QWidget *parent = nullptr);

    bom::SharedCopyOptions options() const;
    void accept() override;

private:
    QCheckBox *m_prices;
    QCheckBox *m_notes;
    QCheckBox *m_author;
    QCheckBox *m_tools;
    QCheckBox *m_pictures;
};

} // namespace tbh::app
