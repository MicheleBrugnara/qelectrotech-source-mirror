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
#include "logicalmodel.h"

#include <QRegularExpression>

bool LogicalModel::Device::operator==(const Device &o) const
{
	return uuid == o.uuid && label == o.label && symbol == o.symbol
		&& name == o.name && description == o.description
		&& pins == o.pins && placed == o.placed && section == o.section
		&& master == o.master;
}

int LogicalModel::indexOf(const QUuid &device) const
{
	for (int i = 0; i < devices.size(); ++i)
		if (devices.at(i).uuid == device)
			return i;
	return -1;
}

/**
	@return the contacts of the coil @p master, components of the model
*/
QList<QUuid> LogicalModel::contactsOf(const QUuid &master) const
{
	QList<QUuid> contacts;
	if (master.isNull())
		return contacts;
	for (const Device &device : devices)
		if (device.master == master)
			contacts.append(device.uuid);
	return contacts;
}

/**
	@return the index of the component drawn as the symbol @p element,
	or -1
*/
int LogicalModel::indexOfPlaced(const QUuid &element) const
{
	if (element.isNull())
		return -1;
	for (int i = 0; i < devices.size(); ++i)
		if (devices.at(i).placed == element)
			return i;
	return -1;
}

QList<LogicalModel::Connection> LogicalModel::connectionsOf(const End &end) const
{
	QList<Connection> list;
	for (const Connection &connection : connections)
		if (connection.has(end))
			list.append(connection);
	return list;
}

/**
	@return whether @p a and @p b are connected now and were not before
*/
bool LogicalModel::connect(const End &a, const End &b)
{
	if (a.device.isNull() || b.device.isNull() || a == b)
		return false;
	for (const Connection &connection : std::as_const(connections))
		if (connection.joins(a, b))
			return false;
	connections.append({a, b});
	return true;
}

void LogicalModel::disconnect(const End &a, const End &b)
{
	for (int i = connections.size() - 1; i >= 0; --i)
		if (connections.at(i).joins(a, b))
			connections.removeAt(i);
}

/**
	Take the component @p device out of the model, with its connections
*/
void LogicalModel::removeDevice(const QUuid &device)
{
	const int index = indexOf(device);
	if (index >= 0)
		devices.removeAt(index);
	const int potential = indexOfPotential(device);
	if (potential >= 0)
		potentials.removeAt(potential);
	for (Device &contact : devices)
		if (contact.master == device)
			contact.master = QUuid();
	for (int i = connections.size() - 1; i >= 0; --i)
		if (connections.at(i).from.device == device
			|| connections.at(i).to.device == device)
			connections.removeAt(i);
}

int LogicalModel::indexOfPotential(const QUuid &uuid) const
{
	for (int i = 0; i < potentials.size(); ++i)
		if (potentials.at(i).uuid == uuid)
			return i;
	return -1;
}

int LogicalModel::indexOfPotential(const QString &name) const
{
	for (int i = 0; i < potentials.size(); ++i)
		if (potentials.at(i).name.compare(name, Qt::CaseInsensitive) == 0)
			return i;
	return -1;
}

bool LogicalModel::labelIsUsed(const QString &label) const
{
	for (const Device &device : devices)
		if (device.label.compare(label, Qt::CaseInsensitive) == 0)
			return true;
	return false;
}

/**
	@return @p label, or when it is in @p used, the same with the next
	number not used: "-K1" gives "-K2" when -K1 is used, "-B" gives "-B1"
*/
QString LogicalModel::nextLabel(const QString &label, const QStringList &used)
{
	auto isUsed = [&used](const QString &l) {
		return used.contains(l, Qt::CaseInsensitive);
	};
	if (label.isEmpty())
		return label;
	static const QRegularExpression number(QStringLiteral("^(.*?)(\\d+)$"));
	const auto match = number.match(label);
		//"-K1" stays when free; "-K" is numbered, from 1
	if (match.hasMatch() && !isUsed(label))
		return label;
	const QString stem = match.hasMatch() ? match.captured(1) : label;
	int n = match.hasMatch() ? match.captured(2).toInt() : 0;
	QString candidate;
	do {
		candidate = stem + QString::number(++n);
	} while (isUsed(candidate));
	return candidate;
}

QStringList LogicalModel::expandPins(const QString &text)
{
		//A PLC address: byte.bit, the bits from 0 to 7
	static const QRegularExpression bits(QStringLiteral(
		"^(\\D*?)(\\d+)\\.([0-7])\\s*-\\s*(\\D*?)(\\d+)\\.([0-7])$"));
	static const QRegularExpression numbers(QStringLiteral(
		"^(.*?)(\\d+)\\s*-\\s*(\\D*?)(\\d+)$"));
		//Not to run away on a typing slip
	constexpr int MaxRange = 512;
	QStringList pins;
	auto add = [&pins](const QString &pin) {
		if (!pin.isEmpty() && !pins.contains(pin))
			pins.append(pin);
	};
	const QStringList tokens = text.split(QRegularExpression(QStringLiteral("[\\n,;]")));
	for (QString token : tokens) {
		token = token.trimmed();
		auto match = bits.match(token);
		if (match.hasMatch() && (match.captured(4).isEmpty()
								 || match.captured(4) == match.captured(1))) {
			const int first = match.captured(2).toInt() * 8 + match.captured(3).toInt();
			const int last = match.captured(5).toInt() * 8 + match.captured(6).toInt();
			if (last >= first && last - first < MaxRange) {
				for (int n = first; n <= last; ++n)
					add(QStringLiteral("%1%2.%3").arg(match.captured(1)).arg(n / 8).arg(n % 8));
				continue;
			}
		}
		match = numbers.match(token);
		if (match.hasMatch() && (match.captured(3).isEmpty()
								 || match.captured(3) == match.captured(1))) {
			const int first = match.captured(2).toInt();
			const int last = match.captured(4).toInt();
			if (last >= first && last - first < MaxRange) {
				for (int n = first; n <= last; ++n)
					add(match.captured(1) + QString::number(n));
				continue;
			}
		}
		add(token);
	}
	return pins;
}

