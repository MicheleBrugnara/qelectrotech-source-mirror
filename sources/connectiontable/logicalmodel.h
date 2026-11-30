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
#ifndef LOGICALMODEL_H
#define LOGICALMODEL_H

#include <QDomElement>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUuid>

/**
	@brief The LogicalModel class
	The components of a project before they are drawn, and the
	connections worked out between them: a PLC -A1 is added to the
	project with its terminals, I0.0 is connected to a sensor -B1, and
	only later are they placed on folios, page by page.

	A connection joins two ends. An end is a terminal, by its name, of a
	component of this model or of a symbol already drawn, by its uuid.
	Once both ends are drawn on the same folio, the connection becomes a
	wire and leaves the model.

	Kept in the project file as:
	@code
	<logicaldevices>
	  <device uuid="{...}" label="-A1" symbol="embed://import/cpu.elmt"
			  name="CPU 1214C" description="" placed="{element uuid}"
			  master="{coil, for a contact}">
	    <pin name="I0.0"/>
	  </device>
	  <connection from="{...}" from_pin="I0.0" to="{...}" to_pin="1"/>
	  <potential uuid="{...}" name="+24V"/>
	  <section name="Panel/Supply"/>
	</logicaldevices>
	@endcode
	A project without components to place is saved as before.
*/
class LogicalModel
{
	public:
		struct Device
		{
			QUuid uuid;
			QString label;
			QString symbol;        ///< collection path of its symbol
			QString name;          ///< the symbol's name
			QString description;
			QStringList pins;      ///< its terminals' names
			QUuid placed;          ///< the symbol drawn for it, once placed
			QString section;       ///< where it is listed, "Panel/Supply"
				/// The coil it is a contact of, a component of the model
				/// or a symbol drawn, by uuid: linked to it once placed
			QUuid master;

			bool operator==(const Device &o) const;
			bool operator!=(const Device &o) const {return !(*this == o);}
		};
		struct End
		{
			QUuid device;          ///< a component of the model or a drawn symbol
			QString pin;
			bool operator==(const End &o) const
			{return device == o.device && pin == o.pin;}
			bool operator!=(const End &o) const {return !(*this == o);}
		};
		struct Connection
		{
			End from;
			End to;
			bool joins(const End &a, const End &b) const
			{return (from == a && to == b) || (from == b && to == a);}
			bool has(const End &end) const {return from == end || to == end;}
			End other(const End &end) const {return from == end ? to : from;}
			bool operator==(const Connection &o) const
			{return from == o.from && to == o.to;}
		};

		QList<Device> devices;
			/// A named potential, as +24V, 0V, L1, PE: a terminal is
			/// connected to it as to the end {uuid, ""}
		struct Potential
		{
			QUuid uuid;
			QString name;
			bool operator==(const Potential &o) const
			{return uuid == o.uuid && name == o.name;}
		};

		QList<Connection> connections;
		QList<Potential> potentials;
			/// The sections made, even empty, as "Panel" and "Panel/Supply"
		QStringList sections;

		bool isEmpty() const
		{return devices.isEmpty() && connections.isEmpty() && potentials.isEmpty()
				&& sections.isEmpty();}
		bool operator==(const LogicalModel &o) const
		{return devices == o.devices && connections == o.connections
				&& potentials == o.potentials && sections == o.sections;}
		bool operator!=(const LogicalModel &o) const {return !(*this == o);}

		int indexOf(const QUuid &device) const;
		int indexOfPlaced(const QUuid &element) const;
		QList<QUuid> contactsOf(const QUuid &master) const;
		QList<Connection> connectionsOf(const End &end) const;
		bool connect(const End &a, const End &b);
		void disconnect(const End &a, const End &b);
		void removeDevice(const QUuid &device);
		int indexOfPotential(const QUuid &uuid) const;
		int indexOfPotential(const QString &name) const;
		bool labelIsUsed(const QString &label) const;

		QDomElement toXml(QDomDocument &document) const;
		static LogicalModel fromXml(const QDomElement &element);

			/// @p label numbered: "-K" gives "-K1", or "-K2" when -K1 is in
			/// @p used; "-K5" stays as it is unless it is used
		static QString nextLabel(const QString &label, const QStringList &used);
			/// The terminals written in @p text, one per line or comma,
			/// ranges expanded: "I0.0-I1.5" gives I0.0..I0.7, I1.0..I1.5;
			/// "X1:1-4" gives X1:1..X1:4. Each once, in order.
		static QStringList expandPins(const QString &text);
};

#endif // LOGICALMODEL_H
