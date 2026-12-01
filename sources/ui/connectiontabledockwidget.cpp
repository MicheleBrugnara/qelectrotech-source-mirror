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
#include "connectiontabledockwidget.h"

#include "../ElementsCollection/elementslocation.h"
#include "../connectiontable/connectiontable.h"
#include "../diagram.h"
#include "../diagramevent/diagrameventaddelement.h"
#include "../diagramview.h"
#include "../elementdialog.h"
#include "symbolsearchdialog.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../qeticons.h"
#include "../qetmessagebox.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../projectview.h"
#include "../qetproject.h"

#include <QAction>
#include <QCollator>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>

namespace {
	const QString RecentKey = QStringLiteral("connectiontable/recent_symbols");
	constexpr int MaxRecent = 10;
	const QString ThisFolioKey = QStringLiteral("connectiontable/this_folio_only");

	QStringList recentPaths()
	{
		return QSettings().value(RecentKey).toStringList();
	}

	ElementsLocation locationOf(const QString &path, QETProject *project)
	{
			//A project location only with its project: given a project,
			//any path is read as one of the project (ElementsLocation::setPath)
		return path.startsWith(QStringLiteral("embed://"))
				? ElementsLocation(path, project)
				: ElementsLocation(path);
	}
}

namespace {
		/// The tree of the panel: a row dropped is handed to @p dropped
		/// rather than moved, the table being made again from the project
	class DropTree : public QTreeWidget
	{
		public:
			using QTreeWidget::QTreeWidget;
			std::function<void(QTreeWidgetItem *, QTreeWidgetItem *)> dropped;

		protected:
			void dropEvent(QDropEvent *event) override
			{
				QTreeWidgetItem *dragged = currentItem();
				QTreeWidgetItem *target = itemAt(event->position().toPoint());
				event->setDropAction(Qt::IgnoreAction);
				event->accept();
				if (dropped && dragged != target)
					dropped(dragged, target);
			}
	};
}

ConnectionTableDockWidget::ConnectionTableDockWidget(QWidget *parent) :
	QDockWidget(parent)
{
	setObjectName(QStringLiteral("connection_table_dock"));
	setWindowTitle(tr("Components and connections"));

	auto *content = new QWidget(this);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(2, 2, 2, 2);

	auto *top = new QHBoxLayout();
	m_new_button = new QToolButton(content);
	m_new_button->setObjectName(QStringLiteral("m_new_button"));
	m_new_button->setIcon(QET::Icons::Add);
	m_new_button->setText(tr("New component"));
	m_new_button->setToolTip(tr("Add a component to the project, to place on a folio later"));
	m_new_button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_new_button->setPopupMode(QToolButton::MenuButtonPopup);
		//The button searches the collections; its arrow lists the
		//symbols used last
	connect(m_new_button, &QToolButton::clicked, this, [this]() {
		newDevices(SymbolSearchDialog::chooseMany(this));
	});
	auto *new_menu = new QMenu(m_new_button);
	m_new_button->setMenu(new_menu);
	connect(new_menu, &QMenu::aboutToShow, this, [this, new_menu]() {
		new_menu->clear();
		fillSymbolMenu(new_menu, [this](const ElementsLocation &location) {
			newDevice(location);
		});
	});
	top->addWidget(m_new_button);

	m_search = new QLineEdit(content);
	m_search->setObjectName(QStringLiteral("m_search"));
	m_search->setPlaceholderText(tr("Search a component, a terminal or a wire"));
	m_search->setClearButtonEnabled(true);
	connect(m_search, &QLineEdit::textChanged, this, &ConnectionTableDockWidget::applyFilter);
		//Nothing of the project matches: Enter looks in the collections
	connect(m_search, &QLineEdit::returnPressed, this, [this]() {
		if (m_library_item && !m_library_item->isHidden())
			onItemClicked(m_library_item);
	});
	top->addWidget(m_search, 1);

	m_this_folio = new QToolButton(content);
	m_this_folio->setObjectName(QStringLiteral("m_this_folio"));
	m_this_folio->setText(tr("This folio"));
	m_this_folio->setToolTip(tr("Show only the components drawn on the folio shown"));
	m_this_folio->setCheckable(true);
	m_this_folio->setChecked(QSettings().value(ThisFolioKey, false).toBool());
	connect(m_this_folio, &QToolButton::toggled, this, [this](bool on) {
		QSettings().setValue(ThisFolioKey, on);
		applyFilter();
	});
	top->addWidget(m_this_folio);
	layout->addLayout(top);

	auto *tree = new DropTree(content);
	tree->dropped = [this](QTreeWidgetItem *dragged, QTreeWidgetItem *target) {
		dropOn(dragged, target);
	};
	tree->setDragEnabled(true);
	tree->setAcceptDrops(true);
	tree->setDropIndicatorShown(true);
	tree->setDragDropMode(QAbstractItemView::InternalMove);
	m_tree = tree;
	m_tree->setObjectName(QStringLiteral("m_tree"));
	m_tree->setColumnCount(ColumnCount);
	m_tree->setHeaderLabels({tr("Component / terminal"), tr("Symbol"),
							 tr("Connected to"), tr("Wire"), tr("Folio")});
	m_tree->setUniformRowHeights(true);
	m_tree->setAlternatingRowColors(true);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->header()->setSectionResizeMode(QHeaderView::Interactive);
	m_tree->header()->setStretchLastSection(false);
	connect(m_tree, &QTreeWidget::itemClicked, this,
			[this](QTreeWidgetItem *item, int) { onItemClicked(item); });
	connect(m_tree, &QTreeWidget::customContextMenuRequested,
			this, &ConnectionTableDockWidget::onContextMenu);
	layout->addWidget(m_tree, 1);

	setWidget(content);

	m_reload_timer = new QTimer(this);
	m_reload_timer->setSingleShot(true);
	m_reload_timer->setInterval(300);
	connect(m_reload_timer, &QTimer::timeout, this, &ConnectionTableDockWidget::reload);
}

ConnectionTableDockWidget::~ConnectionTableDockWidget()
{
	disconnectProject();
}

/**
	@brief ConnectionTableDockWidget::setProject
	Show the project @p project; nullptr empties the table
*/
void ConnectionTableDockWidget::setProject(QETProject *project)
{
	if (project == m_project && !m_dirty && m_tree->topLevelItemCount())
		return;
	if (project != m_project) {
		disconnectProject();
		m_project = project;
		connectProject();
	}
	reload();
}

QETProject *ConnectionTableDockWidget::project() const
{
	return m_project.data();
}

void ConnectionTableDockWidget::connectProject()
{
	if (!m_project)
		return;
	m_connections << connect(m_project.data(), &QETProject::diagramAdded,
							 this, &ConnectionTableDockWidget::scheduleReload);
	m_connections << connect(m_project.data(), &QETProject::diagramRemoved,
							 this, &ConnectionTableDockWidget::scheduleReload);
	m_connections << connect(m_project.data(), &QETProject::projectDiagramsOrderChanged,
							 this, &ConnectionTableDockWidget::scheduleReload);
	m_connections << connect(m_project.data(), &QETProject::logicalModelChanged,
							 this, &ConnectionTableDockWidget::scheduleReload);
		//The folio shown, for This folio
	if (QETDiagramEditor *editor = QETApp::diagramEditorAncestorOf(this)) {
		ProjectView *view = editor->currentProjectView();
		if (view && view->project() == m_project.data())
			m_connections << connect(view, &ProjectView::diagramActivated,
									 this, &ConnectionTableDockWidget::applyFilter);
	}
	if (QUndoStack *stack = m_project->undoStack())
		m_connections << connect(stack, &QUndoStack::indexChanged,
								 this, &ConnectionTableDockWidget::scheduleReload);
}

void ConnectionTableDockWidget::disconnectProject()
{
	for (const auto &connection : std::as_const(m_connections))
		disconnect(connection);
	m_connections.clear();
	for (const auto &connection : std::as_const(m_folio_connections))
		disconnect(connection);
	m_folio_connections.clear();
}

