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
#ifndef SYMBOLSEARCHDIALOG_H
#define SYMBOLSEARCHDIALOG_H

#include "../ElementsCollection/elementslocation.h"
#include "../connectiontable/symbolindex.h"

#include <QDialog>

#include <functional>

class QLabel;
class QLineEdit;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

/**
	@brief The SymbolSearchDialog class
	Choose a symbol of the collections by typing words of its name, its
	article code or its folders: "s7-1200", "1214c", "6ES7 214".
*/
class SymbolSearchDialog : public QDialog
{
	Q_OBJECT

	public:
		explicit SymbolSearchDialog(QWidget *parent = nullptr);

		void setQuery(const QString &query);
		ElementsLocation location() const;
		QList<ElementsLocation> locations() const;

		static ElementsLocation choose(QWidget *parent, const QString &query = QString());
		static QList<ElementsLocation> chooseMany(QWidget *parent,
												  const QString &query = QString());

	private:
		void search();
		void browse(const std::function<QTreeWidgetItem *(
						QTreeWidgetItem *, const SymbolIndex::Entry &)> &add);
		static QString lastQuery();
		static void keepQuery(const QString &query);

	private:
		QLineEdit *m_query = nullptr;
		QTreeWidget *m_results = nullptr;
		QLabel *m_count = nullptr;
		QTimer *m_timer = nullptr;
};

#endif // SYMBOLSEARCHDIALOG_H
