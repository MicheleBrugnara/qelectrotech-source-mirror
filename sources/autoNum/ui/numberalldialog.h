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
#ifndef NUMBERALLDIALOG_H
#define NUMBERALLDIALOG_H

#include "../numberall.h"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QGroupBox;
class QLabel;
class QTreeWidget;
class QETProject;

/**
	@brief The NumberAllDialog class
	Numbers the whole project from a ready-made style: the user picks how
	element labels and wire numbers look, sees every label that changes,
	and numbers everything as one undo step (see NumberAll).
*/
class NumberAllDialog : public QDialog
{
	Q_OBJECT

	public:
		explicit NumberAllDialog(QETProject *project, QWidget *parent = nullptr);

		NumberAll::Options options() const;

	public slots:
		void accept() override;

	private slots:
		void updatePreview();

	private:
		QPointer<QETProject> m_project;
		NumberAll::Plan m_plan;

		QGroupBox *m_elements = nullptr;
		QComboBox *m_element_style = nullptr;
		QCheckBox *m_dash = nullptr;
		QCheckBox *m_terminals = nullptr;
		QCheckBox *m_frozen = nullptr;
		QGroupBox *m_wires = nullptr;
		QComboBox *m_wire_style = nullptr;
		QTreeWidget *m_preview = nullptr;
		QLabel *m_summary = nullptr;
		QDialogButtonBox *m_buttons = nullptr;
};

#endif // NUMBERALLDIALOG_H
