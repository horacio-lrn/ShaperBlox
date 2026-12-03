#include "PluginEditor.h"
#include <cmath>

namespace
{
    const juce::Colour bgColour     { 0xff1c1c20 };
    const juce::Colour gridColour   { 0xff2e2e35 };
    const juce::Colour curveColour  { 0xffffd94a };
    const juce::Colour pointColour  { 0xffffffff };
    const juce::Colour handleColour { 0xff8ab4ff };
    const juce::Colour selColour    { 0xffff8a3d };
    const juce::Colour scopeColour  { 0x60ffffff };
    constexpr float hitRadius = 9.0f;
    constexpr int scopeWindow = 900; // entradas de visualización mostradas (~1 s a 44.1 kHz)
}

// ============================ CurveEditorComponent ============================

CurveEditorComponent::CurveEditorComponent(ShapeCurve& c, const ShaperBloxProcessor::ScopeBuffer& s)
    : curveRef(c), scopeRef(s)
{
    setWantsKeyboardFocus(true);
    startTimerHz(30);
}

CurveEditorComponent::~CurveEditorComponent()
{
    stopTimer();
}

juce::Rectangle<float> CurveEditorComponent::plotArea() const
{
    return getLocalBounds().toFloat().reduced(12.0f);
}

juce::Point<float> CurveEditorComponent::toLocal(double x, double y) const
{
    auto b = plotArea();
    return { b.getX() + (float) x * b.getWidth(),
             b.getBottom() - (float) y * b.getHeight() };
}

juce::Point<double> CurveEditorComponent::toCurve(juce::Point<float> p) const
{
    auto b = plotArea();
    return { juce::jlimit(0.0, 1.0, (double) ((p.x - b.getX()) / b.getWidth())),
             juce::jlimit(0.0, 1.0, (double) ((b.getBottom() - p.y) / b.getHeight())) };
}

int CurveEditorComponent::hitPoint(juce::Point<float> p) const
{
    const auto& pts = curveRef.getPoints();
    for (size_t i = 0; i < pts.size(); ++i)
        if (toLocal(pts[i].x, pts[i].y).getDistanceFrom(p) < hitRadius)
            return (int) i;
    return -1;
}

int CurveEditorComponent::hitHandle(juce::Point<float> p) const
{
    const auto& pts = curveRef.getPoints();
    for (size_t i = 0; i + 1 < pts.size(); ++i)
    {
        if (pts[i].type != ShapeCurve::SegmentType::Bezier)
            continue;
        if (toLocal(pts[i].x + pts[i].cx1, pts[i].y + pts[i].cy1).getDistanceFrom(p) < hitRadius)
            return (int) i;
    }
    return -1;
}

void CurveEditorComponent::setSelectedSegmentType(ShapeCurve::SegmentType type)
{
    if (selected < 0 || selected >= (int) curveRef.getPoints().size()) return;
    curveRef.snapshot();
    auto pts = curveRef.getPoints();
    pts[(size_t) selected].type = type;
    curveRef.setPointsLive(std::move(pts));
    repaint();
}

void CurveEditorComponent::drawAt(juce::Point<float> p)
{
    auto pts = curveRef.getPoints();
    auto c = toCurve(p);
    pts.push_back(ShapeCurve::Point { c.x, c.y, 0.0, 0.0, 0.0, 0.0, ShapeCurve::SegmentType::Line });
    curveRef.setPointsLive(std::move(pts));
}

void CurveEditorComponent::addPointAt(juce::Point<float> p)
{
    auto pts = curveRef.getPoints();
    auto c = toCurve(p);
    const auto type = tool == Tool::Curve ? ShapeCurve::SegmentType::Bezier : ShapeCurve::SegmentType::Line;
    pts.push_back(ShapeCurve::Point { c.x, c.y, 0.0, 0.0, 0.0, 0.0, type });
    curveRef.setPointsLive(std::move(pts));
}

void CurveEditorComponent::stepAt(juce::Point<float> p)
{
    // Cada columna de la rejilla guarda un valor que se mantiene hasta la siguiente.
    auto c = toCurve(p);
    const double column = std::round(c.x * gridDivisions) / gridDivisions;

    auto pts = curveRef.getPoints();
    int idx = -1;
    for (size_t i = 0; i < pts.size(); ++i)
    {
        if (std::abs(pts[i].x - column) < 0.5 / gridDivisions)
        {
            idx = (int) i;
            break;
        }
    }

    if (idx >= 0)
    {
        pts[(size_t) idx].y = c.y;
        pts[(size_t) idx].type = ShapeCurve::SegmentType::Step;
    }
    else
    {
        pts.push_back(ShapeCurve::Point { column, c.y, 0.0, 0.0, 0.0, 0.0, ShapeCurve::SegmentType::Step });
    }
    curveRef.setPointsLive(std::move(pts));
}

