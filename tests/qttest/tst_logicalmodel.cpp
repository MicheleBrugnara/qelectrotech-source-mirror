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
#include "connectiontable/logicalmodel.h"

#include <QDomDocument>
#include <QtTest>

/**
	The components of a project not drawn yet and their connections
	(LogicalModel): kept in the project file, connected once, numbered.
*/
class tst_logicalmodel : public QObject
{
	Q_OBJECT

	static LogicalModel sample()
	{
		LogicalModel model;
		LogicalModel::Device plc;
		plc.uuid = QUuid::createUuid();
		plc.label = QStringLiteral("-A1");
		plc.symbol = QStringLiteral("embed://import/cpu.elmt");
		plc.name = QStringLiteral("CPU 1214C");
		plc.pins = QStringList{QStringLiteral("I0.0"), QStringLiteral("Q0.0")};
		LogicalModel::Device coil;
		coil.uuid = QUuid::createUuid();
		coil.label = QStringLiteral("-K1");
		coil.symbol = QStringLiteral("embed://import/coil.elmt");
		coil.name = QStringLiteral("Coil");
		coil.description = QStringLiteral("Pump");
		coil.pins = QStringList{QStringLiteral("A1"), QStringLiteral("A2")};
		coil.placed = QUuid::createUuid();
		coil.section = QStringLiteral("Panel/Supply");
		model.devices << plc << coil;
		model.sections << QStringLiteral("Panel") << QStringLiteral("Panel/Supply");
		model.connect({plc.uuid, QStringLiteral("Q0.0")}, {coil.uuid, QStringLiteral("A1")});
		return model;
	}

	private slots:
		void theModelIsReadAsItWasWritten()
		{
			const LogicalModel model = sample();
			QDomDocument document;
			document.appendChild(model.toXml(document));
			QCOMPARE(document.documentElement().tagName(), QStringLiteral("logicaldevices"));

			QDomDocument read;
			QVERIFY(read.setContent(document.toString()));
			const LogicalModel again = LogicalModel::fromXml(read.documentElement());
			QCOMPARE(again.devices.size(), 2);
			QCOMPARE(again.connections.size(), 1);
			QVERIFY(again == model);
		}

		void potentialsAreKept()
		{
			LogicalModel model = sample();
			const LogicalModel::Potential supply{QUuid::createUuid(), QStringLiteral("+24V")};
			model.potentials << supply;
			const LogicalModel::End a2{model.devices.at(1).uuid, QStringLiteral("A2")};
			QVERIFY(model.connect(a2, {supply.uuid, QString()}));
			QCOMPARE(model.indexOfPotential(QStringLiteral("+24v")), 0);
			QCOMPARE(model.indexOfPotential(supply.uuid), 0);

			QDomDocument document;
			document.appendChild(model.toXml(document));
			QVERIFY(LogicalModel::fromXml(document.documentElement()) == model);

			model.removeDevice(supply.uuid);
			QVERIFY(model.potentials.isEmpty());
			QCOMPARE(model.connections.size(), 1);
		}

		void aContactKeepsItsCoil()
		{
			LogicalModel model = sample();
			const QUuid coil = model.devices.at(1).uuid;
			LogicalModel::Device contact;
			contact.uuid = QUuid::createUuid();
			contact.label = QStringLiteral("-K1");
			contact.symbol = QStringLiteral("embed://import/no.elmt");
			contact.master = coil;
			model.devices << contact;
			QCOMPARE(model.contactsOf(coil), QList<QUuid>{contact.uuid});

			QDomDocument document;
			document.appendChild(model.toXml(document));
			QVERIFY(LogicalModel::fromXml(document.documentElement()) == model);

				//Its coil removed, it is a contact of nothing
			model.removeDevice(coil);
			QVERIFY(model.devices.last().master.isNull());
			QVERIFY(model.contactsOf(coil).isEmpty());
		}

		void twoEndsAreConnectedOnce()
		{
			LogicalModel model = sample();
			const LogicalModel::End q0{model.devices.at(0).uuid, QStringLiteral("Q0.0")};
			const LogicalModel::End a1{model.devices.at(1).uuid, QStringLiteral("A1")};
			QVERIFY(!model.connect(q0, a1));
			QVERIFY(!model.connect(a1, q0));
			QVERIFY(!model.connect(a1, a1));
			QCOMPARE(model.connectionsOf(a1).size(), 1);
			QVERIFY(model.connectionsOf(a1).first().other(a1) == q0);

			model.disconnect(a1, q0);
			QVERIFY(model.connections.isEmpty());
		}

		void aRemovedComponentTakesItsConnections()
		{
			LogicalModel model = sample();
			const QUuid coil = model.devices.at(1).uuid;
			QCOMPARE(model.indexOfPlaced(model.devices.at(1).placed), 1);
			model.removeDevice(coil);
			QCOMPARE(model.devices.size(), 1);
			QVERIFY(model.connections.isEmpty());
			QCOMPARE(model.indexOf(coil), -1);
		}

		void rangesOfTerminalsAreExpanded()
		{
			QCOMPARE(LogicalModel::expandPins(QStringLiteral("I0.6-I1.1\nL+, M")),
					 (QStringList{QStringLiteral("I0.6"), QStringLiteral("I0.7"),
								  QStringLiteral("I1.0"), QStringLiteral("I1.1"),
								  QStringLiteral("L+"), QStringLiteral("M")}));
			QCOMPARE(LogicalModel::expandPins(QStringLiteral("X1:1-3; A1-A2; A1")),
					 (QStringList{QStringLiteral("X1:1"), QStringLiteral("X1:2"),
								  QStringLiteral("X1:3"), QStringLiteral("A1"),
								  QStringLiteral("A2")}));
				//Backwards: kept as written
			QCOMPARE(LogicalModel::expandPins(QStringLiteral("5-1")),
					 QStringList{QStringLiteral("5-1")});
		}

		void labelsAreNumbered()
		{
			const QStringList used{QStringLiteral("-K1"), QStringLiteral("-K2"),
								   QStringLiteral("-A1")};
			QCOMPARE(LogicalModel::nextLabel(QStringLiteral("-K"), used), QStringLiteral("-K3"));
			QCOMPARE(LogicalModel::nextLabel(QStringLiteral("-B"), used), QStringLiteral("-B1"));
			QCOMPARE(LogicalModel::nextLabel(QStringLiteral("-K5"), used), QStringLiteral("-K5"));
			QCOMPARE(LogicalModel::nextLabel(QStringLiteral("-K1"), used), QStringLiteral("-K3"));
			QCOMPARE(LogicalModel::nextLabel(QStringLiteral("-a1"), used), QStringLiteral("-a2"));
			QCOMPARE(LogicalModel::nextLabel(QString(), used), QString());
		}
};

QTEST_GUILESS_MAIN(tst_logicalmodel)
#include "tst_logicalmodel.moc"
