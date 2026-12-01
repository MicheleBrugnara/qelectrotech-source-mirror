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
#ifndef CONNECTIONTABLEDOCKWIDGET_H
#define CONNECTIONTABLEDOCKWIDGET_H

#include "../connectiontable/logicalmodel.h"

#include <QDockWidget>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QUuid>

#include <functional>

class Diagram;
class Element;
class ElementsLocation;
class QETProject;
class QLineEdit;
class QMenu;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class Terminal;

/**
	@brief The ConnectionTableDockWidget class
	The Components and connections panel: every symbol of the project
	with its terminals, what each terminal is wired to and by which wire.
	The project is built from it as well as read: a symbol is added
	wired to a terminal (New symbol connected here), two terminals are
	wired together (Connect to), an unnamed terminal is named. Clicking
	a row shows the symbol on its folio; selecting a symbol on a folio
	selects its row.
*/
class ConnectionTableDockWidget : public QDockWidget
{
	Q_OBJECT

	public:
		enum Column {
			NameColumn = 0,
			SymbolColumn,
			ConnectedColumn,
			WireColumn,
			FolioColumn,
			ColumnCount
		};

		explicit ConnectionTableDockWidget(QWidget *parent = nullptr);
		~ConnectionTableDockWidget() override;

		void setProject(QETProject *project);
		QETProject *project() const;

		QTreeWidget *tree() const {return m_tree;}
		QTreeWidgetItem *itemOf(const Element *element) const;
		QTreeWidgetItem *itemOf(const Terminal *terminal) const;
		Element *elementOf(const QTreeWidgetItem *item) const;
		Terminal *terminalOf(const QTreeWidgetItem *item) const;
		QTreeWidgetItem *itemOf(const QUuid &device,
								const QString &pin = QString()) const;
		LogicalModel::End endOf(const QTreeWidgetItem *item) const;

		Element *newSymbolAt(QTreeWidgetItem *item, const ElementsLocation &location);

	public slots:
		void reload();
		void scheduleReload();

	protected:
		void showEvent(QShowEvent *event) override;

	private:
			/// A row: a component or a terminal of it. A component not
			/// drawn has no element; @p device is the component of the
			/// logical model, else the symbol's uuid; @p pin the terminal
		struct Row
		{
			QPointer<Element> element;
			QPointer<Terminal> terminal;
			QUuid device;
			QString pin;
		};

		void connectProject();
		void disconnectProject();
		void applyFilter();
		void showOnFolio(Element *element, Terminal *terminal = nullptr);
		void onItemClicked(QTreeWidgetItem *item);
		void onContextMenu(const QPoint &pos);
		void onFolioSelectionChanged();
		void fillSymbolMenu(QMenu *menu,
							const std::function<void(const ElementsLocation &)> &use);
		void remember(const ElementsLocation &location);
		void searchLibrary(const QString &query,
						   const std::function<void(const ElementsLocation &)> &use);
		void updateLibraryItem();
		QString askLabel(const ElementsLocation &location);
		QUuid newDevice(const ElementsLocation &location,
						const LogicalModel::End &connect_to = LogicalModel::End());
		void newDevices(const QList<ElementsLocation> &locations);
		void duplicateDevice(const QUuid &device);
		void addContact(const QUuid &coil, bool closed);
		void linkToCoil(const QUuid &contact, const QUuid &coil);
		void connectToWire(const LogicalModel::End &end);
		bool onTwoFolios(const LogicalModel::Connection &connection) const;
		void drawAcross(const QList<LogicalModel::Connection> &connections);
		bool placeDevice(const QUuid &device, bool new_folio);
		void renameDevice(const QUuid &device);
		void editPins(const QUuid &device);
		void connectToPotential(const LogicalModel::End &end);
		QStringList sectionPaths() const;
		QString askSection(const QString &title, const QString &proposed);
		void fillSectionMenu(QMenu *menu, QTreeWidgetItem *item);
		void dropOn(QTreeWidgetItem *dragged, QTreeWidgetItem *target);
		Diagram *currentFolio() const;
		void connectTo(const LogicalModel::End &end);
		void rename(Terminal *terminal, const QString &proposed);
		void tell(const QString &text);

	private:
		QPointer<QETProject> m_project;
		QLineEdit *m_search = nullptr;
		QToolButton *m_new_button = nullptr;
		QToolButton *m_this_folio = nullptr;
		QTreeWidget *m_tree = nullptr;
		QTimer *m_reload_timer = nullptr;
		QHash<QTreeWidgetItem *, Row> m_rows;
			/// The rows of sections and groups, by key ("section:Panel")
		QHash<QTreeWidgetItem *, QString> m_groups;
			/// The keys of the sections and groups closed
		QSet<QString> m_collapsed;
			/// The rows under a potential: the terminal each stands for
		QHash<QTreeWidgetItem *, LogicalModel::End> m_members;
			/// "Search in the collections", when nothing matches
		QTreeWidgetItem *m_library_item = nullptr;
		QList<QMetaObject::Connection> m_connections;
		QList<QMetaObject::Connection> m_folio_connections;
		QPointer<Element> m_shown;
		bool m_dirty = false;
		bool m_syncing = false;
};

#endif // CONNECTIONTABLEDOCKWIDGET_H
