#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace otter
{
// One control ramp per band. Both channels see the same settings for each sample.
struct Protection
{
    juce::SmoothedValue<float> guard, floorDb, rangeDb, capDb;

    void prepare (double rate)
    {
        for (auto* v : { &guard, &floorDb, &rangeDb, &capDb })
            v->reset (rate, 0.02);
    }

    void advance() noexcept
    {
        guard.getNextValue();
        floorDb.getNextValue();
        rangeDb.getNextValue();
        capDb.getNextValue();
    }

    float lift (float db, float level) const noexcept
    {
        const float limited = std::min (db, capDb.getCurrentValue());
        if (guard.getCurrentValue() == 0.0f) return limited;
        const float t = std::clamp ((level - floorDb.getCurrentValue()) / rangeDb.getCurrentValue(), 0.0f, 1.0f);
        const float weight = t * t * (3.0f - 2.0f * t);
        return limited * (1.0f - guard.getCurrentValue() * (1.0f - weight));
    }
};
} // namespace otter
