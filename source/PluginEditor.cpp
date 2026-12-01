#include "PluginEditor.h"

namespace
{
    const juce::Colour bgColour    { 0xff1c1c20 };
    const juce::Colour gridColour  { 0xff2e2e35 };
    const juce::Colour curveColour { 0xffffd94a };
    const juce::Colour pointColour { 0xffffffff };
    const juce::Colour handleColour{ 0xff8ab4ff };
    const juce::Colour selColour   { 0xffff8a3d };
    constexpr float hitRadius = 9.0f;
}

// ============================ CurveEditorComponent ============================

CurveEditorComponent::CurveEditorComponent(ShapeCurve& c) : curveRef(c)
{
    setWantsKeyboardFocus(true);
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
        auto h = toLocal(pts[i].x + pts[i].cx1, pts[i].y + pts[i].cy1);
        if (h.getDistanceFrom(p) < hitRadius)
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
    pts.push_back({ c.x, c.y });
    curveRef.setPointsLive(std::move(pts));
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

    // Curva muestreada: lo que se dibuja es exactamente lo que evalúa el procesador.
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

    // Handles Bézier del punto seleccionado.
    const auto& pts = curveRef.getPoints();
    if (selected >= 0 && selected + 1 < (int) pts.size() && pts[(size_t) selected].type == ShapeCurve::SegmentType::Bezier)
    {
        const auto& s = pts[(size_t) selected];
        const auto& n = pts[(size_t) selected + 1];
        auto origin = toLocal(s.x, s.y);
        auto handleOut = toLocal(s.x + s.cx1, s.y + s.cy1);
        auto handleIn = toLocal(n.x + n.cx2, n.y + n.cy2);
        g.setColour(handleColour.withAlpha(0.6f));
        g.drawLine({ origin, handleOut }, 1.0f);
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

    if (tool == Tool::Draw)
    {
        curveRef.snapshot();
        dragMode = Drag::Draw;
        drawAt(e.position);
        repaint();
        return;
    }

    if (e.mods.isPopupMenu())
    {
        const int idx = hitPoint(e.position);
        const int count = (int) curveRef.getPoints().size();
        if (idx > 0 && idx < count - 1)
        {
            curveRef.snapshot();
            auto pts = curveRef.getPoints();
            pts.erase(pts.begin() + idx);
            curveRef.setPointsLive(std::move(pts));
            selected = -1;
            repaint();
        }
        return;
    }

    // Handle Bézier antes que el punto.
    if (const int h = hitHandle(e.position); h >= 0)
    {
        curveRef.snapshot();
        dragMode = Drag::Handle;
        dragIndex = h;
        selected = h;
        return;
    }

    if (const int idx = hitPoint(e.position); idx >= 0)
    {
        selected = idx;
        if (e.getNumberOfClicks() == 2)
        {
            // Doble clic sobre un punto: no hace nada extra por ahora.
            repaint();
            return;
        }
        curveRef.snapshot();
        dragMode = Drag::Point;
        dragIndex = idx;
        repaint();
        return;
    }

    // Doble clic en vacío: añade un punto.
    if (e.getNumberOfClicks() == 2)
    {
        curveRef.snapshot();
        drawAt(e.position);
        selected = hitPoint(e.position);
        repaint();
    }
    else
    {
        selected = -1;
        repaint();
    }
}

void CurveEditorComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (dragMode == Drag::Draw)
    {
        drawAt(e.position);
        repaint();
        return;
    }

    auto pts = curveRef.getPoints();
    if (dragMode == Drag::Point && dragIndex >= 0 && dragIndex < (int) pts.size())
    {
        auto& pt = pts[(size_t) dragIndex];
        auto c = toCurve(e.position);
        // Los extremos conservan su x (0 y 1).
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

// ============================ ShaperBloxEditor ============================

ShaperBloxEditor::ShaperBloxEditor(ShaperBloxProcessor& p)
    : AudioProcessorEditor(&p), processor(p), curveEditor(p.volumeCurve)
{
    setSize(820, 600);
    setWantsKeyboardFocus(true);

    addAndMakeVisible(curveEditor);

    // ---- Barra superior ----
    for (auto* b : { &undoButton, &redoButton, &copyButton, &pasteButton, &randomButton, &selectButton, &drawButton })
        addAndMakeVisible(*b);

    undoButton.onClick = [this] { doUndo(); };
    redoButton.onClick = [this] { doRedo(); };
    copyButton.onClick = [this] { doCopy(); };
    pasteButton.onClick = [this] { doPaste(); };
    randomButton.onClick = [this] { doRandom(); };

    selectButton.setClickingTogglesState(true);
    drawButton.setClickingTogglesState(true);
    selectButton.setRadioGroupId(1);
    drawButton.setRadioGroupId(1);
    selectButton.setToggleState(true, juce::dontSendNotification);
    selectButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Select); };
    drawButton.onClick = [this] { curveEditor.setTool(CurveEditorComponent::Tool::Draw); };

    for (int i = 0; i < ShapeCurve::getNumPresets(); ++i)
        presetBox.addItem(ShapeCurve::getPresetName(i), i + 1);
    presetBox.setSelectedId(1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        processor.volumeCurve.loadPreset(presetBox.getSelectedId() - 1); // guarda historial internamente
        curveEditor.repaint();
    };
    addAndMakeVisible(presetBox);

    segmentBox.addItem("Line", 1);
    segmentBox.addItem("Step", 2);
    segmentBox.addItem("Bezier", 3);
    segmentBox.setTextWhenNothingSelected("Segment");
    segmentBox.onChange = [this]
    {
        const auto type = (ShapeCurve::SegmentType) (segmentBox.getSelectedId() - 1);
        curveEditor.setSelectedSegmentType(type);
    };
    addAndMakeVisible(segmentBox);

    // ---- Controles con adjuntos a APVTS ----
    auto makeSlider = [this](juce::Slider& s, juce::Label& l, const juce::String& name)
    {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 18);
        addAndMakeVisible(s);
        l.setText(name, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };
    auto makeCombo = [this](juce::ComboBox& c, juce::Label& l, const juce::String& name)
    {
        addAndMakeVisible(c);
        l.setText(name, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };

    makeSlider(amountSlider, amountLabel, "Amount");
    makeSlider(offsetSlider, offsetLabel, "Offset");
    makeSlider(phaseSlider, phaseLabel, "Phase");
    makeSlider(mixSlider, mixLabel, "Mix");
    makeSlider(smoothSlider, smoothLabel, "Smooth");
    makeSlider(rateSlider, rateLabel, "Rate (Hz)");
    makeSlider(thresholdSlider, thresholdLabel, "Threshold");

    makeCombo(timeModeBox, timeModeLabel, "Time");
    makeCombo(divisionBox, divisionLabel, "Division");
    makeCombo(triggerBox, triggerLabel, "Trigger");

    timeModeBox.addItem("Hz", 1);
    timeModeBox.addItem("Sync BPM", 2);
    divisionBox.addItemList({ "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" }, 1);
    triggerBox.addItem("Free", 1);
    triggerBox.addItem("MIDI", 2);
    triggerBox.addItem("Audio", 3);

    amountAtt    = std::make_unique<SliderAtt>(processor.apvts, "amount", amountSlider);
    offsetAtt    = std::make_unique<SliderAtt>(processor.apvts, "offset", offsetSlider);
    phaseAtt     = std::make_unique<SliderAtt>(processor.apvts, "phase", phaseSlider);
    mixAtt       = std::make_unique<SliderAtt>(processor.apvts, "mix", mixSlider);
    smoothAtt    = std::make_unique<SliderAtt>(processor.apvts, "smooth", smoothSlider);
    rateAtt      = std::make_unique<SliderAtt>(processor.apvts, "rate", rateSlider);
    thresholdAtt = std::make_unique<SliderAtt>(processor.apvts, "threshold", thresholdSlider);
    timeModeAtt  = std::make_unique<ComboAtt>(processor.apvts, "timeMode", timeModeBox);
    divisionAtt  = std::make_unique<ComboAtt>(processor.apvts, "division", divisionBox);
    triggerAtt   = std::make_unique<ComboAtt>(processor.apvts, "trigger", triggerBox);
}

ShaperBloxEditor::~ShaperBloxEditor() = default;

void ShaperBloxEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff141416));
    g.setColour(juce::Colour(0xffffd94a));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("ShaperBlox", 12, 6, 200, 26, juce::Justification::left);
    g.setColour(juce::Colours::grey);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText("VolumeShaper", 12, 30, 200, 16, juce::Justification::left);
}

void ShaperBloxEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(26);

    // Barra superior: herramientas de curva.
    auto top = area.removeFromTop(28);
    auto place = [&top](juce::Component& c, int w) { c.setBounds(top.removeFromLeft(w).reduced(2)); };
    place(undoButton, 60);
    place(redoButton, 60);
    place(copyButton, 60);
    place(pasteButton, 60);
    place(randomButton, 70);
    place(selectButton, 60);
    place(drawButton, 60);
    top.removeFromLeft(10);
    place(presetBox, 130);
    place(segmentBox, 100);

    // Lienzo de la curva.
    curveEditor.setBounds(area.removeFromTop(300).reduced(0, 4));

    // Filas de controles.
    auto row1 = area.removeFromTop(30);
    const int w1 = row1.getWidth() / 4;
    auto cell = [](juce::Rectangle<int> r, juce::Label& l, juce::Component& c)
    {
        l.setBounds(r.removeFromLeft(78));
        c.setBounds(r);
    };
    cell(row1.removeFromLeft(w1), amountLabel, amountSlider);
    cell(row1.removeFromLeft(w1), offsetLabel, offsetSlider);
    cell(row1.removeFromLeft(w1), phaseLabel, phaseSlider);
    cell(row1, mixLabel, mixSlider);

    auto row2 = area.removeFromTop(30);
    const int w2 = row2.getWidth() / 4;
    cell(row2.removeFromLeft(w2), smoothLabel, smoothSlider);
    cell(row2.removeFromLeft(w2), rateLabel, rateSlider);
    cell(row2.removeFromLeft(w2), thresholdLabel, thresholdSlider);
    // Modo de tiempo
    auto timeCell = row2;
    timeModeLabel.setBounds(timeCell.removeFromLeft(78));
    timeModeBox.setBounds(timeCell.removeFromLeft(110));

    auto row3 = area.removeFromTop(30);
    divisionLabel.setBounds(row3.removeFromLeft(78));
    divisionBox.setBounds(row3.removeFromLeft(130));
    triggerLabel.setBounds(row3.removeFromLeft(78).translated(20, 0));
    triggerBox.setBounds(row3.removeFromLeft(130));
}

