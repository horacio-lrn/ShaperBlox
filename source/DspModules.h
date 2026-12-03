#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

    void reset() noexcept { std::fill(buf.begin(), buf.end(), 0.0f); }

    float process(float x, double delaySamples) noexcept
    {
        if (!std::isfinite(delaySamples)) delaySamples = 0.0;   // evita índices no válidos con NaN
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
        if (!std::isfinite(ratio)) ratio = 1.0;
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

    void reset() noexcept
    {
        std::fill(delay.begin(), delay.end(), 0.0f);
        writeIdx = 0;
        d1 = 0.0;
        d2 = window * 0.5;
    }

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

    void reset() noexcept
    {
        for (auto& b : combBuf) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : apBuf) std::fill(b.begin(), b.end(), 0.0f);
        combIdx.fill(0);
        combStore.fill(0.0f);
        apIdx.fill(0);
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

// ---------------------------------------------------------------------------
// Phaser: 4 etapas allpass de primer orden. La frecuencia de los notches
// la fija la curva. Devuelve dry + allpass (genera muescas).
// ---------------------------------------------------------------------------
class PhaserChannel
{
public:
    void reset() noexcept
    {
        x1.fill(0.0);
        y1.fill(0.0);
        fb = 0.0;
    }

    // g = tan(pi * fc / sampleRate)
    float process(float in, double g, double feedback) noexcept
    {
        const double a = (g - 1.0) / (g + 1.0);
        double x = (double) in + feedback * fb;
        for (size_t s = 0; s < 4; ++s)
        {
            const double y = a * x + x1[s] - a * y1[s];
            x1[s] = x;
            y1[s] = y;
            x = y;
        }
        fb = x;
        return (float) ((double) in + x);
    }

private:
    std::array<double, 4> x1 {}, y1 {};
    double fb = 0.0;
};

// ---------------------------------------------------------------------------
// Motor de tiempo: lector variable sobre un buffer de 4 s.
//   speed = 1 normal, 0 parado (tape-stop), 0.5 half-time, negativo = reversa.
//   loop > 1 fija un bucle de esa longitud en muestras (stutter, scratch, reversa).
// ---------------------------------------------------------------------------
class TimeEngine
{
public:
    void prepare(double sampleRate)
    {
        size = (long long) (4.0 * sampleRate);
        buf.assign((size_t) size, 0.0f);
        writeCount = 0;
        readPos = 0.0;
        winStart = 0.0;
        loopLen = 0.0;
        stuttering = false;
        fadeLeft = 0;
    }

    void reset() noexcept
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
        stuttering = false;
        loopLen = 0.0;
        winStart = 0.0;
        fadeLeft = 0;
        readPos = (double) writeCount - 2.0;
    }

    float process(float x, double speed, double loop) noexcept
    {
        if (!std::isfinite(speed)) speed = 0.0;
        if (!std::isfinite(loop)) loop = 0.0;
        buf[(size_t) (writeCount % size)] = x;
        ++writeCount;
        const double wr = (double) writeCount;

        const double prev = readPos;
        double cont = 0.0;        // posición que llevaría la lectura anterior sin el salto
        bool jumped = false;

        if (loop > 1.0)
        {
            if (!stuttering || std::abs(loop - loopLen) > 0.5)
            {
                stuttering = true;
                loopLen = loop;
                winStart = juce::jmax(0.0, wr - loop);
                cont = prev + speed;
                readPos = winStart;
                jumped = true;
            }

            readPos += speed;
            const double winEnd = winStart + loopLen;
            if (readPos >= winEnd)        { cont = readPos; readPos -= loopLen; jumped = true; }
            else if (readPos < winStart)  { cont = readPos; readPos += loopLen; jumped = true; }
        }
        else
        {
            stuttering = false;
            const double delay = wr - readPos;
            if (delay > (double) size - 8.0)      { readPos = wr - 1024.0; cont = prev + speed; jumped = true; }
            else if (delay < 2.0)                 { readPos = wr - 2.0;    cont = prev + speed; jumped = true; }
            readPos += speed;
        }

        // Anti-Click: al saltar, la lectura anterior se funde hacia la nueva durante fadeLen muestras.
        if (jumped && fadeLen > 0)
        {
            fadePos = juce::jmin(cont, wr - 1.0);
            fadeLeft = fadeLen;
        }

        float out = sample(readPos);
        if (fadeLeft > 0)
        {
            const float w = juce::jlimit(0.0f, 1.0f, (float) fadeLeft / (float) juce::jmax(1, fadeLen));
            out = (1.0f - w) * out + w * sample(fadePos);
            fadePos += speed;
            --fadeLeft;
        }
        return out;
    }

    // Longitud del micro-fundido en muestras (0 = desactivado). Lo fija el procesador cada bloque.
    int fadeLen = 0;


private:
    float sample(double p) const noexcept
    {
        if (!(p >= 0.0) || p > 1.0e12) return 0.0f;   // NaN, negativo o fuera de rango
        const auto i0 = (long long) p;
        const float f = (float) (p - (double) i0);
        const float a = buf[(size_t) (i0 % size)];
        const float b = buf[(size_t) ((i0 + 1) % size)];
        return a + (b - a) * f;
    }

    std::vector<float> buf;
    long long size = 0;
    long long writeCount = 0;
    double readPos = 0.0;
    double winStart = 0.0;
    double loopLen = 0.0;
    bool stuttering = false;
    int fadeLeft = 0;
    double fadePos = 0.0;
};

// ---------------------------------------------------------------------------
// Generadores de ruido: 0 White, 1 Pink, 2 Vinyl (crepitar), 3 Hiss (paso alto).
// Salida aproximada en [-1, 1].
// ---------------------------------------------------------------------------
class NoiseGen
{
public:
    float next(int type) noexcept
    {
        switch (type)
        {
            case 1:  return pink();
            case 2:  return vinyl();
            case 3:  return hiss();
            default: return white();
        }
    }

private:
    std::uint32_t state = 0x9E3779B9u;
    std::array<float, 7> b {};
    float crack = 0.0f;
    float prevWhite = 0.0f;

    float white() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float) state * (2.0f / 4294967296.0f) - 1.0f;
    }

    // Paul Kellet, filtro de 7 polos (ruido rosa).
    float pink() noexcept
    {
        const float w = white();
        b[0] = 0.99886f * b[0] + w * 0.0555179f;
        b[1] = 0.99332f * b[1] + w * 0.0750759f;
        b[2] = 0.96900f * b[2] + w * 0.1538520f;
        b[3] = 0.86650f * b[3] + w * 0.3104856f;
        b[4] = 0.55000f * b[4] + w * 0.5329522f;
        b[5] = -0.7616f * b[5] - w * 0.0168980f;
        const float out = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f;
        b[6] = w * 0.115926f;
        return out * 0.11f;
    }

    float vinyl() noexcept
    {
        const float w = white();
        if (std::abs(w) > 0.9993f) crack = w;   // chasquido aislado
        else                       crack *= 0.7f;
        return crack * 0.6f + pink() * 0.04f;
    }

    float hiss() noexcept
    {
        const float w = white();
        const float y = w - prevWhite;          // paso alto suave
        prevWhite = w;
        return y * 0.25f;
    }
};
