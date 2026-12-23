#include "mainwindow.h"

#include <QAction>
#include <QMenuBar>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

#include "widgets/PlainMultiSourceWidget.h"
#include "widgets/RichMultiSourceWidget.h"

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
{
	buildUi();
}

void MainWindow::buildUi()
{
	setWindowTitle(QStringLiteral("Multi-Source Text Editor"));

	// Simple menu bar so the app looks like a real editor shell.
	QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
	fileMenu->addAction(QStringLiteral("&Close"), this, &QWidget::close);

	QMenu* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
	editMenu->addAction(QStringLiteral("&Undo"));
	editMenu->addAction(QStringLiteral("&Redo"));

	// Splitter with the two widget flavors side by side.
	// This makes it easy to verify that both template instantiations
	// compile and behave as expected.
	QSplitter* splitter = new QSplitter(Qt::Horizontal, this);

	m_richWidget = new RichMultiSourceWidget(splitter);
	m_richWidget->setPlaceholderText(QStringLiteral("Rich text (QTextEdit)..."));

	m_plainWidget = new PlainMultiSourceWidget(splitter);
	m_plainWidget->setPlaceholderText(QStringLiteral("Plain text / code (QPlainTextEdit)..."));

	splitter->addWidget(m_richWidget);
	splitter->addWidget(m_plainWidget);
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 1);

	setCentralWidget(splitter);

	statusBar()->showMessage(QStringLiteral("Ready"));
}
