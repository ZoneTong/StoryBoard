#include "ops/FormulaPlot.h"
#include "ops/FormulaShapeClassifier.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QtMath>
#include <cmath>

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

    // 不硬凑：三次曲线既不是直线 / 圆弧 / 正弦，也不是面族。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = x^3; x ∈ [-1, 1]"));
        const auto line = FunctionPlot::ClassifyLine(result.chains.value(0).points);
        const auto face = FunctionPlot::ClassifyFace(result.chains.value(0).points);
        ctx.Check(line.kind == FunctionPlot::ShapeKind::NONE && face.kind == FunctionPlot::ShapeKind::NONE,
                  QStringLiteral("Classifier keeps unrecognised curves as curves"),
                  KindText(line) + QLatin1Char('/') + KindText(face));
    }

    // 正弦：两个周期、振幅 16px，应认成正弦族并带对周期数。
    {
        QVector<QPointF> points;
        for (int i = 0; i <= 200; ++i) {
            const qreal x = i * 128.0 / 200.0;
            points.append(QPointF(x, 64.0 + 16.0 * std::sin(x * 2.0 * M_PI / 64.0)));
        }
        const FunctionPlot::ShapeGuess guess = FunctionPlot::ClassifyLine(points);
        ctx.Check(guess.kind == FunctionPlot::ShapeKind::SINE && guess.cycles == 2 &&
                      qAbs(guess.amplitude - 16.0) < 1.0,
                  QStringLiteral("Two sine periods are recognized as a sine"),
                  QStringLiteral("kind=%1 cycles=%2 amp=%3")
                      .arg(int(guess.kind))
                      .arg(guess.cycles)
                      .arg(guess.amplitude, 0, 'f', 1));
    }

    // 半圆 + 直径：扇形，不是多边形；整圆仍归椭圆。
    {
        QVector<QPointF> half;
        const QPointF center(64.0, 64.0);
        for (int i = 0; i <= 60; ++i) {
            const qreal angle = M_PI + M_PI * i / 60.0;
            half.append(center + QPointF(64.0 * std::cos(angle), 64.0 * std::sin(angle)));
        }
        half.append(center + QPointF(64.0, 0.0));
        half.append(half.constFirst()); // 面族识别要求首尾闭合
        const FunctionPlot::ShapeGuess sector = FunctionPlot::ClassifyFace(half);
        ctx.Check(sector.kind == FunctionPlot::ShapeKind::SECTOR && qAbs(sector.sweep) == 180.0,
                  QStringLiteral("A half disk is recognized as a sector"),
                  QStringLiteral("kind=%1 sweep=%2").arg(int(sector.kind)).arg(sector.sweep));
    }

    // 两段共顶点、等长的直角：落角度线；腿不等长则不认。
    {
        QVector<QPointF> corner;
        for (int i = 0; i <= 40; ++i) {
            corner.append(QPointF(0.0 + i * 64.0 / 40.0, 0.0));
        }
        for (int i = 1; i <= 40; ++i) {
            corner.append(QPointF(64.0, 0.0 + i * 64.0 / 40.0));
        }
        const FunctionPlot::ShapeGuess angle = FunctionPlot::ClassifyLine(corner);
        ctx.Check(angle.kind == FunctionPlot::ShapeKind::ANGLE && qAbs(angle.sweep) > 80.0 && qAbs(angle.sweep) < 100.0,
                  QStringLiteral("Two equal legs meeting at a vertex become an angle"),
                  QStringLiteral("kind=%1 sweep=%2").arg(int(angle.kind)).arg(angle.sweep, 0, 'f', 1));

        QVector<QPointF> uneven;
        for (int i = 0; i <= 40; ++i) {
            uneven.append(QPointF(i * 128.0 / 40.0, 0.0));
        }
        for (int i = 1; i <= 40; ++i) {
            uneven.append(QPointF(128.0, i * 48.0 / 40.0));
        }
        const FunctionPlot::ShapeGuess rejected = FunctionPlot::ClassifyLine(uneven);
        ctx.Check(rejected.kind != FunctionPlot::ShapeKind::ANGLE,
                  QStringLiteral("Unequal legs are not forced into an angle"),
                  QStringLiteral("kind=%1").arg(int(rejected.kind)));
    }
}
