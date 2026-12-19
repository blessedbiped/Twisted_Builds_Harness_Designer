// SPDX-License-Identifier: GPL-3.0-or-later
#include "bom/WireColorDelegate.h"

#include "ui/WireColors.h"

#include <QApplication>
#include <QPainter>
#include <QPen>

#include <cmath>

namespace tbh::app {

namespace {
// Gap on each side of the swatch, as a fraction of the font height.
constexpr double kGap = 0.3;
} // namespace

QRectF WireColorDelegate::swatchRect(const QRect &cell, int fontHeight)
{
    // 0.7 of the font height tall, twice as wide as tall, centred on the row.
    const double height = 0.7 * fontHeight;
    const double width = 2.0 * height;
    return QRectF(cell.left() + kGap * fontHeight, cell.center().y() + 0.5 - height / 2, width, height);
}

bool WireColorDelegate::hasSwatch(const QModelIndex &index) const
{
    return m_shown && wireColor(index.data(kWireBaseColorRole).toString()).isValid();
}

void WireColorDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!hasSwatch(index)) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();

    // Background, selection and focus over the whole cell, without text.
    QStyleOptionViewItem background(opt);
    background.text.clear();
    background.features &= ~QStyleOptionViewItem::HasDisplay;
    background.icon = QIcon();
    background.features &= ~QStyleOptionViewItem::HasDecoration;
    style->drawControl(QStyle::CE_ItemViewItem, &background, painter, widget);

    const int fontHeight = opt.fontMetrics.height();
    const QRectF swatch = swatchRect(opt.rect, fontHeight);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    paintWireSwatch(*painter, swatch, index.data(kWireBaseColorRole).toString(),
                    index.data(kWireStripeColorRole).toString(), QPen(opt.palette.color(QPalette::Text), 1));
    painter->restore();

    // The text beside it.
    QStyleOptionViewItem text(opt);
    text.rect.setLeft(int(std::ceil(swatch.right() + kGap * fontHeight)));
    text.state &= ~QStyle::State_HasFocus;
    text.backgroundBrush = Qt::NoBrush;
    style->drawControl(QStyle::CE_ItemViewItem, &text, painter, widget);
}

QSize WireColorDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    if (hasSwatch(index)) {
        const int fontHeight = option.fontMetrics.height();
        // +2: the text's left edge is rounded up in paint().
        size.rwidth() += int(std::ceil(swatchRect(QRect(0, 0, 1, fontHeight), fontHeight).width() + 2 * kGap * fontHeight)) + 2;
    }
    return size;
}

} // namespace tbh::app
