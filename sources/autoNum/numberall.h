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
#ifndef NUMBERALL_H
#define NUMBERALL_H

#include "numerotationcontext.h"
#include "renumberconductorscommand.h"
#include "renumberelementscommand.h"

#include <QCoreApplication>
#include <QStringList>
#include <QUuid>
#include <QVector>

class QETProject;

/**
	@brief The NumberAll class
	Numbers a whole project in one go, from a ready-made style, without
	defining a numbering first: every element by its prefix (-K1, -K2,
	-Q1...), every potential of wires one after the other.

	Each element prefix gets an element numbering of its own, so each
	prefix counts from 1; the wires get one conductor numbering. Those
	numberings are made when missing and redefined when the style changed,
	so numbering again after a change starts over from the first number,
	in folio and position order. Elements with a frozen label are left as
	they are unless asked, and their labels are not given again.

	plan() works out what would change, nothing changed yet; apply() does
	it as one undo step.
*/
class NumberAll
{
	Q_DECLARE_TR_FUNCTIONS(NumberAll)

	public:
		enum class ElementStyle {
			PrefixNumber,        ///< -K1, -K2
			PrefixFolioNumber,   ///< -K3.1: folio 3, first -K of the folio
			PrefixFolioColumn    ///< -K3.4: folio 3, column 4
		};
		enum class WireStyle {
			Number,              ///< 1, 2, 3
			FolioNumber          ///< 3.1: folio 3, first potential of the folio
		};

		struct Options
		{
			bool elements = true;
			ElementStyle element_style = ElementStyle::PrefixNumber;
			bool dash = true;           ///< labels start with "-"
			bool terminals = false;     ///< number terminals too
			bool frozen = false;        ///< number frozen labels too
			bool wires = true;
			WireStyle wire_style = WireStyle::Number;
		};

			/// The elements of one prefix and their numbering
		struct ElementGroup
		{
			QString title;
			QUuid id;
			bool create = false;        ///< the numbering does not exist yet
			NumerotationContext before; ///< its definition now (empty if new)
			NumerotationContext rule;   ///< the definition it is given
			NumerotationContext after;  ///< the definition, counters moved on
			QVector<RenumberElementsCommand::ElementChange> changes;
		};

		struct Plan
		{
			QVector<ElementGroup> groups;
			int elementChanges = 0;     ///< elements whose label changes
			int frozen = 0;             ///< frozen labels left as they are
			int noPrefix = 0;           ///< elements without prefix, left out
			QString wireTitle;
			bool createWireScheme = false;
			NumerotationContext wireRule;
			RenumberConductorsCommand::Plan wires;
			int wireChanges = 0;        ///< potentials whose number changes
			QStringList duplicates;     ///< labels two elements would share

			bool isEmpty() const {
				return groups.isEmpty() && wires.changes.isEmpty();
			}
		};

		static NumerotationContext elementRule(ElementStyle style,
											   const QString &prefix);
		static NumerotationContext wireRule(WireStyle style);
		static QString elementTitle(const QString &prefix);
		static QString wireTitle();

		static Plan plan(QETProject *project, const Options &options);
		static bool apply(QETProject *project, const Plan &plan);
};

#endif // NUMBERALL_H
