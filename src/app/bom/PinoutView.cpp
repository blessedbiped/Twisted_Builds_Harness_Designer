// SPDX-License-Identifier: GPL-3.0-or-later
#include "bom/PinoutView.h"

#include "Document.h"
#include "SelectionModel.h"
#include "bom/WireColorDelegate.h"
#include "calc/Idents.h"
#include "model/Queries.h"
#include "ui/ConnectorPicture.h"
#include "ui/Format.h"
#include "ui/IdentStrip.h"
#include "ui/PictureField.h"
#include "ui/TableColumns.h"
#include "ui/TextSizeCombo.h"
#include "ui/WireColors.h"

#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace tbh::app {

namespace {
// On the first cell of each row.
constexpr int kPinIdRole = Qt::UserRole;
constexpr int kWireIdRole = Qt::UserRole + 1;
} // namespace

PinoutView::PinoutView(Document *document, SelectionModel *selection, QWidget *parent)
    : QWidget(parent)
    , m_document(document)
    , m_selection(selection)
    , m_colorDisplay(preferences::wireColorDisplay())
    , m_summary(new QLabel(this))
    , m_textSize(new QComboBox(this))
    , m_list(new QListWidget(this))
    , m_title(new QLabel(this))
    , m_part(new QLabel(this))
    , m_picture(new PictureView(this))
    , m_addPicture(new QPushButton(this))
    , m_table(new QTableWidget(0, ColumnCount, this))
    , m_notes(new QLabel(this))
    , m_colorDelegate(new WireColorDelegate(this))
    , m_identDelegate(new IdentDelegate(this))
{
    m_summary->setObjectName(u"pinoutSummary"_s);
    m_textSize->setObjectName(u"pinoutTextSize"_s);
    m_textSize->setAccessibleName(tr("Pinout text size"));
    fillTextSizeCombo(m_textSize);
    m_list->setObjectName(u"pinoutList"_s);
    m_list->setAccessibleName(tr("Connectors and splices"));
    m_title->setObjectName(u"pinoutTitle"_s);
    m_part->setObjectName(u"pinoutPart"_s);
    m_notes->setObjectName(u"pinoutNotes"_s);
    for (QLabel *label : {m_title, m_part, m_notes}) {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }

    m_table->setObjectName(u"pinoutTable"_s);
    m_table->setAccessibleName(tr("Pinout"));
    m_table->setHorizontalHeaderLabels({tr("Pin"), tr("Circuit"), tr("Wire"), tr("Circuit ID"), tr("Color"), tr("Gauge"),
                                        tr("Cable"), tr("Goes to"), tr("Terminal"), tr("Seal"), tr("Idents"),
                                        tr("Notes")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);
    m_table->setItemDelegateForColumn(Color, m_colorDelegate);
    m_table->setItemDelegateForColumn(Idents, m_identDelegate);
    TableColumns::install(m_table, u"pinouts"_s,
                          {u"pin"_s, u"circuit"_s, u"wire"_s, u"circuitId"_s, u"color"_s, u"gauge"_s, u"cable"_s,
                           u"goesTo"_s, u"terminal"_s, u"seal"_s, u"idents"_s, u"notes"_s});

    auto *sizeLabel = new QLabel(tr("Text size:"), this);
    sizeLabel->setBuddy(m_textSize);
    auto *top = new QHBoxLayout;
    top->addWidget(m_summary, 1);
    top->addWidget(sizeLabel);
    top->addWidget(m_textSize);

    auto *words = new QVBoxLayout;
    words->addWidget(m_title);
    words->addWidget(m_part);
    words->addStretch();
    auto *header = new QHBoxLayout;
    header->addLayout(words, 1);
    auto *picture = new QVBoxLayout;
    picture->addWidget(m_picture);
    picture->addWidget(m_addPicture, 0, Qt::AlignRight);
    picture->addStretch();
    header->addLayout(picture);
    m_addPicture->setObjectName(u"pinoutAddPicture"_s);
    m_addPicture->setToolTip(tr("A photo or drawing of the connector (PNG, JPEG or SVG). It is saved in the harness file, "
                                "and shows for every connector with the same part number."));
    auto *pictureMenu = new QMenu(m_addPicture);
    m_addPicture->setMenu(pictureMenu);
    connect(pictureMenu, &QMenu::aboutToShow, this, [this, pictureMenu] {
        pictureMenu->clear();
        addConnectorPictureActions(pictureMenu, m_document, currentItemId(), this);
    });
    m_picture->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    auto *hint = new QLabel(tr("This page follows the schematic: change the wiring there. Double-click a row to go to it."), this);
    hint->setWordWrap(true);
    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addLayout(header);
    rightLayout->addWidget(m_table, 1);
    rightLayout->addWidget(m_notes);
    rightLayout->addWidget(hint);
    auto *splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(m_list);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({200, 900});
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(splitter, 1);

    connect(m_textSize, &QComboBox::activated, this, [this] { setTextPointSize(comboTextSize(m_textSize)); });
    connect(m_list, &QListWidget::currentRowChanged, this, &PinoutView::showTable);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row) {
        const QTableWidgetItem *first = m_table->item(row, Pin);
        emit rowActivated(currentItemId(), first->data(kPinIdRole).toString(), first->data(kWireIdRole).toString());
    });
    connect(m_selection, &SelectionModel::selectionChanged, this, &PinoutView::followSelection);
    HarnessModel *model = document->model();
    for (auto signal : {&HarnessModel::entityAdded, &HarnessModel::entityChanged, &HarnessModel::entityRemoved})
        connect(model, signal, this, &PinoutView::scheduleRefresh);
    connect(model, &HarnessModel::harnessReset, this, &PinoutView::scheduleRefresh);
    connect(model, &HarnessModel::libraryChanged, this, &PinoutView::scheduleRefresh);
    m_table->viewport()->installEventFilter(this);
    m_list->viewport()->installEventFilter(this);
    applyPreferences();
}

