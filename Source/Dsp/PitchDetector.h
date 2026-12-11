#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace vfx::ui
{

// Pitch detection for the tuner (header-only so tools/HostCheck can test it).
class PitchDetector
{
public:
    // returns the frequency in Hz, or 0 when there is no clear pitch / the signal is too quiet
    float detect (const float* x, int n, double rate);
    float lastLevelDb = -100.0f;

private:
    std::vector<float> diff;
};

// ===========================================================================
// YIN (de Cheveigné & Kawahara): cumulative mean normalised difference, first dip under a threshold,
// parabolic refinement. Works on the ~12 kHz decimated input, 30 Hz (low B on a 5-string bass) .. 1.4 kHz.
inline float PitchDetector::detect (const float* x, int n, double rate)
{
    double energy = 0.0;
    for (int i = 0; i < n; ++i)
        energy += (double) x[i] * x[i];
    lastLevelDb = (float) juce::Decibels::gainToDecibels (std::sqrt (energy / juce::jmax (1, n)), -100.0);
    if (lastLevelDb < -55.0f)
        return 0.0f;

    const int tauMin = juce::jmax (2, (int) (rate / 1400.0));
    const int tauMax = juce::jmin (n / 2, (int) (rate / 28.0));
    const int w = n - tauMax;
    if (w <= tauMax / 2)
        return 0.0f;

    diff.assign ((size_t) tauMax + 2, 0.0f);
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double sum = 0.0;
        for (int j = 0; j < w; ++j)
        {
            const float d = x[j] - x[j + tau];
            sum += (double) d * d;
        }
        diff[(size_t) tau] = (float) sum;
    }

    // cumulative mean normalisation
    diff[0] = 1.0f;
    double running = 0.0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        running += diff[(size_t) tau];
        diff[(size_t) tau] = running > 0.0 ? (float) (diff[(size_t) tau] * tau / running) : 1.0f;
    }

    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
        if (diff[(size_t) tau] < 0.12f)
        {
            while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    if (best < 0)
        return 0.0f;

    // parabolic interpolation around the dip
    const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
    const float denom = a - 2.0f * b + c;
    const float shift = std::abs (denom) > 1e-9f ? 0.5f * (a - c) / denom : 0.0f;
    return (float) (rate / ((float) best + juce::jlimit (-1.0f, 1.0f, shift)));
}

} // namespace vfx::ui
