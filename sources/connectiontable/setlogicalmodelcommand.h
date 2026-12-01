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
// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SETLOGICALMODELCOMMAND_H
#define SETLOGICALMODELCOMMAND_H

#include "logicalmodel.h"

#include <QPointer>
#include <QUndoCommand>

class QETProject;

/**
	@brief The SetLogicalModelCommand class
	A change of the components not drawn yet and of their connections
	(QETProject::logicalModel()): the whole model before and after, which
	is small.
*/
class SetLogicalModelCommand : public QUndoCommand
{
	public:
		SetLogicalModelCommand(QETProject *project, const LogicalModel &before,
							   const LogicalModel &after, const QString &text,
							   QUndoCommand *parent = nullptr);
		void undo() override;
		void redo() override;

	private:
		QPointer<QETProject> m_project;
		LogicalModel m_before;
		LogicalModel m_after;
};

#endif // SETLOGICALMODELCOMMAND_H
