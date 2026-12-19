// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QStringList>

class QPainter;
class QPen;
class QRectF;

namespace tbh::app {

// Standard wire color codes (e.g. "BLK", "LT GRN") in display order.
QStringList standardWireColorCodes();
// Translated display name for a code, e.g. "Black".
QString wireColorName(const QString &code);
// Render color for a stored value: a standard code or "#rrggbb". Invalid -> QColor().
QColor wireColor(const QString &value);

// Paints a wire color swatch in `box`: the base color outlined with `outline`, and the stripe
// (if any) as a band across the middle third. Returns false (paints nothing) when `base` is
// not a color.
bool paintWireSwatch(QPainter &painter, const QRectF &box, const QString &base, const QString &stripe,
                     const QPen &outline);

// Row background for a wire of color `wire` on a table whose background is `background`:
// 45% wire color, 55% background, so the color reads from across the room and text stays
// legible.
QColor wireRowTint(const QColor &wire, const QColor &background);
// Black or white, whichever is easier to read on `background` (relative luminance).
QColor readableTextOn(const QColor &background);

} // namespace tbh::app