QString PinoutView::currentItemId() const
{
    const int row = m_list->currentRow();
    return row >= 0 && row < int(m_tables.size()) ? m_tables[size_t(row)].itemId : QString();
}

void PinoutView::setCurrentItem(const QString &id)
{
    for (size_t i = 0; i < m_tables.size(); ++i) {
        if (m_tables[i].itemId == id)
            m_list->setCurrentRow(int(i));
    }
}

void PinoutView::applyPreferences()
{
    m_colorDisplay = preferences::wireColorDisplay();
    m_colorDelegate->setSwatchesShown(m_colorDisplay != preferences::WireColorDisplay::Off);
    m_identDelegate->setBoxesShown(m_colorDisplay != preferences::WireColorDisplay::Off);
    refresh();
    applyTextSize();
}

void PinoutView::scheduleRefresh()
{
    if (m_pending)
        return;
    m_pending = true;
    QTimer::singleShot(0, this, [this] {
        m_pending = false;
        refresh();
    });
}

void PinoutView::refresh()
{
    const QString shown = currentItemId();
    const int previousRow = m_list->currentRow();
    m_tables = bom::pinoutTables(m_document->model()->harness());
    int connectors = 0, splices = 0, pins = 0, wired = 0, row = -1;
    {
        const QSignalBlocker blocker(m_list);
        m_list->clear();
        for (size_t i = 0; i < m_tables.size(); ++i) {
            const bom::PinoutTable &table = m_tables[i];
            m_list->addItem(table.title);
            m_list->item(int(i))->setToolTip(
                table.partNumber.isEmpty() ? table.description : u"%1 %2"_s.arg(table.partNumber, table.description).trimmed());
            if (table.itemId == shown)
                row = int(i);
            if (table.splice) {
                ++splices;
                continue;
            }
            ++connectors;
            QString pin; // a pin with several wires has a row for each
            for (const bom::PinoutRow &r : table.rows) {
                if (r.pinId == pin)
                    continue;
                pin = r.pinId;
                ++pins;
                wired += !r.wireId.isEmpty();
            }
        }
        // The one shown was deleted: its neighbor.
        if (row < 0 && !m_tables.empty())
            row = std::clamp(previousRow, 0, int(m_tables.size()) - 1);
        m_list->setCurrentRow(row);
    }
    QStringList summary{tr("%n connector(s)", nullptr, connectors)};
    if (splices)
        summary << tr("%n splice(s)", nullptr, splices);
    summary << tr("%1 of %n pin(s) wired", nullptr, pins).arg(wired);
    m_summary->setText(m_tables.empty() ? tr("No connectors yet: add them on the schematic.") : summary.join(u", "_s));
    showTable();
}

