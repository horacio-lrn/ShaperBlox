#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "ShapeCurve.h"

class ShaperBloxProcessor : public juce::AudioProcessor
{
public:
    enum TimeMode { TimeHz = 0, TimeSync = 1 };
    enum TriggerMode { TriggerFree = 0, TriggerMidi = 1, TriggerAudio = 2 };

    ShaperBloxProcessor();
    ~ShaperBloxProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ShaperBlox"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Parámetros de la curva de volumen (accesible desde el editor).
    juce::AudioProcessorValueTreeState apvts;
    ShapeCurve volumeCurve;

    // Beats por ciclo para cada división de sincronización.
    static double divisionToBeats(int index) noexcept;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    double sampleRate = 44100.0;
    double phase = 0.0;
    double smoothedValue = 1.0;
    float inputEnv = 0.0f;
    bool audioAbove = false;

    std::atomic<float>* amountParam = nullptr;
    std::atomic<float>* offsetParam = nullptr;
    std::atomic<float>* phaseParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* smoothParam = nullptr;
    std::atomic<float>* rateParam = nullptr;
    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* timeModeParam = nullptr;
    std::atomic<float>* triggerParam = nullptr;
    std::atomic<float>* thresholdParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxProcessor)
};
