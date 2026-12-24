#pragma once

#include <QObject>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>

#include "QTextSectionItem.h"

class AreaManager : public QObject
{
    Q_OBJECT

public:
    explicit AreaManager(QObject* parent = nullptr);
    ~AreaManager() override;

    // Attach/detach a document. Manager does not own the document.
    void attach(QTextDocument* document);
    void detach();
    QTextDocument* document() const { return m_document; }

    // --- Section management ------------------------------------------------
    QTextSectionItem* addSection(const QString& text = QString());
    QTextSectionItem* insertSection(int index, const QString& text = QString());
    void removeSection(int index);
    void removeSection(QTextSectionItem* item);
    void swapSections(int indexA, int indexB);
    void moveSection(int fromIndex, int toIndex);
    void clearSections();

    // --- Navigation and access --------------------------------------------
    int sectionCount() const;
    QTextSectionItem* section(int index) const;
    int indexOfSection(QTextSectionItem* item) const;
   
    QTextSectionItem* sectionAt(const QPoint& pos) const; // needs widget

    // --- Text access (needed for save/load) -------------------------------
    QString sectionText(int index) const;
    QString sectionPlainText(int index) const;
    QTextCursor sectionCursor(int index) const;

    // --- Helpers used by paintEvent ---------------------------------------
    // Y-coordinates of separator lines between sections, in document coords.
    // The widget converts them to viewport coordinates before drawing.
    QVector<int> separatorBlockNumbers() const;
public:
	QTextSectionItem* sectionById(int sectionId) const;
	int sectionIdForBlock(const QTextBlock& block) const;

private:
	void adoptExistingDocument();
	QTextBlock blockAtSectionIndex(int index) const;
	QTextBlock firstBlockOfSection(int sectionId) const;
	QTextBlock lastBlockOfSection(int sectionId) const;
	void assignBlockData(QTextBlock block, int sectionId);
	void removeBlocksOfSection(int sectionId);
	void insertSectionBlocksAt(int index, int sectionId, const QString& text);
	void rewriteSectionText(int index, const QString& newText);

signals:
    void sectionsChanged();
    void sectionInserted(int index);
    void sectionRemoved(int index);
    void sectionMoved(int fromIndex, int toIndex);

private:
    int nextSectionId();    
    void rebuildIndex();

    QTextDocument* m_document = nullptr;
    QVector<QTextSectionItem*> m_sections; // owned
    int m_nextId = 1;
};