void CurveEditorComponent::deletePoint(int idx)
{
    const int count = (int) curveRef.getPoints().size();
    if (idx <= 0 || idx >= count - 1)
        return;

    curveRef.snapshot();
    auto pts = curveRef.getPoints();
    pts.erase(pts.begin() + idx);
    curveRef.setPointsLive(std::move(pts));
    selected = -1;
    repaint();
}

void CurveEditorComponent::paintScope(juce::Graphics& g) const
{
    // Señal de salida reciente, dibujada detrás de la curva.
    auto area = plotArea();
    const int write = scopeRef.write.load(std::memory_order_acquire);
    const int size = (int) ShaperBloxProcessor::ScopeBuffer::kSize;
    const int width = juce::jmax(2, (int) area.getWidth());
    const float centreY = area.getCentreY();
    const float halfH = area.getHeight() * 0.5f;

    juce::Path wave;
    for (int x = 0; x < width; ++x)
    {
        const int offset = (x * scopeWindow) / width;
        int idx = (write - scopeWindow + offset) % size;
        if (idx < 0) idx += size;
        float v = scopeRef.data[(size_t) idx].load(std::memory_order_relaxed);
        if (!std::isfinite(v)) v = 0.0f;
        const float py = centreY - juce::jlimit(-1.0f, 1.0f, v) * halfH;
        const float px = area.getX() + (float) x;
        if (x == 0) wave.startNewSubPath(px, py); else wave.lineTo(px, py);
    }

    g.setColour(scopeColour);
    g.strokePath(wave, juce::PathStrokeType(1.0f));
}

void CurveEditorComponent::paint(juce::Graphics& g)
{
    g.fillAll(bgColour);
    auto area = plotArea();

    g.setColour(gridColour);
    for (int i = 1; i < 4; ++i)
    {
        g.drawVerticalLine((int) (area.getX() + area.getWidth() * i / 4.0f), area.getY(), area.getBottom());
        g.drawHorizontalLine((int) (area.getY() + area.getHeight() * i / 4.0f), area.getX(), area.getRight());
    }

    if (tool == Tool::Step)
    {
        g.setColour(gridColour.brighter(0.25f));
        for (int i = 1; i < gridDivisions; ++i)
            g.drawVerticalLine((int) (area.getX() + area.getWidth() * i / (float) gridDivisions), area.getY(), area.getBottom());
    }

    paintScope(g);

    // Curva muestreada: lo dibujado es exactamente lo que evalúa el procesador.
    juce::Path path;
    const int steps = juce::jmax(2, (int) area.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double phase = (double) i / steps;
        auto p = toLocal(phase, curveRef.evaluate(phase));
        if (i == 0) path.startNewSubPath(p); else path.lineTo(p);
    }
    g.setColour(curveColour);
    g.strokePath(path, juce::PathStrokeType(2.0f));

    const auto& pts = curveRef.getPoints();

    // Handles Bézier del punto seleccionado.
    if (selected >= 0 && selected + 1 < (int) pts.size()
        && pts[(size_t) selected].type == ShapeCurve::SegmentType::Bezier)
    {
        const auto& s = pts[(size_t) selected];
        const auto& n = pts[(size_t) selected + 1];
        auto handleOut = toLocal(s.x + s.cx1, s.y + s.cy1);
        auto handleIn = toLocal(n.x + n.cx2, n.y + n.cy2);
        g.setColour(handleColour.withAlpha(0.6f));
        g.drawLine({ toLocal(s.x, s.y), handleOut }, 1.0f);
        g.drawLine({ toLocal(n.x, n.y), handleIn }, 1.0f);
        g.fillEllipse(handleOut.x - 4.0f, handleOut.y - 4.0f, 8.0f, 8.0f);
        g.fillEllipse(handleIn.x - 4.0f, handleIn.y - 4.0f, 8.0f, 8.0f);
    }

    // Puntos de control.
    for (size_t i = 0; i < pts.size(); ++i)
    {
        auto c = toLocal(pts[i].x, pts[i].y);
        g.setColour((int) i == selected ? selColour : pointColour);
        g.fillEllipse(c.x - 4.5f, c.y - 4.5f, 9.0f, 9.0f);
    }
}

