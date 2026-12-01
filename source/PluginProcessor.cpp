#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <vector>

ShaperBloxProcessor::ShaperBloxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
    amountParam   = apvts.getRawParameterValue("amount");
    offsetParam   = apvts.getRawParameterValue("offset");
    phaseParam    = apvts.getRawParameterValue("phase");
    mixParam      = apvts.getRawParameterValue("mix");
    smoothParam   = apvts.getRawParameterValue("smooth");
    rateParam     = apvts.getRawParameterValue("rate");
    divisionParam = apvts.getRawParameterValue("division");
    timeModeParam = apvts.getRawParameterValue("timeMode");
    triggerParam  = apvts.getRawParameterValue("trigger");
    thresholdParam = apvts.getRawParameterValue("threshold");
}

juce::AudioProcessorValueTreeState::ParameterLayout ShaperBloxProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "amount", 1 }, "Amount", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "offset", 1 }, "Offset", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "phase", 1 }, "Phase", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "mix", 1 }, "Mix", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "smooth", 1 }, "Smooth", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "rate", 1 }, "Rate (Hz)",
        juce::NormalisableRange<float>(0.01f, 50.0f, 0.0f, 0.3f), 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "division", 1 }, "Division",
        juce::StringArray{ "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" }, 4));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "timeMode", 1 }, "Time Mode",
        juce::StringArray{ "Hz", "Sync" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "trigger", 1 }, "Trigger",
        juce::StringArray{ "Free", "MIDI", "Audio" }, 0));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "threshold", 1 }, "Threshold (dB)", -60.0f, 0.0f, -20.0f));

    return { params.begin(), params.end() };
}

double ShaperBloxProcessor::divisionToBeats(int index) noexcept
{
    static const double beats[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    return beats[juce::jlimit(0, 6, index)];
}

void ShaperBloxProcessor::prepareToPlay(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    phase = (double) phaseParam->load();
    smoothedValue = 1.0;
    inputEnv = 0.0f;
    audioAbove = false;
}

bool ShaperBloxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void ShaperBloxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    // ---- Lectura de parámetros ----
    const float amount    = amountParam->load();
    const float mix       = mixParam->load();
    const double offset   = offsetParam->load();
    const double startPhase = phaseParam->load();
    const float smooth    = smoothParam->load();
    const int timeMode    = (int) timeModeParam->load();
    const int trigger     = (int) triggerParam->load();
    const double rate     = rateParam->load();
    const double beatsPerCycle = divisionToBeats((int) divisionParam->load());
    const float thresholdLin = juce::Decibels::decibelsToGain(thresholdParam->load());

    // ---- Tempo del host ----
    double bpm = 120.0;
    double ppq = 0.0;
    bool hasPpq = false;
    if (auto* playHead = getPlayHead())
    {
        if (auto pos = playHead->getPosition())
        {
            if (auto b = pos->getBpm())   bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = true; }
        }
    }

    // Incremento de fase por muestra.
    double phaseIncrement;
    if (timeMode == TimeSync && bpm > 0.0)
        phaseIncrement = bpm / (60.0 * beatsPerCycle * sampleRate);
    else
        phaseIncrement = rate / sampleRate;

    // Sincronización al host: la fase sigue la posición de la canción sin deriva.
    if (timeMode == TimeSync && hasPpq && trigger == TriggerFree)
        phase = std::fmod(ppq / beatsPerCycle, 1.0);

    // Suavizado de un polo (tiempo máximo 100 ms).
    const double tau = smooth * 0.1;
    const double smoothCoeff = tau > 0.0 ? std::exp(-1.0 / (tau * sampleRate)) : 0.0;

    // ---- Eventos MIDI de note-on (muestra a muestra) ----
    std::vector<int> onsets;
    if (trigger == TriggerMidi)
        for (const auto meta : midi)
            if (meta.getMessage().isNoteOn())
                onsets.push_back(meta.samplePosition);
    size_t nextOnset = 0;

    // Interruptor de fase por disparo.
    auto retrigger = [&]() { phase = startPhase; };

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- Disparo ----
        if (trigger == TriggerMidi)
        {
            while (nextOnset < onsets.size() && onsets[nextOnset] <= i)
            {
                retrigger();
                ++nextOnset;
            }
        }
        else if (trigger == TriggerAudio)
        {
            // Seguidor de envolvente de la entrada (canal 0 y 1 combinados).
            float level = 0.0f;
            for (int ch = 0; ch < juce::jmin(2, numChannels); ++ch)
                level = juce::jmax(level, std::abs(buffer.getSample(ch, i)));
            inputEnv = juce::jmax(level, inputEnv * 0.9995f);

            if (!audioAbove && inputEnv > thresholdLin)
            {
                audioAbove = true;
                retrigger();
            }
            else if (audioAbove && inputEnv < thresholdLin * 0.5f)
            {
                audioAbove = false;
            }
        }

        // ---- Curva en tiempo real ----
        const double curvePhase = phase + offset;
        const float target = volumeCurve.evaluate(curvePhase);
        smoothedValue = smoothCoeff * smoothedValue + (1.0 - smoothCoeff) * target;

        const float gain = (1.0f - amount) + amount * (float) smoothedValue;
        const float finalGain = (1.0f - mix) + mix * gain;

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample(ch, i, buffer.getSample(ch, i) * finalGain);

        // ---- Avance de fase ----
        phase += phaseIncrement;
        phase -= std::floor(phase);
    }
}

juce::AudioProcessorEditor* ShaperBloxProcessor::createEditor()
{
    return new ShaperBloxEditor(*this);
}

void ShaperBloxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("volumeCurve", volumeCurve.serialize(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void ShaperBloxProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml(*xml);
    apvts.replaceState(tree);

    const auto curveText = tree.getProperty("volumeCurve").toString();
    if (curveText.isNotEmpty())
        volumeCurve.deserialize(curveText);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShaperBloxProcessor();
}
