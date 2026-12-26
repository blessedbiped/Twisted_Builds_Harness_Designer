// SPDX-License-Identifier: GPL-3.0-or-later
#include "bom/Cost.h"

#include "model/Library.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace tbh::bom {

namespace {
// Translation context for this file (picked up by lupdate).
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::bom::Cost)
};

constexpr double kMmPerFoot = 304.8;
constexpr double kMmPerMeter = 1000.0;

// To the cent, halves up: 0.125 -> 0.13. The small addition is for halves that binary numbers
// hold a hair low (1.005).
double toCents(double amount)
{
    return std::floor(amount * 100.0 + 0.5 + 1e-7) / 100.0;
}

QString gaugeName(const Gauge &g)
{
    return csvNumber(g.value, 3) + (g.system == GaugeSystem::Awg ? QStringLiteral(" AWG") : QStringLiteral(" mm2"));
}
} // namespace

CostSheet costSheet(const Bom &bom, const Library &library)
{
    CostSheet sheet;
    const ItemNumbers items = itemNumbers(bom);
    auto add = [&](CostLine line) {
        if (const PartPrice *price = library.price(line.kind, line.key)) {
            line.price = price->price;
            line.minQuantity = line.perLength ? 1 : price->minQuantity;
            line.priceDate = price->date;
            line.cost = toCents(price->price * (line.perLength ? line.quantity / kMmPerMeter : line.quantity));
            sheet.total += *line.cost;
        } else {
            ++sheet.withoutPrice;
        }
        if (line.piecesWithoutLength > 0)
            ++sheet.withoutLength;
        sheet.lines.push_back(std::move(line));
    };
    for (CsvSection section : kPrintedBomSections) {
        switch (section) {
        case CsvSection::Parts:
            for (size_t i = 0; i < bom.parts.size(); ++i) {
                const PartLine &p = bom.parts[i];
                CostLine line;
                line.item = items.parts[i];
                line.category = partCategoryName(p.category);
                line.name = p.partNumber.isEmpty() ? Tr::tr("(no part number)") : p.partNumber;
                line.description = p.description;
                line.quantity = p.quantity;
                line.key = p.partNumber;
                add(std::move(line));
            }
            break;
        case CsvSection::Wires:
            for (size_t i = 0; i < bom.wires.size(); ++i) {
                const WireLine &w = bom.wires[i];
                CostLine line;
                line.item = items.wires[i];
                line.category = Tr::tr("Wire");
                line.name = (gaugeName(w.gauge) + u' ' + (w.wireTypeName.isEmpty() ? w.wireTypeId : w.wireTypeName)).trimmed();
                line.description = w.stripeColor.isEmpty() ? w.baseColor : w.baseColor + u'/' + w.stripeColor;
                line.perLength = true;
                line.quantity = w.lengthWithWasteMm;
                line.kind = PriceKind::Wire;
                line.key = wirePriceKey(w.wireTypeId, w.gauge);
                line.piecesWithoutLength = w.piecesWithoutLength;
                add(std::move(line));
            }
            break;
        case CsvSection::Cables:
            for (size_t i = 0; i < bom.cables.size(); ++i) {
                const CableLine &c = bom.cables[i];
                CostLine line;
                line.item = items.cables[i];
                line.category = cableKindName(c.kind);
                line.name = c.partNumber.isEmpty() ? Tr::tr("(no part number)") : c.partNumber;
                line.description = c.references.join(QStringLiteral(", "));
                line.perLength = true;
                line.quantity = c.lengthWithWasteMm;
                line.kind = PriceKind::Cable;
                line.key = c.partNumber;
                line.piecesWithoutLength = c.piecesWithoutLength;
                add(std::move(line));
            }
            break;
        case CsvSection::Sleeving:
            for (size_t i = 0; i < bom.sleeving.size(); ++i) {
                const SleevingLine &s = bom.sleeving[i];
                CostLine line;
                line.item = items.sleeving[i];
                line.category = Tr::tr("Sleeving");
                line.name = (s.family + u' ' + s.sizeLabel).trimmed();
                line.perLength = true;
                line.quantity = s.lengthWithWasteMm;
                line.kind = PriceKind::Sleeving;
                // Tape and the like typed on a splice has no library entry: kept by its text.
                line.key = !s.sleevingId.isEmpty() ? s.sleevingId : s.known ? QStringLiteral("text:") + s.family : QString();
                add(std::move(line));
            }
            break;
        case CsvSection::Extras:
            for (size_t i = 0; i < bom.extras.size(); ++i) {
                const BomExtra &e = bom.extras[i];
                CostLine line;
                line.item = items.extras[i];
                line.category = Tr::tr("Other item");
                const QString number = e.partNumber.trimmed();
                line.name = number.isEmpty() ? e.description : number;
                line.description = number.isEmpty() ? e.notes : e.description;
                line.quantity = e.quantity;
                line.unit = e.unit;
                line.kind = number.isEmpty() ? PriceKind::Item : PriceKind::Part;
                line.key = number.isEmpty() ? e.description.trimmed() : number;
                add(std::move(line));
            }
            break;
        default:
            break;
        }
    }
    sheet.total = toCents(sheet.total);
    return sheet;
}

