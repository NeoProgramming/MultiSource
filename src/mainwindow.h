#pragma once

#include <QMainWindow>

#include "widgets/PlainMultiSourceWidget.h"
#include "widgets/RichMultiSourceWidget.h"

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget* parent = nullptr);
	~MainWindow() override = default;

private:
	void buildUi();
	void buildDebugMenu();

	RichMultiSourceWidget* m_richWidget = nullptr;
	PlainMultiSourceWidget* m_plainWidget = nullptr;
};
