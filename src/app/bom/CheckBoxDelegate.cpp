// SPDX-License-Identifier: GPL-3.0-or-later
#include "bom/CheckBoxDelegate.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace tbh::app {

int CheckBoxDelegate::boxSize(int fontHeight)
{
    return std::max(13, int(std::lround(0.9 * fontHeight)));
}

void CheckBoxDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    const QWidget *widget = opt.widget;
    QStyle *style = widget ? widget->style() : QApplication::style();

    // The cell (background, selection, icon, tooltip) without the style's small box.
    const Qt::CheckState state = opt.checkState;
    opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
    const bool hasIcon = !opt.icon.isNull();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

    const int side = boxSize(opt.fontMetrics.height());
    QStyleOptionViewItem box(opt);
    // Centred, or after the warning icon when there is one.
    const int left = hasIcon ? opt.rect.left() + opt.decorationSize.width() + 8
                             : opt.rect.left() + (opt.rect.width() - side) / 2;
    box.rect = QRect(left, opt.rect.top() + (opt.rect.height() - side) / 2, side, side);
    box.state &= ~(QStyle::State_On | QStyle::State_Off | QStyle::State_NoChange);
    box.state |= state == Qt::Checked ? QStyle::State_On
                 : state == Qt::PartiallyChecked ? QStyle::State_NoChange
                                                 : QStyle::State_Off;
    style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &box, painter, widget);
}

QSize CheckBoxDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    const int side = boxSize(opt.fontMetrics.height());
    const int iconWidth = opt.icon.isNull() ? 0 : opt.decorationSize.width() + 8;
    return QSize(iconWidth + side + 12, std::max(side + 4, QStyledItemDelegate::sizeHint(option, index).height()));
}

bool CheckBoxDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                                   const QModelIndex &index)
{
    if (!(index.flags() & Qt::ItemIsUserCheckable) || !(index.flags() & Qt::ItemIsEnabled))
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        // Taken so a double-click does not open anything; the release toggles.
        return static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton
               && option.rect.contains(static_cast<QMouseEvent *>(event)->position().toPoint());
    case QEvent::MouseButtonRelease: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton || !option.rect.contains(mouse->position().toPoint()))
            return false;
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        return model->setData(index, checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    }
    default:
        // Keyboard (Space / Select) as usual.
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }
}

} // namespace tbh::app
