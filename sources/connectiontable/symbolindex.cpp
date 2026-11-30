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
#include "symbolindex.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace SymbolIndex
{
	/**
		@return @p text in lower case with its spaces, dashes, dots and
		underscores taken out: "6ES7 214-1AG40" and "6es7214_1ag40" match
	*/
	QString simplified(const QString &text)
	{
		static const QRegularExpression separators(QStringLiteral("[\\s\\-_.\\/]+"));
		return text.toLower().remove(separators);
	}

	/**
		@return the name the start of the definition @p definition gives in
		the language @p lang, else in English, else its first name
	*/
	QString nameIn(const QByteArray &definition, const QString &lang)
	{
		static const QRegularExpression name_rx(
					QStringLiteral("<name\\s+lang=\"([^\"]*)\"\\s*>([^<]*)</name>"));
		const QString text = QString::fromUtf8(definition);
		QString first, english;
		auto it = name_rx.globalMatch(text);
		while (it.hasNext()) {
			const auto match = it.next();
			const QString value = match.captured(2).trimmed();
			if (value.isEmpty())
				continue;
			if (match.captured(1) == lang)
				return value;
			if (match.captured(1) == QLatin1String("en"))
				english = value;
			if (first.isEmpty())
				first = value;
		}
		return english.isEmpty() ? first : english;
	}

	/**
		@return every symbol (.elmt) of the collections @p roots, named in
		the language @p lang
	*/
	QList<Entry> scan(const QList<Root> &roots, const QString &lang)
	{
		QList<Entry> entries;
		for (const Root &root : roots) {
			const QDir base(root.directory);
			if (root.directory.isEmpty() || !base.exists())
				continue;
			QDirIterator it(root.directory, {QStringLiteral("*.elmt")},
							QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext()) {
				const QString file = it.next();
				const QString relative = base.relativeFilePath(file);
				QFile f(file);
				if (!f.open(QIODevice::ReadOnly))
					continue;
					//The names are at the start of a definition, the
					//terminals anywhere
				const QByteArray head = f.readAll();
				Entry entry;
				entry.path = root.protocol + relative;
				entry.folder = QFileInfo(relative).path();
				entry.name = nameIn(head, lang);
				if (entry.name.isEmpty())
					entry.name = QFileInfo(relative).completeBaseName();
				entry.terminals = int(head.count("<terminal "));
				entry.key = simplified(entry.name + relative)
						+ QLatin1Char(' ') + entry.name.toLower()
						+ QLatin1Char(' ') + relative.toLower();
				entries.append(entry);
			}
		}
		return entries;
	}

	/**
		@return the entries holding every word of @p query, as typed or
		simplified, at most @p limit of them; the ones whose name holds the
		words first
	*/
	QList<Entry> search(const QList<Entry> &entries, const QString &query,
						int limit)
	{
		QStringList words;
		for (const QString &word : query.toLower().split(QRegularExpression(QStringLiteral("\\s+")),
														 Qt::SkipEmptyParts)) {
			const QString simple = simplified(word);
			if (!simple.isEmpty())
				words << simple;
		}
		QList<Entry> in_name, elsewhere;
		if (words.isEmpty())
			return in_name;
		for (const Entry &entry : entries) {
			bool all = true;
			for (const QString &word : std::as_const(words)) {
				if (!entry.key.contains(word)) {
					all = false;
					break;
				}
			}
			if (!all)
				continue;
			const QString name = simplified(entry.name);
			bool named = true;
			for (const QString &word : std::as_const(words))
				named = named && name.contains(word);
			(named ? in_name : elsewhere).append(entry);
			if (in_name.size() >= limit)
				break;
		}
			//The ones with terminals to connect before the drawings
		auto wirableFirst = [](QList<Entry> &list) {
			std::stable_partition(list.begin(), list.end(),
								  [](const Entry &e) {return e.isWirable();});
		};
		wirableFirst(in_name);
		wirableFirst(elsewhere);
		in_name += elsewhere;
		if (in_name.size() > limit)
			in_name.resize(limit);
		return in_name;
	}
}
