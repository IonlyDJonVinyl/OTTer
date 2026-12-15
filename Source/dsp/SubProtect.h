#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace otter
{
// Move the lowest frequencies of LOW toward their trim-only level.
// The one-pole and its complement sum to unity with no extra delay.
class SubProtect
{
public:
    void prepare (double sampleRate, float amount, float frequency) noexcept
    {
        rate = sampleRate;
        amountRamp.reset (rate, 0.02);
        coefficientRamp.reset (rate, 0.02);
        amountRamp.setCurrentAndTargetValue (amount);
        lastFrequency = frequency;
        coefficientRamp.setCurrentAndTargetValue (coefficient (frequency));
        reset();
    }

    void reset() noexcept { state[0] = state[1] = 0.0f; }

    bool beginBlock (float amount, float frequency) noexcept
    {
        const bool wasActive = amountRamp.isSmoothing() || amountRamp.getCurrentValue() != 0.0f;
        amountRamp.setTargetValue (amount);
        if (! wasActive && amount != 0.0f)
        {
            reset();
            coefficientRamp.setCurrentAndTargetValue (coefficientRamp.getTargetValue());
        }

        if (frequency != lastFrequency)
        {
            lastFrequency = frequency;
            const auto target = coefficient (frequency);
            if (wasActive)
                coefficientRamp.setTargetValue (target);
            else
                coefficientRamp.setCurrentAndTargetValue (target);
        }

        return wasActive || amount != 0.0f;
    }

    void advance() noexcept
    {
        amountRamp.getNextValue();
        coefficientRamp.getNextValue();
    }

    float process (int channel, float input, float appliedGain, float trim) noexcept
    {
        auto& z = state[channel];
        const float v = (input - z) * coefficientRamp.getCurrentValue();
        const float sub = z + v;
        z = sub + v;

        const float wet = input * appliedGain;
        const float amount = amountRamp.getCurrentValue();
        if (amount == 0.0f || appliedGain == trim) return wet;
        // Limit how much heavily compressed bass can be restored. Upward
        // gain and makeup may still relax all the way toward the trim.
        constexpr float maxRestoration = 2.8183829f; // +9 dB
        const float target = std::min (trim, appliedGain * maxRestoration);
        return wet + (target - appliedGain) * amount * sub;
    }

private:
    float coefficient (float frequency) const noexcept
    {
        const auto g = std::tan (juce::MathConstants<double>::pi * frequency / rate);
        return (float) (g / (1.0 + g));
    }

    double rate = 48000.0;
    float lastFrequency = 0.0f;
    float state[2] {};
    juce::SmoothedValue<float> amountRamp, coefficientRamp;
};
} // namespace otter
