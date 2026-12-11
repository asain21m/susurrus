#pragma once

#include <cmath>
#include <vector>
#include <algorithm>

namespace vfx::dsp
{

constexpr float kTwoPi = 6.283185307179586f;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Coefficient for a one-pole smoother/filter with the given time constant.
inline float timeCoef (float ms, double sampleRate) noexcept
{
    return ms <= 0.0f ? 0.0f : std::exp (-1.0f / (ms * 0.001f * (float) sampleRate));
}

struct OnePoleLP
{
    float a = 1.0f, z = 0.0f;
    void setCutoff (float hz, double sr) noexcept { a = 1.0f - std::exp (-kTwoPi * hz / (float) sr); }
    float process (float x) noexcept { z += a * (x - z); return z; }
    void reset() noexcept { z = 0.0f; }
};

struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (float hz, double sr) noexcept { lp.setCutoff (hz, sr); }
    float process (float x) noexcept { return x - lp.process (x); }
    void reset() noexcept { lp.reset(); }
};

// Circular buffer with fractional (cubic Hermite) reads. Read after push:
// read(1) returns the most recently pushed sample.
class DelayBuffer
{
public:
    void allocate (int maxDelaySamples)
    {
        int size = 1;
        while (size < maxDelaySamples + 8)
            size <<= 1;
        data.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }

    void clear() { std::fill (data.begin(), data.end(), 0.0f); }

    void push (float x) noexcept
    {
        data[(size_t) writePos] = x;
        writePos = (writePos + 1) & mask;
    }

    float readInt (int delay) const noexcept { return data[(size_t) ((writePos - delay) & mask)]; }

    float readLinear (float delay) const noexcept
    {
        const int d = (int) delay;
        const float frac = delay - (float) d;
        const float a = readInt (d), b = readInt (d + 1);
        return a + (b - a) * frac;
    }

    float readCubic (float delay) const noexcept
    {
        const int d = (int) delay;
        const float t = delay - (float) d;
        const float xm1 = readInt (d - 1), x0 = readInt (d), x1 = readInt (d + 1), x2 = readInt (d + 2);
        const float c0 = x0;
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    int capacity() const noexcept { return mask + 1; }

private:
    std::vector<float> data { 0.0f };
    int mask = 0, writePos = 0;
};

// Schroeder allpass used for diffusion.
class Allpass
{
public:
    void allocate (int maxDelay) { buf.allocate (maxDelay + 4); }
    void setDelay (int d) noexcept { delay = std::max (1, d); }
    void clear() { buf.clear(); }

    float process (float x, float g) noexcept
    {
        const float delayed = buf.readInt (delay);
        const float w = x + g * delayed;
        buf.push (w);
        return delayed - g * w;
    }

private:
    DelayBuffer buf;
    int delay = 1;
};

// Delay-line pitch shifter (two crossfaded taps). Used an octave up for the shimmer reverb.
class PitchShifter
{
public:
    void prepare (double sampleRate)
    {
        window = (float) (0.05 * sampleRate); // 50 ms grains
        buf.allocate ((int) window + 16);
        reset();
    }
    void reset() { buf.clear(); phase = 0.0f; }

    float process (float x, float ratio) noexcept
    {
        buf.push (x);
        phase += (ratio - 1.0f);
        if (phase >= window) phase -= window;
        if (phase < 0.0f) phase += window;

        float out = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            float ph = phase + (float) k * window * 0.5f;
            if (ph >= window) ph -= window;
            const float d = window - ph + 2.0f;       // delay shrinks -> pitch goes up
            const float w = std::sin (3.14159265f * ph / window); // sine window: taps sum to ~constant power
            out += buf.readLinear (d) * w * w;
        }
        return out;
    }

private:
    DelayBuffer buf;
    float window = 2400.0f, phase = 0.0f;
};

// Cheap smooth saturation (tanh approximation), unity slope at 0.
inline float softClip (float x) noexcept
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

} // namespace vfx::dsp