/**
	@brief ConnectionTableDockWidget::scheduleReload
	Read the project again a moment after it changed, once for a run of
	changes; later, when the panel is shown, while it is hidden
*/
void ConnectionTableDockWidget::scheduleReload()
{
	if (isVisible())
		m_reload_timer->start();
	else
		m_dirty = true;
}

void ConnectionTableDockWidget::showEvent(QShowEvent *event)
{
	QDockWidget::showEvent(event);
	if (m_dirty)
		reload();
}

/**
	@brief ConnectionTableDockWidget::reload
	Fill the table from the project: one row for each symbol with
	terminals, in folio order then by name, and under it one row for each
	of its terminals. What was opened and the row chosen stay as they were.
*/
void ConnectionTableDockWidget::reload()
{
	m_dirty = false;
	m_reload_timer->stop();

		//What to keep across the reload: the components opened, the
		//sections and groups closed
	QSet<QUuid> expanded;
	std::function<void(QTreeWidgetItem *)> look = [&](QTreeWidgetItem *item) {
		const auto row = m_rows.constFind(item);
		if (row != m_rows.constEnd() && row.value().pin.isEmpty() && item->isExpanded())
			expanded.insert(row.value().device);
		const auto group = m_groups.constFind(item);
		if (group != m_groups.constEnd()) {
			if (item->isExpanded())
				m_collapsed.remove(group.value());
			else
				m_collapsed.insert(group.value());
		}
		for (int i = 0; i < item->childCount(); ++i)
			look(item->child(i));
	};
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
		look(m_tree->topLevelItem(i));
	const Row current_row = m_rows.value(m_tree->currentItem());
	const int scroll = m_tree->verticalScrollBar()->value();

	m_tree->clear();
	m_library_item = nullptr;
	m_rows.clear();
	m_groups.clear();
	m_members.clear();
	for (const auto &connection : std::as_const(m_folio_connections))
		disconnect(connection);
	m_folio_connections.clear();
	if (!m_project)
		return;

	QList<Element *> elements;
	for (Diagram *diagram : m_project->diagrams()) {
		if (!diagram)
			continue;
		m_folio_connections << connect(diagram, &QGraphicsScene::selectionChanged,
									   this, &ConnectionTableDockWidget::onFolioSelectionChanged);
		for (Element *element : diagram->elements()) {
			if (ConnectionTable::isListed(element))
				elements.append(element);
		}
	}

	QCollator collator;
	collator.setNumericMode(true);
	collator.setCaseSensitivity(Qt::CaseInsensitive);
	std::stable_sort(elements.begin(), elements.end(),
					 [&collator](const Element *a, const Element *b) {
		const int folio_a = a->diagram() ? a->diagram()->folioIndex() : 0;
		const int folio_b = b->diagram() ? b->diagram()->folioIndex() : 0;
		if (folio_a != folio_b)
			return folio_a < folio_b;
		return collator.compare(ConnectionTable::elementText(a),
								ConnectionTable::elementText(b)) < 0;
	});

	const LogicalModel &model = m_project->logicalModel();
	QHash<QUuid, Element *> drawn;
	for (Element *element : std::as_const(elements))
		drawn.insert(element->uuid(), element);
	auto labelOf = [&model, &drawn](const QUuid &device) {
		const int potential = model.indexOfPotential(device);
		if (potential >= 0)
			return model.potentials.at(potential).name;
		const int index = model.indexOf(device);
		if (index >= 0)
			return model.devices.at(index).label;
		return ConnectionTable::elementText(drawn.value(device));
	};
	auto endText = [&labelOf](const LogicalModel::End &end) {
		const QString label = labelOf(end.device);
		if (end.pin.isEmpty())
			return label;
		return QStringLiteral("%1:%2").arg(
					label.isEmpty() ? QStringLiteral("?") : label, end.pin);
	};
	auto toDraw = [this, &model, &endText](const LogicalModel::End &end) {
		QStringList list;
		for (const auto &connection : model.connectionsOf(end)) {
			const LogicalModel::End other = connection.other(end);
				//A potential is not a wire to draw
			if (model.indexOfPotential(other.device) >= 0) {
				list << endText(other);
				continue;
			}
			Terminal *there = ConnectionTable::terminalOf(m_project, other);
			if (there && there->diagram())
				list << tr("%1 (folio %2, to draw with folio arrows)")
						.arg(endText(other))
						.arg(there->diagram()->folioIndex() + 1);
			else
				list << tr("%1 (to draw)").arg(endText(other));
		}
		return list;
	};

	QHash<Element *, QHash<Terminal *, QString>> names;
	QHash<Element *, QList<Terminal *>> guessed;
	auto namesOf = [&names, &guessed](Element *element) {
		if (!names.contains(element)) {
			QList<Terminal *> guesses;
			names.insert(element, ConnectionTable::pinNames(element, &guesses));
			guessed.insert(element, guesses);
		}
		return names.value(element);
	};

	const QColor faded = palette().color(QPalette::Disabled, QPalette::Text);
	QTreeWidgetItem *current = nullptr;
	auto isCurrent = [&current_row](const Row &row) {
		return !current_row.device.isNull() && row.device == current_row.device
				&& row.pin == current_row.pin;
	};

	auto newItem = [this](QTreeWidgetItem *parent) {
		return parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
	};
	auto newGroup = [this, &newItem](QTreeWidgetItem *parent, const QString &text,
									 const QString &key) {
		QTreeWidgetItem *group = newItem(parent);
		group->setText(NameColumn, text);
		group->setIcon(NameColumn, QET::Icons::Folder);
		QFont font = group->font(NameColumn);
		font.setBold(true);
		group->setFont(NameColumn, font);
		group->setFirstColumnSpanned(true);
		m_groups.insert(group, key);
		return group;
	};
	auto openGroups = [this]() {
		for (auto it = m_groups.constBegin(); it != m_groups.constEnd(); ++it)
			it.key()->setExpanded(!m_collapsed.contains(it.value()));
	};
	const bool grouped = !model.isEmpty();

		//The potentials, in a group of their own
	QTreeWidgetItem *potentials = model.potentials.isEmpty()
			? nullptr
			: newGroup(nullptr, tr("Potentials"), QStringLiteral("group:potentials"));

		//The sections, sorted, each in the one holding it
	QHash<QString, QTreeWidgetItem *> sections;
	QStringList paths = model.sections;
	for (const auto &device : model.devices)
		if (!device.section.isEmpty() && !paths.contains(device.section))
			paths << device.section;
	std::sort(paths.begin(), paths.end(), [&collator](const QString &a, const QString &b) {
		return collator.compare(a, b) < 0;
	});
	std::function<QTreeWidgetItem *(const QString &)> sectionItem =
			[&](const QString &path) -> QTreeWidgetItem * {
		if (path.isEmpty())
			return nullptr;
		if (QTreeWidgetItem *known = sections.value(path))
			return known;
		const int slash = path.lastIndexOf(QLatin1Char('/'));
		QTreeWidgetItem *parent = slash < 0 ? nullptr : sectionItem(path.left(slash));
		QTreeWidgetItem *item = newGroup(parent, path.mid(slash + 1),
										 QStringLiteral("section:") + path);
		sections.insert(path, item);
		return item;
	};
	for (const QString &path : std::as_const(paths))
		sectionItem(path);

	for (const LogicalModel::Potential &potential : model.potentials) {
		auto *potential_item = newItem(potentials);
		potential_item->setText(NameColumn, potential.name);
		potential_item->setText(SymbolColumn, tr("Potential"));
		potential_item->setIcon(NameColumn, QET::Icons::Conductor);
		QFont font = potential_item->font(NameColumn);
		font.setBold(true);
		potential_item->setFont(NameColumn, font);
		const Row potential_row{nullptr, nullptr, potential.uuid, QString()};
		m_rows.insert(potential_item, potential_row);
		if (isCurrent(potential_row))
			current = potential_item;
		const LogicalModel::End end{potential.uuid, QString()};
		QList<QPair<QString, LogicalModel::End>> members;
		for (const auto &connection : model.connectionsOf(end))
			members.append({endText(connection.other(end)), connection.other(end)});
		std::stable_sort(members.begin(), members.end(),
						 [&collator](const auto &a, const auto &b) {
			return collator.compare(a.first, b.first) < 0;
		});
		potential_item->setText(ConnectedColumn, tr("%n terminal(s)", nullptr, int(members.size())));
		for (const auto &member : std::as_const(members)) {
				//Not a row of its own: its terminal has one
			auto *member_item = new QTreeWidgetItem(potential_item);
			member_item->setText(NameColumn, member.first);
			m_members.insert(member_item, member.second);
			if (!ConnectionTable::terminalOf(m_project, member.second)) {
				member_item->setText(FolioColumn, tr("to place"));
				member_item->setForeground(FolioColumn, faded);
			}
		}
		potential_item->setExpanded(expanded.contains(potential.uuid));
	}

	for (const LogicalModel::Device &device : model.devices) {
		if (drawn.contains(device.placed))
			continue;
		auto *device_item = newItem(sectionItem(device.section));
		device_item->setText(NameColumn, device.label);
		device_item->setText(SymbolColumn, device.name);
		device_item->setText(FolioColumn, tr("to place"));
		device_item->setForeground(FolioColumn, faded);
		device_item->setToolTip(FolioColumn,
			tr("In the project, not drawn yet. Right-click to place it on a folio."));
		QFont font = device_item->font(NameColumn);
		font.setBold(true);
		font.setItalic(true);
		device_item->setFont(NameColumn, font);
		const Row device_row{nullptr, nullptr, device.uuid, QString()};
		m_rows.insert(device_item, device_row);
		if (isCurrent(device_row))
			current = device_item;

		QStringList pins = device.pins;
		std::stable_sort(pins.begin(), pins.end(), [&collator](const QString &a, const QString &b) {
			return collator.compare(a, b) < 0;
		});
		for (const QString &pin : std::as_const(pins)) {
			auto *pin_item = new QTreeWidgetItem(device_item);
			pin_item->setText(NameColumn, pin);
			QStringList others;
			for (const auto &connection : model.connectionsOf({device.uuid, pin}))
				others << endText(connection.other({device.uuid, pin}));
			if (others.isEmpty()) {
				pin_item->setText(ConnectedColumn, tr("free"));
				pin_item->setForeground(ConnectedColumn, faded);
			} else {
				pin_item->setText(ConnectedColumn, others.join(QStringLiteral(", ")));
			}
			const Row pin_row{nullptr, nullptr, device.uuid, pin};
			m_rows.insert(pin_item, pin_row);
			if (isCurrent(pin_row))
				current = pin_item;
		}
		if (pins.isEmpty()) {
				//A drawing of the device rather than a symbol to connect
			auto *hint = new QTreeWidgetItem(device_item);
			hint->setText(NameColumn, tr("No terminal: right-click the component, "
										 "Edit terminals..., or choose another symbol"));
			hint->setForeground(NameColumn, faded);
			hint->setFirstColumnSpanned(true);
			device_item->setExpanded(true);
		} else {
			device_item->setExpanded(expanded.contains(device.uuid));
		}
	}

		//The symbols drawn without being added to the project first
	QTreeWidgetItem *others_item = nullptr;
	auto others = [&]() {
		if (!others_item)
			others_item = newGroup(nullptr, tr("Other symbols on the folios"),
								   QStringLiteral("group:others"));
		return others_item;
	};

	for (Element *element : std::as_const(elements)) {
		const int logical = model.indexOfPlaced(element->uuid());
		const QUuid device = logical >= 0 ? model.devices.at(logical).uuid : element->uuid();
		auto *element_item = newItem(
					logical >= 0 ? sectionItem(model.devices.at(logical).section)
								 : grouped ? others() : nullptr);
		element_item->setText(NameColumn, ConnectionTable::elementText(element));
		element_item->setText(SymbolColumn, element->name());
		if (Diagram *diagram = element->diagram()) {
			element_item->setText(FolioColumn, QString::number(diagram->folioIndex() + 1));
			element_item->setToolTip(FolioColumn, diagram->title());
		}
		QFont bold = element_item->font(NameColumn);
		bold.setBold(true);
		element_item->setFont(NameColumn, bold);
		const Row element_row{element, nullptr, device, QString()};
		m_rows.insert(element_item, element_row);
		if (isCurrent(element_row))
			current = element_item;

		const QHash<Terminal *, QString> pins = namesOf(element);
		const QList<Terminal *> guesses = guessed.value(element);
			//By name, as I0.0, I0.1... I1.0; the unnamed ones last
		QList<Terminal *> terminals = element->terminals();
		std::stable_sort(terminals.begin(), terminals.end(),
						 [&collator, &pins](Terminal *a, Terminal *b) {
			const QString name_a = pins.value(a);
			const QString name_b = pins.value(b);
			if (name_a.isEmpty() != name_b.isEmpty())
				return name_b.isEmpty();
			return collator.compare(name_a, name_b) < 0;
		});
		for (Terminal *terminal : std::as_const(terminals)) {
			auto *pin_item = new QTreeWidgetItem(element_item);
			const QString name = pins.value(terminal);
			if (name.isEmpty()) {
				pin_item->setText(NameColumn, tr("(no name)"));
				pin_item->setForeground(NameColumn, faded);
				pin_item->setToolTip(NameColumn,
					tr("This terminal has no name. Rename it to find it in the table."));
			} else {
				pin_item->setText(NameColumn, name);
				if (guesses.contains(terminal)) {
					QFont italic = pin_item->font(NameColumn);
					italic.setItalic(true);
					pin_item->setFont(NameColumn, italic);
					pin_item->setToolTip(NameColumn,
						tr("Name read from the drawing of the symbol. "
						   "Rename the terminal to keep it."));
				}
			}

			QStringList others;
			for (Terminal *other : ConnectionTable::wiredTo(terminal))
				others << ConnectionTable::pinText(
							  other, namesOf(other->parentElement()).value(other));
			if (!name.isEmpty())
				others << toDraw({device, name});
			if (others.isEmpty()) {
				pin_item->setText(ConnectedColumn, tr("free"));
				pin_item->setForeground(ConnectedColumn, faded);
			} else {
				pin_item->setText(ConnectedColumn, others.join(QStringLiteral(", ")));
			}

			QStringList wires;
			for (Conductor *conductor : terminal->conductors()) {
				const QString number = conductor->properties().text;
				if (!number.isEmpty() && !wires.contains(number))
					wires << number;
			}
			pin_item->setText(WireColumn, wires.join(QStringLiteral(", ")));

			const Row pin_row{element, terminal, device, name};
			m_rows.insert(pin_item, pin_row);
			if (isCurrent(pin_row))
				current = pin_item;
		}
			//Terminals written by hand that the symbol has not
		if (logical >= 0) {
			const QStringList drawn_names = pins.values();
			for (const QString &pin : model.devices.at(logical).pins) {
				if (drawn_names.contains(pin))
					continue;
				auto *pin_item = new QTreeWidgetItem(element_item);
				pin_item->setText(NameColumn, pin);
				pin_item->setForeground(NameColumn, faded);
				pin_item->setToolTip(NameColumn,
					tr("Not on the symbol: kept in the project, not drawn."));
				QStringList others;
				for (const auto &connection : model.connectionsOf({device, pin}))
					others << endText(connection.other({device, pin}));
				if (others.isEmpty()) {
					pin_item->setText(ConnectedColumn, tr("free"));
					pin_item->setForeground(ConnectedColumn, faded);
				} else {
					pin_item->setText(ConnectedColumn, others.join(QStringLiteral(", ")));
				}
				const Row pin_row{element, nullptr, device, pin};
				m_rows.insert(pin_item, pin_row);
				if (isCurrent(pin_row))
					current = pin_item;
			}
		}
		element_item->setExpanded(expanded.contains(device));
	}

		//The contacts of a coil under it, drawn or to place
	QHash<QUuid, QTreeWidgetItem *> components;
	for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it)
		if (it.value().pin.isEmpty() && model.indexOfPotential(it.value().device) < 0)
			components.insert(it.value().device, it.key());
	QHash<QTreeWidgetItem *, int> contacts;
	for (auto it = components.constBegin(); it != components.constEnd(); ++it) {
		QTreeWidgetItem *coil = components.value(
					ConnectionTable::coilOf(m_project, it.key()));
		QTreeWidgetItem *contact = it.value();
		if (!coil || coil == contact)
			continue;
		if (QTreeWidgetItem *parent = contact->parent())
			parent->removeChild(contact);
		else
			m_tree->takeTopLevelItem(m_tree->indexOfTopLevelItem(contact));
		coil->addChild(contact);
		contact->setToolTip(NameColumn, tr("Contact of %1, linked to it once both "
										   "are drawn").arg(coil->text(NameColumn)));
		contacts[coil] += 1;
	}
	for (auto it = contacts.constBegin(); it != contacts.constEnd(); ++it)
		it.key()->setText(ConnectedColumn, tr("%n contact(s)", nullptr, it.value()));

	openGroups();
	for (int column = 0; column < ColumnCount; ++column)
		m_tree->resizeColumnToContents(column);
	applyFilter();
	if (current)
		m_tree->setCurrentItem(current);
	m_tree->verticalScrollBar()->setValue(scroll);
}

