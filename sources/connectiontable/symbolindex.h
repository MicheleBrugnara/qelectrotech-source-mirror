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
#ifndef SYMBOLINDEX_H
#define SYMBOLINDEX_H

#include <QList>
#include <QString>
#include <QStringList>

/**
	@brief The SymbolIndex namespace
	Finding a symbol of the collections by what is typed: words of its
	name, its article code ("6ES7 214", "1214c") or its folders
	("s7-1200"). Pure: folders are read, nothing else. The panel of
	components and connections searches with it.
*/
namespace SymbolIndex
{
	struct Entry
	{
		QString path;    ///< collection path, e.g. common://10_electric/a.elmt
		QString name;    ///< its name in the language asked for
		QString folder;  ///< its folder, relative to the collection
		QString key;     ///< what a search is matched against, simplified
		int terminals = -1;  ///< how many terminals it has, -1 unknown
			/// Its folders by their names in the language asked for,
			/// as the collection panel shows them
		QStringList folder_names;
			/// Its kind of link: "simple", "master", "slave",
			/// "previous_report"...
		QString link_type;
			/// A folio reference, an arrow to another folio: not a
			/// component
		bool isReport() const {return link_type.endsWith(QLatin1String("_report"));}
			/// Has terminals to connect: not a front view of one or none,
			/// nor a folio reference
		bool isWirable() const
		{return !isReport() && (terminals < 0 || terminals >= 2);}
	};

	struct Root
	{
		QString protocol;   ///< common://, company:// or custom://
		QString directory;  ///< where the collection is on disk
	};

	QString simplified(const QString &text);
	QString nameIn(const QByteArray &definition, const QString &lang);
	QStringList allNames(const QByteArray &definition);
	QList<Entry> scan(const QList<Root> &roots, const QString &lang);
	QList<Entry> search(const QList<Entry> &entries, const QString &query,
						int limit = 300);
}

#endif // SYMBOLINDEX_H
