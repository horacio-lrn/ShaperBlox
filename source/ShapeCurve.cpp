#include "ShapeCurve.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr size_t maxHistory = 100;
}

ShapeCurve::ShapeCurve()
{
    loadPreset(0);
}

void ShapeCurve::sanitize(std::vector<Point>& pts)
{
    if (pts.empty())
        pts.push_back(Point{ 0.0, 0.0 });

    for (auto& p : pts)
    {
        p.x = juce::jlimit(0.0, 1.0, p.x);
        p.y = juce::jlimit(0.0, 1.0, p.y);
    }

    std::stable_sort(pts.begin(), pts.end(),
                     [](const Point& a, const Point& b) { return a.x < b.x; });

    // Elimina puntos casi superpuestos en x (conserva el último).
    std::vector<Point> clean;
    for (const auto& p : pts)
    {
        if (!clean.empty() && std::abs(p.x - clean.back().x) < 0.001)
            clean.back() = p;
        else
            clean.push_back(p);
    }
    pts = std::move(clean);

    // Extremos fijos en 0 y 1.
    if (pts.front().x > 0.0)
        pts.insert(pts.begin(), Point{ 0.0, pts.front().y });
    else
        pts.front().x = 0.0;

    if (pts.back().x < 1.0)
        pts.push_back(Point{ 1.0, pts.back().y });
    else
        pts.back().x = 1.0;
}

void ShapeCurve::setPointsLive(std::vector<Point> newPoints)
{
    sanitize(newPoints);
    points = std::move(newPoints);
}

void ShapeCurve::snapshot()
{
    undoStack.push_back(points);
    if (undoStack.size() > maxHistory)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
}

bool ShapeCurve::undo()
{
    if (undoStack.empty()) return false;
    redoStack.push_back(points);
    points = undoStack.back();
    undoStack.pop_back();
    return true;
}

bool ShapeCurve::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back(points);
    points = redoStack.back();
    redoStack.pop_back();
    return true;
}

