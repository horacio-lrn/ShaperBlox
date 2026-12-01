#pragma once

#include "PluginProcessor.h"

// Lienzo de la curva: muestra la forma, permite arrastrar puntos y
// escribe los cambios en ShapeCurve (que el procesador lee en tiempo real).
class CurveEditorComponent : public juce::Component
{
public:
    explicit CurveEditorComponent(ShapeCurve& curve);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    ShapeCurve& curveRef;
    int draggedIndex = -1;

    juce::Point<float> toLocal(double x, double y) const;
    juce::Point<double> toCurve(juce::Point<float> p) const;
    int hitTestPoint(juce::Point<float> p) const;
    void pushPoints(std::vector<ShapeCurve::Point> pts);
};

class ShaperBloxEditor : public juce::AudioProcessorEditor
{
public:
    explicit ShaperBloxEditor(ShaperBloxProcessor&);
    ~ShaperBloxEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ShaperBloxProcessor& processor;
    CurveEditorComponent curveEditor;

    juce::Slider amountSlider, lengthSlider, offsetSlider, mixSlider;
    juce::Label amountLabel, lengthLabel, offsetLabel, mixLabel;
    juce::ComboBox presetBox;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> amountAtt, lengthAtt, offsetAtt, mixAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxEditor)
};
