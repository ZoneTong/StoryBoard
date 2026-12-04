#include "ops/FormulaPlot.h"
#include "ops/FormulaShapeClassifier.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QtMath>

namespace {

QVector<QPointF> Densify(const QVector<QPointF>& vertices, int perEdge)
{
    QVector<QPointF> points;
    for (int i = 0; i < vertices.size(); ++i) {
        const QPointF& a = vertices.at(i);
        const QPointF& b = vertices.at((i + 1) % vertices.size());
        for (int step = 0; step < perEdge; ++step) {
            const qreal t = qreal(step) / perEdge;
            points.append(a + (b - a) * t);
        }
    }
    points.append(points.constFirst());
    return points;
}

QVector<QPointF> RegularPolygon(int sides, qreal radius, const QPointF& center)
{
    QVector<QPointF> vertices;
    for (int i = 0; i < sides; ++i) {
        const qreal angle = 2.0 * M_PI * i / sides - M_PI / 2.0;
        vertices.append(center + QPointF(radius * std::cos(angle), radius * std::sin(angle)));
    }
    return vertices;
}

QString KindText(const FunctionPlot::ShapeGuess& guess)
{
    return QStringLiteral("kind=%1 vertices=%2").arg(int(guess.kind)).arg(guess.vertices);
}

} // namespace

void selftest::RunFormulaShapeTests(Context& ctx)
{
    // 直线：一次函数整链偏差为 0。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = 2*x; x ∈ [0, 1]"));
        const auto guess = FunctionPlot::ClassifyLine(result.chains.value(0).points);
        ctx.Check(result.ok && guess.kind == FunctionPlot::ShapeKind::LINE,
                  QStringLiteral("Classifier recognises a straight line"), KindText(guess));
    }

    // 圆弧：上半圆 y = sqrt(4 - x^2)，半径 2 格 = 128px。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = sqrt(4 - x^2); x ∈ [-2, 2]"));
        const auto guess = FunctionPlot::ClassifyLine(result.chains.value(0).points);
        ctx.Check(result.ok && guess.kind == FunctionPlot::ShapeKind::ARC && qAbs(guess.radius - 128.0) < 2.0,
                  QStringLiteral("Classifier fits a semicircle arc"), KindText(guess));
    }

    // 椭圆：参数式 3x2 半轴。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("x = 3*cos(t); y = 2*sin(t); t ∈ [0, 2*pi]"));
        const auto guess = FunctionPlot::ClassifyFace(result.chains.value(0).points);
        ctx.Check(result.ok && guess.kind == FunctionPlot::ShapeKind::ELLIPSE && qAbs(guess.box.width() - 384.0) < 2.0,
                  QStringLiteral("Classifier recognises an ellipse"), KindText(guess));
    }

    // 矩形：四段拼合，2x1 格。
    {
        const auto result = FunctionPlot::Sample(
            QStringLiteral("y = 0; x ∈ [0, 2] | x = 2; y ∈ [0, 1] | y = 1; x ∈ [0, 2] | x = 0; y ∈ [0, 1]"));
        const auto guess = FunctionPlot::ClassifyFace(result.chains.value(0).points);
        ctx.Check(result.ok && guess.kind == FunctionPlot::ShapeKind::RECTANGLE &&
                      qAbs(guess.box.width() - 128.0) < 1.0,
                  QStringLiteral("Classifier recognises a rectangle"), KindText(guess));
    }

    // 三角形与正六边形：手工顶点加密后按面族识别。
    {
        const QVector<QPointF> triangle{QPointF(0, 0), QPointF(128, 0), QPointF(64, -96)};
        const auto guess = FunctionPlot::ClassifyFace(Densify(triangle, 12));
        ctx.Check(guess.kind == FunctionPlot::ShapeKind::TRIANGLE, QStringLiteral("Classifier recognises a triangle"),
                  KindText(guess));

        const auto hexagon = FunctionPlot::ClassifyFace(Densify(RegularPolygon(6, 100.0, QPointF(0, 0)), 12));
        ctx.Check(hexagon.kind == FunctionPlot::ShapeKind::HEXAGON,
                  QStringLiteral("Classifier recognises a regular hexagon"), KindText(hexagon));

        const QVector<QPointF> diamond{QPointF(0, -64), QPointF(128, 0), QPointF(0, 64), QPointF(-128, 0)};
        const auto diamondGuess = FunctionPlot::ClassifyFace(Densify(diamond, 12));
        ctx.Check(diamondGuess.kind == FunctionPlot::ShapeKind::DIAMOND,
                  QStringLiteral("Classifier recognises a diamond"), KindText(diamondGuess));
    }

    // 不硬凑：正弦曲线既不是直线也不是面族。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = sin(x); x ∈ [0, 2*pi]"));
        const auto line = FunctionPlot::ClassifyLine(result.chains.value(0).points);
        const auto face = FunctionPlot::ClassifyFace(result.chains.value(0).points);
        ctx.Check(line.kind == FunctionPlot::ShapeKind::NONE && face.kind == FunctionPlot::ShapeKind::NONE,
                  QStringLiteral("Classifier keeps unrecognised curves as curves"),
                  KindText(line) + QLatin1Char('/') + KindText(face));
    }
}
