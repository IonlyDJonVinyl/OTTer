#pragma once

#include "Dsp.h"
#include <juce_dsp/juce_dsp.h>

namespace otter
{
// Maintains a detector-only Classic split at the main crossover frequencies.
// Delay matches the FIR audio path before the output clipper.
class ExternalSidechain
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec, int maxDelay, bool selected)
    {
        lowSplit.prepare (spec);
        highSplit.prepare (spec);
        lowPhase.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        lowPhase.prepare (spec);
        alignment.prepare (maxDelay);
        for (auto& band : bands) band.setSize (2, (int) spec.maximumBlockSize);
        blend.setSize (1, (int) spec.maximumBlockSize);
        source.reset (spec.sampleRate, 0.02);
        source.setCurrentAndTargetValue (selected ? 1.0f : 0.0f);
        running = selected;
        reset (0);
    }

    void reset (int delay) noexcept
    {
        alignment.reset();
        alignment.setDelay (delay);
        lowSplit.reset();
        highSplit.reset();
        lowPhase.reset();
        remainingWarmup = 0;
    }

    void clearSelection() noexcept
    {
        source.setCurrentAndTargetValue (0.0f);
        running = false;
    }

    bool process (const float* left, const float* right, int count, bool selected,
                  bool midSide, float low, float high) noexcept
    {
        if (left == nullptr)
        {
            clearSelection();
            return false;
        }

        if (selected && ! running)
        {
            reset (alignment.getDelay());
            // Let the new source reach the delay tap before fading it in.
            remainingWarmup = alignment.getDelay();
            running = true;
        }
        if (! selected)
        {
            remainingWarmup = 0;
            source.setTargetValue (0.0f);
            if (! source.isSmoothing() && source.getCurrentValue() == 0.0f)
            {
                running = false;
                return false;
            }
        }

        if (low != lastLow || high != lastHigh)
        {
            lowSplit.setCutoffFrequency (low);
            highSplit.setCutoffFrequency (high);
            lowPhase.setCutoffFrequency (high);
            lastLow = low;
            lastHigh = high;
        }

        auto* const blendSamples = blend.getWritePointer (0);
        float* output[3][2];
        for (int band = 0; band < 3; ++band)
            for (int channel = 0; channel < 2; ++channel)
                output[band][channel] = bands[band].getWritePointer (channel);

        for (int i = 0; i < count; ++i)
        {
            const float l = clean (left[i]);
            const float r = right != nullptr ? clean (right[i]) : l;
            // A mono key controls both M and S rather than silencing the S detector.
            const bool encode = midSide && right != nullptr;
            const float inputs[] = { encode ? 0.5f * (l + r) : l, encode ? 0.5f * (l - r) : r };
            for (int channel = 0; channel < 2; ++channel)
            {
                const float aligned = alignment.process (channel, inputs[channel]);
                float lower, upper;
                lowSplit.processSample (channel, aligned, lower, upper);
                output[0][channel][i] = lowPhase.processSample (channel, lower);
                highSplit.processSample (channel, upper, output[1][channel][i], output[2][channel][i]);
            }

            if (remainingWarmup > 0) --remainingWarmup;
            else if (selected && source.getTargetValue() != 1.0f) source.setTargetValue (1.0f);
            blendSamples[i] = source.getNextValue();
        }
        return true;
    }

    const float* getBand (int band, int channel, int offset) const noexcept
    {
        return bands[band].getReadPointer (channel, offset);
    }

    const float* getBlend (int offset) const noexcept { return blend.getReadPointer (0, offset); }

private:
    static float clean (float x) noexcept
    {
        return std::isfinite (x) ? juce::jlimit (-1.0e8f, 1.0e8f, x) : 0.0f;
    }

    juce::dsp::LinkwitzRileyFilter<float> lowSplit, highSplit, lowPhase;
    juce::AudioBuffer<float> bands[3], blend;
    juce::SmoothedValue<float> source;
    SimpleDelay alignment;
    float lastLow = -1.0f, lastHigh = -1.0f;
    int remainingWarmup = 0;
    bool running = false;
};
} // namespace otter
