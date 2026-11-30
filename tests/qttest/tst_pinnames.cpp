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
#include "connectiontable/pinnames.h"

#include <QDomDocument>
#include <QtTest>

/**
	The names the connection table reads from the drawing of a symbol
	whose terminals are unnamed (PinNames).
*/
class tst_pinnames : public QObject
{
	Q_OBJECT

	static QDomElement definition(QDomDocument &document, const QString &description)
	{
		document.setContent(QStringLiteral(
			"<definition type=\"element\"><description>%1</description></definition>")
							.arg(description));
		return document.documentElement();
	}

	private slots:
		void plainAndUserTextsAreRead()
		{
			QDomDocument document;
			const auto texts = PinNames::drawnTexts(definition(document, QStringLiteral(
				"<text text=\"I0.0\" x=\"0\" y=\"10\" font=\"Sans,6,-1\"/>"
				"<text text=\"CPU 1214C\" x=\"0\" y=\"50\"/>"
				"<dynamic_text x=\"30\" y=\"10\" text_from=\"UserText\"><text>L+</text></dynamic_text>"
				"<dynamic_text x=\"60\" y=\"10\" text_from=\"ElementInfo\"><text>label</text></dynamic_text>")));
				//"CPU 1214C" is two words: not a name; the label is no text
			QCOMPARE(texts.size(), 2);
			QCOMPARE(texts.at(0).text, QStringLiteral("I0.0"));
			QCOMPARE(texts.at(1).text, QStringLiteral("L+"));
				//The middle of "I0.0": 4 letters of a 6 point font
			QCOMPARE(texts.at(0).center, QPointF(4 * 6 * 0.3, 10 - 6 * 0.4));
		}

		void theNearestTextNamesTheTerminal()
		{
			const QList<PinNames::DrawnText> texts {
				{QPointF(0, 10), QStringLiteral("I0.0")},
				{QPointF(20, 10), QStringLiteral("I0.1")},
			};
			const auto names = PinNames::guess({QPointF(20, 0), QPointF(0, 0)}, texts);
			QCOMPARE(names.value(0), QStringLiteral("I0.1"));
			QCOMPARE(names.value(1), QStringLiteral("I0.0"));
		}

		void aTextNamesOneTerminalOnly()
		{
			const QList<PinNames::DrawnText> texts {
				{QPointF(0, 3), QStringLiteral("M")},
			};
			const auto names = PinNames::guess({QPointF(0, 10), QPointF(0, 0)}, texts);
			QCOMPARE(names.size(), 1);
				//The second terminal is nearer
			QCOMPARE(names.value(1), QStringLiteral("M"));
		}

		void aFarTextNamesNothing()
		{
			const QList<PinNames::DrawnText> texts {
				{QPointF(0, 100), QStringLiteral("N")},
			};
			QVERIFY(PinNames::guess({QPointF(0, 0)}, texts).isEmpty());
		}

		void theTerminalsOfADefinitionAreListed()
		{
			QDomDocument document;
				//Named, unnamed with a text beside it, unnamed alone, a
				//name twice: the alone one cannot be told apart
			const QStringList pins = PinNames::pinsOf(definition(document, QStringLiteral(
				"<terminal x=\"0\" y=\"0\" orientation=\"n\" name=\"A1\"/>"
				"<terminal x=\"0\" y=\"20\" orientation=\"s\" name=\"_\"/>"
				"<terminal x=\"200\" y=\"200\" orientation=\"s\"/>"
				"<terminal x=\"40\" y=\"0\" orientation=\"n\" name=\"A1\"/>"
				"<text text=\"A2\" x=\"-2\" y=\"28\" font=\"Sans,6,-1\"/>")));
			QCOMPARE(pins, (QStringList{QStringLiteral("A1"), QStringLiteral("A2")}));
		}
};

QTEST_GUILESS_MAIN(tst_pinnames)
#include "tst_pinnames.moc"
