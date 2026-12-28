#include "BlockInspector.h"

#include <QListWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QDebug>

#include "../core/QTextSectionBlockData.h"

BlockInspector::BlockInspector(QWidget* parent)
    : QWidget(parent)
{
    m_list = new QListWidget(this);
    m_list->setFont(QFont(QStringLiteral("Monospace"), 9));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_list);

    connect(m_list, &QListWidget::currentRowChanged,
            this, &BlockInspector::onItemClicked);
}

void BlockInspector::setDocument(QTextDocument* document)
{
    if (m_document == document)
        return;

    if (m_document)
        disconnect(m_document, nullptr, this, nullptr);

    m_document = document;

    if (m_document) {
        connect(m_document, &QTextDocument::contentsChanged,
                this, &BlockInspector::refresh);
    }
    refresh();
}

void BlockInspector::refresh()
{
    m_list->clear();
    if (!m_document)
        return;

    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        m_list->addItem(blockInfo(block));
        block = block.next();
    }
}

QString BlockInspector::blockInfo(const QTextBlock& block) const
{
    QString text = block.text();
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (text.length() > 40)
        text = text.left(37) + QStringLiteral("...");

	// это привязка моих секций к блокам
    QString sectionPart = QStringLiteral("none");
    if (auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData())) {
		// есть информация о секции
        sectionPart = QStringLiteral("section=%1").arg(data->sectionId());
    } else if (block.userData()) {
		// есть какая-то другая информация
        sectionPart = QStringLiteral("foreign");
    }

    return QStringLiteral("#%1 pos=%2 len=%3 [%4] \"%5\"")
        .arg(block.blockNumber())
        .arg(block.position())
        .arg(block.length())
        .arg(sectionPart)
        .arg(text);
}

void BlockInspector::onItemClicked(int row)
{
    if (row < 0 || !m_document)
        return;

    QTextBlock block = m_document->findBlockByNumber(row);
    if (!block.isValid())
        return;

    qDebug() << "=== Block" << block.blockNumber() << "===";
    qDebug() << "  position:" << block.position();
    qDebug() << "  length:" << block.length();
    qDebug() << "  text:" << block.text();
    qDebug() << "  isValid:" << block.isValid();
    qDebug() << "  isVisible:" << block.isVisible();
	qDebug() << "  blockFormat properties:" << block.blockFormat().properties();
	qDebug() << "  charFormat properties:" << block.charFormat().properties();

    if (auto* data = dynamic_cast<QTextSectionBlockData*>(block.userData())) {
        qDebug() << "  userData: QTextSectionBlockData sectionId ="
                 << data->sectionId();
    } else if (block.userData()) {
        qDebug() << "  userData: foreign QTextBlockUserData* =" << block.userData();
    } else {
        qDebug() << "  userData: nullptr";
    }

    if (block.next().isValid())
        qDebug() << "  next block number:" << block.next().blockNumber();
    if (block.previous().isValid())
        qDebug() << "  prev block number:" << block.previous().blockNumber();
}
