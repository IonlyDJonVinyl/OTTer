#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace firprobe
{
struct Pair
{
    int midHz;
    float midDb, highDb;
    int highHz = 7073;
};

// Sample the steady state after 500 ms. Integer Hz over one second gives
// coherent bins at all sample rates, independent of crossover latency.
inline juce::AudioBuffer<float> signal (int rate, Pair pair)
{
    juce::AudioBuffer<float> audio (2, rate + rate / 2);
    const double step = juce::MathConstants<double>::twoPi / rate;
    const auto mid = juce::Decibels::decibelsToGain ((double) pair.midDb);
    const auto high = juce::Decibels::decibelsToGain ((double) pair.highDb);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const auto phase = step * i;
        const auto x = (float) (mid * std::sin (phase * pair.midHz) + high * std::sin (phase * pair.highHz));
        audio.setSample (0, i, x);
        audio.setSample (1, i, x);
    }
    return audio;
}

inline double gain (const juce::AudioBuffer<float>& out, int rate, Pair pair, int channel = 0)
{
    double re = 0, im = 0;
    const auto* x = out.getReadPointer (channel, rate / 2);
    const double omega = juce::MathConstants<double>::twoPi * pair.highHz / rate;
    for (int i = 0; i < rate; ++i)
    {
        re += x[i] * std::cos (omega * i);
        im += x[i] * std::sin (omega * i);
    }
    return 20.0 * std::log10 (2.0 * std::hypot (re, im) / rate) - pair.highDb;
}
} // namespace firprobe
