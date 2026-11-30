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
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QShortcut>
#include "configdialog.h"
#include "settingssearch.h"
#include "ui/configpage/configpages.h"
#include "qetapp.h"
#include "qet.h"

#include "machine_info.h"

/**
	Constructeur
	@param parent QWidget parent
*/
ConfigDialog::ConfigDialog(QWidget *parent) : QDialog(parent) {
	//ScrollArea for low screens
	QScrollArea *scroll = new QScrollArea(this);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

	// liste des pages
	pages_list = new QListWidget();
	pages_list -> setViewMode(QListView::IconMode);
	if(MachineInfo::instance()->i_max_screen_height() <= 1080){
		pages_list -> setIconSize(QSize(64, 64));
	} else {
		pages_list -> setIconSize(QSize(128, 128));
	}
	pages_list -> setMovement(QListView::Static);
	pages_list -> setMinimumWidth(168);
	pages_list -> setMaximumWidth(168);
	pages_list -> setSpacing(16);
	pages_list -> setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	// search, above the list of pages
	m_search = new QLineEdit();
	m_search -> setPlaceholderText(tr("Search settings"));
	m_search -> setToolTip(tr("Type a word of a setting to show only the "
							  "pages holding it. Enter goes to the next "
							  "setting found."));
	m_search -> setClearButtonEnabled(true);
	m_search -> setMaximumWidth(168);
	m_search_result = new QLabel();
	m_search_result -> setWordWrap(true);
	m_search_result -> setMaximumWidth(168);
	m_search_result -> hide();

	// pages
	pages_widget = new QStackedWidget();
	// boutons
	buttons = new QDialogButtonBox(
				QDialogButtonBox::Ok
				|QDialogButtonBox::Cancel);


	QWidget *viewport = new QWidget(this);
	scroll->setWidget(viewport);
	scroll->setWidgetResizable(true);

	// layouts
	QHBoxLayout *hlayout1 = new QHBoxLayout(viewport);
	QVBoxLayout *left_layout = new QVBoxLayout();
	left_layout -> addWidget(m_search);
	left_layout -> addWidget(m_search_result);
	left_layout -> addWidget(pages_list);
	// add needed widgets to layout "hlayout1"
	hlayout1 -> addLayout(left_layout);
	hlayout1 -> addWidget(pages_widget);

	//add hlayout1 to widget
	viewport->setLayout(hlayout1);

	// Add a layout for QDialog
	QVBoxLayout *dialog_layout = new QVBoxLayout(this);
	dialog_layout -> addWidget(scroll); // add scroll to the QDialog's layout
	dialog_layout -> addWidget(buttons);
	setLayout(dialog_layout);

	// connexion signaux / slots
	connect(buttons, &QDialogButtonBox::accepted, this, &ConfigDialog::applyConf);
	connect(buttons, &QDialogButtonBox::rejected, this, &ConfigDialog::reject);
	connect(pages_list, &QListWidget::currentRowChanged, pages_widget, &QStackedWidget::setCurrentIndex);
	connect(pages_list, &QListWidget::currentRowChanged, this, &ConfigDialog::showFound);
	connect(m_search, &QLineEdit::textChanged, this, &ConfigDialog::search);
	connect(m_search, &QLineEdit::returnPressed, this, &ConfigDialog::nextFound);
	connect(this, &QDialog::finished, this, &ConfigDialog::clearHighlight);
	auto *find = new QShortcut(QKeySequence::Find, this);
	connect(find, &QShortcut::activated, this, [this]() {
		m_search -> setFocus();
		m_search -> selectAll();
	});

	// set maximum a bit smaller than available size = (screen-size - Task-Bar):
	setMaximumSize((int)(0.94 * MachineInfo::instance()->i_max_available_width()),
				   (int)(0.94 * MachineInfo::instance()->i_max_available_height()));
	resize(std::min(1400,maximumWidth()),
		   std::min(1000,maximumHeight()));

#ifdef Q_OS_MACOS
	if (parent) {
		setWindowFlags(Qt::Sheet);
	}
#endif

	QET::trackDialogGeometry(this);
}

/// Destructeur
ConfigDialog::~ConfigDialog()
{
}

/**
	Construit la liste des pages sur la gauche
*/
void ConfigDialog::buildPagesList()
{
	pages_list -> clear();
	foreach(ConfigPage *page, pages) {
		addPageToList(page);
	}
}