void CurveEditorComponent::mouseDown(const juce::MouseEvent& e)
{
    grabKeyboardFocus();

    if (tool == Tool::Free)
    {
        curveRef.snapshot();
        dragMode = Drag::Draw;
        drawAt(e.position);
        repaint();
        return;
    }

    if (e.mods.isPopupMenu())
    {
        deletePoint(hitPoint(e.position));
        return;
    }

    if (tool == Tool::Step)
    {
        curveRef.snapshot();
        dragMode = Drag::Step;
        stepAt(e.position);
        repaint();
        return;
    }

    if (tool == Tool::Curve)
    {
        if (const int h = hitHandle(e.position); h >= 0)
        {
            curveRef.snapshot();
            dragMode = Drag::Handle;
            dragIndex = h;
            selected = h;
            return;
        }
    }

    if (const int idx = hitPoint(e.position); idx >= 0)
    {
        curveRef.snapshot();
        selected = idx;

        // En la herramienta Curve, el segmento que sale del punto pasa a ser Bézier.
        auto pts = curveRef.getPoints();
        if (tool == Tool::Curve && idx < (int) pts.size() - 1 && pts[(size_t) idx].type != ShapeCurve::SegmentType::Bezier)
        {
            pts[(size_t) idx].type = ShapeCurve::SegmentType::Bezier;
            curveRef.setPointsLive(std::move(pts));
        }

        dragMode = Drag::Point;
        dragIndex = idx;
        repaint();
        return;
    }

    // Clic en vacío: añade un punto y lo arrastra.
    curveRef.snapshot();
    addPointAt(e.position);
    selected = hitPoint(e.position);
    dragMode = Drag::Point;
    dragIndex = selected;
    repaint();
}

void CurveEditorComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (dragMode == Drag::Draw)
    {
        drawAt(e.position);
        repaint();
        return;
    }

    if (dragMode == Drag::Step)
    {
        stepAt(e.position);
        repaint();
        return;
    }

    auto pts = curveRef.getPoints();
    if (dragMode == Drag::Point && dragIndex >= 0 && dragIndex < (int) pts.size())
    {
        auto& pt = pts[(size_t) dragIndex];
        auto c = toCurve(e.position);
        // Los extremos conservan su x (0 y 1); los demás se mueven en el tiempo y en la vertical.
        if (dragIndex != 0 && dragIndex != (int) pts.size() - 1)
            pt.x = c.x;
        pt.y = c.y;
    }
    else if (dragMode == Drag::Handle && dragIndex >= 0 && dragIndex < (int) pts.size())
    {
        auto& pt = pts[(size_t) dragIndex];
        auto c = toCurve(e.position);
        pt.cx1 = c.x - pt.x;
        pt.cy1 = c.y - pt.y;
    }
    else
    {
        return;
    }

    curveRef.setPointsLive(std::move(pts));
    repaint();
}

void CurveEditorComponent::mouseUp(const juce::MouseEvent&)
{
    dragMode = Drag::None;
    dragIndex = -1;
}

void CurveEditorComponent::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    // Tensión: con la herramienta Curve, la rueda sube o baja el handle del segmento seleccionado.
    if (tool != Tool::Curve || selected < 0)
        return;

    auto pts = curveRef.getPoints();
    if (selected + 1 >= (int) pts.size())
        return;

    auto& a = pts[(size_t) selected];
    auto& b = pts[(size_t) selected + 1];
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    if (a.type != ShapeCurve::SegmentType::Bezier || std::abs(dy) < 1e-4 || dx <= 0.0)
        return;

    // t = 0.5 es una S simétrica; t < 0.5 curva cóncava y t > 0.5 curva convexa.
    const double t = juce::jlimit(-0.5, 1.5, a.cy1 / dy + wheel.deltaY * 0.3);

    curveRef.snapshot();
    a.cx1 = dx / 3.0;
    a.cy1 = dy * t;
    b.cx2 = -dx / 3.0;
    b.cy2 = -dy * t;

    curveRef.setPointsLive(std::move(pts));
    repaint();
}

// ============================ ModuleTab ============================

namespace
{
    // Prefijo de parámetros del seguidor de envolvente según el nombre de la pestaña.
    juce::String envPrefixFor(const juce::String& name)
    {
        static const char* const names[] = { "Volume", "Filter", "Drive", "Crush", "Pitch",
                                             "Reverb", "Pan", "Width", "Liquid", "Time", "Noise" };
        for (int m = 0; m < (int) ShaperBloxProcessor::NumModules; ++m)
            if (name == names[m])
                return ShaperBloxProcessor::envPrefix(m);
        return {};
    }
}

