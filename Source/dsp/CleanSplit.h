#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace otter
{
// Two complementary first-order stages. There is no net allpass rotation
// when neutral bands are recombined, although the individual bands have phase.
class CleanSplit
{
public:
    struct Bands { float low, mid, high; };

    void prepare (double sampleRate, float low, float high)
    {
        rate = sampleRate;
        lowRamp.reset (rate, 0.02);
        highRamp.reset (rate, 0.02);
        lowRamp.setCurrentAndTargetValue (toCoefficient (low));
        highRamp.setCurrentAndTargetValue (toCoefficient (high));
        previousLow = low;
        previousHigh = high;
        reset();
    }

    void reset() noexcept
    {
        lowState[0] = lowState[1] = highState[0] = highState[1] = 0.0f;
        midSide = false;
    }

    void setMidSide (bool useMidSide) noexcept
    {
        if (useMidSide == midSide) return;
        const float scale = useMidSide ? 0.5f : 1.0f;
        const auto transform = [scale] (float (&state)[2])
        {
            const float a = state[0], b = state[1];
            state[0] = scale * (a + b);
            state[1] = scale * (a - b);
        };
        transform (lowState);
        transform (highState);
        midSide = useMidSide;
    }

    void setCutoffs (float low, float high) noexcept
    {
        if (low != previousLow)
        {
            previousLow = low;
            lowRamp.setTargetValue (toCoefficient (low));
        }
        if (high != previousHigh)
        {
            previousHigh = high;
            highRamp.setTargetValue (toCoefficient (high));
        }
    }

    void advance() noexcept
    {
        lowRamp.getNextValue();
        highRamp.getNextValue();
    }

    Bands process (int channel, float input) noexcept
    {
        const float low = lowPass (input, lowState[channel], lowRamp.getCurrentValue());
        const float remainder = input - low;
        const float high = remainder - lowPass (remainder, highState[channel], highRamp.getCurrentValue());
        return { low, remainder - high, high };
    }

private:
    static float lowPass (float x, float& state, float coefficient) noexcept
    {
        const float step = (x - state) * coefficient;
        const float y = state + step;
        state = y + step;
        return y;
    }

    float toCoefficient (float frequency) const noexcept
    {
        const auto g = std::tan (juce::MathConstants<double>::pi * frequency / rate);
        return (float) (g / (1.0 + g));
    }

    juce::SmoothedValue<float> lowRamp, highRamp;
    double rate = 48000.0;
    float previousLow = 0.0f, previousHigh = 0.0f;
    float lowState[2] {}, highState[2] {};
    bool midSide = false;
};
} // namespace otter
