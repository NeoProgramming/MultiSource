#include "AreaManager.h"
#include "QTextSectionBlockData.h"

#include <QTextCursor>
#include <QTextDocument>
#include <QTextBlock>
#include <QTextFrame>
#include <QDebug>

AreaManager::AreaManager(QObject* parent)
    : QObject(parent)
{
}

AreaManager::~AreaManager()
{
    qDeleteAll(m_sections);
    m_sections.clear();
}

// ---------------------------------------------------------------------------
// Attach / detach
// ---------------------------------------------------------------------------

void AreaManager::attach(QTextDocument* document)
{
    if (m_document == document)
        return;

    detach();
    m_document = document;

    if (m_document) {
        // If the document already has content, adopt it as a single section.
        // This makes attach() safe to call on a document that was populated
        // before the manager was attached.
        if (m_document->blockCount() > 1 || !m_document->isEmpty())
            adoptExistingDocument();
    }
}

void AreaManager::detach()
{
    if (!m_document)
        return;

    // Remove block data we attached so a re-attach starts clean.
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        if (auto* data = block.userData()) {
            // Only remove our own data; leave foreign user data alone.
            if (dynamic_cast<QTextSectionBlockData*>(data))
                block.setUserData(nullptr);
        }
        block = block.next();
    }

    qDeleteAll(m_sections);
    m_sections.clear();
    m_document = nullptr;
    m_nextId = 1;
}

void AreaManager::adoptExistingDocument()
{
    // Wrap all existing blocks into one section.
    QTextSectionItem* item = new QTextSectionItem(nextSectionId());
    m_sections.append(item);

    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        assignBlockData(block, item->sectionId());
        block = block.next();
    }
    emit sectionsChanged();
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

int AreaManager::nextSectionId()
{
    return m_nextId++;
}

void AreaManager::assignBlockData(QTextBlock block, int sectionId)
{
    block.setUserData(new QTextSectionBlockData(sectionId));
}

QTextBlock AreaManager::firstBlockOfSection(int sectionId) const
{
    if (!m_document)
        return QTextBlock();

    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            return block;
        block = block.next();
    }
    return QTextBlock();
}

QTextBlock AreaManager::lastBlockOfSection(int sectionId) const
{
    if (!m_document)
        return QTextBlock();

    QTextBlock last;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            last = block;
        block = block.next();
    }
    return last;
}

QTextBlock AreaManager::blockAtSectionIndex(int index) const
{
    if (index < 0 || index >= m_sections.size())
        return QTextBlock();
    return firstBlockOfSection(m_sections.at(index)->sectionId());
}

int AreaManager::sectionIdForBlock(const QTextBlock& block) const
{
    if (!block.isValid())
        return -1;
    auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData());
    return data ? data->sectionId() : -1;
}

// ---------------------------------------------------------------------------
// Section management
// ---------------------------------------------------------------------------

QTextSectionItem* AreaManager::addSection(const QString& text)
{
    return insertSection(m_sections.size(), text);
}