ModuleTab::ModuleTab(ShaperBloxProcessor& p, ShapeCurve& curve, const juce::String& name,
                     const std::vector<Control>& controls)
    : processor(p), curveRef(curve), curveEditor(curve, p.scope)
{
    // Controles del seguidor de envolvente, comunes a todos los módulos.
    auto allControls = controls;
    const auto prefix = envPrefixFor(name);
    // Temporización y disparo propios de este módulo.
    allControls.push_back({ "Time", prefix + "TMode", true, { "Hz", "Sync BPM" } });
    allControls.push_back({ "Division", prefix + "Div", true, { "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" } });
    allControls.push_back({ "Rate (Hz)", prefix + "Rate", false, {} });
    allControls.push_back({ "Env mode", prefix + "EMode", true, { "Off", "Follow", "Duck" } });
    allControls.push_back({ "Attack", prefix + "Atk", false, {} });
    allControls.push_back({ "Hold", prefix + "Hold", false, {} });
    allControls.push_back({ "Release", prefix + "Rel", false, {} });
    allControls.push_back({ "Threshold", prefix + "Thr", false, {} });
    allControls.push_back({ "Sensitivity", prefix + "Sens", false, {} });
    allControls.push_back({ "Env amount", prefix + "EAmt", false, {} });

    // Interruptor de activación del módulo.
    addAndMakeVisible(onButton);
    onAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, prefix + "On", onButton);
    addAndMakeVisible(curveEditor);

    for (auto* b : { &undoButton, &redoButton, &copyButton, &pasteButton, &randomButton, &duplicateButton, &pointButton, &curveButton, &stepButton, &freeButton })
        addAndMakeVisible(*b);

    undoButton.onClick = [this] { undo(); };
    addAndMakeVisible(resetButton);
    resetButton.setTooltip("Reinicia el visualizador y el procesado (silencia colas, feedback y estados internos)");
    resetButton.onClick = [this] { processor.requestReset(); curveEditor.repaint(); };
    redoButton.onClick = [this] { redo(); };
    copyButton.onClick = [this] { copy(); };
    pasteButton.onClick = [this] { paste(); };
    randomButton.onClick = [this] { randomize(); };
    duplicateButton.onClick = [this] { curveRef.duplicateCycle(); curveEditor.repaint(); };

    for (auto* b : { &pointButton, &curveButton, &stepButton, &freeButton })
    {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(1);
    }
    pointButton.setToggleState(true, juce::dontSendNotification);
    pointButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Point); };
    curveButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Curve); };
    stepButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Step); };
    freeButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Free); };

    for (int i = 0; i < ShapeCurve::getNumPresets(); ++i)
        presetBox.addItem(ShapeCurve::getPresetName(i), i + 1);
    presetBox.setSelectedId(1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        curveRef.loadPreset(presetBox.getSelectedId() - 1); // guarda historial internamente
        curveEditor.repaint();
    };
    addAndMakeVisible(presetBox);

    segmentBox.addItem("Line", 1);
    segmentBox.addItem("Step", 2);
    segmentBox.addItem("Bezier", 3);
    segmentBox.setTextWhenNothingSelected("Segment");
    segmentBox.onChange = [this]
    {
        curveEditor.setSelectedSegmentType((ShapeCurve::SegmentType) (segmentBox.getSelectedId() - 1));
    };
    addAndMakeVisible(segmentBox);

    // Controles propios del módulo.
    for (const auto& c : allControls)
    {
        Row row;
        row.label = std::make_unique<juce::Label>();
        row.label->setText(c.label, juce::dontSendNotification);
        row.label->setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(*row.label);

        if (c.isCombo)
        {
            row.combo = std::make_unique<juce::ComboBox>();
            row.combo->addItemList(c.comboItems, 1);
            addAndMakeVisible(*row.combo);
            row.comboAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
                processor.apvts, c.paramId, *row.combo);
        }
        else
        {
            row.slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
            row.slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 18);
            addAndMakeVisible(*row.slider);
            row.sliderAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                processor.apvts, c.paramId, *row.slider);
        }
        rows.push_back(std::move(row));
    }
}

void ModuleTab::undo()
{
    if (curveRef.undo()) curveEditor.repaint();
}

void ModuleTab::redo()
{
    if (curveRef.redo()) curveEditor.repaint();
}

void ModuleTab::copy()
{
    juce::SystemClipboard::copyTextToClipboard(curveRef.serialize());
}

void ModuleTab::paste()
{
    if (curveRef.deserialize(juce::SystemClipboard::getTextFromClipboard()))
        curveEditor.repaint();
}

void ModuleTab::randomize()
{
    juce::Random rng;
    curveRef.randomize(rng);
    curveEditor.repaint();
}

void ModuleTab::resized()
{
    auto area = getLocalBounds().reduced(10);

    // Barra de herramientas de la curva.
    auto top = area.removeFromTop(30);
    auto place = [&top](juce::Component& c, int w) { c.setBounds(top.removeFromLeft(w).reduced(2)); };
    place(undoButton, 60);
    place(redoButton, 60);
    place(copyButton, 60);
    place(pasteButton, 60);
    place(randomButton, 70);
    place(duplicateButton, 60);
    place(pointButton, 56);
    place(curveButton, 56);
    place(stepButton, 56);
    place(freeButton, 56);
    place(onButton, 50);
    top.removeFromLeft(10);
    place(presetBox, 130);
    place(segmentBox, 100);

    // Lienzo.
    auto curveArea = area.removeFromTop(280).reduced(0, 4);
    curveEditor.setBounds(curveArea);
    resetButton.setBounds(curveArea.getRight() - 68, curveArea.getY() + 6, 62, 22);

    // Controles del módulo: dos por fila.
    const int perRow = 2;
    for (size_t i = 0; i < rows.size(); i += perRow)
    {
        auto row = area.removeFromTop(30);
        for (size_t j = 0; j < (size_t) perRow && i + j < rows.size(); ++j)
        {
            auto cell = row.removeFromLeft(row.getWidth() / (perRow - (int) j));
            auto& r = rows[i + j];
            r.label->setBounds(cell.removeFromLeft(90));
            if (r.slider) r.slider->setBounds(cell.reduced(4, 2));
            if (r.combo)  r.combo->setBounds(cell.reduced(4, 2));
        }
    }
}

