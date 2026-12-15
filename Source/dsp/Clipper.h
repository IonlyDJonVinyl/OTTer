#pragma once
#include "Dsp.h"
#include <array>

namespace otter
{
// Polyphase up/down FIR pair. Only the nonlinear difference needs filtering.
// Passing the original through a matched delay keeps small signals transparent.
class Clipper
{
public:
    static constexpr int latency = 32;
    static constexpr int factor (int choice) noexcept { return 1 << choice; }

    void prepare()
    {
        for (int choice = 1; choice <= 3; ++choice)
        {
            const int ratio = factor (choice);
            const auto fir = designLowpass (ratio, 0.5, latency * ratio + 1);
            for (int phase = 0; phase < ratio; ++phase)
            {
                auto& taps = bank[choice - 1][phase];
                float total = 0;
                for (int i = 0; i <= latency; ++i)
                {
                    const auto k = (size_t) (i * ratio + phase);
                    total += taps[(size_t) i] = k < fir.size() ? fir[k] : 0.0f;
                }
                for (auto& tap : taps) tap /= total; // unity DC at each phase
            }
        }
        reset();
    }

    void reset() noexcept { channels[0] = channels[1] = {}; }

    static float shape (float x, float hard, float saturation) noexcept
    {
        if (hard == 1.0f) return std::clamp (x, -1.0f, 1.0f);
        if (saturation == 1.0f) return std::tanh (x);
        const float soft = softClip (x);
        if (hard == 0.0f && saturation == 0.0f) return soft;
        const float a = hard > 0.0f ? hard * (std::clamp (x, -1.0f, 1.0f) - soft) : 0.0f;
        const float b = saturation > 0.0f ? saturation * (std::tanh (x) - soft) : 0.0f;
        return soft + a + b;
    }

    float process (int ch, float x, int choice, bool enabled, float hard = 0.0f, float saturation = 0.0f) noexcept
    {
        if (choice == 0) return enabled ? shape (x, hard, saturation) : x;
        auto& state = channels[ch];
        auto& input = state.history;
        auto& result = state.accumulated;
        for (int k = latency; k > 0; --k) input[k] = input[k - 1];
        input[0] = x;

        // A phase-p sample at n*ratio + p contributes to output n+k
        // via h[k*ratio-p]. Symmetry gives taps[latency-k] for this phase.
        if (enabled)
        {
            const int ratio = factor (choice);
            for (int p = 0; p < ratio; ++p)
            {
                const auto& taps = bank[choice - 1][p];
                float interpolated = 0;
                for (size_t i = 0; i <= latency; ++i) interpolated += input[i] * taps[i];
                const float residual = (shape (interpolated, hard, saturation) - interpolated) / (float) ratio;
                if (residual != 0)
                    for (size_t i = 0; i <= latency; ++i) result[i] += residual * taps[latency - i];
            }
        }

        const float y = input[latency] + result[0];
        for (int k = 0; k < latency; ++k) result[k] = result[k + 1];
        result[latency] = 0;
        // Reconstruction can overshoot. Preserve Clip's sample ceiling.
        return enabled ? std::clamp (y, -1.0f, 1.0f) : y;
    }

private:
    using Taps = std::array<float, latency + 1>;
    Taps bank[3][8] {};
    struct State { Taps history {}, accumulated {}; } channels[2];
};
} // namespace otter

