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
#include "numberall.h"

#include "assignvariables.h"
#include "autonumschemecommand.h"
#include "elementautonumschemecommand.h"
#include <diagram.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/element.h>
#include <qetinformation.h>
#include <qetproject.h>

#include <QHash>
#include <QMap>
#include <QSet>
#include <QUndoStack>

/**
	@brief NumberAll::elementRule
	@return the element numbering giving @p style, its labels starting
	with @p prefix
*/
NumerotationContext NumberAll::elementRule(ElementStyle style,
										   const QString &prefix)
{
	NumerotationContext rule;
	if (!prefix.isEmpty()) {
		rule.addValue(QStringLiteral("string"), prefix);
	}
	switch (style) {
		case ElementStyle::PrefixNumber:
			rule.addValue(QStringLiteral("unit"), 1, 1, 1);
			break;
		case ElementStyle::PrefixFolioNumber:
			rule.addValue(QStringLiteral("idfolio"), QString());
			rule.addValue(QStringLiteral("string"), QStringLiteral("."));
			rule.addValue(QStringLiteral("unitfolio"), 1, 1, 1);
			break;
		case ElementStyle::PrefixFolioColumn:
			rule.addValue(QStringLiteral("idfolio"), QString());
			rule.addValue(QStringLiteral("string"), QStringLiteral("."));
			rule.addValue(QStringLiteral("elementcolumn"), QString());
			break;
	}
	return rule;
}

/**
	@brief NumberAll::wireRule
	@return the conductor numbering giving @p style
*/
NumerotationContext NumberAll::wireRule(WireStyle style)
{
	NumerotationContext rule;
	if (style == WireStyle::FolioNumber) {
		rule.addValue(QStringLiteral("idfolio"), QString());
		rule.addValue(QStringLiteral("string"), QStringLiteral("."));
		rule.addValue(QStringLiteral("unitfolio"), 1, 1, 1);
	} else {
		rule.addValue(QStringLiteral("unit"), 1, 1, 1);
	}
	return rule;
}

/**
	@brief NumberAll::elementTitle
	@return the name of the element numbering of the labels starting with
	@p prefix
*/
QString NumberAll::elementTitle(const QString &prefix)
{
	return tr("Quick %1", "name of the element numbering of a prefix, "
						  "e.g. Quick -K").arg(prefix);
}

/**
	@brief NumberAll::wireTitle
	@return the name of the conductor numbering of the wires
*/
QString NumberAll::wireTitle()
{
	return tr("Quick wires", "name of the conductor numbering");
}

