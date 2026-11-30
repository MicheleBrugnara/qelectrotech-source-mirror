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
	m_new_button->setToolTip(tr("Place a new symbol on the current folio"));
	m_new_button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_new_button->setPopupMode(QToolButton::MenuButtonPopup);
		//The button searches the collections; its arrow lists the
		//symbols used last
	connect(m_new_button, &QToolButton::clicked, this, [this]() {
		searchLibrary(QString(), [this](const ElementsLocation &location) {
			newComponent(location);
		});
	});
	auto *new_menu = new QMenu(m_new_button);
	m_new_button->setMenu(new_menu);
	connect(new_menu, &QMenu::aboutToShow, this, [this, new_menu]() {
		new_menu->clear();
		fillSymbolMenu(new_menu, [this](const ElementsLocation &location) {
			newComponent(location);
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
	layout->addLayout(top);

	m_tree = new QTreeWidget(content);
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

		//What to keep across the reload
	QSet<QUuid> expanded;
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_tree->topLevelItem(i);
		const Element *element = elementOf(item);
		if (element && item->isExpanded())
			expanded.insert(element->uuid());
	}
	QPointer<Element> current_element = elementOf(m_tree->currentItem());
	QPointer<Terminal> current_terminal = terminalOf(m_tree->currentItem());
	const int scroll = m_tree->verticalScrollBar()->value();

	m_tree->clear();
	m_library_item = nullptr;
	m_rows.clear();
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
	for (Element *element : std::as_const(elements)) {
		auto *element_item = new QTreeWidgetItem(m_tree);
		element_item->setText(NameColumn, ConnectionTable::elementText(element));
		element_item->setText(SymbolColumn, element->name());
		if (Diagram *diagram = element->diagram()) {
			element_item->setText(FolioColumn, QString::number(diagram->folioIndex() + 1));
			element_item->setToolTip(FolioColumn, diagram->title());
		}
		QFont bold = element_item->font(NameColumn);
		bold.setBold(true);
		element_item->setFont(NameColumn, bold);
		m_rows.insert(element_item, {element, nullptr});
		if (element == current_element && !current_terminal)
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

			m_rows.insert(pin_item, {element, terminal});
			if (terminal == current_terminal)
				current = pin_item;
		}
		element_item->setExpanded(expanded.contains(element->uuid()));
	}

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
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_tree->topLevelItem(i);
		if (text.isEmpty()) {
			item->setHidden(false);
			for (int j = 0; j < item->childCount(); ++j)
				item->child(j)->setHidden(false);
			continue;
		}
		const bool whole = matches(item);
		bool any = whole;
		for (int j = 0; j < item->childCount(); ++j) {
			const bool child = whole || matches(item->child(j));
			item->child(j)->setHidden(!child);
			any = any || child;
		}
		item->setHidden(!any);
		if (any && !whole)
			item->setExpanded(true);
	}
	updateLibraryItem();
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
		tr("Not in the project. Search \"%1\" in the collections and place it...").arg(text));
	m_library_item->setHidden(false);
}

QTreeWidgetItem *ConnectionTableDockWidget::itemOf(const Element *element) const
{
	for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it)
		if (it.value().element.data() == element && !it.value().terminal)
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
	if (item && item == m_library_item) {
		searchLibrary(m_search->text().trimmed(), [this](const ElementsLocation &location) {
			newComponent(location);
		});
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
	if (!item)
		return;
	QPointer<Element> element = elementOf(item);
	QPointer<Terminal> terminal = terminalOf(item);
	if (!element)
		return;

	QMenu menu(this);
	if (terminal) {
		QMenu *symbols = menu.addMenu(QET::Icons::Add, tr("New symbol connected here"));
		fillSymbolMenu(symbols, [this, terminal](const ElementsLocation &location) {
			if (QTreeWidgetItem *row = itemOf(terminal.data()))
				newSymbolAt(row, location);
		});
		QAction *wire = menu.addAction(QET::Icons::Conductor, tr("Connect to..."));
		connect(wire, &QAction::triggered, this, [this, terminal]() {
			if (terminal) connectTo(terminal);
		});
			//Its name, or the name read from the drawing, to start from
		const QString proposed =
				ConnectionTable::pinNames(element).value(terminal.data());
		QAction *name = menu.addAction(QET::Icons::EditRename, tr("Rename terminal..."));
		connect(name, &QAction::triggered, this, [this, terminal, proposed]() {
			if (terminal) rename(terminal, proposed);
		});
		menu.addSeparator();
	}
	QAction *show = menu.addAction(tr("Show on the folio"));
	connect(show, &QAction::triggered, this, [this, element, terminal]() {
		showOnFolio(element, terminal);
	});
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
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
	@brief ConnectionTableDockWidget::newComponent
	Place @p location on the folio shown, following the mouse as when it
	is taken from the collection
*/
void ConnectionTableDockWidget::newComponent(const ElementsLocation &location)
{
	QETDiagramEditor *editor = QETApp::diagramEditorAncestorOf(this);
	ProjectView *project_view = editor ? editor->currentProjectView() : nullptr;
	DiagramView *view = project_view ? project_view->currentDiagram() : nullptr;
	if (!view || !view->diagram()) {
		tell(tr("Open a folio to place the component on."));
		return;
	}
	if (view->startElementPlacement(location, view->defaultPlacementPos()))
		remember(location);
}

/**
	@brief ConnectionTableDockWidget::connectTo
	Ask which terminal of the same folio to wire @p terminal to, and wire it
*/
void ConnectionTableDockWidget::connectTo(Terminal *terminal)
{
	Diagram *diagram = terminal ? terminal->diagram() : nullptr;
	if (!diagram)
		return;

	QList<QPair<QString, QPointer<Terminal>>> choices;
	for (Element *element : diagram->elements()) {
		if (!ConnectionTable::isListed(element))
			continue;
		const QHash<Terminal *, QString> pins = ConnectionTable::pinNames(element);
		for (Terminal *other : element->terminals()) {
			if (other == terminal || other->isLinkedTo(terminal))
				continue;
			QString text = ConnectionTable::pinText(other, pins.value(other));
			if (!other->conductors().isEmpty())
				text = tr("%1 (wired)").arg(text);
			choices.append({text, other});
		}
	}
	if (choices.isEmpty()) {
		tell(tr("There is no other terminal on this folio."));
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

	const QString from = ConnectionTable::pinText(
				terminal, ConnectionTable::pinNames(terminal->parentElement()).value(terminal));
	bool ok = false;
	const QString chosen = QInputDialog::getItem(
				this, tr("Connect to"),
				tr("Wire %1 to this terminal of folio %2:")
					.arg(from).arg(diagram->folioIndex() + 1),
				texts, 0, false, &ok);
	if (!ok)
		return;
	const int index = texts.indexOf(chosen);
	QPointer<Terminal> keep = terminal;
	Terminal *other = index < 0 ? nullptr : choices.at(index).second.data();
	if (!keep || !other)
		return;
	QString error;
	if (!ConnectionTable::connect(keep, other, &error))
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
