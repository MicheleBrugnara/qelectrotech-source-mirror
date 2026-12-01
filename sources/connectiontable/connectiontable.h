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

#include "logicalmodel.h"

#include <QHash>
#include <QList>
#include <QPointF>
#include <QString>

class Conductor;
class Diagram;
class DiagramEventAddElement;
class Element;
class ElementsLocation;
class QETProject;
class QUndoCommand;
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
	Element *placeBeside(Terminal *from, const ElementsLocation &location,
						 QString *error, QUndoCommand *parent, const QString &potential);
	bool connect(Terminal *a, Terminal *b, QString *error = nullptr);
	bool rename(Terminal *terminal, const QString &name);

	/*
		The components of the project not drawn yet (LogicalModel): added,
		connected, then placed on a folio. An end of a connection is a
		terminal of one of them or of a symbol drawn, by uuid and name.
	*/
	using End = LogicalModel::End;

	Element *findElement(QETProject *project, const QUuid &uuid);
	Element *drawnAs(QETProject *project, const QUuid &device);
	Terminal *terminalOf(QETProject *project, const End &end);
	End endOf(QETProject *project, Terminal *terminal);
	QString deviceLabel(QETProject *project, const QUuid &device);
	QString endText(QETProject *project, const End &end);
	QStringList usedLabels(QETProject *project);
	QString suggestedLabel(const ElementsLocation &symbol);

	QUuid addDevice(QETProject *project, const ElementsLocation &symbol,
					const QString &label, const End &connect_to = End(),
					QString *error = nullptr);
	bool connectEnds(QETProject *project, const End &a, const End &b,
					 QString *error = nullptr);
	void disconnectEnds(QETProject *project, const End &a, const End &b);
	bool removeDevice(QETProject *project, const QUuid &device);
	bool relabelDevice(QETProject *project, const QUuid &device, const QString &label);
	bool connectToPotential(QETProject *project, const End &end, const QString &name,
							QString *error = nullptr);
		/// Where the rail of a potential runs on a folio: Auto puts 0V,
		/// M, N and PE at the bottom, the others at the top
	enum class RailPlace { Auto, Top, Bottom };
	bool drawPotential(QETProject *project, const QUuid &potential,
					   QString *error = nullptr, RailPlace place = RailPlace::Auto);
		/// Each of @p connections whose ends are drawn on two folios: a
		/// going arrow wired to the end on the first folio, a coming
		/// arrow wired to the other, linked together. How many were drawn.
	using Connection = LogicalModel::Connection;
	int drawAcross(QETProject *project, const QList<Connection> &connections,
				   QString *error = nullptr);
			/// "Wire 12 (-K1:A1 - -A1:Q0.0), folio 2"
	QString wireText(QETProject *project, Conductor *wire);
		/// Connect @p end to the drawn wire @p wire: on its folio, with a
		/// wire from its nearest end, on the same potential; else to a
		/// named end of it, wired once they are on one folio or drawn
		/// with folio arrows
	bool connectToWire(QETProject *project, const End &end, Conductor *wire,
					   QString *error = nullptr);
		bool renamePotential(QETProject *project, const QUuid &potential, const QString &name);
	bool removePotential(QETProject *project, const QUuid &potential);
	QString normalizedSection(const QString &section);
	bool addSection(QETProject *project, const QString &section);
	bool setDeviceSection(QETProject *project, const QUuid &device, const QString &section);
	bool renameSection(QETProject *project, const QString &from, const QString &to);
	bool removeSection(QETProject *project, const QString &section);
	bool setDevicePins(QETProject *project, const QUuid &device, const QStringList &pins);
		/// Whether @p device, a component or a symbol drawn, is a coil:
		/// its symbol is a master that contacts are linked to
	bool isCoil(QETProject *project, const QUuid &device);
		/// The coil that @p device is a contact of, else a null uuid
	QUuid coilOf(QETProject *project, const QUuid &device);
		/// The contacts of the coil @p coil: the components added for it
		/// and the symbols drawn linked to it
	QList<QUuid> contactsOf(QETProject *project, const QUuid &coil);
		/// Add a normally open (or, @p closed, closed) contact of the coil
		/// @p coil, to place: linked to the coil once both are drawn
	QUuid addContact(QETProject *project, const QUuid &coil, bool closed,
					 QString *error = nullptr);
		/// Whether @p device, a component or a symbol drawn, is a contact
		/// that can be linked to a coil
	bool isContact(QETProject *project, const QUuid &device);
		/// The coils of the project: components, and symbols drawn
	QList<QUuid> coils(QETProject *project);
		/// Make @p contact a contact of @p coil: linked now if both are
		/// drawn, else once they are
	bool setCoil(QETProject *project, const QUuid &contact, const QUuid &coil,
				 QString *error = nullptr);

	DiagramEventAddElement *beginPlacing(QETProject *project, const QUuid &device,
										 Diagram *diagram, const QPointF &pos);
	void finishPlacing(Element *placed, const QUuid &device, QUndoCommand *undo);
}

#endif // CONNECTIONTABLE_H
