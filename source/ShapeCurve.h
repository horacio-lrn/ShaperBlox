#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// Curva de modulación compartida por todos los módulos de ShaperBlox.
// Dominio: fase normalizada en [0, 1) dentro de un ciclo. Valor: [0, 1].
class ShapeCurve
{
public:
    enum class SegmentType { Line, Step, Bezier };

    struct Point
    {
        double x = 0.0;   // [0, 1]
        double y = 0.0;   // [0, 1]
        double cx1 = 0.0; // tangente de control (relativa al punto), solo Bezier
        double cy1 = 0.0;
        double cx2 = 0.0;
        double cy2 = 0.0;
        SegmentType type = SegmentType::Line; // tipo del segmento que sale de este punto
    };

    ShapeCurve();

    void setPoints(std::vector<Point> newPoints);
    const std::vector<Point>& getPoints() const noexcept { return points; }

    // Evalúa la curva en una fase [0, 1). Devuelve valor [0, 1].
    float evaluate(double phase) const noexcept;

    // Suavizado global: mezcla la salida con un filtro de un polo (0 = sin suavizado).
    void setSmoothing(float amount01) noexcept { smoothing = juce::jlimit(0.0f, 1.0f, amount01); }

    // Carga una forma de onda predefinida (presets de ondas).
    void loadPreset(int presetIndex);

    static int getNumPresets() noexcept { return 6; }
    static juce::String getPresetName(int presetIndex);

private:
    std::vector<Point> points;
    float smoothing = 0.0f;

    float evaluateSegment(const Point& a, const Point& b, double t) const noexcept;
};
