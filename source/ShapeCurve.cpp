#include "ShapeCurve.h"
#include <algorithm>
#include <cmath>

ShapeCurve::ShapeCurve()
{
    loadPreset(0);
}

void ShapeCurve::setPoints(std::vector<Point> newPoints)
{
    std::sort(newPoints.begin(), newPoints.end(),
              [](const Point& a, const Point& b) { return a.x < b.x; });

    // Garantiza un punto inicial en x = 0 y uno final en x = 1.
    if (newPoints.empty() || newPoints.front().x > 0.0)
        newPoints.insert(newPoints.begin(), Point{ 0.0, newPoints.empty() ? 0.0 : newPoints.front().y });
    if (newPoints.back().x < 1.0)
        newPoints.push_back(Point{ 1.0, newPoints.back().y });

    points = std::move(newPoints);
}

float ShapeCurve::evaluateSegment(const Point& a, const Point& b, double t) const noexcept
{
    switch (a.type)
    {
        case SegmentType::Step:
            return static_cast<float>(a.y);

        case SegmentType::Bezier:
        {
            // Bézier cúbica P0=a, P1=a+c1, P2=b+c2, P3=b.
            // "t" llega como fracción lineal en x; buscamos el parámetro paramétrico s
            // tal que x(s) = x objetivo (bisección), y devolvemos y(s).
            const double p1x = a.x + a.cx1, p1y = a.y + a.cy1;
            const double p2x = b.x + b.cx2, p2y = b.y + b.cy2;
            auto bez = [](double p0, double p1, double p2, double p3, double s)
            {
                const double u = 1.0 - s;
                return u*u*u*p0 + 3*u*u*s*p1 + 3*u*s*s*p2 + s*s*s*p3;
            };
            const double targetX = a.x + (b.x - a.x) * t;
            double lo = 0.0, hi = 1.0;
            for (int k = 0; k < 24; ++k)
            {
                const double mid = 0.5 * (lo + hi);
                if (bez(a.x, p1x, p2x, b.x, mid) < targetX) lo = mid; else hi = mid;
            }
            return static_cast<float>(bez(a.y, p1y, p2y, b.y, 0.5 * (lo + hi)));
        }

        case SegmentType::Line:
        default:
            return static_cast<float>(a.y + (b.y - a.y) * t);
    }
}

float ShapeCurve::evaluate(double phase) const noexcept
{
    if (points.size() < 2)
        return points.empty() ? 0.0f : static_cast<float>(points.front().y);

    phase = phase - std::floor(phase); // envolvimiento a [0, 1)

    size_t i = 0;
    while (i + 1 < points.size() && points[i + 1].x < phase)
        ++i;

    const auto& a = points[i];
    const auto& b = points[i + 1];
    const double span = b.x - a.x;
    const double t = span > 0.0 ? juce::jlimit(0.0, 1.0, (phase - a.x) / span) : 0.0;

    return juce::jlimit(0.0f, 1.0f, evaluateSegment(a, b, t));
}

void ShapeCurve::loadPreset(int presetIndex)
{
    std::vector<Point> p;
    switch (presetIndex)
    {
        case 1: // Rampa ascendente
            p = { { 0.0, 0.0 }, { 1.0, 1.0 } };
            break;
        case 2: // Rampa descendente (sierra)
            p = { { 0.0, 1.0, 0, 0, 0, 0, SegmentType::Line }, { 1.0, 0.0 } };
            break;
        case 3: // Triángulo
            p = { { 0.0, 0.0 }, { 0.5, 1.0 }, { 1.0, 0.0 } };
            break;
        case 4: // Cuadrada
            p = { { 0.0, 1.0, 0, 0, 0, 0, SegmentType::Step }, { 0.5, 0.0, 0, 0, 0, 0, SegmentType::Step }, { 1.0, 1.0 } };
            break;
        case 5: // Gate con escalón suave (bézier)
            p = { { 0.0, 1.0, 0, 0, 0, 0, SegmentType::Bezier }, { 0.5, 0.0, 0, 0, 0, 0, SegmentType::Bezier }, { 1.0, 1.0 } };
            break;
        case 0:
        default: // Constante a 1
            p = { { 0.0, 1.0 }, { 1.0, 1.0 } };
            break;
    }
    setPoints(p);
}

juce::String ShapeCurve::getPresetName(int presetIndex)
{
    static const char* names[] = { "Flat", "Ramp Up", "Saw Down", "Triangle", "Square", "Gate" };
    return names[juce::jlimit(0, 5, presetIndex)];
}