/**
	Add the \a page ConfigPage to this configuration dialog.
*/
void ConfigDialog::addPageToList(ConfigPage *page) {
	QListWidgetItem *new_button = new QListWidgetItem(pages_list);
	new_button -> setIcon(page -> icon());
	new_button -> setText(page -> title());
	new_button -> setTextAlignment(Qt::AlignHCenter);
	new_button -> setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
}

/**
	Applique la configuration de toutes les pages
*/
void ConfigDialog::applyConf()
{
	clearHighlight();
	foreach(ConfigPage *page, pages) {
		page -> applyConf();
	}
	accept();
}

/**
	Ajoute une page au dialogue de configuration
*/
void ConfigDialog::addPage(ConfigPage *page) {
	if (!page || pages.contains(page)) return;
	pages << page;
	pages_widget -> addWidget(page);
	addPageToList(page);
}

/**
	@brief ConfigDialog::setCurrentPage
	Set the current index to index
	@param index
*/
void ConfigDialog::setCurrentPage(const int index) {
	pages_list->setCurrentRow(index);
}

/**
	@brief ConfigDialog::search
	Show only the pages holding a setting matching @a text, and the first
	setting found. All pages are shown again when @a text is empty.
*/
void ConfigDialog::search(const QString &text)
{
	m_found_index = -1;
	int first = -1;
	int total = 0;
	for (int row = 0 ; row < pages.size() ; ++row)
	{
		bool shown = true;
		if (!text.trimmed().isEmpty()) {
			const int count =
				static_cast<int>(SettingsSearch::find(pages.at(row), text).size());
			total += count;
			shown = count
					|| SettingsSearch::matches(pages.at(row)->title(), text);
		}
		pages_list -> item(row) -> setHidden(!shown);
		if (shown && first < 0) {
			first = row;
		}
	}

	if (text.trimmed().isEmpty()) {
		m_search_result -> hide();
	} else {
		m_search_result -> setText(
			first < 0 ? tr("No setting found.")
					  : tr("%n settings found.", "", total));
		m_search_result -> show();
	}

	const int current = pages_list -> currentRow();
	if (first >= 0 && (current < 0 || pages_list -> item(current) -> isHidden())) {
		pages_list -> setCurrentRow(first);
	} else {
		showFound();
	}
}

/**
	@brief ConfigDialog::showFound
	Highlight the settings of the current page matching the search, and
	bring the first one in view.
*/
void ConfigDialog::showFound()
{
	clearHighlight();
	m_found_index = -1;
	const int row = pages_list -> currentRow();
	if (row < 0 || row >= pages.size()) {
		return;
	}
	const auto found = SettingsSearch::find(pages.at(row), m_search -> text());
	for (QWidget *widget : found) {
		m_found << widget;
		SettingsSearch::highlight(widget, true);
	}
	if (!m_found.isEmpty()) {
		m_found_index = 0;
		SettingsSearch::reveal(m_found.first());
	}
}

/**
	@brief ConfigDialog::nextFound
	Bring the next setting found in view, on this page then on the next
	pages shown, back to the first one after the last.
*/
void ConfigDialog::nextFound()
{
	if (m_search -> text().trimmed().isEmpty()) {
		return;
	}
	if (m_found_index >= 0 && m_found_index + 1 < m_found.size()) {
		++m_found_index;
		SettingsSearch::reveal(m_found.at(m_found_index));
		return;
	}
	const int count = pages_list -> count();
	const int current = pages_list -> currentRow();
	for (int step = 1 ; step <= count ; ++step)
	{
		const int row = (current + step) % count;
		if (pages_list -> item(row) -> isHidden()
			|| SettingsSearch::find(pages.at(row), m_search -> text()).isEmpty()) {
			continue;
		}
		if (row == current) {
			showFound();
		} else {
			pages_list -> setCurrentRow(row);
		}
		return;
	}
}

/**
	@brief ConfigDialog::clearHighlight
	Give the settings found their own look back.
*/
void ConfigDialog::clearHighlight()
{
	for (const QPointer<QWidget> &widget : std::as_const(m_found)) {
		SettingsSearch::highlight(widget, false);
	}
	m_found.clear();
}
