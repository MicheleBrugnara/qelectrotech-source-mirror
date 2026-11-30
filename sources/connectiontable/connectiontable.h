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
#ifndef CONNECTIONTABLE_H
#define CONNECTIONTABLE_H

#include <QHash>
#include <QList>
#include <QString>

class Element;
class ElementsLocation;
class Terminal;

/**
	@brief The ConnectionTable namespace
	What the Components and connections panel shows and does, apart from
	the panel: the name of each terminal, what it is wired to, and the
	symbols and wires it adds. Each change is one step on the undo stack
	of the project.
*/
namespace ConnectionTable
{
		/// Whether @p element is listed: a symbol with terminals, not a
		/// junction, a folio report, a thumbnail or a wire definition
	bool isListed(const Element *element);

		/// The name of each terminal of @p element, by terminal: its own
		/// name, else the text drawn nearest to it (PinNames). A name
		/// found the second way is put in @p guessed.
	QHash<Terminal *, QString> pinNames(Element *element,
										QList<Terminal *> *guessed = nullptr);
		/// The name of @p element in the table: its label, else its name
	QString elementText(const Element *element);
		/// "K1:A1" for @p terminal, named @p pin_name
	QString pinText(const Terminal *terminal, const QString &pin_name);

		/// The terminals wired to @p terminal, through one wire each
	QList<Terminal *> wiredTo(const Terminal *terminal);

	Element *placeFrom(Terminal *from, const ElementsLocation &location,
					   QString *error = nullptr);
	bool connect(Terminal *a, Terminal *b, QString *error = nullptr);
	bool rename(Terminal *terminal, const QString &name);
}

#endif // CONNECTIONTABLE_H
