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
#ifndef SETTINGSSEARCH_H
#define SETTINGSSEARCH_H

#include <QList>
#include <QString>
#include <QStringList>

class QWidget;

/**
	@brief The SettingsSearch class
	Finds the settings of a configuration page from what the user types:
	the labels, buttons, group boxes and tab titles the page shows, with
	their tool tips. Matching ignores case, accents and the "&" of
	mnemonics, and every word typed must appear in the same text.
	A setting on a tab not shown, or in a scroll area, is found too, and
	reveal() brings it in view.
*/
class SettingsSearch
{
	public:
		static QString fold(const QString &text);
		static bool matches(const QString &text, const QString &query);
		static QStringList textsOf(const QWidget *widget);
		static QList<QWidget *> find(QWidget *page, const QString &query);
		static void reveal(QWidget *widget);
		static void highlight(QWidget *widget, bool on);

	private:
		static bool isShownIn(const QWidget *widget, const QWidget *page);
};

#endif // SETTINGSSEARCH_H
