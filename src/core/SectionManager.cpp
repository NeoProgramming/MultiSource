#include "SectionManager.h"
#include "TextSectionBlockData.h"

#include <QTextCursor>
#include <QTextDocument>
#include <QTextBlock>
#include <QTextFrame>
#include <QDebug>

SectionManager::SectionManager(QObject* parent)
    : QObject(parent)
{
}

SectionManager::~SectionManager()
{
    qDeleteAll(m_sections);
    m_sections.clear();
}

// ---------------------------------------------------------------------------
// Document binding
// ---------------------------------------------------------------------------

void SectionManager::attach(QTextDocument* document)
{
    if (m_document == document)
        return;

    detach();
    m_document = document;

    if (m_document) {
		// Всегда заворачиваем содержимое в секцию, даже если документ пуст:
		// единственный пустой блок тоже должен быть помечен.
		adoptExistingDocument();
		connect(m_document, &QTextDocument::contentsChange,
			this, &SectionManager::handleContentsChange);
    }
}

void SectionManager::detach()
{
    if (!m_document)
        return;
	disconnect(m_document, &QTextDocument::contentsChange,
		this, &SectionManager::handleContentsChange);

	// Remove only our own user data; leave foreign data alone.
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        if (auto* data = block.userData()) {
            // Only remove our own data; leave foreign user data alone.
            if (dynamic_cast<TextSectionBlockData*>(data))
                block.setUserData(nullptr);
        }
        block = block.next();
    }

    qDeleteAll(m_sections);
    m_sections.clear();
    m_document = nullptr;
    m_nextId = 1;
}

void SectionManager::adoptExistingDocument()
{
    // Wrap all existing blocks into one section.
    TextSectionItem* item = new TextSectionItem(nextSectionId());
    m_sections.append(item);

    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        assignBlockData(block, item->sectionId());
        block = block.next();
    }
    emit sectionsChanged();
}

// ===========================================================================
// Internal API for the widget
// ===========================================================================

void SectionManager::handleContentsChange(int position, int charsRemoved,
	int charsAdded)
{
	Q_UNUSED(charsRemoved);

	if (m_inOperation || !m_document)
		return;

	// Editing (Enter, paste, undo, etc.) may create new blocks without
	// section data. The section of the edit position is known: the block
	// containing `position` carries it. Propagate that section to all new
	// blocks in [position, position + charsAdded).
	const QTextBlock editBlock = m_document->findBlock(position);
	const int sectionId = sectionIdForBlock(editBlock);
	if (sectionId < 0)
		return;

	QTextBlock first = editBlock;
	QTextBlock last = m_document->findBlock(position + charsAdded);
	if (!first.isValid())
		return;

	QTextBlock b = first;
	while (b.isValid()) {
		if (sectionIdForBlock(b) < 0)
			assignBlockData(b, sectionId);
		if (b == last)
			break;
		b = b.next();
	}
}

// ===========================================================================
// Low-level primitives
// ===========================================================================
int SectionManager::nextSectionId()
{
    return m_nextId++;
}

void SectionManager::assignBlockData(QTextBlock block, int sectionId)
{
    block.setUserData(new TextSectionBlockData(sectionId));
}

QTextBlock SectionManager::insertTaggedBlockIntoEmpty(int sectionId,
	const QString& text)
{
	QTextBlock block = m_document->begin();
	assignBlockData(block, sectionId);
	if (!text.isEmpty()) {
		QTextCursor cursor(m_document);
		cursor.setPosition(block.position());
		cursor.insertText(text);
	}
	return block;
}

QTextBlock SectionManager::insertTaggedBlockAtStart(QTextCursor& cursor,
	int sectionId,
	const QString& text)
{
	cursor.setPosition(0); // always the very start of the document

	const QTextBlock oldFirst = cursor.block();
	const int oldSectionId = sectionIdForBlock(oldFirst);

	// Precondition: cursor is positioned at the start of the first block.
	// insertBlock() splits that block: its text moves to the new block,
	// the old block becomes empty (block 0), cursor lands in the new block.
	cursor.insertBlock();

	// Block 1 (split-off, with the old text) lost its userData;
	// reattach it to the old section.
	QTextBlock rest = cursor.block();
	if (rest.isValid() && sectionIdForBlock(rest) < 0)
		assignBlockData(rest, oldSectionId);

	// Return to the empty block 0 and tag/fill it.
	cursor.movePosition(QTextCursor::PreviousBlock);
	QTextBlock block = cursor.block();
	assignBlockData(block, sectionId);
	if (!text.isEmpty())
		cursor.insertText(text);
	return block;
}

