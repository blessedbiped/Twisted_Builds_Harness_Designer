// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStyledItemDelegate>

namespace tbh::app {

// A check box column whose box grows with the table's text size and whose whole cell is
// the click target, so wires can be ticked off on a large screen or a touchscreen across
// the bench. Space toggles the current cell as usual.
class CheckBoxDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;

    // Side of the box for text of font height `fontHeight`: 0.9 of it, at least 13 px.
    static int boxSize(int fontHeight);
};

} // namespace tbh::app
