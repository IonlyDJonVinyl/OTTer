#pragma once
#include "Protection.h"
#include "BandShape.h"
#include "SubProtect.h"
#include <vector>
#include <cmath>
#include <algorithm>

// Small, dependency-free DSP helpers for OTTer.
namespace otter
{
constexpr double kPi = 3.14159265358979323846;

//==============================================================================
// Kaiser-windowed sinc lowpass with unity DC gain. N must be odd.
inline double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 64; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-12) break;
    }
    return sum;
}

inline std::vector<float> designLowpass (double sampleRate, double cutoffHz, int numTaps, double beta = 8.0)
{
    std::vector<double> h ((size_t) numTaps);
    const int M = (numTaps - 1) / 2;
    const double fc = cutoffHz / sampleRate; // cycles per sample
    const double i0Beta = besselI0 (beta);
    double sum = 0.0;

    for (int n = 0; n < numTaps; ++n)
    {
        const int m = n - M;
        const double sinc = (m == 0) ? 2.0 * fc : std::sin (2.0 * kPi * fc * m) / (kPi * m);
        const double r = (double) m / (double) M;
        const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        h[(size_t) n] = sinc * w;
        sum += h[(size_t) n];
    }

    std::vector<float> out ((size_t) numTaps);
    for (int n = 0; n < numTaps; ++n)
        out[(size_t) n] = (float) (h[(size_t) n] / sum);
    return out;
}

//==============================================================================
// Integer delay, per channel ring buffer.
struct SimpleDelay
{
    void prepare (int maxDelay)
    {
        size = maxDelay + 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        pos[0] = pos[1] = 0;
    }

    void setDelay (int d) { delay = std::clamp (d, 0, size - 1); }
    int getDelay() const  { return delay; }

    float process (int ch, float x)
    {
        auto& b = buf[ch];
        int& w = pos[ch];
        b[(size_t) w] = x;
        int r = w - delay;
        if (r < 0) r += size;
        const float y = b[(size_t) r];
        if (++w == size) w = 0;
        return y;
    }

    std::vector<float> buf[2];
    int pos[2] { 0, 0 };
    int size = 1, delay = 0;
};

//==============================================================================
// Upward + downward compressor for one band, OTT style.
struct BandComp
{
    struct Settings
    {
        Protection* protection = nullptr;
        BandShape shape;
        SubProtect* subProtect = nullptr;

        float applyGain (int channel, float input, float appliedGain) const noexcept
        {
            return subProtect != nullptr ? subProtect->process (channel, input, appliedGain, gain)
                                         : input * appliedGain;
        }
        float thrDown = -30.0f, thrUp = -40.0f; // dB
        float down = 1.0f, up = 1.0f;           // 0..1 amounts
        float attCoef = 0.0f, relCoef = 0.0f;   // one-pole coefficients
        float dynamic = 1.0f;                   // post-smoothing dynamics bypass ramp
        float gain = 1.0f;                      // linear output gain
        const float* lookaheadL = nullptr;
        const float* lookaheadR = nullptr;
        const float* coupling = nullptr;    // optional per-sample L/R link ramp
        bool linked = true;                     // link L/R detection
    };

    static constexpr float downSlope = 1.0f - 1.0f / 30.0f; // 30:1
    static constexpr float upSlope   = 1.0f - 1.0f / 3.0f;  // 3:1
    static constexpr float maxBoost  = 30.0f;               // dB

    void reset() { linkedEnv = env[0] = env[1] = 0.0f; linkedGainDb = gDb[0] = gDb[1] = 0.0f; }

    static float follow (float e, float x, const Settings& s)
    {
        const float c = x > e ? s.attCoef : s.relCoef;
        return c * e + (1.0f - c) * x;
    }

    // Static curve, in dB.
    static float targetDb (float e, const Settings& s, float& levelDb, float power = 0, int channel = 0)
    {
        levelDb = 20.0f * std::log10 (std::max (e, 1.0e-6f));
        float g = 0.0f;
        const float gap = s.thrDown - s.thrUp;
        const float aboveDown = levelDb - s.thrDown;
        const float downCurve = s.shape.down.apply (aboveDown, std::max (0.0f, aboveDown), gap);
        const float cut = s.shape.limitDownward (s.down * downCurve * downSlope);
        g -= s.protection != nullptr ? s.protection->reduction (cut, power, channel) : cut;
        if (levelDb < s.thrUp || s.shape.up.blend != 0.0f)
        {
            // Noise-floor guard: fade the upward boost out between -80 and -100 dB,
            // so silence and hiss don't get dragged up by +30 dB (OTT's classic sin).
            const float floorW = std::clamp ((levelDb + 100.0f) / 20.0f, 0.0f, 1.0f);
            const float upwardDistance = s.thrUp - levelDb;
            const float upCurve = s.shape.up.apply (upwardDistance, std::max (0.0f, upwardDistance), gap);
            const float base = s.up * floorW * std::min (upCurve * upSlope, maxBoost);
            g += s.protection != nullptr ? s.protection->lift (base, levelDb) : base;
        }
        return g;
    }

