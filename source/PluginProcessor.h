#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cmath>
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
            data[static_cast<std::size_t>(w) % kSize].store(std::isfinite(v) ? v : 0.0f, std::memory_order_relaxed);
            // Se reinicia en un múltiplo de kSize para no desbordar el entero.
            write.store((w + 1) % (int) (kSize * 1024), std::memory_order_release);
        }

        void clear() noexcept
        {
            for (auto& d : data) d.store(0.0f, std::memory_order_relaxed);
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

    // Carga de CPU del último bloque (0 = nada, 1 = todo el presupuesto del bloque).
    float getCpuLoad() const noexcept { return cpuLoad.load(); }

    // Presets de fábrica: configuraciones listas para usar (rack, curvas y parámetros).
    static int getNumFactoryPresets() noexcept { return 8; }
    static juce::String getFactoryPresetName(int index);
    void loadFactoryPreset(int index);

    // Reinicia el estado del procesado y el visualizador (lo ejecuta el hilo de audio en el siguiente bloque).
    void requestReset() noexcept { resetRequested.store(true, std::memory_order_relaxed); }

    // Orden de procesado del rack: posición -> módulo. El audio lo lee sin bloquearse.
    std::array<int, NumModules> getChainOrder() const
    {
        std::array<int, NumModules> order {};
        for (size_t i = 0; i < (size_t) NumModules; ++i)
            order[i] = chainSlots[i].load();
        return order;
    }
    void moveEffectTo(int module, int position);

    // Rack: cada efecto puede estar añadido una sola vez.
    bool isEffectAdded(int module)
    {
        return apvts.getRawParameterValue(envPrefix(module) + "Added")->load() > 0.5f;
    }
    void setEffectAdded(int module, bool added)
    {
        if (auto* param = apvts.getParameter(envPrefix(module) + "Added"))
            param->setValueNotifyingHost(added ? 1.0f : 0.0f);
    }

    // Prefijo de los parámetros del seguidor de envolvente de cada módulo ("vol", "flt", ...).
    static juce::String envPrefix(int module);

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

        std::atomic<float>* inGain = nullptr;
        std::atomic<float>* outGain = nullptr;
        std::atomic<float>* masterMix = nullptr;
        std::atomic<float>* compOn = nullptr;
        std::atomic<float>* compThr = nullptr;
        std::atomic<float>* compRatio = nullptr;
        std::atomic<float>* compAtk = nullptr;
        std::atomic<float>* compRel = nullptr;
        std::atomic<float>* compMakeup = nullptr;
        std::atomic<float>* acOn = nullptr;
        std::atomic<float>* acMode = nullptr;
        std::atomic<float>* acMs = nullptr;
    } params;

    double sampleRate = 44100.0;
    double phase = 0.0;
    std::atomic<bool> resetRequested { false };
    void resetDsp() noexcept;
    // Fase propia de cada módulo: cada uno puede ir a su propia velocidad.
    std::array<double, NumModules> modPhase {};
    // Anti-Click: curva aplicada tras la limitación de pendiente, y fundido de entrada/salida de cada módulo.
    std::array<double, NumModules> slewVal {};
    std::array<double, NumModules> fadeGain {};
    // Seguidor de envolvente: parámetros, valores ya convertidos al bloque y estado por módulo.
    struct EnvParams
    {
        std::atomic<float>* atk = nullptr;
        std::atomic<float>* hold = nullptr;
        std::atomic<float>* rel = nullptr;
        std::atomic<float>* thr = nullptr;
        std::atomic<float>* sens = nullptr;
        std::atomic<float>* amt = nullptr;
        std::atomic<float>* mode = nullptr;   // 0 Off, 1 Follow, 2 Duck
        std::atomic<float>* on = nullptr;     // módulo activado
        std::atomic<float>* added = nullptr;  // efecto añadido al rack
        std::atomic<float>* rate = nullptr;   // velocidad en Hz (modo Hz)
        std::atomic<float>* tmode = nullptr;  // 0 Hz, 1 Sync BPM
        std::atomic<float>* div = nullptr;    // división (modo Sync)
    };
    struct EnvBlock
    {
        double attackCoeff = 0.0, releaseCoeff = 0.0;
        int holdSamples = 0;
        double thresholdDb = -24.0, sensDb = 0.0, amount = 0.0;
        int mode = 0;
    };
    struct EnvState
    {
        double env = 0.0;
        int hold = 0;
    };
    std::array<EnvParams, NumModules> envParams;
    std::array<EnvState, NumModules> envState {};
    std::array<double, NumModules> curveSmooth { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 };

    // Valor final de cada módulo (curva suavizada + seguidor de envolvente).
    std::array<double, NumModules> smoothed { 1.0, 1.0, 1.0, 1.0 };
    float inputEnv = 0.0f;
    std::array<bool, NumModules> audioAboveM {};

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

    // Compresor (sobre la salida de la cadena) y entrada en seco para Master Dry/Wet.
    double compEnv = 0.0;                       // reducción de ganancia suavizada, en dB
    std::array<float, 2> dryIn { 0.0f, 0.0f };

    // Carga de CPU del último bloque (0 = nada, 1 = todo el presupuesto del bloque).
    std::atomic<float> cpuLoad { 0.0f };

    // Orden del rack (módulo en cada posición de la cadena).
    std::array<std::atomic<int>, NumModules> chainSlots;

    // Acumulador para el buffer de visualización.
    float scopeMaxVal = 0.0f;
    int scopeCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShaperBloxProcessor)
};
