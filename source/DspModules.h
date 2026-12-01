#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <vector>

// Bloques de DSP de la Fase 3 (header-only).
// Todos procesan una muestra cada vez, para que la curva modifique el parámetro muestra a muestra.

// ---------------------------------------------------------------------------
// Línea de retardo con interpolación lineal.
// ---------------------------------------------------------------------------
class DelayLine
{
public:
    void prepare(int maxSamples)
    {
        buf.assign((size_t) juce::jmax(2, maxSamples), 0.0f);
        idx = 0;
    }

    float process(float x, double delaySamples) noexcept
    {
        buf[(size_t) idx] = x;
        const int size = (int) buf.size();
        double pos = (double) idx - juce::jlimit(0.0, (double) size - 2.0, delaySamples);
        while (pos < 0.0) pos += size;
        const int i0 = (int) pos;
        const float frac = (float) (pos - i0);
        const float a = buf[(size_t) i0 % (size_t) size];
        const float b = buf[(size_t) (i0 + 1) % (size_t) size];
        idx = (idx + 1) % size;
        return a + (b - a) * frac;
    }

private:
    std::vector<float> buf;
    int idx = 0;
};

// ---------------------------------------------------------------------------
// Pitch shifter granular de dos cabezales (Hann desfasado 50 %).
// La velocidad de lectura se controla con el ratio; la curva puede hacer glides
// (pendiente continua) o arpegios (escalones).
// ---------------------------------------------------------------------------
class PitchShifter
{
public:
    void prepare(double sampleRate)
    {
        window = 0.05 * sampleRate;                // 50 ms de ventana
        delay.assign((size_t) (0.25 * sampleRate), 0.0f);
        writeIdx = 0;
        d1 = 0.0;
        d2 = window * 0.5;
    }

    // ratio = 2^(semitonos/12). Devuelve la señal desplazada.
    float process(float x, double ratio) noexcept
    {
        const int size = (int) delay.size();
        delay[(size_t) writeIdx] = x;

        auto read = [&](double d)
        {
            double pos = (double) writeIdx - d;
            while (pos < 0.0) pos += size;
            const int i0 = (int) pos % size;
            const int i1 = (i0 + 1) % size;
            const float frac = (float) (pos - std::floor(pos));
            return delay[(size_t) i0] * (1.0f - frac) + delay[(size_t) i1] * frac;
        };

        const double w1 = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * d1 / window);
        const double w2 = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * d2 / window);
        const float out = (float) (w1 * read(d1) + w2 * read(d2));

        const double step = 1.0 - ratio;
        d1 += step;
        d2 += step;
        if (d1 < 0.0) d1 += window; if (d1 >= window) d1 -= window;
        if (d2 < 0.0) d2 += window; if (d2 >= window) d2 -= window;

        writeIdx = (writeIdx + 1) % size;
        return out;
    }

    int getLatencySamples() const noexcept { return (int) (window * 0.5); }

private:
    std::vector<float> delay;
    int writeIdx = 0;
    double window = 2205.0;
    double d1 = 0.0, d2 = 0.0;
};

// ---------------------------------------------------------------------------
// Reverb tipo Freeverb (8 combs + 4 allpass) por canal.
// El feedback de los combs es el "decay" que modula la curva.
// ---------------------------------------------------------------------------
class FreeverbChannel
{
public:
    void prepare(double sampleRate, int spread)
    {
        const double scale = sampleRate / 44100.0;
        static const int combLen[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apLen[4] = { 556, 441, 341, 225 };

        for (size_t i = 0; i < 8; ++i)
        {
            combBuf[i].assign((size_t) (combLen[i] * scale) + spread, 0.0f);
            combIdx[i] = 0;
            combStore[i] = 0.0f;
        }
        for (size_t i = 0; i < 4; ++i)
        {
            apBuf[i].assign((size_t) (apLen[i] * scale) + spread, 0.0f);
            apIdx[i] = 0;
        }
    }

    float process(float in, float feedback, float damp) noexcept
    {
        const float input = in * 0.2f;
        float sum = 0.0f;
        for (size_t i = 0; i < 8; ++i)
        {
            auto& buf = combBuf[i];
            const float out = buf[(size_t) combIdx[i]];
            combStore[i] = out * (1.0f - damp) + combStore[i] * damp;
            buf[(size_t) combIdx[i]] = input + combStore[i] * feedback;
            combIdx[i] = (combIdx[i] + 1) % (int) buf.size();
            sum += out;
        }

        float out = sum * 0.125f;
        for (size_t i = 0; i < 4; ++i)
        {
            auto& buf = apBuf[i];
            const float bufOut = buf[(size_t) apIdx[i]];
            const float y = -out + bufOut;
            buf[(size_t) apIdx[i]] = out + bufOut * 0.5f;
            apIdx[i] = (apIdx[i] + 1) % (int) buf.size();
            out = y;
        }
        return out;
    }

private:
    std::array<std::vector<float>, 8> combBuf;
    std::array<int, 8> combIdx {};
    std::array<float, 8> combStore {};
    std::array<std::vector<float>, 4> apBuf;
    std::array<int, 4> apIdx {};
};
