#pragma once
#include "Theme.h"

namespace otter::ui
{
// Slider properties understood by the look-and-feel:
//   "otter.mini"     (bool)  small knob, no tick ring
//   "otter.bipolar"  (bool)  value arc grows from 12 o'clock
//   "otter.labelGap" (int)   room between knob and value box for the name label
class OtterLookAndFeel : public juce::LookAndFeel_V4
{
public:
    OtterLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
};
} // namespace otter::ui
