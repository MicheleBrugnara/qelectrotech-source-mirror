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
/*
	View > Simple workspace: only the Tools, Diagram and Add toolbars and
	the elements and properties panels stay; unchecking it brings back
	every toolbar and panel shown before, and nothing else.
*/
#include "qetapptest.h"

#include <QDockWidget>
#include <QSettings>
#include <QToolBar>

class TstSimpleWorkspace : public QObject
{
	Q_OBJECT

	private:
		template <typename T>
		static QStringList shown(QWidget *window)
		{
			QStringList names;
			const auto widgets = window->findChildren<T *>(
						QString(), Qt::FindDirectChildrenOnly);
			for (T *widget : widgets) {
				if (!widget->isHidden()) {
					names << widget->objectName();
				}
			}
			names.sort();
			return names;
		}

	private slots:
		void simpleThenBack()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QVERIFY(editor);
			auto *action = editor->findChild<QAction *>(
						QStringLiteral("simple_workspace_action"));
			QVERIFY(action);
			QVERIFY(!action->isChecked());

				// one more panel shown, to see it come back
			auto *undo = editor->findChild<QDockWidget *>(QStringLiteral("diagram_undo"));
			QVERIFY(undo);
			undo->show();
			const QStringList bars_before = shown<QToolBar>(editor);
			const QStringList docks_before = shown<QDockWidget>(editor);

			action->trigger();
			QVERIFY(action->isChecked());
			QCOMPARE(shown<QToolBar>(editor),
					 (QStringList{QStringLiteral("adding"),
								  QStringLiteral("diagram"),
								  QStringLiteral("toolbar")}));
			QVERIFY(undo->isHidden());
			QVERIFY(QSettings().value(QStringLiteral("diagrameditor/simple_workspace")).toBool());

			action->trigger();
			QVERIFY(!action->isChecked());
			QCOMPARE(shown<QToolBar>(editor), bars_before);
			QCOMPARE(shown<QDockWidget>(editor), docks_before);
			QVERIFY(!QSettings().value(QStringLiteral("diagrameditor/simple_workspace")).toBool());
		}
};

QET_APP_TEST_MAIN(TstSimpleWorkspace)

#include "tst_simpleworkspace.moc"
