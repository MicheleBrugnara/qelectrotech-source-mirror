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
#include "setlogicalmodelcommand.h"

#include "../qetproject.h"

SetLogicalModelCommand::SetLogicalModelCommand(QETProject *project,
											   const LogicalModel &before,
											   const LogicalModel &after,
											   const QString &text,
											   QUndoCommand *parent) :
	QUndoCommand(text, parent),
	m_project(project),
	m_before(before),
	m_after(after)
{}

void SetLogicalModelCommand::undo()
{
	if (m_project)
		m_project->setLogicalModel(m_before);
	QUndoCommand::undo();
}

void SetLogicalModelCommand::redo()
{
	if (m_project)
		m_project->setLogicalModel(m_after);
	QUndoCommand::redo();
}