// ============================ ShaperBloxEditor ============================

namespace
{
    const char* const kEffectNames[] = { "Volume", "Filter", "Drive", "Crush", "Pitch", "Reverb",
                                         "Pan", "Width", "Liquid", "Time", "Noise" };
    const juce::uint32 kEffectColours[] = { 0xffffd94a, 0xff6fb6ff, 0xffe0604c, 0xff8a7cff, 0xffc76bff,
                                            0xff5fd38a, 0xffffa94d, 0xff4dd0e1, 0xff4fc3f7, 0xffb0bec5, 0xffa1887f };
}

class RackBar : public juce::Component
{
public:
    explicit RackBar(ShaperBloxProcessor& p) : processor(p) {}

    // Se llama al pulsar un efecto del rack.
    std::function<void(int)> onSelect;

    void setSelected(int module)
    {
        selected = module;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff17171b));
        const auto items = visibleItems();

        for (int slot = 0; slot < (int) items.size(); ++slot)
        {
            const int m = items[(size_t) slot];
            const bool isSelected = m == selected;

            g.setColour(juce::Colour(kEffectColours[m]).withAlpha(isSelected ? 0.95f : 0.35f));
            g.fillRoundedRectangle(chipRect(slot).toFloat(), 6.0f);

            g.setColour(isSelected ? juce::Colours::black : juce::Colours::white);
            g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
            g.drawText(kEffectNames[m], chipRect(slot), juce::Justification::centred);
        }

        if (items.empty())
        {
            g.setColour(juce::Colours::grey);
            g.setFont(juce::FontOptions(13.0f));
            g.drawText("Rack vacío: pulsa + Add effect", getLocalBounds(), juce::Justification::centredLeft);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto items = visibleItems();
        const int slot = slotAt(e.x, (int) items.size());
        if (slot < 0)
            return;

        dragging = items[(size_t) slot];
        if (onSelect)
            onSelect(dragging);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragging < 0)
            return;

        const auto items = visibleItems();
        const int slot = slotAt(e.x, (int) items.size());
        if (slot < 0)
            return;

        const int target = items[(size_t) slot];
        if (target == dragging)
            return;

        // El efecto arrastrado ocupa la posición que tiene el destino en la cadena.
        const auto order = processor.getChainOrder();
        int position = 0;
        for (int i = 0; i < (int) order.size(); ++i)
        {
            if (order[(size_t) i] == target)
            {
                position = i;
                break;
            }
        }
        processor.moveEffectTo(dragging, position);
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        dragging = -1;
    }

private:
    static constexpr int chipWidth = 100;
    static constexpr int chipGap = 6;

    ShaperBloxProcessor& processor;
    int selected = -1;
    int dragging = -1;

    // Efectos añadidos, en el orden de procesado.
    std::vector<int> visibleItems()
    {
        std::vector<int> items;
        for (const int m : processor.getChainOrder())
            if (processor.isEffectAdded(m))
                items.push_back(m);
        return items;
    }

    juce::Rectangle<int> chipRect(int slot) const
    {
        return { 6 + slot * (chipWidth + chipGap), 4, chipWidth, getHeight() - 8 };
    }

    int slotAt(int x, int count) const
    {
        if (x < 6)
            return -1;
        const int slot = (x - 6) / (chipWidth + chipGap);
        return slot < count ? slot : -1;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackBar)
};

