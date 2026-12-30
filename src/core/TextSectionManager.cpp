#include "TextSectionManager.h"
#include "TextSectionBlockData.h"

#include <QTextCursor>
#include <QTextDocument>
#include <QTextBlock>
#include <QTextFrame>
#include <QDebug>

TextSectionManager::TextSectionManager(QObject* parent)
    : QObject(parent)
{
}

TextSectionManager::~TextSectionManager()
{
    qDeleteAll(m_sections);
    m_sections.clear();
}

// ---------------------------------------------------------------------------
// Document binding
// ---------------------------------------------------------------------------

void TextSectionManager::attach(QTextDocument* document)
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
			this, &TextSectionManager::handleContentsChange);
    }
}

void TextSectionManager::detach()
{
    if (!m_document)
        return;
	disconnect(m_document, &QTextDocument::contentsChange,
		this, &TextSectionManager::handleContentsChange);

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

void TextSectionManager::adoptExistingDocument()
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

void TextSectionManager::handleContentsChange(int position, int charsRemoved,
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
int TextSectionManager::nextSectionId()
{
    return m_nextId++;
}

void TextSectionManager::assignBlockData(QTextBlock block, int sectionId)
{
    block.setUserData(new TextSectionBlockData(sectionId));
}

QTextBlock TextSectionManager::insertTaggedBlockIntoEmpty(int sectionId,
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

QTextBlock TextSectionManager::insertTaggedBlockAtStart(QTextCursor& cursor,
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

QTextBlock TextSectionManager::insertTaggedBlockAfterSection(QTextCursor& cursor, int prevIndex, int sectionId, const QString& text)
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

TextSectionItem* TextSectionManager::removeSectionInternal(int index)
{
	TextSectionItem* item = m_sections.at(index);
	const int sectionId = item->sectionId();
	QTextBlock first = firstBlockOfSection(sectionId);
	QTextBlock last = lastBlockOfSection(sectionId);
	if (!first.isValid() || !last.isValid())
		return nullptr;

	QTextBlock prev = first.previous();
	QTextBlock next = last.next();

	int startPos = 0;
	int endPos = 0;

	if (next.isValid()) {
		// Не последняя секция: удаляем от начала first до начала next.
		// Выживает блок на позиции first.position(), в него вливается next.
		const int nextSectionId = sectionIdForBlock(next);
		assignBlockData(first, nextSectionId);
		assignBlockData(last, nextSectionId);

		startPos = first.position();
		endPos = next.position();
	}
	else if (prev.isValid()) {
		// Последняя секция: удаляем от конца prev до самого конца документа.
		// Выживает блок на позиции prev.position().
		const int prevSectionId = sectionIdForBlock(prev);
		assignBlockData(prev, prevSectionId);
		assignBlockData(first, prevSectionId);
		assignBlockData(last, prevSectionId);

		startPos = prev.position() + prev.length() - 1;
		endPos = last.position() + last.length() - 1;
	}
	else {
		// Single section: clear the document, keep the section itself.
		startPos = 0;
		endPos = last.position() + last.length() - 1;
	}

	if (endPos > startPos) {
		QTextCursor cursor(m_document);
		cursor.beginEditBlock();
		cursor.setPosition(startPos);
		cursor.setPosition(endPos, QTextCursor::KeepAnchor);
		cursor.removeSelectedText();
		cursor.endEditBlock();
	}

	// Single section stays in m_sections; only clear its text.
	if (!next.isValid() && !prev.isValid())
		return nullptr;

	m_sections.removeAt(index);
	return item;
}

void TextSectionManager::insertSectionInternal(int index, TextSectionItem* item, const QString& text)
{
	index = qBound(0, index, m_sections.size());

	QTextCursor cursor(m_document);
	cursor.beginEditBlock();

	if (m_sections.isEmpty())
		insertTaggedBlockIntoEmpty(item->sectionId(), text);
	else if (index == 0)
		insertTaggedBlockAtStart(cursor, item->sectionId(), text);
	else
		insertTaggedBlockAfterSection(cursor, index - 1, item->sectionId(), text);

	cursor.endEditBlock();

	m_sections.insert(index, item);
}

// ===========================================================================
// Block lookup
// ===========================================================================

QTextBlock TextSectionManager::firstBlockOfSection(int sectionId) const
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

QTextBlock TextSectionManager::lastBlockOfSection(int sectionId) const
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

int TextSectionManager::sectionIdForBlock(const QTextBlock& block) const
{
    if (!block.isValid())
        return -1;
    auto* data = dynamic_cast<TextSectionBlockData*>(block.userData());
    return data ? data->sectionId() : -1;
}

// ===========================================================================
// Integrity / Debug
// ===========================================================================

bool TextSectionManager::validateSections(QString* errorMessage) const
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


TextSectionItem* TextSectionManager::appendSection(const QString& text)
{
    return insertSection(m_sections.size(), text);
}

TextSectionItem* TextSectionManager::insertSection(int index, const QString& text)
{
	if (!m_document)
		return nullptr;

	OperationGuard guard(m_inOperation);

	index = qBound(0, index, m_sections.size());
	TextSectionItem* item = new TextSectionItem(nextSectionId());

	insertSectionInternal(index, item, text);
		
	emit sectionInserted(index);
	emit sectionsChanged();
	return item;
}

void TextSectionManager::removeSection(int index)
{
    if (!m_document || index < 0 || index >= m_sections.size())
        return;

	OperationGuard guard(m_inOperation);

    TextSectionItem* item = removeSectionInternal(index);
	delete item; // delete nullptr is safe
	
	emit sectionRemoved(index);
	emit sectionsChanged();
}

void TextSectionManager::removeSection(TextSectionItem* item)
{
    if (!item)
        return;
    const int index = indexOfSection(item);
    if (index >= 0)
        removeSection(index);
}

void TextSectionManager::moveSection(int fromIndex, int toIndex)
{
	if (!m_document || fromIndex == toIndex)
		return;
	if (fromIndex < 0 || fromIndex >= m_sections.size())
		return;
	if (toIndex < 0 || toIndex >= m_sections.size())
		return;

	OperationGuard guard(m_inOperation);

	const QString text = sectionText(fromIndex);
	TextSectionItem* item = removeSectionInternal(fromIndex);
	if (!item)
		return; // single section cannot be moved (fromIndex == toIndex already)
	
	const int insertAt = qBound(0, toIndex, m_sections.size());
	insertSectionInternal(insertAt, item, text);
	
	emit sectionMoved(fromIndex, toIndex);
	emit sectionsChanged();
}

void TextSectionManager::clearSections()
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

int TextSectionManager::sectionCount() const
{
    return m_sections.size();
}

TextSectionItem* TextSectionManager::section(int index) const
{
    if (index < 0 || index >= m_sections.size())
        return nullptr;
    return m_sections.at(index);
}

TextSectionItem* TextSectionManager::sectionById(int sectionId) const
{
    if (sectionId < 0)
        return nullptr;
    for (TextSectionItem* item : m_sections) {
        if (item->sectionId() == sectionId)
            return item;
    }
    return nullptr;
}

int TextSectionManager::indexOfSection(TextSectionItem* item) const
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

QString TextSectionManager::sectionText(int index) const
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

QTextCursor TextSectionManager::sectionCursor(int index) const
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

QVector<int> TextSectionManager::separatorBlockNumbers() const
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


