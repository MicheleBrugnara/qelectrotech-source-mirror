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
	Number the whole project: every element by its prefix, each prefix
	counting from 1, in one undo step; numbering again after a change
	starts over; a frozen label is left alone and its number not given
	again.
*/
#include "qetapptest.h"

#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "autoNum/numberall.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "projectview.h"
#include "qetgraphicsitem/element.h"
#include "qetmessagebox.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QFile>
#include <QMessageBox>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QUndoStack>

class TstNumberAll : public QObject
{
	Q_OBJECT

	private:
		QTemporaryDir m_definitions;
		QPointer<QETProject> m_open_project;

		/// A coil on @p folio at @p x, @p y with the prefix @p prefix
		Element *symbol(Diagram *folio, const QString &prefix, qreal x, qreal y)
		{
			const QString path = m_definitions.filePath(
					QStringLiteral("numbered.elmt"));
			if (!QFile::exists(path)) {
				QFile file(path);
				if (!file.open(QIODevice::WriteOnly)) {
					return nullptr;
				}
				file.write(QStringLiteral(
	R"(<definition type="element" link_type="simple" uuid="%1" width="20" height="40" hotspot_x="10" hotspot_y="20">
<names><name lang="en">Numbered test symbol</name></names>
<kindInformations><kindInformation name="type">coil</kindInformation></kindInformations>
<description><line x1="0" y1="-10" x2="0" y2="10"/>
<terminal x="0" y="-20" orientation="n" uuid="%2"/><terminal x="0" y="20" orientation="s" uuid="%3"/>
</description></definition>)")
					.arg(QUuid::createUuid().toString(),
						 QUuid::createUuid().toString(),
						 QUuid::createUuid().toString()).toUtf8());
			}
			QETProject *project = folio->project();
			auto *collection = project->embeddedElementCollection();
			if (!collection->exist(QStringLiteral("import/numbered.elmt"))) {
				QFile file(path);
				QDomDocument definition;
				if (!file.open(QIODevice::ReadOnly)
						|| !definition.setContent(&file)) {
					return nullptr;
				}
				if (!collection->addElementDefinition(
						QStringLiteral("import"), QStringLiteral("numbered"),
						definition.documentElement())) {
					return nullptr;
				}
			}
			int state = 0;
			Element *element = ElementFactory::Instance()->createElement(
					ElementsLocation(QStringLiteral("embed://import/numbered.elmt"),
									 project),
					nullptr, &state);
			if (state || !element) {
				return nullptr;
			}
			folio->addItem(element);
			element->setPos(QPointF(x, y));
			element->setPrefix(prefix);
			return element;
		}

		static bool closeInEditor(QETProject *project)
		{
			if (!project) return true;
			QPointer<QETProject> closing(project);
			QTimer discard;
			QObject::connect(
				&discard, &QTimer::timeout, []()
				{
					auto *box = qobject_cast<QMessageBox *>(
						QApplication::activeModalWidget());
					if (auto *button =
							box ? box->button(QMessageBox::Discard) : nullptr)
						button->click();
				});
			discard.start(20);
			QetAppTest::editor()->closeProject(project);
			discard.stop();
			return QTest::qWaitFor([&closing]() { return closing.isNull(); });
		}

