// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/PreferencesDialog.h"

#include "Preferences.h"
#include "ui/TextSizeCombo.h"
#include "ui/UnitsCombo.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

namespace tbh::app {

PreferencesDialog::PreferencesDialog(QWidget *parent)
    : QDialog(parent)
    , m_defaultUnits(new QComboBox(this))
    , m_autosave(new QSpinBox(this))
    , m_panInput(new QComboBox(this))
    , m_wheelPans(new QCheckBox(tr("Scroll &wheel pans (Ctrl+wheel or pinch zooms)"), this))
    , m_circuitSuggestions(new QCheckBox(tr("&Suggest circuit text while typing"), this))
    , m_suggestionDefaults(new QLineEdit(this))
    , m_alwaysShowPanels(new QCheckBox(tr("Always show the Project, Properties and Problems &panels at startup"), this))
    , m_checkParts(new QCheckBox(tr("&Check terminals, seals and plugs against the parts library"), this))
    , m_wireColorDisplay(new QComboBox(this))
    , m_bomTextSize(new QComboBox(this))
    , m_bomWindowTextSize(new QComboBox(this))
    , m_rememberColumnWidths(new QCheckBox(tr("Remember table column &widths I drag"), this))
{
    setWindowTitle(tr("Preferences"));
    fillUnitsCombo(m_defaultUnits);
    setComboUnits(m_defaultUnits, preferences::defaultUnits());

    auto *form = new QFormLayout;
    form->addRow(tr("Default &units for new harnesses:"), m_defaultUnits);
    m_autosave->setRange(0, 60);
    m_autosave->setSuffix(tr(" min"));
    m_autosave->setSpecialValueText(tr("Off"));
    m_autosave->setValue(preferences::autosaveMinutes());
    m_autosave->setToolTip(tr("How often unsaved changes are saved to a recovery file, so they can be "
                              "recovered if the application closes unexpectedly."));
    form->addRow(tr("&Autosave for recovery every:"), m_autosave);
    m_panInput->addItem(tr("Middle-button drag"), int(preferences::PanInput::MiddleDrag));
    m_panInput->addItem(tr("Right-button drag (right-click still opens the menu)"),
                        int(preferences::PanInput::RightDrag));
    m_panInput->addItem(tr("Hold Space + left drag"), int(preferences::PanInput::SpaceDrag));
    m_panInput->setCurrentIndex(m_panInput->findData(int(preferences::panInput())));
    m_panInput->setToolTip(tr("How to pan the schematic and layout. A middle-button drag always pans."));
    form->addRow(tr("&Pan the canvas with:"), m_panInput);
    m_wheelPans->setChecked(preferences::wheelPans());
    m_wheelPans->setToolTip(tr("For touchpads: two-finger scrolling moves the view instead of "
                               "zooming."));
    form->addRow(m_wheelPans);
    m_circuitSuggestions->setChecked(preferences::circuitSuggestions());
    m_circuitSuggestions->setToolTip(tr("While you type a pin's circuit text, a list offers the quick "
                                        "choices below and the texts already used in the harness."));
    form->addRow(m_circuitSuggestions);
    m_suggestionDefaults->setText(preferences::circuitSuggestionDefaults().join(QStringLiteral(", ")));
    m_suggestionDefaults->setToolTip(tr("Comma separated, offered first."));
    m_suggestionDefaults->setEnabled(m_circuitSuggestions->isChecked());
    connect(m_circuitSuggestions, &QCheckBox::toggled, m_suggestionDefaults, &QWidget::setEnabled);
    form->addRow(tr("&Quick choices:"), m_suggestionDefaults);
    m_alwaysShowPanels->setChecked(preferences::alwaysShowPanels());
    m_alwaysShowPanels->setToolTip(tr("When unchecked, the panels open as you left them when the "
                                      "application last closed."));
    form->addRow(m_alwaysShowPanels);
    m_checkParts->setChecked(preferences::checkParts());
    m_checkParts->setToolTip(tr("Warns when a library terminal or seal does not suit its wire's size or "
                                "insulation, or a part is not listed for its housing. Parts that are not "
                                "in the library are never checked."));
    form->addRow(m_checkParts);
    m_wireColorDisplay->addItem(tr("Color swatch"), int(preferences::WireColorDisplay::Swatch));
    m_wireColorDisplay->addItem(tr("Color swatch and tinted rows"), int(preferences::WireColorDisplay::TintedRows));
    m_wireColorDisplay->addItem(tr("Text only"), int(preferences::WireColorDisplay::Off));
    m_wireColorDisplay->setCurrentIndex(m_wireColorDisplay->findData(int(preferences::wireColorDisplay())));
    m_wireColorDisplay->setToolTip(tr("How wire colors show in the BOM wire and cut list tables. Tinted rows "
                                      "are easy to tell apart from across the bench."));
    m_wireColorDisplay->setObjectName(QStringLiteral("wireColorDisplay"));
    form->addRow(tr("BOM wire &colors:"), m_wireColorDisplay);
    fillTextSizeCombo(m_bomTextSize);
    fillTextSizeCombo(m_bomWindowTextSize);
    setComboTextSize(m_bomTextSize, preferences::bomTextSize());
    setComboTextSize(m_bomWindowTextSize, preferences::bomWindowTextSize());
    m_bomTextSize->setObjectName(QStringLiteral("bomTextSize"));
    m_bomWindowTextSize->setObjectName(QStringLiteral("bomWindowTextSize"));
    m_bomTextSize->setToolTip(tr("Text size of the BOM tables. The Text size list on the BOM tab changes it "
                                 "too."));
    m_bomWindowTextSize->setToolTip(tr("Text size of the BOM when it is in a window of its own, for example on "
                                       "a second screen across the bench."));
    form->addRow(tr("BOM &text size:"), m_bomTextSize);
    form->addRow(tr("BOM text size in its own &window:"), m_bomWindowTextSize);
    m_rememberColumnWidths->setChecked(preferences::rememberColumnWidths());
    m_rememberColumnWidths->setObjectName(QStringLiteral("rememberColumnWidths"));
    m_rememberColumnWidths->setToolTip(tr("When unchecked, table columns fit their text. Drag a column "
                                          "header to reorder columns; right-click it to hide, show or "
                                          "reset them."));
    form->addRow(m_rememberColumnWidths);
    auto *hint = new QLabel(tr("Each harness file keeps its own units; change them in the "
                               "harness properties."),
                            this);
    hint->setWordWrap(true);
    hint->setEnabled(false);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(hint);
    layout->addStretch();
    layout->addWidget(buttons);
}

void PreferencesDialog::accept()
{
    preferences::setDefaultUnits(comboUnits(m_defaultUnits));
    preferences::setAutosaveMinutes(m_autosave->value());
    preferences::setPanInput(preferences::PanInput(m_panInput->currentData().toInt()));
    preferences::setWheelPans(m_wheelPans->isChecked());
    preferences::setCircuitSuggestions(m_circuitSuggestions->isChecked());
    preferences::setAlwaysShowPanels(m_alwaysShowPanels->isChecked());
    preferences::setCheckParts(m_checkParts->isChecked());
    preferences::setWireColorDisplay(preferences::WireColorDisplay(m_wireColorDisplay->currentData().toInt()));
    preferences::setBomTextSize(comboTextSize(m_bomTextSize));
    preferences::setBomWindowTextSize(comboTextSize(m_bomWindowTextSize));
    preferences::setRememberColumnWidths(m_rememberColumnWidths->isChecked());
    QStringList defaults;
    for (const QString &text : m_suggestionDefaults->text().split(u','))
        if (!text.trimmed().isEmpty())
            defaults << text.trimmed();
    preferences::setCircuitSuggestionDefaults(defaults);
    QDialog::accept();
}

} // namespace tbh::app