QDomElement LogicalModel::toXml(QDomDocument &document) const
{
	QDomElement root = document.createElement(QStringLiteral("logicaldevices"));
	for (const Device &device : devices) {
		QDomElement e = document.createElement(QStringLiteral("device"));
		e.setAttribute(QStringLiteral("uuid"), device.uuid.toString());
		e.setAttribute(QStringLiteral("label"), device.label);
		e.setAttribute(QStringLiteral("symbol"), device.symbol);
		e.setAttribute(QStringLiteral("name"), device.name);
		if (!device.description.isEmpty())
			e.setAttribute(QStringLiteral("description"), device.description);
		if (!device.placed.isNull())
			e.setAttribute(QStringLiteral("placed"), device.placed.toString());
		if (!device.section.isEmpty())
			e.setAttribute(QStringLiteral("section"), device.section);
		if (!device.master.isNull())
			e.setAttribute(QStringLiteral("master"), device.master.toString());
		for (const QString &pin : device.pins) {
			QDomElement p = document.createElement(QStringLiteral("pin"));
			p.setAttribute(QStringLiteral("name"), pin);
			e.appendChild(p);
		}
		root.appendChild(e);
	}
	for (const QString &section : sections) {
		QDomElement e = document.createElement(QStringLiteral("section"));
		e.setAttribute(QStringLiteral("name"), section);
		root.appendChild(e);
	}
	for (const Potential &potential : potentials) {
		QDomElement e = document.createElement(QStringLiteral("potential"));
		e.setAttribute(QStringLiteral("uuid"), potential.uuid.toString());
		e.setAttribute(QStringLiteral("name"), potential.name);
		root.appendChild(e);
	}
	for (const Connection &connection : connections) {
		QDomElement e = document.createElement(QStringLiteral("connection"));
		e.setAttribute(QStringLiteral("from"), connection.from.device.toString());
		e.setAttribute(QStringLiteral("from_pin"), connection.from.pin);
		e.setAttribute(QStringLiteral("to"), connection.to.device.toString());
		e.setAttribute(QStringLiteral("to_pin"), connection.to.pin);
		root.appendChild(e);
	}
	return root;
}

LogicalModel LogicalModel::fromXml(const QDomElement &element)
{
	LogicalModel model;
	for (QDomElement e = element.firstChildElement(QStringLiteral("device")); !e.isNull();
		 e = e.nextSiblingElement(QStringLiteral("device"))) {
		Device device;
		device.uuid = QUuid(e.attribute(QStringLiteral("uuid")));
		if (device.uuid.isNull())
			continue;
		device.label = e.attribute(QStringLiteral("label"));
		device.symbol = e.attribute(QStringLiteral("symbol"));
		device.name = e.attribute(QStringLiteral("name"));
		device.description = e.attribute(QStringLiteral("description"));
		device.placed = QUuid(e.attribute(QStringLiteral("placed")));
		device.section = e.attribute(QStringLiteral("section"));
		device.master = QUuid(e.attribute(QStringLiteral("master")));
		for (QDomElement p = e.firstChildElement(QStringLiteral("pin")); !p.isNull();
			 p = p.nextSiblingElement(QStringLiteral("pin")))
			device.pins.append(p.attribute(QStringLiteral("name")));
		model.devices.append(device);
	}
	for (QDomElement e = element.firstChildElement(QStringLiteral("section")); !e.isNull();
		 e = e.nextSiblingElement(QStringLiteral("section"))) {
		const QString name = e.attribute(QStringLiteral("name")).trimmed();
		if (!name.isEmpty() && !model.sections.contains(name))
			model.sections.append(name);
	}
	for (QDomElement e = element.firstChildElement(QStringLiteral("potential")); !e.isNull();
		 e = e.nextSiblingElement(QStringLiteral("potential"))) {
		const Potential potential{QUuid(e.attribute(QStringLiteral("uuid"))),
								  e.attribute(QStringLiteral("name"))};
		if (!potential.uuid.isNull())
			model.potentials.append(potential);
	}
	for (QDomElement e = element.firstChildElement(QStringLiteral("connection")); !e.isNull();
		 e = e.nextSiblingElement(QStringLiteral("connection"))) {
		const End from{QUuid(e.attribute(QStringLiteral("from"))),
					   e.attribute(QStringLiteral("from_pin"))};
		const End to{QUuid(e.attribute(QStringLiteral("to"))),
					 e.attribute(QStringLiteral("to_pin"))};
		model.connect(from, to);
	}
	return model;
}
