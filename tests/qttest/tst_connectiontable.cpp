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
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "connectiontable/connectiontable.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "qetapptest.h"
#include "qetapp.h"
#include "qetarguments.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "ui/connectiontabledockwidget.h"

#include <QDomDocument>
#include <QTreeWidget>
#include <QUndoCommand>
#include <QUndoStack>
#include <QtTest>

/**
	The Components and connections panel: the names of the terminals, a
	symbol placed wired to a terminal, two terminals wired together, a
	terminal renamed, and the table showing it all.
*/
class tst_connectiontable : public QObject
{
	Q_OBJECT

		//An element import/<file>.elmt with @p terminals and @p texts
	static bool define(QETProject *project, const QString &file,
					   const QString &terminals, const QString &texts = QString())
	{
		QDomDocument definition;
		if (!definition.setContent(QString(
				R"(<definition type="element" link_type="simple" uuid="%1" width="60" height="60" hotspot_x="30" hotspot_y="30">
<names><name lang="en">%2</name></names>
<description><line x1="-10" y1="-10" x2="10" y2="10"/>%3%4</description></definition>)")
				.arg(QUuid::createUuid().toString(), file, texts, terminals)))
			return false;
		return project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import"), file, definition.documentElement());
	}

	static QString terminal(int x, int y, const QString &orientation,
							const QString &name = QString())
	{
		return QStringLiteral("<terminal x=\"%1\" y=\"%2\" orientation=\"%3\" name=\"%4\" uuid=\"%5\"/>")
				.arg(x).arg(y).arg(orientation, name, QUuid::createUuid().toString());
	}

		//A PLC with two unnamed inputs facing down, I0.0 and I0.1 written
		//above them, and an output facing right; a coil A1 on top, A2 below
	static void defineAll(QETProject *project)
	{
		QVERIFY(define(project, QStringLiteral("plc"),
					   terminal(0, 20, QStringLiteral("s"))
					   + terminal(20, 20, QStringLiteral("s"))
					   + terminal(30, 0, QStringLiteral("e"), QStringLiteral("Q0.0")),
					   QStringLiteral("<text text=\"I0.0\" x=\"-6\" y=\"12\" font=\"Sans,6,-1\"/>"
									  "<text text=\"I0.1\" x=\"14\" y=\"12\" font=\"Sans,6,-1\"/>")));
		QVERIFY(define(project, QStringLiteral("coil"),
					   terminal(0, -20, QStringLiteral("n"), QStringLiteral("A1"))
					   + terminal(0, 20, QStringLiteral("s"), QStringLiteral("A2"))));
	}

