#include "mainwindow.h"

#include <QAction>
#include <QMenuBar>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

#include "widgets/PlainMultiSourceWidget.h"
#include "widgets/RichMultiSourceWidget.h"
#include "widgets/BlockInspector.h"
#include <QDebug>
#include "core/AreaManager.h"
#include "core/QTextSectionItem.h"

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
{
	buildUi();
}

void MainWindow::buildUi()
{
	setWindowTitle(QStringLiteral("Multi-Source Text Editor"));

	QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
	fileMenu->addAction(QStringLiteral("&New"), this, &QWidget::close);

	QMenu* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
	editMenu->addAction(QStringLiteral("&Undo"));
	editMenu->addAction(QStringLiteral("&Redo"));

	m_richWidget = new RichMultiSourceWidget(this);
	m_richWidget->setPlaceholderText(QStringLiteral("Rich text (QTextEdit)..."));

	m_plainWidget = new PlainMultiSourceWidget(this);
	m_plainWidget->setPlaceholderText(QStringLiteral("Plain text / code (QPlainTextEdit)..."));

	auto* richInspector = new BlockInspector(this);
	richInspector->setDocument(m_richWidget->document());

	auto* plainInspector = new BlockInspector(this);
	plainInspector->setDocument(m_plainWidget->document());

	// Each pane: [inspector | editor]
	auto* richPane = new QSplitter(Qt::Horizontal, this);
	richPane->addWidget(richInspector);
	richPane->addWidget(m_richWidget);
	richPane->setStretchFactor(0, 0);
	richPane->setStretchFactor(1, 1);

	auto* plainPane = new QSplitter(Qt::Horizontal, this);
	plainPane->addWidget(plainInspector);
	plainPane->addWidget(m_plainWidget);
	plainPane->setStretchFactor(0, 0);
	plainPane->setStretchFactor(1, 1);

	auto* root = new QSplitter(Qt::Horizontal, this);
	root->addWidget(richPane);
	root->addWidget(plainPane);
	root->setStretchFactor(0, 1);
	root->setStretchFactor(1, 1);

	setCentralWidget(root);
	statusBar()->showMessage(QStringLiteral("Ready"));

	buildDebugMenu();
}

void MainWindow::buildDebugMenu()
{
	QMenu* debugMenu = menuBar()->addMenu(QStringLiteral("&Debug"));

	// --- Insert sections ---------------------------------------------------
	debugMenu->addAction(QStringLiteral("Add section to rich widget"), this, [this]() {
		m_richWidget->addSection(QStringLiteral("new section"));
		m_richWidget->viewport()->update();
	});

	debugMenu->addAction(QStringLiteral("Add section to plain widget"), this, [this]() {
		m_plainWidget->addSection(QStringLiteral("new section"));
		m_plainWidget->viewport()->update();
	});

	debugMenu->addAction(QStringLiteral("Insert 3 sections at top of rich widget"), this, [this]() {
		for (int i = 0; i < 3; ++i)
			m_richWidget->insertSection(0, QStringLiteral("inserted %1").arg(i + 1));
		m_richWidget->viewport()->update();
	});

	// --- Remove sections ---------------------------------------------------
	debugMenu->addAction(QStringLiteral("Remove last section (rich)"), this, [this]() {
		const int n = m_richWidget->sectionCount();
		if (n > 0)
			m_richWidget->removeSection(n - 1);
		m_richWidget->viewport()->update();
	});

	debugMenu->addAction(QStringLiteral("Remove current section (rich)"), this, [this]() {
		QTextSectionItem* item = m_richWidget->currentSection();
		if (item)
			m_richWidget->removeSection(item);
		m_richWidget->viewport()->update();
	});

	// --- Move / swap -------------------------------------------------------
	debugMenu->addAction(QStringLiteral("Swap first and last section (rich)"), this, [this]() {
		const int n = m_richWidget->sectionCount();
		if (n >= 2)
			m_richWidget->swapSections(0, n - 1);
		m_richWidget->viewport()->update();
	});

	debugMenu->addAction(QStringLiteral("Move current section up (rich)"), this, [this]() {
		const int idx = m_richWidget->indexOfSection(m_richWidget->currentSection());
		if (idx > 0)
			m_richWidget->moveSection(idx, idx - 1);
		m_richWidget->viewport()->update();
	});

	debugMenu->addAction(QStringLiteral("Move current section down (rich)"), this, [this]() {
		const int idx = m_richWidget->indexOfSection(m_richWidget->currentSection());
		if (idx >= 0 && idx + 1 < m_richWidget->sectionCount())
			m_richWidget->moveSection(idx, idx + 1);
		m_richWidget->viewport()->update();
	});

	// --- Dump structure ----------------------------------------------------
	debugMenu->addAction(QStringLiteral("Dump rich structure"), this, [this]() {
		qDebug() << "Rich widget:" << m_richWidget->sectionCount() << "sections";
		for (int i = 0; i < m_richWidget->sectionCount(); ++i) {
			QTextSectionItem* s = m_richWidget->section(i);
			qDebug() << "  [" << i << "] id=" << s->sectionId()
				<< " text=" << m_richWidget->areaManager()->sectionText(i);
		}
		qDebug() << "  separators at block numbers:"
			<< m_richWidget->areaManager()->separatorBlockNumbers();
	});

	debugMenu->addAction(QStringLiteral("Dump plain structure"), this, [this]() {
		qDebug() << "Plain widget:" << m_plainWidget->sectionCount() << "sections";
		for (int i = 0; i < m_plainWidget->sectionCount(); ++i) {
			QTextSectionItem* s = m_plainWidget->section(i);
			qDebug() << "  [" << i << "] id=" << s->sectionId()
				<< " text=" << m_plainWidget->areaManager()->sectionText(i);
		}
		qDebug() << "  separators at block numbers:"
			<< m_plainWidget->areaManager()->separatorBlockNumbers();
	});

	// --- Clear -------------------------------------------------------------
	debugMenu->addAction(QStringLiteral("Clear rich sections"), this, [this]() {
		m_richWidget->clearSections();
		m_richWidget->viewport()->update();
	});
}