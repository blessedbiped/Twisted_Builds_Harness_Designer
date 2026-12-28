// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/properties/CablePanel.h"

#include "Document.h"
#include "calc/Coax.h"
#include "commands/EditOps.h"
#include "commands/EntityCommands.h"
#include "model/Queries.h"
#include "ui/Format.h"
#include "ui/LengthFeedback.h"
#include "ui/properties/PanelWidgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QStringListModel>
#include <QUndoStack>
#include <QVBoxLayout>

namespace tbh::app {

namespace {

// A length field with its unit after it.
QHBoxLayout *withUnits(QLineEdit *edit, QLabel *units)
{
    auto *row = new QHBoxLayout;
    row->addWidget(edit, 1);
    row->addWidget(units);
    return row;
}

} // namespace

CablePanel::CablePanel(Document *document, QWidget *parent)
    : QWidget(parent)
    , m_document(document)
    , m_label(new QLineEdit(this))
    , m_twisted(new QCheckBox(tr("&Twisted"), this))
    , m_layLength(new QLineEdit(this))
    , m_layUnits(new QLabel(this))
    , m_lengthOverride(new QLineEdit(this))
    , m_lengthUnits(new QLabel(this))
    , m_source(new QComboBox(this))
    , m_coax(new QCheckBox(tr("Coa&x"), this))
    , m_partNumber(new QLineEdit(this))
    , m_coaxParts(new QCompleter(this))
    , m_impedance(new QLineEdit(this))
    , m_jacket(new QLineEdit(this))
    , m_jacketUnits(new QLabel(this))
    , m_wires(new QLabel(this))
    , m_shield(new QLabel(this))
    , m_addShield(new QPushButton(tr("Add Shield Wire"), this))
    , m_removeShield(new QPushButton(tr("Remove Shield Wire"), this))
    , m_shieldPartNumber(new QLineEdit(this))
    , m_notes(new CommitTextEdit(this))
{
    m_source->addItem(tr("Built (loose wires)"), int(CableSource::Built));
    m_source->addItem(tr("Bought cable"), int(CableSource::Bought));
    m_layLength->setPlaceholderText(tr("not set"));
    m_layLength->setAccessibleName(tr("One twist every"));
    m_layLength->setToolTip(tr("Length of one full twist, printed on the build sheets. Empty = not set."));
    m_lengthOverride->setAccessibleName(tr("Length override"));
    m_lengthOverride->setToolTip(tr("The length to cut every wire of this cable to, its shield too, in place of the "
                                    "calculated one. Empty = calculated."));
    m_jacket->setPlaceholderText(tr("not set"));
    m_jacket->setAccessibleName(tr("Jacket diameter"));
    m_jacket->setToolTip(tr("Outer diameter of the cable. Bundle sizes use it where all its wires run."));
    m_coax->setToolTip(tr("Bought by length as one cable: the wire is its center, the shield its braid."));
    m_coaxParts->setModel(new QStringListModel(m_coaxParts));
    m_coaxParts->setCaseSensitivity(Qt::CaseInsensitive);
    m_coaxParts->setFilterMode(Qt::MatchContains);
    m_impedance->setAccessibleName(tr("Impedance"));
    m_impedance->setToolTip(tr("Checked against the connectors at its ends. Empty = as the Parts Library says."));
    m_partNumber->setToolTip(tr("Part number of the cable, counted in the BOM by length."));
    m_shieldPartNumber->setToolTip(tr("Braid or foil you shield the wires with, counted in the BOM by length."));
    m_wires->setWordWrap(true);
    m_wires->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_shield->setWordWrap(true);
    m_addShield->setToolTip(tr("Adds a shield (drain) wire to this cable on the schematic. Draw its ends to where the shield lands."));

    auto *shieldButtons = new QHBoxLayout;
    shieldButtons->addWidget(m_addShield);
    shieldButtons->addWidget(m_removeShield);
    shieldButtons->addStretch();

    // A row whose field is a layout needs its label's buddy set by hand, or the '&' shows.
    auto buddyLabel = [this](const QString &text, QWidget *buddy) {
        auto *label = new QLabel(text, this);
        label->setBuddy(buddy);
        return label;
    };

    auto *form = new QFormLayout;
    form->addRow(tr("&Label:"), m_label);
    form->addRow(QString(), m_twisted);
    m_layLabel = buddyLabel(tr("One twist ever&y:"), m_layLength);
    form->addRow(m_layLabel, withUnits(m_layLength, m_layUnits));
    form->addRow(buddyLabel(tr("Len&gth override:"), m_lengthOverride), withUnits(m_lengthOverride, m_lengthUnits));
    form->addRow(tr("&Source:"), m_source);
    form->addRow(QString(), m_coax);
    form->addRow(tr("Cable part nu&mber:"), m_partNumber);
    form->addRow(buddyLabel(tr("&Impedance:"), m_impedance), withUnits(m_impedance, new QLabel(tr("Ω"), this)));
    form->addRow(buddyLabel(tr("&Jacket diameter:"), m_jacket), withUnits(m_jacket, m_jacketUnits));
    form->addRow(tr("Wires:"), m_wires);

    auto *shieldBox = new QGroupBox(tr("Shield"), this);
    auto *shieldForm = new QFormLayout(shieldBox);
    shieldForm->addRow(tr("Shield wire:"), m_shield);
    shieldForm->addRow(QString(), shieldButtons);
    shieldForm->addRow(tr("Pa&rt number:"), m_shieldPartNumber);

    auto *notesForm = new QFormLayout;
    notesForm->addRow(tr("&Notes:"), m_notes);

    // Rows keep their natural height at the top; only the stretch takes the extra space.
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(shieldBox);
    layout->addLayout(notesForm);
    layout->addStretch(1);

    for (QLineEdit *edit : {m_label, m_layLength, m_partNumber, m_impedance, m_jacket, m_shieldPartNumber})
        connect(edit, &QLineEdit::editingFinished, this, &CablePanel::commit);
    connect(m_lengthOverride, &QLineEdit::editingFinished, this, &CablePanel::commitLength);
    connect(m_twisted, &QCheckBox::toggled, this, &CablePanel::commit);
    connect(m_coax, &QCheckBox::toggled, this, &CablePanel::commit);
    connect(m_coaxParts, qOverload<const QString &>(&QCompleter::activated), this, &CablePanel::commit, Qt::QueuedConnection);
    connect(m_source, &QComboBox::activated, this, &CablePanel::commit);
    m_notes->onCommit = [this] { commit(); };
    connect(m_addShield, &QPushButton::clicked, this, [this] { emit addShieldRequested(m_id); });
    connect(m_removeShield, &QPushButton::clicked, this, [this] {
        if (auto command = removeShieldWire(m_document->model(), m_id))
            m_document->undoStack()->push(command.release());
    });

    HarnessModel *model = document->model();
    // The wire list names wires; a shield wire's name can change too.
    for (auto signal : {&HarnessModel::entityChanged, &HarnessModel::entityAdded, &HarnessModel::entityRemoved}) {
        connect(model, signal, this, [this](EntityKind kind, const QString &) {
            if (kind == EntityKind::Cable || kind == EntityKind::Wire)
                refresh();
        });
    }
    connect(model, &HarnessModel::infoChanged, this, &CablePanel::refresh); // units
    connect(model, &HarnessModel::libraryChanged, this, &CablePanel::refresh);
}

void CablePanel::setCable(const QString &id)
{
    m_id = id;
    refresh();
}

void CablePanel::refresh()
{
    const Harness &h = m_document->model()->harness();
    const Cable *c = m_document->model()->find<Cable>(m_id);
    if (!c)
        return;
    const Units units = h.info.units;
    const QSignalBlocker b1(m_label), b2(m_twisted), b3(m_layLength), b4(m_source), b5(m_partNumber), b6(m_jacket),
        b7(m_shieldPartNumber), b8(m_coax), b9(m_impedance), b10(m_lengthOverride);
    const Library &library = m_document->model()->library();
    const bool one = c->singleConductor();
    m_coax->setVisible(one);
    m_coax->setChecked(c->coax);
    m_coax->setEnabled(!c->coax || c->shielded());
    m_twisted->setVisible(!one);
    m_layLength->setVisible(!one);
    m_layUnits->setVisible(!one);
    if (QWidget *label = m_layLabel)
        label->setVisible(!one);
    m_impedance->setEnabled(c->coax);
    m_impedance->setText(c->impedanceOhm ? QLocale().toString(*c->impedanceOhm) : QString());
    const auto known = calc::cableImpedanceOhm(library, *c);
    m_impedance->setPlaceholderText(known ? QLocale().toString(*known) : tr("not set"));
    // The library's coaxes, offered as the part number is typed.
    QStringList coaxes;
    for (const CoaxPart &p : library.coaxParts)
        coaxes << p.partNumber;
    static_cast<QStringListModel *>(m_coaxParts->model())->setStringList(coaxes);
    m_partNumber->setCompleter(c->coax ? m_coaxParts : nullptr);
    m_label->setText(c->label);
    m_twisted->setChecked(c->twisted);
    m_layLength->setText(c->layLengthMm ? formatLength(*c->layLengthMm, units, false) : QString());
    m_layLength->setEnabled(c->twisted);
    m_layUnits->setText(unitsSymbol(units));
    m_jacketUnits->setText(unitsSymbol(units));
    m_lengthUnits->setText(unitsSymbol(units));
    std::optional<double> typed;
    bool same = true;
    bool first = true;
    for (const QString &id : lengthWires()) {
        const Wire *w = m_document->model()->find<Wire>(id);
        if (!w)
            continue;
        same = same && (first || w->lengthOverrideMm == typed);
        typed = w->lengthOverrideMm;
        first = false;
    }
    m_lengthOverride->setText(same && typed ? QLocale().toString(mmToUnits(*typed, units), 'f', 2) : QString());
    m_lengthOverride->setPlaceholderText(same ? tr("none") : tr("(multiple)"));
    m_source->setCurrentIndex(m_source->findData(int(c->source)));
    m_source->setEnabled(!c->coax);
    const bool bought = c->source == CableSource::Bought;
    m_partNumber->setText(c->partNumber);
    m_partNumber->setEnabled(bought);
    m_jacket->setText(c->jacketOdMm ? formatLength(*c->jacketOdMm, units, false) : QString());
    m_jacket->setEnabled(bought);
    const auto jacket = calc::cableJacketMm(library, *c);
    m_jacket->setPlaceholderText(jacket ? formatLength(*jacket, units, false) : tr("not set"));
    QStringList wires;
    for (const QString &id : c->wireIds) {
        if (const Wire *w = m_document->model()->find<Wire>(id))
            wires << describeWire(h, *w);
    }
    m_wires->setText(wires.join(QLatin1Char('\n')));
    const Wire *shield = c->shielded() ? m_document->model()->find<Wire>(c->shieldWireId) : nullptr;
    m_shield->setText(shield ? describeWire(h, *shield) : tr("None"));
    m_addShield->setVisible(!shield);
    m_removeShield->setVisible(shield != nullptr);
    m_shieldPartNumber->setText(c->shieldPartNumber);
    m_shieldPartNumber->setEnabled(shield && !bought);
    m_notes->setTextIfDifferent(c->notes);
}

QSet<QString> CablePanel::lengthWires() const
{
    const Cable *c = m_document->model()->find<Cable>(m_id);
    if (!c)
        return {};
    QSet<QString> ids(c->wireIds.begin(), c->wireIds.end());
    // The shield of a single wire goes with that wire by itself (setLengthOverride()).
    if (c->shielded() && !c->singleConductor())
        ids.insert(c->shieldWireId);
    return ids;
}

void CablePanel::commitLength()
{
    if (!m_lengthOverride->isModified())
        return; // not typed in: the shown text is rounded, or empty for "(multiple)"
    std::optional<double> mm;
    if (!m_lengthOverride->text().trimmed().isEmpty()) {
        mm = readTypedLength(m_lengthOverride, m_document->model()->harness().info.units);
        if (!mm) {
            refresh();
            return;
        }
    }
    auto command = setLengthOverride(m_document->model(), lengthWires(), mm);
    if (command->childCount() > 0)
        m_document->undoStack()->push(command.release());
    else
        refresh(); // e.g. a pre-made lead always has a length: shown again
}

void CablePanel::commit()
{
    HarnessModel *model = m_document->model();
    const Cable *current = model->find<Cable>(m_id);
    if (!current)
        return;
    const Units units = model->harness().info.units;
    // Empty = not set; text that is not a positive length keeps the stored value.
    auto readLength = [&](QLineEdit *edit, std::optional<double> stored) -> std::optional<double> {
        if (edit->text().trimmed().isEmpty())
            return std::nullopt;
        if (stored && edit->text() == formatLength(*stored, units, false))
            return stored;
        const auto mm = readTypedLength(edit, units, 1e-6);
        return mm ? mm : stored;
    };
    Cable updated = *current;
    updated.label = m_label->text().trimmed();
    updated.twisted = m_twisted->isChecked();
    updated.layLengthMm = readLength(m_layLength, current->layLengthMm);
    updated.source = CableSource(m_source->currentData().toInt());
    // One wire without a shield is a cable only as a coax (a file with less does not load).
    updated.coax = updated.singleConductor() && (m_coax->isChecked() || !updated.shielded());
    if (updated.coax) {
        updated.source = CableSource::Bought;
        updated.twisted = false;
    }
    if (const QString typed = m_impedance->text().trimmed(); typed.isEmpty()) {
        updated.impedanceOhm.reset();
    } else {
        bool ok = false;
        double value = QLocale().toDouble(typed, &ok);
        if (!ok)
            value = typed.toDouble(&ok);
        if (ok && value > 0)
            updated.impedanceOhm = value;
    }
    updated.partNumber = m_partNumber->text().trimmed();
    updated.jacketOdMm = readLength(m_jacket, current->jacketOdMm);
    updated.shieldPartNumber = m_shieldPartNumber->text().trimmed();
    updated.notes = m_notes->toPlainText();
    if (updated != *current)
        m_document->undoStack()->push(new UpdateEntityCommand<Cable>(model, updated, tr("Edit cable")));
    else
        refresh(); // restore text that was not accepted
}

} // namespace tbh::app
