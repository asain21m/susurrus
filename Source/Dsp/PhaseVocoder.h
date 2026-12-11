#pragma once

// Phase-locked phase-vocoder pitch shifter (method of Laroche & Dolson, "New phase-vocoder techniques for
// pitch-shifting, harmonizing and other exotic effects", 1999 - our own implementation).
//
// Each frame: FFT, find the spectral peaks, and move every peak together with its "region" (the bins around
// it) to the shifted frequency. The whole region is rotated by one phase factor, so the relations between
// the bins of a partial survive - that is what keeps chords and low notes clean, without the "phasey"
// smear of a plain vocoder. The exact new frequency of a partial comes from its phase advance, so the
// integer bin move does not detune it.
//
// Mono in / mono out, per sample, same interface as Shifter. Latency = FFT size (1024 at 44.1/48 kHz).
#include <vector>
#include <cmath>
#include <algorithm>

namespace vfx::dsp
{

class PvShifter
{
public:
    // fftSize 0 = automatic (1024 at 44.1 / 48 kHz, doubled at high rates)
    void prepare (double sr, int fftSize = 0)
    {
        n = fftSize > 0 ? fftSize : (sr > 60000.0 ? 2048 : 1024);
        hop = n / 4;
        bins = n / 2 + 1;
        win.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) n); // periodic Hann
        cosT.resize ((size_t) n / 2); sinT.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
        {
            cosT[(size_t) i] = (float) std::cos (6.283185307179586 * i / n);
            sinT[(size_t) i] = (float) std::sin (6.283185307179586 * i / n);
        }
        rev.resize ((size_t) n);
        int bitsN = 0; while ((1 << bitsN) < n) ++bitsN;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bitsN; ++b) if (i & (1 << b)) r |= 1 << (bitsN - 1 - b);
            rev[(size_t) i] = r;
        }
        inRing.assign ((size_t) n, 0.0f);
        outAcc.assign ((size_t) n, 0.0f);
        re.assign ((size_t) n, 0.0f); im.assign ((size_t) n, 0.0f);
        yr.assign ((size_t) n, 0.0f); yi.assign ((size_t) n, 0.0f);
        mag.assign ((size_t) bins, 0.0f); ph.assign ((size_t) bins, 0.0f);
        prevPh.assign ((size_t) bins, 0.0f); lastSyn.assign ((size_t) bins, 0.0f); nextSyn.assign ((size_t) bins, 0.0f);
        peaks.reserve ((size_t) bins);
        // Hann analysis x Hann synthesis at 4x overlap sums to 1.5; the FFT pair scales by n
        norm = 1.0f / (1.5f * (float) n);
        reset();
    }

    void reset()
    {
        std::fill (inRing.begin(), inRing.end(), 0.0f);
        std::fill (outAcc.begin(), outAcc.end(), 0.0f);
        std::fill (prevPh.begin(), prevPh.end(), 0.0f);
        std::fill (lastSyn.begin(), lastSyn.end(), 0.0f);
        wPos = outPos = hopCnt = 0;
    }

    int latency() const noexcept { return n; }

    float process (float x, float ratio) noexcept
    {
        inRing[(size_t) wPos] = x;
        wPos = (wPos + 1) & (n - 1);
        const float y = outAcc[(size_t) outPos];
        outAcc[(size_t) outPos] = 0.0f;
        outPos = (outPos + 1) & (n - 1);
        if (++hopCnt >= hop)
        {
            hopCnt = 0;
            frame (ratio);
        }
        return y * norm;
    }

