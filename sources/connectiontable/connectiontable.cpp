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
#include "connectiontable.h"
#include "pinnames.h"
#include "setlogicalmodelcommand.h"

#include <ElementsCollection/elementslocation.h>
#include <conductorautonumerotation.h>
#include <diagramevent/diagrameventaddelement.h>
#include <qetinformation.h>
#include <diagram.h>
#include <factory/elementfactory.h>
#include <properties/elementdata.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/terminal.h>
#include <qetproject.h>
#include <undocommand/addgraphicsobjectcommand.h>
#include <undocommand/linkelementcommand.h>
#include <undocommand/setterminallabelcommand.h>
#include <utils/conductorcreator.h>

#include <QLineF>
#include <QMap>
#include <QObject>
#include <QUndoCommand>

#include <algorithm>
#include <optional>

namespace {
		/// Space left between a terminal and the symbol placed from it
	constexpr qreal Gap = 40.0;
		/// Step a placed symbol is moved by until it is clear of the others
	constexpr qreal Step = 10.0;
	constexpr int MaxSteps = 60;

	QPointF unitVector(Qet::Orientation orientation)
	{
		switch (orientation) {
			case Qet::North: return QPointF(0, -1);
			case Qet::East:  return QPointF(1, 0);
			case Qet::South: return QPointF(0, 1);
			case Qet::West:  return QPointF(-1, 0);
		}
		return QPointF(0, 1);
	}

	void fail(QString *error, const QString &text)
	{
		if (error) *error = text;
	}

		/// A wire from @p a to @p b, numbered, as a step of @p undo; on a
		/// potential, named after it (+24V, 0V...) instead
	void addWire(Terminal *a, Terminal *b, Diagram *diagram, QUndoCommand *undo,
				 const QString &potential = QString())
	{
		auto *conductor = new Conductor(a, b);
		new AddGraphicsObjectCommand(conductor, diagram, QPointF(), undo);
		conductor->applySeparatedNodePropertiesIfEmpty();
		if (!potential.isEmpty()) {
			ConductorProperties properties = conductor->properties();
			properties.text = potential;
			properties.m_formula.clear();
			properties.m_show_text = true;
			conductor->setProperties(properties);
			conductor->setFreezeLabel(true);
			return;
		}
		ConductorAutoNumerotation numbering(conductor, diagram, undo);
		numbering.numerate();
		if (diagram->freezeNewConductors()
			|| (diagram->project() && diagram->project()->isFreezeNewConductors()))
			conductor->setFreezeLabel(true);
	}

		/// The terminal of @p element named @p pin
	Terminal *pinOf(Element *element, const QString &pin)
	{
		if (!element || pin.isEmpty())
			return nullptr;
		const QHash<Terminal *, QString> names = ConnectionTable::pinNames(element);
		for (auto it = names.constBegin(); it != names.constEnd(); ++it)
			if (it.value() == pin)
				return it.key();
		return nullptr;
	}

	void push(QETProject *project, const LogicalModel &after, const QString &text)
	{
		project->undoStack()->push(new SetLogicalModelCommand(
									   project, project->logicalModel(), after, text));
	}

		/// Whether the symbol @p element, not on the folio yet, stands on
		/// none of the symbols of @p diagram
	bool isClear(const Element *element, const Diagram *diagram)
	{
		const QRectF rect = element->sceneBoundingRect();
		for (Element *other : diagram->elements()) {
			if (other != element && other->sceneBoundingRect().intersects(rect))
				return false;
		}
		return true;
	}
}

namespace ConnectionTable
{
	bool isListed(const Element *element)
	{
		if (!element || element->terminals().isEmpty())
			return false;
		const ElementData::Types skipped = ElementData::AllReport
				| ElementData::Thumbnail
				| ElementData::ConductorDefinition
				| ElementData::Junction;
		return !(skipped & element->elementData().m_type);
	}

	QHash<Terminal *, QString> pinNames(Element *element,
										QList<Terminal *> *guessed)
	{
		QHash<Terminal *, QString> names;
		if (!element)
			return names;

		QList<Terminal *> unnamed;
		QList<QPointF> points;
		for (Terminal *terminal : element->terminals()) {
			const QString name = terminal->name();
			if (name.isEmpty()) {
				unnamed.append(terminal);
					//In the symbol's own coordinates, as its definition
				points.append(element->mapFromScene(terminal->dockConductor()));
			} else {
				names.insert(terminal, name);
			}
		}
		if (unnamed.isEmpty())
			return names;

		const QHash<int, QString> found = PinNames::guess(
					points, PinNames::drawnTexts(element->location().xml()));
		for (auto it = found.constBegin(); it != found.constEnd(); ++it) {
			Terminal *terminal = unnamed.at(it.key());
			names.insert(terminal, it.value());
			if (guessed)
				guessed->append(terminal);
		}
		return names;
	}

	QString elementText(const Element *element)
	{
		if (!element)
			return QString();
		const QString label = element->actualLabel();
		return label.isEmpty() ? element->name() : label;
	}

	QString pinText(const Terminal *terminal, const QString &pin_name)
	{
		if (!terminal)
			return QString();
		const QString element = elementText(terminal->parentElement());
		const QString pin = pin_name.isEmpty() ? QStringLiteral("?") : pin_name;
		return QStringLiteral("%1:%2").arg(element, pin);
	}

	QList<Terminal *> wiredTo(const Terminal *terminal)
	{
		QList<Terminal *> list;
		if (!terminal)
			return list;
		for (Conductor *conductor : terminal->conductors()) {
			Terminal *other = conductor->terminal1 == terminal
					? conductor->terminal2
					: conductor->terminal1;
			if (other && !list.contains(other))
				list.append(other);
		}
		return list;
	}

	/**
		@brief placeFrom
		Place the symbol @p location next to the terminal @p from and wire
		one of its terminals to it: the first terminal facing @p from,
		turning the symbol a quarter at a time until one does. The symbol
		stands in line with @p from, so the wire runs straight, moved
		farther out until it stands clear of the other symbols. It is
		numbered as the "add element" tool numbers a symbol. One step of
		undo for the symbol, its wire and its number.
		@return the symbol placed, or nullptr, with why in @p error
	*/
	Element *placeFrom(Terminal *from, const ElementsLocation &location,
					   QString *error)
	{
		return placeBeside(from, location, error, nullptr, QString());
	}