/**
	@brief NumberAll::plan
	@return what numbering @p project with @p options would do, nothing
	changed yet
*/
NumberAll::Plan NumberAll::plan(QETProject *project, const Options &options)
{
	Plan plan;
	if (!project || project->isReadOnly()) {
		return plan;
	}
	const QList<Diagram *> folios = project->diagrams();

	if (options.elements)
	{
			//The elements to number, by the text their labels start with;
			//the labels of the others are not given again
		QMap<QString, QVector<Element *>> by_prefix;
		QSet<QString> reserved;
		for (Diagram *folio : folios)
		{
			const auto elements = folio->elements();
			for (Element *el : elements)
			{
				if (!el->takesSchemeNumber()) {
					continue;
				}
				const QString label = el->actualLabel();
				if (el->elementData().m_type == ElementData::Terminal
						&& !options.terminals) {
					if (!label.isEmpty()) reserved.insert(label);
					continue;
				}
				if (el->isFreezeLabel() && !options.frozen) {
					++plan.frozen;
					if (!label.isEmpty()) reserved.insert(label);
					continue;
				}
				QString prefix = el->getPrefix().trimmed();
				if (prefix.isEmpty()) {
					++plan.noPrefix;
					if (!label.isEmpty()) reserved.insert(label);
					continue;
				}
				if (options.dash && !prefix.startsWith(QLatin1Char('-'))) {
					prefix.prepend(QLatin1Char('-'));
				}
				by_prefix[prefix] << el;
			}
		}

		QHash<QString, int> uses;
		for (const QString &label : std::as_const(reserved)) {
			uses[label] = 1;
		}
		for (auto it = by_prefix.constBegin() ; it != by_prefix.constEnd() ; ++it)
		{
			ElementGroup group;
			group.title = elementTitle(it.key());
				//A numbering of the same name in other letter cases is
				//the same numbering
			const QString existing = project->elementAutoNumNameClash(group.title);
			if (!existing.isEmpty()) {
				group.title = existing;
			}
			group.create = !project->elementAutoNum().contains(group.title);
			group.id = group.create ? QUuid::createUuid()
									: project->elementAutoNumId(group.title);
			group.before = group.create ? NumerotationContext()
										: project->elementAutoNum(group.title);
			group.rule = elementRule(options.element_style, it.key());
			group.changes = ElementAutoNumSchemeCommand::renumberChanges(
						group.title, group.rule, it.value(),
						autonum::numerotationContextToFormula(group.rule),
						&group.after, true, group.id, reserved);
			for (const auto &change : std::as_const(group.changes)) {
				const QString label = change.new_infos
						.value(QETInformation::ELMT_LABEL).toString();
				if (label != change.element->actualLabel()) {
					++plan.elementChanges;
				}
				if (!label.isEmpty() && ++uses[label] == 2) {
					plan.duplicates << label;
				}
			}
			plan.groups << group;
		}
	}

	if (options.wires)
	{
		plan.wireTitle = wireTitle();
		plan.createWireScheme = !project->conductorAutoNum().contains(plan.wireTitle);
		plan.wireRule = wireRule(options.wire_style);
		plan.wires = RenumberConductorsCommand::plan(
						 project, plan.wireTitle, folios, plan.wireRule);
		QSet<QString> changed;
		for (const auto &change : std::as_const(plan.wires.changes)) {
			if (change.old_properties.text != change.new_properties.text) {
				changed.insert(change.new_properties.text);
			}
		}
		plan.wireChanges = static_cast<int>(changed.size());
	}

	return plan;
}

/**
	@brief NumberAll::apply
	Do what @p plan says to @p project as one undo step: make or redefine
	the numberings, then give the elements and the wires their numbers.
	@return false if there was nothing to do
*/
bool NumberAll::apply(QETProject *project, const Plan &plan)
{
	if (!project || project->isReadOnly() || plan.isEmpty()) {
		return false;
	}
	QUndoStack *stack = project->undoStack();
	stack->beginMacro(tr("Number the whole project"));

	QVector<RenumberElementsCommand::ElementChange> changes;
	QHash<QString, NumerotationContext> old_ctx;
	QHash<QString, NumerotationContext> new_ctx;
	for (const ElementGroup &group : plan.groups)
	{
		if (group.create) {
			if (auto *cmd = ElementAutoNumSchemeCommand::create(
						project, group.title, group.rule, group.id, false)) {
				stack->push(cmd);
			}
		}
		changes += group.changes;
		old_ctx.insert(group.title, group.create ? group.rule : group.before);
		new_ctx.insert(group.title, group.after);
	}
	if (!changes.isEmpty()) {
		stack->push(new RenumberElementsCommand(
						project, changes, old_ctx, new_ctx,
						tr("Number the elements")));
	}

	if (!plan.wires.changes.isEmpty())
	{
		if (plan.createWireScheme) {
			if (auto *cmd = AutoNumSchemeCommand::create(
						project, AutoNumSchemeCommand::Kind::Conductor,
						plan.wireTitle, plan.wireRule, true)) {
				stack->push(cmd);
			}
		}
		stack->push(new RenumberConductorsCommand(
						project, plan.wireTitle, plan.wires,
						tr("Number the wires")));
	}

	stack->endMacro();
	return true;
}
