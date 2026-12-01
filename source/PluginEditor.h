#pragma once

#include "PluginProcessor.h"

// Lienzo de la curva. Modo Select: arrastra puntos y handles Bézier, doble clic añade,
// clic derecho borra. Modo Draw: dibuja libremente con el ratón.
class CurveEditorComponent : public juce::Component
{
public:
    enum class Tool { Select, Draw };

    explicit CurveEditorComponent(ShapeCurve& curve);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    void setTool(Tool t) { tool = t; }
    Tool getTool() const noexcept { return tool; }

    // Aplica un tipo de segmento al punto seleccionado.
    void setSelectedSegmentType(ShapeCurve::SegmentType type);
    void setVisualRefresh() { repaint(); }

private:
    enum class Drag { None, Point, Handle, Draw };

    ShapeCurve& curveRef;
    Tool tool = Tool::Select;
    Drag dragMode = Drag::None;
    int selected = -1;     // índice del punto seleccionado
    int dragIndex = -1;    // índice del punto que se arrastra

    juce::Rectangle<float> plotArea() const;
    juce::Point<float> toLocal(double x, double y) const;
    juce::Point<double> toCurve(juce::Point<float> p) const;
    int hitPoint(juce::Point<float> p) const;
    int hitHandle(juce::Point<float> p) const;

    void drawAt(juce::Point<float> p);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveEditorComponent)
};

class ShaperBloxEditor : public juce::AudioProcessorEditor
{
public:
    explicit ShaperBloxEditor(ShaperBloxProcessor&);
    ~ShaperBloxEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void doUndo();
    void doRedo();
    void doCopy();
    void doPaste();
    void doRandom();

    ShaperBloxProcessor& processor;
    CurveEditorComponent curveEditor;

    // Barra superior
    juce::TextButton undoButton{ "Undo" }, redoButton{ "Redo" };
    juce::TextButton copyButton{ "Copy" }, pasteButton{ "Paste" }, randomButton{ "Random" };
    juce::TextButton selectButton{ "Select" }, drawButton{ "Draw" };
    juce::ComboBox presetBox;
    juce::ComboBox segmentBox;

    // Controles
    juce::Slider amountSlider, offsetSlider, phaseSlider, mixSlider, smoothSlider;
    juce::Slider rateSlider, thresholdSlider;
    juce::ComboBox timeModeBox, divisionBox, triggerBox;
    juce::Label amountLabel, offsetLabel, phaseLabel, mixLabel, smoothLabel;
    juce::Label rateLabel, thresholdLabel, timeModeLabel, divisionLabel, triggerLabel;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SliderAtt> amountAtt, offsetAtt, phaseAtt, mixAtt, smoothAtt, rateAtt, thresholdAtt;
    std::unique_ptr<ComboAtt> timeModeAtt, divisionAtt, triggerAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxEditor)
};
