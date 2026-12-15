#pragma once
#include "Protection.h"
#include "BandShape.h"
#include "ModelDetection.h"
#include "SubProtect.h"
#include <algorithm>
#include <cmath>

// OTTer's "OTT Model" dynamics engine: the band gain computer of the measured
// Xfer OTT 1.3.1 model, as an independent C++ implementation.
//
// Fitted constants and control laws come from `co.xfer_ott` in the Faust
// libraries (compressors.lib, grame-cncm/faustlibraries @ c0af057525166fea01a83c8b86e2079a450edee2),
// by David Braun, MIT licence. See docs/THIRD_PARTY_NOTICES.md and docs/OTT_REFERENCE_ANALYSIS.md.
//
// Differences to the Faust model are deliberate and documented there:
//  - thresholds are absolute dB values (OTTer parameters) instead of 0-2 shifts;
//  - per-band up/down amounts multiply the global Upward/Downward;
//  - attack and the release at Time 100 % are per-band parameters whose defaults
//    are the model's values.
namespace otter::ottmodel
{
struct BandConst
{
    float tu, wu, su;        // upward knee: threshold (dB, mean square), width, slope
    float td, wd;            // downward knee: threshold, width
    float mk, cu, gmin;      // makeup at depth 1, upward cap, total gain floor (dB)
    float ta;                // attack (s)
    float tr0, tr50, tr100;  // release tau (s) at Time 0 / 50 / 100 %
    float mkA, mkB, mkC;     // makeup depth shape: d*(A + d*(B + d*C))
    float dnA, dnB, dnC;     // downward depth shape
    float shiftPerUnit;      // dB of knee shift per unit of OTT's 0-2 threshold knob
};

inline constexpr BandConst bands[3] = {
    { -46.0171f, 0.0552f, 0.74786f, -38.9401f, 0.5f,      14.0348f, 35.901f, -26.26f, 0.00621537f,
      0.0100376f, 0.0148167f, 0.030877f,   1.83819f, -1.21424f, 0.37606f,   0.96509f, 0.03154f,  0.00337f, 23.009f },
    { -46.5885f, 0.4509f, 0.75601f, -34.8204f, 0.530023f,  9.05203f, 36.285f, -31.70f, 0.006f,
      0.0118089f, 0.0174314f, 0.030877f,   1.63851f, -0.83224f, 0.19373f,   0.96161f, 0.02205f,  0.01634f, 23.743f },
    { -47.4393f, 0.0338f, 0.74738f, -41.6879f, 0.5f,      14.064f,  35.872f, -25.95f, 0.0096577f,
      0.00702632f, 0.00702632f, 0.0103717f, 1.84440f, -1.22723f, 0.38284f,  0.97286f, 0.05778f, -0.03064f, 24.021f },
};

inline constexpr float crossoverLow = 88.3f, crossoverHigh = 2500.0f;

// Softplus hinge: asymptotes 0 and slope 1, width w.
inline float soft (float w, float z)
{
    return std::max (z, 0.0f) + w * std::log (1.0f + std::exp (-std::abs (z) / w));
}

inline float makeupShape (int k, float d)   { const auto& c = bands[k]; return d * (c.mkA + d * (c.mkB + d * c.mkC)); }
inline float downShape (int k, float d)     { const auto& c = bands[k]; return d * (c.dnA + d * (c.dnB + d * c.dnC)); }

// Downward strength law, 0-2, piecewise linear, 1 at 1.
inline float downStrength (float p)
{
    static constexpr float x[] = { 0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f, 2.0f };
    static constexpr float y[] = { 0.0f, 0.189716f, 0.389364f, 0.590038f, 0.793116f, 1.0f, 2.0f };
    p = std::clamp (p, 0.0f, 2.0f);
    for (int i = 1; i < 7; ++i)
        if (p <= x[i])
            return y[i - 1] + (y[i] - y[i - 1]) * (p - x[i - 1]) / (x[i] - x[i - 1]);
    return 2.0f;
}

// Release tau (s) for band k at OTT Time `pct` (0-1000 %): piecewise linear up to
// 100 %, then proportional.
inline float releaseSeconds (int k, float pct)
{
    const auto& c = bands[k];
    const float p = std::clamp (pct, 0.0f, 100.0f);
    const float base = p <= 50.0f ? c.tr0 + (c.tr50 - c.tr0) * p / 50.0f
                                  : c.tr50 + (c.tr100 - c.tr50) * (p - 50.0f) / 50.0f;
    return base * std::max (1.0f, pct / 100.0f);
}

// Release relative to the band's release at Time 100 % (1 at the default).
inline float releaseFactor (int k, float pct) { return releaseSeconds (k, pct) / bands[k].tr100; }

// One-pole coefficient as in the model: 1 - exp(-1 / (tau * sr)).
inline float coef (double tauSeconds, double sampleRate)
{
    return (float) -std::expm1 (-1.0 / (tauSeconds * sampleRate));
}

//==============================================================================
// One band: mean-square envelope + gain computer, applied in place.
struct Band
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
        float tu = -46.0f, td = -39.0f;  // absolute knee thresholds, dB (mean square)
        float ups = 1.0f;                // depth * upward strength (0 = branch off)
        float dns = 1.0f;                // min(1, downShape(depth) * downStrength) (0 = off)
        float makeupDb = 0.0f;
        float ca = 0.0f, cr = 0.0f;      // attack / release coefficients
        float gain = 1.0f;               // linear band output gain
        const float* lookaheadL = nullptr;
        const float* lookaheadR = nullptr;
        const float* coupling = nullptr;    // optional per-sample L/R link ramp
        bool linked = true;              // stereo: one envelope on (L^2 + R^2) / 2
        ModelDetection::Mode detectorMode = ModelDetection::model;
        float adaptiveAmount = 0.0f;
        const float* sideLeft = nullptr;
        const float* sideRight = nullptr;
        const float* sideBlend = nullptr;
    };

    void prepareDetection (double sampleRate) { detection.prepare (sampleRate); }
    void reset()
    {
        linkedEnv = env[0] = env[1] = 0.0f;
        detection.reset();
    }

    static float follow (float e, float x2, const Settings& s)
    {
        e += (x2 > e ? s.ca : s.cr) * (x2 - e);
        return e > 1.0e-30f ? e : 0.0f; // flushed, as in the model
    }

    // Gain in dB for an envelope (mean square) value; also returns its level in dB.
    static float gainDb (int k, float e, const Settings& s, float& levelDb, float* upMeter = nullptr, float* downMeter = nullptr,
                         float power = 0, int channel = 0, float link = 0.0f)
    {
        const auto& c = bands[k];
        levelDb = 10.0f * std::log10 (std::max (e, 1.0e-20f));
        const float gap = s.td - s.tu;
        const float upwardDistance = s.tu - levelDb;
        const float downwardDistance = levelDb - s.td;
        const float upCurve = s.shape.up.apply (upwardDistance, soft (c.wu, upwardDistance), gap);
        const float downCurve = s.shape.down.apply (downwardDistance, soft (c.wd, downwardDistance), gap);
        const float base = std::min (c.cu, s.ups * c.su * upCurve);
        const float up = s.protection != nullptr ? s.protection->lift (base, levelDb) : base;
        const float cut = s.shape.limitDownward (s.dns * downCurve);
        const float g = s.makeupDb + up - (s.protection != nullptr ? s.protection->reduction (cut, power, channel, link) : cut);
        const float applied = std::max (c.gmin, g);
        if (upMeter != nullptr) *upMeter = std::max (*upMeter, up);
        if (downMeter != nullptr) *downMeter = std::max (*downMeter, std::max (0.0f, s.makeupDb + up - applied));
        return applied;
    }

    static float dbToGain (float db) { return std::exp (db * 0.11512925465f); }

    // Processes n samples. Reports the highest detector level (dB) and output peak (linear).
    void process (int k, float* L, float* R, int n, const Settings& s, float& detPeakDb, float& outPeak, float* upMeter = nullptr, float* downMeter = nullptr)
    {
        float det = -200.0f, pk = 0.0f, lvl = 0.0f;
        const bool enhancedDetection = detection.begin (s.detectorMode, s.adaptiveAmount, linkedEnv, env, s.cr);
        for (int i = 0; i < n; ++i)
        {
            const float link = s.linked ? (s.coupling != nullptr ? s.coupling[i] : 1.0f) : 0.0f;
            const bool linked = link >= 1.0f;
            if (s.protection != nullptr) s.protection->advance();
            if (s.subProtect != nullptr) s.subProtect->advance();
            const float keyL = s.lookaheadL != nullptr ? s.lookaheadL[i] : L[i];
            const float keyR = s.lookaheadR != nullptr ? s.lookaheadR[i] : R[i];
            float powerL = keyL * keyL, powerR = keyR * keyR;
            if (s.sideBlend != nullptr && s.sideBlend[i] > 0.0f)
            {
                const float key = s.sideBlend[i];
                const float l = s.sideLeft[i], r = s.sideRight[i];
                powerL = (1.0f - key) * powerL + key * (l * l);
                powerR = (1.0f - key) * powerR + key * (r * r);
            }
            const float commonPower = 0.5f * (powerL + powerR);
            if (enhancedDetection)
            {
                detection.advance();
                const auto update = [&] (int channel, float envelope, float power, float peakPower)
                {
                    return detection.follow (channel, envelope, power, peakPower, s.ca, s.cr);
                };
                linkedEnv = update (0, linkedEnv, commonPower, std::max (powerL, powerR));
                env[0] = update (1, env[0], powerL, powerL);
                env[1] = update (2, env[1], powerR, powerR);
            }
            else
            {
                linkedEnv = follow (linkedEnv, commonPower, s);
                env[0] = follow (env[0], powerL, s);
                env[1] = follow (env[1], powerR, s);
            }
            if (s.protection != nullptr && s.protection->punch.getCurrentValue() > 0.0f)
            {
                // Keep the remaining transient histories warm while the gain
                // computer advances the active detector(s) below.
                if (linked)
                {
                    s.protection->trackTransient (commonPower, 0);
                    s.protection->trackTransient (commonPower, 1);
                }
                else
                {
                    s.protection->trackTransient (commonPower, 2);
                }
            }
            if (linked)
            {
                const float g = dbToGain (gainDb (k, linkedEnv, s, lvl, upMeter, downMeter, commonPower, 2)) * s.gain;
                det = std::max (det, lvl);
                L[i] = s.applyGain (0, L[i], g);
                R[i] = s.applyGain (1, R[i], g);
            }
            else
            {
                const float detectorL = (1.0f - link) * env[0] + link * linkedEnv;
                const float detectorR = (1.0f - link) * env[1] + link * linkedEnv;
                const float gainL = dbToGain (gainDb (k, detectorL, s, lvl, upMeter, downMeter, (1.0f - link) * powerL + link * commonPower, 0, link)) * s.gain;
                L[i] = s.applyGain (0, L[i], gainL);
                det = std::max (det, lvl);
                const float gainR = dbToGain (gainDb (k, detectorR, s, lvl, upMeter, downMeter, (1.0f - link) * powerR + link * commonPower, 1, link)) * s.gain;
                R[i] = s.applyGain (1, R[i], gainR);
                det = std::max (det, lvl);
            }
            pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        }
        detPeakDb = det;
        outPeak = pk;
    }

    float linkedEnv = 0.0f, env[2] { 0.0f, 0.0f };

private:
    ModelDetection detection;
};
} // namespace otter::ottmodel
