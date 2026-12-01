#include "scene/ItemNameService.h"

#include "items/CanvasItem.h"

bool ItemNameService::IsAvailable(const QList<CanvasItem*>& items, const QString& name, const CanvasItem* except)
{
    const QString candidate = name.trimmed();
    if (candidate.isEmpty()) {
        return true;
    }
    for (CanvasItem* item : items) {
        if (!item || item == except) {
            continue;
        }
        if (item->Name().trimmed().compare(candidate, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    return true;
}

QString ItemNameService::Unique(const QList<CanvasItem*>& items, const QString& base, const CanvasItem* except)
{
    const QString typeName = base.trimmed();
    const QString prefix = typeName + QLatin1Char(' ');
    int maxSuffix = 0;
    for (CanvasItem* item : items) {
        if (!item || item == except) {
            continue;
        }
        const QString existing = item->Name();
        if (!existing.startsWith(prefix, Qt::CaseInsensitive)) {
            continue;
        }
        bool ok = false;
        const int value = existing.mid(prefix.size()).toInt(&ok);
        if (ok && value > 0) {
            maxSuffix = qMax(maxSuffix, value);
        }
    }
    return QStringLiteral("%1 %2").arg(typeName).arg(maxSuffix + 1);
}

QString ItemNameService::UniqueFor(const QList<CanvasItem*>& items, const QString& requested, const CanvasItem* except)
{
    static const QSet<QString> RESERVED;
    return UniqueFor(items, requested, except, RESERVED);
}

QString ItemNameService::UniqueFor(const QList<CanvasItem*>& items, const QString& requested, const CanvasItem* except,
                                   const QSet<QString>& reserved)
{
    const QString trimmed = requested.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    // “Hero panel” → base=Hero panel, suffix=0；“矩形 1” → base=矩形, suffix=1。
    QString base = trimmed;
    int suffix = 0;
    const int split = base.lastIndexOf(QLatin1Char(' '));
    if (split > 0) {
        bool ok = false;
        const int value = base.mid(split + 1).toInt(&ok);
        if (ok && value > 0) {
            base = base.left(split).trimmed();
            suffix = value;
        }
    }
    if (base.isEmpty()) {
        base = trimmed;
    }

    const QString prefix = base + QLatin1Char(' ');
    bool exactBase = false;
    int maxSuffix = suffix;

    auto consider = [&](const QString& customName) {
        const QString existing = customName.trimmed();
        if (existing.isEmpty()) {
            return;
        }
        if (existing.compare(base, Qt::CaseInsensitive) == 0) {
            exactBase = true;
        }
        if (!existing.startsWith(prefix, Qt::CaseInsensitive)) {
            return;
        }
        bool ok = false;
        const int value = existing.mid(prefix.size()).toInt(&ok);
        if (ok && value > 0) {
            maxSuffix = qMax(maxSuffix, value);
        }
    };

    for (CanvasItem* item : items) {
        if (!item || item == except) {
            continue;
        }
        consider(item->Name());
    }
    for (const QString& name : reserved) {
        consider(name);
    }

    int next = qMax(maxSuffix + 1, exactBase ? 2 : 1);
    if (suffix > 0) {
        next = qMax(next, suffix + 1);
    }
    return prefix + QString::number(next);
}

void ItemNameService::NameIndex::Rebuild(const QList<CanvasItem*>& items, const CanvasItem* except)
{
    m_counts.clear();
    m_maxSuffix.clear();
    for (CanvasItem* item : items) {
        if (item && item != except) {
            Insert(item->Name());
        }
    }
}

void ItemNameService::NameIndex::Insert(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    const QString key = trimmed.toCaseFolded();
    m_counts[key] = m_counts.value(key) + 1;
    const ParsedName parsed = ParseSuffix(trimmed);
    const int maxSuffix = m_maxSuffix.value(parsed.baseKey, 0);
    if (parsed.suffix > maxSuffix) {
        m_maxSuffix.insert(parsed.baseKey, parsed.suffix);
    }
}

void ItemNameService::NameIndex::Remove(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    auto it = m_counts.find(trimmed.toCaseFolded());
    if (it == m_counts.end()) {
        return;
    }
    if (it.value() > 1) {
        it.value() -= 1;
    } else {
        m_counts.erase(it);
    }
}

bool ItemNameService::NameIndex::IsAvailable(const QString& name) const
{
    const QString trimmed = name.trimmed();
    return trimmed.isEmpty() || !m_counts.contains(trimmed.toCaseFolded());
}

QString ItemNameService::NameIndex::Unique(const QString& base) const
{
    const QString typeName = base.trimmed();
    return QStringLiteral("%1 %2").arg(typeName).arg(m_maxSuffix.value(typeName.toCaseFolded(), 0) + 1);
}

QString ItemNameService::NameIndex::UniqueFor(const QString& requested) const
{
    const QString trimmed = requested.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    const ParsedName parsed = ParseSuffix(trimmed);
    const int maxSuffix = qMax(parsed.suffix, m_maxSuffix.value(parsed.baseKey, 0));
    const bool exactBase = m_counts.contains(parsed.baseKey);
    int next = qMax(maxSuffix + 1, exactBase ? 2 : 1);
    if (parsed.suffix > 0) {
        next = qMax(next, parsed.suffix + 1);
    }
    return parsed.prefix + QString::number(next);
}

ItemNameService::NameIndex::ParsedName ItemNameService::NameIndex::ParseSuffix(const QString& name)
{
    ParsedName parsed;
    QString base = name;
    const int split = base.lastIndexOf(QLatin1Char(' '));
    if (split > 0) {
        bool ok = false;
        const int value = base.mid(split + 1).toInt(&ok);
        if (ok && value > 0) {
            base = base.left(split).trimmed();
            parsed.suffix = value;
        }
    }
    if (base.isEmpty()) {
        base = name;
    }
    parsed.prefix = base + QLatin1Char(' ');
    parsed.baseKey = base.toCaseFolded();
    return parsed;
}

void ItemNameService::AssignAutoNames(const QList<CanvasItem*>& items)
{
    NameIndex index;
    index.Rebuild(items);
    for (CanvasItem* item : items) {
        if (!item) {
            continue;
        }
        const QString currentName = item->Name();
        const QString existing = item->CustomName().trimmed();
        // 先把自己的旧名字从索引里摘掉，等价于旧实现的“比对时排除自己”。
        index.Remove(currentName);
        if (existing.isEmpty()) {
            const QString assigned = index.Unique(item->TypeDisplayName());
            item->SetName(assigned);
            index.Insert(assigned);
            continue;
        }
        if (!index.IsAvailable(existing)) {
            const QString assigned = index.UniqueFor(existing);
            item->SetName(assigned);
            index.Insert(assigned);
        } else {
            index.Insert(currentName);
        }
    }
}
