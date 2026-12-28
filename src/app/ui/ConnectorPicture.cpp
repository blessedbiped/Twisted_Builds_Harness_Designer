// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ConnectorPicture.h"

#include "Document.h"
#include "commands/EditOps.h"
#include "ui/PictureField.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeData>
#include <QUndoStack>

namespace tbh::app {

namespace {
class Tr
{
    Q_DECLARE_TR_FUNCTIONS(tbh::app::ConnectorPicture)
};
} // namespace

void addConnectorPictureActions(QMenu *menu, Document *document, const QString &connectorId, QWidget *parent)
{
    const Connector *connector = document->model()->find<Connector>(connectorId);
    if (!connector)
        return;
    const QString title = Tr::tr("Picture of %1").arg(connector->label);
    auto set = [document, connectorId](const QByteArray &picture) {
        if (auto command = setConnectorPicture(document->model(), connectorId, picture))
            document->undoStack()->push(command.release());
    };
    menu->addAction(Tr::tr("&Choose File..."), parent, [parent, title, set] {
        if (const QByteArray picture = choosePicture(parent, title); !picture.isEmpty())
            set(picture);
    });
    QAction *paste = menu->addAction(Tr::tr("&Paste"), parent, [parent, title, set] {
        if (const QByteArray picture = pastedPicture(parent, title); !picture.isEmpty())
            set(picture);
    });
    const QMimeData *clipboard = QGuiApplication::clipboard()->mimeData();
    paste->setEnabled(clipboard && clipboard->hasImage());
    // Only one added to the harness: one from the parts library is taken out there.
    QAction *remove = menu->addAction(Tr::tr("&Remove"), parent, [set] { set({}); });
    remove->setEnabled(setConnectorPicture(document->model(), connectorId, {}) != nullptr);
}

} // namespace tbh::app
