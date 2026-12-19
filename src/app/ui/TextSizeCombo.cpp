// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/TextSizeCombo.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>

#include <algorithm>

namespace tbh::app {

namespace {
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::app::TextSizeCombo)
};
} // namespace

const std::vector<int> &textSizeChoices()
{
    static const std::vector<int> choices{8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 40, 48};
    return choices;
}

int defaultTextPointSize()
{
    const int points = QApplication::font().pointSize();
    return points > 0 ? points : 10;
}

void fillTextSizeCombo(QComboBox *combo)
{
    combo->clear();
    combo->addItem(Tr::tr("Default (%1 pt)").arg(defaultTextPointSize()), 0);
    for (int points : textSizeChoices())
        combo->addItem(Tr::tr("%1 pt").arg(points), points);
}

void setComboTextSize(QComboBox *combo, int points)
{
    int index = combo->findData(points);
    if (index < 0) {
        // Sizes from an older setting: listed where they belong.
        index = 1;
        while (index < combo->count() && combo->itemData(index).toInt() < points)
            ++index;
        combo->insertItem(index, Tr::tr("%1 pt").arg(points), points);
    }
    combo->setCurrentIndex(index);
}

int comboTextSize(const QComboBox *combo)
{
    return combo->currentData().toInt();
}

int steppedTextSize(int points, int steps)
{
    const std::vector<int> &choices = textSizeChoices();
    int result = points;
    for (; steps > 0; --steps) {
        const auto next = std::upper_bound(choices.begin(), choices.end(), result);
        result = next == choices.end() ? choices.back() : *next;
    }
    for (; steps < 0; ++steps) {
        const auto first = std::lower_bound(choices.begin(), choices.end(), result);
        result = first == choices.begin() ? choices.front() : *(first - 1);
    }
    return result;
}

} // namespace tbh::app