		//A relay coil import/relay.elmt, A1 on top, A2 below
	static bool defineRelay(QETProject *project)
	{
		QDomDocument definition;
		if (!definition.setContent(QString(
				R"(<definition type="element" link_type="master" uuid="%1" width="60" height="60" hotspot_x="30" hotspot_y="30">
<names><name lang="en">relay</name></names>
<kindInformations><kindInformation name="type">coil</kindInformation></kindInformations>
<description><line x1="-10" y1="-10" x2="10" y2="10"/>%2%3</description></definition>)")
				.arg(QUuid::createUuid().toString(),
					 terminal(0, -20, QStringLiteral("n"), QStringLiteral("A1")),
					 terminal(0, 20, QStringLiteral("s"), QStringLiteral("A2")))))
			return false;
		return project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import"), QStringLiteral("relay"),
					definition.documentElement());
	}

	static ElementsLocation location(QETProject *project, const QString &file)
	{
		return ElementsLocation(QStringLiteral("embed://import/%1.elmt").arg(file), project);
	}

		//The terminal of @p element named @p name: the order of
		//Element::terminals() is not the order of the definition
	static Terminal *pin(Element *element, const QString &name)
	{
		const auto names = ConnectionTable::pinNames(element);
		for (auto it = names.constBegin(); it != names.constEnd(); ++it)
			if (it.value() == name) return it.key();
		return nullptr;
	}

	static Element *place(Diagram *diagram, const QString &file, const QPointF &pos,
						  const QString &label)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
					location(diagram->project(), file), nullptr, &state);
		if (state || !element) return nullptr;
		diagram->addItem(element);
		element->setPos(pos);
		auto info = element->elementInformations();
		info.addValue(QStringLiteral("label"), label);
		info.remove(QStringLiteral("formula"));
		element->setElementInformations(info);
		return element;
	}

	private slots:
		void theNamesAreReadFromTheDrawing()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *plc = place(folio, QStringLiteral("plc"), QPointF(200, 100), QStringLiteral("PLC1"));
			QVERIFY(plc);

			QList<Terminal *> guessed;
			const auto names = ConnectionTable::pinNames(plc, &guessed);
			QCOMPARE(names.size(), 3);
			QStringList found = names.values();
			found.sort();
			QCOMPARE(found, (QStringList{QStringLiteral("I0.0"), QStringLiteral("I0.1"),
										 QStringLiteral("Q0.0")}));
				//The inputs are told apart by where their text is
			QVERIFY(pin(plc, QStringLiteral("I0.0"))->dockConductor().x()
					< pin(plc, QStringLiteral("I0.1"))->dockConductor().x());
			QCOMPARE(guessed.size(), 2);
			QVERIFY(!guessed.contains(pin(plc, QStringLiteral("Q0.0"))));
		}

		void aSymbolIsPlacedInLineAndWired()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *plc = place(folio, QStringLiteral("plc"), QPointF(200, 100), QStringLiteral("PLC1"));
			QVERIFY(plc);
			Terminal *input = pin(plc, QStringLiteral("I0.0"));
			QVERIFY(input);

			QString error;
			Element *coil = ConnectionTable::placeFrom(
						input, location(&project, QStringLiteral("coil")), &error);
			QVERIFY2(coil, qPrintable(error));
			QCOMPARE(coil->diagram(), folio);
			Terminal *a1 = pin(coil, QStringLiteral("A1"));
				//Below the input, facing it, wired straight
			QCOMPARE(ConnectionTable::wiredTo(input), QList<Terminal *>{a1});
			QCOMPARE(a1->dockConductor().x(), input->dockConductor().x());
			QVERIFY(a1->dockConductor().y() > input->dockConductor().y());
			QVERIFY(!coil->sceneBoundingRect().intersects(plc->sceneBoundingRect()));

				//One step of undo takes the symbol and its wire away
			project.undoStack()->undo();
			QVERIFY(!folio->elements().contains(coil));
			QVERIFY(input->conductors().isEmpty());
		}

		void aSymbolIsTurnedToFaceTheTerminal()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *plc = place(folio, QStringLiteral("plc"), QPointF(200, 100), QStringLiteral("PLC1"));
			QVERIFY(plc);
			Terminal *output = pin(plc, QStringLiteral("Q0.0"));
			QVERIFY(output);

			QString error;
			Element *coil = ConnectionTable::placeFrom(
						output, location(&project, QStringLiteral("coil")), &error);
			QVERIFY2(coil, qPrintable(error));
			QCOMPARE(ConnectionTable::wiredTo(output).size(), 1);
			Terminal *end = ConnectionTable::wiredTo(output).first();
			QCOMPARE(end->orientation(), Qet::West);
			QCOMPARE(end->dockConductor().y(), output->dockConductor().y());
			QVERIFY(end->dockConductor().x() > output->dockConductor().x());
		}

		void twoTerminalsAreWiredAndOneRenamed()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *k1 = place(folio, QStringLiteral("coil"), QPointF(100, 100), QStringLiteral("K1"));
			Element *k2 = place(folio, QStringLiteral("coil"), QPointF(300, 100), QStringLiteral("K2"));
			QVERIFY(k1 && k2);
			Terminal *a2 = pin(k1, QStringLiteral("A2"));
			Terminal *a1 = pin(k2, QStringLiteral("A1"));

			QString error;
			QVERIFY2(ConnectionTable::connect(a2, a1, &error), qPrintable(error));
			QVERIFY(a2->isLinkedTo(a1));
			QCOMPARE(ConnectionTable::pinText(a1, QStringLiteral("A1")), QStringLiteral("K2:A1"));

			QVERIFY(ConnectionTable::rename(a2, QStringLiteral("X2")));
			QCOMPARE(a2->name(), QStringLiteral("X2"));
			project.undoStack()->undo();
			QCOMPARE(a2->name(), QStringLiteral("A2"));
		}

		void theTableShowsTheSymbolsAndTheirWires()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *plc = place(folio, QStringLiteral("plc"), QPointF(200, 100), QStringLiteral("PLC1"));
			QVERIFY(plc);

			ConnectionTableDockWidget table;
			table.setProject(&project);
			QTreeWidgetItem *row = table.itemOf(plc);
			QVERIFY(row);
			QCOMPARE(row->childCount(), 3);
			QCOMPARE(row->child(0)->text(ConnectionTableDockWidget::NameColumn), QStringLiteral("I0.0"));
			QCOMPARE(row->child(0)->text(ConnectionTableDockWidget::ConnectedColumn), QStringLiteral("free"));

				//New symbol connected here, from the row of I0.0
			Element *coil = table.newSymbolAt(row->child(0), location(&project, QStringLiteral("coil")));
			QVERIFY(coil);
			QTreeWidgetItem *input = table.itemOf(pin(plc, QStringLiteral("I0.0")));
			QVERIFY(input);
			QVERIFY(input->text(ConnectionTableDockWidget::ConnectedColumn).endsWith(QStringLiteral(":A1")));
			QTreeWidgetItem *coil_row = table.itemOf(coil);
			QVERIFY(coil_row);
			QCOMPARE(coil_row->child(1)->text(ConnectionTableDockWidget::NameColumn), QStringLiteral("A2"));
			QCOMPARE(coil_row->child(1)->text(ConnectionTableDockWidget::ConnectedColumn), QStringLiteral("free"));
			QCOMPARE(coil_row->child(0)->text(ConnectionTableDockWidget::ConnectedColumn), QStringLiteral("PLC1:I0.0"));
		}

		void aComponentIsAddedWithoutAFolio()
		{
			QETProject project;
			project.addNewDiagram();
			defineAll(&project);

			QString error;
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")),
						QStringLiteral("-A1"), {}, &error);
			QVERIFY2(!plc.isNull(), qPrintable(error));
			const LogicalModel &model = project.logicalModel();
			QCOMPARE(model.devices.size(), 1);
				//The names of its terminals, read from the drawing too
			QCOMPARE(model.devices.first().pins,
					 (QStringList{QStringLiteral("I0.0"), QStringLiteral("I0.1"),
								  QStringLiteral("Q0.0")}));
			QVERIFY(!ConnectionTable::drawnAs(&project, plc));

				//A coil connected by its first terminal to I0.0
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("coil")),
						QStringLiteral("-K1"), {plc, QStringLiteral("I0.0")}, &error);
			QVERIFY2(!coil.isNull(), qPrintable(error));
			const LogicalModel::End input{plc, QStringLiteral("I0.0")};
			QCOMPARE(project.logicalModel().connectionsOf(input).size(), 1);
			QCOMPARE(ConnectionTable::endText(
						 &project, project.logicalModel().connectionsOf(input).first().other(input)),
					 QStringLiteral("-K1:A1"));

				//Terminals given by hand: the connection of one taken away goes
			QVERIFY(ConnectionTable::setDevicePins(
						&project, plc, LogicalModel::expandPins(QStringLiteral("I0.1-I0.3"))));
			QCOMPARE(project.logicalModel().devices.first().pins.size(), 3);
			QVERIFY(project.logicalModel().connections.isEmpty());
			project.undoStack()->undo();
			QCOMPARE(project.logicalModel().connections.size(), 1);

				//Connected once only
			QVERIFY(!ConnectionTable::connectEnds(
						&project, {coil, QStringLiteral("A1")}, input, &error));

				//One step of undo for each
			project.undoStack()->undo();
			QCOMPARE(project.logicalModel().devices.size(), 1);
			QVERIFY(project.logicalModel().connections.isEmpty());
			project.undoStack()->redo();
			QCOMPARE(project.logicalModel().devices.size(), 2);
		}

		void placedComponentsAreWired()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")), QStringLiteral("-A1"));
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("coil")), QStringLiteral("-K1"),
						{plc, QStringLiteral("I0.0")});
			QVERIFY(!plc.isNull() && !coil.isNull());

				//As the folio does once the symbol is dropped
			auto drop = [&project](Element *element, const QUuid &device) {
				auto *undo = new QUndoCommand(QStringLiteral("place"));
				ConnectionTable::finishPlacing(element, device, undo);
				project.undoStack()->push(undo);
			};
			Element *plc_symbol = place(folio, QStringLiteral("plc"), QPointF(200, 100), QString());
			QVERIFY(plc_symbol);
			drop(plc_symbol, plc);
			QCOMPARE(plc_symbol->actualLabel(), QStringLiteral("-A1"));
			QCOMPARE(ConnectionTable::drawnAs(&project, plc), plc_symbol);
				//Its other end is not drawn yet: still to draw
			QCOMPARE(project.logicalModel().connections.size(), 1);
			Terminal *input = pin(plc_symbol, QStringLiteral("I0.0"));
			QVERIFY(ConnectionTable::endOf(&project, input)
					== (LogicalModel::End{plc, QStringLiteral("I0.0")}));

			Element *coil_symbol = place(folio, QStringLiteral("coil"), QPointF(200, 300), QString());
			QVERIFY(coil_symbol);
			drop(coil_symbol, coil);
				//Both on the same folio: wired, and out of the model
			QCOMPARE(ConnectionTable::wiredTo(input),
					 QList<Terminal *>{pin(coil_symbol, QStringLiteral("A1"))});
			QVERIFY(project.logicalModel().connections.isEmpty());

			project.undoStack()->undo();
			QVERIFY(input->conductors().isEmpty());
			QCOMPARE(project.logicalModel().connections.size(), 1);
		}

		void terminalsOnAPotentialAreWired()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *k1 = place(folio, QStringLiteral("coil"), QPointF(100, 100), QStringLiteral("K1"));
			Element *k2 = place(folio, QStringLiteral("coil"), QPointF(300, 100), QStringLiteral("K2"));
			QVERIFY(k1 && k2);
			Terminal *first = pin(k1, QStringLiteral("A2"));
			Terminal *second = pin(k2, QStringLiteral("A2"));

			QString error;
			QVERIFY2(ConnectionTable::connectToPotential(
						 &project, ConnectionTable::endOf(&project, first),
						 QStringLiteral("0V"), &error), qPrintable(error));
			QCOMPARE(project.logicalModel().potentials.size(), 1);
				//Alone on it: nothing to wire to yet
			QVERIFY(first->conductors().isEmpty());

			QVERIFY2(ConnectionTable::connectToPotential(
						 &project, ConnectionTable::endOf(&project, second),
						 QStringLiteral("0v"), &error), qPrintable(error));
				//Same potential, same folio: wired, and still on it
			QCOMPARE(project.logicalModel().potentials.size(), 1);
			QVERIFY(first->isLinkedTo(second));
			QCOMPARE(project.logicalModel().connections.size(), 2);
				//The wire is named after the potential
			QCOMPARE(first->conductors().first()->properties().text, QStringLiteral("0V"));
			const LogicalModel::End potential{project.logicalModel().potentials.first().uuid, QString()};
			QCOMPARE(ConnectionTable::endText(&project, potential), QStringLiteral("0V"));

				//Once only
			QVERIFY(!ConnectionTable::connectToPotential(
						&project, ConnectionTable::endOf(&project, second),
						QStringLiteral("0V"), &error));

			project.undoStack()->undo();
			QVERIFY(!first->isLinkedTo(second));
			QCOMPARE(project.logicalModel().connections.size(), 1);
		}

		void componentsAreSorted()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")), QStringLiteral("-A1"));
			QVERIFY(ConnectionTable::addSection(&project, QStringLiteral(" Panel / Supply /")));
			QCOMPARE(project.logicalModel().sections,
					 (QStringList{QStringLiteral("Panel"), QStringLiteral("Panel/Supply")}));
			QVERIFY(ConnectionTable::setDeviceSection(&project, plc, QStringLiteral("Panel/Supply")));

				//A symbol drawn straight on a folio is taken in, same uuid
			Element *k1 = place(folio, QStringLiteral("coil"), QPointF(100, 100), QStringLiteral("K1"));
			QVERIFY(ConnectionTable::setDeviceSection(&project, k1->uuid(), QStringLiteral("Field")));
			const int adopted = project.logicalModel().indexOf(k1->uuid());
			QVERIFY(adopted >= 0);
			QCOMPARE(project.logicalModel().devices.at(adopted).placed, k1->uuid());
			QCOMPARE(ConnectionTable::drawnAs(&project, k1->uuid()), k1);

			ConnectionTableDockWidget table;
			table.setProject(&project);
			QTreeWidgetItem *row = table.itemOf(plc);
			QVERIFY(row && row->parent());
			QCOMPARE(row->parent()->text(ConnectionTableDockWidget::NameColumn), QStringLiteral("Supply"));
			QCOMPARE(row->parent()->parent()->text(ConnectionTableDockWidget::NameColumn),
					 QStringLiteral("Panel"));
			QCOMPARE(table.itemOf(k1)->parent()->text(ConnectionTableDockWidget::NameColumn),
					 QStringLiteral("Field"));

			QVERIFY(ConnectionTable::renameSection(&project, QStringLiteral("Panel"), QStringLiteral("Cabinet")));
			QCOMPARE(project.logicalModel().devices.first().section, QStringLiteral("Cabinet/Supply"));
				//Deleted, its components go up one
			QVERIFY(ConnectionTable::removeSection(&project, QStringLiteral("Cabinet/Supply")));
			QCOMPARE(project.logicalModel().devices.first().section, QStringLiteral("Cabinet"));
			QVERIFY(!project.logicalModel().sections.contains(QStringLiteral("Cabinet/Supply")));
			project.undoStack()->undo();
			QCOMPARE(project.logicalModel().devices.first().section, QStringLiteral("Cabinet/Supply"));
		}

		void aPotentialIsDrawnOnItsFolio()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *k1 = place(folio, QStringLiteral("coil"), QPointF(100, 100), QStringLiteral("K1"));
			Element *k2 = place(folio, QStringLiteral("coil"), QPointF(300, 100), QStringLiteral("K2"));
			QVERIFY(ConnectionTable::connectToPotential(
						&project, {k1->uuid(), QStringLiteral("A1")}, QStringLiteral("+24V")));
				//K2 put on it without its wire, as by a symbol placed later
			LogicalModel model = project.logicalModel();
			const QUuid supply = model.potentials.first().uuid;
			model.connect({k2->uuid(), QStringLiteral("A1")}, {supply, QString()});
			project.setLogicalModel(model);
			Terminal *a = pin(k1, QStringLiteral("A1"));
			Terminal *b = pin(k2, QStringLiteral("A1"));
			QVERIFY(!a->isLinkedTo(b));

			QString error;
			QVERIFY2(ConnectionTable::drawPotential(&project, supply, &error,
													ConnectionTable::RailPlace::Top),
					 qPrintable(error));
				//Each up to a tee of a rail across the top of the folio
			for (Terminal *terminal : {a, b}) {
				const auto ends = ConnectionTable::wiredTo(terminal);
				QCOMPARE(ends.size(), 1);
				QVERIFY(ends.first()->parentElement()->location().collectionPath()
						.contains(QStringLiteral("114_connections")));
				QVERIFY(ends.first()->dockConductor().y() < terminal->dockConductor().y());
				QCOMPARE(terminal->conductors().first()->properties().text, QStringLiteral("+24V"));
			}
				//Drawn already: nothing more
			QVERIFY(!ConnectionTable::drawPotential(&project, supply, &error));
			project.undoStack()->undo();
			QVERIFY(a->conductors().isEmpty());
			QVERIFY(b->conductors().isEmpty());
		}

		void theTableShowsTheComponentsToPlace()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")), QStringLiteral("-A1"));
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("coil")), QStringLiteral("-K1"),
						{plc, QStringLiteral("I0.0")});

			ConnectionTableDockWidget table;
			table.setProject(&project);
			QTreeWidgetItem *row = table.itemOf(plc);
			QVERIFY(row);
			QCOMPARE(row->text(ConnectionTableDockWidget::NameColumn), QStringLiteral("-A1"));
			QCOMPARE(row->text(ConnectionTableDockWidget::FolioColumn), QStringLiteral("to place"));
			QCOMPARE(row->childCount(), 3);
			QTreeWidgetItem *input = table.itemOf(plc, QStringLiteral("I0.0"));
			QVERIFY(input);
			QCOMPARE(input->text(ConnectionTableDockWidget::ConnectedColumn), QStringLiteral("-K1:A1"));
			QVERIFY(table.endOf(input) == (LogicalModel::End{plc, QStringLiteral("I0.0")}));

				//Drawn, the PLC shows what is left to draw
			Element *plc_symbol = place(folio, QStringLiteral("plc"), QPointF(200, 100), QString());
			auto *undo = new QUndoCommand(QStringLiteral("place"));
			ConnectionTable::finishPlacing(plc_symbol, plc, undo);
			project.undoStack()->push(undo);
			table.reload();
			QCOMPARE(table.itemOf(plc_symbol), table.itemOf(plc));
			input = table.itemOf(pin(plc_symbol, QStringLiteral("I0.0")));
			QVERIFY(input);
			QCOMPARE(input->text(ConnectionTableDockWidget::ConnectedColumn),
					 QStringLiteral("-K1:A1 (to draw)"));
			QCOMPARE(table.itemOf(coil)->text(ConnectionTableDockWidget::FolioColumn),
					 QStringLiteral("to place"));
		}

		void aContactIsLinkedToItsCoil()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			QVERIFY(defineRelay(&project));
			defineAll(&project);
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("relay")), QStringLiteral("-K1"));
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")), QStringLiteral("-A1"));
			QVERIFY(ConnectionTable::isCoil(&project, coil));
			QVERIFY(!ConnectionTable::isCoil(&project, plc));

			QString error;
			const QUuid contact = ConnectionTable::addContact(&project, coil, false, &error);
			QVERIFY2(!contact.isNull(), qPrintable(error));
			QVERIFY(ConnectionTable::addContact(&project, plc, false).isNull());
			QCOMPARE(ConnectionTable::coilOf(&project, contact), coil);
			QCOMPARE(ConnectionTable::contactsOf(&project, coil), QList<QUuid>{contact});
			const LogicalModel::Device added = project.logicalModel().devices.at(
						project.logicalModel().indexOf(contact));
			QCOMPARE(added.label, QStringLiteral("-K1"));
				//Numbered as the first contact of its coil
			QCOMPARE(added.pins, (QStringList{QStringLiteral("13"), QStringLiteral("14")}));

				//Listed under its coil
			ConnectionTableDockWidget table;
			table.setProject(&project);
			QVERIFY(table.itemOf(contact));
			QCOMPARE(table.itemOf(contact)->parent(), table.itemOf(coil));

				//Both placed: linked as a contact of its coil
			auto drop = [&project](const QUuid &device, const QPointF &pos) -> Element * {
				const LogicalModel &model = project.logicalModel();
				int state = 0;
				Element *element = ElementFactory::Instance()->createElement(
							ElementsLocation(model.devices.at(model.indexOf(device)).symbol,
											 &project),
							nullptr, &state);
				if (state || !element) return nullptr;
				project.diagrams().first()->addItem(element);
				element->setPos(pos);
				auto *undo = new QUndoCommand(QStringLiteral("place"));
				ConnectionTable::finishPlacing(element, device, undo);
				project.undoStack()->push(undo);
				return element;
			};
			Element *coil_symbol = drop(coil, QPointF(100, 100));
			QVERIFY(coil_symbol);
			Element *contact_symbol = drop(contact, QPointF(300, 100));
			QVERIFY(contact_symbol);
			QCOMPARE(contact_symbol->linkType(), Element::Slave);
				//Its symbol's unnamed terminals take those names
			QVERIFY(pin(contact_symbol, QStringLiteral("13")));
			QVERIFY(pin(contact_symbol, QStringLiteral("14")));
			QVERIFY(pin(contact_symbol, QStringLiteral("13"))->dockConductor().y()
					< pin(contact_symbol, QStringLiteral("14"))->dockConductor().y());
			QCOMPARE(contact_symbol->linkedElements(), QList<Element *>{coil_symbol});
			QCOMPARE(ConnectionTable::coilOf(&project, contact), coil);

			project.undoStack()->undo();
			QVERIFY(coil_symbol->linkedElements().isEmpty());
			Q_UNUSED(folio)
		}

		void aConnectionAcrossFoliosIsDrawnWithArrows()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			defineAll(&project);
			const QUuid plc = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("plc")), QStringLiteral("-A1"));
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("coil")), QStringLiteral("-K1"),
						{plc, QStringLiteral("I0.0")});
			auto drop = [&project](Diagram *folio, const QString &file, const QUuid &device) {
				Element *element = place(folio, file, QPointF(200, 200), QString());
				auto *undo = new QUndoCommand(QStringLiteral("place"));
				ConnectionTable::finishPlacing(element, device, undo);
				project.undoStack()->push(undo);
				return element;
			};
			Element *plc_symbol = drop(first, QStringLiteral("plc"), plc);
			Element *coil_symbol = drop(second, QStringLiteral("coil"), coil);
				//On two folios: still to draw
			QCOMPARE(project.logicalModel().connections.size(), 1);
			Terminal *input = pin(plc_symbol, QStringLiteral("I0.0"));
			Terminal *a1 = pin(coil_symbol, QStringLiteral("A1"));
			QVERIFY(input->conductors().isEmpty());

			QString error;
			QCOMPARE(ConnectionTable::drawAcross(&project, project.logicalModel().connections,
												 &error), 1);
			QVERIFY(project.logicalModel().connections.isEmpty());
			const auto out = ConnectionTable::wiredTo(input);
			const auto in = ConnectionTable::wiredTo(a1);
			QCOMPARE(out.size(), 1);
			QCOMPARE(in.size(), 1);
			QCOMPARE(out.first()->parentElement()->linkType(), Element::NextReport);
			QCOMPARE(in.first()->parentElement()->linkType(), Element::PreviousReport);
			QCOMPARE(out.first()->parentElement()->linkedElements(),
					 QList<Element *>{in.first()->parentElement()});

			project.undoStack()->undo();
			QVERIFY(input->conductors().isEmpty());
			QCOMPARE(project.logicalModel().connections.size(), 1);
		}

		void aTerminalIsConnectedToAWire()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			defineAll(&project);
			Element *k1 = place(folio, QStringLiteral("coil"), QPointF(100, 100), QStringLiteral("K1"));
			Element *k2 = place(folio, QStringLiteral("coil"), QPointF(300, 100), QStringLiteral("K2"));
			Element *k3 = place(folio, QStringLiteral("coil"), QPointF(320, 300), QStringLiteral("K3"));
			QVERIFY(ConnectionTable::connect(pin(k1, QStringLiteral("A2")),
											 pin(k2, QStringLiteral("A2"))));
			Conductor *wire = pin(k1, QStringLiteral("A2"))->conductors().first();
			QVERIFY(ConnectionTable::wireText(&project, wire).contains(QStringLiteral("K1:A2")));

				//On its folio: wired to its nearest end, K2:A2
			QString error;
			QVERIFY2(ConnectionTable::connectToWire(
						 &project, ConnectionTable::endOf(&project, pin(k3, QStringLiteral("A1"))),
						 wire, &error), qPrintable(error));
			QVERIFY(pin(k3, QStringLiteral("A1"))->isLinkedTo(pin(k2, QStringLiteral("A2"))));

				//A component not drawn: connected to an end, to draw
			const QUuid k4 = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("coil")), QStringLiteral("-K4"));
			QVERIFY2(ConnectionTable::connectToWire(&project, {k4, QStringLiteral("A1")}, wire,
													&error), qPrintable(error));
			QCOMPARE(project.logicalModel().connectionsOf({k4, QStringLiteral("A1")}).size(), 1);
		}

		void aCoilIsGivenToAContact()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			QVERIFY(defineRelay(&project));
				//A contact drawn by hand, linked to nothing
			int state = 0;
			ElementsLocation common(QStringLiteral(
				"common://10_electric/10_allpole/310_relays_contactors_contacts/"
				"02_contacts_cross_referencing/01_auxiliary_contacts/con_simple.elmt"));
			const ElementsLocation imported = project.importElement(common);
			QVERIFY(imported.exist());
			Element *contact = ElementFactory::Instance()->createElement(imported, nullptr, &state);
			QVERIFY(!state && contact);
			folio->addItem(contact);
			QVERIFY(ConnectionTable::isContact(&project, contact->uuid()));
			QVERIFY(ConnectionTable::coils(&project).isEmpty());

				//A coil added, not drawn: the contact waits for it
			const QUuid coil = ConnectionTable::addDevice(
						&project, location(&project, QStringLiteral("relay")), QStringLiteral("-K1"));
			QCOMPARE(ConnectionTable::coils(&project), QList<QUuid>{coil});
			QString error;
			QVERIFY2(ConnectionTable::setCoil(&project, contact->uuid(), coil, &error),
					 qPrintable(error));
			QCOMPARE(ConnectionTable::coilOf(&project, contact->uuid()), coil);
			QVERIFY(contact->isFree());

				//Drawn: linked
			Element *coil_symbol = place(folio, QStringLiteral("relay"), QPointF(100, 100), QString());
			QVERIFY(coil_symbol);
			auto *undo = new QUndoCommand(QStringLiteral("place"));
			ConnectionTable::finishPlacing(coil_symbol, coil, undo);
			project.undoStack()->push(undo);
			QCOMPARE(contact->linkedElements(), QList<Element *>{coil_symbol});

				//Undone, then linked at once, both drawn
			project.undoStack()->undo();
			QVERIFY(contact->isFree());
			project.undoStack()->undo();
			QVERIFY(ConnectionTable::coilOf(&project, contact->uuid()).isNull());
			QVERIFY2(ConnectionTable::setCoil(&project, contact->uuid(), coil_symbol->uuid(),
											  &error), qPrintable(error));
			QCOMPARE(contact->linkedElements(), QList<Element *>{coil_symbol});
		}
};

	//The folio arrows, rail tees and contacts come from the QET collection
static void useTheCollectionOfTheSources()
{
	QETApp::applyDirectoryArguments(QETArguments(QList<QString>{
		QStringLiteral("--common-elements-dir=" QET_ELEMENTS_DIR "/")}));
}

QET_APP_TEST_MAIN_PREPARED(tst_connectiontable, useTheCollectionOfTheSources)
#include "tst_connectiontable.moc"
