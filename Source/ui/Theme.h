#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Design tokens for OTTer: colours, type and a few shared metrics.
// Cyan = live parameter values. Orange = brand / "on" states. Everything else stays charcoal.
namespace otter::theme
{
namespace col
{
    inline const juce::Colour window        { 0xff0b0d10 };
    inline const juce::Colour chassisTop    { 0xff20242a };
    inline const juce::Colour chassisBottom { 0xff181b1f };
    inline const juce::Colour panel         { 0xff14171b };   // recessed panels (header)
    inline const juce::Colour well          { 0xff101215 };   // meter wells, readouts
    inline const juce::Colour wellDeep      { 0xff0b0c0e };
    inline const juce::Colour raised        { 0xff262b31 };
    inline const juce::Colour line          { 0xff2c3138 };   // hairlines / borders
    inline const juce::Colour lineSoft      { 0xff22262c };
    inline const juce::Colour text          { 0xffe8ebee };
    inline const juce::Colour textDim       { 0xff8e97a1 };
    inline const juce::Colour textFaint     { 0xff5b636d };
    inline const juce::Colour cyan          { 0xff32d4e6 };
    inline const juce::Colour cyanDeep      { 0xff11707d };
    inline const juce::Colour orange        { 0xffff8a2b };
    inline const juce::Colour orangeDeep    { 0xff8c400d };
    inline const juce::Colour upZone        { 0xff0e2a31 };   // upward compression region
    inline const juce::Colour downZone      { 0xff36210f };   // downward compression region
}

enum class Weight { light, regular, semibold, bold };

// UI type: Bahnschrift (DIN-style, ships with Windows 10+), falls back to the default sans.
juce::Font font (float height, Weight weight = Weight::regular, float tracking = 0.0f);

// Heavy italic face for the wordmark.
juce::Font wordmark (float height);

// Shared helpers
void drawPaw (juce::Graphics&, juce::Rectangle<float> area, juce::Colour);
juce::Path chevronDown (juce::Rectangle<float> area);
} // namespace otter::theme