float ShapeCurve::evaluateSegment(const Point& a, const Point& b, double phase) noexcept
{
    const double span = b.x - a.x;
    const double t = span > 0.0 ? juce::jlimit(0.0, 1.0, (phase - a.x) / span) : 0.0;

    switch (a.type)
    {
        case SegmentType::Step:
            return static_cast<float>(a.y);

        case SegmentType::Bezier:
        {
            // Bézier cúbica: P0=a, P1=a+c1, P2=b+c2, P3=b.
            // Buscamos el parámetro s donde x(s) = phase (bisección) y devolvemos y(s).
            const double p1x = a.x + a.cx1, p1y = a.y + a.cy1;
            const double p2x = b.x + b.cx2, p2y = b.y + b.cy2;
            auto bez = [](double p0, double p1, double p2, double p3, double s)
            {
                const double u = 1.0 - s;
                return u*u*u*p0 + 3*u*u*s*p1 + 3*u*s*s*p2 + s*s*s*p3;
            };
            double lo = 0.0, hi = 1.0;
            for (int k = 0; k < 24; ++k)
            {
                const double mid = 0.5 * (lo + hi);
                if (bez(a.x, p1x, p2x, b.x, mid) < phase) lo = mid; else hi = mid;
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

    phase = phase - std::floor(phase);

    size_t i = 0;
    while (i + 2 < points.size() && points[i + 1].x <= phase)
        ++i;

    return juce::jlimit(0.0f, 1.0f, evaluateSegment(points[i], points[i + 1], phase));
}

void ShapeCurve::loadPreset(int presetIndex)
{
    using T = SegmentType;
    std::vector<Point> p;
    switch (presetIndex)
    {
        case 1: p = { { 0.0, 0.0 }, { 1.0, 1.0 } }; break;                                  // Ramp Up
        case 2: p = { { 0.0, 1.0, 0, 0, 0, 0, T::Line }, { 1.0, 0.0 } }; break;             // Saw Down
        case 3: p = { { 0.0, 0.0 }, { 0.5, 1.0 }, { 1.0, 0.0 } }; break;                   // Triangle
        case 4: p = { { 0.0, 1.0, 0, 0, 0, 0, T::Step }, { 0.5, 0.0, 0, 0, 0, 0, T::Step },
                      { 1.0, 1.0 } }; break;                                                 // Square
        case 5: p = { { 0.0, 1.0, 0, 0, 0, 0, T::Bezier }, { 0.5, 0.0, 0.15, 0, -0.15, 0, T::Bezier },
                      { 1.0, 1.0 } }; break;                                                 // Gate suave
        case 0:
        default: p = { { 0.0, 1.0 }, { 1.0, 1.0 } }; break;                                // Flat
    }
    sanitize(p);
    snapshot();   // guarda el estado anterior para poder deshacer
    points = p;
}

juce::String ShapeCurve::getPresetName(int presetIndex)
{
    static const char* names[] = { "Flat", "Ramp Up", "Saw Down", "Triangle", "Square", "Gate" };
    return names[juce::jlimit(0, 5, presetIndex)];
}

void ShapeCurve::randomize(juce::Random& rng)
{
    std::vector<Point> p;
    const int interior = 2 + rng.nextInt(10);
    for (int i = 0; i < interior; ++i)
    {
        Point pt;
        pt.x = rng.nextDouble();
        pt.y = rng.nextDouble();
        pt.type = rng.nextBool() ? SegmentType::Line : SegmentType::Step;
        p.push_back(pt);
    }
    p.push_back(Point{ 0.0, rng.nextDouble(), 0, 0, 0, 0, SegmentType::Line });
    p.push_back(Point{ 1.0, rng.nextDouble(), 0, 0, 0, 0, SegmentType::Line });
    sanitize(p);
    snapshot();
    points = p;
}

juce::String ShapeCurve::serialize() const
{
    juce::String out;
    for (const auto& p : points)
    {
        out << juce::String(p.x, 6) << ' ' << juce::String(p.y, 6) << ' '
            << (int) p.type << ' '
            << juce::String(p.cx1, 6) << ' ' << juce::String(p.cy1, 6) << ' '
            << juce::String(p.cx2, 6) << ' ' << juce::String(p.cy2, 6) << ';';
    }
    return "SHAPERBLOX_CURVE:" + out;
}

bool ShapeCurve::deserialize(const juce::String& text)
{
    const juce::String prefix = "SHAPERBLOX_CURVE:";
    if (!text.startsWith(prefix))
        return false;

    std::vector<Point> p;
    for (const auto& token : juce::StringArray::fromTokens(text.substring(prefix.length()), ";", ""))
    {
        auto f = juce::StringArray::fromTokens(token, " ", "");
        if (f.size() != 7)
            return false;

        Point pt;
        pt.x = f[0].getDoubleValue();
        pt.y = f[1].getDoubleValue();
        pt.type = (SegmentType) juce::jlimit(0, 2, f[2].getIntValue());
        pt.cx1 = f[3].getDoubleValue();
        pt.cy1 = f[4].getDoubleValue();
        pt.cx2 = f[5].getDoubleValue();
        pt.cy2 = f[6].getDoubleValue();
        p.push_back(pt);
    }

    if (p.empty())
        return false;

    sanitize(p);
    snapshot();
    points = p;
    return true;
}

void ShapeCurve::duplicateCycle()
{
    if (points.size() < 2)
        return;

    snapshot();

    // Dibujo original comprimido a la primera mitad y copia desplazada a la segunda.
    const auto n = points.size();
    std::vector<Point> out;
    out.reserve(2 * n);

    for (size_t i = 0; i + 1 < n; ++i)
    {
        Point p = points[i];
        p.x *= 0.5;
        p.cx1 *= 0.5;
        p.cx2 *= 0.5;
        out.push_back(p);
    }

    for (size_t i = 0; i + 1 < n; ++i)
    {
        Point p = points[i];
        p.x = 0.5 + p.x * 0.5;
        p.cx1 *= 0.5;
        p.cx2 *= 0.5;
        out.push_back(p);
    }

    // Cierre del ciclo en x = 1 con el valor inicial.
    Point end;
    end.x = 1.0;
    end.y = points.front().y;
    end.type = SegmentType::Line;
    out.push_back(end);

    setPointsLive(std::move(out));
}
