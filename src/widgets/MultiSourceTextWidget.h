#pragma once

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>
#include <QPoint>
#include <QPainter>
#include <QPaintEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextLayout>

#include "core/AreaManager.h"
#include "core/QTextSectionItem.h"

// Template base class that works with both QTextEdit and QPlainTextEdit.
// Right now it only provides the skeleton: document access, area metadata
// storage, and the paintEvent hook for future separator drawing.
// The actual area logic (insert/remove/swap, save mapping) will be added
// later in AreaManager, which operates purely on QTextDocument/QTextCursor.
template <typename BaseWidget>
class MultiSourceTextWidget : public BaseWidget
{
public:
    explicit MultiSourceTextWidget(QWidget* parent = nullptr)
        : BaseWidget(parent)
		, m_areaManager(new AreaManager(this))
    {
        // Hook point: document is available here for both QTextEdit and
        // QPlainTextEdit. AreaManager::attach(document()) will go here later.
		m_areaManager->attach(this->document());
    }

    // --- Placeholder API for future area management -----------------------
    // These are intentionally minimal stubs so the app compiles and runs.
    // Real implementations will delegate to AreaManager.

	 // --- Section API (delegates to AreaManager) ---------------------------
	QTextSectionItem* addSection(const QString& text = QString())
	{
		return m_areaManager->addSection(text);
	}

	QTextSectionItem* insertSection(int index, const QString& text = QString())
	{
		return m_areaManager->insertSection(index, text);
	}

	QTextSectionItem* currentSection() const
	{
		const QTextBlock block = this->textCursor().block();
		return m_areaManager->sectionById(m_areaManager->sectionIdForBlock(block));
	}

	void removeSection(int index) { m_areaManager->removeSection(index); }
	void removeSection(QTextSectionItem* item) { m_areaManager->removeSection(item); }
	void swapSections(int indexA, int indexB) { m_areaManager->swapSections(indexA, indexB); }
	void moveSection(int fromIndex, int toIndex) { m_areaManager->moveSection(fromIndex, toIndex); }
	void clearSections() { m_areaManager->clearSections(); }

	int sectionCount() const { return m_areaManager->sectionCount(); }
	QTextSectionItem* section(int index) const { return m_areaManager->section(index); }
	int indexOfSection(QTextSectionItem* item) const { return m_areaManager->indexOfSection(item); }
	
	QTextSectionItem* sectionAt(const QPoint& pos) const
	{
		// Widget-specific: map viewport pos -> document block -> section.
		// Implemented per BaseWidget in the .cpp or via if constexpr later.
		return nullptr; // placeholder until drawing/cursor mapping is wired
	}

	AreaManager* areaManager() const { return m_areaManager; }

    int areaCount() const { return m_areas.size(); }

    const QTextSectionItem* areaMeta(int areaId) const
    {
        for (const QTextSectionItem& m : m_areas) {
            if (m.areaId == areaId)
                return &m;
        }
        return nullptr;
    }

protected:
    // Placeholder for separator drawing. Kept empty for now; the real
    // implementation will iterate visible blocks and draw horizontal lines
    // where the areaId changes.
    void paintEvent(QPaintEvent* event) override
    {
        BaseWidget::paintEvent(event);
		drawSectionSeparators(event);
    }

    // Storage for area metadata. QVector keeps insertion order; lookups by
    // areaId are linear, which is fine for the expected number of areas.
    QVector<QTextSectionItem> m_areas;
	AreaManager* m_areaManager = nullptr;
private:
	int blockTopInViewport(const QTextBlock& block) const
	{
		QTextCursor c(this->document());
		c.setPosition(block.position());
		return this->cursorRect(c).top();
		/*
		if constexpr (std::is_same_v<BaseWidget, QPlainTextEdit>) {
			// QPlainTextEdit: геометрия блока в координатах документа,
			// смещаем на contentOffset() (учитывает прокрутку).
			const QRectF r = this->blockBoundingGeometry(block);
			return qRound(r.translated(this->contentOffset()).top());
		}
		else {
			// QTextEdit: используем layout документа.
			const QRectF r = this->document()->documentLayout()->blockBoundingRect(block);
			const QPointF offset = this->contentOffset();
			return qRound(r.top() + offset.y());
		}*/
	}

	void drawSectionSeparators(QPaintEvent* event)
	{
		if (!m_areaManager || !this->document())
			return;

		const QVector<int> blockNumbers = m_areaManager->separatorBlockNumbers();
		if (blockNumbers.isEmpty())
			return;

		QPainter painter(this->viewport());
		painter.setRenderHint(QPainter::Antialiasing, false);

		QPen pen(QColor(160, 160, 160));
		pen.setWidth(1);
		painter.setPen(pen);

		const int left = 0;
		const int right = this->viewport()->width();

		for (int blockNumber : blockNumbers) {
			const QTextBlock block = this->document()->findBlockByNumber(blockNumber);
			if (!block.isValid())
				continue;

			const int y = blockTopInViewport(block);

			// Рисуем только если линия попадает в перерисовываемую область.
			if (y < event->rect().top() - 1 || y > event->rect().bottom() + 1)
				continue;

			painter.drawLine(left, y, right, y);
		}
	}
};
