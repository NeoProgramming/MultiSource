#pragma once

#include <QObject>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>

#include "TextSectionItem.h"

template <typename BaseWidget>
class MultiSourceTextWidget;

class TextSectionManager : public QObject
{
    Q_OBJECT

public:
    explicit TextSectionManager(QObject* parent = nullptr);
    ~TextSectionManager() override;

    // Attach/detach a document. Manager does not own the document.
    void attach(QTextDocument* document);
    void detach();
    QTextDocument* document() const { return m_document; }

    // --- Section management ------------------------------------------------
    TextSectionItem* appendSection(const QString& text = QString());
    TextSectionItem* insertSection(int index, const QString& text = QString());
    void removeSection(int index);
    void removeSection(TextSectionItem* item);
    void moveSection(int fromIndex, int toIndex);
    void clearSections();

    // --- Navigation and access --------------------------------------------
    int sectionCount() const;
    TextSectionItem* section(int index) const;
	TextSectionItem* sectionById(int sectionId) const;
	int indexOfSection(TextSectionItem* item) const;
	int sectionIdForBlock(const QTextBlock& block) const;
	
    // --- Text access (needed for save/load) -------------------------------
    QString sectionText(int index) const;
    QTextCursor sectionCursor(int index) const;

	// --- Separators for paintEvent ----------------------------------------
	// Block numbers of the first block of every section starting from the
	// second one. The widget draws a horizontal line at the top of each
	// such block.
    QVector<int> separatorBlockNumbers() const;

	// --- Integrity ---------------------------------------------------------
	// Contract check: every block must reference an existing section.
	// Call before saving; in debug builds also Q_ASSERT after mutations.
	bool validateSections(QString* errorMessage = nullptr) const;

signals:
	void sectionsChanged();
	void sectionInserted(int index);
	void sectionRemoved(int index);
	void sectionMoved(int fromIndex, int toIndex);

private:
	// Internal API for MultiSourceTextWidget only. The "handle" prefix marks
	// methods that react to user editing and must be wired by the widget.
	friend class MultiSourceTextWidgetBase; // see note below

	void handleContentsChange(int position, int charsRemoved, int charsAdded);

private:
	// Low-level primitives
	int nextSectionId();
	void assignBlockData(QTextBlock block, int sectionId);

	QTextBlock insertTaggedBlockIntoEmpty(int sectionId, const QString& text);
	QTextBlock insertTaggedBlockAtStart(QTextCursor& cursor, int sectionId, const QString& text);
	QTextBlock insertTaggedBlockAfterSection(QTextCursor& cursor, int prevIndex, int sectionId, const QString& text);
	
	void insertSectionInternal(int index, TextSectionItem* item, const QString& text);
	void removeBlockRange(int startPos, int endPos);
	void removeBlocksOfSection(int sectionId);

	// Block lookup	
	QTextBlock firstBlockOfSection(int sectionId) const;
	QTextBlock lastBlockOfSection(int sectionId) const;
		
	// Helpers
	void adoptExistingDocument();

private:    
    QTextDocument* m_document = nullptr;
    QVector<TextSectionItem*> m_sections; // owned, ordered as in document
    int m_nextId = 1;
	bool m_inOperation = false;

	class OperationGuard {
	public:
		explicit OperationGuard(bool& flag) : m_flag(flag) { m_flag = true; }
		~OperationGuard() { m_flag = false; }
	private:
		bool& m_flag;
	};
};