/**
	@brief ConnectionTableDockWidget::applyFilter
	Show only the symbols whose row, or a row of one of their terminals,
	holds the searched text
*/
void ConnectionTableDockWidget::applyFilter()
{
	const QString text = m_search->text().trimmed();
	auto matches = [&text](const QTreeWidgetItem *item) {
		for (int column = 0; column < ColumnCount; ++column)
			if (item->text(column).contains(text, Qt::CaseInsensitive))
				return true;
		return false;
	};
		//This folio: only the symbols drawn on the folio shown, and the
		//terminals of potentials there
	Diagram *folio = m_this_folio && m_this_folio->isChecked() ? currentFolio() : nullptr;
	auto allowed = [this, folio](QTreeWidgetItem *item) {
		if (!folio)
			return true;
		const auto row = m_rows.constFind(item);
		if (row != m_rows.constEnd())
			return row.value().element && row.value().element->diagram() == folio;
		const auto member = m_members.constFind(item);
		if (member != m_members.constEnd()) {
			Terminal *terminal = ConnectionTable::terminalOf(m_project, member.value());
			return terminal && terminal->diagram() == folio;
		}
		return false;
	};
		//A row shown with all under it when it matches, else when a row
		//under it does, opened to show it
	std::function<bool(QTreeWidgetItem *, bool)> filter =
			[&](QTreeWidgetItem *item, bool shown) {
		const bool whole = shown || (allowed(item) && (text.isEmpty() || matches(item)));
		bool any = whole;
		for (int j = 0; j < item->childCount(); ++j)
			any = filter(item->child(j), whole) || any;
		item->setHidden(!any);
		if (any && !whole && !text.isEmpty())
			item->setExpanded(true);
		return any;
	};
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_tree->topLevelItem(i);
		if (item != m_library_item)
			filter(item, false);
	}
	updateLibraryItem();
}

