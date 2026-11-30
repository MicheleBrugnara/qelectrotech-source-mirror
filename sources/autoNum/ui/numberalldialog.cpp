/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "numberalldialog.h"

#include <diagram.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/element.h>
#include <qetinformation.h>
#include <qetproject.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

NumberAllDialog::NumberAllDialog(QETProject *project, QWidget *parent) :
	QDialog(parent),
	m_project(project)
{
	setWindowTitle(tr("Number the whole project"));

	auto *intro = new QLabel(
		tr("Give every element and every wire of the project a number, "
		   "in sheet order and, on a sheet, from the top left. "
		   "Run it again after a change to number everything again. "
		   "It is one step to undo."));
	intro->setWordWrap(true);

		//Elements
	m_elements = new QGroupBox(tr("Elements"));
	m_elements->setCheckable(true);
	m_element_style = new QComboBox;
	m_element_style->addItem(tr("Prefix and number: -K1, -K2, -Q1"),
							 static_cast<int>(NumberAll::ElementStyle::PrefixNumber));
	m_element_style->addItem(tr("Prefix, sheet and number on the sheet: -K3.1"),
							 static_cast<int>(NumberAll::ElementStyle::PrefixFolioNumber));
	m_element_style->addItem(tr("Prefix, sheet and column: -K3.4"),
							 static_cast<int>(NumberAll::ElementStyle::PrefixFolioColumn));
	m_dash = new QCheckBox(tr("Start labels with a dash (-K1)"));
	m_dash->setChecked(true);
	m_terminals = new QCheckBox(tr("Number terminals too"));
	m_frozen = new QCheckBox(tr("Number frozen labels too"));
	auto *elements_layout = new QFormLayout(m_elements);
	elements_layout->addRow(tr("Style:"), m_element_style);
	elements_layout->addRow(m_dash);
	elements_layout->addRow(m_terminals);
	elements_layout->addRow(m_frozen);

		//Wires
	m_wires = new QGroupBox(tr("Wires"));
	m_wires->setCheckable(true);
	m_wire_style = new QComboBox;
	m_wire_style->addItem(tr("Number: 1, 2, 3"),
						  static_cast<int>(NumberAll::WireStyle::Number));
	m_wire_style->addItem(tr("Sheet and number on the sheet: 3.1, 3.2"),
						  static_cast<int>(NumberAll::WireStyle::FolioNumber));
	auto *wires_layout = new QFormLayout(m_wires);
	wires_layout->addRow(tr("Style:"), m_wire_style);

		//What changes
	m_preview = new QTreeWidget;
	m_preview->setRootIsDecorated(false);
	m_preview->setAlternatingRowColors(true);
	m_preview->setHeaderLabels({tr("Sheet"), tr("Kind"), tr("Now"), tr("After")});
	m_preview->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	m_summary = new QLabel;
	m_summary->setWordWrap(true);

	m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	m_buttons->button(QDialogButtonBox::Ok)->setText(tr("Number"));
	connect(m_buttons, &QDialogButtonBox::accepted, this, &NumberAllDialog::accept);
	connect(m_buttons, &QDialogButtonBox::rejected, this, &NumberAllDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(intro);
	auto *options_layout = new QHBoxLayout;
	options_layout->addWidget(m_elements);
	options_layout->addWidget(m_wires);
	layout->addLayout(options_layout);
	layout->addWidget(new QLabel(tr("What changes:")));
	layout->addWidget(m_preview, 1);
	layout->addWidget(m_summary);
	layout->addWidget(m_buttons);

	connect(m_elements, &QGroupBox::toggled, this, &NumberAllDialog::updatePreview);
	connect(m_wires, &QGroupBox::toggled, this, &NumberAllDialog::updatePreview);
	connect(m_element_style, &QComboBox::currentIndexChanged,
			this, &NumberAllDialog::updatePreview);
	connect(m_wire_style, &QComboBox::currentIndexChanged,
			this, &NumberAllDialog::updatePreview);
	for (QCheckBox *box : {m_dash, m_terminals, m_frozen}) {
		connect(box, &QCheckBox::toggled, this, &NumberAllDialog::updatePreview);
	}

	resize(760, 560);
	updatePreview();
}

/**
	@brief NumberAllDialog::options
	@return the options chosen in the dialog
*/
NumberAll::Options NumberAllDialog::options() const
{
	NumberAll::Options options;
	options.elements = m_elements->isChecked();
	options.element_style = static_cast<NumberAll::ElementStyle>(
								m_element_style->currentData().toInt());
	options.dash = m_dash->isChecked();
	options.terminals = m_terminals->isChecked();
	options.frozen = m_frozen->isChecked();
	options.wires = m_wires->isChecked();
	options.wire_style = static_cast<NumberAll::WireStyle>(
							 m_wire_style->currentData().toInt());
	return options;
}

/**
	@brief NumberAllDialog::updatePreview
	Work out again what numbering does with the options chosen, and show
	every label which changes.
*/
void NumberAllDialog::updatePreview()
{
	m_preview->clear();
	m_plan = NumberAll::plan(m_project, options());

	const QString none = tr("(none)");
	QList<QTreeWidgetItem *> rows;
	for (const auto &group : std::as_const(m_plan.groups)) {
		for (const auto &change : group.changes) {
			if (!change.element) continue;
			const QString before = change.element->actualLabel();
			const QString after = change.new_infos
					.value(QETInformation::ELMT_LABEL).toString();
			if (before == after) continue;
			auto *row = new QTreeWidgetItem;
			row->setData(0, Qt::DisplayRole,
						 change.element->diagram()
						 ? change.element->diagram()->folioIndex() + 1 : 0);
			row->setText(1, tr("Element"));
			row->setText(2, before.isEmpty() ? none : before);
			row->setText(3, after);
			rows << row;
		}
	}
		//One row per potential: its wires share the number
	QSet<QString> shown;
	for (const auto &change : std::as_const(m_plan.wires.changes)) {
		if (!change.wire
				|| change.old_properties.text == change.new_properties.text
				|| shown.contains(change.new_properties.text)) {
			continue;
		}
		shown.insert(change.new_properties.text);
		auto *row = new QTreeWidgetItem;
		row->setData(0, Qt::DisplayRole,
					 change.wire->diagram()
					 ? change.wire->diagram()->folioIndex() + 1 : 0);
		row->setText(1, tr("Wire"));
		row->setText(2, change.old_properties.text.isEmpty()
						? none : change.old_properties.text);
		row->setText(3, change.new_properties.text);
		rows << row;
	}
	m_preview->addTopLevelItems(rows);

	QStringList summary;
	summary << tr("%n elements get a new label.", "", m_plan.elementChanges)
			<< tr("%n wire numbers change.", "", m_plan.wireChanges);
	if (m_plan.frozen) {
		summary << tr("%n elements with a frozen label are left as they are.",
					  "", m_plan.frozen);
	}
	if (m_plan.noPrefix) {
		summary << tr("%n elements have no prefix and are left as they are.",
					  "", m_plan.noPrefix);
	}
	if (!m_plan.duplicates.isEmpty()) {
		summary << tr("Warning: %n labels would be used twice, such as %1. "
					  "Choose a style with a number on the sheet.",
					  "", static_cast<int>(m_plan.duplicates.size()))
				   .arg(m_plan.duplicates.first());
	}
	m_summary->setText(summary.join(QLatin1Char(' ')));
	m_buttons->button(QDialogButtonBox::Ok)->setEnabled(
				!rows.isEmpty() && m_project && !m_project->isReadOnly());
}

/**
	@brief NumberAllDialog::accept
	Number the project as the preview shows, then close.
*/
void NumberAllDialog::accept()
{
	if (m_project) {
			//Worked out again: what is numbered is what the project holds now
		NumberAll::apply(m_project, NumberAll::plan(m_project, options()));
	}
	QDialog::accept();
}
