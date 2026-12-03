#pragma once

#include "PluginProcessor.h"

// Lienzo de la curva. Dibuja la señal de salida de fondo y, encima, la curva.
// Herramientas:
//   Point: añadir, mover (en el tiempo y en la vertical) y borrar puntos.
//   Curve: segmentos Bézier con handles y tensión (rueda del ratón).
//   Step:  escalones sobre una rejilla (gates, patrones rítmicos, cortes).
//   Free:  dibujo a mano alzada manteniendo el botón pulsado.
class CurveEditorComponent : public juce::Component, private juce::Timer
{
public:
    enum class Tool { Point, Curve, Step, Free };

    CurveEditorComponent(ShapeCurve& curve, const ShaperBloxProcessor::ScopeBuffer& scopeBuffer);
    ~CurveEditorComponent() override;

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void setTool(Tool t) { tool = t; repaint(); }
    void setSelectedSegmentType(ShapeCurve::SegmentType type);

private:
    void timerCallback() override { repaint(); }

    enum class Drag { None, Point, Handle, Draw, Step };

    ShapeCurve& curveRef;
    const ShaperBloxProcessor::ScopeBuffer& scopeRef;
    Tool tool = Tool::Point;
    Drag dragMode = Drag::None;
    int selected = -1;
    int dragIndex = -1;
    int gridDivisions = 16;   // rejilla de la herramienta Step (1/16 de ciclo)

    juce::Rectangle<float> plotArea() const;
    juce::Point<float> toLocal(double x, double y) const;
    juce::Point<double> toCurve(juce::Point<float> p) const;
    int hitPoint(juce::Point<float> p) const;
    int hitHandle(juce::Point<float> p) const;
    void drawAt(juce::Point<float> p);
    void addPointAt(juce::Point<float> p);
    void stepAt(juce::Point<float> p);
    void deletePoint(int idx);
    void paintScope(juce::Graphics& g) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveEditorComponent)
};

// Pestaña de un módulo: barra de herramientas, curva y sus controles propios.
class ModuleTab : public juce::Component
{
public:
    struct Control
    {
        juce::String label;
        juce::String paramId;
        bool isCombo = false;
        juce::StringArray comboItems;
    };

    ModuleTab(ShaperBloxProcessor& p, ShapeCurve& curve, const juce::String& name,
              const std::vector<Control>& controls);
    ~ModuleTab() override = default;

    void resized() override;
    void undo();
    void redo();
    void copy();
    void paste();
    void randomize();

private:
    ShaperBloxProcessor& processor;
    ShapeCurve& curveRef;
    CurveEditorComponent curveEditor;

    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" };
    juce::TextButton resetButton { "Reset" };
    juce::TextButton copyButton { "Copy" }, pasteButton { "Paste" }, randomButton { "Random" }, duplicateButton { "Dup" };
    juce::TextButton pointButton { "Point" }, curveButton { "Curve" }, stepButton { "Step" }, freeButton { "Free" };
    juce::ComboBox presetBox, segmentBox;
    juce::ToggleButton onButton { "On" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt;

    struct Row
    {
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAtt;
    };
    std::vector<Row> rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModuleTab)
};

class RackBar;

class ShaperBloxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ShaperBloxEditor(ShaperBloxProcessor&);
    ~ShaperBloxEditor() override;

    void timerCallback() override;
    void savePreset();
    void loadPreset();

    // Rack: pestañas solo para los efectos añadidos.
    void syncTabs();
    void showAddMenu();
    void removeCurrentEffect();
    std::unique_ptr<ModuleTab> createModuleTab(int m);

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    ShaperBloxProcessor& processor;

    // Temporización compartida por todos los módulos.
    juce::Label timeLabel;
    juce::ComboBox triggerBox;
    juce::Slider thresholdSlider, offsetSlider, phaseSlider, smoothSlider;
    juce::Label triggerLabel, thresholdLabel, offsetLabel, phaseLabel, smoothLabel;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SliderAtt> thresholdAtt, offsetAtt, phaseAtt, smoothAtt;
    std::unique_ptr<ComboAtt> triggerAtt;

    // Ganancias, mezcla maestra, compresor, CPU y presets.
    juce::Slider inGainSlider, outGainSlider, masterMixSlider;
    juce::Slider compThrSlider, compRatioSlider, compAtkSlider, compRelSlider, compMakeupSlider;
    juce::Label inGainLabel, outGainLabel, masterMixLabel;
    juce::Label compThrLabel, compRatioLabel, compAtkLabel, compRelLabel, compMakeupLabel;
    juce::ToggleButton compOnButton { "Compressor" };
    juce::Label cpuLabel;
    juce::TextButton saveButton { "Save preset" }, loadButton { "Load preset" };
    std::unique_ptr<SliderAtt> inGainAtt, outGainAtt, masterMixAtt, compThrAtt, compRatioAtt,
                               compAtkAtt, compRelAtt, compMakeupAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compOnAtt;

    // Anti-Click: interruptor, nivel y tiempo personalizado.
    juce::ToggleButton acOnButton { "Anti-click" };
    juce::ComboBox acModeBox;
    juce::Slider acMsSlider;
    juce::Label acModeLabel, acMsLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> acOnAtt;
    std::unique_ptr<ComboAtt> acModeAtt;
    std::unique_ptr<SliderAtt> acMsAtt;

    // Presets de fábrica.
    juce::ComboBox factoryBox;
    juce::Label factoryLabel;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::TextButton addButton { "+ Add effect" }, removeButton { "Remove effect" };
    std::unique_ptr<RackBar> rackBar;
    std::array<std::unique_ptr<ModuleTab>, ShaperBloxProcessor::NumModules> moduleTabs;
    int selectedModule = -1;
    void selectModule(int m);

    ModuleTab* activeTab() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxEditor)
};
