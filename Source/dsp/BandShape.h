#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>

namespace otter
{
struct KneeShape
{
    float width = 0.0f;
    float blend = 0.0f;

    // At full blend, a centred C1 quadratic connects the two straight
    // segments. Constrain the two custom widths to the threshold gap.
    float apply (float excess, float nativeCurve, float gap) const noexcept
    {
        if (blend == 0.0f) return nativeCurve;
        const float span = std::min (width, std::max (0.0f, gap));
        float shaped = std::max (0.0f, excess);
        const float half = 0.5f * span;
        if (excess > -half && excess < half)
        {
            const float distance = excess + half;
            shaped = distance * distance / (2.0f * span);
        }
        return blend == 1.0f ? shaped : nativeCurve + blend * (shaped - nativeCurve);
    }
};

struct BandShape
{
    KneeShape up, down;
    float reductionLimit = 0.0f, limitBlend = 0.0f;

    float limitDownward (float cut) const noexcept
    {
        if (limitBlend == 0.0f || cut <= reductionLimit) return cut;
        return limitBlend == 1.0f ? reductionLimit : cut + limitBlend * (reductionLimit - cut);
    }
};

// Hold the last edited value while switching its blend back to the
// engine curve. This avoids jumping from a custom width to a hard knee.
class BandShapeSmoothers
{
public:
    void prepare (double sampleRate, float up, float down, float limit)
    {
        for (auto* s : { &upWidth, &downWidth, &limitDb, &upMix, &downMix, &limitMix })
            s->reset (sampleRate, 0.02);
        snap (up, upWidth, upMix);
        snap (down, downWidth, downMix);
        snap (limit, limitDb, limitMix);
    }

    void update (float up, float down, float limit) noexcept
    {
        target (up, upWidth, upMix);
        target (down, downWidth, downMix);
        target (limit, limitDb, limitMix);
    }

    BandShape skip (int n) noexcept
    {
        return { { upWidth.skip (n), upMix.skip (n) },
                 { downWidth.skip (n), downMix.skip (n) },
                 limitDb.skip (n), limitMix.skip (n) };
    }

private:
    using Ramp = juce::SmoothedValue<float>;

    static void snap (float choice, Ramp& value, Ramp& mix) noexcept
    {
        value.setCurrentAndTargetValue (choice);
        mix.setCurrentAndTargetValue (choice > 0.0f ? 1.0f : 0.0f);
    }

    static void target (float choice, Ramp& value, Ramp& mix) noexcept
    {
        if (choice > 0.0f)
        {
            if (mix.getCurrentValue() == 0.0f)
                value.setCurrentAndTargetValue (choice);
            else
                value.setTargetValue (choice);
        }
        mix.setTargetValue (choice > 0.0f ? 1.0f : 0.0f);
    }

    Ramp upWidth, downWidth, limitDb, upMix, downMix, limitMix;
};
} // namespace otter