QTextSectionItem* AreaManager::insertSection(int index, const QString& text)
{
	if (!m_document)
		return nullptr;

	index = qBound(0, index, m_sections.size());

	QTextSectionItem* item = new QTextSectionItem(nextSectionId());
	const int sectionId = item->sectionId();

	QTextCursor cursor(m_document);
	cursor.beginEditBlock();

	if (m_sections.isEmpty()) {
		// ƒокумент пуст: единственный блок уже есть.
		QTextBlock block = m_document->begin();
		assignBlockData(block, sectionId);
		cursor.setPosition(block.position());
		cursor.insertText(text);
	}
	else if (index == m_sections.size()) {
		// ¬ставка в конец: после последнего блока последней секции.
		QTextBlock lastBlock = lastBlockOfSection(m_sections.last()->sectionId());
		cursor.setPosition(lastBlock.position() + lastBlock.length() - 1);
		cursor.insertBlock();                 // новый блок после lastBlock
		QTextBlock newBlock = cursor.block();
		assignBlockData(newBlock, sectionId);
		cursor.insertText(text);
	}
	else if (index == 0) {
		QTextBlock firstBlock = firstBlockOfSection(m_sections.first()->sectionId());
		const int firstSectionId = m_sections.first()->sectionId();

		// —тавим курсор в начало первого блока и вставл€ем блок.
		cursor.setPosition(firstBlock.position());
		cursor.insertBlock();  // теперь cursor.block() Ч новый блок,
							   // cursor.block().next() Ч остаток firstBlock

		QTextBlock newBlock = cursor.block();
		assignBlockData(newBlock, sectionId);
		cursor.insertText(text);

		// ”бедимс€, что остаток firstBlock (следующий блок) помечен.
		QTextBlock rest = newBlock.next();
		if (rest.isValid()) {
			auto* d = dynamic_cast<QTextSectionBlockData*>(rest.userData());
			if (!d)
				assignBlockData(rest, firstSectionId);
		}

		// ≈сли перед newBlock по€вилс€ пустой блок без sectionId Ч удалим его.
		QTextBlock before = newBlock.previous();
		if (before.isValid()) {
			auto* d = dynamic_cast<QTextSectionBlockData*>(before.userData());
			if (!d && before.text().isEmpty()) {
				QTextCursor c(m_document);
				c.setPosition(before.position());
				c.setPosition(before.position() + before.length(), QTextCursor::KeepAnchor);
				c.removeSelectedText();
			}
		}
	}
	else {
		// ¬ставка в середину: после последнего блока секции (index - 1).
		QTextBlock prevLast = lastBlockOfSection(m_sections.at(index - 1)->sectionId());
		cursor.setPosition(prevLast.position() + prevLast.length() - 1);
		cursor.insertBlock();
		QTextBlock newBlock = cursor.block();
		assignBlockData(newBlock, sectionId);
		cursor.insertText(text);
	}

	cursor.endEditBlock();

	m_sections.insert(index, item);
	emit sectionInserted(index);
	emit sectionsChanged();
	return item;
}

void AreaManager::removeSection(int index)
{
    if (!m_document || index < 0 || index >= m_sections.size())
        return;

    QTextSectionItem* item = m_sections.at(index);
    const int sectionId = item->sectionId();

    // Collect blocks belonging to this section.
    QVector<QTextBlock> blocks;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            blocks.append(block);
        block = block.next();
    }

    if (!blocks.isEmpty() && m_sections.size() > 1) {
        QTextCursor cursor(m_document);
        cursor.beginEditBlock();

        // Remove from the first block's position through the last block's end.
        QTextBlock first = blocks.first();
        QTextBlock last  = blocks.last();

        int startPos = first.position();
        int endPos   = last.position() + last.length() - 1;

        // If there's a section after this one, also eat the block separator
        // that precedes it, so we don't leave an orphan empty block.
        const bool hasNext = index + 1 < m_sections.size();
        const bool hasPrev = index > 0;
        if (hasNext) {
            // The block immediately after `last` is the first block of the
            // next section. Delete from startPos up to that block's start,
            // which removes the trailing separator too.
            QTextBlock next = last.next();
            if (next.isValid())
                endPos = next.position();
        } else if (hasPrev) {
            // Last section: delete from the previous section's last block
            // boundary, i.e. include the separator before us.
            QTextBlock prevLast = lastBlockOfSection(m_sections.at(index - 1)->sectionId());
            if (prevLast.isValid()) {
                // Keep prevLast's content, remove separator + our blocks.
                startPos = prevLast.position() + prevLast.length() - 1;
            }
        }

        if (endPos > startPos) {
            cursor.setPosition(startPos);
            cursor.setPosition(endPos, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
        }

        cursor.endEditBlock();
    } else if (m_sections.size() == 1) {
        // Removing the only section: clear the document but keep one empty
        // block so the document stays valid. The section itself is removed.
        QTextCursor cursor(m_document);
        cursor.beginEditBlock();
        cursor.select(QTextCursor::Document);
        cursor.removeSelectedText();
        cursor.endEditBlock();
    }

    m_sections.removeAt(index);
    delete item;

    // After deletion, re-adopt any blocks that lost their data (e.g. the
    // empty trailing block created by removeSelectedText). Attach them to
    // the nearest surviving section so the invariant holds.
    if (!m_sections.isEmpty()) {
        QTextBlock b = m_document->begin();
        QTextBlock lastOwned;
        while (b.isValid()) {
            auto* data = dynamic_cast<QTextSectionBlockData*>(b.userData());
            if (data && data->sectionId() > 0)
                lastOwned = b;
            else if (lastOwned.isValid())
                assignBlockData(b, static_cast<QTextSectionBlockData*>(
                    lastOwned.userData())->sectionId());
            b = b.next();
        }
        // If the very first block lost data, assign it to the first section.
        QTextBlock first = m_document->begin();
        if (first.isValid()) {
            auto* data = dynamic_cast<QTextSectionBlockData*>(first.userData());
            if (!data)
                assignBlockData(first, m_sections.first()->sectionId());
        }
    }

    emit sectionRemoved(index);
    emit sectionsChanged();
}

