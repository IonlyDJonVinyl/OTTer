#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace otter
{
// One control ramp per band. Both channels see the same settings for each sample.
struct Protection
{
    juce::SmoothedValue<float> guard, floorDb, rangeDb, capDb, adaptiveGuard;
    double sampleRate = 48000.0;
    float learnedOffset = 0.0f;
    float quietTime = 0.0f;

    // A block peak of the existing detector makes loud content ineligible.
    // Require a quiet hold before adapting and anchor the estimate to the manual floor.
    void observeFloor (float detectorDb, int samples) noexcept
    {
        if (adaptiveGuard.getTargetValue() == 0.0f)
        {
            quietTime = 0.0f;
            if (adaptiveGuard.getCurrentValue() == 0.0f) learnedOffset = 0.0f;
            return;
        }
        const float base = floorDb.getCurrentValue();
        const float elapsed = (float) (samples / sampleRate);
        if (detectorDb < base - 18.0f || detectorDb > base + 9.0f)
        {
            quietTime = 0.0f;
            return;
        }
        quietTime += elapsed;
        if (quietTime < 0.25f) return;
        quietTime = 0.25f;
        const float target = std::clamp (detectorDb - base + 3.0f, 0.0f, 12.0f);
        const float speed = target > learnedOffset ? 2.0f : 0.8f;
        learnedOffset += std::clamp (target - learnedOffset, -speed * elapsed, speed * elapsed);
    }

    struct Transient { float fast = 0, slow = 0, score = 0; } state[3];
    juce::SmoothedValue<float> punch;
    float fastRate = 0, slowRate = 0, scoreRate = 0, release = 0, threshold = 1;

    // Compare 0.6 ms and 25 ms power estimates. A 1 ms attack smooths
    // gain relief. The ceiling leaves strong downward compression engaged.
    void trackTransient (float power, int channel) noexcept
    {
        auto& e = state[channel];
        e.fast += fastRate * (power - e.fast);
        e.slow += slowRate * (power - e.slow);
        const float ratio = e.fast / (e.slow + 1.0e-10f);
        const float target = std::clamp ((ratio / threshold - 1.0f) * 0.5f, 0.0f, 1.0f);
        e.score += (target > e.score ? scoreRate : release) * (target - e.score);
    }

    float reduction (float cut, float power, int channel, float link = 0.0f) noexcept
    {
        const float amount = punch.getCurrentValue();
        if (amount == 0.0f) return cut;
        trackTransient (power, channel);
        const float score = (1.0f - link) * state[channel].score + link * state[2].score;
        return cut - std::min (cut * 0.5f, 6.0f) * amount * score;
    }

    void prepare (double rate)
    {
        sampleRate = rate;
        learnedOffset = quietTime = 0.0f;
        state[0] = state[1] = state[2] = {};
        fastRate = (float) -std::expm1 (-1.0 / (0.0006 * rate));
        slowRate = (float) -std::expm1 (-1.0 / (0.025 * rate));
        scoreRate = (float) -std::expm1 (-1.0 / (0.001 * rate));
        for (auto* v : { &punch, &guard, &floorDb, &rangeDb, &capDb, &adaptiveGuard })
            v->reset (rate, 0.02);
    }

    void advance() noexcept
    {
        if (punch.getNextValue() == 0.0f && state[0].fast + state[1].fast + state[2].fast > 0.0f)
            state[0] = state[1] = state[2] = {};
        guard.getNextValue();
        floorDb.getNextValue();
        adaptiveGuard.getNextValue();
        rangeDb.getNextValue();
        capDb.getNextValue();
    }

    float lift (float db, float level) const noexcept
    {
        const float limited = std::min (db, capDb.getCurrentValue());
        if (guard.getCurrentValue() == 0.0f) return limited;
        const float floor = floorDb.getCurrentValue() + adaptiveGuard.getCurrentValue() * learnedOffset;
        const float t = std::clamp ((level - floor) / rangeDb.getCurrentValue(), 0.0f, 1.0f);
        const float weight = t * t * (3.0f - 2.0f * t);
        return limited * (1.0f - guard.getCurrentValue() * (1.0f - weight));
    }
};
} // namespace otter
