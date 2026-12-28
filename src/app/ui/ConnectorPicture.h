// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Adding a photo of a connector to the harness (#41), the same way from the Pinouts tab and the
// schematic: a connector has one picture wherever it is shown.

#include <QString>

class QMenu;
class QWidget;

namespace tbh::app {

class Document;

// Fills `menu` with Choose File, Paste and Remove for the connector's picture, each an undo step
// (setConnectorPicture()). `parent`: for the file dialog and messages.
void addConnectorPictureActions(QMenu *menu, Document *document, const QString &connectorId, QWidget *parent);

} // namespace tbh::app
