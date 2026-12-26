// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A picture of a part as edited in the Parts Library: preview, Choose, Paste and Remove.

#include <QByteArray>
#include <QWidget>

class QLabel;
class QPushButton;

namespace tbh::app {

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

} // namespace tbh::app
