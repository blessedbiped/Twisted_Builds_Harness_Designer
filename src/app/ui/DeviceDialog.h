// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// #31: picks a device from the built-in library and which of its plugs to add, with their pins,
// pin layout and where the pinout comes from shown first.

#include "model/DeviceLibrary.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTreeWidget;

namespace tbh::app {

class PictureView;

class DeviceDialog : public QDialog
{
    Q_OBJECT

public:
    // `devices` in the order to list them; must outlive the dialog.
    DeviceDialog(const std::vector<Device> &devices, QWidget *parent = nullptr);

    const Device *device() const; // nullptr: none picked
    std::vector<size_t> plugs() const;
    QString firmware() const; // "" = the pinout as first published

private:
    void fillTree();
    void showDevice();
    void showPlug();
    void updateAdd();

    const std::vector<Device> &m_devices;
    QLineEdit *m_search;
    QComboBox *m_kind;
    QTreeWidget *m_tree;
    QLabel *m_title;
    QLabel *m_about;
    QLabel *m_firmwareLabel;
    QComboBox *m_firmware;
    QListWidget *m_plugs;
    PictureView *m_face;
    QLabel *m_faceSource;
    QTableWidget *m_pins;
    QPushButton *m_add;
};

} // namespace tbh::app
