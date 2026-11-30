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
#include "pinnames.h"

#include <QLineF>
#include <QRegularExpression>

#include <algorithm>

namespace {
	/// The point size written in a font attribute, "Liberation Sans,6,..."
qreal pointSize(const QString &font)
{
	const QStringList fields = font.split(QLatin1Char(','));
	bool ok = false;
	const qreal size = fields.value(1).toDouble(&ok);
	return ok && size > 0 ? size : 9.0;
}

	/// A text that can be the name of a terminal: short, one word
bool canBeAName(const QString &text)
{
	static const QRegularExpression word(QStringLiteral("^\\S{1,8}$"));
	return word.match(text).hasMatch();
}

	/// Where the middle of a text anchored at (x, y) roughly is: the anchor
	/// is the left of its baseline, a letter about 0.6 of the size wide
QPointF middleOf(qreal x, qreal y, const QString &text, qreal size)
{
	return QPointF(x + text.size() * size * 0.3, y - size * 0.4);
}
}

namespace PinNames
{
	/**
		@return the plain texts the definition @p definition draws which
		can be the name of a terminal, with their middle. A dynamic text
		holding a fixed text counts; one showing an information of the
		symbol does not.
	*/
	QList<DrawnText> drawnTexts(const QDomElement &definition)
	{
		QList<DrawnText> list;
		const QDomElement description =
				definition.firstChildElement(QStringLiteral("description"));
		for (QDomElement e = description.firstChildElement(); !e.isNull();
			 e = e.nextSiblingElement())
		{
			QString text;
			if (e.tagName() == QLatin1String("text")) {
				text = e.attribute(QStringLiteral("text"));
			} else if (e.tagName() == QLatin1String("dynamic_text")
					   && e.attribute(QStringLiteral("text_from"))
							== QLatin1String("UserText")) {
				text = e.firstChildElement(QStringLiteral("text")).text();
			} else {
				continue;
			}
			text = text.trimmed();
			if (!canBeAName(text))
				continue;
				//A rotated text runs along another axis: its anchor is
				//as close as anything to its middle
			const qreal x = e.attribute(QStringLiteral("x")).toDouble();
			const qreal y = e.attribute(QStringLiteral("y")).toDouble();
			const bool rotated = e.attribute(QStringLiteral("rotation")).toDouble() != 0.0;
			const qreal size = pointSize(e.attribute(QStringLiteral("font")));
			list.append({rotated ? QPointF(x, y) : middleOf(x, y, text, size), text});
		}
		return list;
	}

	/**
		@return for each of @p pins, by its index, the text of @p texts
		which names it: the nearest one, no farther than @p max_distance.
		A text names one terminal at most, the nearest first, so two
		terminals side by side do not take the same name.
	*/
	QHash<int, QString> guess(const QList<QPointF> &pins,
							  const QList<DrawnText> &texts,
							  qreal max_distance)
	{
		struct Pair { qreal distance; int pin; int text; };
		QList<Pair> pairs;
		for (int p = 0; p < pins.size(); ++p) {
			for (int t = 0; t < texts.size(); ++t) {
				const qreal d = QLineF(pins.at(p), texts.at(t).center).length();
				if (d <= max_distance)
					pairs.append({d, p, t});
			}
		}
		std::stable_sort(pairs.begin(), pairs.end(),
						 [](const Pair &a, const Pair &b) {
			return a.distance < b.distance;
		});

		QHash<int, QString> names;
		QList<int> used_texts;
		for (const Pair &pair : std::as_const(pairs)) {
			if (names.contains(pair.pin) || used_texts.contains(pair.text))
				continue;
			names.insert(pair.pin, texts.at(pair.text).text);
			used_texts.append(pair.text);
		}
		return names;
	}

	/**
		@return the names of the terminals of the definition
		@p definition, in its order: their own, else the text drawn
		nearest to them. A terminal named neither way is left out: it
		could not be told apart once drawn.
	*/
	QStringList pinsOf(const QDomElement &definition)
	{
		const QDomElement description =
				definition.firstChildElement(QStringLiteral("description"));
		QList<QString> names;
		QList<QPointF> unnamed_points;
		QList<int> unnamed_rows;
		for (QDomElement e = description.firstChildElement(QStringLiteral("terminal"));
			 !e.isNull(); e = e.nextSiblingElement(QStringLiteral("terminal")))
		{
			const QString name = e.attribute(QStringLiteral("name")).trimmed();
			if (name.isEmpty() || name == QLatin1String("_")) {
				unnamed_rows.append(names.size());
				unnamed_points.append(QPointF(e.attribute(QStringLiteral("x")).toDouble(),
											  e.attribute(QStringLiteral("y")).toDouble()));
			}
			names.append(name == QLatin1String("_") ? QString() : name);
		}
		const QHash<int, QString> found = guess(unnamed_points, drawnTexts(definition));
		for (auto it = found.constBegin(); it != found.constEnd(); ++it)
			names[unnamed_rows.at(it.key())] = it.value();
		QStringList pins;
		for (const QString &name : std::as_const(names))
			if (!name.isEmpty() && !pins.contains(name))
				pins.append(name);
		return pins;
	}
}
