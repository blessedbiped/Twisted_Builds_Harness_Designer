// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

class QComboBox;

namespace tbh::app {

// Shared helpers so every text size picker (BOM tab, Preferences) offers the same sizes.
// Item data is the size in points; 0 is "Default", the application's font size.

// The sizes offered, in points, smallest first.
const std::vector<int> &textSizeChoices();
// The application's font size in points (10 if it is set in pixels).
int defaultTextPointSize();
// Fills `combo` with "Default (N pt)" and every choice.
void fillTextSizeCombo(QComboBox *combo);
// Selects `points` (0 = Default). A size that is not a choice is added in order.
void setComboTextSize(QComboBox *combo, int points);
// The selected size; 0 = Default.
int comboTextSize(const QComboBox *combo);
// The choice `steps` places larger (steps > 0) or smaller than `points`, stopping at the
// ends of the list; `points` need not be a choice.
int steppedTextSize(int points, int steps);

} // namespace tbh::app
