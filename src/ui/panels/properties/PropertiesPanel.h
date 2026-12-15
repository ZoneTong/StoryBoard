#pragma once

#include "items/properties/ItemProperties.h"
#include "items/shapes/ShapeAbstractItem.h"

#include <QList>
#include <QMap>
#include <QWidget>
#include <functional>

class CanvasScene;
class CanvasItem;
class TextItem;
class ArcItem;
class SineItem;
class LineAbstractItem;
class FillAttributes;
class StrokeAttributes;
class FillImageRow;
struct TextItemState;
class QPixmap;
class QFont;
class QAction;
class QComboBox;
class QToolButton;
class QLabel;
class QWidget;
class QLayout;
class QFormLayout;

class PropertiesPanelSelectionCard;
class PropertiesPanelColorsCard;
class PropertiesPanelFillBorderCard;
class PropertiesPanelValueCard;
class PropertiesPanelArrangeCard;
class PropertiesPanelContentCard;
class PropertiesPanelIdentityCard;
class PropertiesPanelGeometryCard;
class PropertiesPanelAnimationCard;

// 选中图元时出现在右侧的「编辑图元」dock 卡片。外壳只负责整体布局、选中联动与
// 撤销命令提交；图形、颜色、填充 / 描边、透明度 / 圆角、图层 / 高度各行由对应
// 子部件卡片构建与刷新，没有选中图元时由 MainWindow 隐藏整张卡片。
class PropertiesPanel : public QWidget {
    Q_OBJECT

  public:
    explicit PropertiesPanel(CanvasScene* scene, QWidget* parent = nullptr);
    // 多画布切换：重连场景与撤销栈信号，并按新场景刷新整张卡片。
    void SetScene(CanvasScene* scene);

    void Refresh();
    // 按卡片内最宽的一行（包括当前隐藏的行）计算启动宽度；之后不再随选中变化。
    int PreferredWidth() const;
    // 动画卡（播放区 / 三属性行 / 打帧入口）：主窗口把它的信号接到播放服务。
    PropertiesPanelAnimationCard* AnimationCard() const { return m_animationCard; }
    // 多选时复用主窗口的对齐 / 合并图元 / 复制 / 删除 / 旋转 / 镜像 / 组合动作，保证菜单、工具栏与卡片行为一致。
    void SetSelectionActions(const QList<QAction*>& alignActions, const QList<QAction*>& boolActions,
                             QAction* copyAction, QAction* removeAction, QAction* rotateCwAction,
                             QAction* rotateCcwAction, QAction* mirrorHorizontalAction, QAction* mirrorVerticalAction,
                             QAction* groupAction, QAction* ungroupAction);
    // 笔画平滑也是选中项可用的操作，卡片沿用主窗口同一个 QAction。
    void SetItemActions(QAction* smoothAction);
    // 替换当前唯一选中的图片，保留原位置与图元名称；图片本体、尺寸和名称一起进入撤销记录。

  signals:
    void statusMessage(const QString& message);
    // 卡片里的描边颜色 / 宽度同时是画笔的当前颜色与宽度，改动后交给主窗口同步。
    void strokeColorPicked(const QColor& color);
    void borderWidthPicked(qreal width);

  private:
    void ScheduleRefresh();
    // 构造与 SetScene 共用；连接场景选择 / 内容 / 模式与撤销栈。
    void ConnectScene();
    void UpdateSummary();
    // 选中的是否还值得再套一层组合：正好选中的是一整棵组树时返回 false。
    bool SelectionGroupUseful(const QList<CanvasItem*>& items) const;

    QList<CanvasItem*> SelectedItems() const;
    QList<ShapeAbstractItem*> SelectedShapes() const;
    QList<LineAbstractItem*> SelectedStrokes() const;
    // 文字图元按类别过滤后当作 TextItem 使用：文字 Memento（TextItemState）只属于 TextItem。
    QList<TextItem*> SelectedTexts() const;
    // 与上面两个同源，但只保留可编辑（未锁定）的图元：属性写入一律走它们。
    QList<ShapeAbstractItem*> WritableShapes() const;
    QList<TextItem*> WritableTexts() const;

