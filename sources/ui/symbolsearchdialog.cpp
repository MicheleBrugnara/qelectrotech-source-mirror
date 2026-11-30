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
#include "symbolsearchdialog.h"

#include "../connectiontable/symbolindex.h"
#include "../qetapp.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
		/// The symbols of the collections, read once a run
	const QList<SymbolIndex::Entry> &entries()
	{
		static QList<SymbolIndex::Entry> list;
		static bool read = false;
		if (!read) {
			QApplication::setOverrideCursor(Qt::WaitCursor);
			list = SymbolIndex::scan(
				{{QStringLiteral("common://"), QETApp::commonElementsDir()},
				 {QStringLiteral("company://"), QETApp::companyElementsDir()},
				 {QStringLiteral("custom://"), QETApp::customElementsDir()}},
				QETApp::langFromSetting());
			QApplication::restoreOverrideCursor();
			read = true;
		}
		return list;
	}

	constexpr int PathRole = Qt::UserRole + 1;
	const QString LastQueryKey = QStringLiteral("connectiontable/last_search");
}

SymbolSearchDialog::SymbolSearchDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Search a symbol"));
	resize(640, 480);

	auto *layout = new QVBoxLayout(this);
	m_query = new QLineEdit(this);
	m_query->setObjectName(QStringLiteral("m_query"));
	m_query->setPlaceholderText(tr("Name or article code, e.g. 1214C, 6ES7 214, relay"));
	m_query->setClearButtonEnabled(true);
	layout->addWidget(m_query);

	m_results = new QTreeWidget(this);
	m_results->setObjectName(QStringLiteral("m_results"));
	m_results->setHeaderLabels({tr("Symbol"), tr("Folder"), tr("Terminals")});
	m_results->setRootIsDecorated(false);
	m_results->setSelectionMode(QAbstractItemView::SingleSelection);
	m_results->setUniformRowHeights(true);
	m_results->setAlternatingRowColors(true);
	m_results->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	layout->addWidget(m_results, 1);

	m_count = new QLabel(this);
	layout->addWidget(m_count);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	layout->addWidget(buttons);
	QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
	ok->setEnabled(false);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_results, &QTreeWidget::itemSelectionChanged, this, [this, ok]() {
		ok->setEnabled(!m_results->selectedItems().isEmpty());
	});
	connect(m_results, &QTreeWidget::itemActivated, this, [this]() { accept(); });

	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(150);
	connect(m_timer, &QTimer::timeout, this, &SymbolSearchDialog::search);
	connect(m_query, &QLineEdit::textChanged, m_timer, qOverload<>(&QTimer::start));
		//Enter takes the first result; the arrows go down the list
	connect(m_query, &QLineEdit::returnPressed, this, [this]() {
		search();
		if (m_results->currentItem())
			accept();
	});
}

/**
	Search @p query; the last search made when it is empty, selected so
	that typing replaces it
*/
void SymbolSearchDialog::setQuery(const QString &query)
{
	m_query->setText(query.isEmpty() ? lastQuery() : query);
	m_query->selectAll();
	search();
}

QString SymbolSearchDialog::lastQuery()
{
	return QSettings().value(LastQueryKey).toString();
}

void SymbolSearchDialog::keepQuery(const QString &query)
{
	if (!query.trimmed().isEmpty())
		QSettings().setValue(LastQueryKey, query.trimmed());
}

/**
	@return the symbols selected, in the order of the list
*/
QList<ElementsLocation> SymbolSearchDialog::locations() const
{
	QList<ElementsLocation> list;
	for (int i = 0; i < m_results->topLevelItemCount(); ++i) {
		const QTreeWidgetItem *item = m_results->topLevelItem(i);
		if (item->isSelected())
			list << ElementsLocation(item->data(0, PathRole).toString());
	}
	return list;
}

/**
	@return the symbol chosen, or a null location
*/
ElementsLocation SymbolSearchDialog::location() const
{
	const QTreeWidgetItem *item = m_results->currentItem();
	if (!item)
		return ElementsLocation();
	return ElementsLocation(item->data(0, PathRole).toString());
}

void SymbolSearchDialog::search()
{
	m_timer->stop();
	m_results->clear();
	const QString query = m_query->text().trimmed();
	if (query.isEmpty()) {
		m_count->setText(tr("Type a name or an article code."));
		return;
	}
	const QList<SymbolIndex::Entry> found = SymbolIndex::search(entries(), query);
	for (const SymbolIndex::Entry &entry : found) {
		auto *item = new QTreeWidgetItem(m_results, {entry.name, entry.folder});
		item->setData(0, PathRole, entry.path);
		item->setToolTip(0, entry.path);
		if (entry.terminals >= 0)
			item->setText(2, QString::number(entry.terminals));
		if (!entry.isWirable()) {
			const QColor faded = palette().color(QPalette::Disabled, QPalette::Text);
			for (int column = 0; column < 3; ++column)
				item->setForeground(column, faded);
			item->setToolTip(2, tr("Few terminals: a drawing of the device, "
								   "not a symbol to connect."));
		}
	}
	m_count->setText(found.isEmpty() ? tr("No symbol found.")
									 : tr("%n symbol(s) found.", nullptr, int(found.size())));
	if (m_results->topLevelItemCount())
		m_results->setCurrentItem(m_results->topLevelItem(0));
}

/**
	@brief SymbolSearchDialog::choose
	@return the symbol chosen in a search starting from @p query, or a
	null location when the search is given up
*/
ElementsLocation SymbolSearchDialog::choose(QWidget *parent, const QString &query)
{
	SymbolSearchDialog dialog(parent);
	dialog.setQuery(query);
	if (dialog.exec() != QDialog::Accepted)
		return ElementsLocation();
	keepQuery(dialog.m_query->text());
	return dialog.location();
}

/**
	@brief SymbolSearchDialog::chooseMany
	@return the symbols chosen, several with Ctrl or Shift, in a search
	starting from @p query; none when the search is given up
*/
QList<ElementsLocation> SymbolSearchDialog::chooseMany(QWidget *parent, const QString &query)
{
	SymbolSearchDialog dialog(parent);
	dialog.m_results->setSelectionMode(QAbstractItemView::ExtendedSelection);
	dialog.m_count->setToolTip(tr("Ctrl or Shift and click to choose several."));
	dialog.setQuery(query);
	if (dialog.exec() != QDialog::Accepted)
		return {};
	keepQuery(dialog.m_query->text());
	return dialog.locations();
}