void ShaperBloxEditor::doUndo()
{
    if (processor.volumeCurve.undo()) curveEditor.repaint();
}

void ShaperBloxEditor::doRedo()
{
    if (processor.volumeCurve.redo()) curveEditor.repaint();
}

void ShaperBloxEditor::doCopy()
{
    juce::SystemClipboard::copyTextToClipboard(processor.volumeCurve.serialize());
}

void ShaperBloxEditor::doPaste()
{
    if (processor.volumeCurve.deserialize(juce::SystemClipboard::getTextFromClipboard()))
        curveEditor.repaint();
}

void ShaperBloxEditor::doRandom()
{
    juce::Random rng;
    processor.volumeCurve.randomize(rng);
    curveEditor.repaint();
}

bool ShaperBloxEditor::keyPressed(const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCommandDown())
    {
        if (key.getTextCharacter() == 'z' && !mods.isShiftDown()) { doUndo(); return true; }
        if (key.getTextCharacter() == 'z' && mods.isShiftDown())  { doRedo(); return true; }
        if (key.getTextCharacter() == 'y')                          { doRedo(); return true; }
        if (key.getTextCharacter() == 'c')                          { doCopy(); return true; }
        if (key.getTextCharacter() == 'v')                          { doPaste(); return true; }
    }
    return false;
}
