// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Format.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>

#include <cmath>

namespace tbh::app {

namespace {
// Translation context for this file (picked up by lupdate).
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::app::Format)
};
} // namespace

QString formatLength(double mm, Units units, bool withSymbol)
{
    const int decimals = units == Units::Inches ? 2 : 1;
    const double value = mmToUnits(mm, units);
    QString text = QLocale().toString(value, 'f', decimals);
    // Drop a trailing ".0" style zero part for whole numbers.
    const QString zero = QLocale().decimalPoint() + QString(decimals, QLatin1Char('0'));
    if (text.endsWith(zero))
        text.chop(zero.size());
    return withSymbol ? text + QLatin1Char(' ') + unitsSymbol(units) : text;
}

QString formatLengthWords(double mm, Units units)
{
    const QString number = formatLength(mm, units, false);
    const bool one = number == QLocale().toString(1);
    switch (units) {
    case Units::Inches:
        return one ? Tr::tr("%1 inch").arg(number) : Tr::tr("%1 inches").arg(number);
    case Units::Millimeters:
        return one ? Tr::tr("%1 millimeter").arg(number) : Tr::tr("%1 millimeters").arg(number);
    case Units::Centimeters:
        return one ? Tr::tr("%1 centimeter").arg(number) : Tr::tr("%1 centimeters").arg(number);
    }
    return formatLength(mm, units);
}

// "3/4", "12 1/2" or "12-1/2", as read off a tape measure.
static std::optional<double> parseFraction(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral("^(?:(\\d+)(?:\\s+|\\s*-\\s*))?(\\d+)\\s*/\\s*(\\d+)$"));
    const QRegularExpressionMatch match = pattern.match(text);
    if (!match.hasMatch() || match.captured(3).toDouble() == 0)
        return std::nullopt;
    return match.captured(1).toDouble() + match.captured(2).toDouble() / match.captured(3).toDouble();
}

QString notALengthText(const QString &text, Units units)
{
    switch (units) {
    case Units::Inches:
        return Tr::tr("\"%1\" is not a length in inches (type 12.5 or 12 1/2).").arg(text);
    case Units::Millimeters:
        return Tr::tr("\"%1\" is not a length in millimeters.").arg(text);
    case Units::Centimeters:
        return Tr::tr("\"%1\" is not a length in centimeters.").arg(text);
    }
    return {};
}

std::optional<double> parseLength(const QString &text, Units units)
{
    const QString trimmed = text.trimmed();
    bool ok = false;
    double value = QLocale().toDouble(trimmed, &ok);
    if (!ok)
        value = QLocale::c().toDouble(trimmed, &ok);
    if (!ok) {
        const std::optional<double> fraction = parseFraction(trimmed);
        if (!fraction)
            return std::nullopt;
        value = *fraction;
    }
    if (!std::isfinite(value) || value < 0)
        return std::nullopt;
    return unitsToMm(value, units);
}

WireLengthText describeWireLength(const Harness &harness, const Wire &wire, const calc::WireLength &length)
{
    const Units units = harness.info.units;
    auto f = [units](double mm) { return formatLength(mm, units); };

    QString steps;
    if (length.status == calc::RouteStatus::Ok) {
        steps = Tr::tr("Route %1 (%2 segments) + end allowances %3 + %4")
                    .arg(f(length.baseMm))
                    .arg(length.segmentIds.size())
                    .arg(f(length.endAllowanceAMm), f(length.endAllowanceBMm));
        if (length.twistTakeUpMm > 0)
            steps += Tr::tr(" + twist %1 (%2 %)")
                         .arg(f(length.twistTakeUpMm))
                         .arg(QLocale().toString(harness.settings.twistTakeUpPercent));
        if (length.serviceLoopMm > 0)
            steps += Tr::tr(" + service loop %1 (%2 %)")
                         .arg(f(length.serviceLoopMm))
                         .arg(QLocale().toString(harness.settings.serviceLoopPercent));
        steps += Tr::tr(" = %1").arg(f(length.totalMm));
        if (!length.overridden && length.cutMm != length.totalMm)
            steps += Tr::tr(", rounded up to %1").arg(f(length.cutMm));
        steps += QLatin1Char('.');
    }

    if (length.overridden) {
        // #34: the typed length is the whole length; the sum it replaces only confuses beside it.
        return {Tr::tr("%1 (override)").arg(f(length.cutMm)),
                Tr::tr("Typed length, cut exactly as typed: no allowances, service loop or rounding are added. "
                       "Other wires are not changed."),
                steps.isEmpty() ? QString() : Tr::tr("Without the override: %1").arg(steps)};
    }
    if (length.status == calc::RouteStatus::SegmentWithoutLength)
        return {Tr::tr("No length"),
                Tr::tr("A branch on its route has no length in the layout. Enter it to get a cut length."), {}};
    if (length.status != calc::RouteStatus::Ok)
        return {Tr::tr("Not routed"), calc::routeStatusReason(harness, wire, length.status) + QLatin1Char('.'), {}};
    return {f(length.cutMm), steps, {}};
}

QStringList pinoutPartTexts(const bom::PinoutTable &table)
{
    QStringList heading;
    if (!table.partNumber.isEmpty())
        heading << table.partNumber;
    if (!table.description.isEmpty())
        heading << table.description;
    if (!table.backshellPartNumber.isEmpty())
        heading << Tr::tr("backshell %1").arg(table.backshellPartNumber);
    if (!table.strainReliefPartNumber.isEmpty())
        heading << Tr::tr("strain relief %1").arg(table.strainReliefPartNumber);
    if (!table.bootPartNumber.isEmpty())
        heading << Tr::tr("boot %1").arg(table.bootPartNumber);
    if (table.premade) // #16: the housing came with a pigtail
        heading << (table.premadePartNumber.isEmpty() ? Tr::tr("Pre-made")
                                                      : Tr::tr("Pre-made: %1").arg(table.premadePartNumber));
    return heading;
}

// #39: the contact for a wire end, or why there is none to crimp.
QString pinoutTerminalText(const bom::PinoutRow &row)
{
    if (row.sameContact)
        return Tr::tr("Same contact");
    if (row.crimped)
        return row.terminalPartNumber.isEmpty() ? Tr::tr("Already crimped")
                                                : Tr::tr("%1 (already crimped)").arg(row.terminalPartNumber);
    if (!row.terminalPartNumber.isEmpty())
        return row.terminalPartNumber;
    switch (row.contact) {
    case PinContact::Included:
        return Tr::tr("With connector");
    case PinContact::Shell:
        return Tr::tr("Shell");
    case PinContact::Separate:
        break;
    }
    return {};
}

QString pinoutPlugText(const bom::PinoutRow &row)
{
    return row.plugPartNumber.isEmpty() ? Tr::tr("Cavity plug") : Tr::tr("Cavity plug %1").arg(row.plugPartNumber);
}

QString pinoutCableText(const bom::PinoutRow &row)
{
    return row.shield && !row.cables.isEmpty() ? Tr::tr("%1 shield").arg(row.cables.front())
                                               : row.cables.join(QStringLiteral(", "));
}

} // namespace tbh::app