/**
	@return the folio shown in the editor, when it is of the project
*/
Diagram *ConnectionTableDockWidget::currentFolio() const
{
	QETDiagramEditor *editor = QETApp::diagramEditorAncestorOf(
				const_cast<ConnectionTableDockWidget *>(this));
	ProjectView *view = editor ? editor->currentProjectView() : nullptr;
	DiagramView *shown = view ? view->currentDiagram() : nullptr;
	Diagram *diagram = shown ? shown->diagram() : nullptr;
	return diagram && diagram->project() == m_project.data() ? diagram : nullptr;
}

/**
	@brief ConnectionTableDockWidget::updateLibraryItem
	When the search finds nothing in the project, a last row offers to
	look for it in the collections, to place it
*/
void ConnectionTableDockWidget::updateLibraryItem()
{
	const QString text = m_search->text().trimmed();
	bool any = false;
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_tree->topLevelItem(i);
		if (item != m_library_item && !item->isHidden())
			any = true;
	}
	const bool wanted = !text.isEmpty() && !any;
	if (!wanted) {
		if (m_library_item)
			m_library_item->setHidden(true);
		return;
	}
	if (!m_library_item) {
		m_library_item = new QTreeWidgetItem(m_tree);
		m_library_item->setIcon(NameColumn, QET::Icons::Add);
		m_library_item->setFirstColumnSpanned(true);
	}
	m_library_item->setText(NameColumn,
		tr("Not in the project. Search \"%1\" in the collections and add it...").arg(text));
	m_library_item->setHidden(false);
}

QTreeWidgetItem *ConnectionTableDockWidget::itemOf(const Element *element) const
{
	for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it)
		if (it.value().element.data() == element && !it.value().terminal
			&& it.value().pin.isEmpty())
			return it.key();
	return nullptr;
}

QTreeWidgetItem *ConnectionTableDockWidget::itemOf(const Terminal *terminal) const
{
	for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it)
		if (terminal && it.value().terminal.data() == terminal)
			return it.key();
	return nullptr;
}

/**
	@return the row of the component @p device, or of its terminal @p pin
*/
QTreeWidgetItem *ConnectionTableDockWidget::itemOf(const QUuid &device,
												   const QString &pin) const
{
	for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it)
		if (!device.isNull() && it.value().device == device && it.value().pin == pin)
			return it.key();
	return nullptr;
}

LogicalModel::End ConnectionTableDockWidget::endOf(const QTreeWidgetItem *item) const
{
	const auto it = m_rows.constFind(const_cast<QTreeWidgetItem *>(item));
	if (it == m_rows.constEnd())
		return LogicalModel::End();
	return LogicalModel::End{it.value().device, it.value().pin};
}

Element *ConnectionTableDockWidget::elementOf(const QTreeWidgetItem *item) const
{
	const auto it = m_rows.constFind(const_cast<QTreeWidgetItem *>(item));
	return it == m_rows.constEnd() ? nullptr : it.value().element.data();
}

Terminal *ConnectionTableDockWidget::terminalOf(const QTreeWidgetItem *item) const
{
	const auto it = m_rows.constFind(const_cast<QTreeWidgetItem *>(item));
	return it == m_rows.constEnd() ? nullptr : it.value().terminal.data();
}

void ConnectionTableDockWidget::onItemClicked(QTreeWidgetItem *item)
{
		//A terminal on a potential: shown where it is drawn
	if (m_members.contains(item)) {
		if (Terminal *terminal = ConnectionTable::terminalOf(m_project, m_members.value(item)))
			showOnFolio(terminal->parentElement(), terminal);
		return;
	}
	if (item && item == m_library_item) {
		newDevices(SymbolSearchDialog::chooseMany(this, m_search->text().trimmed()));
		return;
	}
	showOnFolio(elementOf(item), terminalOf(item));
}

/**
	@brief ConnectionTableDockWidget::showOnFolio
	Show the folio of @p element with it selected, and the wires of
	@p terminal with it, in the middle of the view
*/
void ConnectionTableDockWidget::showOnFolio(Element *element, Terminal *terminal)
{
	Diagram *diagram = element ? element->diagram() : nullptr;
	if (!diagram)
		return;
	m_syncing = true;
	diagram->showMe();
	diagram->clearSelection();
	element->setSelected(true);
	if (terminal) {
		for (Conductor *conductor : terminal->conductors())
			conductor->setSelected(true);
	}
	m_syncing = false;

	const QPointF center = terminal ? terminal->dockConductor()
									: element->sceneBoundingRect().center();
	if (!diagram->views().isEmpty()) {
		QGraphicsView *view = diagram->views().first();
		QMetaObject::invokeMethod(view, [view, center]() {
			view->centerOn(center);
		}, Qt::QueuedConnection);
	}
}

/**
	@brief ConnectionTableDockWidget::onFolioSelectionChanged
	A symbol selected on a folio selects its row
*/
void ConnectionTableDockWidget::onFolioSelectionChanged()
{
	if (m_syncing)
		return;
	auto *diagram = qobject_cast<Diagram *>(sender());
	if (!diagram)
		return;
	for (QGraphicsItem *item : diagram->selectedItems()) {
		auto *element = qgraphicsitem_cast<Element *>(item);
		if (!element)
			element = dynamic_cast<Element *>(item);
		if (QTreeWidgetItem *row = itemOf(element)) {
			m_tree->setCurrentItem(row);
			m_tree->scrollToItem(row);
			return;
		}
	}
}