private:
    static float wrap (float a) noexcept { return a - 6.2831853f * std::floor (a * 0.15915494f + 0.5f); }

    void fft (float* r, float* i, bool inverse) noexcept
    {
        for (int k = 0; k < n; ++k)
        {
            const int j = rev[(size_t) k];
            if (j > k) { std::swap (r[k], r[j]); std::swap (i[k], i[j]); }
        }
        const float sgn = inverse ? 1.0f : -1.0f;
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int s = 0; s < n; s += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosT[(size_t) (k * step)], wi = sgn * sinT[(size_t) (k * step)];
                    const int a = s + k, b = a + half;
                    const float tr = r[b] * wr - i[b] * wi, ti = r[b] * wi + i[b] * wr;
                    r[b] = r[a] - tr; i[b] = i[a] - ti;
                    r[a] += tr; i[a] += ti;
                }
        }
    }

    void frame (float ratio) noexcept
    {
        // analysis: last n input samples, oldest first
        for (int j = 0; j < n; ++j)
        {
            re[(size_t) j] = inRing[(size_t) ((wPos + j) & (n - 1))] * win[(size_t) j];
            im[(size_t) j] = 0.0f;
        }
        fft (re.data(), im.data(), false);

        float maxMag = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            mag[(size_t) k] = std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
            ph[(size_t) k] = std::atan2 (im[(size_t) k], re[(size_t) k]);
            maxMag = std::max (maxMag, mag[(size_t) k]);
        }

        std::fill (yr.begin(), yr.end(), 0.0f);
        std::fill (yi.begin(), yi.end(), 0.0f);

        // peaks: local maxima over +-2 bins, above a floor relative to the loudest
        peaks.clear();
        const float floorMag = maxMag * 1.0e-4f + 1.0e-9f;
        for (int k = 2; k < bins - 2; ++k)
        {
            const float m = mag[(size_t) k];
            if (m > floorMag && m > mag[(size_t) k - 1] && m >= mag[(size_t) k + 1] && m > mag[(size_t) k - 2] && m >= mag[(size_t) k + 2])
                peaks.push_back (k);
        }

        const float expect = 6.2831853f * (float) hop / (float) n; // phase advance per bin per hop
        for (size_t pi = 0; pi < peaks.size(); ++pi)
        {
            const int p = peaks[pi];
            // region: halfway to the neighbouring peaks
            const int lo = pi == 0 ? 0 : (peaks[pi - 1] + p) / 2 + 1;
            const int hi = pi + 1 == peaks.size() ? bins - 1 : (p + peaks[pi + 1]) / 2;

            // true frequency of the peak (radians / sample) from its phase advance
            const float dphi = wrap (ph[(size_t) p] - prevPh[(size_t) p] - expect * (float) p);
            const float omega = expect * (float) p / (float) hop + dphi / (float) hop;

            // The region's phase rotation carries on from the rotation the partial had last frame: the output
            // phase must advance by hop * omega * ratio while the input advanced by hop * omega.
            const float rot = wrap (lastSyn[(size_t) p] + (float) hop * omega * (ratio - 1.0f));
            const int shift = (int) std::lround ((float) p * ratio) - p;
            const float zr = std::cos (rot), zi = std::sin (rot);
            for (int k = lo; k <= hi; ++k)
            {
                float r = rot, cr = zr, ci = zi;
                if (perBin && k != p)
                {
                    const float dk = wrap (ph[(size_t) k] - prevPh[(size_t) k] - expect * (float) k);
                    const float wk = expect * (float) k / (float) hop + dk / (float) hop;
                    r = wrap (lastSyn[(size_t) k] + (float) hop * wk * (ratio - 1.0f));
                    cr = std::cos (r); ci = std::sin (r);
                }
                nextSyn[(size_t) k] = r;
                const int d = k + shift;
                if (d < 1 || d >= bins - 1) continue;
                const float xr = re[(size_t) k], xi = im[(size_t) k];
                yr[(size_t) d] += xr * cr - xi * ci;
                yi[(size_t) d] += xr * ci + xi * cr;
            }
        }
        std::swap (lastSyn, nextSyn);
        std::swap (prevPh, ph);

        // Hermitian mirror, inverse FFT, synthesis window, overlap-add
        for (int k = 1; k < n / 2; ++k)
        {
            yr[(size_t) (n - k)] = yr[(size_t) k];
            yi[(size_t) (n - k)] = -yi[(size_t) k];
        }
        yi[0] = 0.0f; yi[(size_t) n / 2] = 0.0f;
        fft (yr.data(), yi.data(), true);
        for (int j = 0; j < n; ++j)
            outAcc[(size_t) ((outPos + j) & (n - 1))] += yr[(size_t) j] * win[(size_t) j];
    }

public:
    bool perBin = false; // experiment: each bin keeps its own frequency inside a region
private:
    int n = 1024, hop = 256, bins = 513;
    std::vector<float> win, cosT, sinT, inRing, outAcc, re, im, yr, yi, mag, ph, prevPh, lastSyn, nextSyn;
    std::vector<int> rev, peaks;
    int wPos = 0, outPos = 0, hopCnt = 0;
    float norm = 1.0f / 1536.0f;
};

} // namespace vfx::dsp
