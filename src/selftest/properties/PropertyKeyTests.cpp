#include "items/properties/ItemProperties.h"
#include "items/properties/ItemPropertyCatalog.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/panels/properties/PropertyCommitService.h"
#include "ui/panels/properties/PropertyRowSpec.h"

#include <QDoubleSpinBox>
#include <QSet>
#include <QUndoStack>

void selftest::RunPropertyKeyTests(Context& ctx)
{
    const PropertyKey opacity(ItemProperty::OPACITY);
    ctx.Check(opacity.IsCommon() && opacity.Id() == static_cast<int>(ItemProperty::OPACITY),
              QStringLiteral("Shared enums map to fixed keys"));

    const PropertyKey first = PropertyKey::FromStorageKey(QStringLiteral("triangle.test.apexOffset"));
    const PropertyKey second = PropertyKey::FromStorageKey(QStringLiteral("triangle.test.apexOffset"));
    ctx.Check(first == second && !first.IsCommon() && first.Id() >= 256,
              QStringLiteral("Dynamic keys are allocated by stable strings and fetch again"),
              QString::number(first.Id()));

    const ItemPropertyDescriptor* descriptor =
        ItemPropertyCatalog::RegisterDynamic(first, QStringLiteral("test vertex offset"), ItemPropertyGroup::VALUE,
                                             ItemPropertyKind::REAL, 0.0, 100.0, 1.0, 1, QStringLiteral(" px"));
    const PropertyRowSpec* dynamicRow = PropertyRowSpecs::For(first);
    ctx.Check(descriptor && descriptor->key == first && dynamicRow && dynamicRow->Matches(ItemPropertySet{first}) &&
                  dynamicRow->Label() == QStringLiteral("test vertex offset"),
              QStringLiteral("A dynamic property registers a descriptor and gets a row description"));

    ItemPropertySet bulk;
    for (int index = 0; index < 70; ++index) {
        bulk.Insert(PropertyKey::FromStorageKey(QStringLiteral("test.bulk.%1").arg(index)));
    }
    bulk.Insert(ItemProperty::OPACITY);
    ctx.Check(bulk.Size() == 71 && bulk.Contains(ItemProperty::OPACITY) &&
                  bulk.Contains(PropertyKey::FromStorageKey(QStringLiteral("test.bulk.69"))),
              QStringLiteral("The property set is no longer capped at 64 bits"), QString::number(bulk.Size()));

    ShapeAbstractItem* triangle = ShapeFactory::Create(ShapeType::TRIANGLE);
    static qreal callbackValue = 5.0;
    const PropertyKey callbackKey = PropertyKey::FromStorageKey(QStringLiteral("triangle.test.callback"));
    ItemPropertyCatalog::RegisterDynamic(
        callbackKey, QStringLiteral("callback vertex offset"), ItemPropertyGroup::VALUE, ItemPropertyKind::REAL, 0.0,
        100.0, 1.0, 1, QStringLiteral(" px"), [](const CanvasItem*) { return QVariant(callbackValue); },
        [](CanvasItem*, const QVariant& value) { callbackValue = value.toDouble(); });
    triangle->RegisterDynamicProperty(callbackKey, callbackValue);
    triangle->SetPropertyValueByKey(callbackKey, 9.0);
    ctx.Check(qAbs(triangle->PropertyValueByKey(callbackKey).toDouble() - 9.0) < 0.001,
              QStringLiteral("A dynamic property reads and writes through callbacks"));
    triangle->RegisterDynamicProperty(first, 8.0);
    ctx.Check(triangle->Properties().Contains(first) &&
                  qAbs(triangle->PropertyValueByKey(first).toDouble() - 8.0) < 0.001,
              QStringLiteral("A triangle registers test params without touching the enum"));
    triangle->SetPropertyValueByKey(first, 11.0);
    const QMap<PropertyKey, QVariant> snapshot = PropertyCommitService::Snapshot(triangle);
    ctx.Check(snapshot.contains(first) && qAbs(snapshot.value(first).toDouble() - 11.0) < 0.001,
              QStringLiteral("The snapshot collects them by key"));
    ctx.Check(ItemPropertyCatalog::Find(first) != nullptr,
              QStringLiteral("The key resolves a descriptor so the panel builds a generic row"));
    delete triangle;
}
