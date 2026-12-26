// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// What it costs to build one harness (#7): the bill of materials times the unit prices in the
// parts library. A line without a price is never counted as free: the sheet says how many
// lines the total leaves out.

#include "bom/BomCsv.h"

namespace tbh::bom {

struct CostLine
{
    int item = 0;       // the printed BOM's item number (itemNumbers())
    QString category;   // "Terminal", "Wire", "Sleeving", "Other item"
    QString name;       // part number, or what the wire / sleeving is
    QString description;
    bool perLength = false; // `quantity` is a length in mm, with waste; the price is per meter
    double quantity = 0;
    QString unit;       // other items: their own unit ("ea", "hr"); else empty
    // Where its price is kept (Library::price()). Empty key: nothing to keep one by, such as a
    // terminal without a part number.
    PriceKind kind = PriceKind::Part;
    QString key;
    std::optional<double> price; // per piece / unit, or per meter
    std::optional<double> cost;  // to the cent, so the lines add up to the total
    int minQuantity = 1;         // the price is for buying at least this many (pieces only)
    QString priceDate;
    int piecesWithoutLength = 0; // not in `quantity`, so not in the cost
};

struct CostSheet
{
    std::vector<CostLine> lines; // the printed BOM's lines, in its order
    double total = 0;            // of the lines with a price
    int withoutPrice = 0;
    int withoutLength = 0; // lines with pieces that have no length yet
    // Every line has a price and a length.
    bool complete() const { return withoutPrice == 0 && withoutLength == 0; }
};

CostSheet costSheet(const Bom &bom, const Library &library);

// Prices by length are kept per meter and shown per foot (inches) or per meter (mm, cm).
double pricePerShownLength(double perMeter, Units units);
double pricePerMeter(double perShownLength, Units units);
// "ft" or "m".
QString priceLengthUnit(Units units);
// 1.5 -> "1.50", 0.2244 -> "0.2244", 0.21 -> "0.21": at least cents, at most 4 decimals.
QString unitPriceText(double price, const QLocale &locale = QLocale::c());
// "1,234.50" in `locale`.
QString moneyText(double amount, const QLocale &locale = QLocale::c());

// What a line's Note says: pieces without a length, a price for a larger quantity, or none.
QString costNote(const CostLine &line);
// "Total for 41 of 43 lines: 2 lines have no price." and the like; empty when complete.
QString costMissingText(const CostSheet &sheet);

// The header row, then a row per line, as text for the CSV and the printed sheet (numbers in
// `locale`). Without the total.
std::vector<QStringList> costRows(const CostSheet &sheet, Units units, const QLocale &locale = QLocale::c());
// With a total row. `currency` goes in the headers: "Cost ($)".
QString costToCsv(const CostSheet &sheet, Units units, const QString &currency);

// A typed or imported price: "$1.66", "0.22443", "1,234.50", "1,66 €". nullopt when there is
// none, or when it can be read two ways ("1,234").
std::optional<double> parsePrice(const QString &text);

} // namespace tbh::bom
