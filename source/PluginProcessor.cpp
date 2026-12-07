#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    constexpr int scopeDecimation = 64; // una muestra de visualización cada 64 muestras de audio

    // Off: valor de la curva. Follow: el efecto sigue a la entrada. Duck: lo contrario.
    inline double applyFollower(double curve, double env, int mode, double amount) noexcept
    {
        if (mode == 0) return curve;
        const double target = mode == 1 ? env : 1.0 - env;
        return (1.0 - amount) * curve + amount * target;
    }

    // Mapeo logarítmico 20 Hz – 20 kHz.
    inline double normToHz(double n) noexcept
    {
        return 20.0 * std::pow(1000.0, juce::jlimit(0.0, 1.0, n));
    }

    // Saturación / wavefolding según el tipo.
    inline float shapeSample(float x, int type) noexcept
    {
        switch (type)
        {
            case 0:  return std::tanh(x);                                      // Soft
            case 1:  return juce::jlimit(-1.0f, 1.0f, x);                      // Hard clip
            case 2:  return std::sin(juce::MathConstants<float>::halfPi * x);  // Wavefold
            case 3:  return std::tanh(x + 0.25f) - std::tanh(0.25f);           // Saturate asimétrica
            default: return std::tanh(x);
        }
    }
}

ShaperBloxProcessor::ShaperBloxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
    params.offset    = apvts.getRawParameterValue("offset");
    params.phase     = apvts.getRawParameterValue("phase");
    params.smooth    = apvts.getRawParameterValue("smooth");
    params.trigger   = apvts.getRawParameterValue("trigger");
    params.threshold = apvts.getRawParameterValue("threshold");

    params.volDepth = apvts.getRawParameterValue("amount");
    params.volMix   = apvts.getRawParameterValue("mix");

    params.filterType  = apvts.getRawParameterValue("filterType");
    params.filterBase  = apvts.getRawParameterValue("filterBase");
    params.filterDepth = apvts.getRawParameterValue("filterDepth");
    params.filterRes   = apvts.getRawParameterValue("filterRes");
    params.filterMix   = apvts.getRawParameterValue("filterMix");

    params.driveType  = apvts.getRawParameterValue("driveType");
    params.driveBase  = apvts.getRawParameterValue("driveBase");
    params.driveDepth = apvts.getRawParameterValue("driveDepth");
    params.driveMix   = apvts.getRawParameterValue("driveMix");

    params.crushMode  = apvts.getRawParameterValue("crushMode");
    params.crushBase  = apvts.getRawParameterValue("crushBase");
    params.crushDepth = apvts.getRawParameterValue("crushDepth");
    params.crushMix   = apvts.getRawParameterValue("crushMix");

    params.pitchBase  = apvts.getRawParameterValue("pitchBase");
    params.pitchDepth = apvts.getRawParameterValue("pitchDepth");
    params.pitchMix   = apvts.getRawParameterValue("pitchMix");

    params.revBase  = apvts.getRawParameterValue("revBase");
    params.revDepth = apvts.getRawParameterValue("revDepth");
    params.revMix   = apvts.getRawParameterValue("revMix");

    params.panBase  = apvts.getRawParameterValue("panBase");
    params.panDepth = apvts.getRawParameterValue("panDepth");
    params.panHaas  = apvts.getRawParameterValue("panHaas");
    params.panMix   = apvts.getRawParameterValue("panMix");

    params.widthBase  = apvts.getRawParameterValue("widthBase");
    params.widthDepth = apvts.getRawParameterValue("widthDepth");
    params.widthMix   = apvts.getRawParameterValue("widthMix");

    params.liqType  = apvts.getRawParameterValue("liqType");
    params.liqBase  = apvts.getRawParameterValue("liqBase");
    params.liqDepth = apvts.getRawParameterValue("liqDepth");
    params.liqFb    = apvts.getRawParameterValue("liqFeedback");
    params.liqMix   = apvts.getRawParameterValue("liqMix");

    params.tmMode  = apvts.getRawParameterValue("tmMode");
    params.tmBase  = apvts.getRawParameterValue("tmBase");
    params.tmDepth = apvts.getRawParameterValue("tmDepth");
    params.tmSlice = apvts.getRawParameterValue("tmSlice");
    params.tmMix   = apvts.getRawParameterValue("tmMix");

    params.nzType  = apvts.getRawParameterValue("nzType");
    params.nzBase  = apvts.getRawParameterValue("nzBase");
    params.nzDepth = apvts.getRawParameterValue("nzDepth");
    params.nzMix   = apvts.getRawParameterValue("nzMix");

    params.inGain    = apvts.getRawParameterValue("inGain");
    params.outGain   = apvts.getRawParameterValue("outGain");
    params.masterMix = apvts.getRawParameterValue("masterMix");
    params.compOn    = apvts.getRawParameterValue("compOn");
    params.acOn      = apvts.getRawParameterValue("acOn");
    params.acMode    = apvts.getRawParameterValue("acMode");
    params.acMs      = apvts.getRawParameterValue("acMs");
    params.compThr   = apvts.getRawParameterValue("compThr");
    params.compRatio = apvts.getRawParameterValue("compRatio");
    params.compAtk   = apvts.getRawParameterValue("compAtk");
    params.compRel   = apvts.getRawParameterValue("compRel");
    params.compMakeup = apvts.getRawParameterValue("compMakeup");

    // Orden por defecto de la cadena.
    const int defaultChain[] = { TimeShaper, Pitch, Volume, Filter, Drive, Crush,
                                 LiquidShaper, Reverb, Pan, Width, NoiseShaper };
    for (size_t i = 0; i < (size_t) NumModules; ++i)
        chainSlots[i].store(defaultChain[i]);

    for (int m = 0; m < NumModules; ++m)
    {
        const auto p = envPrefix(m);
        auto& e = envParams[(size_t) m];
        e.atk  = apvts.getRawParameterValue(p + "Atk");
        e.hold = apvts.getRawParameterValue(p + "Hold");
        e.rel  = apvts.getRawParameterValue(p + "Rel");
        e.thr  = apvts.getRawParameterValue(p + "Thr");
        e.sens = apvts.getRawParameterValue(p + "Sens");
        e.amt  = apvts.getRawParameterValue(p + "EAmt");
        e.mode = apvts.getRawParameterValue(p + "EMode");
        e.on   = apvts.getRawParameterValue(p + "On");
        e.added = apvts.getRawParameterValue(p + "Added");
        e.rate  = apvts.getRawParameterValue(p + "Rate");
        e.tmode = apvts.getRawParameterValue(p + "TMode");
        e.div   = apvts.getRawParameterValue(p + "Div");
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout ShaperBloxProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    using C = juce::AudioParameterChoice;
    using ID = juce::ParameterID;

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> list;

    // ---- Global / temporización ----
    list.push_back(std::make_unique<P>(ID{ "offset", 1 }, "Offset", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "phase", 1 }, "Phase", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "smooth", 1 }, "Smooth", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<C>(ID{ "trigger", 1 }, "Trigger",
        juce::StringArray{ "Free", "MIDI", "Audio" }, 0));
    list.push_back(std::make_unique<P>(ID{ "threshold", 1 }, "Threshold (dB)", -60.0f, 0.0f, -20.0f));

    // ---- Anti-Click ----
    list.push_back(std::make_unique<juce::AudioParameterBool>(ID{ "acOn", 1 }, "Anti-Click", true));
    list.push_back(std::make_unique<C>(ID{ "acMode", 1 }, "Anti-Click Mode",
        juce::StringArray{ "Low", "Medium", "High", "Custom" }, 1));
    list.push_back(std::make_unique<P>(ID{ "acMs", 1 }, "Anti-Click Custom (ms)",
        juce::NormalisableRange<float>(0.05f, 50.0f, 0.0f, 0.3f), 2.0f));

    // ---- Volume ----
    list.push_back(std::make_unique<P>(ID{ "amount", 1 }, "Volume Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "mix", 1 }, "Volume Mix", 0.0f, 1.0f, 1.0f));

    // ---- Filter (bypass por defecto) ----
    list.push_back(std::make_unique<C>(ID{ "filterType", 1 }, "Filter Type",
        juce::StringArray{ "Low-pass", "High-pass", "Band-pass", "Notch" }, 0));
    list.push_back(std::make_unique<P>(ID{ "filterBase", 1 }, "Cutoff Base", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "filterDepth", 1 }, "Cutoff Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "filterRes", 1 }, "Resonance", 0.0f, 1.0f, 0.2f));
    list.push_back(std::make_unique<P>(ID{ "filterMix", 1 }, "Filter Mix", 0.0f, 1.0f, 0.0f));

    // ---- Drive (bypass por defecto) ----
    list.push_back(std::make_unique<C>(ID{ "driveType", 1 }, "Drive Type",
        juce::StringArray{ "Soft", "Hard clip", "Wavefold", "Saturate" }, 0));
    list.push_back(std::make_unique<P>(ID{ "driveBase", 1 }, "Drive Base", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "driveDepth", 1 }, "Drive Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "driveMix", 1 }, "Drive Mix", 0.0f, 1.0f, 0.0f));

    // ---- Crush (bypass por defecto) ----
    list.push_back(std::make_unique<C>(ID{ "crushMode", 1 }, "Crush Mode",
        juce::StringArray{ "Bits", "Rate", "Both" }, 0));
    list.push_back(std::make_unique<P>(ID{ "crushBase", 1 }, "Crush Base", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "crushDepth", 1 }, "Crush Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "crushMix", 1 }, "Crush Mix", 0.0f, 1.0f, 0.0f));

    // ---- Pitch (bypass; base 0.5 = sin transposición) ----
    list.push_back(std::make_unique<P>(ID{ "pitchBase", 1 }, "Pitch Base", 0.0f, 1.0f, 0.5f));
    list.push_back(std::make_unique<P>(ID{ "pitchDepth", 1 }, "Pitch Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "pitchMix", 1 }, "Pitch Mix", 0.0f, 1.0f, 0.0f));

    // ---- Reverb (bypass) ----
    list.push_back(std::make_unique<P>(ID{ "revBase", 1 }, "Decay Base", 0.0f, 1.0f, 0.5f));
    list.push_back(std::make_unique<P>(ID{ "revDepth", 1 }, "Decay Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "revMix", 1 }, "Reverb Mix", 0.0f, 1.0f, 0.0f));

    // ---- Pan (bypass) ----
    list.push_back(std::make_unique<P>(ID{ "panBase", 1 }, "Pan Base", 0.0f, 1.0f, 0.5f));
    list.push_back(std::make_unique<P>(ID{ "panDepth", 1 }, "Pan Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "panHaas", 1 }, "Haas Amount", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "panMix", 1 }, "Pan Mix", 0.0f, 1.0f, 0.0f));

    // ---- Width (bypass; base 0.5 = anchura 1x) ----
    list.push_back(std::make_unique<P>(ID{ "widthBase", 1 }, "Width Base", 0.0f, 1.0f, 0.5f));
    list.push_back(std::make_unique<P>(ID{ "widthDepth", 1 }, "Width Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "widthMix", 1 }, "Width Mix", 0.0f, 1.0f, 0.0f));

    // ---- Liquid (bypass) ----
    list.push_back(std::make_unique<C>(ID{ "liqType", 1 }, "Liquid Type",
        juce::StringArray{ "Phaser", "Flanger" }, 0));
    list.push_back(std::make_unique<P>(ID{ "liqBase", 1 }, "Liquid Base", 0.0f, 1.0f, 0.3f));
    list.push_back(std::make_unique<P>(ID{ "liqDepth", 1 }, "Liquid Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "liqFeedback", 1 }, "Feedback", 0.0f, 0.9f, 0.3f));
    list.push_back(std::make_unique<P>(ID{ "liqMix", 1 }, "Liquid Mix", 0.0f, 1.0f, 0.0f));

    // ---- Time (bypass; base 1 = velocidad normal) ----
    list.push_back(std::make_unique<C>(ID{ "tmMode", 1 }, "Time Mode",
        juce::StringArray{ "Stutter", "Reverse", "Tape-stop", "Scratch", "Half-time" }, 0));
    list.push_back(std::make_unique<P>(ID{ "tmBase", 1 }, "Time Base", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "tmDepth", 1 }, "Time Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "tmSlice", 1 }, "Slice Length", 0.0f, 1.0f, 0.5f));
    list.push_back(std::make_unique<P>(ID{ "tmMix", 1 }, "Time Mix", 0.0f, 1.0f, 0.0f));

    // ---- Noise (bypass; Amount = cantidad máxima, la curva la modula en dB) ----
    list.push_back(std::make_unique<C>(ID{ "nzType", 1 }, "Noise Type",
        juce::StringArray{ "White", "Pink", "Vinyl", "Hiss" }, 0));
    list.push_back(std::make_unique<P>(ID{ "nzBase", 1 }, "Noise Base", 0.0f, 1.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "nzDepth", 1 }, "Noise Depth", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<P>(ID{ "nzMix", 1 }, "Noise Amount", 0.0f, 1.0f, 0.0f));

    // ---- Seguidor de envolvente por módulo (7 controles x 11 módulos) ----
    for (int m = 0; m < NumModules; ++m)
    {
        const auto p = envPrefix(m);
        list.push_back(std::make_unique<juce::AudioParameterBool>(ID{ p + "Added", 1 }, "Added", false));
        list.push_back(std::make_unique<juce::AudioParameterBool>(ID{ p + "On", 1 }, "Enabled", true));
        list.push_back(std::make_unique<C>(ID{ p + "EMode", 1 }, "Env Mode",
            juce::StringArray{ "Off", "Follow", "Duck" }, 0));
        list.push_back(std::make_unique<P>(ID{ p + "Atk", 1 }, "Env Attack", 0.0f, 1.0f, 0.3f));
        list.push_back(std::make_unique<P>(ID{ p + "Hold", 1 }, "Env Hold", 0.0f, 1.0f, 0.2f));
        list.push_back(std::make_unique<P>(ID{ p + "Rel", 1 }, "Env Release", 0.0f, 1.0f, 0.5f));
        list.push_back(std::make_unique<P>(ID{ p + "Thr", 1 }, "Env Threshold", 0.0f, 1.0f, 0.6f));
        list.push_back(std::make_unique<P>(ID{ p + "Sens", 1 }, "Env Sensitivity", 0.0f, 1.0f, 0.5f));
        list.push_back(std::make_unique<P>(ID{ p + "EAmt", 1 }, "Env Amount", 0.0f, 1.0f, 1.0f));
        // Temporización y disparo propios de cada módulo.
        list.push_back(std::make_unique<C>(ID{ p + "TMode", 1 }, "Time Mode",
            juce::StringArray{ "Hz", "Sync" }, 0));
        list.push_back(std::make_unique<C>(ID{ p + "Div", 1 }, "Division",
            juce::StringArray{ "1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars", "4 Bars" }, 4));
        list.push_back(std::make_unique<P>(ID{ p + "Rate", 1 }, "Rate (Hz)",
            juce::NormalisableRange<float>(0.01f, 50.0f, 0.0f, 0.3f), 1.0f));
    }

    // ---- Globales y compresor ----
    list.push_back(std::make_unique<P>(ID{ "inGain", 1 }, "Input Gain (dB)", -24.0f, 24.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "outGain", 1 }, "Output Gain (dB)", -24.0f, 24.0f, 0.0f));
    list.push_back(std::make_unique<P>(ID{ "masterMix", 1 }, "Master Dry/Wet", 0.0f, 1.0f, 1.0f));
    list.push_back(std::make_unique<juce::AudioParameterBool>(ID{ "compOn", 1 }, "Compressor", false));
    list.push_back(std::make_unique<P>(ID{ "compThr", 1 }, "Comp Threshold (dB)", -60.0f, 0.0f, -18.0f));
    list.push_back(std::make_unique<P>(ID{ "compRatio", 1 }, "Comp Ratio", 1.0f, 20.0f, 4.0f));
    list.push_back(std::make_unique<P>(ID{ "compAtk", 1 }, "Comp Attack (ms)", 0.1f, 100.0f, 10.0f));
    list.push_back(std::make_unique<P>(ID{ "compRel", 1 }, "Comp Release (ms)", 10.0f, 1000.0f, 150.0f));
    list.push_back(std::make_unique<P>(ID{ "compMakeup", 1 }, "Comp Makeup (dB)", 0.0f, 24.0f, 0.0f));

    return { list.begin(), list.end() };
}

double ShaperBloxProcessor::divisionToBeats(int index) noexcept
{
    static const double beats[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    return beats[juce::jlimit(0, 6, index)];
}

juce::String ShaperBloxProcessor::envPrefix(int module)
{
    static const char* const prefixes[] = { "vol", "flt", "drv", "crs", "pit", "rev", "pan", "wid", "liq", "tm", "nz" };
    return prefixes[juce::jlimit(0, (int) NumModules - 1, module)];
}

void ShaperBloxProcessor::prepareToPlay(double newSampleRate, int)
{
    sampleRate = newSampleRate;
    phase = (double) params.phase->load();
    modPhase.fill(phase);
    smoothed.fill(1.0);
    curveSmooth.fill(1.0);
    slewVal.fill(1.0);
    fadeGain.fill(0.0);
    compEnv = 0.0;
    envState.fill(EnvState {});
    inputEnv = 0.0f;
    audioAboveM.fill(false);
    scopeMaxVal = 0.0f;
    scopeCount = 0;

    for (int ch = 0; ch < 2; ++ch)
    {
        svfIc1[ch] = svfIc2[ch] = 0.0;
        crushAcc[ch] = 0.0;
        crushHeld[ch] = 0.0f;

        pitchShifters[(size_t) ch].prepare(sampleRate);
        reverbChannels[(size_t) ch].prepare(sampleRate, ch == 1 ? 23 : 0);
        haasDelays[(size_t) ch].prepare((int) (0.05 * sampleRate));

        timeEngines[(size_t) ch].prepare(sampleRate);
        phasers[(size_t) ch].reset();
        flangers[(size_t) ch].prepare((int) (0.03 * sampleRate));
        flangerLast[(size_t) ch] = 0.0f;
    }

    // El pitch shifter añade latencia; la declaramos para que el host la compense.
    setLatencySamples(pitchShifters[0].getLatencySamples());
}

bool ShaperBloxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

void ShaperBloxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const double cpuStartMs = juce::Time::getMillisecondCounterHiRes();

    if (resetRequested.exchange(false))
        resetDsp();

    // Entrada: cualquier muestra no finita del host se sustituye por silencio antes de procesar.
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* d = buffer.getWritePointer(ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (!std::isfinite(d[i]))
                d[i] = 0.0f;
    }

    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin(2, buffer.getNumChannels());
    auto onFlag = [this](int m)
    {
        const auto& e = envParams[(size_t) m];
        return (e.on->load() > 0.5f && e.added->load() > 0.5f) ? 1.0f : 0.0f;
    };

    // Destino de fundido de cada módulo (1 = añadido y activado).
    std::array<double, NumModules> onTarget {};
    for (int m = 0; m < NumModules; ++m)
        onTarget[(size_t) m] = onFlag(m);

    // ---- Anti-Click ----
    const bool acOn = params.acOn->load() > 0.5f;
    const int acMode = (int) params.acMode->load();
    const double acMs = acMode == 0 ? 0.5 : acMode == 1 ? 2.0 : acMode == 2 ? 5.0 : (double) params.acMs->load();
    const double acSamples = acOn ? juce::jmax(1.0, acMs * 0.001 * sampleRate) : 1.0;
    const double slewStep = 1.0 / acSamples;     // cambio máximo por muestra (curvas en rango 0..1)
    const int acFadeLen = acOn ? (int) acSamples : 0;
    for (auto& te : timeEngines)
        te.fadeLen = acFadeLen;

    // ---- Parámetros del bloque ----
    const double offset     = params.offset->load();
    const double startPhase = params.phase->load();
    const float smooth      = params.smooth->load();
    const int trigger       = (int) params.trigger->load();     // disparo común a todos los módulos
    const float thresholdLin = juce::Decibels::decibelsToGain(params.threshold->load());

    const float volDepth = params.volDepth->load();
    const float volMix   = params.volMix->load();

    const int filterType    = (int) params.filterType->load();
    const float filterBase  = params.filterBase->load();
    const float filterDepth = params.filterDepth->load();
    const float filterRes   = params.filterRes->load();
    const float filterMix   = params.filterMix->load();

    const int driveType    = (int) params.driveType->load();
    const float driveBase  = params.driveBase->load();
    const float driveDepth = params.driveDepth->load();
    const float driveMix   = params.driveMix->load();

    const int crushMode    = (int) params.crushMode->load();
    const float crushBase  = params.crushBase->load();
    const float crushDepth = params.crushDepth->load();
    const float crushMix   = params.crushMix->load();

    const float pitchBase  = params.pitchBase->load();
    const float pitchDepth = params.pitchDepth->load();
    const float pitchMix   = params.pitchMix->load();

    const float revBase  = params.revBase->load();
    const float revDepth = params.revDepth->load();
    const float revMix   = params.revMix->load();

    const float panBase  = params.panBase->load();
    const float panDepth = params.panDepth->load();
    const float panHaas  = params.panHaas->load();
    const float panMix   = params.panMix->load();

    const float widthBase  = params.widthBase->load();
    const float widthDepth = params.widthDepth->load();
    const float widthMix   = params.widthMix->load();

    const int liqType    = (int) params.liqType->load();
    const float liqBase  = params.liqBase->load();
    const float liqDepth = params.liqDepth->load();
    const float liqFb    = params.liqFb->load();
    const float liqMix   = params.liqMix->load();

    const int tmMode    = (int) params.tmMode->load();
    const float tmBase  = params.tmBase->load();
    const float tmDepth = params.tmDepth->load();
    const float tmSlice = params.tmSlice->load();
    const float tmMix   = params.tmMix->load();

    const int nzType   = (int) params.nzType->load();
    const float nzBase = params.nzBase->load();
    const float nzDepth = params.nzDepth->load();
    const float nzMix  = params.nzMix->load();

    // Ganancias, compresor y mezcla maestra, convertidos una vez por bloque.
    const float inGainLin = juce::Decibels::decibelsToGain(params.inGain->load());
    const float outGainLin = juce::Decibels::decibelsToGain(params.outGain->load());
    const float masterMixV = params.masterMix->load();
    const bool compOnV = params.compOn->load() > 0.5f;
    const double compThrV = params.compThr->load();
    const double compRatioV = juce::jmax(1.0, (double) params.compRatio->load());
    const double compAtkSec = 0.001 * (double) params.compAtk->load();
    const double compRelSec = 0.001 * (double) params.compRel->load();
    const double compAtkC = 1.0 - std::exp(-1.0 / (juce::jmax(1e-5, compAtkSec) * sampleRate));
    const double compRelC = 1.0 - std::exp(-1.0 / (juce::jmax(1e-5, compRelSec) * sampleRate));
    const double compMakeupDb = params.compMakeup->load();

    // Parámetros del seguidor de envolvente convertidos una vez por bloque.
    std::array<EnvBlock, NumModules> envBlock;
    for (int m = 0; m < NumModules; ++m)
    {
        const auto& e = envParams[(size_t) m];
        auto& d = envBlock[(size_t) m];
        const double atkSec = 0.0001 * std::pow(5000.0, (double) e.atk->load());   // 0.1 ms – 500 ms
        const double relSec = 0.001 * std::pow(2000.0, (double) e.rel->load());    // 1 ms – 2 s
        d.attackCoeff = 1.0 - std::exp(-1.0 / (atkSec * sampleRate));
        d.releaseCoeff = 1.0 - std::exp(-1.0 / (relSec * sampleRate));
        d.holdSamples = (int) ((double) e.hold->load() * sampleRate);             // 0 – 1 s
        d.thresholdDb = -60.0 + 60.0 * (double) e.thr->load();                    // -60 – 0 dB
        d.sensDb = -12.0 + 24.0 * (double) e.sens->load();                        // ±12 dB
        d.amount = (double) e.amt->load();
        d.mode = (int) e.mode->load();
    }

    // ---- Tempo del host ----
    double bpm = 120.0;
    double ppq = 0.0;
    bool hasPpq = false;
    if (auto* playHead = getPlayHead())
    {
        if (auto pos = playHead->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = true; }
        }
    }

    // Temporización y disparo de cada módulo (leídos una vez por bloque).
    std::array<double, NumModules> incM {};
    std::array<int, NumModules> trigM {};
    std::array<float, NumModules> thrM {};
    bool anyMidi = false, anyAudio = false;
    for (int m = 0; m < NumModules; ++m)
    {
        const auto& e = envParams[(size_t) m];
        const bool wantSync = e.tmode && e.tmode->load() > 0.5f;
        const bool sync = wantSync && bpm > 0.0;
        const double beats = divisionToBeats((int) e.div->load());
        incM[(size_t) m] = sync ? bpm / (60.0 * beats * sampleRate) : (double) e.rate->load() / sampleRate;
        trigM[(size_t) m] = trigger;
        thrM[(size_t) m] = thresholdLin;
        anyMidi  |= trigM[(size_t) m] == TriggerMidi;
        anyAudio |= trigM[(size_t) m] == TriggerAudio;

        if (wantSync && hasPpq && trigger == TriggerFree)
            modPhase[(size_t) m] = std::fmod(ppq / beats, 1.0);
    }

    const double tau = smooth * 0.1;
    const double smoothCoeff = tau > 0.0 ? std::exp(-1.0 / (tau * sampleRate)) : 0.0;

    // ---- Note-on MIDI ----
    std::vector<int> onsets;
    if (anyMidi)
        for (const auto meta : midi)
            if (meta.getMessage().isNoteOn())
                onsets.push_back(meta.samplePosition);
    std::array<size_t, NumModules> nextOnset {};

    // Orden de procesado del rack (leído una vez por bloque).
    const auto order = getChainOrder();

    const float filterQ = 0.5f + filterRes * 19.5f;
    const double k = 1.0 / (double) filterQ;
    const double haasMaxSamples = 0.04 * sampleRate;

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- Disparo (por módulo) ----
        if (anyMidi)
            for (size_t m = 0; m < (size_t) NumModules; ++m)
                if (trigM[m] == TriggerMidi)
                    while (nextOnset[m] < onsets.size() && onsets[nextOnset[m]] <= i)
                    {
                        modPhase[m] = startPhase;
                        ++nextOnset[m];
                    }

        if (anyAudio)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                level = juce::jmax(level, std::abs(buffer.getSample(ch, i)));
            inputEnv = juce::jmax(level, inputEnv * 0.9995f);

            for (size_t m = 0; m < (size_t) NumModules; ++m)
            {
                if (trigM[m] != TriggerAudio)
                    continue;
                const float thr = thrM[m];
                if (!audioAboveM[m] && inputEnv > thr)
                {
                    audioAboveM[m] = true;
                    modPhase[m] = startPhase;
                }
                else if (audioAboveM[m] && inputEnv < thr * 0.5f)
                {
                    audioAboveM[m] = false;
                }
            }
        }

        // ---- Curvas (una evaluación por módulo y muestra) ----
        std::array<double, NumModules> target;
        for (int m = 0; m < NumModules; ++m)
            target[(size_t) m] = curves[(size_t) m].evaluate(modPhase[(size_t) m] + offset);

        // Entrada en seco (para Master Dry/Wet) y nivel de entrada del seguidor.
        for (int ch = 0; ch < numChannels; ++ch)
            dryIn[(size_t) ch] = buffer.getSample(ch, i);

        // Nivel de entrada (pico de ambos canales, antes de procesar esta muestra).
        float inPeak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            inPeak = juce::jmax(inPeak, std::abs(buffer.getSample(ch, i)));
        const double inDb = juce::Decibels::gainToDecibels((double) inPeak, -120.0);

        for (int m = 0; m < NumModules; ++m)
        {
            const auto mi = (size_t) m;
            curveSmooth[mi] = smoothCoeff * curveSmooth[mi] + (1.0 - smoothCoeff) * target[mi];

            // Seguidor de envolvente: ataque, mantenimiento y liberación.
            const auto& d = envBlock[mi];
            auto& s = envState[mi];
            const double levelDb = inDb + d.sensDb;
            const double envTarget = juce::jlimit(0.0, 1.0, (levelDb - d.thresholdDb) / 30.0);
            if (envTarget >= s.env)
            {
                s.env += (envTarget - s.env) * d.attackCoeff;
                s.hold = d.holdSamples;
            }
            else if (s.hold > 0)
            {
                --s.hold;
            }
            else
            {
                s.env += (envTarget - s.env) * d.releaseCoeff;
            }

            double target01 = applyFollower(curveSmooth[mi], s.env, d.mode, d.amount);
        if (!std::isfinite(target01))
            target01 = 0.0;
            // Anti-Click: la curva aplicada cambia como mucho slewStep por muestra. La curva dibujada no cambia.
            if (acOn)
                slewVal[mi] += juce::jlimit(-slewStep, slewStep, target01 - slewVal[mi]);
            else
                slewVal[mi] = target01;
            smoothed[mi] = slewVal[mi];
        }

        // ---- Valores de cada módulo ----
        const double pitchNorm = (1.0 - pitchDepth) * pitchBase + pitchDepth * smoothed[Pitch];
        const double semitones = (pitchNorm - 0.5) * 48.0;
        const double ratio = std::pow(2.0, semitones / 12.0);

        const float volGain = (float) ((1.0 - volDepth) + volDepth * smoothed[Volume]);
        const float volFinal = (1.0f - volMix) + volMix * volGain;

        const double filterNorm = (1.0 - filterDepth) * filterBase + filterDepth * smoothed[Filter];
        const double fc = juce::jlimit(20.0, 0.45 * sampleRate, normToHz(filterNorm));
        const double g = std::tan(juce::MathConstants<double>::pi * fc / sampleRate);
        const double a1 = 1.0 / (1.0 + g * (g + k));
        const double a2 = g * a1;
        const double a3 = g * a2;

        const double driveNorm = (1.0 - driveDepth) * driveBase + driveDepth * smoothed[Drive];
        const float driveGain = (float) juce::Decibels::decibelsToGain(driveNorm * 40.0);
        const float driveMakeup = 1.0f / (1.0f + 0.5f * (float) driveNorm);

        const double crushNorm = (1.0 - crushDepth) * crushBase + crushDepth * smoothed[Crush];
        const bool crushBits = crushMode == 0 || crushMode == 2;
        const bool crushRate = crushMode == 1 || crushMode == 2;
        const double crushBitsVal = crushBits ? 16.0 - 14.0 * crushNorm : 16.0;
        const double crushHold = crushRate ? 1.0 + 39.0 * crushNorm : 1.0;
        const double crushLevels = std::pow(2.0, crushBitsVal - 1.0);

        const double revNorm = (1.0 - revDepth) * revBase + revDepth * smoothed[Reverb];
        const float revFeedback = (float) (0.70 + 0.28 * revNorm);

        // Liquid: frecuencia (phaser) o retardo (flanger) según la curva.
        const double liqNorm = (1.0 - liqDepth) * liqBase + liqDepth * smoothed[LiquidShaper];
        const float liqFeedbackClamped = juce::jmin(liqFb, 0.9f);

        // Time: la curva elige velocidad del lector o bucle, según el modo.
        const double timeNorm = (1.0 - tmDepth) * tmBase + tmDepth * smoothed[TimeShaper];
        const double sliceSamples = 0.005 * sampleRate * std::pow(100.0, (double) tmSlice);
        const bool tmGate = timeNorm > 0.5;
        double tSpeed = 1.0;
        double tLoop = 0.0;
        switch (tmMode)
        {
            case 0: tLoop = tmGate ? sliceSamples : 0.0; break;                          // Stutter
            case 1: tLoop = tmGate ? sliceSamples : 0.0; tSpeed = tmGate ? -1.0 : 1.0;   // Reverse
                    break;
            case 2: tSpeed = timeNorm; break;                                            // Tape-stop
            case 3: tLoop = sliceSamples; tSpeed = (timeNorm - 0.5) * 4.0; break;        // Scratch
            case 4: tSpeed = 0.5 + 0.5 * timeNorm; break;                                // Half-time
            default: break;
        }

        // Noise: la curva modula la amplitud entre -60 dB y 0 dB, escalada por Amount.
        const double nzNorm = (1.0 - nzDepth) * nzBase + nzDepth * smoothed[NoiseShaper];
        const float nzAmp = nzMix * (float) std::pow(10.0, 3.0 * nzNorm - 3.0);

        // ---- Cadena en el orden elegido en el rack ----
        // Efectos de un canal: cada canal usa su propio estado.
        auto processChannel = [&](int m, int ch, float x) -> float
        {
            switch (m)
            {
                case TimeShaper:
                    if (tmMix > 0.0f)
                    {
                        const float y = timeEngines[(size_t) ch].process(x, tSpeed, tLoop);
                        x = (1.0f - tmMix) * x + tmMix * y;
                    }
                    return x;

                case Pitch:
                    if (pitchMix > 0.0f)
                    {
                        const float y = pitchShifters[(size_t) ch].process(x, ratio);
                        x = (1.0f - pitchMix) * x + pitchMix * y;
                    }
                    return x;

                case Volume:
                    return x * volFinal;

                case Filter:
                    if (filterMix > 0.0f)
                    {
                        const double v3 = (double) x - svfIc2[ch];
                        const double v1 = a1 * svfIc1[ch] + a2 * v3;
                        const double v2 = svfIc2[ch] + a2 * svfIc1[ch] + a3 * v3;
                        svfIc1[ch] = 2.0 * v1 - svfIc1[ch];
                        svfIc2[ch] = 2.0 * v2 - svfIc2[ch];

                        const double low = v2;
                        const double band = v1;
                        const double high = (double) x - k * v1 - v2;
                        double y = low;
                        switch (filterType)
                        {
                            case 1: y = high; break;
                            case 2: y = band; break;
                            case 3: y = low + high; break;
                            default: break;
                        }
                        x = (float) ((1.0f - filterMix) * x + filterMix * y);
                    }
                    return x;

                case Drive:
                    if (driveMix > 0.0f && driveNorm > 1e-4)
                    {
                        const float wet = shapeSample(x * driveGain, driveType) * driveMakeup;
                        x = (1.0f - driveMix) * x + driveMix * wet;
                    }
                    return x;

                case Crush:
                    if (crushMix > 0.0f && crushNorm > 1e-4)
                    {
                        crushAcc[ch] += 1.0;
                        if (crushAcc[ch] >= crushHold)
                        {
                            crushAcc[ch] -= crushHold;
                            crushHeld[ch] = (float) (std::round(x * crushLevels) / crushLevels);
                        }
                        x = (1.0f - crushMix) * x + crushMix * crushHeld[ch];
                    }
                    return x;

                case LiquidShaper:
                    if (liqMix > 0.0f)
                    {
                        float y = x;
                        if (liqType == 0)
                        {
                            const double fc = juce::jmin(200.0 * std::pow(2.0, liqNorm * 6.0), 0.45 * sampleRate);
                            const double g = std::tan(juce::MathConstants<double>::pi * fc / sampleRate);
                            y = 0.5f * phasers[(size_t) ch].process(x, g, liqFeedbackClamped);
                        }
                        else
                        {
                            const double delaySamples = (1.0 + liqNorm * 9.0) * 0.001 * sampleRate;
                            const float fl = flangers[(size_t) ch].process(
                                x + liqFeedbackClamped * flangerLast[(size_t) ch], delaySamples);
                            flangerLast[(size_t) ch] = fl;
                            y = 0.5f * (x + fl);
                        }
                        x = (1.0f - liqMix) * x + liqMix * y;
                    }
                    return x;

                case Reverb:
                    if (revMix > 0.0f)
                    {
                        const float y = reverbChannels[(size_t) ch].process(x, revFeedback, 0.25f);
                        x = (1.0f - revMix) * x + revMix * y;
                    }
                    return x;

                default:
                    return x;
            }
        };

        std::array<float, 2> chOut { 0.0f, 0.0f };
        for (int ch = 0; ch < numChannels; ++ch)
            chOut[(size_t) ch] = buffer.getSample(ch, i) * inGainLin;

        for (int step = 0; step < (int) NumModules; ++step)
        {
            const int m = order[(size_t) step];

            // Fundido de entrada/salida del módulo: evita clicks al activar, desactivar, añadir o quitar.
            auto& fg = fadeGain[(size_t) m];
            const double fgTarget = onTarget[(size_t) m];
            if (fg != fgTarget)
                fg = fgTarget > fg ? juce::jmin(fgTarget, fg + slewStep) : juce::jmax(fgTarget, fg - slewStep);
            if (fg <= 0.0)
                continue;
            const std::array<float, 2> fadePre = chOut;

            if (m == Pan)
            {
                if (numChannels == 2 && panMix > 0.0f)
                {
                    float L = chOut[0];
                    float R = chOut[1];
                    const double panNorm = (1.0 - panDepth) * panBase + panDepth * smoothed[Pan];
                    const double pos = panNorm * 2.0 - 1.0;          // -1 izquierda, +1 derecha
                    const double theta = (pos + 1.0) * juce::MathConstants<double>::pi / 4.0;
                    const float gL = (float) (std::sqrt(2.0) * std::cos(theta));
                    const float gR = (float) (std::sqrt(2.0) * std::sin(theta));

                    const double haasSamples = panHaas * smoothed[Pan] * haasMaxSamples;
                    R = haasDelays[1].process(R, haasSamples);

                    const float Lp = L * gL;
                    const float Rp = R * gR;
                    L = (1.0f - panMix) * L + panMix * Lp;
                    R = (1.0f - panMix) * R + panMix * Rp;
                    chOut[0] = L;
                    chOut[1] = R;
                }
            }
            else if (m == Width)
            {
                if (numChannels == 2 && widthMix > 0.0f)
                {
                    const double widthNorm = (1.0 - widthDepth) * widthBase + widthDepth * smoothed[Width];
                    const float widthScale = (float) (widthNorm * 2.0);
                    const float L = chOut[0];
                    const float R = chOut[1];
                    const float M = 0.5f * (L + R);
                    const float S = 0.5f * (L - R) * widthScale;
                    chOut[0] = (1.0f - widthMix) * L + widthMix * (M + S);
                    chOut[1] = (1.0f - widthMix) * R + widthMix * (M - S);
                }
            }
            else if (m == NoiseShaper)
            {
                if (nzMix > 0.0f)
                {
                    const float n = noiseGen.next(nzType) * nzAmp;
                    for (int ch = 0; ch < numChannels; ++ch)
                        chOut[(size_t) ch] += n;
                }
            }
            else
            {
                for (int ch = 0; ch < numChannels; ++ch)
                    chOut[(size_t) ch] = processChannel(m, ch, chOut[(size_t) ch]);
            }

            if (fg < 1.0)
                for (int ch = 0; ch < numChannels; ++ch)
                    chOut[(size_t) ch] = fadePre[(size_t) ch] + (chOut[(size_t) ch] - fadePre[(size_t) ch]) * (float) fg;
        }

        // ---- Compresor sobre la salida de la cadena ----
        if (compOnV)
        {
            const float peak = juce::jmax(std::abs(chOut[0]), std::abs(chOut[1]));
            const double lvlDb = juce::Decibels::gainToDecibels((double) peak, -120.0);
            const double over = lvlDb - compThrV;
            const double targetRed = over > 0.0 ? over * (1.0 - 1.0 / compRatioV) : 0.0;
            compEnv += (targetRed - compEnv) * (targetRed > compEnv ? compAtkC : compRelC);
        }
        const float compGain = compOnV ? (float) juce::Decibels::decibelsToGain(compMakeupDb - compEnv) : 1.0f;

        // ---- Salida: compresor, Master Dry/Wet y ganancia de salida ----
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float wet = chOut[(size_t) ch] * compGain;
            const float mixed = (1.0f - masterMixV) * dryIn[(size_t) ch] + masterMixV * wet;
            buffer.setSample(ch, i, mixed * outGainLin);
        }

        // ---- Visualización: máximo con signo cada 64 muestras ----
        const float outL0 = chOut[0];
        if (std::abs(outL0) > std::abs(scopeMaxVal))
            scopeMaxVal = outL0;
        if (++scopeCount >= scopeDecimation)
        {
            scope.push(scopeMaxVal);
            scopeMaxVal = 0.0f;
            scopeCount = 0;
        }

        // ---- Avance de fase ----
        for (size_t m = 0; m < (size_t) NumModules; ++m)
        {
            modPhase[m] += incM[m];
            modPhase[m] -= std::floor(modPhase[m]);
        }
    }

    // Salida: si algún módulo ha producido NaN o infinito, se silencia el bloque y se reinicia el estado.
    bool badOutput = false;
    for (int ch = 0; ch < buffer.getNumChannels() && !badOutput; ++ch)
    {
        const auto* d = buffer.getReadPointer(ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (!std::isfinite(d[i])) { badOutput = true; break; }
    }
    if (badOutput)
    {
        buffer.clear();
        resetDsp();
    }

    // Carga de CPU: tiempo de proceso frente al tiempo real que dura el bloque.
    const double elapsedMs = juce::Time::getMillisecondCounterHiRes() - cpuStartMs;
    const double budgetMs = 1000.0 * (double) numSamples / sampleRate;
    if (budgetMs > 0.0)
        cpuLoad.store((float) (elapsedMs / budgetMs));
}

namespace
{
// Asigna un valor real a un parámetro del APVTS desde el hilo de la interfaz.
void setFactoryParam(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    if (auto* param = apvts.getParameter(id))
        param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(value));
}
}

juce::String ShaperBloxProcessor::getFactoryPresetName(int index)
{
    static const juce::StringArray names { "Trance Gate", "Stutter Glitch", "Tape Stop", "Filter Sweep",
                                           "Dub Space", "Phaser Wash", "Vinyl Dust", "Bitcrush Pulse" };
    return names[juce::jlimit(0, names.size() - 1, index)];
}

void ShaperBloxProcessor::loadFactoryPreset(int index)
{
    // Punto de partida: todos los parámetros y curvas en su valor por defecto.
    for (auto* param : getParameters())
        param->setValueNotifyingHost(param->getDefaultValue());
    for (auto& c : curves)
        c.loadPreset(0);

    auto add = [this](int m) { setEffectAdded(m, true); };
    auto sync = [this](int m, int division)
    {
        setFactoryParam(apvts, envPrefix(m) + "TMode", 1.0f);
        setFactoryParam(apvts, envPrefix(m) + "Div", (float) division);
    };
    auto P = [this](const juce::String& id, float v) { setFactoryParam(apvts, id, v); };

    switch (juce::jlimit(0, getNumFactoryPresets() - 1, index))
    {
        case 0: // Trance Gate: volumen en corte rítmico (cuadrada, 1/8)
            add(Volume);
            P("amount", 1.0f); P("mix", 1.0f);
            curves[Volume].loadPreset(4);
            sync(Volume, 1);
            break;

        case 1: // Stutter Glitch: TimeShaper en stutter sobre cuadrada de 1/4
            add(TimeShaper);
            P("tmMode", 0.0f); P("tmBase", 0.0f); P("tmDepth", 1.0f); P("tmSlice", 0.5f); P("tmMix", 1.0f);
            curves[TimeShaper].loadPreset(4);
            sync(TimeShaper, 2);
            break;

        case 2: // Tape Stop: el tiempo se frena en cada compás
            add(TimeShaper);
            P("tmMode", 2.0f); P("tmBase", 1.0f); P("tmDepth", 1.0f); P("tmMix", 1.0f);
            curves[TimeShaper].loadPreset(2);
            sync(TimeShaper, 4);
            break;

        case 3: // Filter Sweep: paso bajo con barrido triangular de 1 compás
            add(Filter);
            P("filterType", 0.0f); P("filterMix", 1.0f); P("filterBase", 0.2f); P("filterDepth", 1.0f); P("filterRes", 0.5f);
            curves[Filter].loadPreset(3);
            sync(Filter, 4);
            break;

        case 4: // Dub Space: reverb y paneo con Haas
            add(Reverb);
            P("revMix", 0.5f); P("revBase", 0.6f); P("revDepth", 0.4f);
            curves[Reverb].loadPreset(0);
            add(Pan);
            P("panMix", 0.5f); P("panHaas", 0.3f); P("panBase", 0.5f); P("panDepth", 0.5f);
            curves[Pan].loadPreset(1);
            sync(Pan, 3);
            break;

        case 5: // Phaser Wash: phaser lento sobre triangular de 1/4
            add(LiquidShaper);
            P("liqType", 0.0f); P("liqMix", 0.7f); P("liqFeedback", 0.4f); P("liqBase", 0.3f); P("liqDepth", 0.8f);
            curves[LiquidShaper].loadPreset(3);
            sync(LiquidShaper, 2);
            break;

        case 6: // Vinyl Dust: capa de crepitar constante
            add(NoiseShaper);
            P("nzType", 2.0f); P("nzMix", 0.3f); P("nzBase", 0.2f); P("nzDepth", 0.3f);
            curves[NoiseShaper].loadPreset(0);
            break;

        default: // 7 Bitcrush Pulse: bits y frecuencia en pulsos de 1/4
            add(Crush);
            P("crushMode", 2.0f); P("crushMix", 1.0f); P("crushBase", 0.3f); P("crushDepth", 0.8f);
            curves[Crush].loadPreset(4);
            sync(Crush, 2);
            break;
    }
}

void ShaperBloxProcessor::resetDsp() noexcept
{
    for (size_t ch = 0; ch < 2; ++ch)
    {
        svfIc1[ch] = svfIc2[ch] = 0.0;
        crushAcc[ch] = 0.0;
        crushHeld[ch] = 0.0f;

        pitchShifters[ch].reset();
        reverbChannels[ch].reset();
        haasDelays[ch].reset();
        timeEngines[ch].reset();
        phasers[ch].reset();
        flangers[ch].reset();
        flangerLast[ch] = 0.0f;
        dryIn[ch] = 0.0f;
    }

    // Seguidores y suavizados vuelven a la posición actual de cada curva.
    const double offsetNow = params.offset->load();
    for (size_t m = 0; m < (size_t) NumModules; ++m)
    {
        const double v = curves[m].evaluate(modPhase[m] + offsetNow);
        curveSmooth[m] = v;
        slewVal[m] = v;
        smoothed[m] = v;
    }
    envState.fill(EnvState {});
    compEnv = 0.0;
    inputEnv = 0.0f;
    audioAboveM.fill(false);

    scope.clear();
    scopeMaxVal = 0.0f;
    scopeCount = 0;
}

void ShaperBloxProcessor::moveEffectTo(int module, int position)
{
    auto order = getChainOrder();
    std::vector<int> v(order.begin(), order.end());

    const auto it = std::find(v.begin(), v.end(), module);
    if (it == v.end())
        return;

    v.erase(it);
    const int clamped = juce::jlimit(0, (int) v.size(), position);
    v.insert(v.begin() + clamped, module);

    for (size_t i = 0; i < v.size(); ++i)
        chainSlots[i].store(v[i]);
}

juce::AudioProcessorEditor* ShaperBloxProcessor::createEditor()
{
    return new ShaperBloxEditor(*this);
}

void ShaperBloxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    juce::StringArray orderNames;
    for (const auto m : getChainOrder())
        orderNames.add(juce::String(m));
    state.setProperty("chainOrder", orderNames.joinIntoString(","), nullptr);
    for (int m = 0; m < NumModules; ++m)
        state.setProperty("curve" + juce::String(m), curves[(size_t) m].serialize(), nullptr);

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

    // Cada parámetro se restaura de forma explícita. Reemplazar el árbol entero no siempre
    // actualiza todos los valores (el host puede seguir con los suyos), y así se evita que
    // se pierdan ajustes al reabrir el proyecto.
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        const auto child = tree.getChild(i);
        if (! child.hasType("PARAM"))
            continue;

        const auto id = child.getProperty("id").toString();
        if (auto* param = apvts.getParameter(id))
            if (child.hasProperty("value"))
            {
                const float value = (float) (double) child.getProperty("value");
                param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(value));
            }
    }

    // Orden del rack guardado; si falta o no es válido, se mantiene el actual.
    const auto parts = juce::StringArray::fromTokens(tree.getProperty("chainOrder").toString(), ",", "");
    if (parts.size() == (int) NumModules)
    {
        std::array<int, NumModules> loaded {};
        std::array<bool, NumModules> seen {};
        bool valid = true;
        for (int i = 0; i < (int) NumModules && valid; ++i)
        {
            const int v = parts[i].getIntValue();
            if (v < 0 || v >= (int) NumModules || seen[(size_t) v])
                valid = false;
            else
                seen[(size_t) v] = true, loaded[(size_t) i] = v;
        }
        if (valid)
            for (size_t i = 0; i < (size_t) NumModules; ++i)
                chainSlots[i].store(loaded[i]);
    }

    for (int m = 0; m < NumModules; ++m)
    {
        const auto text = tree.getProperty("curve" + juce::String(m)).toString();
        if (text.isNotEmpty())
            curves[(size_t) m].deserialize(text);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShaperBloxProcessor();
}