void PinoutView::showTable()
{
    const int row = m_list->currentRow();
    const bool any = row >= 0 && row < int(m_tables.size());
    const bom::PinoutTable table = any ? m_tables[size_t(row)] : bom::PinoutTable();
    const Harness &h = m_document->model()->harness();
    const Library &library = m_document->model()->library();

    m_title->setText(table.title);
    QStringList part = pinoutPartTexts(table);
    const ConnectorPart *entry =
        table.splice || table.partNumber.isEmpty() ? nullptr : library.connectorPart(table.partNumber);
    if (entry && !entry->manufacturer.isEmpty())
        part.insert(1, entry->manufacturer); // after the part number
    m_part->setText(part.join(u" — "_s));
    m_part->setVisible(!part.isEmpty());
    const Connector *connector = m_document->model()->find<Connector>(table.itemId);
    const bool pictured = m_picture->setPicture(connector ? connectorPicture(h, library, *connector) : QByteArray());
    m_picture->setVisible(pictured);
    m_addPicture->setVisible(connector);
    m_addPicture->setText(pictured ? tr("Change Picture") : tr("Add Picture"));
    m_notes->setText(tr("Notes: %1").arg(table.notes));
    m_notes->setVisible(!table.notes.isEmpty());

    const int scrolled = m_table->property("itemId") == table.itemId ? m_table->verticalScrollBar()->value() : 0;
    m_table->setProperty("itemId", table.itemId);
    const QColor gray = palette().color(QPalette::Disabled, QPalette::Text);
    m_table->setRowCount(0);
    m_table->setRowCount(int(table.rows.size()));
    for (int r = 0; r < int(table.rows.size()); ++r) {
        const bom::PinoutRow &p = table.rows[size_t(r)];
        const bool wired = !p.wireId.isEmpty();
        QString texts[ColumnCount];
        texts[Pin] = p.pin;
        texts[Circuit] = p.circuit;
        texts[Terminal] = pinoutTerminalText(p); // empty on a pin with nothing on it
        texts[Seal] = p.sealPartNumber;
        QStringList notes{p.notes};
        if (!p.makerColor.isEmpty()) // #31
            notes << tr("Maker's loom: %1").arg(p.makerColor);
        notes.removeAll(QString());
        texts[Notes] = notes.join(u"; "_s);
        if (wired) {
            texts[Wire] = p.wireName;
            texts[CircuitId] = p.circuitId;
            texts[Color] = p.stripeColor.isEmpty() ? p.baseColor : u"%1/%2"_s.arg(p.baseColor, p.stripeColor);
            texts[Gauge] = gaugeText(p.gauge);
            texts[Cable] = pinoutCableText(p);
            texts[GoesTo] = p.otherEnd;
            texts[Idents] = p.idents;
        } else {
            if (p.circuit.isEmpty())
                texts[Circuit] = tr("N/A");
            texts[GoesTo] = p.cavityPlug ? pinoutPlugText(p) : tr("N/A");
        }
        const QColor wire = wireColor(p.baseColor);
        const bool tint = wired && wire.isValid() && m_colorDisplay == preferences::WireColorDisplay::TintedRows;
        const QColor background = tint ? wireRowTint(wire, palette().color(QPalette::Base)) : QColor();
        for (int c = 0; c < ColumnCount; ++c) {
            auto *item = new QTableWidgetItem(texts[c]);
            item->setToolTip(texts[c]);
            if (tint) {
                item->setBackground(background);
                item->setForeground(readableTextOn(background));
            } else if (!wired) {
                item->setForeground(gray);
            }
            m_table->setItem(r, c, item);
        }
        m_table->item(r, Pin)->setData(kPinIdRole, p.pinId);
        m_table->item(r, Pin)->setData(kWireIdRole, p.wireId);
        m_table->item(r, Color)->setData(kWireBaseColorRole, p.baseColor);
        m_table->item(r, Color)->setData(kWireStripeColorRole, p.stripeColor);
        if (!p.idents.isEmpty()) {
            const auto w = std::find_if(h.wires.begin(), h.wires.end(), [&](const tbh::Wire &x) { return x.id == p.wireId; });
            QStringList colors;
            if (w != h.wires.end())
                for (const calc::IdentMarker &m : calc::identMarkers(library, *w, p.idents))
                    colors << m.color;
            // This end only: the same on both ends draws one unlabeled group.
            m_table->item(r, Idents)->setData(kIdentDigitsARole, p.idents);
            m_table->item(r, Idents)->setData(kIdentDigitsBRole, p.idents);
            m_table->item(r, Idents)->setData(kIdentColorsARole, colors);
            m_table->item(r, Idents)->setData(kIdentColorsBRole, colors);
        }
    }
    TableColumns::find(m_table)->fitColumns(Circuit);
    m_table->verticalScrollBar()->setValue(scrolled);
}

