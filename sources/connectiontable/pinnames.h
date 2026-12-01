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
#ifndef PINNAMES_H
#define PINNAMES_H

#include <QDomElement>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QString>
#include <QStringList>

/**
	@brief The PinNames namespace
	Many symbols of the collection leave their terminals unnamed and only
	draw the name beside them: "I0.0", "L+", "M". The connection table
	lists terminals by name, so for an unnamed terminal it offers the text
	drawn nearest to it. Pure: a definition and points go in, names come
	out. No scene, no project.

	Coordinates are the symbol's own, as in its definition.
*/
namespace PinNames
{
		/// A text drawn by the definition, and roughly where its middle is
	struct DrawnText
	{
		QPointF center;
		QString text;
	};

		/// Farthest a drawn text may be from a terminal to name it
	constexpr qreal MaxDistance = 30.0;

	QList<DrawnText> drawnTexts(const QDomElement &definition);
	QHash<int, QString> guess(const QList<QPointF> &pins,
							  const QList<DrawnText> &texts,
							  qreal max_distance = MaxDistance);
	QStringList pinsOf(const QDomElement &definition);
}

#endif // PINNAMES_H
