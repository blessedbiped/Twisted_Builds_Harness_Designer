// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A harness as it is sent to someone else: with the parts it uses, and without what the sender
// leaves out.

#include "model/Harness.h"

namespace tbh::bom {

struct SharedCopyOptions
{
    // Off: a harness file has no prices, and they are only sent on purpose.
    bool prices = false;
    bool notes = true;     // notes on the drawings (not outlines), connectors, pins, cables, BOM...
    bool author = true;    // the author and the revision history (not the revision itself)
    bool tools = true;     // crimpers and the like of the terminals
    bool pictures = true;  // connector photos, housing and layout pictures
};

// `library`: what the harness is calculated with (harnessLibrary()). The copy's own library holds
// the parts used, and with `prices` what the lines of its cost sheet are priced with.
Harness sharedCopy(Harness harness, const Library &library, const SharedCopyOptions &options);
// The prices such a copy would carry.
std::vector<PartPrice> usedPrices(const Harness &harness, const Library &library);

} // namespace tbh::bom
