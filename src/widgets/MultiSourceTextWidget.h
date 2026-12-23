#pragma once

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>
#include <QPoint>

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
        // drawAreaSeparators(event); // to be implemented later
    }

    // Storage for area metadata. QVector keeps insertion order; lookups by
    // areaId are linear, which is fine for the expected number of areas.
    QVector<QTextSectionItem> m_areas;
	AreaManager* m_areaManager = nullptr;
};
