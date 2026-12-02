#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// Curva de modulación compartida por todos los módulos de ShaperBlox.
// Dominio: fase normalizada en [0, 1]. Valor: [0, 1].
class ShapeCurve
{
public:
    enum class SegmentType { Line = 0, Step = 1, Bezier = 2 };

    struct Point
    {
        double x = 0.0;
        double y = 0.0;
        // Tangentes del segmento que sale de este punto (Bézier):
        // cx1/cy1 = handle de salida (relativo a este punto)
        // cx2/cy2 = handle de entrada del siguiente punto (relativo a él)
        double cx1 = 0.0, cy1 = 0.0;
        double cx2 = 0.0, cy2 = 0.0;
        SegmentType type = SegmentType::Line; // tipo del segmento que sale de este punto
    };

    ShapeCurve();

    const std::vector<Point>& getPoints() const noexcept { return points; }

    // Cambio en vivo (arrastres) sin registrar historial.
    void setPointsLive(std::vector<Point> newPoints);

    // Registra el estado actual en el historial de deshacer (llamar antes de un cambio).
    void snapshot();
    bool undo();
    bool redo();
    bool canUndo() const noexcept { return !undoStack.empty(); }
    bool canRedo() const noexcept { return !redoStack.empty(); }

    // Evalúa la curva en una fase (se envuelve a [0, 1)). Devuelve valor [0, 1].
    float evaluate(double phase) const noexcept;

    void loadPreset(int presetIndex);
    static int getNumPresets() noexcept { return 6; }
    static juce::String getPresetName(int presetIndex);

    void randomize(juce::Random& rng);

    // Repite el dibujo dos veces dentro del ciclo (cada copia ocupa media fase).
    void duplicateCycle();

    // Copiar / pegar como texto (portapapeles del sistema).
    juce::String serialize() const;
    bool deserialize(const juce::String& text);

private:
    std::vector<Point> points;
    std::vector<std::vector<Point>> undoStack, redoStack;

    static void sanitize(std::vector<Point>& pts);
    static float evaluateSegment(const Point& a, const Point& b, double phase) noexcept;
};