void PinoutView::followSelection()
{
    // One connector or splice picked in another view: its pinout.
    const Selection &s = m_selection->selection();
    if (s.connectors.size() + s.splices.size() == 1)
        setCurrentItem(s.connectors.isEmpty() ? *s.splices.begin() : *s.connectors.begin());
}

void PinoutView::setOwnWindow(bool own)
{
    m_ownWindow = own;
    applyTextSize();
}

int PinoutView::savedTextSize() const
{
    return m_ownWindow ? preferences::pinoutWindowTextSize() : preferences::pinoutTextSize();
}

int PinoutView::textPointSize() const
{
    const int saved = savedTextSize();
    return saved > 0 ? saved : defaultTextPointSize();
}

void PinoutView::setTextPointSize(int points)
{
    if (m_ownWindow)
        preferences::setPinoutWindowTextSize(points);
    else
        preferences::setPinoutTextSize(points);
    applyTextSize();
}

void PinoutView::zoomText(int steps)
{
    setTextPointSize(steppedTextSize(textPointSize(), steps));
}

void PinoutView::applyTextSize()
{
    QFont font = QApplication::font();
    font.setPointSize(textPointSize());
    const int rowHeight = QFontMetrics(font).height() + 8;
    m_table->setFont(font);
    m_table->horizontalHeader()->setFont(font); // styles set one on headers
    m_table->verticalHeader()->setMinimumSectionSize(rowHeight);
    m_table->verticalHeader()->setDefaultSectionSize(rowHeight);
    for (QWidget *widget : std::initializer_list<QWidget *>{m_summary, m_list, m_part, m_notes})
        widget->setFont(font);
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.3);
    m_title->setFont(font);
    TableColumns::find(m_table)->fitColumns(Circuit);
    const QSignalBlocker blocker(m_textSize);
    setComboTextSize(m_textSize, savedTextSize());
}

bool PinoutView::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (wheel->modifiers() & Qt::ControlModifier) {
            m_wheelRemainder += wheel->angleDelta().y(); // touchpads send small deltas that add up
            const int steps = m_wheelRemainder / 120;
            m_wheelRemainder -= steps * 120;
            if (steps)
                zoomText(steps);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace tbh::app