	/**
		@brief placeBeside
		placeFrom(), as a step of @p parent when given (pushed by the
		caller), the wire named after @p potential when given
	*/
	Element *placeBeside(Terminal *from, const ElementsLocation &location,
						 QString *error, QUndoCommand *parent, const QString &potential)
	{
		Diagram *diagram = from ? from->diagram() : nullptr;
		if (!diagram || !diagram->project()) {
			fail(error, QObject::tr("The terminal is not on a folio."));
			return nullptr;
		}
		if (diagram->isReadOnly()) {
			fail(error, QObject::tr("The folio is read only."));
			return nullptr;
		}
		if (!from->hasRoomForWire()) {
			fail(error, QObject::tr("This terminal takes no more wires."));
			return nullptr;
		}

		ElementsLocation wanted(location);
		const ElementsLocation imported = diagram->project()->importElement(wanted);
		if (!imported.exist()) {
			fail(error, QObject::tr("The symbol could not be added to the project."));
			return nullptr;
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
					imported, nullptr, &state);
		if (state || !element) {
			delete element;
			fail(error, QObject::tr("The symbol could not be built."));
			return nullptr;
		}

		const Qet::Orientation facing = from->orientation();
		const auto towards = static_cast<Qet::Orientation>((facing + 2) % 4);
		Terminal *to = nullptr;
		for (int quarter = 0; quarter < 4 && !to; ++quarter) {
			element->setRotation(90 * quarter);
			for (Terminal *terminal : element->terminals()) {
				if (terminal->orientation() == towards) {
					to = terminal;
					break;
				}
			}
		}
		if (!to) {
			element->setRotation(0);
			to = element->terminals().value(0);
		}
		if (!to) {
			delete element;
			fail(error, QObject::tr("This symbol has no terminal."));
			return nullptr;
		}

		const QPointF step = unitVector(facing);
		const QPointF offset = to->dockConductor() - element->pos();
		element->setPos(from->dockConductor() + step * Gap - offset);
		for (int i = 0; i < MaxSteps && !isClear(element, diagram); ++i)
			element->moveBy(step.x() * Step, step.y() * Step);

		diagram->addItem(element);
		auto *undo = new QUndoCommand(
					QObject::tr("Add %1 to %2").arg(
						element->name(),
						pinText(from, pinNames(from->parentElement()).value(from))),
					parent);
		new AddGraphicsObjectCommand(element, diagram, element->pos(), undo);

		if (to->canBeLinkedTo(from))
			addWire(from, to, diagram, undo, potential);

		if (!(element->linkType() & Element::AllReport))
			element->setUpFormula(true, undo);
		if (!parent)
			diagram->undoStack().push(undo);
		element->freezeNewAddedElement();
		return element;
	}

	/**
		@brief connect
		Wire @p a to @p b, as drawing a wire between them does. Both must
		stand on the same folio.
		@return whether they are wired together now, with why not in @p error
	*/
	bool connect(Terminal *a, Terminal *b, QString *error)
	{
		if (!a || !b || a == b) {
			fail(error, QObject::tr("Choose two different terminals."));
			return false;
		}
		Diagram *diagram = a->diagram();
		if (!diagram || diagram != b->diagram()) {
			fail(error, QObject::tr("Both terminals must be on the same folio."));
			return false;
		}
		if (diagram->isReadOnly()) {
			fail(error, QObject::tr("The folio is read only."));
			return false;
		}
		if (a->isLinkedTo(b))
			return true;
		if (!a->hasRoomForWire() || !b->hasRoomForWire()) {
			fail(error, QObject::tr("A terminal takes no more wires."));
			return false;
		}
		if (!a->canBeLinkedTo(b)) {
			fail(error, QObject::tr("These terminals cannot be wired together."));
			return false;
		}
		ConductorCreator creator(diagram, {a, b});
		Q_UNUSED(creator)
		if (!a->isLinkedTo(b)) {
			fail(error, QObject::tr("The wire was not drawn."));
			return false;
		}
		return true;
	}

	/**
		@brief rename
		Give @p terminal the name @p name on this placed symbol only, as
		the Terminals tab of its properties does. Undoable.
	*/
	bool rename(Terminal *terminal, const QString &name)
	{
		Element *element = terminal ? terminal->parentElement() : nullptr;
		Diagram *diagram = terminal ? terminal->diagram() : nullptr;
		if (!element || !diagram || diagram->isReadOnly())
			return false;

		const QHash<QUuid, TerminalLabel> labels = element->terminalLabels();
		const QUuid uuid = terminal->stableUuid();
		const auto found = labels.constFind(uuid);
		const std::optional<TerminalLabel> was = found == labels.constEnd()
				? std::nullopt
				: std::optional<TerminalLabel>(found.value());
		TerminalLabel label = terminal->label();
		label.m_name = name.trimmed();
		const std::optional<TerminalLabel> want =
				label == terminal->definitionLabel()
				? std::nullopt
				: std::optional<TerminalLabel>(label);
		if (was == want)
			return false;
		diagram->undoStack().push(new SetTerminalLabelCommand(
									  element, {{uuid, was, want}}));
		return true;
	}

	/**
		@return the symbol of @p project whose uuid is @p uuid, or nullptr
	*/
	Element *findElement(QETProject *project, const QUuid &uuid)
	{
		if (!project || uuid.isNull())
			return nullptr;
		for (Diagram *diagram : project->diagrams()) {
			for (Element *element : diagram->elements())
				if (element->uuid() == uuid)
					return element;
		}
		return nullptr;
	}

	/**
		@return the symbol drawn for @p device: for a component of the
		logical model, the symbol it was placed as, if it is still there;
		else the symbol whose uuid @p device is. nullptr when not drawn.
	*/
	Element *drawnAs(QETProject *project, const QUuid &device)
	{
		if (!project)
			return nullptr;
		const LogicalModel &model = project->logicalModel();
		const int index = model.indexOf(device);
		if (index >= 0)
			return findElement(project, model.devices.at(index).placed);
		return findElement(project, device);
	}

	Terminal *terminalOf(QETProject *project, const End &end)
	{
		return pinOf(drawnAs(project, end.device), end.pin);
	}

	/**
		@return the end that @p terminal is: of the component it was placed
		for, if any, else of its symbol
	*/
	End endOf(QETProject *project, Terminal *terminal)
	{
		Element *element = terminal ? terminal->parentElement() : nullptr;
		if (!element || !project)
			return End();
		const int index = project->logicalModel().indexOfPlaced(element->uuid());
		const QUuid device = index >= 0
				? project->logicalModel().devices.at(index).uuid
				: element->uuid();
		return End{device, pinNames(element).value(terminal)};
	}

	QString deviceLabel(QETProject *project, const QUuid &device)
	{
		if (!project)
			return QString();
		const int potential = project->logicalModel().indexOfPotential(device);
		if (potential >= 0)
			return project->logicalModel().potentials.at(potential).name;
		const int index = project->logicalModel().indexOf(device);
		if (index >= 0)
			return project->logicalModel().devices.at(index).label;
		return elementText(findElement(project, device));
	}

