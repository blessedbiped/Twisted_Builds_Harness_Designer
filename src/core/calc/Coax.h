// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// #34: coax cables and where shields land.

#include "calc/WireLength.h"
#include "model/Harness.h"

#include <optional>
#include <vector>

namespace tbh::calc {

// The library coax a cable is, by its part number; nullptr when it is no coax or not listed.
const CoaxPart *coaxPart(const Library &library, const Cable &cable);
// A bought cable's jacket outer diameter: as typed on it, else its library coax's.
std::optional<double> cableJacketMm(const Library &library, const Cable &cable);
// A coax's impedance: as typed on it, else its library coax's.
std::optional<double> cableImpedanceOhm(const Library &library, const Cable &cable);
// A coax as the build sheets name it: its part number, else "Coax" with the impedance if known
// ("Coax 50 Ω").
QString coaxName(const Library &library, const Cable &cable);

// Appended to `problems`, itemId the cable, all warnings. Cables of factory wires are not checked.
// ShieldNotConnected: a shield left bare at both ends; a coax without a shield; a coax whose
// center lands on a connector with shell contacts while its shield does not land on one there.
// CoaxMismatch: a connector on a coax's center whose library housing has another impedance, or
// lists the coax it is made for and this one is not among them.
void addCoaxProblems(const Harness &harness, const Library &library, std::vector<Problem> &problems);

} // namespace tbh::calc