void AreaManager::removeSection(QTextSectionItem* item)
{
    if (!item)
        return;
    const int index = indexOfSection(item);
    if (index >= 0)
        removeSection(index);
}

void AreaManager::swapSections(int indexA, int indexB)
{
    if (!m_document || indexA == indexB)
        return;
    if (indexA < 0 || indexA >= m_sections.size())
        return;
    if (indexB < 0 || indexB >= m_sections.size())
        return;

    // Swap by moving: extract text of both, then rewrite in place.
    // Simpler and robust than trying to shuffle blocks directly.
    const QString textA = sectionText(indexA);
    const QString textB = sectionText(indexB);

    QTextCursor cursor(m_document);
    cursor.beginEditBlock();

    // Replace section A's content with B's text and vice versa, preserving
    // block structure by rewriting each section's blocks.
    rewriteSectionText(indexA, textB);
    rewriteSectionText(indexB, textA);

    cursor.endEditBlock();

    // Swap metadata pointers (ids stay with the sections, positions change).
    std::swap(m_sections[indexA], m_sections[indexB]);

    emit sectionMoved(indexA, indexB);
    emit sectionsChanged();
}

void AreaManager::moveSection(int fromIndex, int toIndex)
{
    if (!m_document || fromIndex == toIndex)
        return;
    if (fromIndex < 0 || fromIndex >= m_sections.size())
        return;
    if (toIndex < 0 || toIndex >= m_sections.size())
        return;

    // Extract the section's text, remove it, re-insert at target.
    const QString text = sectionText(fromIndex);
    QTextSectionItem* item = m_sections.at(fromIndex);

    // Detach item from vector so removeSection doesn't delete it.
    m_sections.removeAt(fromIndex);

    // Remove the blocks of this section (item still owns id, but blocks
    // must go). Use a low-level block removal instead of removeSection.
    removeBlocksOfSection(item->sectionId());

    // Reinsert at target position, reusing the same item (same id).
    QTextCursor cursor(m_document);
    cursor.beginEditBlock();
    insertSectionBlocksAt(toIndex, item->sectionId(), text);
    cursor.endEditBlock();

    m_sections.insert(toIndex, item);

    emit sectionMoved(fromIndex, toIndex);
    emit sectionsChanged();
}

void AreaManager::clearSections()
{
    if (!m_document)
        return;

    QTextCursor cursor(m_document);
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    cursor.endEditBlock();

    qDeleteAll(m_sections);
    m_sections.clear();

    emit sectionsChanged();
}

// ---------------------------------------------------------------------------
// Navigation and access
// ---------------------------------------------------------------------------

int AreaManager::sectionCount() const
{
    return m_sections.size();
}

QTextSectionItem* AreaManager::section(int index) const
{
    if (index < 0 || index >= m_sections.size())
        return nullptr;
    return m_sections.at(index);
}

int AreaManager::indexOfSection(QTextSectionItem* item) const
{
    if (!item)
        return -1;
    for (int i = 0; i < m_sections.size(); ++i) {
        if (m_sections.at(i) == item)
            return i;
    }
    return -1;
}


QTextSectionItem* AreaManager::sectionById(int sectionId) const
{
    if (sectionId < 0)
        return nullptr;
    for (QTextSectionItem* item : m_sections) {
        if (item->sectionId() == sectionId)
            return item;
    }
    return nullptr;
}

QTextSectionItem* AreaManager::sectionAt(const QPoint& pos) const
{
    // Not implemented here: needs a widget (viewport mapping).
    // Kept for interface compatibility; the widget overrides this by
    // converting pos -> QTextCursor -> block -> sectionId.
    Q_UNUSED(pos);
    return nullptr;
}

// ---------------------------------------------------------------------------
// Text access
// ---------------------------------------------------------------------------

QString AreaManager::sectionText(int index) const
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