QTextBlock SectionManager::insertTaggedBlockAfterSection(QTextCursor& cursor, int prevIndex, int sectionId, const QString& text)
{
	QTextBlock prevLast = lastBlockOfSection(m_sections.at(prevIndex)->sectionId());
	cursor.setPosition(prevLast.position() + prevLast.length() - 1);

	cursor.insertBlock();
	QTextBlock block = cursor.block();
	assignBlockData(block, sectionId);
	if (!text.isEmpty())
		cursor.insertText(text);
	return block;
}


void SectionManager::removeBlockRange(int startPos, int endPos)
{
	if (!m_document || endPos <= startPos)
		return;

	QTextCursor cursor(m_document);
	cursor.setPosition(startPos);
	cursor.setPosition(endPos, QTextCursor::KeepAnchor);
	cursor.removeSelectedText();
}

void SectionManager::removeBlocksOfSection(int sectionId)
{
	QVector<QTextBlock> blocks;
	QTextBlock block = m_document->begin();
	while (block.isValid()) {
		auto* data = dynamic_cast<TextSectionBlockData*>(block.userData());
		if (data && data->sectionId() == sectionId)
			blocks.append(block);
		block = block.next();
	}
	if (blocks.isEmpty())
		return;

	QTextBlock first = blocks.first();
	QTextBlock last = blocks.last();

	int startPos = first.position();
	int endPos = last.position() + last.length() - 1;

	// Eat the separator that follows, if any; otherwise the one before.
	QTextBlock next = last.next();
	if (next.isValid())
		endPos = next.position();
	else {
		QTextBlock prev = first.previous();
		if (prev.isValid())
			startPos = prev.position() + prev.length() - 1;
	}

	QTextCursor cursor(m_document);
	cursor.beginEditBlock();
	removeBlockRange(startPos, endPos);
	cursor.endEditBlock();
}

// ===========================================================================
// Block lookup
// ===========================================================================

QTextBlock SectionManager::firstBlockOfSection(int sectionId) const
{
    if (!m_document)
        return QTextBlock();

    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<TextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            return block;
        block = block.next();
    }
    return QTextBlock();
}

QTextBlock SectionManager::lastBlockOfSection(int sectionId) const
{
    if (!m_document)
        return QTextBlock();

    QTextBlock last;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<TextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            last = block;
        block = block.next();
    }
    return last;
}

int SectionManager::sectionIdForBlock(const QTextBlock& block) const
{
    if (!block.isValid())
        return -1;
    auto* data = dynamic_cast<TextSectionBlockData*>(block.userData());
    return data ? data->sectionId() : -1;
}

// ===========================================================================
// Integrity / Debug
// ===========================================================================

bool SectionManager::validateSections(QString* errorMessage) const
{
	if (!m_document)
		return true;

	QTextBlock b = m_document->begin();
	while (b.isValid()) {
		const int id = sectionIdForBlock(b);
		if (id < 0) {
			if (errorMessage) {
				*errorMessage = QStringLiteral(
					"Block %1 (pos %2) has no section: \"%3\"")
					.arg(b.blockNumber())
					.arg(b.position())
					.arg(b.text().left(40));
			}
			return false;
		}
		if (!sectionById(id)) {
			if (errorMessage) {
				*errorMessage = QStringLiteral(
					"Block %1 references unknown section id %2")
					.arg(b.blockNumber())
					.arg(id);
			}
			return false;
		}
		b = b.next();
	}
	return true;
}

// ---------------------------------------------------------------------------
// Section management
// ---------------------------------------------------------------------------

TextSectionItem* SectionManager::appendSection(const QString& text)
{
    return insertSection(m_sections.size(), text);
}

TextSectionItem* SectionManager::insertSection(int index, const QString& text)
{
	if (!m_document)
		return nullptr;

	OperationGuard guard(m_inOperation);

	index = qBound(0, index, m_sections.size());

	TextSectionItem* item = new TextSectionItem(nextSectionId());
	const int sectionId = item->sectionId();

	QTextCursor cursor(m_document);
	cursor.beginEditBlock();

	if (m_sections.isEmpty())
		insertTaggedBlockIntoEmpty(sectionId, text);
	else if (index == 0)
		insertTaggedBlockAtStart(cursor, sectionId, text);
	else
		insertTaggedBlockAfterSection(cursor, index - 1, sectionId, text);

	cursor.endEditBlock();

	m_sections.insert(index, item);

	emit sectionInserted(index);
	emit sectionsChanged();
	return item;
}

void SectionManager::removeSection(int index)
{
    if (!m_document || index < 0 || index >= m_sections.size())
        return;

	OperationGuard guard(m_inOperation);

    TextSectionItem* item = m_sections.at(index);
    const int sectionId = item->sectionId();

	if (m_sections.size() == 1) {
		// Last remaining section: clear text, keep a valid document.
		QTextCursor cursor(m_document);
		cursor.beginEditBlock();
		cursor.select(QTextCursor::Document);
		cursor.removeSelectedText();
		cursor.endEditBlock();
	}
	else {
		removeBlocksOfSection(sectionId);
	}

	m_sections.removeAt(index);
	delete item;
	
	emit sectionRemoved(index);
	emit sectionsChanged();
}

