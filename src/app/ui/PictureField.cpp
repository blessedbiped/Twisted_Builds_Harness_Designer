// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/PictureField.h"

#include "ui/FileFolders.h"
#include "ui/PartImage.h"

#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace tbh::app {

QByteArray choosePicture(QWidget *parent, const QString &title)
{
    const QString path = QFileDialog::getOpenFileName(parent, title, fileFolders::pictureFolder(),
                                                      PictureField::tr("Pictures (*.png *.jpg *.jpeg *.svg)"));
    if (path.isEmpty())
        return {};
    fileFolders::rememberPicture(path);
    QFile file(path);
    QString error = file.open(QIODevice::ReadOnly) ? QString() : file.errorString();
    const QByteArray picture = error.isEmpty() ? partImage::prepared(file.readAll(), &error) : QByteArray();
    if (picture.isEmpty())
        QMessageBox::warning(parent, title, error);
    return picture;
}

QByteArray pastedPicture(QWidget *parent, const QString &title)
{
    QString error;
    const QByteArray picture = partImage::prepared(QGuiApplication::clipboard()->image(), &error);
    if (picture.isEmpty())
        QMessageBox::warning(parent, title, error);
    return picture;
}

PictureField::PictureField(const QString &title, const QString &toolTip, int previewHeight, QWidget *parent)
    : QWidget(parent)
    , m_title(title)
    , m_previewHeight(previewHeight)
    , m_preview(new QLabel(this))
    , m_remove(new QPushButton(tr("Remove"), this))
{
    auto *choose = new QPushButton(tr("Choose..."), this);
    choose->setAccessibleName(tr("%1: choose a file").arg(title));
    choose->setToolTip(toolTip);
    auto *paste = new QPushButton(tr("Paste"), this);
    paste->setAccessibleName(tr("%1: paste").arg(title));
    paste->setToolTip(tr("Use the picture on the clipboard, e.g. a screenshot of the datasheet"));
    m_remove->setAccessibleName(tr("%1: remove").arg(title));
    m_preview->setAccessibleName(title);
    m_preview->setToolTip(toolTip);
    m_preview->setFixedHeight(previewHeight);
    m_preview->setMinimumWidth(150);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setFrameShape(QFrame::StyledPanel);
    auto *buttons = new QVBoxLayout;
    buttons->addWidget(choose);
    buttons->addWidget(paste);
    buttons->addWidget(m_remove);
    buttons->addStretch();
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_preview, 1);
    row->addLayout(buttons);
    connect(choose, &QPushButton::clicked, this, &PictureField::choose);
    connect(paste, &QPushButton::clicked, this, &PictureField::paste);
    connect(m_remove, &QPushButton::clicked, this, [this] { setPicture({}); });
    showPicture();
}

void PictureField::setPicture(const QByteArray &picture)
{
    m_picture = picture;
    showPicture();
    emit pictureChanged();
}

void PictureField::choose()
{
    if (const QByteArray picture = choosePicture(this, m_title); !picture.isEmpty())
        setPicture(picture);
}

void PictureField::paste()
{
    if (const QByteArray picture = pastedPicture(this, m_title); !picture.isEmpty())
        setPicture(picture);
}

void PictureField::showPicture()
{
    m_remove->setEnabled(!m_picture.isEmpty());
    if (m_picture.isEmpty()) {
        m_preview->setText(tr("None"));
        return;
    }
    // On white, as it prints: most are black line drawings.
    const qreal ratio = devicePixelRatioF();
    const QSizeF size = partImage::size(m_picture).scaled(320, m_previewHeight - 10, Qt::KeepAspectRatio);
    QPixmap pixmap((size * ratio).toSize().expandedTo(QSize(1, 1)));
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::white);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const bool shown = partImage::paint(painter, QRectF(QPointF(), size), m_picture);
    painter.end();
    if (shown)
        m_preview->setPixmap(pixmap);
    else
        m_preview->setText(tr("This picture cannot be read."));
}

PictureView::PictureView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumWidth(80);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

bool PictureView::setPicture(const QByteArray &picture)
{
    if (picture != m_data) {
        m_data = picture;
        m_picture = partImage::Picture(picture);
        updateGeometry();
        update();
    }
    return !m_picture.isNull();
}

QSize PictureView::sizeHint() const
{
    constexpr int width = 260;
    if (m_picture.isNull())
        return {width, 0};
    const QSizeF size = m_picture.size();
    return {width, std::clamp(qRound(width * size.height() / size.width()), 40, 180)};
}

void PictureView::paintEvent(QPaintEvent *)
{
    if (m_picture.isNull())
        return;
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QSizeF size = m_picture.size().scaled(QSizeF(this->size()), Qt::KeepAspectRatio);
    const QRectF target(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
    painter.fillRect(target, Qt::white); // as it prints: most are black line drawings
    m_picture.paint(painter, target);
}

} // namespace tbh::app
