#pragma once

#include <QTextBlockUserData>

// Attached to every QTextBlock that belongs to an area.
// areaId links the block back to QTextSectionItem; using an id instead of an index
// means insert/remove/swap of areas never requires rewriting block data.

class QTextSectionBlockData : public QTextBlockUserData
{
public:
	explicit QTextSectionBlockData(int sectionId) : m_sectionId(sectionId) {}

	int sectionId() const { return m_sectionId; }
	void setSectionId(int id) { m_sectionId = id; }

private:
	int m_sectionId;
};
