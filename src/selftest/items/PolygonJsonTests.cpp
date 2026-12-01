#include "items/polygon/PolygonItem.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QColor>
#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QSizeF>
#include <QString>

namespace {

PolygonItem* MakeScaledPolygon(const QSizeF& shown)
{
    QPainterPath path;
    path.addPolygon(QPolygonF({QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0)}));
    path.closeSubpath();

    PolygonItem::Layer layer;
    layer.path = path;
    layer.fill = QColor(59, 130, 246);
    layer.stroke = QColor(30, 41, 59);
    layer.strokeWidth = 2.0;
    layer.filled = true;
    layer.role = PolygonItem::LayerRole::FILLED_AREA;

    auto* polygon = new PolygonItem({layer}, FillStyle::SOLID, Qt::SolidLine);
    polygon->SetContentSize(shown);
    polygon->setPos(QPointF(40.0, 70.0));
    return polygon;
}

} // namespace

void selftest::RunPolygonJsonTests(Context& ctx)
{
    // 缩放过的多边形：设计尺寸只作路径归一化基准，落盘的 w/h 才是显示尺寸。
    PolygonItem* source = MakeScaledPolygon(QSizeF(240.0, 180.0));
    const QJsonObject json = source->ToJson();
    const QRectF beforeScene = source->mapRectToScene(source->ContentRect());

    auto* loaded = new PolygonItem();
    loaded->FromJson(json);
    const QSizeF restored = loaded->ContentSize();
    ctx.Check(qAbs(restored.width() - 240.0) < 0.01 && qAbs(restored.height() - 180.0) < 0.01,
              QStringLiteral("A scaled polygon keeps its display size through save and load"),
              QStringLiteral("%1x%2").arg(restored.width(), 0, 'f', 2).arg(restored.height(), 0, 'f', 2));
    // 几何轮廓按内容尺寸/设计尺寸拉伸：这一条同时证明设计尺寸仍是 100×100 的基准。
    const QRectF restoredOutline = loaded->OutlineShape().boundingRect();
    ctx.Check(qAbs(restoredOutline.width() - 240.0) < 0.01 && qAbs(restoredOutline.height() - 180.0) < 0.01,
              QStringLiteral("Its geometry stretches by the stored size"),
              QStringLiteral("%1x%2").arg(restoredOutline.width(), 0, 'f', 2).arg(restoredOutline.height(), 0, 'f', 2));

    const QRectF afterScene = loaded->mapRectToScene(loaded->ContentRect());
    ctx.Check(qAbs(afterScene.width() - beforeScene.width()) < 0.01 &&
                  qAbs(afterScene.height() - beforeScene.height()) < 0.01,
              QStringLiteral("The frame size is unchanged"),
              QStringLiteral("%1x%2 -> %3x%4")
                  .arg(beforeScene.width(), 0, 'f', 2)
                  .arg(beforeScene.height(), 0, 'f', 2)
                  .arg(afterScene.width(), 0, 'f', 2)
                  .arg(afterScene.height(), 0, 'f', 2));

    // 旧文件没有设计尺寸键：那时路径就按显示尺寸存，基准取路径外框，缩放由 w/h 决定。
    QJsonObject legacy = json;
    legacy.remove(QStringLiteral("designWidth"));
    legacy.remove(QStringLiteral("designHeight"));
    PolygonItem legacyItem;
    legacyItem.FromJson(legacy);
    const QRectF legacyOutline = legacyItem.OutlineShape().boundingRect();
    ctx.Check(qAbs(legacyItem.ContentSize().width() - 240.0) < 0.01 && qAbs(legacyOutline.width() - 240.0) < 0.01,
              QStringLiteral("A legacy polygon without design size aligns by display size"),
              QStringLiteral("size=%1 outline=%2")
                  .arg(legacyItem.ContentSize().width(), 0, 'f', 2)
                  .arg(legacyOutline.width(), 0, 'f', 2));

    delete loaded;
    delete source;
}
