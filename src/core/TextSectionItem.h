#pragma once

#include <QString>
#include <QVariantMap>

// Metadata describing a single "area" (one source inside the widget).
// The area id is stable across insert/remove/swap operations, unlike
// positional indices, so external code can safely reference it.
#pragma once

#include <QString>
#include <QVariant>
#include <QVariantMap>

// Public handle for a section (area) inside a multi-source text widget.
// Owned by SectionManager; the widget returns non-owning pointers.
// The sectionId is stable across insert/remove/swap, unlike positional indices.
class TextSectionItem
{
public:
	explicit TextSectionItem(int sectionId = -1,
		const QString& title = QString())
		: m_sectionId(sectionId), m_title(title) {}

	int sectionId() const { return m_sectionId; }

	QString title() const { return m_title; }
	void setTitle(const QString& title) { m_title = title; }

	void* externalData() const { return m_externalData; }
	void setExternalData(void* data) { m_externalData = data; }

	QVariant role(int role) const { return m_roles.value(role); }
	void setRole(int role, const QVariant& value) { m_roles.insert(role, value); }
	QMap<int, QVariant> roles() const { return m_roles; }

private:
	int m_sectionId = -1;
	QString m_title;
	void* m_externalData = nullptr;
	QMap<int, QVariant> m_roles;
};
