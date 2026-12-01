#include "PluginEditor.h"

namespace
{
    const juce::Colour bgColour     { 0xff1c1c20 };
    const juce::Colour gridColour   { 0xff2e2e35 };
    const juce::Colour curveColour  { 0xffffd94a };
    const juce::Colour pointColour  { 0xffffffff };
}

// ---------------- CurveEditorComponent ----------------

CurveEditorComponent::CurveEditorComponent(ShapeCurve& c) : curveRef(c) {}

juce::Point<float> CurveEditorComponent::toLocal(double x, double y) const
{
    auto b = getLocalBounds().toFloat().reduced(8.0f);
    return { b.getX() + (float) x * b.getWidth(),
             b.getBottom() - (float) y * b.getHeight() };
}

juce::Point<double> CurveEditorComponent::toCurve(juce::Point<float> p) const
{
    auto b = getLocalBounds().toFloat().reduced(8.0f);
    return { juce::jlimit(0.0, 1.0, (double) ((p.x - b.getX()) / b.getWidth())),
             juce::jlimit(0.0, 1.0, (double) ((b.getBottom() - p.y) / b.getHeight())) };
}

int CurveEditorComponent::hitTestPoint(juce::Point<float> p) const
{
    const auto& pts = curveRef.getPoints();
    for (size_t i = 0; i < pts.size(); ++i)
        if (toLocal(pts[i].x, pts[i].y).getDistanceFrom(p) < 8.0f)
            return (int) i;
    return -1;
}

void CurveEditorComponent::pushPoints(std::vector<ShapeCurve::Point> pts)
{
    curveRef.setPoints(std::move(pts));
    repaint();
}

void CurveEditorComponent::paint(juce::Graphics& g)
{
    g.fillAll(bgColour);

    g.setColour(gridColour);
    for (int i = 1; i < 4; ++i)
    {
        const float x = getWidth() * i / 4.0f;
        g.drawVerticalLine((int) x, 0.0f, (float) getHeight());
        const float y = getHeight() * i / 4.0f;
        g.drawHorizontalLine((int) y, 0.0f, (float) getWidth());
    }

    // Dibujo de la curva muestreada (refleja exactamente lo que evalúa el procesador).
    juce::Path path;
    const int steps = juce::jmax(2, getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double phase = (double) i / steps;
        auto p = toLocal(phase, curveRef.evaluate(phase));
        if (i == 0) path.startNewSubPath(p); else path.lineTo(p);
    }
    g.setColour(curveColour);
    g.strokePath(path, juce::PathStrokeType(2.0f));

    g.setColour(pointColour);
    for (auto& pt : curveRef.getPoints())
    {
        auto c = toLocal(pt.x, pt.y);
        g.fillEllipse(c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);
    }
}

void CurveEditorComponent::mouseDown(const juce::MouseEvent& e)
{
    draggedIndex = hitTestPoint(e.position);

    // Doble clic en lienzo vacío: añade un punto nuevo.
    if (draggedIndex < 0 && e.getNumberOfClicks() == 2)
    {
        auto pts = curveRef.getPoints();
        auto c = toCurve(e.position);
        pts.push_back({ c.x, c.y });
        pushPoints(std::move(pts));
        draggedIndex = hitTestPoint(e.position);
    }
}

void CurveEditorComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (draggedIndex < 0) return;

    auto pts = curveRef.getPoints();
    auto& pt = pts[(size_t) draggedIndex];
    auto c = toCurve(e.position);

    // Los extremos conservan su x (0 y 1); el resto puede moverse en x.
    if (draggedIndex != 0 && draggedIndex != (int) pts.size() - 1)
        pt.x = c.x;
    pt.y = c.y;

    pushPoints(std::move(pts));
}

void CurveEditorComponent::mouseUp(const juce::MouseEvent&)
{
    draggedIndex = -1;
}

// ---------------- ShaperBloxEditor ----------------

ShaperBloxEditor::ShaperBloxEditor(ShaperBloxProcessor& p)
    : AudioProcessorEditor(&p), processor(p), curveEditor(p.volumeCurve)
{
    setSize(720, 460);

    addAndMakeVisible(curveEditor);

    auto setupSlider = [this](juce::Slider& s, juce::Label& l, const juce::String& name)
    {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 18);
        addAndMakeVisible(s);
        l.setText(name, juce::dontSendNotification);
        l.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(l);
    };

    setupSlider(amountSlider, amountLabel, "Amount");
    setupSlider(lengthSlider, lengthLabel, "Length");
    setupSlider(offsetSlider, offsetLabel, "Offset");
    setupSlider(mixSlider,    mixLabel,    "Mix");

    amountAtt = std::make_unique<SliderAttachment>(processor.apvts, "amount", amountSlider);
    lengthAtt = std::make_unique<SliderAttachment>(processor.apvts, "length", lengthSlider);
    offsetAtt = std::make_unique<SliderAttachment>(processor.apvts, "offset", offsetSlider);
    mixAtt    = std::make_unique<SliderAttachment>(processor.apvts, "mix",    mixSlider);

    for (int i = 0; i < ShapeCurve::getNumPresets(); ++i)
        presetBox.addItem(ShapeCurve::getPresetName(i), i + 1);
    presetBox.setSelectedId(1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        processor.volumeCurve.loadPreset(presetBox.getSelectedId() - 1);
        curveEditor.repaint();
    };
    addAndMakeVisible(presetBox);
}

void ShaperBloxEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff141416));
    g.setColour(juce::Colour(0xffffd94a));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("ShaperBlox  \xc2\xb7  VolumeShaper", 12, 8, 400, 26, juce::Justification::left);
}

void ShaperBloxEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(34);

    auto top = area.removeFromTop(22);
    presetBox.setBounds(top.removeFromRight(160));

    curveEditor.setBounds(area.removeFromTop(260).reduced(0, 4));

    auto row = area.removeFromTop(28);
    const int w = row.getWidth() / 4;
    auto place = [&](juce::Label& l, juce::Slider& s, int idx)
    {
        auto cell = row.withX(row.getX() + idx * w).withWidth(w);
        l.setBounds(cell.removeFromLeft(60));
        s.setBounds(cell);
    };
    place(amountLabel, amountSlider, 0);
    place(lengthLabel, lengthSlider, 1);
    place(offsetLabel, offsetSlider, 2);
    place(mixLabel,    mixSlider,    3);
}