QString AreaManager::sectionPlainText(int index) const
{
    // Same as sectionText for plain text; for rich text the widget can
    // call toPlainText() on the returned cursor if needed.
    return sectionText(index);
}

QTextCursor AreaManager::sectionCursor(int index) const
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

// ---------------------------------------------------------------------------
// Helpers used by paintEvent
// ---------------------------------------------------------------------------

QVector<int> AreaManager::separatorBlockNumbers() const
{
    QVector<int> result;
    if (!m_document || m_sections.size() < 2)
        return result;

    // A separator sits between the last block of section i and the first
    // block of section i+1. We report the block number of the *first* block
    // of section i+1; the widget draws a line at the top of that block.
    for (int i = 1; i < m_sections.size(); ++i) {
        QTextBlock first = firstBlockOfSection(m_sections.at(i)->sectionId());
        if (first.isValid())
            result.append(first.blockNumber());
    }
    return result;
}

// ---------------------------------------------------------------------------
// Private helpers for moveSection
// ---------------------------------------------------------------------------

void AreaManager::removeBlocksOfSection(int sectionId)
{
    QVector<QTextBlock> blocks;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData());
        if (data && data->sectionId() == sectionId)
            blocks.append(block);
        block = block.next();
    }
    if (blocks.isEmpty())
        return;

    QTextCursor cursor(m_document);
    cursor.beginEditBlock();

    QTextBlock first = blocks.first();
    QTextBlock last  = blocks.last();

    int startPos = first.position();
    int endPos   = last.position() + last.length() - 1;

    // Eat the separator that follows, if any.
    QTextBlock next = last.next();
    if (next.isValid() && next.blockNumber() < m_document->blockCount())
        endPos = next.position();
    else {
        // Last block in document: eat the preceding separator instead.
        QTextBlock prev = first.previous();
        if (prev.isValid())
            startPos = prev.position() + prev.length() - 1;
    }

    if (endPos > startPos) {
        cursor.setPosition(startPos);
        cursor.setPosition(endPos, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }

    cursor.endEditBlock();
}

void AreaManager::insertSectionBlocksAt(int index, int sectionId, const QString& text)
{
    // Assumes index is within [0, m_sections.size()] after removal.
    index = qBound(0, index, m_sections.size());

    QTextCursor cursor(m_document);

    if (m_sections.isEmpty()) {
        QTextBlock block = m_document->begin();
        assignBlockData(block, sectionId);
        if (!text.isEmpty()) {
            cursor.setPosition(block.position());
            cursor.insertText(text);
        }
        return;
    }

    if (index == m_sections.size()) {
        QTextBlock lastBlock = lastBlockOfSection(m_sections.last()->sectionId());
        cursor.setPosition(lastBlock.position() + lastBlock.length() - 1);
        cursor.insertBlock();
        QTextBlock newBlock = cursor.block();
        assignBlockData(newBlock, sectionId);
        if (!text.isEmpty())
            cursor.insertText(text);
    } else {
        QTextBlock targetBlock = firstBlockOfSection(m_sections.at(index)->sectionId());
        cursor.setPosition(targetBlock.position());
        cursor.insertBlock();
        QTextBlock newBlock = cursor.block();
        assignBlockData(newBlock, sectionId);
        if (!text.isEmpty())
            cursor.insertText(text);
    }
}

void AreaManager::rewriteSectionText(int index, const QString& newText)
{
    if (index < 0 || index >= m_sections.size())
        return;

    const int sectionId = m_sections.at(index)->sectionId();
    QTextBlock first = firstBlockOfSection(sectionId);
    QTextBlock last  = lastBlockOfSection(sectionId);
    if (!first.isValid() || !last.isValid())
        return;

    QTextCursor cursor(m_document);
    cursor.beginEditBlock();

    // Replace all blocks of this section with a single block containing
    // newText. Multi-line text becomes multiple blocks, all tagged with
    // the same sectionId.
    const int startPos = first.position();
    const int endPos   = last.position() + last.length() - 1;

    cursor.setPosition(startPos);
    cursor.setPosition(endPos, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();

    // cursor is now at the position where the section used to be.
    const QStringList lines = newText.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        if (i > 0)
            cursor.insertBlock();
        if (!lines.at(i).isEmpty())
            cursor.insertText(lines.at(i));
        assignBlockData(cursor.block(), sectionId);
    }

    cursor.endEditBlock();
}