    void ChangeSelectedShapes(const QString& text, const std::function<void(ShapeAbstractItem*)>& mutate);
    void ChangeSelectedTexts(const QString& text, const std::function<void(TextItemState&)>& mutate,
                             const std::function<bool(TextItem*)>& filter = {});
    void ApplyTextContent(const QString& text);
    void ApplyTextFont(const QFont& font);
    void ApplyTextAlign(int align);
    void ApplyTextVertical(bool vertical);
    void ApplyTextColor(const QColor& color);
    // 需求 13：给选中的所有可填充图元批量替换背景图片（多选也生效）。
    void ChooseFillImage();
    // 裁剪只对唯一选中的一张填充图开放：把裁好的像素换回图元，摆放尺寸与模式不变。
    void CropFillImage();
    void ClearFillImage();
    // 图片填充方式（拉伸 / 适应 / 平铺）与图元属性窗一致，多选批量写回。
    void ApplyFillImageMode(int mode);
    // 属性表通道：同一组属性值写回所有目标图元，只占一条撤销记录。
    void ApplyPropertyValues(const QMap<PropertyKey, QVariant>& values, const QString& text,
                             const QList<CanvasItem*>& targets = QList<CanvasItem*>());
    // 按属性基类批量修改：选中集合里能解析出填充 / 描线基类的图元统一套用一次，
    // 具体叶子类的特殊语义（多边形按图层取色）由基类虚函数分派。
    void ApplyFillMutation(const QString& text, const std::function<void(FillAttributes*)>& mutate);
    void ApplyStrokeMutation(const QString& text, const std::function<void(StrokeAttributes*)>& mutate);
    void ApplyStrokeColor(const QColor& color);
    void ApplyFillColor(const QColor& color);
    void ApplyFillStyle(FillStyle style);
    void ApplyBorderStyle(Qt::PenStyle style);
    void ApplyBorderWidth(qreal width);
    void ApplyOpacity(int percent);
    void ApplyCornerRadius(int radius);
    // 起止角：写入侧按“终止角 − 起始角”还原扫过角。
    void ApplyArcAngles(qreal startAngle, qreal endAngle);
    // 正弦波形：周期数（1–12）与振幅（相对中心线的像素高度，1–200）。
    void ApplySineCycles(int cycles);
    void ApplySineAmplitude(int percent);
    // 内角 B：只有三角形需要第二个内角才能定形状。
    void ApplyInteriorAngleB(qreal angle);
    // 直线两端箭头样式（ArrowStyle 整数值）。
    void ApplyArrowStart(int style);
    void ApplyArrowEnd(int style);
    // 两端绑定直线的走线形态：0 直连 / 1 折线，形态与几何一条撤销记录。
    void ApplyLineRoute(int route);
    // 属性窗里可直接编辑的身份 / 几何字段，在编辑面板里同样可改：
    // 名称、目标图层、层内高度、位置与尺寸、旋转、平行四边形内角。
    void ApplyItemName(const QString& name);
    void ApplyItemRemark(const QString& remark);
    // 类型行：扇形 / 弧线 / 角度线三型互换，走 ConvertItemType 的撤销命令。
    void ApplyItemType(const QString& kind);
    // 文字解绑：清空 containerId，文字保留当前位置与尺寸，撤销可回到容器内。
    void ApplyTextContainerUnbind();
    void ApplyTextContainerPlacement(int placement);
    void ApplyItemLayer(int layerId);
    void ApplyItemHeight(int height);
    void ApplyItemPlacement(const QPointF& position, const QSizeF& size);
    void ApplyItemRotation(qreal angle);
    // 中心点是派生属性：多选时把每个成员绝对对齐到同一中心，一条撤销记录。
    void ApplyItemCenter(const QPointF& center);
    // 长短半轴：椭圆 / 扇形与弧线共用 MAJOR_AXIS / MINOR_AXIS 属性写入路径。
    void ApplyItemAxes(qreal majorAxis, qreal minorAxis);
    void ApplyInteriorAngle(qreal angle);
    // 图层 / 高度一次改到目标值：与属性窗一样，同层同高度时互换两条记录。
    void ApplyItemStack(int layerId, int height, const QString& text);
    void AdjustLayer(int delta);
    void AdjustHeight(int delta);
    // 动态参数：按选中集合共有的 PropertyKey 现建通用编辑行，不追加图元类型分支。
    void RefreshDynamicRows(const ItemPropertySet& common, const QList<CanvasItem*>& items);
    // 动画卡刷新 + 动画模式下逐行隐藏编辑组。
    void RefreshAnimationSection();
    void ApplyDynamicProperty(PropertyKey property, const QVariant& value);

    CanvasScene* m_scene = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_metaLabel = nullptr;
    QWidget* m_contentWidget = nullptr;
    // 需求 13：背景图片行（填充颜色之后），与属性窗共用同一个 FillImageRow。
    FillImageRow* m_fillImageRow = nullptr;

    PropertiesPanelSelectionCard* m_selectionCard = nullptr;
    PropertiesPanelContentCard* m_contentCard = nullptr;
    PropertiesPanelColorsCard* m_colorsCard = nullptr;
    PropertiesPanelFillBorderCard* m_fillBorderCard = nullptr;
    PropertiesPanelValueCard* m_valueCard = nullptr;
    PropertiesPanelArrangeCard* m_arrangeCard = nullptr;
    PropertiesPanelIdentityCard* m_identityCard = nullptr;
    PropertiesPanelAnimationCard* m_animationCard = nullptr;
    PropertiesPanelGeometryCard* m_geometryCard = nullptr;
    QWidget* m_dynamicCard = nullptr;
    QFormLayout* m_dynamicForm = nullptr;

    bool m_refreshing = false;
    bool m_refreshPending = false;
};
