#pragma once

#include <QWidget>
#include <QPointer>
#include <QTextDocument>

class QListWidget;

class BlockInspector : public QWidget
{
    Q_OBJECT

public:
    explicit BlockInspector(QWidget* parent = nullptr);

    void setDocument(QTextDocument* document);

private slots:
    void refresh();
    void onItemClicked(int row);

private:
    QString blockInfo(const QTextBlock& block) const;

    QPointer<QTextDocument> m_document;
    QListWidget* m_list = nullptr;
};