		QETProject *newProject()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			if (!editor || !editor->newProject()) {
				return nullptr;
			}
			m_open_project = editor->currentProjectView()->project();
			return m_open_project;
		}

		static NumberAll::Options elementsOnly()
		{
			NumberAll::Options options;
			options.wires = false;
			return options;
		}

	private slots:
		void initTestCase()
		{
			QVERIFY(m_definitions.isValid());
			QETProject::setBackupEnabled(false);
			QET::QetMessageBox::setNonInteractive(true);
		}

		void cleanup()
		{
			if (m_open_project) {
				QVERIFY(closeInEditor(m_open_project));
			}
		}

		void eachPrefixCountsFromOne()
		{
			QETProject *project = newProject();
			QVERIFY(project);
			Diagram *folio = project->folios().first();
			Element *k1 = symbol(folio, QStringLiteral("K"), 100, 150);
			Element *q1 = symbol(folio, QStringLiteral("Q"), 200, 150);
			Element *k2 = symbol(folio, QStringLiteral("K"), 300, 150);
			QVERIFY(k1 && q1 && k2);

			const NumberAll::Plan plan = NumberAll::plan(project, elementsOnly());
			QCOMPARE(plan.groups.size(), 2);
			QCOMPARE(plan.elementChanges, 3);
			QVERIFY(plan.duplicates.isEmpty());
				// nothing changed yet
			QVERIFY(k1->actualLabel().isEmpty());

			const int steps = project->undoStack()->count();
			QVERIFY(NumberAll::apply(project, plan));
			QCOMPARE(k1->actualLabel(), QStringLiteral("-K1"));
			QCOMPARE(k2->actualLabel(), QStringLiteral("-K2"));
			QCOMPARE(q1->actualLabel(), QStringLiteral("-Q1"));
			QCOMPARE(project->undoStack()->count(), steps + 1);
			QVERIFY(project->elementAutoNum().contains(NumberAll::elementTitle(QStringLiteral("-K"))));

			project->undoStack()->undo();
			QVERIFY(k1->actualLabel().isEmpty());
			QVERIFY(!project->elementAutoNum().contains(NumberAll::elementTitle(QStringLiteral("-K"))));
			project->undoStack()->redo();
			QCOMPARE(k2->actualLabel(), QStringLiteral("-K2"));
		}

		void numberingAgainFollowsTheNewOrder()
		{
			QETProject *project = newProject();
			QVERIFY(project);
			Diagram *folio = project->folios().first();
			Element *a = symbol(folio, QStringLiteral("K"), 100, 150);
			Element *b = symbol(folio, QStringLiteral("K"), 300, 150);
			QVERIFY(a && b);
			QVERIFY(NumberAll::apply(project, NumberAll::plan(project, elementsOnly())));
			QCOMPARE(a->actualLabel(), QStringLiteral("-K1"));

				// b moves before a, and a new coil comes last
			b->setPos(QPointF(20, 150));
			Element *c = symbol(folio, QStringLiteral("K"), 500, 150);
			QVERIFY(c);
			QVERIFY(NumberAll::apply(project, NumberAll::plan(project, elementsOnly())));
			QCOMPARE(b->actualLabel(), QStringLiteral("-K1"));
			QCOMPARE(a->actualLabel(), QStringLiteral("-K2"));
			QCOMPARE(c->actualLabel(), QStringLiteral("-K3"));
		}

		void frozenLabelIsKeptAndSkipped()
		{
			QETProject *project = newProject();
			QVERIFY(project);
			Diagram *folio = project->folios().first();
			Element *a = symbol(folio, QStringLiteral("K"), 100, 150);
			Element *b = symbol(folio, QStringLiteral("K"), 300, 150);
			QVERIFY(a && b);
			QVERIFY(NumberAll::apply(project, NumberAll::plan(project, elementsOnly())));

				// a is frozen as -K1; b moves before it
			a->freezeLabel(true);
			b->setPos(QPointF(20, 150));
			const NumberAll::Plan plan = NumberAll::plan(project, elementsOnly());
			QCOMPARE(plan.frozen, 1);
			QVERIFY(NumberAll::apply(project, plan));
			QCOMPARE(a->actualLabel(), QStringLiteral("-K1"));
			QCOMPARE(b->actualLabel(), QStringLiteral("-K2"));
		}

		void withoutDash()
		{
			QETProject *project = newProject();
			QVERIFY(project);
			Diagram *folio = project->folios().first();
			Element *a = symbol(folio, QStringLiteral("KA"), 100, 150);
			QVERIFY(a);
			NumberAll::Options options = elementsOnly();
			options.dash = false;
			QVERIFY(NumberAll::apply(project, NumberAll::plan(project, options)));
			QCOMPARE(a->actualLabel(), QStringLiteral("KA1"));
		}
};

QET_APP_TEST_MAIN(TstNumberAll)

#include "tst_numberall.moc"