void ConnectionTableDockWidget::onContextMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = m_tree->itemAt(pos);
	if (!m_project)
		return;
	if (!item || m_groups.contains(item)) {
		QMenu menu(this);
		fillSectionMenu(&menu, item);
		if (!menu.isEmpty())
			menu.exec(m_tree->viewport()->mapToGlobal(pos));
		return;
	}
	QPointer<Element> element = elementOf(item);
	QPointer<Terminal> terminal = terminalOf(item);
	const LogicalModel::End end = endOf(item);
	if (end.device.isNull())
		return;

	QMenu menu(this);
	if (!end.pin.isEmpty()) {
		QMenu *components = menu.addMenu(QET::Icons::Add,
										 tr("New component connected here"));
		fillSymbolMenu(components, [this, end](const ElementsLocation &location) {
			newDevice(location, end);
		});
		QAction *wire = menu.addAction(QET::Icons::Conductor, tr("Connect to..."));
		connect(wire, &QAction::triggered, this, [this, end]() {
			connectTo(end);
		});
		QAction *supply = menu.addAction(tr("Connect to potential..."));
		connect(supply, &QAction::triggered, this, [this, end]() {
			connectToPotential(end);
		});
		QAction *to_wire = menu.addAction(QET::Icons::Conductor, tr("Connect to a wire..."));
		connect(to_wire, &QAction::triggered, this, [this, end]() {
			connectToWire(end);
		});
		const auto connections = m_project->logicalModel().connectionsOf(end);
		if (!connections.isEmpty()) {
			QMenu *undo = menu.addMenu(tr("Disconnect"));
			for (const auto &connection : connections) {
				const LogicalModel::End other = connection.other(end);
				QAction *action = undo->addAction(
							tr("From %1").arg(ConnectionTable::endText(m_project, other)));
				connect(action, &QAction::triggered, this, [this, end, other]() {
					ConnectionTable::disconnectEnds(m_project, end, other);
				});
			}
			QList<LogicalModel::Connection> across;
			for (const auto &connection : connections)
				if (onTwoFolios(connection))
					across << connection;
			if (!across.isEmpty()) {
				QAction *arrows = menu.addAction(QET::Icons::Conductor,
												 tr("Draw with folio arrows"));
				connect(arrows, &QAction::triggered, this, [this, across]() {
					drawAcross(across);
				});
			}
		}
	}
	if (terminal) {
		QMenu *symbols = menu.addMenu(tr("New symbol beside it, wired"));
		fillSymbolMenu(symbols, [this, terminal](const ElementsLocation &location) {
			if (QTreeWidgetItem *row = itemOf(terminal.data()))
				newSymbolAt(row, location);
		});
			//Its name, or the name read from the drawing, to start from
		const QString proposed =
				ConnectionTable::pinNames(element).value(terminal.data());
		QAction *name = menu.addAction(QET::Icons::EditRename, tr("Rename terminal..."));
		connect(name, &QAction::triggered, this, [this, terminal, proposed]() {
			if (terminal) rename(terminal, proposed);
		});
	}
	if (!menu.isEmpty())
		menu.addSeparator();

	const int potential = m_project->logicalModel().indexOfPotential(end.device);
	const bool logical = m_project->logicalModel().indexOf(end.device) >= 0;
	if (potential >= 0) {
		const QUuid uuid = end.device;
		QMenu *draw = menu.addMenu(QET::Icons::Conductor, tr("Draw on the folios"));
		const QList<QPair<QString, ConnectionTable::RailPlace>> places{
			{tr("Rail at the top"), ConnectionTable::RailPlace::Top},
			{tr("Rail at the bottom"), ConnectionTable::RailPlace::Bottom}};
		for (const auto &place : places) {
			QAction *action = draw->addAction(place.first);
			action->setStatusTip(tr("A rail across each folio with several of its terminals, "
									"an arrow on a terminal alone, linked from folio to folio"));
			const ConnectionTable::RailPlace where = place.second;
			connect(action, &QAction::triggered, this, [this, uuid, where]() {
				QString error;
				if (!ConnectionTable::drawPotential(m_project, uuid, &error, where))
					tell(error);
			});
		}
		QAction *label = menu.addAction(QET::Icons::EditRename, tr("Rename potential..."));
		connect(label, &QAction::triggered, this, [this, uuid]() {
			bool ok = false;
			const QString name = QInputDialog::getText(
						this, tr("Rename potential"), tr("Name of the potential:"),
						QLineEdit::Normal, ConnectionTable::deviceLabel(m_project, uuid), &ok);
			if (ok)
				ConnectionTable::renamePotential(m_project, uuid, name);
		});
		QAction *remove = menu.addAction(QET::Icons::EditDelete, tr("Delete potential"));
		connect(remove, &QAction::triggered, this, [this, uuid]() {
			ConnectionTable::removePotential(m_project, uuid);
		});
	} else if (element) {
		if (logical && end.pin.isEmpty()) {
			const QUuid device = end.device;
			QAction *pins = menu.addAction(tr("Edit terminals..."));
			connect(pins, &QAction::triggered, this, [this, device]() {
				editPins(device);
			});
		}
		QAction *show = menu.addAction(tr("Show on the folio"));
		connect(show, &QAction::triggered, this, [this, element, terminal]() {
			showOnFolio(element, terminal);
		});
	} else if (end.pin.isEmpty()) {
		const QUuid device = end.device;
		QAction *here = menu.addAction(tr("Place on the current folio"));
		connect(here, &QAction::triggered, this, [this, device]() {
			placeDevice(device, false);
		});
		QAction *fresh = menu.addAction(QET::Icons::Add, tr("Place on a new folio"));
		connect(fresh, &QAction::triggered, this, [this, device]() {
			placeDevice(device, true);
		});
		menu.addSeparator();
		QAction *pins = menu.addAction(tr("Edit terminals..."));
		connect(pins, &QAction::triggered, this, [this, device]() {
			editPins(device);
		});
			//A contact is added from its coil
		if (ConnectionTable::coilOf(m_project, device).isNull()) {
			QAction *again = menu.addAction(QET::Icons::Add, tr("Add another like this"));
			connect(again, &QAction::triggered, this, [this, device]() {
				duplicateDevice(device);
			});
		}
		QAction *label = menu.addAction(QET::Icons::EditRename, tr("Rename component..."));
		connect(label, &QAction::triggered, this, [this, device]() {
			renameDevice(device);
		});
		QAction *remove = menu.addAction(QET::Icons::EditDelete, tr("Delete component"));
		connect(remove, &QAction::triggered, this, [this, device]() {
			ConnectionTable::removeDevice(m_project, device);
		});
	}
	if (end.pin.isEmpty() && potential < 0
		&& ConnectionTable::isCoil(m_project, end.device)) {
		menu.addSeparator();
		const QUuid coil = end.device;
		QAction *open = menu.addAction(QET::Icons::Add, tr("Add normally open contact"));
		connect(open, &QAction::triggered, this, [this, coil]() {
			addContact(coil, false);
		});
		QAction *closed = menu.addAction(QET::Icons::Add, tr("Add normally closed contact"));
		connect(closed, &QAction::triggered, this, [this, coil]() {
			addContact(coil, true);
		});
	}
	if (end.pin.isEmpty() && potential < 0
		&& ConnectionTable::isContact(m_project, end.device)) {
		menu.addSeparator();
		const QUuid contact = end.device;
		const QUuid current = ConnectionTable::coilOf(m_project, contact);
		QMenu *link = menu.addMenu(QET::Icons::Add, current.isNull()
								   ? tr("Link to a coil") : tr("Link to another coil"));
		QList<QPair<QString, QUuid>> coils;
		for (const QUuid &coil : ConnectionTable::coils(m_project))
			if (coil != current)
				coils.append({ConnectionTable::deviceLabel(m_project, coil), coil});
		QCollator collator;
		collator.setNumericMode(true);
		std::sort(coils.begin(), coils.end(), [&collator](const auto &a, const auto &b) {
			return collator.compare(a.first, b.first) < 0;
		});
		for (const auto &coil : std::as_const(coils)) {
			QAction *action = link->addAction(coil.first);
			const QUuid uuid = coil.second;
			connect(action, &QAction::triggered, this, [this, contact, uuid]() {
				linkToCoil(contact, uuid);
			});
		}
		if (!coils.isEmpty())
			link->addSeparator();
		QAction *fresh = link->addAction(QET::Icons::Add, tr("New coil..."));
		connect(fresh, &QAction::triggered, this, [this, contact]() {
			const ElementsLocation location =
					SymbolSearchDialog::choose(this, tr("coil"));
			if (!location.isElement())
				return;
			const QUuid coil = newDevice(location);
			if (!coil.isNull())
				linkToCoil(contact, coil);
		});
	}
	if (end.pin.isEmpty() && potential < 0) {
		QList<LogicalModel::Connection> across;
		for (const auto &connection : m_project->logicalModel().connections)
			if ((connection.from.device == end.device || connection.to.device == end.device)
				&& onTwoFolios(connection))
				across << connection;
		if (!across.isEmpty()) {
			menu.addSeparator();
			QAction *arrows = menu.addAction(QET::Icons::Conductor,
				tr("Draw its connections to other folios (%n)", nullptr,
				   int(across.size())));
			connect(arrows, &QAction::triggered, this, [this, across]() {
				drawAcross(across);
			});
		}
	}
	if (end.pin.isEmpty() && potential < 0) {
		menu.addSeparator();
		const QUuid device = end.device;
		QMenu *move = menu.addMenu(QET::Icons::Folder, tr("Move to section"));
		const QStringList sections = sectionPaths();
		for (const QString &section : sections) {
			QAction *action = move->addAction(section);
			connect(action, &QAction::triggered, this, [this, device, section]() {
				ConnectionTable::setDeviceSection(m_project, device, section);
			});
		}
		if (!sections.isEmpty())
			move->addSeparator();
		QAction *fresh = move->addAction(QET::Icons::FolderNew, tr("New section..."));
		connect(fresh, &QAction::triggered, this, [this, device]() {
			const QString name = askSection(tr("New section"), QString());
			if (!name.isEmpty())
				ConnectionTable::setDeviceSection(m_project, device, name);
		});
		QAction *none = move->addAction(tr("No section"));
		connect(none, &QAction::triggered, this, [this, device]() {
			ConnectionTable::setDeviceSection(m_project, device, QString());
		});
	}
	if (!menu.isEmpty())
		menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

