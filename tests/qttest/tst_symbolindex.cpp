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
#include "connectiontable/symbolindex.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

/**
	Finding a symbol of the collections by what is typed (SymbolIndex).
*/
class tst_symbolindex : public QObject
{
	Q_OBJECT

	static bool write(const QString &dir, const QString &relative, const QString &names)
	{
		const QString file = dir + QLatin1Char('/') + relative;
		QDir().mkpath(QFileInfo(file).path());
		QFile f(file);
		if (!f.open(QIODevice::WriteOnly)) return false;
		f.write(QStringLiteral("<definition type=\"element\"><names>%1</names></definition>")
				.arg(names).toUtf8());
		return true;
	}

	QList<SymbolIndex::Entry> collection(QTemporaryDir &dir)
	{
		[&]() {
			QVERIFY(write(dir.path(), QStringLiteral("siemens/6es7-1200/6es7214-1ag40-0xb0.elmt"),
						  QStringLiteral("<name lang=\"en\">CPU 1214C DC/DC/DC</name>"
										 "<name lang=\"it\">CPU 1214C DC/DC/DC</name>")));
			QVERIFY(write(dir.path(), QStringLiteral("relays/coil.elmt"),
						  QStringLiteral("<name lang=\"en\">Relay coil</name>"
										 "<name lang=\"it\">Bobina relè</name>")));
			QVERIFY(write(dir.path(), QStringLiteral("sensors/prox.elmt"),
						  QStringLiteral("<name lang=\"fr\">Détecteur</name>")));
		}();
		return SymbolIndex::scan({{QStringLiteral("common://"), dir.path()}},
								 QStringLiteral("it"));
	}

	static QStringList names(const QList<SymbolIndex::Entry> &entries)
	{
		QStringList list;
		for (const auto &entry : entries) list << entry.name;
		return list;
	}

	private slots:
		void namesAreInTheLanguageAsked()
		{
			QTemporaryDir dir;
			const auto entries = collection(dir);
			QCOMPARE(entries.size(), 3);
			QVERIFY(names(entries).contains(QStringLiteral("Bobina relè")));
				//No Italian, no English: its first name
			QVERIFY(names(entries).contains(QStringLiteral("Détecteur")));
			for (const auto &entry : entries)
				QVERIFY(entry.path.startsWith(QStringLiteral("common://")));
		}

