// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStyledItemDelegate>

namespace tbh::app {

// Item data roles the delegate reads: the stored wire color values (standard code or
// "#rrggbb"; stripe empty for none).
inline constexpr int kWireBaseColorRole = Qt::UserRole + 10;
inline constexpr int kWireStripeColorRole = Qt::UserRole + 11;

// Color column of the BOM wire tables: a swatch of the wire's base color with its stripe,
// sized to the text, in front of the color text. Cells without a known base color, or all
// cells while swatches are off, draw as plain text.
class WireColorDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    bool swatchesShown() const { return m_shown; }
    void setSwatchesShown(bool shown) { m_shown = shown; }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    // Where the swatch goes in a cell `cell` drawn with font height `fontHeight`.
    static QRectF swatchRect(const QRect &cell, int fontHeight);

private:
    bool hasSwatch(const QModelIndex &index) const;

    bool m_shown = true;
};

} // namespace tbh::app