/**
	@return the sections of the project, sorted
*/
QStringList ConnectionTableDockWidget::sectionPaths() const
{
	QStringList paths;
	if (!m_project)
		return paths;
	paths = m_project->logicalModel().sections;
	for (const auto &device : m_project->logicalModel().devices)
		if (!device.section.isEmpty() && !paths.contains(device.section))
			paths << device.section;
	QCollator collator;
	collator.setNumericMode(true);
	collator.setCaseSensitivity(Qt::CaseInsensitive);
	std::sort(paths.begin(), paths.end(), [&collator](const QString &a, const QString &b) {
		return collator.compare(a, b) < 0;
	});
	return paths;
}

QString ConnectionTableDockWidget::askSection(const QString &title, const QString &proposed)
{
	bool ok = false;
	const QString name = QInputDialog::getText(
				this, title,
				tr("Name of the section; a / puts it in another, as Panel/Supply:"),
				QLineEdit::Normal, proposed, &ok);
	return ok ? ConnectionTable::normalizedSection(name) : QString();
}

/**
	@brief ConnectionTableDockWidget::fillSectionMenu
	The menu of the section or group @p item, or of the empty space when
	nullptr: make a section, in it or apart; rename or delete it
*/
void ConnectionTableDockWidget::fillSectionMenu(QMenu *menu, QTreeWidgetItem *item)
{
	QList<LogicalModel::Connection> across;
	if (m_project)
		for (const auto &connection : m_project->logicalModel().connections)
			if (onTwoFolios(connection))
				across << connection;
	if (!across.isEmpty()) {
		QAction *arrows = menu->addAction(QET::Icons::Conductor,
			tr("Draw all connections between folios (%n)", nullptr, int(across.size())));
		connect(arrows, &QAction::triggered, this, [this, across]() {
			drawAcross(across);
		});
		menu->addSeparator();
	}
	const QString key = m_groups.value(item);
	const QString prefix = QStringLiteral("section:");
	const QString path = key.startsWith(prefix) ? key.mid(prefix.size()) : QString();

	QAction *fresh = menu->addAction(QET::Icons::FolderNew,
		path.isEmpty() ? tr("New section...") : tr("New section in %1...").arg(path));
	connect(fresh, &QAction::triggered, this, [this, path]() {
		const QString name = askSection(tr("New section"), QString());
		if (!name.isEmpty())
			ConnectionTable::addSection(
						m_project, path.isEmpty() ? name : path + QLatin1Char('/') + name);
	});
	if (path.isEmpty())
		return;
	QAction *label = menu->addAction(QET::Icons::FolderEdit, tr("Rename section..."));
	connect(label, &QAction::triggered, this, [this, path]() {
		const QString name = askSection(tr("Rename section"), path);
		if (!name.isEmpty())
			ConnectionTable::renameSection(m_project, path, name);
	});
	QAction *remove = menu->addAction(QET::Icons::FolderDelete, tr("Delete section"));
	remove->setStatusTip(tr("Its components go to the section holding it"));
	connect(remove, &QAction::triggered, this, [this, path]() {
		ConnectionTable::removeSection(m_project, path);
	});
}

/**
	@brief ConnectionTableDockWidget::dropOn
	The row @p dragged dropped on @p target: a component goes to the
	section of the target, or out of any when dropped on empty space
*/
void ConnectionTableDockWidget::dropOn(QTreeWidgetItem *dragged, QTreeWidgetItem *target)
{
	if (!m_project || !dragged)
		return;
	const auto row = m_rows.constFind(dragged);
	if (row == m_rows.constEnd() || !row.value().pin.isEmpty()
		|| m_project->logicalModel().indexOfPotential(row.value().device) >= 0)
		return;
		//The section of the target: itself, or the one holding it
	QString section;
	const QString prefix = QStringLiteral("section:");
	for (QTreeWidgetItem *item = target; item; item = item->parent()) {
		const QString key = m_groups.value(item);
		if (key.startsWith(prefix)) {
			section = key.mid(prefix.size());
			break;
		}
	}
	ConnectionTable::setDeviceSection(m_project, row.value().device, section);
}

/**
	@brief ConnectionTableDockWidget::fillSymbolMenu
	The symbols used last, then the collection to choose another from;
	@p use takes the one chosen
*/
void ConnectionTableDockWidget::fillSymbolMenu(
		QMenu *menu, const std::function<void(const ElementsLocation &)> &use)
{
	for (const QString &path : recentPaths()) {
		const ElementsLocation location = locationOf(path, m_project);
		if (!location.isElement() || !location.exist())
			continue;
		QAction *action = menu->addAction(location.icon(), location.name());
		connect(action, &QAction::triggered, this, [use, location]() {
			use(location);
		});
	}
	if (!menu->isEmpty())
		menu->addSeparator();
	QAction *search = menu->addAction(QET::Icons::Add, tr("Search in the collections..."));
	connect(search, &QAction::triggered, this, [this, use]() {
		searchLibrary(QString(), use);
	});
	QAction *choose = menu->addAction(QET::Icons::DocumentOpen,
									  tr("Choose in the collection..."));
	connect(choose, &QAction::triggered, this, [this, use]() {
		const ElementsLocation location = ElementDialog::getOpenElementLocation(this);
		if (location.isElement() && location.exist())
			use(location);
	});
}

/**
	@brief ConnectionTableDockWidget::remember
	Put @p location first among the symbols used last
*/
void ConnectionTableDockWidget::remember(const ElementsLocation &location)
{
	const QString path = location.collectionPath(true);
	if (path.isEmpty())
		return;
	QStringList paths = recentPaths();
	paths.removeAll(path);
	paths.prepend(path);
	while (paths.size() > MaxRecent)
		paths.removeLast();
	QSettings().setValue(RecentKey, paths);
}

