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

#include "core/TextSectionManager.h"
#include "core/TextSectionItem.h"

// Template base class that works with both QTextEdit and QPlainTextEdit.
// Right now it only provides the skeleton: document access, area metadata
// storage, and the paintEvent hook for future separator drawing.
// The actual area logic (insert/remove/swap, save mapping) will be added
// later in SectionManager, which operates purely on QTextDocument/QTextCursor.
template <typename BaseWidget>
class MultiSourceTextWidget : public BaseWidget
{
public:
    explicit MultiSourceTextWidget(QWidget* parent = nullptr)
        : BaseWidget(parent)
		, m_sectionManager(new TextSectionManager(this))
    {
        // Hook point: document is available here for both QTextEdit and
        // QPlainTextEdit. SectionManager::attach(document()) will go here later.
		m_sectionManager->attach(this->document());
    }

    // --- Placeholder API for future area management -----------------------
    // These are intentionally minimal stubs so the app compiles and runs.
    // Real implementations will delegate to SectionManager.

	 // --- Section API (delegates to SectionManager) ---------------------------
	TextSectionItem* appendSection(const QString& text = QString())
	{
		return m_sectionManager->appendSection(text);
	}

	TextSectionItem* insertSection(int index, const QString& text = QString())
	{
		return m_sectionManager->insertSection(index, text);
	}

	TextSectionItem* currentSection() const
	{
		const QTextBlock block = this->textCursor().block();
		const int id = m_sectionManager->sectionIdForBlock(block);
		return m_sectionManager->sectionById(id);
	}

	void removeSection(int index) { m_sectionManager->removeSection(index); }
	void removeSection(TextSectionItem* item) { m_sectionManager->removeSection(item); }
	void moveSection(int fromIndex, int toIndex) { m_sectionManager->moveSection(fromIndex, toIndex); }
	void clearSections() { m_sectionManager->clearSections(); }

	int sectionCount() const { return m_sectionManager->sectionCount(); }
	TextSectionItem* section(int index) const { return m_sectionManager->section(index); }
	int indexOfSection(TextSectionItem* item) const { return m_sectionManager->indexOfSection(item); }

	TextSectionManager* sectionManager() const { return m_sectionManager; }

    int areaCount() const { return m_areas.size(); }

    const TextSectionItem* areaMeta(int areaId) const
    {
        for (const TextSectionItem& m : m_areas) {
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
    QVector<TextSectionItem> m_areas;
	TextSectionManager* m_sectionManager = nullptr;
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
		if (!m_sectionManager || !this->document())
			return;

		const QVector<int> blockNumbers = m_sectionManager->separatorBlockNumbers();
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
