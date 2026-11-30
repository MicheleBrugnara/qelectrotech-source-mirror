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
#include "settingssearch.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QTabWidget>
#include <QTest>
#include <QVBoxLayout>

/**
	SettingsSearch: what a settings page shows is found whatever the case,
	accents or mnemonics, on tabs not in front too, and a setting found is
	brought in view.
*/
class tst_settingssearch : public QObject
{
	Q_OBJECT

private slots:
	void matches_data()
	{
		QTest::addColumn<QString>("text");
		QTest::addColumn<QString>("query");
		QTest::addColumn<bool>("expected");
		QTest::newRow("case")     << "Grid size"            << "GRID"         << true;
		QTest::newRow("accents")  << "Numérotation"         << "numerotation" << true;
		QTest::newRow("mnemonic") << "&Language"            << "lang"         << true;
		QTest::newRow("words")    << "Show the grid of new folios" << "grid folio" << true;
		QTest::newRow("one word missing") << "Show the grid" << "grid folio"  << false;
		QTest::newRow("html")     << "<b>Grid</b> size"     << "grid size"    << true;
		QTest::newRow("empty")    << "Grid"                 << "  "           << false;
	}

	void matches()
	{
		QFETCH(QString, text);
		QFETCH(QString, query);
		QFETCH(bool, expected);
		QCOMPARE(SettingsSearch::matches(text, query), expected);
	}

	void findsOnHiddenTabs()
	{
		QWidget page;
		auto *layout = new QVBoxLayout(&page);
		auto *tabs = new QTabWidget(&page);
		layout->addWidget(tabs);

		auto *first = new QWidget;
		auto *first_layout = new QVBoxLayout(first);
		first_layout->addWidget(new QLabel(QStringLiteral("Language")));
		tabs->addTab(first, QStringLiteral("General"));

		auto *second = new QWidget;
		auto *second_layout = new QVBoxLayout(second);
		auto *group = new QGroupBox(QStringLiteral("Wires"));
		auto *group_layout = new QVBoxLayout(group);
		auto *check = new QCheckBox(QStringLiteral("Number new wires"));
		group_layout->addWidget(check);
		second_layout->addWidget(group);
		tabs->addTab(second, QStringLiteral("Numbering"));

		page.show();
		QVERIFY(QTest::qWaitForWindowExposed(&page));
		QCOMPARE(tabs->currentIndex(), 0);

		const auto found = SettingsSearch::find(&page, QStringLiteral("wire"));
		QCOMPARE(found.size(), 2);
		QVERIFY(found.contains(group));
		QVERIFY(found.contains(check));

		SettingsSearch::reveal(check);
		QCOMPARE(tabs->currentIndex(), 1);

			// a tab is found by its title
		QCOMPARE(SettingsSearch::find(&page, QStringLiteral("numbering")),
				 QList<QWidget *>{second});
	}

	void skipsHiddenSettings()
	{
		QWidget page;
		auto *layout = new QVBoxLayout(&page);
		auto *shown = new QLabel(QStringLiteral("Grid size"));
		auto *hidden = new QLabel(QStringLiteral("Grid colour"));
		layout->addWidget(shown);
		layout->addWidget(hidden);
		hidden->hide();
		QCOMPARE(SettingsSearch::find(&page, QStringLiteral("grid")),
				 QList<QWidget *>{shown});
	}

	void highlightGivesStyleBack()
	{
		QLabel label(QStringLiteral("Grid"));
		label.setStyleSheet(QStringLiteral("QLabel {font-weight: bold;}"));
		SettingsSearch::highlight(&label, true);
		QVERIFY(label.styleSheet().contains(QStringLiteral("highlight")));
		SettingsSearch::highlight(&label, true);
		SettingsSearch::highlight(&label, false);
		QCOMPARE(label.styleSheet(), QStringLiteral("QLabel {font-weight: bold;}"));
	}
};

QTEST_MAIN(tst_settingssearch)
#include "tst_settingssearch.moc"