double pricePerShownLength(double perMeter, Units units)
{
    return units == Units::Inches ? perMeter * kMmPerFoot / kMmPerMeter : perMeter;
}

double pricePerMeter(double perShownLength, Units units)
{
    return units == Units::Inches ? perShownLength * kMmPerMeter / kMmPerFoot : perShownLength;
}

QString priceLengthUnit(Units units)
{
    return units == Units::Inches ? Tr::tr("ft") : Tr::tr("m");
}

QString unitPriceText(double price, const QLocale &locale)
{
    int decimals = 4;
    while (decimals > 2 && std::abs(price * std::pow(10, decimals - 1) - std::round(price * std::pow(10, decimals - 1))) < 1e-6)
        --decimals;
    return locale.toString(price, 'f', decimals);
}

QString moneyText(double amount, const QLocale &locale)
{
    return locale.toString(amount, 'f', 2);
}

QString costNote(const CostLine &line)
{
    QStringList notes;
    if (line.piecesWithoutLength > 0)
        notes << Tr::tr("%n piece(s) without a length: not included", nullptr, line.piecesWithoutLength);
    if (!line.price)
        notes << (line.key.isEmpty() ? Tr::tr("No part number") : Tr::tr("No price"));
    else if (line.minQuantity > line.quantity)
        notes << Tr::tr("Price is for buying %1 or more").arg(line.minQuantity);
    return notes.join(QStringLiteral("; "));
}

QString costMissingText(const CostSheet &sheet)
{
    QStringList parts;
    if (sheet.withoutPrice)
        parts << Tr::tr("%n line(s) without a price are not in the total.", nullptr, sheet.withoutPrice);
    if (sheet.withoutLength)
        parts << Tr::tr("%n line(s) have pieces without a length, which are not in the total.", nullptr, sheet.withoutLength);
    return parts.join(u' ');
}

std::vector<QStringList> costRows(const CostSheet &sheet, Units units, const QLocale &locale)
{
    std::vector<QStringList> rows;
    rows.push_back({Tr::tr("Item"), Tr::tr("Category"), Tr::tr("Part"), Tr::tr("Description"), Tr::tr("Quantity"),
                    Tr::tr("Unit"), Tr::tr("Unit price"), Tr::tr("Cost"), Tr::tr("Price from"), Tr::tr("Note")});
    const double mmPerUnit = units == Units::Inches ? kMmPerFoot : kMmPerMeter;
    for (const CostLine &l : sheet.lines) {
        const double quantity = l.perLength ? l.quantity / mmPerUnit : l.quantity;
        QString text = locale.toString(quantity, 'f', l.perLength ? 2 : 3);
        if (!l.perLength) { // 4, 1.5
            text = locale.toString(quantity, 'g', 12);
        }
        rows.push_back({QString::number(l.item), l.category, l.name, l.description, text,
                        l.perLength ? priceLengthUnit(units) : l.unit.isEmpty() ? Tr::tr("ea") : l.unit,
                        l.price ? unitPriceText(l.perLength ? pricePerShownLength(*l.price, units) : *l.price, locale) : QString(),
                        l.cost ? moneyText(*l.cost, locale) : QString(), l.priceDate, costNote(l)});
    }
    return rows;
}

QString costToCsv(const CostSheet &sheet, Units units, const QString &currency)
{
    std::vector<QStringList> rows = costRows(sheet, units);
    if (!currency.isEmpty())
        for (int column : {6, 7})
            rows.front()[column] += QStringLiteral(" (%1)").arg(currency);
    QString csv;
    for (const QStringList &row : rows)
        csv += csvRow(row);
    csv += csvRow({QString(), QString(), Tr::tr("Total"), QString(), QString(), QString(), QString(), moneyText(sheet.total),
                   QString(), costMissingText(sheet)});
    return csv;
}

std::optional<double> parsePrice(const QString &text)
{
    // The number between the currency's signs or code ("USD", "kr"); words or two numbers are
    // no price.
    static const QRegularExpression number(
        QStringLiteral("^[^\\d.,\\-\\p{L}]*\\p{L}{0,3}[^\\d.,\\-\\p{L}]*((?:\\d[\\d.,]*)|(?:[.,]\\d+))"
                       "[^\\d.,\\-\\p{L}]*\\p{L}{0,3}[^\\d.,\\-\\p{L}]*$"));
    const QRegularExpressionMatch match = number.match(text.simplified().remove(u'\u00a0'));
    if (!match.hasMatch())
        return std::nullopt;
    QString digits = match.captured(1);
    const qsizetype point = digits.lastIndexOf(u'.'), comma = digits.lastIndexOf(u',');
    if (point >= 0 && comma >= 0) { // both: the last one is the decimal point
        digits.remove(point > comma ? u',' : u'.');
        digits.replace(u',', u'.');
    } else if (comma >= 0) {
        if (digits.count(u',') > 1)
            digits.remove(u','); // 1,234,567
        else if (digits.size() - comma == 4 && comma > 0 && digits.left(comma) != u"0")
            return std::nullopt; // 1,234: a thousand and more, or one and a bit?
        else
            digits.replace(u',', u'.');
    }
    bool ok = false;
    const double price = QLocale::c().toDouble(digits, &ok);
    return ok && std::isfinite(price) ? std::optional(price) : std::nullopt;
}

} // namespace tbh::bom