ShaperBloxEditor::ShaperBloxEditor(ShaperBloxProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setSize(860, 900);
    setWantsKeyboardFocus(true);

    // ---- Temporización global ----
    auto addSlider = [this](juce::Slider& s, juce::Label& l, const juce::String& name)
    {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 18);
        addAndMakeVisible(s);
        l.setText(name, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };
    auto addCombo = [this](juce::ComboBox& c, juce::Label& l, const juce::String& name)
    {
        addAndMakeVisible(c);
        l.setText(name, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };

    addSlider(thresholdSlider, thresholdLabel, "Trig threshold");
    addCombo(triggerBox, triggerLabel, "Trigger");
    triggerBox.addItem("Free", 1);
    triggerBox.addItem("MIDI", 2);
    triggerBox.addItem("Audio", 3);
    thresholdAtt = std::make_unique<SliderAtt>(processor.apvts, "threshold", thresholdSlider);
    triggerAtt   = std::make_unique<ComboAtt>(processor.apvts, "trigger", triggerBox);

    addSlider(offsetSlider, offsetLabel, "Offset");
    addSlider(phaseSlider, phaseLabel, "Phase");
    addSlider(smoothSlider, smoothLabel, "Smooth");
    offsetAtt    = std::make_unique<SliderAtt>(processor.apvts, "offset", offsetSlider);
    phaseAtt     = std::make_unique<SliderAtt>(processor.apvts, "phase", phaseSlider);
    smoothAtt    = std::make_unique<SliderAtt>(processor.apvts, "smooth", smoothSlider);

    // ---- Ganancias, mezcla maestra, compresor, CPU y presets ----
    addSlider(inGainSlider, inGainLabel, "Input");
    addSlider(outGainSlider, outGainLabel, "Output");
    addSlider(masterMixSlider, masterMixLabel, "Dry/Wet");
    addSlider(compThrSlider, compThrLabel, "Thr");
    addSlider(compRatioSlider, compRatioLabel, "Ratio");
    addSlider(compAtkSlider, compAtkLabel, "Atk");
    addSlider(compRelSlider, compRelLabel, "Rel");
    addSlider(compMakeupSlider, compMakeupLabel, "Makeup");
    addAndMakeVisible(compOnButton);
    addAndMakeVisible(acOnButton);
    addCombo(acModeBox, acModeLabel, "Smoothing");
    acModeBox.addItemList({ "Low", "Medium", "High", "Custom" }, 1);
    addSlider(acMsSlider, acMsLabel, "Custom ms");
    addCombo(factoryBox, factoryLabel, "Factory");
    for (int i = 0; i < ShaperBloxProcessor::getNumFactoryPresets(); ++i)
        factoryBox.addItem(ShaperBloxProcessor::getFactoryPresetName(i), i + 1);
    factoryBox.setTextWhenNothingSelected("Choose");
    factoryBox.onChange = [this]
    {
        const int id = factoryBox.getSelectedId();
        if (id > 0)
        {
            processor.loadFactoryPreset(id - 1);
            factoryBox.setSelectedId(0, juce::dontSendNotification);
            syncTabs();
        }
    };
    addAndMakeVisible(cpuLabel);
    cpuLabel.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible(saveButton);
    addAndMakeVisible(loadButton);
    saveButton.onClick = [this] { savePreset(); };
    loadButton.onClick = [this] { loadPreset(); };

    inGainAtt     = std::make_unique<SliderAtt>(processor.apvts, "inGain", inGainSlider);
    outGainAtt    = std::make_unique<SliderAtt>(processor.apvts, "outGain", outGainSlider);
    masterMixAtt  = std::make_unique<SliderAtt>(processor.apvts, "masterMix", masterMixSlider);
    compThrAtt    = std::make_unique<SliderAtt>(processor.apvts, "compThr", compThrSlider);
    compRatioAtt  = std::make_unique<SliderAtt>(processor.apvts, "compRatio", compRatioSlider);
    compAtkAtt    = std::make_unique<SliderAtt>(processor.apvts, "compAtk", compAtkSlider);
    compRelAtt    = std::make_unique<SliderAtt>(processor.apvts, "compRel", compRelSlider);
    compMakeupAtt = std::make_unique<SliderAtt>(processor.apvts, "compMakeup", compMakeupSlider);
    compOnAtt     = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, "compOn", compOnButton);
    acOnAtt       = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.apvts, "acOn", acOnButton);
    acModeAtt     = std::make_unique<ComboAtt>(processor.apvts, "acMode", acModeBox);
    acMsAtt       = std::make_unique<SliderAtt>(processor.apvts, "acMs", acMsSlider);

    startTimerHz(4);

    // Pestañas del rack: solo existen los efectos añadidos.
    addButton.onClick = [this] { showAddMenu(); };
    removeButton.onClick = [this] { removeCurrentEffect(); };
    addAndMakeVisible(addButton);
    addAndMakeVisible(removeButton);

    rackBar = std::make_unique<RackBar>(processor);
    addAndMakeVisible(*rackBar);
    rackBar->onSelect = [this](int m) { selectModule(m); };
    syncTabs();

}

