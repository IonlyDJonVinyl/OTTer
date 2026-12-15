#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>

namespace otter::ottmodel
{
// Optional detector input conditioning and adaptive envelope release.
// Model with zero adaptation goes through Band's original envelope update.
class ModelDetection
{
public:
    enum Mode { model, peak, rms, hybrid };

    void prepare (double sampleRate) noexcept
    {
        peakDecay = (float) std::exp (-1.0 / (0.004 * sampleRate));
        rmsStep = coefficient (0.018, sampleRate);
        fastStep = coefficient (0.012, sampleRate);
        slowStep = coefficient (0.180, sampleRate);
        classificationStep = coefficient (0.006, sampleRate);
        for (auto* control : { &peakWeight, &rmsWeight, &adaptive })
            control->reset (sampleRate, 0.02);
        reset();
    }

    void reset() noexcept { initialized = active = false; }

    bool begin (Mode mode, float amount, float linked, const float* independent, float release) noexcept
    {
        const float peakTarget = mode == peak ? 1.0f : mode == hybrid ? 0.35f : 0.0f;
        const float rmsTarget = mode == rms ? 1.0f : mode == hybrid ? 0.65f : 0.0f;

        if (! initialized)
        {
            peakWeight.setCurrentAndTargetValue (peakTarget);
            rmsWeight.setCurrentAndTargetValue (rmsTarget);
            adaptive.setCurrentAndTargetValue (amount);
            initialized = true;
        }
        else
        {
            peakWeight.setTargetValue (peakTarget);
            rmsWeight.setTargetValue (rmsTarget);
            adaptive.setTargetValue (amount);
        }

        const bool needed = mode != model || amount != 0.0f || peakWeight.isSmoothing()
                         || rmsWeight.isSmoothing() || adaptive.isSmoothing();
        if (needed && ! active)
        {
            // Seed from the live model envelope when enabling instead of starting from silence.
            prime (memory[0], linked);
            prime (memory[1], independent[0]);
            prime (memory[2], independent[1]);
        }
        if ((amount != 0.0f || adaptive.isSmoothing()) && release != priorRelease)
        {
            // Recover log(1-coefficient) from the nominal release. Cache the
            // endpoints until the active band's Time or Release changes.
            const double exponent = std::log1p (-(double) release);
            fastRelease = (float) -std::expm1 (exponent / 0.55);
            slowRelease = (float) -std::expm1 (exponent / 2.60);
            priorRelease = release;
        }
        active = needed;
        return needed;
    }

    void advance() noexcept
    {
        peakWeight.getNextValue();
        rmsWeight.getNextValue();
        adaptive.getNextValue();
    }

    float follow (int channel, float env, float power, float peakPower, float attack, float release) noexcept
    {
        auto& m = memory[channel];
        m.peakPower = std::max (peakPower, m.peakPower * peakDecay);
        m.meanPower += rmsStep * (power - m.meanPower);
        m.fastEnergy += fastStep * (power - m.fastEnergy);
        m.slowEnergy += slowStep * (power - m.slowEnergy);

        const float p = peakWeight.getCurrentValue(), r = rmsWeight.getCurrentValue();
        const float detector = (p == 0.0f && r == 0.0f) ? power
                             : (std::max (0.0f, 1.0f - (p + r)) * power + p * m.peakPower + r * m.meanPower);
        const bool rising = detector > env;
        if (rising && power > 1.0e-20f)
        {
            const float history = m.slowEnergy / (m.fastEnergy + 1.0e-25f);
            const float sustained = std::clamp ((history - 0.20f) / 0.38f, 0.0f, 1.0f);
            m.sustained += classificationStep * (sustained - m.sustained);
        }

        // Keep the classification through a falling edge. Otherwise a mostly
        // decayed fast envelope would make even an isolated burst release slowly.
        const float adaptiveRelease = fastRelease + m.sustained * (slowRelease - fastRelease);
        const float releaseAmount = adaptive.getCurrentValue();
        const float decay = releaseAmount == 0.0f ? release
                          : release + releaseAmount * (adaptiveRelease - release);
        env += (rising ? attack : decay) * (detector - env);
        return env > 1.0e-30f ? env : 0.0f;
    }

private:
    struct Memory
    {
        float peakPower = 0.0f, meanPower = 0.0f;
        float fastEnergy = 0.0f, slowEnergy = 0.0f, sustained = 0.0f;
    };

    static void prime (Memory& memory, float envelope) noexcept
    {
        memory = { envelope, envelope, envelope, envelope, envelope > 1.0e-18f ? 1.0f : 0.0f };
    }

    static float coefficient (double seconds, double sampleRate) noexcept
    {
        return (float) -std::expm1 (-1.0 / (seconds * sampleRate));
    }

    Memory memory[3]; // shared power, left/mid, right/side
    juce::SmoothedValue<float> peakWeight, rmsWeight, adaptive;
    float peakDecay = 0.0f, rmsStep = 0.0f, fastStep = 0.0f, slowStep = 0.0f, classificationStep = 0.0f;
    float priorRelease = -1.0f, fastRelease = 0.0f, slowRelease = 0.0f;
    bool initialized = false, active = false;
};
} // namespace otter::ottmodel
