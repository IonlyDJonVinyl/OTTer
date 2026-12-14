#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace otter::ui
{
using Formatter = std::function<juce::String (double)>;

juce::String fmtPct (double);
juce::String fmtDb (double);
juce::String fmtMs (double);
juce::String fmtHz (double);

//==============================================================================
// Knob + name + value readout, bound to one parameter.
class LabeledKnob : public juce::Component
{
public:
    enum class Size { big, mini };

    LabeledKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& name,
                 Formatter, const char* tooltipUtf8, Size, bool bipolar = false);
    void resized() override;

    juce::Slider slider;

private:
    juce::Label name;
    Size size;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
// Small hardware-style toggle with an LED. Optional chevron for "expands something".
class ToggleChip : public juce::Button
{
public:
    ToggleChip (const juce::String& text, const char* tooltipUtf8, bool chevron = false);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
private:
    bool chevron;
};

//==============================================================================
class OtterSwitch : public juce::Button
{
public:
    OtterSwitch();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

//==============================================================================
// A value you drag up/down: band gain (large figure) or crossover (compact pill).
class DragValue : public juce::Slider
{
public:
    enum class Style { gain, xover };
    DragValue (Style);
    void paint (juce::Graphics&) override;
private:
    Style style;
};

//==============================================================================
// "H / HIGH" band name that toggles solo.
class BandLabel : public juce::Button
{
public:
    BandLabel (const juce::String& letter, const juce::String& name);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
private:
    juce::String letter, name;
};
} // namespace otter::ui