std::unique_ptr<ModuleTab> ShaperBloxEditor::createModuleTab(int m)
{
    using Ctl = ModuleTab::Control;
    auto slider = [](juce::String label, juce::String id) { return Ctl { label, id, false, {} }; };
    auto combo = [](juce::String label, juce::String id, juce::StringArray items) { return Ctl { label, id, true, items }; };

    std::vector<Ctl> c;
    switch (m)
    {
        case ShaperBloxProcessor::Volume:
            c = { slider("Depth", "amount"), slider("Mix", "mix") }; break;
        case ShaperBloxProcessor::Filter:
            c = { combo("Type", "filterType", { "Low-pass", "High-pass", "Band-pass", "Notch" }),
                  slider("Cutoff base", "filterBase"), slider("Cutoff depth", "filterDepth"),
                  slider("Resonance", "filterRes"), slider("Mix", "filterMix") }; break;
        case ShaperBloxProcessor::Drive:
            c = { combo("Type", "driveType", { "Soft", "Hard clip", "Wavefold", "Saturate" }),
                  slider("Base", "driveBase"), slider("Depth", "driveDepth"), slider("Mix", "driveMix") }; break;
        case ShaperBloxProcessor::Crush:
            c = { combo("Mode", "crushMode", { "Bits", "Rate", "Both" }),
                  slider("Base", "crushBase"), slider("Depth", "crushDepth"), slider("Mix", "crushMix") }; break;
        case ShaperBloxProcessor::Pitch:
            c = { slider("Base (0.5 = 0 st)", "pitchBase"), slider("Depth", "pitchDepth"), slider("Mix", "pitchMix") }; break;
        case ShaperBloxProcessor::Reverb:
            c = { slider("Decay base", "revBase"), slider("Decay depth", "revDepth"), slider("Mix", "revMix") }; break;
        case ShaperBloxProcessor::Pan:
            c = { slider("Base (0.5 = centro)", "panBase"), slider("Depth", "panDepth"),
                  slider("Haas amount", "panHaas"), slider("Mix", "panMix") }; break;
        case ShaperBloxProcessor::Width:
            c = { slider("Base (0.5 = 1x)", "widthBase"), slider("Depth", "widthDepth"), slider("Mix", "widthMix") }; break;
        case ShaperBloxProcessor::LiquidShaper:
            c = { combo("Type", "liqType", { "Phaser", "Flanger" }), slider("Base", "liqBase"),
                  slider("Depth", "liqDepth"), slider("Feedback", "liqFeedback"), slider("Mix", "liqMix") }; break;
        case ShaperBloxProcessor::TimeShaper:
            c = { combo("Mode", "tmMode", { "Stutter", "Reverse", "Tape-stop", "Scratch", "Half-time" }),
                  slider("Base", "tmBase"), slider("Depth", "tmDepth"), slider("Slice", "tmSlice"), slider("Mix", "tmMix") }; break;
        case ShaperBloxProcessor::NoiseShaper:
            c = { combo("Type", "nzType", { "White", "Pink", "Vinyl", "Hiss" }), slider("Base", "nzBase"),
                  slider("Depth", "nzDepth"), slider("Amount", "nzMix") }; break;
        default: break;
    }

    return std::make_unique<ModuleTab>(processor, processor.curves[(size_t) m], kEffectNames[m], c);
}

void ShaperBloxEditor::selectModule(int m)
{
    selectedModule = m;
    for (int i = 0; i < (int) ShaperBloxProcessor::NumModules; ++i)
        if (moduleTabs[(size_t) i] != nullptr)
            moduleTabs[(size_t) i]->setVisible(i == m);

    if (rackBar != nullptr)
        rackBar->setSelected(m);
}

void ShaperBloxEditor::syncTabs()
{
    for (int m = 0; m < (int) ShaperBloxProcessor::NumModules; ++m)
    {
        auto& slot = moduleTabs[(size_t) m];
        const bool wanted = processor.isEffectAdded(m);

        if (wanted && slot == nullptr)
        {
            slot = createModuleTab(m);
            addAndMakeVisible(*slot);
            slot->setVisible(false);
        }
        else if (!wanted && slot != nullptr)
        {
            if (selectedModule == m)
                selectedModule = -1;
            slot.reset();
        }
    }

    if (selectedModule < 0 || ! processor.isEffectAdded(selectedModule))
    {
        int first = -1;
        for (int m = 0; m < (int) ShaperBloxProcessor::NumModules; ++m)
            if (moduleTabs[(size_t) m] != nullptr)
            {
                first = m;
                break;
            }
        selectModule(first);
    }
    else
    {
        selectModule(selectedModule);
    }

    if (rackBar != nullptr)
        rackBar->repaint();
    resized();
}

void ShaperBloxEditor::showAddMenu()
{
    juce::PopupMenu menu;
    for (int m = 0; m < (int) ShaperBloxProcessor::NumModules; ++m)
        if (! processor.isEffectAdded(m))
            menu.addItem(m + 1, kEffectNames[m]);

    if (menu.getNumItems() == 0)
        return;

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addButton),
        [this](int result)
        {
            if (result <= 0)
                return;

            const int m = result - 1;
            processor.setEffectAdded(m, true);
            syncTabs();
            selectModule(m);
        });
}

void ShaperBloxEditor::removeCurrentEffect()
{
    if (selectedModule < 0)
        return;

    processor.setEffectAdded(selectedModule, false);
    syncTabs();
}

