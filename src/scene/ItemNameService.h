#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

class CanvasItem;

// 图元名称的唯一性与自动命名。只扫描传入的图元快照，不持有图元生命周期，
// 也不缓存名称表；CanvasScene 每次把当前图元集合交进来即可。
class ItemNameService {
  public:
    // 名称索引：把“逐个图元线性比对”换成一次性建表，批量命名与批量挂载
    // 从 O(n²) 降到 O(n)。规则与 Unique / IsAvailable / UniqueFor 逐条对齐，
    // 索引里存 casefold 后的名字，调用方负责在名称变化后同步 Insert / Remove。
    class NameIndex {
      public:
        void Rebuild(const QList<CanvasItem*>& items, const CanvasItem* except = nullptr);
        void Insert(const QString& name);
        void Remove(const QString& name);
        bool IsAvailable(const QString& name) const;
        QString Unique(const QString& base) const;
        QString UniqueFor(const QString& requested) const;

      private:
        struct ParsedName {
            QString baseKey; // casefold 后的基名，用作索引键
            QString prefix;  // 原始大小写的“基名 + 空格”
            int suffix = 0;
        };

        static ParsedName ParseSuffix(const QString& name);

        QHash<QString, int> m_counts;
        QHash<QString, int> m_maxSuffix;
    };

    static bool IsAvailable(const QList<CanvasItem*>& items, const QString& name, const CanvasItem* except = nullptr);
    static QString Unique(const QList<CanvasItem*>& items, const QString& base, const CanvasItem* except = nullptr);
    static QString UniqueFor(const QList<CanvasItem*>& items, const QString& requested,
                             const CanvasItem* except = nullptr);
    static QString UniqueFor(const QList<CanvasItem*>& items, const QString& requested, const CanvasItem* except,
                             const QSet<QString>& reserved);
    static void AssignAutoNames(const QList<CanvasItem*>& items);
};
