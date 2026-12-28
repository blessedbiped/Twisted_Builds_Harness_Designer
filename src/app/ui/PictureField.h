// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A picture of a part as edited in the Parts Library: preview, Choose, Paste and Remove.

#include "ui/PartImage.h"

#include <QByteArray>
#include <QWidget>

class QLabel;
class QPushButton;

namespace tbh::app {

// A picture from a file the user picks, or from the clipboard, as stored (partImage::prepared()).
// Empty if there is none; what is wrong with it is shown.
QByteArray choosePicture(QWidget *parent, const QString &title);
QByteArray pastedPicture(QWidget *parent, const QString &title);

class PictureField : public QWidget
{
    Q_OBJECT

public:
    // `title`: what it is a picture of, for the file dialog and screen readers.
    PictureField(const QString &title, const QString &toolTip, int previewHeight, QWidget *parent = nullptr);

    QByteArray picture() const { return m_picture; }
    // As stored (partImage::prepared()); empty = none.
    void setPicture(const QByteArray &picture);

signals:
    void pictureChanged(); // also from setPicture()

private:
    void choose();
    void paste();
    void showPicture();

    QString m_title;
    QByteArray m_picture;
    int m_previewHeight;
    QLabel *m_preview;
    QPushButton *m_remove;
};

// The same picture shown read-only, as large as fits (connector Properties).
class PictureView : public QWidget
{
    Q_OBJECT

public:
    explicit PictureView(QWidget *parent = nullptr);

    // False, and nothing drawn, if there is none or it cannot be read.
    bool setPicture(const QByteArray &picture);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QByteArray m_data;
    partImage::Picture m_picture;
};

} // namespace tbh::app
