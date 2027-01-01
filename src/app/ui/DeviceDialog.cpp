// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/DeviceDialog.h"

#include "ui/PictureField.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace tbh::app {

namespace {
constexpr int kDeviceRole = Qt::UserRole; // index in m_devices; makers have none
} // namespace

DeviceDialog::DeviceDialog(const std::vector<Device> &devices, QWidget *parent)
    : QDialog(parent)
    , m_devices(devices)
    , m_search(new QLineEdit(this))
    , m_kind(new QComboBox(this))
    , m_tree(new QTreeWidget(this))
    , m_title(new QLabel(this))
    , m_about(new QLabel(this))
    , m_firmwareLabel(new QLabel(tr("&Firmware:"), this))
    , m_firmware(new QComboBox(this))
    , m_plugs(new QListWidget(this))
    , m_face(new PictureView(this))
    , m_faceSource(new QLabel(this))
    , m_pins(new QTableWidget(0, 3, this))
    , m_add(nullptr)
{
    setWindowTitle(tr("Add Built-in Connector"));

    m_search->setPlaceholderText(tr("Search maker, device or part number"));
    m_search->setClearButtonEnabled(true);
    m_search->setAccessibleName(tr("Search devices"));
    m_kind->setAccessibleName(tr("Kind of device"));
    m_kind->addItem(tr("All devices"), -1);
    for (const DeviceKind kind : {DeviceKind::EngineEcu, DeviceKind::TransmissionController, DeviceKind::Power,
                                  DeviceKind::Can, DeviceKind::Dash, DeviceKind::Other})
        if (std::any_of(devices.begin(), devices.end(), [&](const Device &d) { return d.kind == kind; }))
            m_kind->addItem(deviceKindName(kind), int(kind));
    m_tree->setHeaderHidden(true);
    m_tree->setAccessibleName(tr("Devices"));

    m_title->setTextFormat(Qt::PlainText);
    QFont bold = m_title->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.2);
    m_title->setFont(bold);
    m_about->setWordWrap(true);
    m_about->setTextFormat(Qt::RichText);
    m_about->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_about->setOpenExternalLinks(true); // in the user's browser, only when clicked
    m_firmwareLabel->setBuddy(m_firmware);
    m_firmware->setToolTip(tr("Later firmware of this device gives some of its pins another function"));
    m_plugs->setAccessibleName(tr("Connectors to add"));
    m_plugs->setToolTip(tr("Tick the connectors to add. Select one to see its pins."));
    m_face->setAccessibleName(tr("Pin layout"));
    m_faceSource->setWordWrap(true);
    m_faceSource->setTextFormat(Qt::PlainText);
    m_pins->setHorizontalHeaderLabels({tr("Pin"), tr("Circuit"), tr("Maker's loom")});
    m_pins->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pins->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pins->verticalHeader()->hide();
    m_pins->verticalHeader()->setDefaultSectionSize(22);
    m_pins->horizontalHeader()->setStretchLastSection(true);
    m_pins->setAccessibleName(tr("Pins"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_add = buttons->addButton(tr("&Add to Sheet"), QDialogButtonBox::AcceptRole);
    m_add->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_search, &QLineEdit::textChanged, this, &DeviceDialog::fillTree);
    connect(m_kind, &QComboBox::currentIndexChanged, this, &DeviceDialog::fillTree);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &DeviceDialog::showDevice);
    connect(m_plugs, &QListWidget::currentRowChanged, this, &DeviceDialog::showPlug);
    connect(m_plugs, &QListWidget::itemChanged, this, &DeviceDialog::updateAdd);
    connect(m_firmware, &QComboBox::currentIndexChanged, this, &DeviceDialog::showPlug);

    auto *list = new QWidget(this);
    auto *listLayout = new QVBoxLayout(list);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->addWidget(m_search);
    listLayout->addWidget(m_kind);
    listLayout->addWidget(m_tree, 1);

    auto *firmwareRow = new QHBoxLayout;
    firmwareRow->addWidget(m_firmwareLabel);
    firmwareRow->addWidget(m_firmware, 1);
    auto *plugColumn = new QVBoxLayout;
    plugColumn->addWidget(m_plugs, 2);
    plugColumn->addWidget(m_face, 3);
    plugColumn->addWidget(m_faceSource);
    auto *plugRow = new QHBoxLayout;
    plugRow->addLayout(plugColumn, 1);
    plugRow->addWidget(m_pins, 1);
    auto *details = new QWidget(this);
    auto *detailsLayout = new QVBoxLayout(details);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    detailsLayout->addWidget(m_title);
    detailsLayout->addWidget(m_about);
    detailsLayout->addLayout(firmwareRow);
    detailsLayout->addLayout(plugRow, 1);

    auto *splitter = new QSplitter(this);
    splitter->addWidget(list);
    splitter->addWidget(details);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 700});
    splitter->setChildrenCollapsible(false);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(splitter, 1);
    layout->addWidget(buttons);
    resize(980, 660);

    fillTree();
    m_search->setFocus();
}

