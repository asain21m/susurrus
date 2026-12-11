#pragma once

#include "DspUtils.h"

#include <array>

namespace vfx::dsp
{

// 8-line feedback delay network reverb:
// predelay -> input diffusion (allpasses) -> FDN with Hadamard feedback matrix,
// per-line damping and slow modulation -> wet low cut.
class FdnReverb
{
public:
    static constexpr int N = 8;

    void prepare (double newSampleRate)
    {
        sr = newSampleRate;
        const float scale = (float) (sr / 1000.0);

        predelay.allocate ((int) (kMaxPredelayMs * scale) + 4);

        for (int i = 0; i < N; ++i)
        {
            lines[(size_t) i].allocate ((int) (kLineMs[i] * kMaxSize * scale) + 64);
            curLen[(size_t) i] = targetLen[(size_t) i] = kLineMs[i] * scale;
        }

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < kNumDiffusers; ++i)
            {
                auto& ap = diffusers[(size_t) c][(size_t) i];
                const float ms = kDiffuserMs[i] * (c == 0 ? 1.0f : 1.087f);
                ap.allocate ((int) (ms * kMaxSize * scale) + 4);
                ap.setDelay ((int) (ms * scale));
            }

        reset();
        updateCoefficients();
    }

    void reset()
    {
        predelay.clear();
        for (auto& l : lines) l.clear();
        for (auto& c : diffusers) for (auto& ap : c) ap.clear();
        for (auto& d : damp) d.reset();
        for (auto& h : wetHP) h.reset();
        lfoPhase = 0.0f;
    }

    void setParameters (float decaySeconds, float size01, float predelayMs, float dampingHz,
                        float modulation01, float lowCutHz, float diffusion01)
    {
        decay = std::max (0.1f, decaySeconds);
        size = size01;
        predelaySamples = std::clamp (predelayMs, 0.0f, kMaxPredelayMs) * (float) (sr / 1000.0);
        dampHz = dampingHz;
        mod = modulation01;
        lowCut = lowCutHz;
        diffusion = diffusion01;
        updateCoefficients();
    }

    // Writes the wet signal only.
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
    {
        const float lfoInc = kTwoPi * 0.43f / (float) sr;
        const float modDepth = mod * 12.0f * (float) (sr / 48000.0);
        const float apGain = 0.45f + 0.3f * diffusion;
        constexpr float hadamardScale = 0.35355339f; // 1/sqrt(8)

        for (int n = 0; n < numSamples; ++n)
        {
            // predelay (mono sum keeps image stable, stereo comes from the FDN taps)
            predelay.push (0.5f * (inL[n] + inR[n]));
            const float pre = predelaySamples < 1.0f ? predelay.readInt (1) : predelay.readLinear (predelaySamples);

            float dl = pre, dr = pre;
            for (int i = 0; i < kNumDiffusers; ++i)
            {
                dl = diffusers[0][(size_t) i].process (dl, apGain);
                dr = diffusers[1][(size_t) i].process (dr, apGain);
            }

            lfoPhase += lfoInc;
            if (lfoPhase > kTwoPi) lfoPhase -= kTwoPi;

            std::array<float, N> x;
            for (int i = 0; i < N; ++i)
            {
                auto& len = curLen[(size_t) i];
                len += (targetLen[(size_t) i] - len) * 0.0002f;
                const float m = modDepth * std::sin (lfoPhase + (float) i * 0.785398f);
                x[(size_t) i] = lines[(size_t) i].readLinear (std::max (2.0f, len + m));
            }

            // taps before the matrix give decorrelated L/R
            const float yl = x[0] - x[2] + x[4] - x[6] + 0.5f * (x[1] - x[5]);
            const float yr = x[1] - x[3] + x[5] - x[7] + 0.5f * (x[2] - x[6]);

            for (int i = 0; i < N; ++i)
                x[(size_t) i] = damp[(size_t) i].process (x[(size_t) i]) * gain[(size_t) i];

            // fast Walsh-Hadamard transform (orthogonal mixing)
            for (int h = 1; h < N; h <<= 1)
                for (int i = 0; i < N; i += h << 1)
                    for (int j = i; j < i + h; ++j)
                    {
                        const float a = x[(size_t) j], b = x[(size_t) (j + h)];
                        x[(size_t) j] = a + b;
                        x[(size_t) (j + h)] = a - b;
                    }

            for (int i = 0; i < N; ++i)
                lines[(size_t) i].push (x[(size_t) i] * hadamardScale + ((i & 1) ? dr : dl));

            outL[n] = wetHP[0].process (yl * 0.4f);
            outR[n] = wetHP[1].process (yr * 0.4f);
        }
    }

private:
    void updateCoefficients()
    {
        const float scale = (float) (sr / 1000.0);
        const float sizeFactor = 0.35f + size * (kMaxSize - 0.35f);

        for (int i = 0; i < N; ++i)
        {
            targetLen[(size_t) i] = kLineMs[i] * sizeFactor * scale;
            // gain so that this line decays by 60 dB in 'decay' seconds
            gain[(size_t) i] = std::pow (10.0f, -3.0f * targetLen[(size_t) i] / (decay * (float) sr));
            damp[(size_t) i].setCutoff (dampHz, sr);
        }

        for (auto& h : wetHP)
            h.setCutoff (lowCut, sr);
    }

    static constexpr float kMaxPredelayMs = 250.0f;
    static constexpr float kMaxSize = 2.0f;
    static constexpr int kNumDiffusers = 4;
    static constexpr float kLineMs[N] = { 31.3f, 37.9f, 41.9f, 47.3f, 53.9f, 61.1f, 67.3f, 73.7f };
    static constexpr float kDiffuserMs[kNumDiffusers] = { 4.77f, 3.59f, 12.73f, 9.31f };

    double sr = 48000.0;
    DelayBuffer predelay;
    std::array<DelayBuffer, N> lines;
    std::array<std::array<Allpass, kNumDiffusers>, 2> diffusers;
    std::array<OnePoleLP, N> damp;
    std::array<OnePoleHP, 2> wetHP;
    std::array<float, N> curLen {}, targetLen {}, gain {};

    float decay = 2.5f, size = 0.5f, predelaySamples = 0.0f, dampHz = 6000.0f;
    float mod = 0.3f, lowCut = 120.0f, diffusion = 0.7f;
    float lfoPhase = 0.0f;
};

} // namespace vfx::dsp
