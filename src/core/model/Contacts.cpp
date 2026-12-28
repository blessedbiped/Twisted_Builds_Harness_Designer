// SPDX-License-Identifier: GPL-3.0-or-later
#include "model/Contacts.h"

#include "model/PinLabels.h"

#include <QCoreApplication>
#include <QSet>

#include <algorithm>

namespace tbh {

namespace {

// Translation context for this file (picked up by lupdate).
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::Contacts)
};

} // namespace

std::vector<PinSpan> cavities(const std::vector<Pin> &pins)
{
    std::vector<PinSpan> spans;
    for (size_t i = 0; i < pins.size(); ++i) {
        if (i > 0 && pins[i].sameContact)
            ++spans.back().count;
        else
            spans.push_back({i, 1});
    }
    return spans;
}

int cavityCount(const std::vector<Pin> &pins)
{
    return int(cavities(pins).size());
}

PinSpan cavityAt(const std::vector<Pin> &pins, size_t index)
{
    PinSpan span{index, 1};
    while (span.first > 0 && pins[span.first].sameContact)
        --span.first;
    size_t end = index + 1;
    while (end < pins.size() && pins[end].sameContact)
        ++end;
    span.count = end - span.first;
    return span;
}

int cavityIndex(const std::vector<Pin> &pins, size_t index)
{
    int cavity = 0;
    for (size_t i = 1; i <= index && i < pins.size(); ++i)
        cavity += pins[i].sameContact ? 0 : 1;
    return cavity;
}

QString pinName(const Pin &pin)
{
    if (pin.line.isEmpty())
        return pin.label;
    return pin.label.isEmpty() ? pin.line : pin.label + u' ' + pin.line;
}

PinContact cavityContact(const std::vector<Pin> &pins, const PinSpan &cavity)
{
    if (cavity.count == 1)
        return pins[cavity.first].contact;
    for (size_t i = cavity.first; i < cavity.first + cavity.count; ++i)
        if (pins[i].contact != PinContact::Shell)
            return pins[i].contact;
    return PinContact::Separate;
}

QStringList contactLines(const std::vector<Pin> &pins, const PinSpan &cavity)
{
    QStringList lines;
    if (cavity.count > 1)
        for (size_t i = cavity.first; i < cavity.first + cavity.count; ++i)
            lines << pins[i].line;
    return lines;
}

QStringList coaxContactLines()
{
    return {Tr::tr("Center"), Tr::tr("Shield")};
}

bool isShieldLine(const QString &name)
{
    return name.compare(QLatin1StringView("shield"), Qt::CaseInsensitive) == 0
           || name.compare(Tr::tr("Shield"), Qt::CaseInsensitive) == 0;
}

std::optional<QStringList> parseContactLines(const QString &text, QString *error)
{
    if (text.trimmed().isEmpty())
        return QStringList();
    const std::optional<QStringList> lines = expandPinPattern(text, 1, false, error);
    if (!lines)
        return std::nullopt;
    QSet<QString> seen;
    for (const QString &line : *lines) {
        if (seen.contains(line.toCaseFolded())) {
            *error = Tr::tr("Line %1 is listed twice.").arg(line);
            return std::nullopt;
        }
        seen.insert(line.toCaseFolded());
    }
    if (lines->size() < 2) {
        *error = Tr::tr("List at least two lines, for example \"Center, Shield\" or \"1-8, Shield\".");
        return std::nullopt;
    }
    return lines;
}

std::vector<Pin> withContactLines(const std::vector<Pin> &pins, size_t index, const QStringList &lines)
{
    if (index >= pins.size())
        return pins;
    const PinSpan span = cavityAt(pins, index);
    const auto from = pins.begin() + std::ptrdiff_t(span.first), to = from + std::ptrdiff_t(span.count);
    const std::vector<Pin> old(from, to);
    if (contactLines(pins, span) == lines || (span.count == 1 && lines.size() < 2))
        return pins;
    const PinContact contact = cavityContact(pins, span);

    std::vector<Pin> made;
    if (lines.size() < 2) {
        made = {old.front()};
        made[0].line.clear();
        made[0].contact = contact;
    } else {
        std::vector<int> source(size_t(lines.size()), -1); // the old pin each line keeps
        std::vector<bool> used(old.size(), false);
        auto give = [&](auto fits) {
            for (size_t i = 0; i < source.size(); ++i)
                for (size_t k = 0; k < old.size() && source[i] < 0; ++k)
                    if (!used[k] && fits(lines[qsizetype(i)], old[k])) {
                        source[i] = int(k);
                        used[k] = true;
                    }
        };
        give([](const QString &line, const Pin &p) { return line.compare(p.line, Qt::CaseInsensitive) == 0; });
        give([](const QString &line, const Pin &p) { return isShieldLine(line) == (p.contact == PinContact::Shell); });
        for (size_t i = 0; i < source.size(); ++i) {
            Pin pin;
            if (source[i] >= 0) {
                pin = old[size_t(source[i])];
            } else {
                pin.id = newId();
                pin.label = old.front().label;
            }
            pin.line = lines[qsizetype(i)];
            pin.sameContact = i > 0;
            pin.contact = isShieldLine(pin.line) ? PinContact::Shell
                          : contact == PinContact::Shell ? PinContact::Separate
                                                         : contact;
            pin.terminalPartNumber = i == 0 ? old.front().terminalPartNumber : QString();
            pin.sealPartNumber = i == 0 ? old.front().sealPartNumber : QString();
            pin.isCavityPlug = false;
            pin.plugPartNumber.clear();
            made.push_back(std::move(pin));
        }
    }
    std::vector<Pin> result(pins.begin(), from);
    result.insert(result.end(), made.begin(), made.end());
    result.insert(result.end(), to, pins.end());
    return result;
}

void setCavityLabel(std::vector<Pin> &pins, size_t index, const QString &label)
{
    const PinSpan span = cavityAt(pins, index);
    for (size_t i = span.first; i < span.first + span.count; ++i)
        pins[i].label = label;
}

void setCavityLabels(std::vector<Pin> &pins, const QStringList &labels)
{
    const std::vector<PinSpan> spans = cavities(pins);
    for (size_t i = 0; i < spans.size() && qsizetype(i) < labels.size(); ++i)
        setCavityLabel(pins, spans[i].first, labels[qsizetype(i)]);
}

QString shieldPinFor(const Connector &connector, const QString &pinId)
{
    const std::vector<Pin> &pins = connector.pins;
    for (const PinSpan &span : cavities(pins)) {
        const auto first = pins.begin() + std::ptrdiff_t(span.first), last = first + std::ptrdiff_t(span.count);
        if (span.count == 1 || std::none_of(first, last, [&](const Pin &p) { return p.id == pinId; }))
            continue;
        for (auto p = first; p != last; ++p)
            if (p->contact == PinContact::Shell && p->id != pinId)
                return p->id;
    }
    for (const Pin &p : pins)
        if (p.contact == PinContact::Shell && p.line.isEmpty() && p.id != pinId)
            return p.id;
    return {};
}

} // namespace tbh