/**
	@brief ConnectionTableDockWidget::newSymbolAt
	Place @p location wired to the terminal of the row @p item, and choose
	the row of the new symbol, opened
	@return the symbol placed, or nullptr
*/
Element *ConnectionTableDockWidget::newSymbolAt(QTreeWidgetItem *item,
												const ElementsLocation &location)
{
	Terminal *terminal = terminalOf(item);
	if (!terminal)
		return nullptr;
	QString error;
	QPointer<Element> placed = ConnectionTable::placeFrom(terminal, location, &error);
	if (!placed) {
		tell(error);
		return nullptr;
	}
	remember(location);
	reload();
	if (QTreeWidgetItem *row = itemOf(placed.data())) {
		row->setExpanded(true);
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
	showOnFolio(placed);
	return placed;
}

/**
	@brief ConnectionTableDockWidget::askLabel
	Ask the label of a new component drawn as @p location, proposing the
	next free one of the label its symbol gives (-K gives -K1, -K2...)
	@return the label, empty when cancelled
*/
QString ConnectionTableDockWidget::askLabel(const ElementsLocation &location)
{
	const QStringList used = ConnectionTable::usedLabels(m_project);
	const QString proposed = LogicalModel::nextLabel(
				ConnectionTable::suggestedLabel(location), used);
	bool ok = false;
	const QString label = QInputDialog::getText(
				this, tr("New component"),
				tr("Label of the new %1:").arg(location.name()),
				QLineEdit::Normal, proposed, &ok).trimmed();
	if (!ok)
		return QString();
	if (label.isEmpty())
		return proposed.isEmpty() ? QStringLiteral("?") : proposed;
	return used.contains(label, Qt::CaseInsensitive)
			? LogicalModel::nextLabel(label, used) : label;
}

/**
	@brief ConnectionTableDockWidget::newDevice
	Add a component drawn as @p location to the project, without drawing
	it, connected by its first terminal to @p connect_to when given; then
	choose its row, opened
*/
QUuid ConnectionTableDockWidget::newDevice(const ElementsLocation &location,
										   const LogicalModel::End &connect_to)
{
		//No project open: start one, as File > New does
	if (!m_project) {
		QETDiagramEditor *editor = QETApp::diagramEditorAncestorOf(this);
		if (editor && editor->newProject()) {
			if (ProjectView *view = editor->currentProjectView())
				setProject(view->project());
		}
	}
	if (!m_project) {
		tell(tr("Open or create a project to add the component to."));
		return QUuid();
	}
	if (!location.isElement())
		return QUuid();
	const QString label = askLabel(location);
	if (label.isEmpty())
		return QUuid();
	QString error;
	const QUuid device = ConnectionTable::addDevice(
				m_project, location, label, connect_to, &error);
	if (device.isNull()) {
		tell(error);
		return device;
	}
	remember(location);
	reload();
	if (QTreeWidgetItem *row = itemOf(device)) {
		row->setExpanded(true);
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
	return device;
}

/**
	@brief ConnectionTableDockWidget::newDevices
	Add the components drawn as @p locations: one asks its label, several
	take the next free label each (-K1, -K2...)
*/
void ConnectionTableDockWidget::newDevices(const QList<ElementsLocation> &locations)
{
	QList<ElementsLocation> wanted;
	for (const ElementsLocation &location : locations)
		if (location.isElement() && location.exist())
			wanted << location;
	if (wanted.size() == 1) {
		newDevice(wanted.first());
		return;
	}
	if (wanted.isEmpty())
		return;
	if (!m_project)
		newDevice(ElementsLocation());	//only starts a project
	if (!m_project)
		return;
	QUuid last;
	for (const ElementsLocation &location : std::as_const(wanted)) {
		const QString label = LogicalModel::nextLabel(
					ConnectionTable::suggestedLabel(location),
					ConnectionTable::usedLabels(m_project));
		QString error;
		const QUuid device = ConnectionTable::addDevice(
					m_project, location, label.isEmpty() ? QStringLiteral("?") : label,
					LogicalModel::End(), &error);
		if (device.isNull()) {
			tell(error);
			break;
		}
		remember(location);
		last = device;
	}
	reload();
	if (QTreeWidgetItem *row = itemOf(last)) {
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
}

/**
	@brief ConnectionTableDockWidget::duplicateDevice
	Add another component like @p device: same symbol and terminals, the
	next free label
*/
void ConnectionTableDockWidget::duplicateDevice(const QUuid &device)
{
	const int index = m_project ? m_project->logicalModel().indexOf(device) : -1;
	if (index < 0)
		return;
	const LogicalModel::Device model = m_project->logicalModel().devices.at(index);
	const ElementsLocation location(model.symbol, m_project);
	const QString label = LogicalModel::nextLabel(model.label,
												  ConnectionTable::usedLabels(m_project));
	QString error;
	const QUuid copy = ConnectionTable::addDevice(m_project, location, label,
												  LogicalModel::End(), &error);
	if (copy.isNull()) {
		tell(error);
		return;
	}
	ConnectionTable::setDevicePins(m_project, copy, model.pins);
	reload();
	if (QTreeWidgetItem *row = itemOf(copy)) {
		row->setExpanded(true);
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
}

/**
	@return whether both ends of @p connection are drawn, on two folios
*/
bool ConnectionTableDockWidget::onTwoFolios(const LogicalModel::Connection &connection) const
{
	if (!m_project)
		return false;
	Terminal *a = ConnectionTable::terminalOf(m_project, connection.from);
	Terminal *b = ConnectionTable::terminalOf(m_project, connection.to);
	return a && b && a->diagram() && b->diagram() && a->diagram() != b->diagram();
}

void ConnectionTableDockWidget::drawAcross(const QList<LogicalModel::Connection> &connections)
{
	QString error;
	if (!ConnectionTable::drawAcross(m_project, connections, &error))
		tell(error);
}

/**
	@brief ConnectionTableDockWidget::linkToCoil
	Make @p contact a contact of @p coil, and show it under the coil
*/
void ConnectionTableDockWidget::linkToCoil(const QUuid &contact, const QUuid &coil)
{
	QString error;
	if (!ConnectionTable::setCoil(m_project, contact, coil, &error)) {
		tell(error);
		return;
	}
	reload();
	if (QTreeWidgetItem *row = itemOf(contact)) {
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
}

/**
	@brief ConnectionTableDockWidget::addContact
	Add a contact, normally open or @p closed, of the coil @p coil, to
	place, and show it under the coil
*/
void ConnectionTableDockWidget::addContact(const QUuid &coil, bool closed)
{
	QString error;
	const QUuid contact = ConnectionTable::addContact(m_project, coil, closed, &error);
	if (contact.isNull()) {
		tell(error);
		return;
	}
	reload();
	if (QTreeWidgetItem *row = itemOf(contact)) {
		m_tree->setCurrentItem(row);
		m_tree->scrollToItem(row);
	}
}

/**
	@brief ConnectionTableDockWidget::placeDevice
	The symbol of the component @p device follows the mouse on the folio
	shown, or on a new folio when @p new_folio; once dropped, its
	connections to symbols of that folio are wired
*/
bool ConnectionTableDockWidget::placeDevice(const QUuid &device, bool new_folio)
{
	QETDiagramEditor *editor = QETApp::diagramEditorAncestorOf(this);
	if (!editor || !m_project)
		return false;
	editor->activateProject(m_project);
	ProjectView *project_view = editor->currentProjectView();
	if (!project_view)
		return false;
	if (new_folio) {
		Diagram *added = m_project->addNewDiagram();
		if (!added)
			return false;
		project_view->showDiagram(added);
	}
	DiagramView *view = project_view->currentDiagram();
	Diagram *folio = view ? view->diagram() : nullptr;
	if (!folio) {
		tell(tr("Open a folio to place the component on."));
		return false;
	}
	const QPointF pos = view->mapToScene(view->viewport()->rect().center());
	DiagramEventAddElement *placing =
			ConnectionTable::beginPlacing(m_project, device, folio, pos);
	if (!placing) {
		tell(tr("The symbol of this component is no longer in the project."));
		return false;
	}
	folio->setEventInterface(placing);
	view->setFocus();
	return true;
}

/**
	@brief ConnectionTableDockWidget::editPins
	Write the terminals of the component @p device, one per line; ranges
	as I0.0-I1.5 or 1-8 are expanded
*/
void ConnectionTableDockWidget::editPins(const QUuid &device)
{
	const int index = m_project ? m_project->logicalModel().indexOf(device) : -1;
	if (index < 0)
		return;
	const LogicalModel::Device &component = m_project->logicalModel().devices.at(index);
	bool ok = false;
	const QString text = QInputDialog::getMultiLineText(
				this, tr("Edit terminals"),
				tr("Terminals of %1, one per line. A range is expanded: "
				   "I0.0-I1.5, Q0.0-Q0.5, X1:1-8.").arg(component.label),
				component.pins.join(QLatin1Char('\n')), &ok);
	if (!ok)
		return;
	if (ConnectionTable::setDevicePins(m_project, device, LogicalModel::expandPins(text))) {
		reload();
		if (QTreeWidgetItem *row = itemOf(device))
			row->setExpanded(true);
	}
}

/**
	@brief ConnectionTableDockWidget::connectToPotential
	Ask which potential to connect @p end to: one of the project, a usual
	one (+24V, 0V, L1...) or a new name
*/
void ConnectionTableDockWidget::connectToPotential(const LogicalModel::End &end)
{
	if (!m_project)
		return;
	QStringList names;
	for (const auto &potential : m_project->logicalModel().potentials)
		names << potential.name;
	const QStringList usual{QStringLiteral("+24V"), QStringLiteral("0V"),
							QStringLiteral("L1"), QStringLiteral("L2"),
							QStringLiteral("L3"), QStringLiteral("N"),
							QStringLiteral("PE")};
	for (const QString &name : usual)
		if (!names.contains(name, Qt::CaseInsensitive))
			names << name;
	bool ok = false;
	const QString chosen = QInputDialog::getItem(
				this, tr("Connect to potential"),
				tr("Connect %1 to the potential (or type a new one):")
					.arg(ConnectionTable::endText(m_project, end)),
				names, 0, true, &ok);
	if (!ok || chosen.trimmed().isEmpty())
		return;
	QString error;
	if (!ConnectionTable::connectToPotential(m_project, end, chosen, &error)) {
		if (!error.isEmpty())
			tell(error);
	} else {
		reload();
	}
}

/**
	@brief ConnectionTableDockWidget::connectToWire
	Ask which wire drawn to connect @p end to, the ones of its folio
	first
*/
void ConnectionTableDockWidget::connectToWire(const LogicalModel::End &end)
{
	if (!m_project)
		return;
	Terminal *mine = ConnectionTable::terminalOf(m_project, end);
	Diagram *here = mine ? mine->diagram() : currentFolio();
	QList<QPointer<Conductor>> wires;
	for (Diagram *diagram : m_project->diagrams())
		for (Conductor *wire : diagram->conductors())
			if (!mine || !mine->conductors().contains(wire))
				wires << wire;
	std::stable_sort(wires.begin(), wires.end(),
					 [here](const QPointer<Conductor> &a, const QPointer<Conductor> &b) {
		return (a->diagram() == here) > (b->diagram() == here);
	});
	if (wires.isEmpty()) {
		tell(tr("No wire is drawn yet."));
		return;
	}
	QStringList names;
	for (const auto &wire : std::as_const(wires)) {
		QString name = ConnectionTable::wireText(m_project, wire);
			//Two wires named alike stay apart
		if (names.contains(name))
			name += QStringLiteral(" [%1]").arg(names.size() + 1);
		names << name;
	}
	bool ok = false;
	const QString chosen = QInputDialog::getItem(
				this, tr("Connect to a wire"),
				tr("Connect %1 to the wire:").arg(ConnectionTable::endText(m_project, end)),
				names, 0, false, &ok);
	const int index = names.indexOf(chosen);
	if (!ok || index < 0 || !wires.at(index))
		return;
	QString error;
	if (!ConnectionTable::connectToWire(m_project, end, wires.at(index), &error))
		tell(error);
	else
		reload();
}

void ConnectionTableDockWidget::renameDevice(const QUuid &device)
{
	const QString was = ConnectionTable::deviceLabel(m_project, device);
	bool ok = false;
	const QString label = QInputDialog::getText(
				this, tr("Rename component"), tr("Label of the component:"),
				QLineEdit::Normal, was, &ok).trimmed();
	if (ok && !label.isEmpty())
		ConnectionTable::relabelDevice(m_project, device, label);
}

/**
	@brief ConnectionTableDockWidget::connectTo
	Ask which terminal of the project to connect @p end to: of a
	component to place or of a symbol drawn. Drawn on the same folio they
	are wired, else connected until they are.
*/
void ConnectionTableDockWidget::connectTo(const LogicalModel::End &end)
{
	if (!m_project)
		return;
	QList<QPair<QString, LogicalModel::End>> choices;
	auto offer = [this, &end, &choices](const LogicalModel::End &other) {
		if (other.pin.isEmpty() || other == end)
			return;
		for (const auto &connection : m_project->logicalModel().connectionsOf(end))
			if (connection.has(other))
				return;
		choices.append({ConnectionTable::endText(m_project, other), other});
	};
	for (const LogicalModel::Device &device : m_project->logicalModel().devices) {
		if (ConnectionTable::drawnAs(m_project, device.uuid))
			continue;
		for (const QString &pin : device.pins)
			offer({device.uuid, pin});
	}
	Terminal *from = ConnectionTable::terminalOf(m_project, end);
	for (Diagram *diagram : m_project->diagrams()) {
		for (Element *element : diagram->elements()) {
			if (!ConnectionTable::isListed(element))
				continue;
			for (Terminal *other : element->terminals()) {
				if (other == from || (from && other->isLinkedTo(from)))
					continue;
				offer(ConnectionTable::endOf(m_project, other));
			}
		}
	}
	if (choices.isEmpty()) {
		tell(tr("There is no other terminal in the project."));
		return;
	}
	QCollator collator;
	collator.setNumericMode(true);
	collator.setCaseSensitivity(Qt::CaseInsensitive);
	std::stable_sort(choices.begin(), choices.end(),
					 [&collator](const auto &a, const auto &b) {
		return collator.compare(a.first, b.first) < 0;
	});
	QStringList texts;
	for (const auto &choice : std::as_const(choices))
		texts << choice.first;

	bool ok = false;
	const QString chosen = QInputDialog::getItem(
				this, tr("Connect to"),
				tr("Connect %1 to:").arg(ConnectionTable::endText(m_project, end)),
				texts, 0, false, &ok);
	const int index = texts.indexOf(chosen);
	if (!ok || index < 0)
		return;
	QString error;
	if (!ConnectionTable::connectEnds(m_project, end, choices.at(index).second, &error))
		tell(error);
	else
		reload();
}

/**
	@brief ConnectionTableDockWidget::rename
	Ask the new name of @p terminal, starting from @p proposed
*/
void ConnectionTableDockWidget::rename(Terminal *terminal, const QString &proposed)
{
	QPointer<Terminal> keep = terminal;
	bool ok = false;
	const QString name = QInputDialog::getText(
				this, tr("Rename terminal"),
				tr("Name of this terminal of %1:")
					.arg(ConnectionTable::elementText(terminal->parentElement())),
				QLineEdit::Normal, proposed, &ok);
	if (ok && keep && ConnectionTable::rename(keep, name))
		reload();
}

void ConnectionTableDockWidget::tell(const QString &text)
{
	QET::QetMessageBox::warning(this, windowTitle(), text);
}

/**
	@brief ConnectionTableDockWidget::searchLibrary
	Search the collections from @p query; @p use takes the symbol chosen
*/
void ConnectionTableDockWidget::searchLibrary(
		const QString &query, const std::function<void(const ElementsLocation &)> &use)
{
	const ElementsLocation location = SymbolSearchDialog::choose(this, query);
	if (location.isElement() && location.exist())
		use(location);
}
