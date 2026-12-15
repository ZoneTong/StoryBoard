#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class CanvasItem;
class CanvasScene;
class LayerHeightRow;
class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QToolButton;
class TextValueRow;
class QWidget;

// 容器文字位置预设：中心回到容器中心，四个边档把文字贴到容器对应边外缘。
enum class ContainerTextPlacement {
    Center = 0,
    Top,
    Bottom,
    Left,
    Right
};

// 编辑面板的类型 / 名称 / 图层与层内高度三行：与属性窗的身份区同源，
// 直接给出目标值而不只是 ±1 微调；类型行只对扇形 / 弧线 / 角度线开放，
// 用于三型互换。名称 / 类型 / 图层 / 链接只对单图元开放，多选时隐藏；
// 锁定行多选也保留，按选中集合的交集显示（全锁 → 勾选，部分 → 半选）。
// 文字归属图形时额外出现“所属图形”一行，带解绑入口。
class PropertiesPanelIdentityCard : public QWidget {
    Q_OBJECT

  public:
    explicit PropertiesPanelIdentityCard(QWidget* parent = nullptr);

    void Refresh(CanvasScene* scene, const QList<CanvasItem*>& items);

    // 备注行从这里构造，但排布由属性面板决定（要排在几何属性之后），
    // 所以取出这一行交给面板自己 addWidget；取出后本卡布局不再持有它。
    QWidget* TakeRemarkRow();

  signals:
    void TypeChosen(const QString& kind);
    void nameChosen(const QString& name);
    void layerChosen(int layerId);
    void heightChosen(int height);
    void ContainerUnbindChosen();
    void ContainerPlacementChosen(int placement);
    void LockChosen(bool locked);
    void LinkChosen(const QString& link);
    void RemarkChosen(const QString& remark);

  private:
    QWidget* m_typeRow = nullptr;
    QComboBox* m_typeCombo = nullptr;
    QWidget* m_containerRow = nullptr;
    QLabel* m_containerLabel = nullptr;
    QToolButton* m_containerUnbind = nullptr;
    QComboBox* m_containerPlacement = nullptr;
    QWidget* m_lockRow = nullptr;
    QCheckBox* m_lockCheck = nullptr;
    QWidget* m_linkRow = nullptr;
    QLineEdit* m_linkEdit = nullptr;
    QWidget* m_remarkRow = nullptr;
    QLineEdit* m_remarkEdit = nullptr;
    QToolButton* m_linkOpen = nullptr;
    TextValueRow* m_nameRow = nullptr;
    LayerHeightRow* m_layerRow = nullptr;
    CanvasScene* m_scene = nullptr;
    QPointer<CanvasItem> m_item;
    // 锁定行作用于整个选中集合：记住这次回填的“是否全锁”，用户点击后再判断要不要发信号。
    int m_lockTargetCount = 0;
    bool m_lockAllLocked = false;
    bool m_refreshing = false;
};