	QString endText(QETProject *project, const End &end)
	{
		const QString label = deviceLabel(project, end.device);
		if (end.pin.isEmpty() && project
			&& project->logicalModel().indexOfPotential(end.device) >= 0)
			return label;
		return QStringLiteral("%1:%2").arg(label.isEmpty() ? QStringLiteral("?") : label,
										   end.pin.isEmpty() ? QStringLiteral("?") : end.pin);
	}

		/// The labels of the components and of the symbols drawn
	QStringList usedLabels(QETProject *project)
	{
		QStringList labels;
		if (!project)
			return labels;
		for (const LogicalModel::Device &device : project->logicalModel().devices)
			labels << device.label;
		for (Diagram *diagram : project->diagrams())
			for (Element *element : diagram->elements())
				labels << element->actualLabel();
		labels.removeAll(QString());
		return labels;
	}

		/// The label the definition of @p symbol gives, e.g. "-K"
	QString suggestedLabel(const ElementsLocation &symbol)
	{
		const QDomElement informations = symbol.xml()
				.firstChildElement(QStringLiteral("elementInformations"));
		for (QDomElement e = informations.firstChildElement(QStringLiteral("elementInformation"));
			 !e.isNull(); e = e.nextSiblingElement(QStringLiteral("elementInformation")))
			if (e.attribute(QStringLiteral("name")) == QLatin1String("label"))
				return e.text().trimmed();
		return QString();
	}

