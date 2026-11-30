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

#include <ElementsCollection/elementslocation.h>
#include <conductorautonumerotation.h>
#include <diagram.h>
#include <factory/elementfactory.h>
#include <properties/elementdata.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/terminal.h>
#include <qetproject.h>
#include <undocommand/addgraphicsobjectcommand.h>
#include <undocommand/setterminallabelcommand.h>
#include <utils/conductorcreator.h>

#include <QObject>
#include <QUndoCommand>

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
						pinText(from, pinNames(from->parentElement()).value(from))));
		new AddGraphicsObjectCommand(element, diagram, element->pos(), undo);

		if (to->canBeLinkedTo(from)) {
			auto *conductor = new Conductor(from, to);
			new AddGraphicsObjectCommand(conductor, diagram, QPointF(), undo);
			conductor->applySeparatedNodePropertiesIfEmpty();
			ConductorAutoNumerotation numbering(conductor, diagram, undo);
			numbering.numerate();
			if (diagram->freezeNewConductors()
				|| diagram->project()->isFreezeNewConductors())
				conductor->setFreezeLabel(true);
		}

		element->setUpFormula(true, undo);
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
}
