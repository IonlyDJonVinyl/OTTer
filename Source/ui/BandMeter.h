#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace otter::ui
{
// OTT-style band display.
//   left region  (below the upward threshold)   = gets pulled UP    (deep teal)
//   right region (above the downward threshold) = gets pushed DOWN  (deep amber)
//   cyan bar = band level going in, with peak hold; white square = level coming out.
// Both threshold edges can be dragged; double-click resets them.
class BandMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    BandMeter (juce::AudioProcessorValueTreeState&, int band);

    void setLevels (float detDb, float outDb, float upDb, float downDb);   // called ~30x/s
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr float minDb = -80.0f, maxDb = 0.0f;
    static float xForDb (float db, juce::Rectangle<float> area);

private:
    juce::Rectangle<float> inner() const;
    float xFor (float db) const;
    float dbFor (float x) const;
    float valueOf (juce::RangedAudioParameter*) const;
    void setDb (juce::RangedAudioParameter*, float db);
    int hitEdge (float x) const; // 1 = down, 2 = up, 0 = none

    juce::RangedAudioParameter* pDown;
    juce::RangedAudioParameter* pUp;
    float det = -120.0f, out = -120.0f, peak = -120.0f;
    float upwardDb = 0.0f, downwardDb = 0.0f;
    float dragUp = 0.0f, dragDown = 0.0f;
    int holdTicks = 0, dragging = 0, hover = 0;
};
} // namespace otter::ui