void SectionManager::removeSection(TextSectionItem* item)
{
    if (!item)
        return;
    const int index = indexOfSection(item);
    if (index >= 0)
        removeSection(index);
}

void SectionManager::moveSection(int fromIndex, int toIndex)
{
	if (!m_document || fromIndex == toIndex)
		return;
	if (fromIndex < 0 || fromIndex >= m_sections.size())
		return;
	if (toIndex < 0 || toIndex >= m_sections.size())
		return;

	OperationGuard guard(m_inOperation);

	const QString text = sectionText(fromIndex);
	TextSectionItem* item = m_sections.at(fromIndex);
	const int sectionId = item->sectionId();

	m_sections.removeAt(fromIndex);
	removeBlocksOfSection(sectionId);

	QTextCursor cursor(m_document);
	cursor.beginEditBlock();

	const int insertAt = qBound(0, toIndex, m_sections.size());
	if (m_sections.isEmpty())
		insertTaggedBlockIntoEmpty(sectionId, text);
	else if (insertAt == 0)
		insertTaggedBlockAtStart(cursor, sectionId, text);
	else
		insertTaggedBlockAfterSection(cursor, insertAt - 1, sectionId, text);

	cursor.endEditBlock();

	m_sections.insert(insertAt, item);

	emit sectionMoved(fromIndex, toIndex);
	emit sectionsChanged();
}

void SectionManager::clearSections()
{
    if (!m_document)
        return;

	OperationGuard guard(m_inOperation);

    QTextCursor cursor(m_document);
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    cursor.endEditBlock();

    qDeleteAll(m_sections);
    m_sections.clear();

	// Keep the document valid: create one empty section.
	adoptExistingDocument();

    emit sectionsChanged();
}

// ---------------------------------------------------------------------------
// Navigation and access
// ---------------------------------------------------------------------------

int SectionManager::sectionCount() const
{
    return m_sections.size();
}

TextSectionItem* SectionManager::section(int index) const
{
    if (index < 0 || index >= m_sections.size())
        return nullptr;
    return m_sections.at(index);
}

TextSectionItem* SectionManager::sectionById(int sectionId) const
{
    if (sectionId < 0)
        return nullptr;
    for (TextSectionItem* item : m_sections) {
        if (item->sectionId() == sectionId)
            return item;
    }
    return nullptr;
}

int SectionManager::indexOfSection(TextSectionItem* item) const
{
    if (!item)
        return -1;
    for (int i = 0; i < m_sections.size(); ++i) {
        if (m_sections.at(i) == item)
            return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Text access
// ---------------------------------------------------------------------------

QString SectionManager::sectionText(int index) const
{
    if (!m_document || index < 0 || index >= m_sections.size())
        return QString();

    const int sectionId = m_sections.at(index)->sectionId();
    QTextBlock first = firstBlockOfSection(sectionId);
    QTextBlock last  = lastBlockOfSection(sectionId);
    if (!first.isValid() || !last.isValid())
        return QString();

    QTextCursor cursor(m_document);
    cursor.setPosition(first.position());
    cursor.setPosition(last.position() + last.length() - 1,
                       QTextCursor::KeepAnchor);
    return cursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
}

QTextCursor SectionManager::sectionCursor(int index) const
{
    if (!m_document || index < 0 || index >= m_sections.size())
        return QTextCursor();

    const int sectionId = m_sections.at(index)->sectionId();
    QTextBlock first = firstBlockOfSection(sectionId);
    QTextBlock last  = lastBlockOfSection(sectionId);
    if (!first.isValid() || !last.isValid())
        return QTextCursor();

    QTextCursor cursor(m_document);
    cursor.setPosition(first.position());
    cursor.setPosition(last.position() + last.length() - 1,
                       QTextCursor::KeepAnchor);
    return cursor;
}

// ===========================================================================
// Separators
// ===========================================================================

QVector<int> SectionManager::separatorBlockNumbers() const
{
    QVector<int> result;
    if (!m_document || m_sections.size() < 2)
        return result;

    // A separator sits between the last block of section i and the first
    // block of section i+1. We report the block number of the *first* block
    // of section i+1; the widget draws a line at the top of that block.
    for (int i = 1; i < m_sections.size(); ++i) {
        QTextBlock first = firstBlockOfSection(m_sections.at(i)->sectionId());
		if (!first.isValid())
			continue;
		const int n = first.blockNumber();
		if (n == 0) {
			// Первый блок документа не может быть началом не-первой секции.
			// Это сигнал, что порядок m_sections разошёлся с документом.
			qWarning() << "separatorBlockNumbers: section" << i
				<< "starts at block 0 — section order mismatch";
			continue;
		}
        result.append(n);
    }
    return result;
}