const Device *DeviceDialog::device() const
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QVariant index = item ? item->data(0, kDeviceRole) : QVariant();
    return index.isValid() ? &m_devices[size_t(index.toInt())] : nullptr;
}

std::vector<size_t> DeviceDialog::plugs() const
{
    std::vector<size_t> plugs;
    for (int row = 0; row < m_plugs->count(); ++row)
        if (m_plugs->item(row)->checkState() == Qt::Checked)
            plugs.push_back(size_t(row));
    return plugs;
}

QString DeviceDialog::firmware() const
{
    return m_firmware->currentData().toString();
}

void DeviceDialog::fillTree()
{
    const Device *before = device();
    const int kind = m_kind->currentData().toInt();
    QTreeWidgetItem *current = nullptr;
    QTreeWidgetItem *first = nullptr;
    {
        const QSignalBlocker blocker(m_tree);
        m_tree->clear();
        QTreeWidgetItem *maker = nullptr;
        for (size_t i = 0; i < m_devices.size(); ++i) {
            const Device &d = m_devices[i];
            if ((kind >= 0 && int(d.kind) != kind) || !deviceMatches(d, m_search->text()))
                continue;
            if (!maker || maker->text(0) != d.manufacturer) {
                maker = new QTreeWidgetItem(m_tree, {d.manufacturer});
                maker->setFlags(Qt::ItemIsEnabled);
            }
            auto *item = new QTreeWidgetItem(maker, {d.name});
            item->setData(0, kDeviceRole, int(i));
            item->setToolTip(0, deviceKindName(d.kind));
            if (!first)
                first = item;
            if (&d == before)
                current = item;
        }
        m_tree->expandAll();
        m_tree->setCurrentItem(current ? current : first);
    }
    if (device() != before || !before)
        showDevice();
}

void DeviceDialog::showDevice()
{
    const Device *d = device();
    {
        const QSignalBlocker plugBlocker(m_plugs), firmwareBlocker(m_firmware);
        m_plugs->clear();
        m_firmware->clear();
        m_firmware->addItem(tr("As in the pinout above"), QString());
        if (d) {
            for (const DevicePlug &plug : d->plugs) {
                QString text = plug.label;
                if (!plug.description.isEmpty())
                    text += u" — "_s + plug.description;
                if (!plug.partNumber.isEmpty())
                    text += u" — "_s + plug.partNumber;
                auto *item = new QListWidgetItem(text, m_plugs);
                item->setToolTip(text);
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Checked);
            }
            for (const DeviceFirmware &f : d->firmware)
                m_firmware->addItem(tr("%1 or later").arg(f.name), f.name);
            m_plugs->setCurrentRow(0);
        }
    }
    m_firmwareLabel->setVisible(d && !d->firmware.empty());
    m_firmware->setVisible(d && !d->firmware.empty());
    m_title->setText(d ? d->fullName() : tr("No device matches the search"));
    QStringList about;
    if (d) {
        const QString title = d->sourceTitle.toHtmlEscaped();
        about << tr("Pinout from: %1")
                     .arg(d->sourceUrl.isEmpty()
                              ? title
                              : u"<a href=\"%1\">%2</a>"_s.arg(d->sourceUrl.toHtmlEscaped(), title));
        if (!d->notes.isEmpty())
            about << d->notes.toHtmlEscaped();
        about << u"<b>%1</b>"_s.arg(
            tr("Not verified: check it against the maker's latest pinout before wiring.").toHtmlEscaped());
    }
    m_about->setText(about.join(u"<br>"_s));
    showPlug();
    updateAdd();
}

void DeviceDialog::showPlug()
{
    const Device *d = device();
    const int row = m_plugs->currentRow();
    m_pins->setRowCount(0);
    const bool any = d && row >= 0 && row < int(d->plugs.size());
    const PlugFace *face = any && d->plugs[size_t(row)].face ? &*d->plugs[size_t(row)].face : nullptr;
    m_face->setVisible(m_face->setPicture(face ? plugFaceSvg(*face) : QByteArray()));
    m_faceSource->setText(!any   ? QString()
                          : face ? tr("Pin layout from: %1").arg(face->source)
                                 : tr("No pin layout drawing for this connector."));
    if (!any)
        return;
    const std::vector<DevicePin> pins = devicePins(*d, size_t(row), firmware());
    m_pins->setRowCount(int(pins.size()));
    for (int r = 0; r < int(pins.size()); ++r) {
        const DevicePin &pin = pins[size_t(r)];
        const QString texts[] = {pin.label, pin.circuit, pin.color};
        for (int c = 0; c < 3; ++c) {
            auto *item = new QTableWidgetItem(texts[c]);
            item->setToolTip(texts[c]);
            m_pins->setItem(r, c, item);
        }
    }
    m_pins->resizeColumnToContents(0);
    m_pins->setColumnWidth(1, 190);
    m_pins->setColumnHidden(2, std::all_of(pins.begin(), pins.end(), [](const DevicePin &p) { return p.color.isEmpty(); }));
}

void DeviceDialog::updateAdd()
{
    m_add->setEnabled(device() && !plugs().empty());
}

} // namespace tbh::app
