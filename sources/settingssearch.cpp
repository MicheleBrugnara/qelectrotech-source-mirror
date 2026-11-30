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
#include "settingssearch.h"

#include <QAbstractButton>
#include <QGroupBox>
#include <QLabel>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabWidget>
#include <QToolBox>
#include <QVariant>

namespace {
	/// Property keeping a widget's own style sheet while it is highlighted
	const char *const kSavedStyle = "_qet_settings_search_style";

	/**
		@return @a text without its HTML tags and entities
	*/
	QString plain(const QString &text)
	{
		if (!text.contains(QLatin1Char('<'))) {
			return text;
		}
		static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
		QString out = text;
		out.replace(tags, QStringLiteral(" "));
		out.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
		out.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
		out.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
		out.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
		return out;
	}
}

/**
	@brief SettingsSearch::fold
	@return @a text lower-cased, without accents and without the "&" of
	mnemonics, for matching
*/
QString SettingsSearch::fold(const QString &text)
{
	QString out;
	const QString decomposed = text.normalized(QString::NormalizationForm_D);
	out.reserve(decomposed.size());
	for (const QChar c : decomposed) {
		if (c.category() != QChar::Mark_NonSpacing && c != QLatin1Char('&')) {
			out.append(c.toLower());
		}
	}
	return out;
}

/**
	@brief SettingsSearch::matches
	@return true when every word of @a query appears in @a text, case,
	accents and mnemonics aside. An empty query matches nothing.
*/
bool SettingsSearch::matches(const QString &text, const QString &query)
{
	const QStringList words = fold(query).split(QLatin1Char(' '),
												Qt::SkipEmptyParts);
	if (words.isEmpty()) {
		return false;
	}
	const QString folded = fold(plain(text));
	for (const QString &word : words) {
		if (!folded.contains(word)) {
			return false;
		}
	}
	return true;
}

/**
	@brief SettingsSearch::textsOf
	@return the texts @a widget shows the user: its text or title, the
	titles of its tabs or tool box pages, and its tool tip
*/
QStringList SettingsSearch::textsOf(const QWidget *widget)
{
	QStringList texts;
	if (auto label = qobject_cast<const QLabel *>(widget)) {
		texts << label->text();
	} else if (auto button = qobject_cast<const QAbstractButton *>(widget)) {
		texts << button->text();
	} else if (auto group = qobject_cast<const QGroupBox *>(widget)) {
		texts << group->title();
	}
	if (!widget->toolTip().isEmpty()) {
		texts << widget->toolTip();
	}
	texts.removeAll(QString());
	return texts;
}

/**
	@brief SettingsSearch::isShownIn
	@return true when @a widget is shown on @a page, or would be once the
	tab or tool box page holding it is brought to front
*/
bool SettingsSearch::isShownIn(const QWidget *widget, const QWidget *page)
{
	for (const QWidget *w = widget ; w && w != page ; w = w->parentWidget())
	{
			// Hidden on purpose, not only never shown yet. A tab or
			// tool box page not in front is hidden too, yet reveal()
			// brings it to front.
		const QWidget *up = w->parentWidget();
		if (w->isHidden()
			&& w->testAttribute(Qt::WA_WState_ExplicitShowHide)
			&& !qobject_cast<const QStackedWidget *>(up)
			&& !qobject_cast<const QToolBox *>(up)) {
			return false;
		}
	}
	return true;
}

/**
	@brief SettingsSearch::find
	@return the widgets of @a page whose text matches @a query, in the
	order of the page; for a tab or tool box page found by its title, the
	tab page itself
*/
QList<QWidget *> SettingsSearch::find(QWidget *page, const QString &query)
{
	QList<QWidget *> found;
	if (!page || fold(query).trimmed().isEmpty()) {
		return found;
	}
	const auto widgets = page->findChildren<QWidget *>();
	for (QWidget *widget : widgets)
	{
		if (!isShownIn(widget, page)) {
			continue;
		}
		if (auto tabs = qobject_cast<QTabWidget *>(widget)) {
			for (int i = 0 ; i < tabs->count() ; ++i) {
				if (tabs->isTabVisible(i)
					&& matches(tabs->tabText(i), query)
					&& !found.contains(tabs->widget(i))) {
					found << tabs->widget(i);
				}
			}
			continue;
		}
		if (auto box = qobject_cast<QToolBox *>(widget)) {
			for (int i = 0 ; i < box->count() ; ++i) {
				if (matches(box->itemText(i), query)
					&& !found.contains(box->widget(i))) {
					found << box->widget(i);
				}
			}
			continue;
		}
		const QStringList texts = textsOf(widget);
		for (const QString &text : texts) {
			if (matches(text, query)) {
				found << widget;
				break;
			}
		}
	}
	return found;
}

/**
	@brief SettingsSearch::reveal
	Bring @a widget in view: the tabs and tool box pages holding it to
	front, and the scroll areas holding it scrolled to it.
*/
void SettingsSearch::reveal(QWidget *widget)
{
	if (!widget) {
		return;
	}
	for (QWidget *child = widget ; child ; child = child->parentWidget())
	{
		for (QWidget *up = child->parentWidget() ; up ; up = up->parentWidget())
		{
			if (auto tabs = qobject_cast<QTabWidget *>(up)) {
				const int index = tabs->indexOf(child);
				if (index >= 0) {
					tabs->setCurrentIndex(index);
				}
				break;
			}
			if (auto box = qobject_cast<QToolBox *>(up)) {
				const int index = box->indexOf(child);
				if (index >= 0) {
					box->setCurrentIndex(index);
				}
				break;
			}
			if (up->isWindow()) {
				break;
			}
		}
	}
	for (QWidget *up = widget->parentWidget() ; up ; up = up->parentWidget()) {
		if (auto area = qobject_cast<QScrollArea *>(up)) {
			area->ensureWidgetVisible(widget);
		}
	}
}

/**
	@brief SettingsSearch::highlight
	Show @a widget as found, in the colours of selected text, or as it was
	before. Its own style sheet is kept and given back.
*/
void SettingsSearch::highlight(QWidget *widget, bool on)
{
	if (!widget) {
		return;
	}
	const QVariant saved = widget->property(kSavedStyle);
	if (on) {
		QString style;
		if (qobject_cast<QGroupBox *>(widget)) {
				// The title only: the whole box would hide what it holds
			style = QStringLiteral("QGroupBox::title {%1}");
		} else if (qobject_cast<QLabel *>(widget)
				   || qobject_cast<QAbstractButton *>(widget)) {
				// This widget only, not the widgets it may hold. A
				// namespaced class is written "ns--Class" in a style sheet.
			style = QLatin1Char('.')
					+ QString::fromLatin1(widget->metaObject()->className())
						  .replace(QStringLiteral("::"), QStringLiteral("--"))
					+ QStringLiteral(" {%1}");
		} else {
			return;
		}
		if (!saved.isValid()) {
			widget->setProperty(kSavedStyle, widget->styleSheet());
		}
		widget->setStyleSheet(style.arg(QStringLiteral(
			"background-color: palette(highlight);"
			" color: palette(highlighted-text);")));
	} else if (saved.isValid()) {
		widget->setStyleSheet(saved.toString());
		widget->setProperty(kSavedStyle, QVariant());
	}
}
