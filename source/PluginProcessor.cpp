#include "PluginProcessor.h"
#include "PluginEditor.h"

ShaperBloxProcessor::ShaperBloxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
    amountParam = apvts.getRawParameterValue("amount");
    lengthParam = apvts.getRawParameterValue("length");
    offsetParam = apvts.getRawParameterValue("offset");
    mixParam    = apvts.getRawParameterValue("mix");
}

juce::AudioProcessorValueTreeState::ParameterLayout ShaperBloxProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "amount", "Amount", 0.0f, 1.0f, 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "length", "Length (ms)", juce::NormalisableRange<float>(1.0f, 10000.0f, 0.0f, 0.3f), 500.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "offset", "Offset", 0.0f, 1.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "mix", "Mix", 0.0f, 1.0f, 1.0f));
    return { params.begin(), params.end() };
}

void ShaperBloxProcessor::prepareToPlay(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    phase = 0.0;
}

bool ShaperBloxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void ShaperBloxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    const double lengthSeconds = juce::jmax(0.001, (double) lengthParam->load() / 1000.0);
    const double phaseIncrement = 1.0 / (lengthSeconds * sampleRate);
    const float amount = amountParam->load();
    const float mix = mixParam->load();
    const double offset = offsetParam->load();

    for (int i = 0; i < numSamples; ++i)
    {
        // Curva en tiempo real: el valor de la curva modula la ganancia.
        const float curveValue = volumeCurve.evaluate(phase + offset);
        const float dryGain = 1.0f - amount;
        const float gain = dryGain + amount * curveValue;
        const float wet = gain;
        const float finalGain = (1.0f - mix) + mix * wet;

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample(ch, i, buffer.getSample(ch, i) * finalGain);

        phase += phaseIncrement;
        if (phase >= 1.0)
            phase -= 1.0;
    }
}

juce::AudioProcessorEditor* ShaperBloxProcessor::createEditor()
{
    return new ShaperBloxEditor(*this);
}

void ShaperBloxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void ShaperBloxProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShaperBloxProcessor();
}
