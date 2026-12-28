// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// #34: contacts that carry several lines in one cavity: a size 12 coax contact (center and
// shield), an 8-line high speed contact and its shield. Each line is a Pin of its own, with its
// wire and circuit; they follow each other in Connector::pins, share the cavity's label, and the
// first one holds what the cavity has once: the terminal and the seal.

#include "model/Harness.h"

#include <QStringList>

#include <optional>
#include <vector>

namespace tbh {

// The pins of one cavity: `count` is over 1 for a contact with several lines.
struct PinSpan
{
    size_t first = 0;
    size_t count = 1;
    bool contains(size_t index) const { return index >= first && index < first + count; }
    bool operator==(const PinSpan &) const = default;
};

std::vector<PinSpan> cavities(const std::vector<Pin> &pins);
int cavityCount(const std::vector<Pin> &pins);
// The cavity the pin at `index` is in, and its place among the cavities.
PinSpan cavityAt(const std::vector<Pin> &pins, size_t index);
int cavityIndex(const std::vector<Pin> &pins, size_t index);

// "5", or "5 Shield" for a line of a contact.
QString pinName(const Pin &pin);
// How the cavity's contact comes: a pin's own, or of a contact with several lines its first line
// that is no shield.
PinContact cavityContact(const std::vector<Pin> &pins, const PinSpan &cavity);
// The names of its lines; empty for an ordinary pin.
QStringList contactLines(const std::vector<Pin> &pins, const PinSpan &cavity);

// "Center", "Shield".
QStringList coaxContactLines();
// Whether a line of this name is where a shield lands ("Shield", whatever its case).
bool isShieldLine(const QString &name);
// "Center, Shield" or "1-8, Shield" as a list; empty text gives none. nullopt with `error` when it
// names a line twice, or only one.
std::optional<QStringList> parseContactLines(const QString &text, QString *error);

// `pins` with the cavity of the pin at `index` made to carry `lines` (none or one = an ordinary
// pin). Pins whose line stays keep their id, so their wires stay too; else the first pins take the
// first lines, shields apart. New lines get new pins. A cavity plug in it is taken out.
std::vector<Pin> withContactLines(const std::vector<Pin> &pins, size_t index, const QStringList &lines);

// Labels the cavity of the pin at `index`, every line of it.
void setCavityLabel(std::vector<Pin> &pins, size_t index, const QString &label);
// Labels the cavities in order; cavities or labels left over are skipped.
void setCavityLabels(std::vector<Pin> &pins, const QStringList &labels);

// Where the shield of a coax or shielded wire on this pin lands: the shield line of the same
// contact, else the connector's shell. Empty when there is neither.
QString shieldPinFor(const Connector &connector, const QString &pinId);

} // namespace tbh
