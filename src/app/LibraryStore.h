// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "model/Harness.h"

// The user's parts library file (per user, outside any harness).
namespace tbh::app::libraryStore {

QString userLibraryPath();
// The approximate seed library shipped with the app.
Library defaultLibrary();
// The user's library; the seed library if there is none yet. If the file exists but cannot
// be read, returns the seed library and explains why in `warning` (the file is left alone).
// An existing library gets the seed entries added since it was last loaded
// (withNewSeedEntries()).
Library loadUserLibrary(QString *warning);
bool saveUserLibrary(const Library &library, QString *error);

// "wireType:<id>", "sleeving:<id>", "connector:<part number>", "terminal:" / "seal:" /
// "plug:<part number>" for each entry of `library`.
QStringList seedEntryKeys(const Library &library);
// `library` plus the entries of `seed` it has never been offered (remembered in QSettings;
// before v0.1.2 by the version that added them), saved to the user library file. Entries
// the user deleted are not offered again; where the user has an entry with the same id or
// part number, theirs is kept.
Library withNewSeedEntries(const Library &library, const Library &seed);

} // namespace tbh::app::libraryStore