ShaperBloxEditor::~ShaperBloxEditor()
{
    stopTimer();
}

void ShaperBloxEditor::timerCallback()
{
    const int percent = juce::roundToInt(processor.getCpuLoad() * 100.0f);
    cpuLabel.setText("CPU " + juce::String(percent) + "%", juce::dontSendNotification);
}

void ShaperBloxEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser>("Guardar preset de ShaperBlox",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MiPreset.shbx"),
        "*.shbx");

    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file == juce::File{})
                return;

            juce::MemoryBlock data;
            processor.getStateInformation(data);
            file.replaceWithData(data.getData(), data.getSize());
        });
}

void ShaperBloxEditor::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser>("Cargar preset de ShaperBlox",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.shbx");

    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file == juce::File{})
                return;

            juce::MemoryBlock data;
            if (file.loadFileAsData(data))
            {
                processor.setStateInformation(data.getData(), (int) data.getSize());
                syncTabs();
                repaint();
            }
        });
}

void ShaperBloxEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff141416));
    g.setColour(juce::Colour(0xffffd94a));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("ShaperBlox", 12, 6, 200, 26, juce::Justification::left);
    g.setColour(juce::Colours::grey);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("Modulación gráfica", 12, 30, 300, 16, juce::Justification::left);
}

void ShaperBloxEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(40);

    // Botones del rack, en la cabecera.
    addButton.setBounds(getWidth() - 12 - 150, 8, 150, 26);
    removeButton.setBounds(getWidth() - 12 - 310, 8, 150, 26);

    if (rackBar != nullptr)
        rackBar->setBounds(area.removeFromTop(34).reduced(0, 2));

    // Fila global: ganancias, CPU y presets.
    auto rg = area.removeFromTop(30);
    auto cell = [](juce::Rectangle<int>& r, juce::Label& l, juce::Component& c, int w)
    {
        auto box = r.removeFromLeft(w);
        l.setBounds(box.removeFromLeft(56));
        c.setBounds(box.reduced(2, 2));
    };
    cell(rg, inGainLabel, inGainSlider, 150);
    cell(rg, outGainLabel, outGainSlider, 150);
    cell(rg, masterMixLabel, masterMixSlider, 150);
    cpuLabel.setBounds(rg.removeFromLeft(90));
    saveButton.setBounds(rg.removeFromLeft(110).reduced(2));
    loadButton.setBounds(rg.removeFromLeft(110).reduced(2));

    // Fila del compresor.
    auto rc = area.removeFromTop(30);
    compOnButton.setBounds(rc.removeFromLeft(120).reduced(2));
    cell(rc, compThrLabel, compThrSlider, 140);
    cell(rc, compRatioLabel, compRatioSlider, 140);
    cell(rc, compAtkLabel, compAtkSlider, 140);
    cell(rc, compRelLabel, compRelSlider, 140);
    cell(rc, compMakeupLabel, compMakeupSlider, 140);
    area.removeFromTop(4);

    // Fila del Anti-Click.
    auto ra = area.removeFromTop(30);
    acOnButton.setBounds(ra.removeFromLeft(120).reduced(2));
    cell(ra, acModeLabel, acModeBox, 180);
    cell(ra, acMsLabel, acMsSlider, 180);
    cell(ra, factoryLabel, factoryBox, 220);
    area.removeFromTop(4);

    // Disparo común (Trigger y umbral). Sync, división y Rate van en cada pestaña.
    auto r1 = area.removeFromTop(30);
    auto place = [](juce::Rectangle<int>& r, juce::Component& c, int w) { c.setBounds(r.removeFromLeft(w).reduced(4, 2)); };
    place(r1, triggerBox, 140);
    place(r1, thresholdSlider, 200);

    // Offset, Phase y Smooth.
    auto r2 = area.removeFromTop(30);
    place(r2, offsetSlider, 260);
    place(r2, phaseSlider, 260);
    place(r2, smoothSlider, 300);

    area.removeFromTop(6);
    for (auto& tab : moduleTabs)
        if (tab != nullptr)
            tab->setBounds(area);
}

ModuleTab* ShaperBloxEditor::activeTab() const
{
    return selectedModule >= 0 ? moduleTabs[(size_t) selectedModule].get() : nullptr;
}

bool ShaperBloxEditor::keyPressed(const juce::KeyPress& key)
{
    auto* tab = activeTab();
    if (tab == nullptr)
        return false;

    const auto mods = key.getModifiers();
    if (!mods.isCommandDown())
        return false;

    const auto c = key.getTextCharacter();
    if (c == 'z' && !mods.isShiftDown()) { tab->undo(); return true; }
    if ((c == 'z' && mods.isShiftDown()) || c == 'y') { tab->redo(); return true; }
    if (c == 'c') { tab->copy(); return true; }
    if (c == 'v') { tab->paste(); return true; }
    return false;
}
