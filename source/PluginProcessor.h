#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "ShapeCurve.h"
#include "DspModules.h"

class ShaperBloxProcessor : public juce::AudioProcessor
{
public:
    enum TimeMode { TimeHz = 0, TimeSync = 1 };
    enum TriggerMode { TriggerFree = 0, TriggerMidi = 1, TriggerAudio = 2 };
    enum ModuleIndex { Volume = 0, Filter, Drive, Crush, Pitch, Reverb, Pan, Width,
                       LiquidShaper, TimeShaper, NoiseShaper, NumModules };

    // Buffer circular de la señal de salida para dibujarla detrás de la curva.
    // Escritor: hilo de audio. Lector: hilo de la interfaz (valores pueden ser de muestras recientes).
    struct ScopeBuffer
    {
        static constexpr std::size_t kSize = 2048;
        std::array<std::atomic<float>, kSize> data;
        std::atomic<int> write { 0 };

        ScopeBuffer() { for (auto& d : data) d.store(0.0f); }

        void push(float v) noexcept
        {
            const int w = write.load(std::memory_order_relaxed);
            data[static_cast<std::size_t>(w) % kSize].store(v, std::memory_order_relaxed);
            write.store(w + 1, std::memory_order_release);
        }
    };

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

    static double divisionToBeats(int index) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    std::array<ShapeCurve, NumModules> curves;
    ScopeBuffer scope;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Punteros cacheados a los parámetros (lectura sin bloqueo en el hilo de audio).
    struct Params
    {
        std::atomic<float>* offset = nullptr;
        std::atomic<float>* phase = nullptr;
        std::atomic<float>* smooth = nullptr;
        std::atomic<float>* rate = nullptr;
        std::atomic<float>* division = nullptr;
        std::atomic<float>* timeMode = nullptr;
        std::atomic<float>* trigger = nullptr;
        std::atomic<float>* threshold = nullptr;

        std::atomic<float>* volDepth = nullptr;
        std::atomic<float>* volMix = nullptr;

        std::atomic<float>* filterType = nullptr;
        std::atomic<float>* filterBase = nullptr;
        std::atomic<float>* filterDepth = nullptr;
        std::atomic<float>* filterRes = nullptr;
        std::atomic<float>* filterMix = nullptr;

        std::atomic<float>* driveType = nullptr;
        std::atomic<float>* driveBase = nullptr;
        std::atomic<float>* driveDepth = nullptr;
        std::atomic<float>* driveMix = nullptr;

        std::atomic<float>* crushMode = nullptr;
        std::atomic<float>* crushBase = nullptr;
        std::atomic<float>* crushDepth = nullptr;
        std::atomic<float>* crushMix = nullptr;

        std::atomic<float>* pitchBase = nullptr;
        std::atomic<float>* pitchDepth = nullptr;
        std::atomic<float>* pitchMix = nullptr;

        std::atomic<float>* revBase = nullptr;
        std::atomic<float>* revDepth = nullptr;
        std::atomic<float>* revMix = nullptr;

        std::atomic<float>* panBase = nullptr;
        std::atomic<float>* panDepth = nullptr;
        std::atomic<float>* panHaas = nullptr;
        std::atomic<float>* panMix = nullptr;

        std::atomic<float>* widthBase = nullptr;
        std::atomic<float>* widthDepth = nullptr;
        std::atomic<float>* widthMix = nullptr;

        std::atomic<float>* liqType = nullptr;
        std::atomic<float>* liqBase = nullptr;
        std::atomic<float>* liqDepth = nullptr;
        std::atomic<float>* liqFb = nullptr;
        std::atomic<float>* liqMix = nullptr;

        std::atomic<float>* tmMode = nullptr;
        std::atomic<float>* tmBase = nullptr;
        std::atomic<float>* tmDepth = nullptr;
        std::atomic<float>* tmSlice = nullptr;
        std::atomic<float>* tmMix = nullptr;

        std::atomic<float>* nzType = nullptr;
        std::atomic<float>* nzBase = nullptr;
        std::atomic<float>* nzDepth = nullptr;
        std::atomic<float>* nzMix = nullptr;
    } params;

    double sampleRate = 44100.0;
    double phase = 0.0;
    std::array<double, NumModules> smoothed { 1.0, 1.0, 1.0, 1.0 };
    float inputEnv = 0.0f;
    bool audioAbove = false;

    // Estado de los módulos por canal (estéreo).
    double svfIc1[2] { 0.0, 0.0 };
    double svfIc2[2] { 0.0, 0.0 };
    double crushAcc[2] { 0.0, 0.0 };
    float crushHeld[2] { 0.0f, 0.0f };

    std::array<PitchShifter, 2> pitchShifters;
    std::array<FreeverbChannel, 2> reverbChannels;
    std::array<DelayLine, 2> haasDelays;

    std::array<PhaserChannel, 2> phasers;
    std::array<DelayLine, 2> flangers;
    std::array<float, 2> flangerLast { 0.0f, 0.0f };
    std::array<TimeEngine, 2> timeEngines;
    NoiseGen noiseGen;

    // Acumulador para el buffer de visualización.
    float scopeMaxVal = 0.0f;
    int scopeCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxProcessor)
};