	/**
		@brief addDevice
		Add to @p project, without drawing it, a component drawn as
		@p symbol, labelled @p label, with the terminals of the symbol;
		connected by its first terminal to @p connect_to when given. The
		symbol is copied into the project. One step of undo.
		@return the new component's uuid, or a null uuid with why in @p error
	*/
	QUuid addDevice(QETProject *project, const ElementsLocation &symbol,
					const QString &label, const End &connect_to, QString *error)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return QUuid();
		}
		ElementsLocation wanted(symbol);
		const ElementsLocation imported = project->importElement(wanted);
		if (!imported.exist()) {
			fail(error, QObject::tr("The symbol could not be added to the project."));
			return QUuid();
		}

		LogicalModel::Device device;
		device.uuid = QUuid::createUuid();
		device.label = label.trimmed();
		device.symbol = imported.collectionPath(true);
		device.name = imported.name();
		device.pins = PinNames::pinsOf(imported.xml());

		LogicalModel after = project->logicalModel();
		after.devices.append(device);
		if (!connect_to.device.isNull() && !device.pins.isEmpty())
			after.connect(connect_to, End{device.uuid, device.pins.first()});
		push(project, after, QObject::tr("Add the component %1").arg(device.label));
		return device.uuid;
	}

	/**
		@brief connectEnds
		Connect @p a to @p b: with a wire when both are drawn on the same
		folio, else in the logical model, to be drawn once they are
	*/
	bool connectEnds(QETProject *project, const End &a, const End &b, QString *error)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return false;
		}
		Terminal *ta = terminalOf(project, a);
		Terminal *tb = terminalOf(project, b);
		if (ta && tb && ta->diagram() == tb->diagram())
			return connect(ta, tb, error);

		LogicalModel after = project->logicalModel();
		if (!after.connect(a, b)) {
			fail(error, QObject::tr("These terminals are already connected."));
			return false;
		}
		push(project, after, QObject::tr("Connect %1 to %2")
			 .arg(endText(project, a), endText(project, b)));
		return true;
	}

	void disconnectEnds(QETProject *project, const End &a, const End &b)
	{
		if (!project || project->isReadOnly())
			return;
		LogicalModel after = project->logicalModel();
		after.disconnect(a, b);
		if (after != project->logicalModel())
			push(project, after, QObject::tr("Disconnect %1 from %2")
				 .arg(endText(project, a), endText(project, b)));
	}

	/**
		Take the component @p device, not drawn, out of the project with
		its connections
	*/
	bool removeDevice(QETProject *project, const QUuid &device)
	{
		if (!project || project->isReadOnly()
			|| project->logicalModel().indexOf(device) < 0
			|| drawnAs(project, device))
			return false;
		LogicalModel after = project->logicalModel();
		after.removeDevice(device);
		push(project, after, QObject::tr("Delete the component %1")
			 .arg(deviceLabel(project, device)));
		return true;
	}

	bool relabelDevice(QETProject *project, const QUuid &device, const QString &label)
	{
		if (!project || project->isReadOnly())
			return false;
		LogicalModel after = project->logicalModel();
		const int index = after.indexOf(device);
		if (index < 0 || after.devices.at(index).label == label.trimmed())
			return false;
		after.devices[index].label = label.trimmed();
		push(project, after, QObject::tr("Rename the component %1").arg(label.trimmed()));
		return true;
	}

	/**
		@return the terminal drawn on @p diagram and connected in @p model
		to the potential @p potential that is nearest to @p near, not
		@p near nor one already wired to it; nullptr when none
	*/
	Terminal *nearestOnPotential(QETProject *project, const LogicalModel &model,
								 const QUuid &potential, Diagram *diagram, Terminal *near)
	{
		if (!near || !diagram)
			return nullptr;
		Terminal *best = nullptr;
		qreal best_distance = 0;
		for (const auto &connection : model.connectionsOf(End{potential, QString()})) {
			Terminal *other = terminalOf(project, connection.other(End{potential, QString()}));
			if (!other || other == near || other->diagram() != diagram
				|| other->isLinkedTo(near) || !near->canBeLinkedTo(other))
				continue;
			const QPointF d = other->dockConductor() - near->dockConductor();
			const qreal distance = d.x() * d.x() + d.y() * d.y();
			if (!best || distance < best_distance) {
				best = other;
				best_distance = distance;
			}
		}
		return best;
	}

	/**
		@brief connectToPotential
		Connect @p end to the potential named @p name, made when the project
		has none of that name. Drawn, it is wired to the nearest terminal
		of the same potential on its folio, if any.
	*/
	bool connectToPotential(QETProject *project, const End &end, const QString &name,
							QString *error)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return false;
		}
		const QString wanted = name.trimmed();
		if (wanted.isEmpty() || end.pin.isEmpty())
			return false;
		const LogicalModel &before = project->logicalModel();
		LogicalModel after = before;
		int index = after.indexOfPotential(wanted);
		if (index < 0) {
			after.potentials.append({QUuid::createUuid(), wanted});
			index = after.potentials.size() - 1;
		}
		const QUuid potential = after.potentials.at(index).uuid;
		if (!after.connect(end, End{potential, QString()})) {
			fail(error, QObject::tr("This terminal is already on %1.").arg(wanted));
			return false;
		}
		auto *undo = new QUndoCommand(QObject::tr("Connect %1 to %2")
									  .arg(endText(project, end), wanted));
		if (Terminal *here = terminalOf(project, end)) {
			if (Terminal *there = nearestOnPotential(project, before, potential,
													 here->diagram(), here))
				addWire(here, there, here->diagram(), undo,
						after.potentials.at(index).name);
		}
		new SetLogicalModelCommand(project, before, after, QString(), undo);
		project->undoStack()->push(undo);
		return true;
	}

	bool renamePotential(QETProject *project, const QUuid &potential, const QString &name)
	{
		if (!project || project->isReadOnly() || name.trimmed().isEmpty())
			return false;
		LogicalModel after = project->logicalModel();
		const int index = after.indexOfPotential(potential);
		const int other = after.indexOfPotential(name.trimmed());
		if (index < 0 || (other >= 0 && other != index)
			|| after.potentials.at(index).name == name.trimmed())
			return false;
		after.potentials[index].name = name.trimmed();
		push(project, after, QObject::tr("Rename the potential %1").arg(name.trimmed()));
		return true;
	}

		/// Take the potential out of the project, with what is connected
		/// to it; its wires stay
	bool removePotential(QETProject *project, const QUuid &potential)
	{
		if (!project || project->isReadOnly()
			|| project->logicalModel().indexOfPotential(potential) < 0)
			return false;
		const QString name = deviceLabel(project, potential);
		LogicalModel after = project->logicalModel();
		after.removeDevice(potential);
		push(project, after, QObject::tr("Delete the potential %1").arg(name));
		return true;
	}

	/**
		@return @p section written cleanly: "Panel / Supply/" gives
		"Panel/Supply"
	*/
	QString normalizedSection(const QString &section)
	{
		QStringList parts;
		for (const QString &part : section.split(QLatin1Char('/')))
			if (!part.trimmed().isEmpty())
				parts << part.trimmed();
		return parts.join(QLatin1Char('/'));
	}

	namespace {
			/// Make @p section, and the sections holding it, known to @p model
		void ensureSection(LogicalModel &model, const QString &section)
		{
			const QStringList parts = section.split(QLatin1Char('/'), Qt::SkipEmptyParts);
			for (int i = 1; i <= parts.size(); ++i) {
				const QString path = parts.mid(0, i).join(QLatin1Char('/'));
				if (!model.sections.contains(path))
					model.sections.append(path);
			}
		}

		bool isIn(const QString &section, const QString &path)
		{
			return section == path || section.startsWith(path + QLatin1Char('/'));
		}
	}

	bool addSection(QETProject *project, const QString &section)
	{
		const QString path = normalizedSection(section);
		if (!project || project->isReadOnly() || path.isEmpty()
			|| project->logicalModel().sections.contains(path))
			return false;
		LogicalModel after = project->logicalModel();
		ensureSection(after, path);
		push(project, after, QObject::tr("Add the section %1").arg(path));
		return true;
	}

	/**
		@brief setDeviceSection
		List @p device in @p section ("" for none). A symbol drawn without
		being added to the project first is taken into it, under its own
		uuid, so that its connections stay as they are.
	*/
	namespace
	{
			/// The index in @p model of the component @p device; a symbol
			/// drawn without being added first is added, under its own
			/// uuid. -1 when there is none.
		int adopt(QETProject *project, LogicalModel &model, const QUuid &device)
		{
			const int index = model.indexOf(device);
			if (index >= 0)
				return index;
			Element *element = findElement(project, device);
			if (!element)
				return -1;
			LogicalModel::Device adopted;
			adopted.uuid = element->uuid();
			adopted.placed = element->uuid();
			adopted.label = elementText(element);
			adopted.symbol = element->location().collectionPath(true);
			adopted.name = element->name();
			for (const QString &pin : pinNames(element))
				if (!pin.isEmpty() && !adopted.pins.contains(pin))
					adopted.pins << pin;
			model.devices.append(adopted);
			return int(model.devices.size()) - 1;
		}
	}

	bool setDeviceSection(QETProject *project, const QUuid &device, const QString &section)
	{
		if (!project || project->isReadOnly())
			return false;
		const QString path = normalizedSection(section);
		LogicalModel after = project->logicalModel();
		const int index = adopt(project, after, device);
		if (index < 0)
			return false;
		if (after.devices.at(index).section == path && after == project->logicalModel())
			return false;
		after.devices[index].section = path;
		if (!path.isEmpty())
			ensureSection(after, path);
		push(project, after, QObject::tr("Move %1 to %2")
			 .arg(after.devices.at(index).label,
				  path.isEmpty() ? QObject::tr("no section") : path));
		return true;
	}

	bool renameSection(QETProject *project, const QString &from, const QString &to)
	{
		const QString old_path = normalizedSection(from);
		const QString new_path = normalizedSection(to);
		if (!project || project->isReadOnly() || old_path.isEmpty() || new_path.isEmpty()
			|| old_path == new_path || isIn(new_path, old_path))
			return false;
		LogicalModel after = project->logicalModel();
		auto moved = [&](const QString &section) {
			return new_path + section.mid(old_path.size());
		};
		QStringList sections;
		for (const QString &section : std::as_const(after.sections)) {
			const QString name = isIn(section, old_path) ? moved(section) : section;
			if (!sections.contains(name))
				sections << name;
		}
		after.sections = sections;
		ensureSection(after, new_path);
		for (auto &device : after.devices)
			if (isIn(device.section, old_path))
				device.section = moved(device.section);
		push(project, after, QObject::tr("Rename the section %1").arg(new_path));
		return true;
	}

		/// Take @p section and the sections in it away; their components
		/// go to the section holding it
	bool removeSection(QETProject *project, const QString &section)
	{
		const QString path = normalizedSection(section);
		if (!project || project->isReadOnly() || path.isEmpty())
			return false;
		const int slash = path.lastIndexOf(QLatin1Char('/'));
		const QString parent = slash < 0 ? QString() : path.left(slash);
		LogicalModel after = project->logicalModel();
		for (int i = after.sections.size() - 1; i >= 0; --i)
			if (isIn(after.sections.at(i), path))
				after.sections.removeAt(i);
		for (auto &device : after.devices)
			if (isIn(device.section, path))
				device.section = parent;
		if (after == project->logicalModel())
			return false;
		push(project, after, QObject::tr("Delete the section %1").arg(path));
		return true;
	}

	namespace {
		const QString FolioRefs = QStringLiteral(
			"common://10_electric/10_allpole/100_folio_referencing/");

			/// @p location built and put with its first terminal on
			/// @p point; added as a step of an undo by the caller, once it
			/// is where it stays (add()). nullptr when it cannot be built.
		Element *putAt(Diagram *diagram, const ElementsLocation &location,
					   const QPointF &point, QString *error)
		{
			ElementsLocation wanted(location);
			const ElementsLocation imported = diagram->project()->importElement(wanted);
			int state = 0;
			Element *element = imported.exist()
					? ElementFactory::Instance()->createElement(imported, nullptr, &state)
					: nullptr;
			if (state || !element || element->terminals().isEmpty()) {
				delete element;
				fail(error, QObject::tr("The symbol could not be built."));
				return nullptr;
			}
			Terminal *first = element->terminals().first();
			element->setPos(point - (first->dockConductor() - element->pos()));
			diagram->addItem(element);
			return element;
		}

		Element *add(Element *element, Diagram *diagram, QUndoCommand *undo)
		{
			if (element) {
				new AddGraphicsObjectCommand(element, diagram, element->pos(), undo);
				element->freezeNewAddedElement();
			}
			return element;
		}

			/// Whether @p element is part of the drawing of a potential: a
			/// folio arrow, or a tee or corner of the connections
		bool drawsPotential(const Element *element)
		{
			return element && ((element->linkType() & Element::AllReport)
							   || element->location().collectionPath(true)
									  .contains(QLatin1String("114_connections")));
		}

			/// The terminal of @p element facing @p orientation
		Terminal *facing(Element *element, Qet::Orientation orientation)
		{
			if (!element)
				return nullptr;
			for (Terminal *terminal : element->terminals())
				if (terminal->orientation() == orientation)
					return terminal;
			return nullptr;
		}
	}

	/**
		@brief drawPotential
		Show the potential @p potential on the folios. On a folio with one
		of its terminals, an arrow is put on the terminal; with several, a
		rail runs across the folio, at the top or the bottom as @p place
		says, each terminal wired up to it. From folio to folio a going
		arrow is linked to a coming arrow of the next, so each shows the
		other's folio. The wires carry the potential's name. Folios where
		it is already drawn are left as they are. One step of undo.
	*/
	bool drawPotential(QETProject *project, const QUuid &potential, QString *error,
					   RailPlace place)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return false;
		}
		const LogicalModel &model = project->logicalModel();
		const int index = model.indexOfPotential(potential);
		if (index < 0)
			return false;
		const QString name = model.potentials.at(index).name;
		const End end{potential, QString()};

		QMap<int, QList<Terminal *>> folios;
		for (const auto &connection : model.connectionsOf(end)) {
			Terminal *terminal = terminalOf(project, connection.other(end));
			if (terminal && terminal->diagram())
				folios[terminal->diagram()->folioIndex()] << terminal;
		}
		if (folios.isEmpty()) {
			fail(error, QObject::tr("No terminal of %1 is drawn yet.").arg(name));
			return false;
		}
		if (place == RailPlace::Auto) {
			const QString n = name.trimmed().toUpper();
			place = (n.startsWith(QLatin1Char('0')) || n.startsWith(QLatin1Char('-'))
					 || n == QLatin1String("M") || n == QLatin1String("N")
					 || n.startsWith(QLatin1String("PE")))
					? RailPlace::Bottom : RailPlace::Top;
		}

		auto *undo = new QUndoCommand(QObject::tr("Draw %1 on the folios").arg(name));
		QString why;
		auto drawn = [](const QList<Terminal *> &terminals) {
			for (Terminal *terminal : terminals)
				for (Terminal *other : wiredTo(terminal))
					if (drawsPotential(other->parentElement()))
						return true;
			return false;
		};

			//Each folio: where the potential comes in and goes out
		struct Ends { Element *in = nullptr; Element *out = nullptr; bool known = false; };
		QList<Ends> ends;
		const QList<int> order = folios.keys();
		for (int f = 0; f < order.size(); ++f) {
			QList<Terminal *> terminals = folios.value(order.at(f));
			Ends here;
			if (drawn(terminals)) {
				here.known = true;
				ends << here;
				continue;
			}
			const bool first = f == 0;
			const bool last = f + 1 == order.size();
			if (terminals.size() == 1) {
					//The arrow straight on the terminal
				if (!first)
					here.in = placeBeside(terminals.first(),
										  ElementsLocation(FolioRefs + QStringLiteral("01coming_arrow.elmt")),
										  &why, undo, name);
				if (!last || first)
					here.out = placeBeside(terminals.first(),
										   ElementsLocation(FolioRefs + QStringLiteral("02going_arrow.elmt")),
										   &why, undo, name);
				ends << here;
				continue;
			}

				//A rail across the folio, a tee above or below each terminal
			Diagram *diagram = terminals.first()->diagram();
			const QRectF area = diagram->border_and_titleblock.insideBorderRect();
			const qreal y = place == RailPlace::Top ? area.top() + 30 : area.bottom() - 30;
			std::sort(terminals.begin(), terminals.end(), [](Terminal *a, Terminal *b) {
				return a->dockConductor().x() < b->dockConductor().x();
			});
			const ElementsLocation tee(QStringLiteral(
				"common://10_electric/10_allpole/114_connections/thruright.elmt"));
			const auto down = place == RailPlace::Top ? Qet::South : Qet::North;
			Terminal *previous = nullptr;
			if (!first) {
				here.in = add(putAt(diagram, ElementsLocation(FolioRefs + QStringLiteral("01coming_arrow.elmt")),
									QPointF(area.left() + 30, y), &why), diagram, undo);
				if (here.in)
					previous = here.in->terminals().first();
			}
			for (Terminal *terminal : std::as_const(terminals)) {
				Element *junction = putAt(diagram, tee,
										  QPointF(terminal->dockConductor().x(), y), &why);
				if (!junction)
					break;
					//Its leg towards the terminal
				if (place == RailPlace::Bottom)
					junction->setRotation(180);
				const QPointF leg = facing(junction, down)
						? facing(junction, down)->dockConductor() : QPointF();
				junction->moveBy(terminal->dockConductor().x() - leg.x(), y - leg.y()
								 + (place == RailPlace::Top ? 10 : -10));
				add(junction, diagram, undo);
				Terminal *west = facing(junction, Qet::West);
				Terminal *east = facing(junction, Qet::East);
				if (Terminal *stem = facing(junction, down))
					addWire(stem, terminal, diagram, undo, name);
				if (previous && west)
					addWire(previous, west, diagram, undo, name);
				previous = east;
			}
			if (!last && previous) {
				here.out = add(putAt(diagram, ElementsLocation(FolioRefs + QStringLiteral("02going_arrow.elmt")),
									 QPointF(area.right() - 30, y), &why), diagram, undo);
				if (here.out)
					addWire(previous, here.out->terminals().first(), diagram, undo, name);
			}
			ends << here;
		}
			//From each folio to the next
		for (int f = 0; f + 1 < ends.size(); ++f) {
			if (ends.at(f).out && ends.at(f + 1).in) {
				auto *link = new LinkElementCommand(ends.at(f).out, undo);
				link->setLink(ends.at(f + 1).in);
			}
		}

		if (!undo->childCount()) {
			delete undo;
			fail(error, why.isEmpty()
				 ? QObject::tr("%1 is already drawn on its folios.").arg(name)
				 : why);
			return false;
		}
		project->undoStack()->push(undo);
		return true;
	}

	int drawAcross(QETProject *project, const QList<Connection> &connections,
				   QString *error)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return 0;
		}
		const LogicalModel &before = project->logicalModel();
		LogicalModel after = before;
		auto *undo = new QUndoCommand(QObject::tr("Draw the connections across the folios"));
		QString why;
		int drawn = 0;
		for (const Connection &connection : connections) {
			if (before.indexOfPotential(connection.from.device) >= 0
				|| before.indexOfPotential(connection.to.device) >= 0)
				continue;
			Terminal *a = terminalOf(project, connection.from);
			Terminal *b = terminalOf(project, connection.to);
			if (!a || !b || !a->diagram() || !b->diagram()) {
				why = QObject::tr("Both ends must be placed on a folio first.");
				continue;
			}
			if (a->diagram() == b->diagram())
				continue;
				//Going out on the first folio, coming in on the other
			if (a->diagram()->folioIndex() > b->diagram()->folioIndex())
				std::swap(a, b);
			Element *out = placeBeside(a, ElementsLocation(FolioRefs
								+ QStringLiteral("02going_arrow.elmt")),
									   &why, undo, QString());
			Element *in = out ? placeBeside(b, ElementsLocation(FolioRefs
								+ QStringLiteral("01coming_arrow.elmt")),
											&why, undo, QString())
							  : nullptr;
			if (!out || !in)
				continue;
			(new LinkElementCommand(out, undo))->setLink(in);
			after.disconnect(connection.from, connection.to);
			++drawn;
		}
		if (!drawn) {
			delete undo;
			fail(error, why.isEmpty()
				 ? QObject::tr("No connection between two folios to draw.") : why);
			return 0;
		}
		new SetLogicalModelCommand(project, before, after, QString(), undo);
		project->undoStack()->push(undo);
		return drawn;
	}

	QString wireText(QETProject *project, Conductor *wire)
	{
		if (!project || !wire)
			return QString();
		QStringList ends;
		for (Terminal *terminal : {wire->terminal1, wire->terminal2})
			if (terminal && terminal->parentElement())
				ends << pinText(terminal, pinNames(terminal->parentElement()).value(terminal));
		const QString number = wire->properties().text.trimmed();
		const int folio = wire->diagram() ? wire->diagram()->folioIndex() + 1 : 0;
		return number.isEmpty()
			? QObject::tr("Wire %1, folio %2").arg(ends.join(QStringLiteral(" - ")))
				  .arg(folio)
			: QObject::tr("Wire %1 (%2), folio %3").arg(number,
														ends.join(QStringLiteral(" - ")))
				  .arg(folio);
	}

	bool connectToWire(QETProject *project, const End &end, Conductor *wire,
					   QString *error)
	{
		if (!project || !wire || !wire->terminal1 || !wire->terminal2) {
			fail(error, QObject::tr("Choose a wire."));
			return false;
		}
		Terminal *mine = terminalOf(project, end);
			//On the folio of the wire: a branch from its nearest end
		if (mine && mine->diagram() == wire->diagram()) {
			const QPointF at = mine->dockConductor();
			const qreal d1 = QLineF(at, wire->terminal1->dockConductor()).length();
			const qreal d2 = QLineF(at, wire->terminal2->dockConductor()).length();
			Terminal *nearest = d1 <= d2 ? wire->terminal1 : wire->terminal2;
			if (!nearest->hasRoomForWire())
				nearest = nearest == wire->terminal1 ? wire->terminal2 : wire->terminal1;
			return connect(mine, nearest, error);
		}
			//Elsewhere: connected to a named end of it, drawn later
		for (Terminal *terminal : {wire->terminal1, wire->terminal2}) {
			const End other = endOf(project, terminal);
			if (!other.device.isNull() && !other.pin.isEmpty())
				return connectEnds(project, end, other, error);
		}
		fail(error, QObject::tr("The ends of this wire have no terminal name: "
								"rename one to connect to it from another folio."));
		return false;
	}

	/**
		Give the component @p device the terminals @p pins, e.g. the I/O
		of a PLC whose symbol has none; the connections of the terminals
		taken away go with them
	*/
	bool setDevicePins(QETProject *project, const QUuid &device, const QStringList &pins)
	{
		if (!project || project->isReadOnly())
			return false;
		LogicalModel after = project->logicalModel();
		const int index = after.indexOf(device);
		if (index < 0 || after.devices.at(index).pins == pins)
			return false;
		after.devices[index].pins = pins;
		for (int i = after.connections.size() - 1; i >= 0; --i) {
			const LogicalModel::Connection &c = after.connections.at(i);
			if ((c.from.device == device && !pins.contains(c.from.pin))
				|| (c.to.device == device && !pins.contains(c.to.pin)))
				after.connections.removeAt(i);
		}
		push(project, after, QObject::tr("Change the terminals of %1")
			 .arg(after.devices.at(index).label));
		return true;
	}

	namespace
	{
		const char *const no_contact = "common://10_electric/10_allpole/"
			"310_relays_contactors_contacts/02_contacts_cross_referencing/"
			"01_auxiliary_contacts/con_simple.elmt";
		const char *const nc_contact = "common://10_electric/10_allpole/"
			"310_relays_contactors_contacts/02_contacts_cross_referencing/"
			"01_auxiliary_contacts/con_simple_nf.elmt";

			/// The terminals of @p placed its symbol leaves unnamed take
			/// the names of @p pins it does not have, top to bottom, then
			/// left to right, as a step of @p undo
		void nameTerminals(Element *placed, const QStringList &pins, QUndoCommand *undo)
		{
			const QHash<Terminal *, QString> names = pinNames(placed);
			QStringList missing;
			for (const QString &pin : pins)
				if (!pin.isEmpty() && !names.values().contains(pin))
					missing << pin;
			QList<Terminal *> unnamed;
			for (Terminal *terminal : placed->terminals())
				if (names.value(terminal).isEmpty())
					unnamed << terminal;
			if (missing.isEmpty() || unnamed.isEmpty())
				return;
			std::stable_sort(unnamed.begin(), unnamed.end(),
							 [placed](Terminal *a, Terminal *b) {
				const QPointF pa = placed->mapFromScene(a->dockConductor());
				const QPointF pb = placed->mapFromScene(b->dockConductor());
				if (!qFuzzyCompare(pa.y() + 1, pb.y() + 1))
					return pa.y() < pb.y();
				return pa.x() < pb.x();
			});
			const QHash<QUuid, TerminalLabel> labels = placed->terminalLabels();
			QList<SetTerminalLabelCommand::Change> changes;
			for (int i = 0; i < qMin(missing.size(), unnamed.size()); ++i) {
				Terminal *terminal = unnamed.at(i);
				const QUuid uuid = terminal->stableUuid();
				const auto found = labels.constFind(uuid);
				TerminalLabel label = terminal->label();
				label.m_name = missing.at(i);
				changes << SetTerminalLabelCommand::Change{
					uuid,
					found == labels.constEnd()
						? std::nullopt
						: std::optional<TerminalLabel>(found.value()),
					label};
			}
				//Named now, for the wires drawn next to find them
			(new SetTerminalLabelCommand(placed, changes, undo))->redo();
		}

			/// The coil or contacts to link @p placed to, drawn: its coil
			/// if it is a contact, its contacts if it is a coil
		QList<Element *> partnersOf(QETProject *project, const LogicalModel &model,
									const LogicalModel::Device &component,
									Element *placed)
		{
			QList<Element *> partners;
			QList<QUuid> wanted = model.contactsOf(component.uuid);
			if (!component.master.isNull())
				wanted.prepend(component.master);
			for (const QUuid &uuid : wanted) {
				Element *partner = drawnAs(project, uuid);
				if (partner && partner != placed && !partners.contains(partner)
					&& LinkElementCommand::isLinkable(placed, partner))
					partners.append(partner);
			}
			return partners;
		}
	}

	namespace
	{
			/// The terminals of the next contact of @p coil, numbered as
			/// the contacts of a coil are: 13-14 for a first normally
			/// open one, 21-22 for a second normally closed one
		QStringList contactPins(QETProject *project, const QUuid &coil, bool closed)
		{
			const QString n = QString::number(contactsOf(project, coil).size() + 1);
			return closed ? QStringList{n + QLatin1Char('1'), n + QLatin1Char('2')}
						  : QStringList{n + QLatin1Char('3'), n + QLatin1Char('4')};
		}

			/// Whether the contact drawn as @p symbol is normally closed
		bool isClosed(const QDomElement &symbol)
		{
			const QDomElement kinds = symbol.firstChildElement(QStringLiteral("kindInformations"));
			for (QDomElement kind = kinds.firstChildElement(QStringLiteral("kindInformation"));
				 !kind.isNull();
				 kind = kind.nextSiblingElement(QStringLiteral("kindInformation")))
				if (kind.attribute(QStringLiteral("name")) == QLatin1String("state"))
					return kind.text() == QLatin1String("NC");
			return false;
		}
	}

	bool isCoil(QETProject *project, const QUuid &device)
	{
		if (!project || device.isNull())
			return false;
		const LogicalModel &model = project->logicalModel();
		const int index = model.indexOf(device);
		if (index >= 0 && model.devices.at(index).placed.isNull()) {
			const ElementsLocation location(model.devices.at(index).symbol, project);
			if (!location.exist())
				return false;
			const QDomElement xml = location.xml();
			if (xml.attribute(QStringLiteral("link_type")) != QLatin1String("master"))
				return false;
				//A PLC takes PLC inputs and outputs, not contacts
			const QDomElement kinds = xml.firstChildElement(QStringLiteral("kindInformations"));
			for (QDomElement kind = kinds.firstChildElement(QStringLiteral("kindInformation"));
				 !kind.isNull();
				 kind = kind.nextSiblingElement(QStringLiteral("kindInformation")))
				if (kind.attribute(QStringLiteral("name")) == QLatin1String("type"))
					return kind.text() != QLatin1String("plc");
			return true;
		}
		Element *drawn = drawnAs(project, device);
		return drawn && drawn->linkType() == Element::Master
			&& drawn->elementData().m_master_type != ElementData::PLC;
	}

	QUuid coilOf(QETProject *project, const QUuid &device)
	{
		if (!project)
			return QUuid();
		const LogicalModel &model = project->logicalModel();
		const int index = model.indexOf(device);
		if (index >= 0 && !model.devices.at(index).master.isNull())
			return model.devices.at(index).master;
		Element *drawn = drawnAs(project, device);
		if (drawn && drawn->linkType() == Element::Slave
			&& !drawn->linkedElements().isEmpty()) {
			Element *coil = drawn->linkedElements().first();
			const int placed = model.indexOfPlaced(coil->uuid());
			return placed >= 0 ? model.devices.at(placed).uuid : coil->uuid();
		}
		return QUuid();
	}

	QList<QUuid> contactsOf(QETProject *project, const QUuid &coil)
	{
		QList<QUuid> contacts;
		if (!project || coil.isNull())
			return contacts;
		const LogicalModel &model = project->logicalModel();
		contacts = model.contactsOf(coil);
		if (Element *drawn = drawnAs(project, coil)) {
			if (drawn->linkType() == Element::Master && coil != drawn->uuid())
				for (const QUuid &uuid : model.contactsOf(drawn->uuid()))
					if (!contacts.contains(uuid))
						contacts.append(uuid);
			for (Element *contact : drawn->linkedElements()) {
				const int placed = model.indexOfPlaced(contact->uuid());
				const QUuid uuid = placed >= 0 ? model.devices.at(placed).uuid
											   : contact->uuid();
				if (!contacts.contains(uuid))
					contacts.append(uuid);
			}
		}
		return contacts;
	}

	QUuid addContact(QETProject *project, const QUuid &coil, bool closed,
					 QString *error)
	{
		if (!isCoil(project, coil)) {
			fail(error, QObject::tr("This is not a coil."));
			return QUuid();
		}
		if (project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return QUuid();
		}
		ElementsLocation symbol(QString::fromLatin1(closed ? nc_contact
														   : no_contact));
		const ElementsLocation imported = project->importElement(symbol);
		if (!imported.exist()) {
			fail(error, QObject::tr("The symbol could not be added to the project."));
			return QUuid();
		}
		const LogicalModel &before = project->logicalModel();
		LogicalModel::Device device;
		device.uuid = QUuid::createUuid();
		device.label = deviceLabel(project, coil);
		device.symbol = imported.collectionPath(true);
		device.name = imported.name();
		device.pins = PinNames::pinsOf(imported.xml());
			//Numbered as the contacts of a coil are: 13-14 for the
			//first, normally open, 21-22 for a second, normally closed
		if (device.pins.isEmpty())
			device.pins = contactPins(project, coil, closed);
		device.master = coil;
		const int index = before.indexOf(coil);
		if (index >= 0)
			device.section = before.devices.at(index).section;

		LogicalModel after = before;
		after.devices.append(device);
		push(project, after, closed
			 ? QObject::tr("Add a normally closed contact of %1").arg(device.label)
			 : QObject::tr("Add a normally open contact of %1").arg(device.label));
		return device.uuid;
	}

	bool isContact(QETProject *project, const QUuid &device)
	{
		if (!project || device.isNull())
			return false;
		const LogicalModel &model = project->logicalModel();
		const int index = model.indexOf(device);
		if (index >= 0 && model.devices.at(index).placed.isNull()) {
			const ElementsLocation location(model.devices.at(index).symbol, project);
			return location.exist()
				&& location.xml().attribute(QStringLiteral("link_type"))
					   == QLatin1String("slave");
		}
		Element *drawn = drawnAs(project, device);
		return drawn && drawn->linkType() == Element::Slave;
	}

	QList<QUuid> coils(QETProject *project)
	{
		QList<QUuid> list;
		if (!project)
			return list;
		for (const LogicalModel::Device &device : project->logicalModel().devices)
			if (isCoil(project, device.uuid))
				list << device.uuid;
		for (Diagram *diagram : project->diagrams())
			for (Element *element : diagram->elements())
				if (element->linkType() == Element::Master
					&& project->logicalModel().indexOfPlaced(element->uuid()) < 0
					&& isCoil(project, element->uuid()))
					list << element->uuid();
		return list;
	}

	bool setCoil(QETProject *project, const QUuid &contact, const QUuid &coil,
				 QString *error)
	{
		if (!project || project->isReadOnly()) {
			fail(error, QObject::tr("The project is read only."));
			return false;
		}
		if (!isContact(project, contact) || !isCoil(project, coil)) {
			fail(error, QObject::tr("Only a contact can be linked to a coil."));
			return false;
		}
		const LogicalModel &before = project->logicalModel();
		LogicalModel after = before;
		const int index = adopt(project, after, contact);
		if (index < 0)
			return false;
		LogicalModel::Device &device = after.devices[index];
		if (device.placed.isNull()) {
			device.label = deviceLabel(project, coil);
				//A contact chosen with no terminal written: numbered
			if (device.pins.isEmpty() && device.master != coil)
				device.pins = contactPins(project, coil, isClosed(
					ElementsLocation(device.symbol, project).xml()));
		}
		device.master = coil;

		auto *undo = new QUndoCommand(QObject::tr("Link %1 to the coil %2")
									  .arg(after.devices.at(index).label,
										   deviceLabel(project, coil)));
		Element *drawn_contact = drawnAs(project, contact);
		Element *drawn_coil = drawnAs(project, coil);
		if (drawn_contact && drawn_coil) {
			if (!LinkElementCommand::isLinkable(drawn_contact, drawn_coil)) {
				delete undo;
				fail(error, QObject::tr("This contact cannot be linked to this coil: "
										"it may be linked to another one already."));
				return false;
			}
			(new LinkElementCommand(drawn_contact, undo))->setLink(drawn_coil);
		}
		new SetLogicalModelCommand(project, before, after, QString(), undo);
		project->undoStack()->push(undo);
		return true;
	}

	/**
		@brief beginPlacing
		@return the placing of the component @p device on @p diagram, for
		Diagram::setEventInterface(): its symbol follows the mouse and is
		dropped once (finishPlacing()). nullptr when it cannot be placed.
	*/
	DiagramEventAddElement *beginPlacing(QETProject *project, const QUuid &device,
										 Diagram *diagram, const QPointF &pos)
	{
		if (!project || !diagram || diagram->isReadOnly())
			return nullptr;
		const int index = project->logicalModel().indexOf(device);
		if (index < 0)
			return nullptr;
		ElementsLocation location(project->logicalModel().devices.at(index).symbol, project);
		if (!location.exist())
			return nullptr;
		auto *placing = new DiagramEventAddElement(location, diagram, pos);
		placing->placeOnce([device](Element *placed, QUndoCommand *undo) {
			finishPlacing(placed, device, undo);
		});
		return placing;
	}

	/**
		@brief finishPlacing
		The symbol @p placed was dropped for the component @p device: it
		takes its label, the component is drawn as it from now on, each
		connection whose other end is drawn on the same folio becomes a
		wire, and a contact is linked to its coil if drawn (or a coil to
		its contacts). All as steps of @p undo, the placing.
	*/
	void finishPlacing(Element *placed, const QUuid &device, QUndoCommand *undo)
	{
		Diagram *diagram = placed ? placed->diagram() : nullptr;
		QETProject *project = diagram ? diagram->project() : nullptr;
		if (!project)
			return;
		const LogicalModel &before = project->logicalModel();
		const int index = before.indexOf(device);
		if (index < 0)
			return;
		LogicalModel after = before;
		const LogicalModel::Device &component = before.devices.at(index);
		after.devices[index].placed = placed->uuid();

		DiagramContext info = placed->elementInformations();
		info.addValue(QETInformation::ELMT_LABEL, component.label);
		info.remove(QETInformation::ELMT_FORMULA);
		placed->setElementInformations(info);
		nameTerminals(placed, component.pins, undo);

		for (const LogicalModel::Connection &connection : before.connections) {
			End mine = connection.from;
			if (mine.device != device)
				mine = connection.to;
			if (mine.device != device)
				continue;
			const End other = connection.other(mine);
			Terminal *here = pinOf(placed, mine.pin);
				//On a potential: wired to the nearest of it, and stays on it
			if (before.indexOfPotential(other.device) >= 0) {
				if (Terminal *there = nearestOnPotential(project, before, other.device,
														 diagram, here))
					addWire(here, there, diagram, undo,
							before.potentials.at(before.indexOfPotential(other.device)).name);
				continue;
			}
			Terminal *there = other.device == device ? pinOf(placed, other.pin)
													 : terminalOf(project, other);
			if (!here || !there || here == there || there->diagram() != diagram
				|| here->isLinkedTo(there) || !here->canBeLinkedTo(there))
				continue;
			addWire(here, there, diagram, undo);
			after.disconnect(mine, other);
		}
			//A contact to its coil, a coil to its contacts, as QET does
		const QList<Element *> partners = partnersOf(project, before, component,
													 placed);
		if (!partners.isEmpty())
			(new LinkElementCommand(placed, undo))->setLink(partners);
		new SetLogicalModelCommand(project, before, after, QString(), undo);
	}
}