    // Gain may drop instantly but only rises at release speed. This kills the
    // spike OTT makes when a sound starts after silence (boost still wide open).
    static void smoothGain (float& g, float target, const Settings& s)
    {
        g = target < g ? target : s.relCoef * g + (1.0f - s.relCoef) * target;
    }

    static float outputGain (float g, const Settings& s)
    {
        return std::exp (g * s.dynamic * 0.11512925465f) * s.gain; // 10^(g/20)
    }

    // Processes in place. Reports the band's detector peak (dB) and output peak (linear).
    void process (float* L, float* R, int n, const Settings& s, float& detPeakDb, float& outPeak, float* upMeter = nullptr, float* downMeter = nullptr)
    {
        float det = -120.0f, pk = 0.0f, lvl = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const float link = s.linked ? (s.coupling != nullptr ? s.coupling[i] : 1.0f) : 0.0f;
            const bool linked = link >= 1.0f;
            const float aL = std::abs (s.lookaheadL != nullptr ? s.lookaheadL[i] : L[i]);
            const float aR = std::abs (s.lookaheadR != nullptr ? s.lookaheadR[i] : R[i]);

            if (s.protection != nullptr) s.protection->advance();
            if (s.subProtect != nullptr) s.subProtect->advance();
            const float commonPower = std::max (aL, aR) * std::max (aL, aR);
            linkedEnv = follow (linkedEnv, std::max (aL, aR), s);
            env[0] = follow (env[0], aL, s);
            env[1] = follow (env[1], aR, s);
            float gainL, gainR;
            if (linked)
            {
                smoothGain (linkedGainDb, targetDb (linkedEnv, s, lvl, commonPower, 2), s);
                det = std::max (det, lvl);
                gainL = gainR = gDb[0] = gDb[1] = linkedGainDb;
            }
            else
            {
                smoothGain (gDb[0], targetDb (env[0], s, lvl, (1.0f - link) * aL * aL + link * commonPower, 0), s);
                det = std::max (det, lvl);
                smoothGain (gDb[1], targetDb (env[1], s, lvl, (1.0f - link) * aR * aR + link * commonPower, 1), s);
                det = std::max (det, lvl);
                gainL = gDb[0];
                gainR = gDb[1];
                if (link > 0.0f)
                {
                    smoothGain (linkedGainDb, targetDb (linkedEnv, s, lvl, commonPower, 2), s);
                    det = std::max (det, lvl);
                    gainL = (1.0f - link) * gainL + link * linkedGainDb;
                    gainR = (1.0f - link) * gainR + link * linkedGainDb;
                }
                else
                {
                    linkedGainDb = std::min (gainL, gainR);
                }
            }
            const float multiplier = outputGain (gainL, s);
            L[i] = s.applyGain (0, L[i], multiplier);
            R[i] = s.applyGain (1, R[i], linked ? multiplier : outputGain (gainR, s));
            // Legacy smooths a single net gain; its two branches cannot be separated afterwards.
            const float lo = s.dynamic * std::min (gainL, gainR);
            const float hi = s.dynamic * std::max (gainL, gainR);
            if (upMeter != nullptr) *upMeter = std::max (*upMeter, hi);
            if (downMeter != nullptr) *downMeter = std::max (*downMeter, -lo);
            pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        }

        detPeakDb = det;
        outPeak = pk;
    }

    float linkedEnv = 0.0f, env[2] { 0.0f, 0.0f };
    float linkedGainDb = 0.0f, gDb[2] { 0.0f, 0.0f };
};

//==============================================================================
// Soft clipper: transparent below -1 dBFS, smooth knee to a 0 dBFS ceiling.
inline float softClip (float x)
{
    constexpr float t = 0.891f; // -1 dBFS
    const float a = std::abs (x);
    if (a <= t) return x;
    const float y = t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
    return x < 0.0f ? -y : y;
}

} // namespace otter