		void foundByFolderNameOrCode()
		{
			QTemporaryDir dir;
			const auto entries = collection(dir);
			const QString cpu = QStringLiteral("CPU 1214C DC/DC/DC");
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("s7-1200"))), QStringList{cpu});
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("1214c"))), QStringList{cpu});
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("6ES7 214"))), QStringList{cpu});
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("6ES7214-1AG40"))), QStringList{cpu});
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("bobina"))),
					 QStringList{QStringLiteral("Bobina relè")});
			QVERIFY(SymbolIndex::search(entries, QStringLiteral("1214c bobina")).isEmpty());
			QVERIFY(SymbolIndex::search(entries, QStringLiteral("  ")).isEmpty());
		}

		void theSymbolsWithTerminalsComeFirst()
		{
			QTemporaryDir dir;
			const QString front = dir.path() + QStringLiteral("/front.elmt");
			const QString wiring = dir.path() + QStringLiteral("/wiring.elmt");
			for (const auto &file : {front, wiring}) {
				QFile f(file);
				QVERIFY(f.open(QIODevice::WriteOnly));
				const bool wired = file == wiring;
				f.write(QStringLiteral(
					"<definition type=\"element\"><names><name lang=\"en\">CPU 1212C %1</name>"
					"</names><description>%2</description></definition>")
						.arg(wired ? QStringLiteral("wiring") : QStringLiteral("front"),
							 wired ? QStringLiteral("<terminal x=\"0\" y=\"0\"/><terminal x=\"10\" y=\"0\"/>")
								   : QStringLiteral("<terminal x=\"0\" y=\"0\"/>")).toUtf8());
			}
			const auto entries = SymbolIndex::scan({{QStringLiteral("common://"), dir.path()}},
												   QStringLiteral("en"));
			const auto found = SymbolIndex::search(entries, QStringLiteral("1212c"));
			QCOMPARE(names(found), (QStringList{QStringLiteral("CPU 1212C wiring"),
												QStringLiteral("CPU 1212C front")}));
			QCOMPARE(found.at(0).terminals, 2);
			QVERIFY(!found.at(1).isWirable());
		}

		void foundInAnyLanguageAndByFolder()
		{
			QTemporaryDir dir;
			QVERIFY(write(dir.path(), QStringLiteral("contacts/aux/no.elmt"),
						  QStringLiteral("<name lang=\"en\">Simple contact</name>"
										 "<name lang=\"it\">Contatto semplice (NO)</name>")));
			QFile folder(dir.path() + QStringLiteral("/contacts/aux/qet_directory"));
			QVERIFY(folder.open(QIODevice::WriteOnly));
			folder.write("<qet-directory><names><name lang=\"en\">Auxiliary contacts</name>"
						 "<name lang=\"it\">Contatti ausiliari</name></names></qet-directory>");
			folder.close();
				//A regional language takes the names of its base language
			auto entries = SymbolIndex::scan({{QStringLiteral("common://"), dir.path()}},
											 QStringLiteral("it_IT"));
			QCOMPARE(entries.size(), 1);
			QCOMPARE(entries.first().name, QStringLiteral("Contatto semplice (NO)"));
			QCOMPARE(entries.first().folder_names,
					 (QStringList{QStringLiteral("contacts"), QStringLiteral("Contatti ausiliari")}));
				//In English, still found by its Italian name or folder
			entries = SymbolIndex::scan({{QStringLiteral("common://"), dir.path()}},
										QStringLiteral("en"));
			QCOMPARE(entries.first().name, QStringLiteral("Simple contact"));
			QCOMPARE(SymbolIndex::search(entries, QStringLiteral("contatto")).size(), 1);
			QCOMPARE(SymbolIndex::search(entries, QStringLiteral("ausiliari")).size(), 1);
		}

		void aFolioReferenceComesAfterTheContact()
		{
			QTemporaryDir dir;
			for (const QString &type : {QStringLiteral("previous_report"), QStringLiteral("slave")}) {
				QFile f(dir.path() + QLatin1Char('/') + type + QStringLiteral(".elmt"));
				QVERIFY(f.open(QIODevice::WriteOnly));
				f.write(QStringLiteral(
					"<definition type=\"element\" link_type=\"%1\"><names>"
					"<name lang=\"it\">Contatto NC</name></names><description>"
					"<terminal x=\"0\" y=\"0\"/><terminal x=\"0\" y=\"10\"/>"
					"</description></definition>").arg(type).toUtf8());
			}
			const auto entries = SymbolIndex::scan({{QStringLiteral("common://"), dir.path()}},
												   QStringLiteral("it"));
			const auto found = SymbolIndex::search(entries, QStringLiteral("contatto nc"));
			QCOMPARE(found.size(), 2);
			QCOMPARE(found.at(0).link_type, QStringLiteral("slave"));
			QVERIFY(found.at(1).isReport());
			QVERIFY(!found.at(1).isWirable());
		}

		void theNameMatchesComeFirst()
		{
			const QList<SymbolIndex::Entry> entries {
				{QStringLiteral("common://relays/a.elmt"), QStringLiteral("Contact"),
				 QStringLiteral("relays"), QStringLiteral("contact relays/a.elmt relaysa")},
				{QStringLiteral("common://b.elmt"), QStringLiteral("Relay coil"),
				 QStringLiteral("."), QStringLiteral("relaycoil relay coil b.elmt")},
			};
			QCOMPARE(names(SymbolIndex::search(entries, QStringLiteral("relay"))),
					 (QStringList{QStringLiteral("Relay coil"), QStringLiteral("Contact")}));
		}
};

QTEST_GUILESS_MAIN(tst_symbolindex)
#include "tst_symbolindex.moc"
